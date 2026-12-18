// LACH Wall: the whole mastering-limiter chain, independent of the plugin wrapper.
//
//  in ─┬─ input meters (true peak, LUFS)
//      ├─ DRIVE (gain into the wall)
//      ├─ CUERPO: soft upward compression of quiet passages
//      ├─ oversampling up (2x/4x/8x, linear-phase FIR) → soft CLIP → down
//      ├─ main look-ahead limiter (true-peak detection, adaptive release, phase-aware link)
//      ├─ true-peak guard (second short stage) + last sample safety at the ceiling
//      ├─ output meters (true peak, LUFS, GR)
//      ├─ GAIN MATCH (listening only) / DELTA (what the wall removes)
//      └─ out
#pragma once

#include <juce_dsp/juce_dsp.h>
#include "LimiterStage.h"

namespace lwall
{
enum class Mode { clean = 0, punch, loud, gentle }; // LIMPIO, GOLPE, FUERTE, SUAVE

struct Params
{
    float driveDb = 0.0f;       // 0 ... +24
    float ceilingDb = -1.0f;    // -6 ... 0 dBTP
    float releaseMs = 150.0f;   // 5 ... 1000
    float lookaheadMs = 5.0f;   // 0.5 ... 10
    float clip = 0.0f;          // 0 ... 1   how much of the job the soft clipper takes
    float body = 0.0f;          // 0 ... 1   upward compression
    float lowProtect = 0.5f;    // 0 ... 1   extra bass protection (a base amount is always on)
    float lowFreq = 100.0f;     // Hz
    float link = 1.0f;          // 0 ... 1
    Mode mode = Mode::clean;
    int oversampling = 2;       // 0 = 1x, 1 = 2x, 2 = 4x, 3 = 8x
    bool gainMatch = false, delta = false, lowLatency = false;
};

/** Per-mode character. */
struct ModeShape
{
    float attackFraction;   // share of the look-ahead used for the attack curve
    bool twoBoxcars;        // S-shaped attack
    float fastRatio;        // fast release = release * fastRatio
    float releaseScale;     // release knob multiplier
    float adaptivity;       // program-dependent release amount
    float clipKnee;         // where the clipper starts bending (fraction of its threshold)
    float minAttackMs;      // the attack curve is never shorter than this (no latency cost: the
                            // window is already reserved), so peaks are not chopped in 0.5 ms
    float minFastMs;        // the fast release is never faster than this
    float spread;           // 0..1: share of the recent reduction kept between hits (light, steady
                            // compression) so the peaks don't carry all the work
    float bassHold;         // bass cycles the gain is held after a dip (with GRAVES at 100 %)
    float tailShare;        // 0..1: share of each dip that comes back slowly (with RELEASE)
};
const ModeShape& shapeOf (Mode m) noexcept;

/** Values for the meters, written by the audio thread, read by the interface. */
struct Meters
{
    std::atomic<float> grDb { 0.0f }, grMaxDb { 0.0f };
    std::atomic<float> inTp { 0.0f }, outTp { 0.0f }, inTpMax { 0.0f }, outTpMax { 0.0f };
    std::atomic<float> outPeak[2] {};
    std::atomic<float> momentary { -150.0f }, shortTerm { -150.0f }, integrated { -150.0f }, inShortTerm { -150.0f };
    std::atomic<float> matchDb { 0.0f }, bodyDb { 0.0f };
    std::atomic<bool> clipped { false };
    std::atomic<int> safetyHits { 0 };      // samples the last safety had to touch (should stay 0)

    // Scrolling history for the big display: one point every ~1/60 s.
    static constexpr int historySize = 1024;
    std::array<std::atomic<float>, historySize> histIn {}, histOut {}, histGr {};
    std::atomic<int> histWrite { 0 };
};

class WallEngine
{
public:
    WallEngine();
    void prepare (double sampleRate, int maxBlock);
    void reset();
    /** Processes a stereo block in place (mono: pass the same pointer twice is NOT allowed; use a copy). */
    void process (float* left, float* right, int numSamples);
    void setParams (const Params& p) noexcept { pending = p; }
    /** Total latency in samples for the current settings. Changes only with OVERSAMPLING or BAJA LATENCIA. */
    int getLatency() const noexcept { return latency.load(); }
    void resetMeters() noexcept;
    Meters meters;

private:
    void configure (bool force);
    float clipSample (float x) const noexcept;

    double sr = 48000.0;
    int maxBlock = 512;
    Params pending, cur;
    int osIndexNow = -1;
    bool lowLatNow = false;
    std::atomic<int> latency { 0 };

    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 4> os;
    juce::AudioBuffer<float> work;

    // Two main stages kept ready (normal look-ahead up to 10 ms, BAJA LATENCIA up to 1 ms),
    // so switching never allocates on the audio thread.
    LimiterStage mainNormal, mainLow, guardStage;
    LimiterStage* main = &mainNormal;
    LoudnessMeter inLoud, outLoud;
    TruePeakDetector inTpDet[2], outTpDet[2];
    DelayLine deltaDelay[2];

    // CUERPO.
    float bodyMs = 0.0f, bodyRef = -30.0f, bodyGain = 0.0f;
    // Analysis for the limiter: bass share and correlation.
    Biquad bassLp1, bassLp2;
    float eBass = 0.0f, eAll = 1.0e-9f, sLR = 0.0f, sLL = 1.0e-9f, sRR = 1.0e-9f;
    // Smoothed values.
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> drive { 1.0f };
    juce::SmoothedValue<float> ceilingDb { -1.0f }, clipAmt { 0.0f }, matchGain { 1.0f }, deltaMix { 0.0f };
    float matchDb = 0.0f;
    float clipThresh = 1.0f, clipKnee = 0.6f;

    // Coefficients that depend on the sample rate.
    float kBodyDet = 0, kBodyRef = 0, kBodyGain = 0, kAna = 0, kCorr = 0, kMatch = 0;

    // History.
    int histCounter = 0, histEvery = 800;
    float histIn = 0, histOut = 0, histGr = 0;
    float grMaxLocal = 0.0f;
};
} // namespace lwall
