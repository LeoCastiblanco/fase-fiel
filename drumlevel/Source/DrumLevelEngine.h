#pragma once

#include <atomic>
#include <climits>
#include <memory>
#include <cstdint>
#include <vector>

/** LACH Drum Level: the "automation by hand" engine.

    It listens a little ahead (40 ms of lookahead, reported to the host as latency), finds every
    drum hit, measures how loud that hit really is (its peak), and gives each hit ONE fixed volume
    so it lands on the target level. The volume only moves in a short 3 ms ramp that ends just
    before the next hit starts, in the tail of the previous one. Inside a hit the volume never
    moves, so the attack (transient) and the release keep their exact shape: it is pure volume,
    like clip gain or a volume automation drawn by hand. Nothing is filtered, compressed or
    saturated.

    Hits quieter than the threshold (ghost notes, bleed) are left alone: they keep the volume of
    the hit before them, so they stay just as soft compared to the main hits as they were played. */
class DrumLevelEngine
{
public:
    struct Settings
    {
        float targetDb    = -6.0f;   // where every hit should land (peak, dBFS)
        float thresholdDb = -40.0f;  // hits whose peak is below this are left alone
        float amount      = 1.0f;    // 0 = untouched, 1 = every hit exactly on target
        float rangeDb     = 12.0f;   // never change a hit by more than this
        bool  bypassGain  = false;   // "compare": same latency, no volume change
        bool  autoTarget  = true;
        float autoTrimDb  = 0.0f;    // AUTO: move the whole result up/down    // AUTO: the target follows the loud hits (soft ones come up to them)
    };

    enum class HitKind : std::uint8_t { none = 0, leveled = 1, ignored = 2 };

    void prepare (double sampleRate, int numChannels);
    void reset();
    int getLatencySamples() const noexcept { return latency; }
    int getBlockSamples() const noexcept { return blockLen; }

    /** In place: the output is the input delayed by getLatencySamples(), times the hit volumes.
        songStart: song position (samples) of the first OUTPUT sample, or noSong while stopped. */
    static constexpr std::int64_t noSong = INT64_MIN;
    void process (float* const* channels, int numChannels, int numSamples, const Settings&,
                  std::int64_t songStart = noSong);

    //==========================================================================
    // For the screen: what happened at each millisecond of the SONG (output time), so going back
    // in Ableton shows what was already played there. Audio thread writes, UI reads.
    struct Timeline
    {
        static constexpr int maxBlocks = 20 * 60 * 1000;   // 20 minutes of song
        Timeline();
        void clear();
        static std::uint16_t encode (float lin) noexcept;   // 0 = nothing recorded there
        static float decode (std::uint16_t code) noexcept;
        std::unique_ptr<std::atomic<std::uint16_t>[]> in, out;
        std::unique_ptr<std::atomic<std::int16_t>[]> gainCentiDb;
        std::unique_ptr<std::atomic<std::uint8_t>[]> hit;
        std::atomic<std::uint32_t> version { 0 };
    };
    Timeline& getTimeline() noexcept { return timeline; }

    /** Last measured hit (in output time), for the readout. */
    std::atomic<float> lastHitDb { -100.0f }, lastGainDb { 0.0f };
    std::atomic<int> hitsLeveled { 0 }, hitsIgnored { 0 };
    std::atomic<float> currentGainDb { 0.0f };
    /** Where hits are being sent right now (dB): NIVEL, or in AUTO the level of the loud hits. */
    std::atomic<float> targetNowDb { -6.0f };

private:
    struct Event
    {
        std::int64_t rampStart = 0, onset = 0;
        float gain = 1.0f, peakDb = -100.0f, gainDb = 0.0f;
        bool ignored = false;
    };

    void endDetectorBlock (float blockPeak, float blockHf, const Settings&);
    void finalizePending (const Settings&);
    void flushDisplayBlock();

    double sr = 44100.0;
    int channelsPrepared = 0;
    int blockLen = 44, rampLen = 132, measureBlocks = 30, historyBlocks = 30, minGapBlocks = 35;
    int latency = 0;

    // Delay line.
    std::vector<std::vector<float>> delay;
    int delaySize = 0, delayMask = 0;
    std::int64_t tIn = 0;

    // Detector (input time).
    float detPeak = 0.0f, detHf = 0.0f;
    float prevSample[8] {};
    int detCount = 0;
    std::int64_t blockIndex = 0;
    std::vector<float> history, hfHistory;
    int historyPos = 0, hfHistoryBlocks = 10;
    static constexpr int recentBlocks = 3;
    std::int64_t lastOnsetBlock = -1000000;
    bool pendingActive = false;
    Event pending;
    int pendingBlocksLeft = 0;
    float pendingPeak = 0.0f;

    // Event queue (detector -> output side).
    static constexpr int maxEvents = 256;
    Event events[maxEvents];
    int evRead = 0, evWrite = 0;

    // Output side.
    float gain = 1.0f, rampFrom = 1.0f, rampTo = 1.0f;
    int rampPos = 0, rampTotal = 0;
    bool markPending = false;
    Event mark;
    float dispIn = 0.0f, dispOut = 0.0f;
    std::int64_t dispBlock = -1;
    std::uint8_t dispHit = 0;
    float lastAppliedGain = 1.0f; // target of the last leveled hit, kept for ignored hits

    // AUTO target: the last hits' peaks; target = average of the loudest quarter.
    static constexpr int autoHistory = 16;
    float recentPeaks[autoHistory] {};
    int recentCount = 0, recentPos = 0;
    float autoTargetFor (float peakDb);

    Timeline timeline;
};
