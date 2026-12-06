// Test program for Pimp My Drums (multitrack drum aligner that keeps the kit in phase).
//  1. A synthetic kit recorded with 6 microphones (kick, snare, hi-hat bleed, overheads with a
//     long crash, room), played loose against a 120 BPM grid.
//  2. Engine: the hits are found, land on the grid, every microphone keeps its exact timing
//     (phase), no hit is doubled, crossfades neither click nor dip (also on the crash).
//  3. Plugin: 6 copies in a simulated host find each other, record with the transport,
//     ALINEAR aligns them all, playback matches, the live phase meter says "in phase",
//     WAV export works.
//  4. Renders a picture of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/DrumEngine.h"
#include "../Source/DrumGroup.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    constexpr double sr = 48000.0;
    constexpr double bpm = 120.0;
    constexpr double spq = sr * 60.0 / bpm;     // samples per quarter
    constexpr double step16 = spq / 4.0;        // 6000 samples
    constexpr int bars = 4;
    const int songLength = (int) (spq * 4 * bars + sr * 1.0);

    enum Drum { kick, snare, hat, crash };
    struct Note { Drum drum; double gridPos; int offset; float gain; }; // offset = how late it was played (samples)

    struct Kit
    {
        // Track order: kick in, snare top, hat, OH L, OH R, room.
        std::vector<std::vector<float>> tracks[2]; // [channel][track]
        std::vector<Note> notes;
        static constexpr int numTracks = 6;
        const char* names[numTracks] = { "Kick In", "Snare Top", "Hi-Hat", "OH L", "OH R", "Room" };
        // Arrival delay of each drum at each microphone (samples) and gain.
        int delay[numTracks][4];
        float gain[numTracks][4];
    };

    std::vector<float> drumSound (Drum d, juce::Random& rng)
    {
        std::vector<float> s;
        if (d == kick)
        {
            s.resize ((size_t) (0.45 * sr));
            double ph = 0.0;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const double t = (double) i / sr;
                const double f = 48.0 + 110.0 * std::exp (-t * 28.0);
                ph += juce::MathConstants<double>::twoPi * f / sr;
                const float click = i < 96 ? (rng.nextFloat() * 2.0f - 1.0f) * 0.6f * (1.0f - (float) i / 96.0f) : 0.0f;
                s[i] = (float) (0.9 * std::sin (ph) * std::exp (-t * 7.0)) + click;
            }
        }
        else if (d == snare)
        {
            s.resize ((size_t) (0.35 * sr));
            float lp = 0.0f;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const double t = (double) i / sr;
                const float n = rng.nextFloat() * 2.0f - 1.0f;
                lp += 0.5f * (n - lp);
                s[i] = (float) (0.55 * std::sin (juce::MathConstants<double>::twoPi * 190.0 * t) * std::exp (-t * 30.0)
                                + 0.6 * lp * std::exp (-t * 14.0));
            }
        }
        else if (d == hat)
        {
            s.resize ((size_t) (0.08 * sr));
            float prev = 0.0f;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const double t = (double) i / sr;
                const float n = rng.nextFloat() * 2.0f - 1.0f;
                s[i] = (float) (0.35 * (n - prev) * std::exp (-t * 60.0));
                prev = n;
            }
        }
        else // crash: long noisy ring (3 s)
        {
            s.resize ((size_t) (3.0 * sr));
            float prev = 0.0f;
            for (size_t i = 0; i < s.size(); ++i)
            {
                const double t = (double) i / sr;
                const float n = rng.nextFloat() * 2.0f - 1.0f;
                const double shimmer = 1.0 + 0.3 * std::sin (juce::MathConstants<double>::twoPi * 3.0 * t);
                s[i] = (float) (0.5 * (n - 0.6f * prev) * std::exp (-t * 1.1) * shimmer
                                + 0.08 * std::sin (juce::MathConstants<double>::twoPi * 4130.0 * t) * std::exp (-t * 0.8));
                prev = n;
            }
        }
        return s;
    }

    /** style 0: straight rock beat with crashes. 1: everything in eighth-note triplets.
        2: two straight bars then two triplet bars (like a lot of Latin music). */
    Kit makeKit (uint64_t seed, int style = 0)
    {
        Kit k;
        juce::Random rng ((juce::int64) seed);
        // Delays (samples) drum -> mic: close mics ~0, overheads ~3 ms, room ~8 ms.
        const int dl[Kit::numTracks][4] = {
            { 0, 48, 60, 120 },      // kick in
            { 40, 0, 30, 100 },      // snare top
            { 50, 30, 0, 60 },       // hat mic
            { 150, 120, 110, 40 },   // OH L
            { 165, 135, 100, 70 },   // OH R
            { 400, 380, 390, 360 } };// room
        const float gn[Kit::numTracks][4] = {
            { 1.0f, 0.10f, 0.05f, 0.04f },
            { 0.12f, 1.0f, 0.15f, 0.08f },
            { 0.05f, 0.20f, 1.0f, 0.15f },
            { 0.35f, 0.5f, 0.4f, 0.9f },
            { 0.33f, 0.45f, 0.45f, 0.8f },
            { 0.30f, 0.35f, 0.15f, 0.5f } };
        for (int t = 0; t < Kit::numTracks; ++t)
            for (int d = 0; d < 4; ++d) { k.delay[t][d] = dl[t][d]; k.gain[t][d] = gn[t][d]; }

        // A rock beat, played loose: every hit up to ±15 ms off the grid.
        for (int b = 0; b < bars; ++b)
        {
            const double bar = b * 16.0;
            auto off = [&rng] { return (int) ((rng.nextFloat() * 2.0f - 1.0f) * 0.015f * (float) sr); };
            if (style == 1 || (style == 2 && b >= 2))
            {
                // Triplet feel: hi-hat 3 per beat, kick on the last triplet of beats 2 and 4.
                const double t3 = 4.0 / 3.0;  // one eighth-note triplet, in sixteenths
                for (int beat = 0; beat < 4; ++beat)
                    for (int k3 = 0; k3 < 3; ++k3)
                        k.notes.push_back ({ hat, bar + beat * 4.0 + k3 * t3, off(), k3 == 0 ? 0.9f : 0.6f });
                k.notes.push_back ({ kick, bar + 0.0, off(), 1.0f });
                k.notes.push_back ({ kick, bar + 4.0 + 2.0 * t3, off(), 0.9f });
                k.notes.push_back ({ kick, bar + 8.0, off(), 1.0f });
                k.notes.push_back ({ kick, bar + 12.0 + 2.0 * t3, off(), 0.9f });
                k.notes.push_back ({ snare, bar + 4.0, off(), 1.0f });
                k.notes.push_back ({ snare, bar + 12.0, off(), 1.0f });
                k.notes.push_back ({ snare, bar + 8.0 + t3, off(), 0.8f });
                continue;
            }
            for (int e = 0; e < 8; ++e)
                k.notes.push_back ({ hat, bar + e * 2.0, off(), e % 2 == 0 ? 0.9f : 0.6f });
            k.notes.push_back ({ kick, bar + 0.0, off(), 1.0f });
            k.notes.push_back ({ kick, bar + 6.0, off(), 0.9f });
            k.notes.push_back ({ kick, bar + 10.0, off(), 1.0f });
            k.notes.push_back ({ snare, bar + 4.0, off(), 1.0f });
            k.notes.push_back ({ snare, bar + 12.0, off(), 1.0f });
            if ((b == 0 || b == 2) && style == 0)
                k.notes.push_back ({ crash, bar + 0.0, 0, 1.0f });  // with the kick on beat 1
        }
        // Crash hits exactly with the kick of the same beat (same human timing).
        for (auto& n : k.notes)
            if (n.drum == crash)
                for (auto& m : k.notes)
                    if (m.drum == kick && std::abs (m.gridPos - n.gridPos) < 0.01) n.offset = m.offset;

        for (int ch = 0; ch < 2; ++ch)
            k.tracks[ch].assign (Kit::numTracks, std::vector<float> ((size_t) songLength, 0.0f));

        juce::Random srng ((juce::int64) seed + 99);
        for (auto& n : k.notes)
        {
            auto sound = drumSound (n.drum, srng);
            const int start = (int) std::llround (n.gridPos * step16) + n.offset + (int) (0.25 * sr); // song starts 0.25 s in
            for (int t = 0; t < Kit::numTracks; ++t)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const int d = k.delay[t][n.drum] + (t >= 3 && ch == 1 ? 7 : 0);
                    const float gnn = k.gain[t][n.drum] * n.gain * (t >= 3 && ch == 1 ? 0.9f : 1.0f);
                    auto& dst = k.tracks[ch][(size_t) t];
                    for (size_t i = 0; i < sound.size(); ++i)
                    {
                        const auto idx = (size_t) (start + d) + i;
                        if (idx < dst.size()) dst[idx] += gnn * sound[i];
                    }
                }
        }
        return k;
    }

    DrumEngine::Grid makeGrid()
    {
        DrumEngine::Grid g;
        g.sampleRate = sr;
        g.bpm = bpm;
        g.anchorSample = (juce::int64) (0.25 * sr);  // bar 1 starts 0.25 s into the timeline
        g.anchorPpq = 0.0;
        g.division = 16;
        return g;
    }

    /** Best lag (samples) of b against a around position 'at' (cross-correlation). */
    int bestLag (const std::vector<float>& a, const std::vector<float>& b, juce::int64 at, int window, int maxLag)
    {
        double best = -1e30;
        int bestL = 0;
        for (int l = -maxLag; l <= maxLag; ++l)
        {
            double s = 0.0;
            for (int i = 0; i < window; ++i)
            {
                const auto ia = at + i, ib = at + i + l;
                if (ia < 0 || ib < 0 || ia >= (juce::int64) a.size() || ib >= (juce::int64) b.size()) continue;
                s += (double) a[(size_t) ia] * b[(size_t) ib];
            }
            if (s > best) { best = s; bestL = l; }
        }
        return bestL;
    }

    std::vector<float> renderTrack (const DrumEngine::EditMap& m, const std::vector<float>& src, bool adaptive = true)
    {
        const DrumEngine::Reader read = [&src] (juce::int64 i)
        { return (i >= 0 && i < (juce::int64) src.size()) ? src[(size_t) i] : 0.0f; };
        auto shapes = adaptive ? DrumEngine::measureCrossfadeShapes (m, read) : std::vector<float> (m.segments.size(), 0.0f);
        std::vector<float> out (src.size());
        DrumEngine::render (m, shapes, 0, (int) src.size(), read, out.data());
        return out;
    }

    //==============================================================================
    juce::String dbgTag;
    void testEngine()
    {
        std::cout << "\nEngine: loose kit -> grid, in phase, no clicks" << std::endl;
        auto kit = makeKit (7);
        auto grid = makeGrid();

        // Mono guides: kick in + snare top.
        std::vector<std::vector<DrumEngine::Onset>> per;
        for (int t : { 0, 1 })
        {
            auto& x = kit.tracks[0][(size_t) t];
            per.push_back (DrumEngine::detectOnsets (x.data(), (juce::int64) x.size(), sr));
        }
        auto onsets = DrumEngine::mergeOnsets (per, sr);
        {
            auto act = DrumEngine::makeActivity (0, songLength);
            for (int t = 0; t < Kit::numTracks; ++t)
            {
                const auto& x = kit.tracks[0][(size_t) t];
                DrumEngine::addTrackActivity (act, [&x] (juce::int64 i) { return (i >= 0 && i < (juce::int64) x.size()) ? x[(size_t) i] : 0.0f; });
            }
            DrumEngine::chooseCuts (onsets, act, sr);
        }

        // Every kick and snare hit found (within 1 ms of where it really starts).
        int expected = 0, found = 0;
        for (auto& n : kit.notes)
        {
            if (n.drum != kick && n.drum != snare) continue;
            ++expected;
            const auto truth = (juce::int64) std::llround (n.gridPos * step16) + n.offset + (juce::int64) (0.25 * sr)
                               + kit.delay[n.drum == kick ? 0 : 1][n.drum];
            for (auto o : onsets)
                if (std::abs (o.pos - truth) <= (juce::int64) (0.001 * sr)) { ++found; break; }
        }
        if (getenv ("PMD_DEBUG"))
        {
            for (auto& n : kit.notes)
                if (n.drum == kick || n.drum == snare)
                    std::cout << "truth " << (n.drum == kick ? "K " : "S ") << (juce::int64) std::llround (n.gridPos * step16) + n.offset + (juce::int64) (0.25 * sr) + kit.delay[n.drum == kick ? 0 : 1][n.drum] << " grid " << grid.nearestStep ((juce::int64) std::llround (n.gridPos * step16) + (juce::int64) (0.25 * sr)) << std::endl;
            for (int t = 0; t < 2; ++t) { std::cout << "track" << t << ":"; for (auto o : per[(size_t) t]) std::cout << " " << o.pos << "(" << o.strengthDb << ")"; std::cout << std::endl; }
            for (auto o : onsets) std::cout << "merged " << o.pos << " -> " << grid.nearestStep (o.pos) << std::endl;
        }
        check (found == expected, "found " + juce::String (found) + " of " + juce::String (expected) + " kick/snare hits (within 1 ms)");
        int falseHits = 0;
        for (auto& o : onsets)
        {
            bool real = false;
            for (auto& n : kit.notes)
            {
                const auto start = (juce::int64) std::llround (n.gridPos * step16) + n.offset + (juce::int64) (0.25 * sr);
                if (o.pos >= start - 48 && o.pos <= start + 300) real = true;
            }
            if (! real) ++falseHits;
        }
        check (falseHits == 0, "no false hits (" + juce::String ((int) onsets.size()) + " hits, all real drum hits)");

        auto map = DrumEngine::buildMap (onsets, grid, 1.0f, 0, songLength, sr);
        check (map.numMoved >= expected - 2, juce::String (map.numMoved) + " hits moved");

        std::vector<std::vector<float>> out[2];
        for (int ch = 0; ch < 2; ++ch)
            for (int t = 0; t < Kit::numTracks; ++t)
                out[ch].push_back (renderTrack (map, kit.tracks[ch][(size_t) t]));

        // 1. On the grid: every real kick and snare hit ends up on its grid line, and the
        //    kick mic has exactly as many hits after as before (nothing doubled or lost).
        {
            double worst = 0.0, before = 0.0;
            for (auto& n : kit.notes)
            {
                if (n.drum != kick && n.drum != snare) continue;
                const auto truth = (juce::int64) std::llround (n.gridPos * step16) + n.offset + (juce::int64) (0.25 * sr)
                                   + kit.delay[n.drum == kick ? 0 : 1][n.drum];
                const auto gridLine = (juce::int64) std::llround (n.gridPos * step16) + (juce::int64) (0.25 * sr)
                                      + kit.delay[n.drum == kick ? 0 : 1][n.drum];
                const auto now = truth + map.shiftAt (truth + map.shiftAt (truth));
                worst = std::max (worst, (double) std::abs (now - gridLine));
                before = std::max (before, (double) std::abs (truth - gridLine));
            }
            check (worst <= 0.0006 * sr, juce::String::formatted ("on the grid: worst %.2f ms off (was %.2f ms)", worst / sr * 1000.0, before / sr * 1000.0));
            const auto inCount = DrumEngine::detectOnsets (kit.tracks[0][0].data(), songLength, sr).size();
            const auto outCount = DrumEngine::detectOnsets (out[0][0].data(), songLength, sr).size();
            check (inCount == outCount, "no doubled or lost hits on the kick mic (" + juce::String ((int) inCount) + " before, " + juce::String ((int) outCount) + " after)");
        }

        // 2. Phase: away from the crossfades every track plays the original moved by the SAME
        //    number of samples, exactly (bit for bit).
        {
            int64_t compared = 0;
            float worstErr = 0.0f;
            for (juce::int64 t = 0; t < songLength; t += 7)
            {
                const auto seg = map.segmentAt (t);
                if (seg + 1 < map.segments.size() && t >= map.segments[seg + 1].start - map.crossfade) continue;
                const int sh = map.segments[seg].shift;
                for (int ch = 0; ch < 2; ++ch)
                    for (int k = 0; k < Kit::numTracks; ++k)
                    {
                        const auto src = t - sh;
                        const float in = (src >= 0 && src < songLength) ? kit.tracks[ch][(size_t) k][(size_t) src] : 0.0f;
                        worstErr = std::max (worstErr, std::abs (out[ch][(size_t) k][(size_t) t] - in));
                        ++compared;
                    }
            }
            check (worstErr == 0.0f, "all 6 mics x 2 channels moved by exactly the same samples (" + juce::String ((int) compared) + " samples compared, max error "
                                    + juce::String (worstErr) + ")");

            // Between microphones, timing at every hit is unchanged (cross-correlation).
            int same = 0, total = 0;
            for (auto& h : map.hits)
            {
                const auto atIn = h.onset - 100, atOut = h.onset + h.shift - 100;
                for (int k : { 3, 4, 5 })
                {
                    const int lagIn = bestLag (kit.tracks[0][0], kit.tracks[0][(size_t) k], atIn, 1200, 500);
                    const int lagOut = bestLag (out[0][0], out[0][(size_t) k], atOut, 1200, 500);
                    ++total;
                    if (lagIn == lagOut) ++same;
                }
            }
            check (same == total, "kick vs OH L / OH R / room: same delay at every hit (" + juce::String (same) + "/" + juce::String (total) + ")");
        }

        if (getenv ("PMD_DUMP"))
        {
            for (size_t k = 0; k < map.segments.size(); ++k) std::cout << "seg " << map.segments[k].start << " " << map.segments[k].shift << std::endl;
            for (auto& h : map.hits) std::cout << "hit onset " << h.onset << " cut " << h.cut << " target " << h.target << " shift " << h.shift << (h.moved ? " moved" : "") << std::endl;
            const auto& o = out[0][4]; const auto& x = kit.tracks[0][4];
            for (juce::int64 t = 178695 - 260; t < 178695 + 40; t += 4)
                std::cout << t << " out " << o[(size_t) t] << " prev " << x[(size_t) (t + 685)] << " next " << x[(size_t) (t + 68)] << std::endl;
        }
        // 3. No clicks, no dips at the crossfades (checked on every mic, crash included).
        {
            auto clickRatio = [&] (const std::vector<float>& o, const std::vector<float>& src, const DrumEngine::EditMap& m, float& dip)
            {
                float worst = 0.0f;
                dip = 10.0f;
                const int xf = m.crossfade;
                for (size_t k = 1; k < m.segments.size(); ++k)
                {
                    const auto& prev = m.segments[k - 1];
                    const auto& next = m.segments[k];
                    const auto a = next.start - xf - 32, b = next.start + 32;
                    double eo = 0, e1 = 0, e2 = 0, ro = 0, r1 = 0, r2 = 0;
                    for (auto t = a; t < b; ++t)
                    {
                        auto at = [&src] (juce::int64 i) { return (i >= 0 && i < (juce::int64) src.size()) ? (double) src[(size_t) i] : 0.0; };
                        // Second difference: the "click" part of the sound (high frequencies).
                        const double d0 = (double) o[(size_t) t] - 2.0 * o[(size_t) (t - 1)] + o[(size_t) (t - 2)];
                        const double d1 = at (t - prev.shift) - 2.0 * at (t - 1 - prev.shift) + at (t - 2 - prev.shift);
                        const double d2 = at (t - next.shift) - 2.0 * at (t - 1 - next.shift) + at (t - 2 - next.shift);
                        eo += d0 * d0; e1 += d1 * d1; e2 += d2 * d2;
                        ro += (double) o[(size_t) t] * o[(size_t) t];
                        r1 += at (t - prev.shift) * at (t - prev.shift);
                        r2 += at (t - next.shift) * at (t - next.shift);
                    }
                    const double ref = std::max (1.0e-9, std::max (e1, e2));
                    if (std::max (e1, e2) > 1.0e-7) worst = std::max (worst, (float) (eo / ref));
                    const double rref = std::min (r1, r2);
                    if (rref > 1.0e-6) dip = std::min (dip, (float) std::sqrt (ro / rref));
                    if (getenv ("PMD_DEBUG") && rref > 1.0e-6)
                        std::cout << "  " << dbgTag << " cut " << next.start << " shifts " << prev.shift << "->" << next.shift << " hf " << eo / ref << " lvl " << std::sqrt (ro / rref) << " r1 " << r1 << " r2 " << r2 << std::endl;
                }
                return worst;
            };

            float worstAll = 0.0f, worstDip = 10.0f;
            for (int k = 0; k < Kit::numTracks; ++k)
            {
                float dip = 0.0f;
                dbgTag = "T" + juce::String (k);
                worstAll = std::max (worstAll, clickRatio (out[0][(size_t) k], kit.tracks[0][(size_t) k], map, dip));
                if (k >= 3) worstDip = std::min (worstDip, dip);  // overheads/room: the crash rings over the cuts
            }
            check (worstAll < 1.5f, juce::String::formatted ("no clicks: high-frequency energy at the cuts at most %.2fx the louder original's", worstAll));
            check (worstDip > 0.80f, juce::String::formatted ("no volume dip on the crash at the cuts (worst %.0f %% of the quieter side)", worstDip * 100.0f));

            // The click test can actually see clicks: a hard cut (1-sample fade) fails it.
            auto hard = map;
            hard.crossfade = 1;
            float dip = 0.0f;
            float hardRatio = 0.0f;
            dbgTag = "HARD";
            for (int k = 0; k < Kit::numTracks; ++k)
                hardRatio = std::max (hardRatio, clickRatio (renderTrack (hard, kit.tracks[0][(size_t) k], false), kit.tracks[0][(size_t) k], hard, dip));
            check (hardRatio > 2.0f, juce::String::formatted ("(sanity) the same test catches hard cuts: %.1fx", hardRatio));

            // Adaptive fades really adapt: a crash-only crossfade is treated as noise.
            int noisy = 0;
            const DrumEngine::Reader readOh = [&kit] (juce::int64 i)
            { return (i >= 0 && i < songLength) ? kit.tracks[0][3][(size_t) i] : 0.0f; };
            auto shapes = DrumEngine::measureCrossfadeShapes (map, readOh);
            for (size_t i = 1; i < shapes.size(); ++i) if (shapes[i] > 0.5f) ++noisy;
            check (noisy > 0, "constant-power fades used where the crash rings (" + juce::String (noisy) + " cuts)");
        }

        // 4. CUÁNTO 0 % = untouched.
        {
            auto zero = DrumEngine::buildMap (onsets, grid, 0.0f, 0, songLength, sr);
            auto o = renderTrack (zero, kit.tracks[0][3]);
            check (o == kit.tracks[0][3] && zero.numMoved == 0, juce::String::fromUTF8 ("CUÁNTO 0 % leaves the audio untouched"));

            auto half = DrumEngine::buildMap (onsets, grid, 0.5f, 0, songLength, sr);
            int ok = 0, total = 0;
            auto full = DrumEngine::buildMap (onsets, grid, 1.0f, 0, songLength, sr);
            for (size_t i = 0; i < half.hits.size() && i < full.hits.size(); ++i)
                if (half.hits[i].moved && full.hits[i].moved)
                {
                    ++total;
                    if (std::abs ((double) half.hits[i].shift - 0.5 * (double) full.hits[i].shift) <= 1.0) ++ok;
                }
            const bool halfway = total > 0 && ok >= total * 9 / 10;
            check (halfway, juce::String::fromUTF8 ("CUÁNTO 50 % moves every hit half way"));
        }
    }

    //==============================================================================
    /** Worst distance (samples) of the real kick/snare hits from their grid line after the map. */
    double worstOffGrid (const Kit& kit, const DrumEngine::EditMap& map, double& before)
    {
        double worst = 0.0;
        before = 0.0;
        for (auto& n : kit.notes)
        {
            if (n.drum != kick && n.drum != snare) continue;
            const auto d = kit.delay[n.drum == kick ? 0 : 1][n.drum];
            const auto gridLine = (juce::int64) std::llround (n.gridPos * step16) + (juce::int64) (0.25 * sr) + d;
            const auto truth = gridLine + n.offset;
            const auto now = truth + map.shiftAt (truth + map.shiftAt (truth));
            worst = std::max (worst, (double) std::abs (now - gridLine));
            before = std::max (before, (double) std::abs (truth - gridLine));
            if (getenv ("PMD_DEBUG") && std::abs (now - gridLine) > 0.0006 * sr)
            {
                std::cout << "   off: " << (n.drum == kick ? "kick" : "snare") << " grid " << gridLine << " truth " << truth << " now " << now << std::endl;
                for (auto& h : map.hits) if (std::abs (h.onset - truth) < 3000) std::cout << "      hit " << h.onset << " target " << h.target << " shift " << h.shift << " moved " << h.moved << " cut " << h.cut << std::endl;
            }
        }
        return worst;
    }

    std::vector<DrumEngine::Onset> findHits (const Kit& kit)
    {
        std::vector<std::vector<DrumEngine::Onset>> per;
        for (int t : { 0, 1 })
            per.push_back (DrumEngine::detectOnsets (kit.tracks[0][(size_t) t].data(), songLength, sr));
        auto onsets = DrumEngine::mergeOnsets (per, sr);
        if (getenv ("PMD_DEBUG"))
            for (int t = 0; t < 2; ++t)
            {
                std::cout << "   track" << t << ":";
                for (auto& o : per[(size_t) t]) std::cout << " " << o.pos << "(" << juce::String (o.strengthDb, 0) << ")";
                std::cout << std::endl;
            }
        auto act = DrumEngine::makeActivity (0, songLength);
        for (int t = 0; t < Kit::numTracks; ++t)
        {
            const auto& x = kit.tracks[0][(size_t) t];
            DrumEngine::addTrackActivity (act, [&x] (juce::int64 i) { return (i >= 0 && i < (juce::int64) x.size()) ? x[(size_t) i] : 0.0f; });
        }
        DrumEngine::chooseCuts (onsets, act, sr);
        return onsets;
    }

    void testTriplets()
    {
        std::cout << "\nTriplets (tresillos)" << std::endl;
        {
            auto kit = makeKit (21, 1);
            auto onsets = findHits (kit);
            auto grid = makeGrid();
            grid.division = 8;
            grid.feel = 1;
            auto map = DrumEngine::buildMap (onsets, grid, 1.0f, 0, songLength, sr);
            double before = 0.0;
            const double worst = worstOffGrid (kit, map, before);
            check (worst <= 0.001 * sr, juce::String::formatted ("TRESILLO 1/8: triplet groove on the triplet grid (worst %.2f ms, was %.2f ms)", worst / sr * 1000.0, before / sr * 1000.0));

            grid.feel = 0;
            auto straight = DrumEngine::buildMap (onsets, grid, 1.0f, 0, songLength, sr);
            const double wrong = worstOffGrid (kit, straight, before);
            check (wrong > 0.02 * sr, juce::String::formatted ("(sanity) the straight grid would wreck that groove (%.0f ms off)", wrong / sr * 1000.0));

            // Quarter-note and sixteenth-note triplet grids contain the right points.
            DrumEngine::Grid q = makeGrid();
            q.division = 4; q.feel = 1;
            const auto qt = q.nearestStep (q.anchorSample + (juce::int64) std::llround (spq * 2.0 / 3.0) + 30);
            q.division = 16;
            const auto st = q.nearestStep (q.anchorSample + (juce::int64) std::llround (spq / 6.0) - 25);
            check (qt == q.anchorSample + (juce::int64) std::llround (spq * 2.0 / 3.0) && st == q.anchorSample + (juce::int64) std::llround (spq / 6.0),
                   "quarter-note (1/4T) and sixteenth-note (1/16T) triplet grids");
        }
        {
            {
                // A loose straight groove must not be mistaken for triplets.
                auto rock = makeKit (5, 0);
                auto ro = findHits (rock);
                auto rg = makeGrid();
                rg.division = 16; rg.feel = 2;
                auto rm = DrumEngine::buildMap (ro, rg, 1.0f, 0, songLength, sr);
                check (rm.tripletWindows.empty(), "AUTO keeps a loose straight groove straight (" + juce::String ((int) rm.tripletWindows.size()) + " beats taken as triplets)");
            }
            auto kit = makeKit (33, 2);
            if (getenv ("PMD_DUMP2"))
            {
                for (auto& n : kit.notes) { auto st = (juce::int64) std::llround (n.gridPos * step16) + n.offset + (juce::int64) (0.25 * sr); if (st > 354000 && st < 356500) std::cout << "note " << n.drum << " at " << st << std::endl; }
                for (juce::int64 t = 355150; t < 355460; t += 6) std::cout << t << " " << kit.tracks[0][1][(size_t) t] << std::endl;
            }
            auto onsets = findHits (kit);
            auto grid = makeGrid();
            grid.division = 8;
            grid.feel = 2;
            auto map = DrumEngine::buildMap (onsets, grid, 1.0f, 0, songLength, sr);
            double before = 0.0;
            const double worst = worstOffGrid (kit, map, before);
            check (worst <= 0.001 * sr, juce::String::formatted ("AUTO: straight bars and triplet bars each on their own grid (worst %.2f ms, was %.2f ms)", worst / sr * 1000.0, before / sr * 1000.0));
            int tripletBeats = 0, wrongBeats = 0;
            for (auto w : map.tripletWindows)
            {
                if (w >= 8 && w < 16) ++tripletBeats;   // bars 3-4 are beats 8..15
                else ++wrongBeats;
            }
            check (tripletBeats >= 7 && wrongBeats == 0, "AUTO found the triplet beats (" + juce::String (tripletBeats) + " of 8) and no false ones (" + juce::String (wrongBeats) + ")");
        }
    }

    //==============================================================================
    struct FakeHost : juce::AudioPlayHead
    {
        juce::int64 pos = 0;
        bool playing = true;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setTimeInSamples (pos);
            p.setIsPlaying (playing);
            p.setBpm (bpm);
            p.setPpqPosition ((double) (pos - (juce::int64) (0.25 * sr)) / spq);
            return p;
        }
    };

    void runBlocks (std::vector<std::unique_ptr<DrumsProcessor>>& procs, FakeHost& host, const Kit& kit,
                    juce::int64 from, juce::int64 to, std::vector<std::vector<float>>* outL)
    {
        const int block = 512;
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        for (auto pos = from; pos < to; pos += block)
        {
            host.pos = pos;
            const int n = (int) std::min<juce::int64> (block, to - pos);
            for (size_t t = 0; t < procs.size(); ++t)
            {
                juce::AudioBuffer<float> b (buf.getArrayOfWritePointers(), 2, n);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < n; ++i)
                    {
                        const auto idx = pos + i;
                        b.setSample (ch, i, idx < songLength ? kit.tracks[ch][t][(size_t) idx] : 0.0f);
                    }
                procs[t]->processBlock (b, midi);
                if (outL != nullptr)
                    for (int i = 0; i < n; ++i)
                        if (pos + i < songLength) (*outL)[t][(size_t) (pos + i)] = b.getSample (0, i);
            }
        }
    }

    /** A SIGUE mic with a hit that starts before the guide hit (a flam on a tom or snare):
        the cut must go before it, so it moves with the guide hit instead of staying behind. */
    void testLeadingHits()
    {
        std::cout << "\nHits on SIGUE mics just before the guide hit (flams, rolls)" << std::endl;
        juce::Random rng (77);
        const int len = (int) (spq * 8 + sr);
        std::vector<float> guide ((size_t) len, 0.0f), follow ((size_t) len, 0.0f);
        auto kickS = drumSound (kick, rng), snareS = drumSound (snare, rng);
        auto mix = [] (std::vector<float>& dst, const std::vector<float>& src, juce::int64 at, float g)
        {
            for (size_t i = 0; i < src.size() && at + (juce::int64) i < (juce::int64) dst.size(); ++i)
                dst[(size_t) (at + (juce::int64) i)] += g * src[i];
        };
        std::vector<juce::int64> flams;
        const int lead = (int) (0.025 * sr);
        for (int b = 1; b < 7; ++b)
        {
            const auto k = (juce::int64) (0.25 * sr + b * spq) + (juce::int64) ((b % 3 + 1) * 0.004 * sr); // 4-12 ms late
            mix (guide, kickS, k, 0.9f);
            mix (follow, kickS, k + 40, 0.15f);       // kick bleed
            mix (follow, snareS, k - lead, 0.8f);     // flam played 25 ms before the kick
            flams.push_back (k - lead);
        }
        auto onsets = DrumEngine::mergeOnsets ({ DrumEngine::detectOnsets (guide.data(), len, sr) }, sr);
        std::vector<std::vector<DrumEngine::Onset>> others { DrumEngine::detectOnsets (follow.data(), len, sr) };
        auto act = DrumEngine::makeActivity (0, len);
        for (auto* x : { &guide, &follow })
            DrumEngine::addTrackActivity (act, [x] (juce::int64 i) { return (i >= 0 && i < (juce::int64) x->size()) ? (*x)[(size_t) i] : 0.0f; });
        DrumEngine::addLeadingHits (onsets, others, sr);
        DrumEngine::chooseCuts (onsets, act, sr);

        int before = 0;
        for (size_t i = 0; i < flams.size() && i < onsets.size(); ++i)
            if (onsets[i].cut < flams[i] - (juce::int64) (0.001 * sr)) ++before;
        check (onsets.size() == flams.size() && before == (int) flams.size(),
               "the cut goes before the flam on the SIGUE mic (" + juce::String (before) + " of " + juce::String ((int) flams.size()) + ", " + juce::String ((int) onsets.size()) + " kicks found)");

        auto grid = makeGrid();
        grid.division = 4;
        auto map = DrumEngine::buildMap (onsets, grid, 1.0f, 0, len, sr);
        auto out = renderTrack (map, follow);
        int together = 0;
        for (size_t i = 0; i < flams.size() && i < map.hits.size(); ++i)
        {
            const int lag = bestLag (follow, out, flams[i], (int) (0.010 * sr), (int) (0.015 * sr));
            if (-lag == map.hits[i].shift || lag == map.hits[i].shift) ++together;
            if (getenv ("PMD_DEBUG")) std::cout << "flam " << flams[i] << " cut " << map.hits[i].cut << " shift " << map.hits[i].shift << " lag " << lag << std::endl;
        }
        check (map.numMoved >= 5 && together == (int) flams.size(),
               "the flam moves together with its kick (" + juce::String (together) + " of " + juce::String ((int) flams.size()) + ")");
    }

    void testPlugin (const juce::String& picturePath)
    {
        std::cout << "\nPlugin: 6 copies in a simulated Ableton" << std::endl;
        auto& group = DrumGroup::get();
        group.resetForTests();
        auto kit = makeKit (11);

        FakeHost host;
        std::vector<std::unique_ptr<DrumsProcessor>> procs;
        for (int t = 0; t < Kit::numTracks; ++t)
        {
            procs.push_back (std::make_unique<DrumsProcessor>());
            procs.back()->setPlayHead (&host);
            procs.back()->prepareToPlay (sr, 512);
            procs.back()->setCustomName (kit.names[t]);
            // Memory for the song (the plugin's timer normally does this just ahead of the playhead).
            for (juce::int64 p = 0; p < songLength; p += Capture::chunkSize)
                procs.back()->getCapture().prepareAround (p, 0, 1);
        }
        check (group.size() == Kit::numTracks, "the copies found each other (" + juce::String (group.size()) + " in the group)");
        check (procs[0]->isGuide() && ! procs[3]->isGuide(), juce::String::fromUTF8 ("first copy starts as GUÍA, the others as SIGUE"));
        procs[1]->setGuide (true);   // snare top

        // ALINEAR before playing: says so.
        group.align();
        group.waitUntilIdle (5000);
        check (group.getStage() == DrumGroup::Stage::failed && group.getFail() == DrumGroup::Fail::nothingRecorded,
               "ALINEAR before PLAY asks to play first");

        // Play the song once: every copy records.
        runBlocks (procs, host, kit, 0, songLength, nullptr);
        check (procs[4]->getCapture().hasAudio() && ! procs[4]->lostAudio(), "every copy recorded its track while playing");

        group.align();
        const bool finished = group.waitUntilIdle (30000);
        check (finished && group.getStage() == DrumGroup::Stage::ready, "ALINEAR finished");
        int withMap = 0;
        for (auto& p : procs) if (p->hasMap()) ++withMap;
        check (withMap == Kit::numTracks, "all " + juce::String (withMap) + " tracks got the same edit map");
        auto map = group.getMap();
        check (map != nullptr && map->numMoved > 10, "hits moved: " + juce::String (map != nullptr ? map->numMoved : 0));

        // Play again: what comes out is the aligned kit.
        std::vector<std::vector<float>> out (Kit::numTracks, std::vector<float> ((size_t) songLength, 0.0f));
        runBlocks (procs, host, kit, 0, songLength, &out);
        float worst = 0.0f;
        std::vector<float> l ((size_t) songLength), r ((size_t) songLength);
        for (int t = 0; t < Kit::numTracks; ++t)
        {
            procs[(size_t) t]->renderOffline (0, songLength, l.data(), r.data());
            for (int i = 0; i < songLength; ++i) worst = std::max (worst, std::abs (l[(size_t) i] - out[(size_t) t][(size_t) i]));
        }
        check (worst < 1.0e-6f, "playback in Ableton = the aligned render (max diff " + juce::String (worst) + ")");

        // Kick moved onto the grid in playback.
        auto onsetsOut = DrumEngine::detectOnsets (out[0].data(), songLength, sr);
        auto grid = map->grid;
        double off = 0.0;
        for (auto o : onsetsOut)
            if (o.strengthDb > -12.0f) off = std::max (off, (double) std::abs (o.pos - grid.nearestStep (o.pos)));
        check (off <= 0.0006 * sr, juce::String::formatted ("kick on the grid in playback (worst %.2f ms)", off / sr * 1000.0));

        // Live phase meter: OH and room against the kick, now vs original recording.
        host.pos = (juce::int64) (0.25 * sr + 6.0 * spq);
        runBlocks (procs, host, kit, host.pos, host.pos + (juce::int64) (0.5 * sr), nullptr);
        bool allMatch = true;
        juce::String readings;
        for (int t = 1; t < Kit::numTracks; ++t)
        {
            auto ph = group.measurePhase (*procs[(size_t) t], *procs[0]);
            readings << kit.names[t] << juce::String::formatted (" %.2f/%.2f  ", ph.out, ph.orig);
            if (! ph.valid || std::abs (ph.out - ph.orig) > 0.15f) allMatch = false;
        }
        check (allMatch, "phase meter: every mic matches the original (" + readings.trim() + ")");

        // A track switched to a different role keeps the kit together on the next ALINEAR.
        check (group.referenceTrack() == procs[0].get(), "reference = first GUÍA track");

        // CUÁNTO moved: re-renders on its own.
        group.setAmount (50.0f);
        group.waitUntilIdle (10000);
        auto m2 = group.getMap();
        check (m2 != nullptr && juce::approximatelyEqual (m2->amount, 0.5f), juce::String::fromUTF8 ("moving CUÁNTO re-renders the whole kit"));
        group.setAmount (100.0f);
        group.waitUntilIdle (10000);

        // Drag an arrow: that hit goes where you put it, every track follows.
        {
            auto m3 = group.getMap();
            const DrumEngine::Hit* pick = nullptr;
            for (auto& h : m3->hits) if (h.first && h.moved) { pick = &h; break; }
            const auto key = pick->key;
            const auto want = pick->anchor + pick->shift + (juce::int64) std::llround (spq / 6.0); // one 1/16T later
            group.setManualTarget (key, want);
            for (int i = 0; i < 100 && (group.getMap() == m3 || group.isBusy()); ++i) juce::Thread::sleep (20);
            group.waitUntilIdle (10000);
            auto m4 = group.getMap();
            const DrumEngine::Hit* now = nullptr;
            for (auto& h : m4->hits) if (h.first && h.key == key) now = &h;
            int same = 0;
            for (auto& p : procs) if (p->hasMap()) ++same;
            check (now != nullptr && now->manual && now->anchor + now->shift == want && same == Kit::numTracks,
                   "dragging an arrow moves that hit exactly there, on all " + juce::String (same) + " tracks");
            group.clearManualTarget (key);
            for (int i = 0; i < 100 && group.getMap() == m4; ++i) juce::Thread::sleep (20);
            group.waitUntilIdle (10000);
            const DrumEngine::Hit* back = nullptr;
            for (auto& h : group.getMap()->hits) if (h.first && h.key == key) back = &h;
            check (back != nullptr && ! back->manual, "double-click on the arrow puts it back to automatic");

            // DESHACER brings the hand-moved hit back, REHACER undoes that again.
            auto waitNew = [&] (std::shared_ptr<const DrumEngine::EditMap> old)
            { for (int i = 0; i < 150 && (group.getMap() == old || group.isBusy()); ++i) juce::Thread::sleep (20); group.waitUntilIdle (10000); };
            auto manualOf = [&]() -> const DrumEngine::Hit*
            { for (auto& h : group.getMap()->hits) if (h.first && h.key == key) return &h; return nullptr; };
            auto m5 = group.getMap();
            const bool u1 = group.undo(); waitNew (m5);
            const auto* hu = manualOf();
            const bool undoOk = u1 && hu != nullptr && hu->manual && hu->anchor + hu->shift == want;
            auto m6 = group.getMap();
            const bool r1 = group.redo(); waitNew (m6);
            const auto* hr = manualOf();
            const bool redoOk = r1 && hr != nullptr && ! hr->manual;
            check (undoOk && redoOk, juce::String::fromUTF8 ("DESHACER / REHACER on a hand-moved hit"));
            group.setDivision (8);
            group.waitUntilIdle (10000);
            group.tick(); group.waitUntilIdle (10000);
            auto m7 = group.getMap();
            group.undo(); waitNew (m7);
            check (group.getDivision() == 16 && group.getMap()->grid.division == 16, juce::String::fromUTF8 ("DESHACER also brings the grid back"));
        }

        // Save / reopen.
        juce::MemoryBlock state;
        procs[3]->getStateInformation (state);
        auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        check (xml != nullptr && xml->getStringAttribute ("session").isNotEmpty()
               && group.captureFileFor (group.getSessionId(), procs[3]->getUid()).existsAsFile(),
               "the edit and the recordings are saved with the song");

        // Export.
        group.exportWavs();
        group.waitUntilIdle (60000);
        auto folder = group.getLastExportFolder();
        const int files = folder.getNumberOfChildFiles (juce::File::findFiles, "*.wav");
        check (files == Kit::numTracks, "EXPORTAR WAVS wrote " + juce::String (files) + " files");
        if (folder.isDirectory()) folder.deleteRecursively();

        if (picturePath.isNotEmpty())
        {
            host.pos = (juce::int64) (0.25 * sr + 4.0 * spq);
            runBlocks (procs, host, kit, host.pos, host.pos + (juce::int64) (0.4 * sr), nullptr);
            host.playing = false;
            runBlocks (procs, host, kit, host.pos, host.pos + 512, nullptr);
            std::unique_ptr<DrumsEditor> ed (dynamic_cast<DrumsEditor*> (procs[0]->createEditor()));
            ed->getTrackList().setView ((juce::int64) (0.25 * sr + 3.6 * spq), 2.0);
            ed->refreshNow();
            ed->refreshNow();
            check (ed->getWidth() == DrumsEditor::designW, "the window opens at its saved size (" + juce::String (ed->getWidth()) + " px wide)");
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (picturePath);
            out.deleteFile();
            juce::FileOutputStream os (out);
            juce::PNGImageFormat png;
            check (png.writeImageToStream (img, os), "interface picture saved: " + out.getFullPathName());

            {
                // Zoomed in: every beat is numbered (bar.beat).
                ed->getTrackList().setView ((juce::int64) (0.25 * sr + 4.6 * spq), 0.6);
                ed->refreshNow();
                auto zoom = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                juce::File outZ = out.getSiblingFile (out.getFileNameWithoutExtension() + "-zoom.png");
                outZ.deleteFile();
                juce::FileOutputStream osZ (outZ);
                png.writeImageToStream (zoom, osZ);
                ed->getTrackList().setView ((juce::int64) (0.25 * sr + 3.6 * spq), 2.0);
            }
            // Drag the corner: everything grows together and the size is kept with the song.
            ed->setSize (DrumsEditor::designW * 3 / 4, DrumsEditor::designH * 3 / 4);
            ed->refreshNow();
            auto small = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::File out2 = out.getSiblingFile (out.getFileNameWithoutExtension() + "-75.png");
            out2.deleteFile();
            juce::FileOutputStream os2 (out2);
            png.writeImageToStream (small, os2);
            const auto btn = ed->getTrackList().getScreenBounds();
            check (ed->isResizable() && std::abs (procs[0]->getEditorScale() - 0.75f) < 0.01f && small.getWidth() == DrumsEditor::designW * 3 / 4,
                   "window resizes by dragging the corner (75 %), size saved with the song");
            juce::ignoreUnused (btn);
        }

        // Clean the saved recordings of this test.
        DrumsProcessor::dataFolder().getChildFile ("Capturas").getChildFile (group.getSessionId()).deleteRecursively();
        procs.clear();
        check (group.size() == 0, "copies leave the group when removed");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<DrumsProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    std::cout << "Pimp My Drums tests" << std::endl;
    testEngine();
    testTriplets();
    testLeadingHits();
    testPlugin (argc > 1 ? juce::String (argv[1]) : juce::String());
    std::cout << (failures == 0 ? "\nALL TESTS PASSED" : "\nSOME TESTS FAILED: " + std::to_string (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}
