#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>

/** The six bands LACH P.I Análisis reports on. */
struct Band
{
    const char* name;   // UTF-8
    float lowHz, highHz;
};

static constexpr int numBands = 6;
const std::array<Band, numBands>& getBands();

//==============================================================================
/** Everything one analysis finds out about a plugin. */
struct AnalysisResult
{
    bool ok = false;
    juce::String error;

    // Latency: what the plugin tells the DAW, and what we actually measured.
    int reportedLatency = 0;
    int measuredLatency = -1;   // -1 = the plugin gave no output (silent)
    double sampleRate = 48000.0;

    // Frequency and phase response on log-spaced points, 20 Hz ... 20 kHz.
    std::vector<float> freqs;
    std::vector<float> magDb[2];
    std::vector<float> phaseDeg[2];  // after removing the latency
    bool stereoDiffers = false;

    // How much each band changes (average dB) and the biggest change inside it.
    std::array<float, numBands> bandDb {}, bandPeakDb {};
    int strongestBand = -1;  // -1 = no band stands out
    float overallDb = 0.0f;  // average change over 20 Hz ... 20 kHz
    float spreadDb = 0.0f;   // difference between the loudest and quietest point
    float maxPhaseDeg = 0.0f;

    // Distortion with a 1 kHz tone: level of each harmonic relative to the tone.
    float toneHz = 1000.0f;
    std::array<float, 10> harmonicsDb {}; // [0] = tone (0 dB), [1] = 2nd harmonic ...
    float thdPercent = 0.0f;
    float gainAtToneDb = 0.0f;

    // CPU: time it takes to process, as % of the real time available (one core).
    float cpuPercent = 0.0f;

    enum class Kind { none, silent, flat, gainOnly, eq };
    Kind kind = Kind::none;
};

//==============================================================================
/** Runs the test signals through a plugin (offline, faster than real time) and measures it.
    The processor must not be used by anyone else while this runs. */
class Analyzer
{
public:
    struct Settings
    {
        double sampleRate = 48000.0;
        int blockSize = 512;
        float testLevelDb = -12.0f;
        bool quick = false; // only frequency/phase/latency (used while you turn a knob)
        bool click = false; // measure frequency/phase with one hit instead of the sweep
    };

    static AnalysisResult run (juce::AudioProcessor&, const Settings&, const std::atomic<bool>* cancel = nullptr);

    /** Fills kind / strongestBand from the band values. Public for the tests. */
    static void classify (AnalysisResult&);

    /** Sentence like "Actúa más en MEDIOS ALTOS (+3.2 dB)". */
    static juce::String verdict (const AnalysisResult&);
    static juce::String distortionText (const AnalysisResult&);
};
