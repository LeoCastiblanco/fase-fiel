// LACH Vista measurements that follow the broadcast/streaming standards:
//  - Loudness (ITU-R BS.1770-4 / EBU R128): K-weighting, momentary (400 ms), short-term (3 s),
//    integrated (gated: -70 LUFS absolute, -10 LU relative) and loudness range (EBU Tech 3342).
//  - True peak: 4x oversampled peak (BS.1770-4 Annex 2).
// The audio thread only filters and adds up energy every 100 ms; the gated numbers are worked
// out on the message thread from those 100 ms steps.
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <vector>

namespace lvis
{
constexpr float silence = -100.0f;     // what "no value yet" reads as

inline float energyToLufs (double e) { return e > 1.0e-12 ? (float) (-0.691 + 10.0 * std::log10 (e)) : silence; }
inline double lufsToEnergy (float l) { return std::pow (10.0, ((double) l + 0.691) / 10.0); }

//==============================================================================
/** Two-stage K-weighting filter (high shelf + high pass), for any sample rate. */
struct KWeighting
{
    void prepare (double sampleRate);
    void reset() { s1 = {}; s2 = {}; }
    double process (double x) noexcept
    {
        // Direct form II transposed, two biquads.
        const double y1 = b1[0] * x + s1[0];
        s1[0] = b1[1] * x - a1[0] * y1 + s1[1];
        s1[1] = b1[2] * x - a1[1] * y1;
        const double y2 = b2[0] * y1 + s2[0];
        s2[0] = b2[1] * y1 - a2[0] * y2 + s2[1];
        s2[1] = b2[2] * y1 - a2[1] * y2;
        return y2;
    }

private:
    std::array<double, 3> b1 {}, b2 {};
    std::array<double, 2> a1 {}, a2 {}, s1 {}, s2 {};
};

//==============================================================================
/** 4x oversampling peak reader (polyphase FIR, 48 taps). At 176.4 kHz and up it reads 2x / 1x. */
class TruePeak
{
public:
    void prepare (double sampleRate);
    void reset() { hist.fill (0.0f); pos = 0; }
    /** Returns the highest absolute value between this sample and the previous one. */
    float process (float x) noexcept
    {
        hist[(size_t) pos] = x;
        float peak = std::abs (x);
        if (factor > 1)
        {
            for (int ph = 0; ph < factor; ++ph)
            {
                const float* c = coeffs[(size_t) ph].data();
                float acc = 0.0f;
                int idx = pos;
                for (int k = 0; k < taps; ++k)
                {
                    acc += c[k] * hist[(size_t) idx];
                    idx = (idx == 0 ? taps - 1 : idx - 1);
                }
                peak = juce::jmax (peak, std::abs (acc));
            }
        }
        pos = (pos + 1) % taps;
        return peak;
    }
    int getFactor() const noexcept { return factor; }

private:
    static constexpr int taps = 12;              // per phase (48 in total at 4x)
    int factor = 4, pos = 0;
    std::array<float, taps> hist {};
    std::array<std::array<float, taps>, 4> coeffs {};
};

//==============================================================================
/** One 100 ms step, sent from the audio thread to the message thread. */
struct Step
{
    double momentaryEnergy = 0.0;   // mean square of the last 400 ms (K-weighted, channels added)
    double shortEnergy = 0.0;       // last 3 s, or < 0 while there are less than 3 s
    float truePeakDb = silence;     // highest true peak in this step (both channels)
    juce::uint32 epoch = 0;         // changes on every reset, old steps are thrown away
};

/** Audio thread side: filters, adds up energy, reads the true peak; makes one Step every 100 ms. */
class LoudnessEngine
{
public:
    void prepare (double sampleRate);
    void reset();
    /** l/r can be the same pointer for a mono track. */
    void process (const float* l, const float* r, int numSamples, bool stereo) noexcept;

    /** Steps made since the last call (message thread). */
    int pull (Step* dest, int maxSteps);

    float getTruePeakNow (int ch) const noexcept { return tpNow[(size_t) juce::jlimit (0, 1, ch)].load(); }
    float getMomentaryNow() const noexcept { return momNow.load(); }
    void setEpoch (juce::uint32 e) noexcept { epoch.store (e); }
    double getSampleRate() const noexcept { return sr; }

private:
    double sr = 48000.0;
    std::array<KWeighting, 2> kw;
    std::array<TruePeak, 2> tp;
    int stepLen = 4800, stepFill = 0;
    double stepSum = 0.0;
    float stepPeak = 0.0f;
    std::array<double, 30> ring {};   // energy of the last 30 steps
    int ringPos = 0, ringCount = 0;
    std::array<std::atomic<float>, 2> tpNow {};
    std::atomic<float> momNow { silence };
    std::atomic<juce::uint32> epoch { 0 };
    juce::uint32 lastEpoch = 0;

    juce::AbstractFifo fifo { 1 << 15 };
    std::vector<Step> steps = std::vector<Step> (1 << 15);
};

//==============================================================================
/** Everything worked out from the steps (message thread). */
struct Summary
{
    float momentary = silence, shortTerm = silence, integrated = silence;
    float momentaryMax = silence, shortMax = silence;
    float lra = 0.0f;                      // LU, 0 until there is enough
    float truePeakMax = silence;           // dBTP
    double seconds = 0.0;                  // time measured
};

class LoudnessStats
{
public:
    void clear();
    void add (const Step&);
    /** Recomputes integrated and LRA (cheap enough to do 10 times a second). */
    void finish();
    const Summary& get() const noexcept { return sum; }

    /** History, one value per 100 ms since the start (or the last reset). */
    const std::vector<float>& momentaryHistory() const noexcept { return momHist; }
    const std::vector<float>& shortHistory() const noexcept { return shortHist; }

private:
    Summary sum;
    std::vector<double> gateBlocks;        // 400 ms energies above -70 LUFS
    std::vector<float> shortValues;        // short-term loudness above -70 LUFS (for LRA)
    std::vector<float> momHist, shortHist;
    std::vector<float> scratch;
    double absSum = 0.0;                   // sum of the blocks above the absolute gate
};
} // namespace lvis
