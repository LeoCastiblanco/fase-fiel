// LACH Phase: the measuring part. Splits left and right into five bands (subs, low mids, mids,
// high mids, highs)
// (Linkwitz-Riley crossovers, the same on both sides so they never add phase of their own)
// and measures, per band, how alike the two sides are (correlation, -1 ... +1).
#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <vector>

namespace lph
{
enum Band { subs = 0, lowMids = 1, mids = 2, highMids = 3, highs = 4, full = 5 };
constexpr int numBands = 5, numSplits = numBands - 1;
/** Factory crossover points (Hz) between the bands. */
constexpr float defaultSplits[numSplits] = { 80.0f, 300.0f, 2000.0f, 6000.0f };

/** What the meters show for one band. */
struct BandStats
{
    float corr = 1.0f;        // -1 (opposite) ... +1 (the same on both sides)
    float levelDb = -120.0f;  // band level (average of both sides), dBFS RMS
    float monoLossDb = 0.0f;  // how much the band drops when the song is heard in mono (0 = nothing)
    float balanceDb = 0.0f;   // left minus right, dB
    float width = 0.0f;       // 0 = all in the centre, 1 = all on the sides
    bool active = false;      // loud enough to judge
};

/** One piece of advice for the CONSEJOS panel. */
struct Advice
{
    enum Level { good = 0, info = 1, warn = 2, bad = 3 };
    Level level = info;
    int band = -1;            // which band it talks about (-1: the whole mix)
    juce::String title, text;
};

class PhaseAnalyzer
{
public:
    PhaseAnalyzer();

    void prepare (double sampleRate);
    void reset();
    void setCrossovers (const float hz[numSplits]);
    /** How many seconds the meters average over. */
    void setResponse (float seconds);
    /** Audio thread: measures (never changes) the given samples. */
    void process (const float* left, const float* right, int numSamples);

    BandStats get (int band) const; // 0 ... numBands - 1, or full
    double getSampleRate() const noexcept { return sampleRate; }

    // Scope data: the last samples of every band, left and right.
    static constexpr int ringSize = 1 << 15;
    struct Frame { float l[numBands], r[numBands]; };
    juce::int64 getWritePosition() const noexcept { return written.load (std::memory_order_acquire); }
    /** Copies frames [from, from + n) (absolute positions) that are still in the ring. */
    int copyFrames (juce::int64 from, int n, Frame* dest) const;

    /** Looks at the last few thousand samples of a band and says whether one side arrives
        late (in samples, positive = the right side is late). 0 if both line up. */
    int estimateLag (int band, int numFrames = 8192) const;

private:
    double sampleRate = 48000.0;
    float splitHz[numSplits] {}, response = 0.8f;
    std::array<std::atomic<float>, numSplits> pending;
    std::array<juce::dsp::LinkwitzRileyFilter<float>, numSplits> split;
    double coeff = 0.999;

    // Running averages: L*L, R*R, L*R for each band and for the whole signal.
    struct Acc { double ll = 0, rr = 0, lr = 0; };
    std::array<Acc, numBands + 1> acc;
    std::array<std::array<std::atomic<float>, 3>, numBands + 1> shared; // ll, rr, lr

    std::vector<Frame> ring;
    std::atomic<juce::int64> written { 0 };
};

/** Builds the advice from what the meters see. lagMs: per band, how late one side is (0 = fine,
    positive = right is late). Never more than four items, worst first. */
std::vector<Advice> makeAdvice (const BandStats stats[numBands + 1], const float lagMs[numBands], const float splitHz[numSplits]);
/** Band name for the screen ("SUBS", "MEDIOS BAJOS"...) and inside a sentence ("los subs"). */
juce::String bandTitle (int band);
juce::String bandInSentence (int band);

/** Colour zone of a correlation value for a band: 0 green, 1 yellow, 2 red. */
int zoneOf (int band, float corr);
/** Where a band turns yellow / red (used by the meters and the advice). */
float yellowBelow (int band);
float redBelow (int band);
} // namespace lph
