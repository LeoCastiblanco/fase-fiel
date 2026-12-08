#include "CleanEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace CleanEngine
{
namespace
{
    float percentile (std::vector<float> v, double p)
    {
        if (v.empty()) return -100.0f;
        const size_t k = (size_t) juce::jlimit (0.0, (double) v.size() - 1.0, p * (double) (v.size() - 1));
        std::nth_element (v.begin(), v.begin() + (long) k, v.end());
        return v[k];
    }

    struct Prepared
    {
        const LevelEngine::Analysis* a = nullptr;
        int n = 0;
        double fs = LevelEngine::hopSeconds;   // seconds per frame
        float floorDb = -90.0f, refDb = -20.0f, peakDb = -10.0f, openDb = -60.0f, closeDb = -64.0f;
        bool voiceLike = false;
        std::vector<std::uint8_t> active;       // raw "something there"
        std::vector<std::pair<int, int>> runs;  // raw active runs
        struct Event { int start = 0, end = 0; float rel = 0.0f; double onset = 0.0; float voicedShare = 0.0f; };
        std::vector<Event> events;              // every hit / note start, up to the next one

        float loudAtTime (double t) const noexcept
        {
            const int f = (int) std::floor (t / fs);
            if (f < 0 || f >= n) return -120.0f;
            return a->loud[(size_t) f];
        }
    };

    int framesFor (double ms, double fs) { return juce::jmax (0, (int) std::lround (ms * 0.001 / fs)); }

    void prepare (Prepared& p, const Settings& s)
    {
        const auto& a = *p.a;
        p.n = (int) a.loud.size();
        p.fs = frameSeconds (a);
        if (p.n == 0) return;
        // Noise floor from the frames that have anything at all: digital silence (the empty
        // start of a consolidated clip, a gap in a capture) is not the room's noise.
        {
            std::vector<float> heard;
            heard.reserve (a.loud.size());
            for (float l : a.loud) if (l > -105.0f) heard.push_back (l);
            p.floorDb = heard.size() > 20 ? percentile (heard, 0.05) : percentile (a.loud, 0.05);
        }
        p.peakDb = percentile (a.loud, 0.999);
        // Typical level: the engine's voice level when there is voice, otherwise the
        // loud part of the track.
        int voiced = 0, notSilent = 0;
        for (int f = 0; f < p.n; ++f)
        {
            if (a.kind.size() == a.loud.size() && a.kind[(size_t) f] != LevelEngine::silence) ++notSilent;
            if (a.kind.size() == a.loud.size() && a.kind[(size_t) f] == LevelEngine::voiced) ++voiced;
        }
        p.voiceLike = notSilent > 40 && voiced > 0.45 * notSilent;
        p.refDb = p.voiceLike ? a.referenceDb : percentile (a.loud, 0.90);
        // Same idea as LACH Level's silence line: just above the noise, but never so low that
        // a very clean recording keeps its hum, nor so high that soft playing is lost.
        const float autoDb = juce::jmax (juce::jmin (p.floorDb + 9.0f, p.refDb - 30.0f), p.refDb - 45.0f, -78.0f);
        // ... and always clearly above the noise itself (with the 4 dB of hysteresis below).
        const float autoDbSafe = juce::jmax (autoDb, p.floorDb + 8.0f);
        p.openDb = autoDbSafe + s.thresholdDb;
        p.closeDb = p.openDb - 4.0f;

        p.active.assign ((size_t) p.n, 0);
        bool on = false;
        for (int f = 0; f < p.n; ++f)
        {
            const float l = a.loud[(size_t) f];
            on = on ? l >= p.closeDb : l >= p.openDb;
            p.active[(size_t) f] = on ? 1 : 0;
        }
        // Tiny blips (a click, a chair) shorter than 25 ms that never get really loud: not sound.
        const int blip = framesFor (25.0, p.fs);
        for (int f = 0; f < p.n;)
        {
            if (! p.active[(size_t) f]) { ++f; continue; }
            int e = f;
            float mx = -200.0f;
            while (e < p.n && p.active[(size_t) e]) mx = juce::jmax (mx, a.loud[(size_t) e++]);
            if (e - f < blip && mx < p.openDb + 10.0f)
                std::fill (p.active.begin() + f, p.active.begin() + e, (std::uint8_t) 0);
            else
                p.runs.push_back ({ f, e });
            f = e;
        }

        // Events: each run is cut at every sudden rise (a new hit or note: +6 dB within 15 ms,
        // at least 30 ms after the previous one).
        const int minGap = juce::jmax (1, framesFor (30.0, p.fs));
        for (auto [rs, re] : p.runs)
        {
            int start = rs;
            auto finish = [&] (int s0, int e0)
            {
                Prepared::Event ev;
                ev.start = s0; ev.end = e0; ev.onset = s0 * p.fs;
                float mx = -200.0f;
                int voiced = 0;
                for (int f = s0; f < e0; ++f)
                {
                    mx = juce::jmax (mx, a.loud[(size_t) f]);
                    if (a.kind.size() == a.loud.size() && a.kind[(size_t) f] == LevelEngine::voiced) ++voiced;
                }
                ev.rel = mx - p.peakDb;
                ev.voicedShare = (float) voiced / (float) juce::jmax (1, e0 - s0);
                p.events.push_back (ev);
            };
            for (int f = rs + 3; f < re; ++f)
            {
                const float before = juce::jmin (a.loud[(size_t) f - 1], juce::jmin (a.loud[(size_t) f - 2], a.loud[(size_t) f - 3]));
                if (a.loud[(size_t) f] - before >= 6.0f && f - start >= minGap)
                {
                    finish (start, f);
                    start = f;
                }
            }
            finish (start, re);
        }
    }

    /** Frames of track 'me' that are only the leak of another instrument: a hit or note
        that starts at the same moment (within 20 ms: sound reaches the other mic in a few ms)
        as a much stronger one on another track, and is quiet against this track's own
        loudest moments. Sung (pitched) notes on a voice track are never taken as bleed. */
    std::vector<std::uint8_t> findBleed (const std::vector<Prepared>& all, int me, float strength)
    {
        const auto& p = all[(size_t) me];
        std::vector<std::uint8_t> out ((size_t) p.n, 0);
        if (strength <= 0.001f || all.size() < 2) return out;
        const float cut = -40.0f + 34.0f * juce::jlimit (0.0f, 1.0f, strength); // 50 % -> -23 dB under its loudest
        for (const auto& ev : p.events)
        {
            if (ev.rel >= cut) continue;
            if (p.voiceLike && ev.voicedShare > 0.3f) continue;
            bool leak = false;
            for (int o = 0; o < (int) all.size() && ! leak; ++o)
            {
                if (o == me) continue;
                const auto& q = all[(size_t) o];
                auto it = std::lower_bound (q.events.begin(), q.events.end(), ev.onset - 0.02,
                                            [] (const Prepared::Event& e, double t) { return e.onset < t; });
                for (; it != q.events.end() && it->onset <= ev.onset + 0.02; ++it)
                    if (it->rel > ev.rel + 10.0f && it->rel > cut) { leak = true; break; }
            }
            if (leak)
            {
                for (int f = ev.start; f < ev.end; ++f) out[(size_t) f] = 1;
                out[(size_t) ev.start] = 2; // marks where each leaked hit starts (for the count)
            }
        }
        return out;
    }
}

std::vector<Result> compute (const std::vector<TrackInput>& tracks, const Settings& s)
{
    std::vector<Prepared> prep (tracks.size());
    for (size_t i = 0; i < tracks.size(); ++i)
    {
        prep[i].a = tracks[i].analysis;
        if (prep[i].a != nullptr && prep[i].a->loud.size() > 0) prepare (prep[i], s);
    }

    std::vector<Result> out (tracks.size());
    for (size_t ti = 0; ti < tracks.size(); ++ti)
    {
        auto& p = prep[ti];
        auto& r = out[ti];
        const int n = p.n;
        if (n == 0) continue;
        const auto& a = *p.a;
        r.voiceLike = p.voiceLike;
        r.openDb = p.openDb;
        r.autoDb = p.openDb - s.thresholdDb;
        r.state.assign ((size_t) n, quiet);

        // 1-2. Sound, minus bleed.
        const auto bleedMask = findBleed (prep, (int) ti, s.bleed);
        std::vector<std::uint8_t> keep ((size_t) n, 0);
        for (int f = 0; f < n; ++f)
        {
            if (! p.active[(size_t) f]) continue;
            if (bleedMask[(size_t) f]) r.state[(size_t) f] = bleed;
            else keep[(size_t) f] = 1;
        }
        // Leftover crumbs of a leaked hit (shorter than 15 ms between bleed): not sound either.
        const int crumb = framesFor (15.0, p.fs);
        for (int f = 0; f < n;)
        {
            if (! keep[(size_t) f]) { ++f; continue; }
            int e = f;
            while (e < n && keep[(size_t) e]) ++e;
            const bool besideBleed = (f > 0 && bleedMask[(size_t) f - 1]) || (e < n && bleedMask[(size_t) e]);
            if (e - f <= crumb && besideBleed)
                for (int j = f; j < e; ++j) { keep[(size_t) j] = 0; r.state[(size_t) j] = bleed; }
            f = e;
        }
        for (int f = 0; f < n; ++f) r.bleeds += bleedMask[(size_t) f] == 2 ? 1 : 0;

        // 3. Natural decay, COLA hold, ANTES margin.
        const int pre = framesFor (s.preMs, p.fs), hold = framesFor (s.tailMs, p.fs);
        const int maxDecay = framesFor (3000.0, p.fs);
        const float decayFloor = juce::jmax (p.floorDb + 5.0f, p.closeDb - 20.0f);
        std::vector<std::uint8_t> ext ((size_t) n, 0);
        for (int f = 0; f < n;)
        {
            if (! keep[(size_t) f]) { ++f; continue; }
            int e = f;
            while (e < n && keep[(size_t) e]) ++e;
            int end = e;
            while (end < n && end - e < maxDecay && ! keep[(size_t) end]
                   && a.loud[(size_t) end] > decayFloor
                   && a.loud[(size_t) end] <= a.loud[(size_t) end - 1] + 1.5f)
                ++end;
            end = juce::jmin (n, end + hold);
            const int start = juce::jmax (0, f - pre);
            for (int j = start; j < end; ++j) ext[(size_t) j] = 1;
            f = e;
        }

        // 4. Short pauses stay.
        const int join = framesFor (s.joinMs, p.fs);
        for (int f = 0; f < n;)
        {
            if (ext[(size_t) f]) { ++f; continue; }
            int e = f;
            while (e < n && ! ext[(size_t) e]) ++e;
            if (f > 0 && e < n && e - f < join)
                for (int j = f; j < e; ++j) ext[(size_t) j] = 1;
            f = e;
        }
        for (int f = 0; f < n; ++f)
            if (ext[(size_t) f]) r.state[(size_t) f] = sound;
            else if (r.state[(size_t) f] != bleed) r.state[(size_t) f] = quiet;

        std::vector<float> target ((size_t) n, 0.0f);
        for (int f = 0; f < n; ++f) target[(size_t) f] = r.state[(size_t) f] == sound ? 1.0f : 0.0f;

        // 5. Breaths, on voice tracks only. The last ANTES before the next word stays, so the
        //    start of the word is never cut.
        if (s.breaths > 0 && p.voiceLike)
        {
            for (const auto& seg : a.segments)
            {
                if (! seg.breath) continue;
                int b0 = juce::jmax (0, seg.start), b1 = juce::jmin (n, seg.end);
                const bool wordAfter = b1 < n && a.kind[(size_t) juce::jmin (n - 1, b1)] == LevelEngine::voiced;
                if (wordAfter) b1 = juce::jmax (b0, b1 - juce::jmax (1, pre / 2));
                if (b1 - b0 < 2) continue;
                bool any = false;
                for (int f = b0; f < b1; ++f)
                    if (r.state[(size_t) f] == sound)
                    {
                        r.state[(size_t) f] = breath;
                        target[(size_t) f] = s.breaths == 1 ? lowerBreathGain : 0.0f;
                        any = true;
                    }
                if (any) ++r.breaths;
            }
        }

        // 6. Hand edits, in the order they were made.
        if (tracks[ti].overrides != nullptr)
            for (const auto& o : *tracks[ti].overrides)
            {
                const int f0 = juce::jlimit (0, n, (int) std::lround (o.start / p.fs));
                const int f1 = juce::jlimit (0, n, (int) std::lround (o.end / p.fs));
                for (int f = f0; f < f1; ++f)
                {
                    r.state[(size_t) f] = o.keep ? userKeep : userCut;
                    target[(size_t) f] = o.keep ? 1.0f : 0.0f;
                }
            }

        // Fades: inside each sounding piece, a short fade in (within the ANTES margin) and a
        // fade out (within the COLA hold), so no cut ever clicks.
        const int fadeIn = juce::jlimit (1, 4, pre / 2);
        const int fadeOut = juce::jlimit (1, 20, hold / 2);
        r.gain = target;
        for (int f = 0; f < n;)
        {
            if (target[(size_t) f] <= 0.0f) { ++f; continue; }
            int e = f;
            while (e < n && target[(size_t) e] > 0.0f) ++e;
            ++r.pieces;
            const bool hand = r.state[(size_t) f] == userKeep;
            const int fi = juce::jmin (hand ? 1 : fadeIn, (e - f) / 2);
            const int fo = juce::jmin (hand ? 2 : fadeOut, (e - f) / 2);
            if (f > 0)
                for (int k = 0; k < fi; ++k) r.gain[(size_t) (f + k)] *= (float) (k + 1) / (float) (fi + 1);
            if (e < n)
                for (int k = 0; k < fo; ++k) r.gain[(size_t) (e - 1 - k)] *= (float) (k + 1) / (float) (fo + 1);
            f = e;
        }
        // Lowered breaths: glide in and out over 10 ms instead of jumping.
        for (int f = 1; f + 1 < n; ++f)
            if (target[(size_t) f] > 0.0f && target[(size_t) f] != target[(size_t) f - 1] && target[(size_t) f - 1] > 0.0f)
                r.gain[(size_t) f] = 0.5f * (target[(size_t) f] + target[(size_t) f - 1]);
    }
    return out;
}

void runAround (const Result& r, int frame, int& start, int& end)
{
    const int n = (int) r.state.size();
    start = end = juce::jlimit (0, juce::jmax (0, n - 1), frame);
    if (n == 0) return;
    const bool on = r.gain[(size_t) start] > 0.0f;
    while (start > 0 && (r.gain[(size_t) start - 1] > 0.0f) == on) --start;
    while (end < n && (r.gain[(size_t) end] > 0.0f) == on) ++end;
}
}
