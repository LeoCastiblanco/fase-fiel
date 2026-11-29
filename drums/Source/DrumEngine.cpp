#include "DrumEngine.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace DrumEngine
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;

        int64 roundToInt64 (double v) { return (int64) std::llround (v); }

        // Fixed timings (seconds).
        constexpr double preRollSeconds = 0.005;      // cut this long before the hit
        constexpr double crossfadeSeconds = 0.004;    // length of each crossfade
        constexpr double minMoveSeconds = 0.0003;     // closer than this to the grid: no cut
        constexpr double minSegmentSeconds = 0.015;   // shortest piece allowed
        constexpr double protectAttackSeconds = 0.010; // a gap fill never reuses this much of the previous attack
    }

    int64 Grid::nearestOn (int64 sample, bool triplet) const
    {
        const double step = stepQuarters (triplet);
        const double ppq = ppqAt ((double) sample);
        const double q = std::round (ppq / step) * step;
        return roundToInt64 (sampleAtPpq (q));
    }

    int64 Grid::nearestStep (int64 sample) const
    {
        return nearestOn (sample, feel == 1);
    }

    bool EditMap::isTripletWindow (int64 w) const
    {
        return std::binary_search (tripletWindows.begin(), tripletWindows.end(), w);
    }

    size_t EditMap::segmentAt (int64 t) const
    {
        if (segments.empty()) return 0;
        // Last segment with start <= t.
        auto it = std::upper_bound (segments.begin(), segments.end(), t,
                                    [] (int64 v, const Segment& s) { return v < s.start; });
        if (it == segments.begin()) return 0;
        return (size_t) (it - segments.begin() - 1);
    }

    //==============================================================================
    std::vector<Onset> detectOnsets (const float* x, int64 length, double sr, const DetectSettings& s)
    {
        std::vector<Onset> result;
        if (x == nullptr || length <= 0) return result;

        const int hop = std::max (8, (int) std::lround (sr * 0.0007)); // ~0.7 ms frames
        const int64 frames = length / hop;
        if (frames < 16) return result;

        // Energy per frame (dB).
        std::vector<float> db ((size_t) frames);
        float loudest = -200.0f;
        for (int64 f = 0; f < frames; ++f)
        {
            double e = 0.0;
            const float* p = x + f * hop;
            for (int i = 0; i < hop; ++i) e += (double) p[i] * p[i];
            const float v = (float) (10.0 * std::log10 (e / hop + 1.0e-12));
            db[(size_t) f] = v;
            loudest = std::max (loudest, v);
        }
        if (loudest < -80.0f) return result; // silence

        // A hit: energy jumps well above what was there 3..14 ms before, and the hit
        // itself (next ~10 ms) is within range of the loudest hit.
        const int backNear = std::max (2, (int) std::lround (0.003 * sr / hop));
        const int backFar  = std::max (backNear + 2, (int) std::lround (0.014 * sr / hop));
        const int ahead    = std::max (2, (int) std::lround (0.010 * sr / hop));
        const float floorDb = loudest - s.rangeDb;

        std::vector<float> rise ((size_t) frames, 0.0f);
        for (int64 f = backFar; f + ahead < frames; ++f)
        {
            float before = -200.0f;
            for (int64 k = f - backFar; k <= f - backNear; ++k) before = std::max (before, db[(size_t) k]);
            float peak = -200.0f;
            for (int64 k = f; k < f + ahead; ++k) peak = std::max (peak, db[(size_t) k]);
            if (peak < floorDb) continue;
            // The jump over the next ~2 ms (a hit landing on the tail of the previous one can
            // need a couple of frames to show).
            const float now = std::max ({ db[(size_t) f], db[(size_t) f + 1], db[(size_t) f + 2] });
            const float r = now - std::max (before, floorDb - 12.0f);
            rise[(size_t) f] = r;
        }

        const int64 minGap = (int64) std::lround (s.minGapSeconds * sr);
        int64 lastOnset = std::numeric_limits<int64>::min() / 2;

        for (int64 f = backFar; f + ahead < frames; ++f)
        {
            const float r = rise[(size_t) f];
            if (r < s.riseDb) continue;
            // First frame of the jump: keep the local maximum of the rise nearby.
            bool isMax = true;
            for (int64 k = std::max<int64> (0, f - 3); k <= std::min (frames - 1, f + 3); ++k)
                if (rise[(size_t) k] > r || (rise[(size_t) k] == r && k < f)) { isMax = false; break; }
            if (! isMax) continue;

            // Refine to the sample: find the peak of the attack, then walk back to where
            // the waveform first rises clearly above what was there before.
            const int64 frameStart = f * hop;
            const int64 searchStart = std::max<int64> (0, frameStart - 3 * hop);
            const int64 searchEnd = std::min (length, frameStart + (int64) (0.008 * sr));
            int64 peakPos = frameStart;
            float peakAbs = 0.0f;
            for (int64 i = searchStart; i < searchEnd; ++i)
                if (std::abs (x[i]) > peakAbs) { peakAbs = std::abs (x[i]); peakPos = i; }
            if (peakAbs <= 0.0f) continue;

            float pre = 0.0f;
            const int64 preStart = std::max<int64> (0, frameStart - (int64) (0.008 * sr));
            const int64 preEnd = std::max<int64> (preStart, frameStart - 2 * hop);
            for (int64 i = preStart; i < preEnd; ++i) pre = std::max (pre, std::abs (x[i]));
            const float threshold = std::min (0.7f * peakAbs, std::max (0.3f * peakAbs, 1.5f * pre));

            int64 onset = peakPos;
            for (int64 i = searchStart; i <= peakPos; ++i)
                if (std::abs (x[i]) >= threshold) { onset = i; break; }
            // Back to where that first swing of the attack starts rising.
            for (int64 limit = std::max (searchStart, onset - (int64) (0.002 * sr));
                 onset > limit && x[onset - 1] * x[onset] > 0.0f
                 && std::abs (x[onset]) - std::abs (x[onset - 1]) > 0.005f * peakAbs;)   // still clearly rising
                --onset;

            // Strength = the first ~1.5 ms only, so a soft hit (bleed) right before a loud one
            // does not borrow the loud one's level.
            const int64 strengthFrames = std::max<int64> (2, (int64) std::lround (0.0015 * sr / hop));
            float peak = -200.0f;
            for (int64 k = f; k < std::min (frames, f + strengthFrames); ++k) peak = std::max (peak, db[(size_t) k]);
            if (onset - lastOnset < minGap)
            {
                // Two hits very close together: keep the clearly stronger one (a snare hit
                // right after hi-hat bleed is the snare, not the bleed).
                if (! result.empty() && peak - loudest > result.back().strengthDb + 6.0f)
                {
                    result.back() = { onset, peak - loudest };
                    lastOnset = onset;
                }
                continue;
            }
            result.push_back ({ onset, peak - loudest });
            lastOnset = onset;
        }
        return result;
    }

    std::vector<Onset> mergeOnsets (const std::vector<std::vector<Onset>>& perTrack, double sr, double windowSeconds)
    {
        std::vector<Onset> all;
        for (auto& t : perTrack) all.insert (all.end(), t.begin(), t.end());
        std::sort (all.begin(), all.end(), [] (const Onset& a, const Onset& b) { return a.pos < b.pos; });

        const int64 window = (int64) std::lround (windowSeconds * sr);
        std::vector<Onset> out;
        for (size_t i = 0; i < all.size();)
        {
            // One drum reaches its own close mic first and loudest; the other mics get it
            // later and quieter (bleed). So the strongest of the cluster gives the time.
            Onset o = all[i];
            size_t j = i + 1;
            while (j < all.size() && all[j].pos - all[i].pos <= window)
            {
                if (all[j].strengthDb > o.strengthDb) o = all[j];
                ++j;
            }
            out.push_back (o);
            i = j;
        }
        return out;
    }

    //==============================================================================
    Activity makeActivity (int64 start, int64 end, int hop)
    {
        Activity a;
        a.start = start;
        a.hop = std::max (1, hop);
        a.env.assign ((size_t) std::max<int64> (0, (end - start) / a.hop + 1), 0.0f);
        return a;
    }

    void addTrackActivity (Activity& a, const std::function<float (int64)>& read)
    {
        std::vector<float> e (a.env.size(), 0.0f);
        float prev = read (a.start - 1), loudest = 0.0f;
        for (size_t f = 0; f < e.size(); ++f)
        {
            double sum = 0.0;
            const int64 base = a.start + (int64) f * a.hop;
            for (int i = 0; i < a.hop; ++i)
            {
                const float v = read (base + i);
                const float d = v - prev;
                sum += (double) d * d;
                prev = v;
            }
            e[f] = (float) sum;
            loudest = std::max (loudest, e[f]);
        }
        if (loudest <= 0.0f) return;
        for (size_t f = 0; f < e.size(); ++f) a.env[f] += e[f] / loudest;
    }

    void chooseCuts (std::vector<Onset>& onsets, const Activity& a, double sr)
    {
        const int64 earliest = (int64) std::lround (0.020 * sr), latest = (int64) std::lround (0.002 * sr);
        const int64 preferred = (int64) std::lround (preRollSeconds * sr);
        const int64 xf = std::max<int64> (16, (int64) std::lround (crossfadeSeconds * sr));
        const int64 before = xf + (int64) std::lround (0.006 * sr), after = (int64) std::lround (0.001 * sr);
        const int64 keepAway = (int64) std::lround (0.010 * sr);
        const int step = std::max (1, a.hop / 2);

        int64 previous = std::numeric_limits<int64>::min() / 2;
        for (auto& o : onsets)
        {
            const int64 ref = (o.lead > 0 && o.lead < o.pos) ? o.lead : o.pos;
            const int64 lo = std::max (ref - earliest, previous + keepAway);
            const int64 hi = ref - latest;
            int64 best = std::max (ref - preferred, previous + keepAway);
            if (lo < hi)
            {
                double bestCost = 1.0e30;
                for (int64 c = lo; c <= hi; c += step)
                {
                    double cost = 0.0;
                    for (int64 t = c - before; t < c + after; t += a.hop) cost += a.at (t);
                    // A small preference for the usual 5 ms (when it is equally quiet).
                    cost += 0.002 * (double) std::abs (c - (ref - preferred)) / (double) preferred;
                    if (cost < bestCost) { bestCost = cost; best = c; }
                }
            }
            o.cut = best;
            previous = o.pos;
        }
    }

    void addLeadingHits (std::vector<Onset>& onsets, const std::vector<std::vector<Onset>>& others, double sr)
    {
        const int64 reach = (int64) std::lround (0.045 * sr);     // how early a companion hit may start
        const int64 clear = (int64) std::lround (0.015 * sr);     // and still be after the previous hit
        const int64 tooClose = (int64) std::lround (0.0015 * sr); // same attack, just bleed
        int64 previous = std::numeric_limits<int64>::min() / 2;
        for (auto& o : onsets)
        {
            const int64 lo = std::max (o.pos - reach, previous + clear);
            int64 lead = 0;
            for (auto& track : others)
            {
                auto it = std::lower_bound (track.begin(), track.end(), lo,
                                            [] (const Onset& a, int64 v) { return a.pos < v; });
                for (; it != track.end() && it->pos < o.pos - tooClose; ++it)
                    if (it->strengthDb >= -24.0f && (lead == 0 || it->pos < lead))
                        lead = it->pos;
            }
            o.lead = lead;
            previous = o.pos;
        }
    }

    //==============================================================================
    EditMap buildMap (const std::vector<Onset>& onsets, const Grid& grid, float amount,
                      int64 regionStart, int64 regionEnd, double sr, const ManualTargets* manual)
    {
        EditMap m;
        m.regionStart = regionStart;
        m.regionEnd = regionEnd;
        m.sampleRate = sr;
        m.grid = grid;
        m.amount = amount;
        m.crossfade = std::max (16, (int) std::lround (crossfadeSeconds * sr));
        m.segments.push_back ({ std::numeric_limits<int64>::min(), 0 });

        const int64 pre = (int64) std::lround (preRollSeconds * sr);
        const int minMove = std::max (1, (int) std::lround (minMoveSeconds * sr));
        const int64 minSeg = std::max<int64> (2 * m.crossfade + 8, (int64) std::lround (minSegmentSeconds * sr));
        const int64 protect = (int64) std::lround (protectAttackSeconds * sr);
        const double maxShift = grid.samplesPerQuarter() * grid.stepQuarters (grid.feel == 1) * 0.5 + 1.0;

        // AUTO: for every beat, was it played straight or as triplets? Whichever grid the
        // hits of that beat sit closer to (triplets must be clearly closer, so a slightly
        // loose straight beat stays straight).
        if (grid.feel == 2)
        {
            struct Cost { double straight = 0.0, triplet = 0.0; int n = 0, tripletHits = 0, straightHits = 0; };
            const double stepS = grid.stepQuarters (false);
            std::map<int64, Cost> costs;
            const double spq = grid.samplesPerQuarter();
            for (auto& o : onsets)
            {
                if (o.strengthDb < -24.0f || o.pos < regionStart || o.pos >= regionEnd) continue;
                const double ppq = grid.ppqAt ((double) o.pos);
                const auto ds = (double) (o.pos - grid.nearestOn (o.pos, false)) / spq;
                const auto dt = (double) (o.pos - grid.nearestOn (o.pos, true)) / spq;
                auto& c = costs[grid.windowOf (ppq + grid.stepQuarters (true) * 0.5)];
                c.straight += ds * ds;
                c.triplet += dt * dt;
                ++c.n;
                // Clear evidence: right on one grid and clearly off the other.
                if (std::abs (dt) < 0.10 * stepS && std::abs (ds) > 0.22 * stepS) ++c.tripletHits;
                if (std::abs (ds) < 0.10 * stepS && std::abs (dt) > 0.22 * stepS) ++c.straightHits;
            }
            // A beat with only on-beat hits says nothing (both grids fit it): it takes the feel
            // of the beats around it when they agree, otherwise it stays straight.
            std::vector<std::pair<int64, int>> verdict;   // 1 triplet, 0 straight, -1 can't tell
            for (auto& [w, c] : costs)
            {
                if (c.n == 0) continue;
                const bool undecided = std::abs (c.straight - c.triplet) < 1.0e-3 * c.n;
                // Triplets only with a hit that is clearly a triplet, and more of those than
                // hits that are clearly straight: a loose straight beat must stay straight.
                const bool triplet = c.tripletHits > 0 && c.tripletHits > c.straightHits && c.triplet < 0.35 * c.straight;
                verdict.push_back ({ w, undecided ? -1 : (triplet ? 1 : 0) });
            }
            for (size_t i = 0; i < verdict.size(); ++i)
            {
                int v = verdict[i].second;
                if (v < 0)
                {
                    int before = -1, after = -1;
                    for (size_t j = i; j-- > 0;) if (verdict[j].second >= 0) { before = verdict[j].second; break; }
                    for (size_t j = i + 1; j < verdict.size(); ++j) if (verdict[j].second >= 0) { after = verdict[j].second; break; }
                    v = (before == 1 && after == 1) ? 1 : 0;
                }
                if (v == 1) m.tripletWindows.push_back (verdict[i].first);
            }
        }
        auto targetFor = [&] (int64 pos)
        {
            if (grid.feel != 2) return grid.nearestStep (pos);
            const double ppq = grid.ppqAt ((double) pos);
            return grid.nearestOn (pos, m.isTripletWindow (grid.windowOf (ppq + grid.stepQuarters (true) * 0.5)));
        };

        // Hits inside the recorded part, grouped by the grid line they belong to.
        struct Group { int64 target; std::vector<Onset> hits; };
        std::vector<Group> groups;
        for (auto& o : onsets)
        {
            if (o.pos < regionStart + pre + m.crossfade || o.pos >= regionEnd - minSeg) continue;
            const auto target = targetFor (o.pos);
            if (groups.empty() || groups.back().target != target) groups.push_back ({ target, {} });
            groups.back().hits.push_back (o);
        }

        int currentShift = 0;
        int64 lastOnset = std::numeric_limits<int64>::min() / 2;

        for (auto& gr : groups)
        {
            // The strongest hit of the group sets the timing; the piece is cut before the first.
            const Onset* anchor = &gr.hits.front();
            for (auto& o : gr.hits)
                if (o.strengthDb > anchor->strengthDb + 0.5f) anchor = &o;
            const int64 first = gr.hits.front().pos;
            bool byHand = false;
            if (manual != nullptr)
                if (auto it = manual->find (first); it != manual->end()) { gr.target = it->second; byHand = true; }

            const double full = (double) (gr.target - anchor->pos);
            const double limit = byHand ? grid.samplesPerQuarter() : maxShift;
            int shift = (int) std::lround (std::clamp (full, -limit, limit) * (byHand ? 1.0f : amount));
            const int64 cut = gr.hits.front().cut > 0 ? gr.hits.front().cut : first - pre;

            // A gap fill reuses the audio just before the cut: never let it reach back into
            // the attack of the previous hit (that would sound like a double hit).
            if (shift > currentShift)
            {
                const int64 earliestRead = cut - (shift - currentShift) - m.crossfade;
                const int64 limit = lastOnset + protect;
                if (earliestRead < limit)
                    shift = currentShift + (int) std::max<int64> (0, cut - m.crossfade - limit);
            }
            if (std::abs (shift - currentShift) < minMove && ! byHand) shift = currentShift;

            const int64 switchAt = cut + std::min (currentShift, shift);
            if (shift != currentShift && switchAt - m.crossfade < m.segments.back().start + minSeg)
                shift = currentShift; // too close to the previous cut: keep it with that piece

            bool moved = false;
            if (shift != currentShift)
            {
                m.segments.push_back ({ switchAt, shift });
                currentShift = shift;
                moved = true;
                ++m.numMoved;
            }
            for (auto& o : gr.hits)
            {
                Hit h;
                h.onset = o.pos;
                h.target = gr.target;
                h.cut = cut;
                h.shift = currentShift;
                h.moved = moved && &o == &gr.hits.front();
                h.anchor = anchor->pos;
                h.manual = byHand;
                h.first = &o == &gr.hits.front();
                h.key = first;
                m.hits.push_back (h);
            }
            lastOnset = gr.hits.back().pos;
        }

        // Back to the original timing at the end of the recorded part, so playback
        // continues seamlessly into the untouched audio after it.
        if (currentShift != 0)
        {
            int64 endSwitch = regionEnd - m.crossfade;
            if (endSwitch - m.crossfade < m.segments.back().start + minSeg)
                endSwitch = m.segments.back().start + minSeg + m.crossfade;
            m.segments.push_back ({ endSwitch, 0 });
        }
        return m;
    }

    //==============================================================================
    void crossfadeGains (float w, float shape, float& outGain, float& inGain)
    {
        w = std::clamp (w, 0.0f, 1.0f);
        // Raised cosine: smooth start and end (no corner = no click).
        const float b = 0.5f - 0.5f * (float) std::cos (pi * w);
        const float a = 1.0f - b;
        // Correct the loudness for how alike the two sounds are: identical/tonal (shape 0)
        // need a + b = 1, unrelated noise like cymbals (shape 1) need a^2 + b^2 = 1.
        const float rho = 1.0f - std::clamp (shape, 0.0f, 1.0f);
        const float power = a * a + b * b + 2.0f * rho * a * b;
        const float k = power > 1.0e-6f ? std::min (1.4142f, 1.0f / std::sqrt (power)) : 1.0f;
        outGain = a * k;
        inGain = b * k;
    }

    std::vector<float> measureCrossfadeShapes (const EditMap& map, const Reader& read)
    {
        std::vector<float> shapes (map.segments.size(), 0.0f);
        const int xf = map.crossfade;
        for (size_t k = 1; k < map.segments.size(); ++k)
        {
            const auto& prev = map.segments[k - 1];
            const auto& next = map.segments[k];
            // The two sounds that get mixed, measured over a window a bit wider than the fade.
            double sxy = 0.0, sxx = 0.0, syy = 0.0;
            const int64 from = next.start - 2 * xf, to = next.start + xf / 2;
            for (int64 t = from; t < to; ++t)
            {
                const double a = read (t - prev.shift);
                const double b = read (t - next.shift);
                sxy += a * b; sxx += a * a; syy += b * b;
            }
            if (sxx < 1.0e-10 || syy < 1.0e-10) { shapes[k] = 0.0f; continue; }
            const double rho = sxy / std::sqrt (sxx * syy);
            shapes[k] = (float) std::clamp (1.0 - rho, 0.0, 1.0);
        }
        return shapes;
    }

    float renderSample (const EditMap& map, const std::vector<float>& shapes, size_t seg, int64 t, const Reader& read)
    {
        const auto& segs = map.segments;
        const auto& cur = segs[seg];
        float v = read (t - cur.shift);
        if (seg + 1 < segs.size())
        {
            const auto& next = segs[seg + 1];
            const int64 fadeStart = next.start - map.crossfade;
            if (t >= fadeStart)
            {
                const float w = ((float) (t - fadeStart) + 0.5f) / (float) map.crossfade;
                float go, gi;
                crossfadeGains (w, seg + 1 < shapes.size() ? shapes[seg + 1] : 0.0f, go, gi);
                v = go * v + gi * read (t - next.shift);
            }
        }
        return v;
    }

    void render (const EditMap& map, const std::vector<float>& shapes, int64 start, int n, const Reader& read, float* out)
    {
        if (! map.isValid())
        {
            for (int i = 0; i < n; ++i) out[i] = read (start + i);
            return;
        }
        size_t seg = map.segmentAt (start);
        for (int i = 0; i < n; ++i)
        {
            const int64 t = start + i;
            while (seg + 1 < map.segments.size() && t >= map.segments[seg + 1].start) ++seg;
            out[i] = renderSample (map, shapes, seg, t, read);
        }
    }
}
