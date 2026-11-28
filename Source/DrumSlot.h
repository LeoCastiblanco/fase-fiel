#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>
#include <limits>

//==============================================================================
// Simple biquad filter (RBJ cookbook), used to focus detection on a drum.
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float z1 = 0.0f, z2 = 0.0f;

    void reset() noexcept { z1 = z2 = 0.0f; }

    float process (float x) noexcept
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setLowpass  (double sampleRate, double freq, double q) noexcept;
    void setBandpass (double sampleRate, double freq, double q) noexcept;
    void setHighpass (double sampleRate, double freq, double q) noexcept;
};

//==============================================================================
struct SlotSettings
{
    bool  enabled      = true;
    float thresholdDb  = -24.0f;  // detection threshold on the focused signal
    float holdMs       = 60.0f;   // minimum time between two hits
    float focusHz      = 100.0f;  // detection filter frequency (kick: HIGH CUT)
    float lowCutHz     = 20.0f;   // kick: detection LOW CUT (20 Hz = practically off)
    float dynamics     = 1.0f;    // 0 = every hit equal, 1 = each hit as loud as the original
    float levelDb      = 0.0f;    // sample level
    float offsetMs     = 0.0f;    // manual fine shift after automatic alignment
    bool  autoPolarity = true;    // flip the sample if it is upside down vs. the original
};

//==============================================================================
/**
    One drum lane (kick or snare).

    It listens to the incoming audio, detects hits, and for every hit it finds
    the exact position (to a fraction of a sample) and polarity where the
    replacement sample best matches the original waveform. The sample is then
    played at that position, so it stays in phase with the original track.

    To be able to "look back" and place the sample exactly, the whole plugin
    runs with a small fixed latency that the DAW compensates automatically.
*/
class DrumSlot
{
public:
    enum class Kind { kick, snare };

    explicit DrumSlot (Kind kind);

    /** Total plugin latency in samples for a given sample rate. */
    static int latencyFor (double sampleRate) noexcept;

    void prepare (double sampleRate);
    void reset();

    /** Message thread: install a new sample (already at the current sample rate). */
    void setSample (juce::AudioBuffer<float>&& newSample, const juce::String& name);
    juce::String getSampleName() const;

    /** Audio thread: called once per block before process(). */
    void setSettings (const SlotSettings& s) noexcept { settings = s; }

    /** Audio thread: analyse monoIn and ADD the replacement to outL/outR.
        'blockStart' is the running sample counter of the first sample.
        If hitMarks is given, markBit is set at every sample where a replacement hit starts sounding.
        If detectorOut is given, it receives (max with what's there) the level the detector compares
        with the threshold, for the waveform screen. */
    void process (const float* monoIn, float* outL, float* outR, int numSamples, juce::int64 blockStart,
                  juce::uint8* hitMarks = nullptr, juce::uint8 markBit = 1, float* detectorOut = nullptr) noexcept;

    /** True once after every detected hit (for the LED in the interface). */
    bool consumeHitFlag() noexcept { return hitFlag.exchange (false); }

    struct HitInfo
    {
        double inputPosition = 0.0;  // where the sample was aligned, in input samples
        float  match         = 0.0f; // 0..1, how well the sample matched the original
        int    polarity      = 1;    // +1 normal, -1 flipped
        float  gain          = 1.0f;
        double detectTime    = 0.0;   // when the envelope detector fired
    };

    /** For tests: every hit since the last call (not real-time safe). */
    std::vector<HitInfo> takeHitLog();

private:
    struct Pending { juce::int64 detectTime = 0; bool active = false; };

    struct Voice
    {
        bool  active   = false;
        juce::int64 startTime = 0;  // output time of sample index 0 (integer part)
        double frac    = 0.0;       // fractional part of the start time
        float gain     = 1.0f;
        juce::int64 fadeStart = std::numeric_limits<juce::int64>::max(); // output time the fade-out begins
    };

    /** A copy of an already-aligned hit, filtered like the detector input. It is
        subtracted from the detector signal so that the tail of a ringing hit does
        not hide or shift the next hit. */
    struct Model
    {
        bool active = false;
        juce::int64 startInt = 0;   // input time of sample index 0 (integer part)
        double frac = 0.0;
        float amp = 0.0f;           // fitted amplitude (sign = polarity)
        int nextIndex = 0;          // next sample index to filter
        float g0 = 0.0f, g1 = 0.0f; // filtered values at nextIndex-1 and nextIndex-2
        std::array<Biquad, 2> f;
    };

    float modelValue (Model&, juce::int64 t, const juce::AudioBuffer<float>& smp) noexcept;
    void startModel (double pos, float amp, juce::int64 now, const juce::AudioBuffer<float>& smp) noexcept;

    void updateFilters();
    float filterSample (float x) noexcept;
    void analyse (juce::int64 detectTime, juce::int64 now, const juce::AudioBuffer<float>* smp) noexcept;
    void startVoice (double outputStart, float gain) noexcept;

    const Kind kind;
    double sr = 44100.0;
    int searchBefore = 0, searchAfter = 0, matchLength = 0, latency = 0, fadeLength = 1;

    SlotSettings settings;
    float lastFocus = -1.0f, lastLowCut = -1.0f;
    std::array<Biquad, 2> filters, analysisFilters;

    std::vector<float> ring;  // filtered input history
    juce::int64 ringMask = 0;

    float envelope = 0.0f, envRelease = 0.999f;
    int   envHold = 0, envHoldLeft = 0, riseWindow = 1;
    std::vector<float> envRing;
    float energyRaw = 0.0f, energyRes = 0.0f, energyCoef = 0.99f, cleanWeight = 1.0f, weightSpeed = 0.001f;
    juce::int64 settleTime = 0;
    juce::int64 envMask = 0;
    juce::int64 lastHitTime = -1000000;

    std::array<Pending, 8> pending;
    std::array<Voice, 4> voices;
    std::array<Model, 4> models;

    std::vector<float> scratchAttack, scratchDot, scratchEnergy;

    // Sample storage, swapped under a lock that the audio thread only try-locks.
    juce::SpinLock sampleLock;
    std::unique_ptr<juce::AudioBuffer<float>> sample;
    juce::String sampleName;
    bool sampleEndsAbruptly = false;
    int sampleGeneration = 0, seenGeneration = -1;

    std::atomic<bool> hitFlag { false };

    juce::SpinLock logLock;
    std::vector<HitInfo> hitLog;
    bool keepLog = false;

public:
    void enableHitLog (bool shouldLog) { keepLog = shouldLog; }
};
