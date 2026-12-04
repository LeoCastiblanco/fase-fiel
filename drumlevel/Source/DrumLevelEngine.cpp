#include "DrumLevelEngine.h"

#include <algorithm>
#include <cmath>
#ifdef DL_DEBUG
#include <cstdio>
#endif

namespace
{
    inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
    inline float gainToDb (float g)  { return g > 1.0e-6f ? 20.0f * std::log10 (g) : -120.0f; }
}

void DrumLevelEngine::prepare (double sampleRate, int numChannels)
{
    sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    channelsPrepared = std::max (1, numChannels);

    blockLen      = std::max (8, (int) std::lround (sr * 0.001));  // 1 ms detector blocks
    rampLen       = 3 * blockLen;                                  // 3 ms volume move
    measureBlocks = 30;                                            // a hit's peak is looked for in its first 30 ms
    historyBlocks = 30;                                            // "how loud was it just before" window
    minGapBlocks  = 35;                                            // two hits at least 35 ms apart
    latency       = (measureBlocks + 1) * blockLen + rampLen + (recentBlocks + 3) * blockLen;

    int size = 1;
    while (size < latency + 8) size <<= 1;
    delaySize = size;
    delayMask = size - 1;
    delay.assign ((size_t) channelsPrepared, std::vector<float> ((size_t) size, 0.0f));
    history.assign ((size_t) (historyBlocks + recentBlocks), 0.0f);
    hfHistory.assign ((size_t) (historyBlocks + recentBlocks), 0.0f);
    reset();
}

void DrumLevelEngine::reset()
{
    for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
    std::fill (history.begin(), history.end(), 0.0f);
    std::fill (hfHistory.begin(), hfHistory.end(), 0.0f);
    std::fill (std::begin (prevSample), std::end (prevSample), 0.0f);
    tIn = 0;
    detPeak = detHf = 0.0f; detCount = 0; blockIndex = 0; historyPos = 0;
    lastOnsetBlock = -1000000;
    pendingActive = false; pendingBlocksLeft = 0; pendingPeak = 0.0f;
    evRead = evWrite = 0;
    gain = rampFrom = rampTo = 1.0f;
    rampPos = rampTotal = 0;
    markPending = false;
    dispIn = dispOut = 0.0f; dispBlock = -1; dispHit = 0;
    lastAppliedGain = 1.0f;
    currentGainDb = 0.0f;
    recentCount = recentPos = 0;
}

float DrumLevelEngine::autoTargetFor (float peakDb)
{
    recentPeaks[recentPos] = peakDb;
    recentPos = (recentPos + 1) % autoHistory;
    recentCount = std::min (recentCount + 1, autoHistory);

    float sorted[autoHistory];
    std::copy (recentPeaks, recentPeaks + recentCount, sorted);
    std::sort (sorted, sorted + recentCount, [] (float a, float b) { return a > b; });
    const int top = std::max (1, recentCount / 4);
    float sum = 0.0f;
    for (int i = 0; i < top; ++i) sum += sorted[i];
    return sum / (float) top;
}

//==============================================================================
void DrumLevelEngine::finalizePending (const Settings& s)
{
    pendingActive = false;
    Event e = pending;
    e.peakDb = gainToDb (pendingPeak);
    if (e.peakDb < s.thresholdDb)
    {
        e.ignored = true;
        e.gainDb = 0.0f;
        e.gain = 1.0f;
    }
    else
    {
        // AUTO: send every hit to the level of the loud ones, so the soft hits come up and the
        // loud ones barely move. NIVEL then only trims the whole thing up or down (0 dB = as is).
        float target = s.targetDb;
        if (s.autoTarget) target = autoTargetFor (e.peakDb) + s.autoTrimDb;
        targetNowDb.store (target, std::memory_order_relaxed);
        float g = (target - e.peakDb) * std::clamp (s.amount, 0.0f, 1.0f);
        g = std::clamp (g, -s.rangeDb, s.rangeDb);
        e.gainDb = g;
        e.gain = dbToGain (g);
    }
    e.rampStart = e.onset - 2 * blockLen - rampLen;
#ifdef DL_DEBUG
    std::printf ("  [det] onset %.1f ms peak %.1f gain %.1f %s\n", 1000.0 * e.onset / sr, e.peakDb, e.gainDb, e.ignored ? "ign" : "");
#endif

    const int next = (evWrite + 1) % maxEvents;
    if (next != evRead) { events[evWrite] = e; evWrite = next; }
}

void DrumLevelEngine::endDetectorBlock (float bp, float hf, const Settings& s)
{
    const int H = (int) history.size();
    auto ago = [&] (const std::vector<float>& v, int age) { return v[(size_t) ((historyPos - age + 2 * H) % H)]; };

    // What was sounding before (leaving out the last couple of blocks, where an attack that takes
    // a moment to build may already have started).
    float ref = 0.0f, refHf = 0.0f;
    for (int age = recentBlocks + 1; age <= H; ++age) ref = std::max (ref, ago (history, age));
    for (int age = recentBlocks + 1; age <= recentBlocks + hfHistoryBlocks; ++age) refHf = std::max (refHf, ago (hfHistory, age));

    // Quietest thing worth looking at: 18 dB under the threshold (ghost notes still get seen,
    // so they can be recognised and left alone), never below -70 dBFS.
    const float floorLin = dbToGain (std::max (-70.0f, s.thresholdDb - 18.0f));
    // A new hit either rises 3.5 dB over what was sounding, or (when it lands on the ringing tail
    // of the previous one) shows up as a jump in the "edge" of the sound: the stick attack.
    const bool rises = bp > floorLin && (bp > 1.5f * ref || hf > 2.0f * refHf);
    const auto sinceOnset = blockIndex - lastOnsetBlock;

    auto startHit = [&]
    {
        // The hit starts at the first of the last few blocks that already rose over what was
        // sounding before, so the volume move ends before its very first sample.
        std::int64_t first = blockIndex;
        float pk = bp;
        for (int age = recentBlocks; age >= 1; --age)
        {
            const float v = ago (history, age);
            if (blockIndex - age > lastOnsetBlock + 2 && v > 0.5f * floorLin
                && (v > 1.12f * ref || ago (hfHistory, age) > 1.3f * refHf))
            {
                first = blockIndex - age;
                for (int a2 = age; a2 >= 1; --a2) pk = std::max (pk, ago (history, a2));
                break;
            }
        }
        pending.onset = first * blockLen;
        pendingPeak = pk;
        pendingBlocksLeft = measureBlocks - 1 - (int) (blockIndex - first);
        lastOnsetBlock = blockIndex;
    };

    if (pendingActive && sinceOnset >= 5 && sinceOnset < minGapBlocks
        && pendingPeak < dbToGain (s.thresholdDb) && bp > 4.0f * pendingPeak && rises)
    {
        // Something faint came first (too soft to count) and the real hit lands a moment later:
        // the hit starts here instead.
        startHit();
    }
    else if (rises && sinceOnset >= minGapBlocks)
    {
        if (pendingActive) finalizePending (s);
        pendingActive = true;
        pending = Event();
        startHit();
    }
    else if (pendingActive)
    {
        pendingPeak = std::max (pendingPeak, bp);
        if (--pendingBlocksLeft <= 0) finalizePending (s);
    }

    history[(size_t) historyPos] = bp;
    hfHistory[(size_t) historyPos] = hf;
    historyPos = (historyPos + 1) % H;
    ++blockIndex;
}

DrumLevelEngine::Timeline::Timeline()
    : in (new std::atomic<std::uint16_t>[maxBlocks]), out (new std::atomic<std::uint16_t>[maxBlocks]),
      gainCentiDb (new std::atomic<std::int16_t>[maxBlocks]), hit (new std::atomic<std::uint8_t>[maxBlocks])
{
    clear();
}

void DrumLevelEngine::Timeline::clear()
{
    for (int i = 0; i < maxBlocks; ++i)
    {
        in[i].store (0, std::memory_order_relaxed);
        out[i].store (0, std::memory_order_relaxed);
        gainCentiDb[i].store (0, std::memory_order_relaxed);
        hit[i].store (0, std::memory_order_relaxed);
    }
    version.fetch_add (1);
}

std::uint16_t DrumLevelEngine::Timeline::encode (float lin) noexcept
{
    if (lin <= 1.0e-5f) return 1;   // silence, but recorded
    const float db = 20.0f * std::log10 (lin);
    return (std::uint16_t) std::clamp ((int) std::lround ((db + 100.0f) * 500.0f), 2, 65535);
}

float DrumLevelEngine::Timeline::decode (std::uint16_t c) noexcept
{
    if (c <= 1) return 0.0f;
    return std::pow (10.0f, ((float) c / 500.0f - 100.0f) / 20.0f);
}

void DrumLevelEngine::flushDisplayBlock()
{
    if (dispBlock >= 0 && dispBlock < Timeline::maxBlocks)
    {
        const auto i = (size_t) dispBlock;
        timeline.in[i].store (Timeline::encode (dispIn), std::memory_order_relaxed);
        timeline.out[i].store (Timeline::encode (dispOut), std::memory_order_relaxed);
        timeline.gainCentiDb[i].store ((std::int16_t) std::clamp ((int) std::lround (gainToDb (gain) * 100.0f), -9000, 9000),
                                       std::memory_order_relaxed);
        timeline.hit[i].store (dispHit, std::memory_order_relaxed);
        timeline.version.fetch_add (1, std::memory_order_release);
    }
    dispIn = dispOut = 0.0f;
    dispHit = 0;
}

//==============================================================================
void DrumLevelEngine::process (float* const* ch, int numChannels, int numSamples, const Settings& s,
                               std::int64_t songStart)
{
    const int nc = std::min (numChannels, channelsPrepared);
    if (nc <= 0) return;

    for (int i = 0; i < numSamples; ++i)
    {
        // --- detector, on the incoming (not yet delayed) audio, stereo linked
        float a = 0.0f, e = 0.0f;
        for (int c = 0; c < nc; ++c)
        {
            const float x = ch[c][i];
            a = std::max (a, std::abs (x));
            if (c < 8) { e = std::max (e, std::abs (x - prevSample[c])); prevSample[c] = x; }
        }
        detPeak = std::max (detPeak, a);
        detHf = std::max (detHf, e);
        if (++detCount >= blockLen)
        {
            endDetectorBlock (detPeak, detHf, s);
            detPeak = detHf = 0.0f;
            detCount = 0;
        }

        // --- screen: file each millisecond under its place in the song (nothing while stopped)
        const bool onSong = songStart != noSong && songStart + i >= 0;
        if (onSong)
        {
            const std::int64_t b = (songStart + i) / blockLen;
            if (b != dispBlock) { flushDisplayBlock(); dispBlock = b; }
        }
        else if (dispBlock >= 0)
        {
            flushDisplayBlock();
            dispBlock = -1;
        }

        // --- output side: the audio from 'latency' samples ago
        const std::int64_t tOut = tIn - latency;

        while (evRead != evWrite && events[evRead].rampStart <= tOut)
        {
            const Event& e = events[evRead];
            if (! e.ignored)
            {
                rampFrom = gain;
                rampTo = e.gain;
                rampTotal = (int) std::max<std::int64_t> (1, rampLen - (tOut - e.rampStart));
                rampPos = 0;
                lastAppliedGain = e.gain;
            }
            mark = e;
            markPending = true;
            evRead = (evRead + 1) % maxEvents;
        }
        if (rampPos < rampTotal)
        {
            ++rampPos;
            gain = rampFrom + (rampTo - rampFrom) * (float) rampPos / (float) rampTotal;
        }
        if (markPending && tOut >= mark.onset)
        {
            markPending = false;
            dispHit = (std::uint8_t) (mark.ignored ? HitKind::ignored : HitKind::leveled);
            lastHitDb = mark.peakDb;
            if (mark.ignored) hitsIgnored.fetch_add (1, std::memory_order_relaxed);
            else { lastGainDb = mark.gainDb; hitsLeveled.fetch_add (1, std::memory_order_relaxed); }
        }

        const float g = s.bypassGain ? 1.0f : gain;
        const int w = (int) (tIn & delayMask);
        const int r = (int) ((tIn - latency) & delayMask);
        float inPk = 0.0f, outPk = 0.0f;
        for (int c = 0; c < nc; ++c)
        {
            auto& d = delay[(size_t) c];
            d[(size_t) w] = ch[c][i];
            const float delayed = tOut >= 0 ? d[(size_t) r] : 0.0f;
            const float out = delayed * g;
            ch[c][i] = out;
            inPk = std::max (inPk, std::abs (delayed));
            outPk = std::max (outPk, std::abs (out));
        }
        ++tIn;

        if (onSong)
        {
            dispIn = std::max (dispIn, inPk);
            dispOut = std::max (dispOut, outPk);
        }
    }
    currentGainDb.store (s.bypassGain ? 0.0f : gainToDb (gain), std::memory_order_relaxed);
}
