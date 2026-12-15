// LACH Phase: the measuring part. Splits left and right into lows, mids and highs
// (Linkwitz-Riley crossovers, the same on both sides so they never add phase of their own)
// and measures, per band, how alike the two sides are (correlation, -1 ... +1).
#pragma once

#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include <array>
#include <vector>

namespace lph
{
enum Band { lows = 0, mids = 1, highs = 2, full = 3 };
constexpr int numBands = 3;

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
    void setCrossovers (float lowHz, float highHz);
    /** How many seconds the meters average over. */
    void setResponse (float seconds);
    /** Audio thread: measures (never changes) the given samples. */
    void process (const float* left, const float* right, int numSamples);

    BandStats get (int band) const;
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
    float lowHz = 150.0f, highHz = 4000.0f, response = 0.8f;
    std::atomic<float> pendingLow { 150.0f }, pendingHigh { 4000.0f };
    juce::dsp::LinkwitzRileyFilter<float> splitLow, splitHigh;
    double coeff = 0.999;

    // Running averages: L*L, R*R, L*R for each band and for the whole signal.
    struct Acc { double ll = 0, rr = 0, lr = 0; };
    std::array<Acc, 4> acc;
    std::array<std::array<std::atomic<float>, 3>, 4> shared; // ll, rr, lr

    std::vector<Frame> ring;
    std::atomic<juce::int64> written { 0 };
};

/** Builds the advice from what the meters see. lagMs: per band, how late one side is (0 = fine,
    positive = right is late). Never more than four items, worst first. */
std::vector<Advice> makeAdvice (const BandStats stats[4], const float lagMs[numBands], float lowHz, float highHz);

/** Colour zone of a correlation value for a band: 0 green, 1 yellow, 2 red. */
int zoneOf (int band, float corr);
/** Where a band turns yellow / red (used by the meters and the advice). */
float yellowBelow (int band);
float redBelow (int band);
} // namespace lph
