// Test program for Pimp My Level (natural vocal leveler).
//  1. Engine: a synthetic vocal with syllables from soft to loud, legato phrases, breaths
//     (some right against the phrase) and "s" sounds. Checks: breaths are found and left
//     alone, "s" sounds are not taken for breaths, every syllable ends up at the same level,
//     the volume moves smoothly, and CUANTO 0 % gives back the exact same audio.
//  2. Plugin: simulated host: capture with the transport, stop, play back, save/restore.
//  3. Renders pictures of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/LevelEngine.h"
#ifndef PML_ENGINE_ONLY
 #include "../Source/PluginProcessor.h"
 #include "../Source/PluginEditor.h"
#endif

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    const double formants[5][3] = { { 800, 1200, 2500 }, { 450, 1900, 2600 }, { 300, 2300, 3000 },
                                    { 500, 850, 2500 }, { 330, 800, 2300 } };

    struct Part { enum Type { vowel, sibilant, breath } type; double start, length; float gain; double pitch; int vowelIdx; };

    struct Song
    {
        std::vector<Part> parts;
        std::vector<float> audio;
        double sr = 48000.0;
    };

    struct Filter
    {
        double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
        static Filter make (double sr, double fc, bool high)
        {
            const double w = juce::MathConstants<double>::twoPi * fc / sr, c = std::cos (w), s = std::sin (w);
            const double al = s / (2.0 * 0.7071), a0 = 1.0 + al;
            Filter f;
            if (high) { f.b0 = (1 + c) / 2 / a0; f.b1 = -(1 + c) / a0; f.b2 = (1 + c) / 2 / a0; }
            else      { f.b0 = (1 - c) / 2 / a0; f.b1 = (1 - c) / a0;  f.b2 = (1 - c) / 2 / a0; }
            f.a1 = -2 * c / a0; f.a2 = (1 - al) / a0;
            return f;
        }
        float operator() (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
    };

    void render (Song& s, juce::Random& rng)
    {
        const double sr = s.sr;
        for (const auto& p : s.parts)
        {
            const int start = (int) (p.start * sr), len = (int) (p.length * sr);
            const int fade = (int) ((p.type == Part::breath ? 0.06 : p.type == Part::sibilant ? 0.012 : 0.02) * sr);
            auto hp1 = Filter::make (sr, p.type == Part::sibilant ? 5000.0 : 500.0, true);
            auto hp2 = Filter::make (sr, p.type == Part::sibilant ? 5000.0 : 500.0, true);
            auto lp = Filter::make (sr, p.type == Part::sibilant ? 11000.0 : 2800.0, false);
            double phase = 0.0;
            for (int n = 0; n < len; ++n)
            {
                const int k = start + n;
                if (k < 0 || k >= (int) s.audio.size()) continue;
                const float env = juce::jmin (1.0f, (float) juce::jmin (n, len - 1 - n) / (float) fade);
                float v = 0.0f;
                if (p.type == Part::vowel)
                {
                    const double t = n / sr;
                    const double f0 = p.pitch * (1.0 + 0.012 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * t));
                    phase += juce::MathConstants<double>::twoPi * f0 / sr;
                    for (int h = 1; h <= 30; ++h)
                    {
                        const double fh = f0 * h;
                        if (fh > sr * 0.45) break;
                        double a = 1.0 / h;
                        for (int f = 0; f < 3; ++f)
                        {
                            const double d = (fh - formants[p.vowelIdx][f]) / (90.0 + 40.0 * f);
                            a *= 1.0 + (f == 0 ? 6.0 : 3.0) / (1.0 + d * d);
                        }
                        v += (float) (0.06 * a * std::sin (phase * h));
                    }
                }
                else
                {
                    const float w = rng.nextFloat() * 2.0f - 1.0f;
                    v = lp (hp2 (hp1 (w))) * (p.type == Part::sibilant ? 0.9f : 0.5f);
                }
                s.audio[(size_t) k] += p.gain * env * v;
            }
        }
        for (auto& v : s.audio) v += 0.00005f * (rng.nextFloat() * 2.0f - 1.0f); // quiet room
    }

    /** Phrases of legato syllables from very soft to loud, breaths before phrases (some with
        a pause, some glued to the first syllable) and "s" sounds at word starts and ends. */
    Song makeSong (double sr, double seconds, juce::int64 seed)
    {
        Song s;
        s.sr = sr;
        juce::Random rng (seed);
        double pos = 0.4;
        int phrase = 0;
        while (pos < seconds - 3.0)
        {
            const bool glued = phrase % 3 == 1;
            s.parts.push_back ({ Part::breath, pos, 0.28 + 0.12 * rng.nextDouble(), 0.056f, 0, 0 });
            pos += s.parts.back().length + (glued ? -0.01 : 0.10 + 0.1 * rng.nextDouble());
            const int syllables = 3 + rng.nextInt (4);
            for (int i = 0; i < syllables; ++i)
            {
                if (rng.nextFloat() < 0.3f && i > 0)
                {
                    s.parts.push_back ({ Part::sibilant, pos, 0.09, 0.18f, 0, 0 });
                    pos += 0.08;
                }
                const float db = -20.0f + 20.0f * rng.nextFloat();
                const double len = 0.22 + 0.25 * rng.nextDouble();
                s.parts.push_back ({ Part::vowel, pos, len, juce::Decibels::decibelsToGain (db),
                                     160.0 + 140.0 * rng.nextDouble(), rng.nextInt (5) });
                pos += len - 0.02; // legato: the next syllable starts while this one ends
            }
            if (phrase % 2 == 0)
            {
                s.parts.push_back ({ Part::sibilant, pos + 0.01, 0.12, 0.18f, 0, 0 }); // a final "s"
                pos += 0.13;
            }
            pos += 0.5 + 0.6 * rng.nextDouble();
            ++phrase;
        }
        s.audio.assign ((size_t) (seconds * sr), 0.0f);
        render (s, rng);
        return s;
    }

    double rmsDb (const std::vector<float>& x, double from, double to, double sr)
    {
        const auto a = (size_t) juce::jmax (0.0, from * sr), b = (size_t) juce::jmin ((double) x.size(), to * sr);
        double e = 0;
        for (auto i = a; i < b; ++i) e += (double) x[i] * x[i];
        return 10.0 * std::log10 (e / (double) juce::jmax ((size_t) 1, b - a) + 1e-20);
    }

    std::vector<float> applyCurve (const std::vector<float>& x, const std::vector<float>& curveDb, int hop)
    {
        std::vector<float> lin (curveDb.size());
        for (size_t i = 0; i < lin.size(); ++i) lin[i] = curveDb[i] == 0.0f ? 1.0f : std::pow (10.0f, curveDb[i] / 20.0f);
        std::vector<float> y (x.size());
        for (size_t i = 0; i < x.size(); ++i) y[i] = x[i] * LevelEngine::gainAt (lin, hop, (juce::int64) i);
        return y;
    }

    void testEngine (double sr)
    {
        std::cout << "Engine at " << sr << " Hz" << std::endl;
        const auto song = makeSong (sr, 30.0, 7);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto a = LevelEngine::analyse (song.audio.data(), (juce::int64) song.audio.size(), sr);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        check (a.isValid(), "analysis worked");
        std::cout << "         analysis of 30 s took " << (int) ms << " ms, typical voice level "
                  << a.referenceDb << " dB" << std::endl;

        const auto mask = a.breathMask();
        auto share = [&] (const Part& p)
        {
            int in = 0, total = 0;
            for (int f = (int) ((p.start + 0.04) / LevelEngine::hopSeconds); f < (int) ((p.start + p.length - 0.04) / LevelEngine::hopSeconds); ++f)
                if (f >= 0 && f < (int) mask.size()) { ++total; in += mask[(size_t) f]; }
            return total > 0 ? (double) in / total : 0.0;
        };
        int breaths = 0, found = 0, sibilants = 0, sibAsBreath = 0, vowels = 0, vowelAsBreath = 0;
        for (const auto& p : song.parts)
        {
            if (p.type == Part::breath) { ++breaths; if (share (p) > 0.7) ++found; }
            else if (p.type == Part::sibilant) { ++sibilants; if (share (p) > 0.3) ++sibAsBreath; }
            else { ++vowels; if (share (p) > 0.1) ++vowelAsBreath; }
        }
        std::cout << "         breaths found " << found << "/" << breaths << ", \"s\" taken for breath "
                  << sibAsBreath << "/" << sibilants << ", syllables taken for breath " << vowelAsBreath << "/" << vowels << std::endl;
        check (found == breaths, "every breath is found (also the ones glued to the phrase)");
        check (sibAsBreath == 0, "no \"s\" is taken for a breath");
        check (vowelAsBreath == 0, "no sung syllable is taken for a breath");

        LevelEngine::Settings s;
        const auto curve = LevelEngine::computeCurve (a, s);
        const auto out = applyCurve (song.audio, curve, a.hop);

        // Every syllable at the same level (measured in its middle).
        std::vector<double> before, after;
        for (const auto& p : song.parts)
            if (p.type == Part::vowel)
            {
                const double m0 = p.start + 0.06, m1 = p.start + p.length - 0.06;
                before.push_back (rmsDb (song.audio, m0, m1, sr));
                after.push_back (rmsDb (out, m0, m1, sr));
            }
        auto spread = [] (const std::vector<double>& v)
        {
            double mean = 0; for (auto x : v) mean += x; mean /= (double) v.size();
            double sd = 0; for (auto x : v) sd += (x - mean) * (x - mean);
            return std::sqrt (sd / (double) v.size());
        };
        const auto range = [] (const std::vector<double>& v)
        { return *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end()); };
        std::cout << "         syllable levels: before spread " << spread (before) << " dB (range " << range (before)
                  << ") -> after " << spread (after) << " dB (range " << range (after) << ")" << std::endl;
        check (spread (before) > 4.0, "the take starts out uneven");
        check (spread (after) < 1.0, "after leveling every syllable sits at about the same level");

        // Breaths untouched.
        double worstBreath = 0;
        for (const auto& p : song.parts)
            if (p.type == Part::breath)
            {
                const double m0 = p.start + 0.07, m1 = p.start + p.length - 0.07;
                worstBreath = juce::jmax (worstBreath, std::abs (rmsDb (out, m0, m1, sr) - rmsDb (song.audio, m0, m1, sr)));
            }
        std::cout << "         biggest change on a breath: " << worstBreath << " dB" << std::endl;
        check (worstBreath < 1.5, "breaths stay at their recorded level");

        // Smooth: the volume never jumps.
        std::vector<float> lin (curve.size());
        for (size_t i = 0; i < lin.size(); ++i) lin[i] = std::pow (10.0f, curve[i] / 20.0f);
        double worstStep = 0;
        float prev = LevelEngine::gainAt (lin, a.hop, 0);
        for (juce::int64 i = 1; i < (juce::int64) song.audio.size(); ++i)
        {
            const float g = LevelEngine::gainAt (lin, a.hop, i);
            worstStep = juce::jmax (worstStep, (double) std::abs (20.0f * std::log10 (g / prev)));
            prev = g;
        }
        std::cout << "         fastest volume change: " << worstStep * sr / 1000.0 << " dB per ms" << std::endl;
        check (worstStep * sr / 1000.0 < 1.0, "the volume moves smoothly (less than 1 dB per millisecond)");

        // RESPIRACIONES moves only the breaths.
        s.breathDb = -12.0f;
        const auto quieter = applyCurve (song.audio, LevelEngine::computeCurve (a, s), a.hop);
        double breathChange = 0, vowelChange = 0;
        int nb = 0, nv = 0;
        for (const auto& p : song.parts)
        {
            const double m0 = p.start + 0.07, m1 = p.start + p.length - 0.07;
            if (p.type == Part::breath) { breathChange += rmsDb (quieter, m0, m1, sr) - rmsDb (out, m0, m1, sr); ++nb; }
            if (p.type == Part::vowel)  { vowelChange  += std::abs (rmsDb (quieter, m0, m1, sr) - rmsDb (out, m0, m1, sr)); ++nv; }
        }
        std::cout << "         RESPIRACIONES -12 dB: breaths " << breathChange / nb << " dB, syllables " << vowelChange / nv << " dB" << std::endl;
        check (std::abs (breathChange / nb + 12.0) < 1.5 && vowelChange / nv < 0.5, "RESPIRACIONES changes the breaths and nothing else");
        s.breathDb = 0.0f;

        // One breath by hand.
        {
            auto edited = a;
            int idx = -1;
            for (int i = 0; i < (int) edited.segments.size(); ++i) if (edited.segments[(size_t) i].breath) { idx = i; break; }
            int count = 0;
            for (auto& sg : edited.segments) count += sg.breath ? 1 : 0;
            if (count < 2) { check (false, "a single breath can be turned up by hand"); return; }
            edited.segments[(size_t) idx].offsetDb = 6.0f;
            const auto c2 = LevelEngine::computeCurve (edited, s);
            const auto& seg = edited.segments[(size_t) idx];
            const int mid = (seg.start + seg.end) / 2;
            int other = -1;
            for (int i = idx + 1; i < (int) edited.segments.size(); ++i) if (edited.segments[(size_t) i].breath) { other = i; break; }
            const int midOther = (edited.segments[(size_t) other].start + edited.segments[(size_t) other].end) / 2;
            check (std::abs (c2[(size_t) mid] - 6.0f) < 1.0f && std::abs (c2[(size_t) midOther] - curve[(size_t) midOther]) < 0.01f,
                   "a single breath can be turned up by hand");
        }

        // CUANTO 0 %: bit for bit the same audio.
        s.amount = 0.0f;
        const auto none = LevelEngine::computeCurve (a, s);
        const bool allZero = std::all_of (none.begin(), none.end(), [] (float v) { return v == 0.0f; });
        const auto same = applyCurve (song.audio, none, a.hop);
        check (allZero && same == song.audio, "CUANTO 0 % gives back the exact same audio, bit for bit");

        // Saved and loaded with the song.
        const auto back = LevelEngine::Analysis::fromMemory (a.toMemory());
        s.amount = 1.0f;
        const auto c3 = LevelEngine::computeCurve (back, s);
        double diff = 0;
        for (size_t i = 0; i < c3.size() && i < curve.size(); ++i) diff = juce::jmax (diff, (double) std::abs (c3[i] - curve[i]));
        check (back.isValid() && c3.size() == curve.size() && diff < 0.05, "the analysis survives saving and loading");
    }
}

namespace
{
    /** Like LEO's real test: a short take that is almost all singing (no real silence), a noisier
        room, louder breaths taken right between phrases with no pause on either side. */
    Song makeTightTake (double sr, juce::int64 seed, float breathGain = 0.11f, double breathLen = 0.30)
    {
        Song s;
        s.sr = sr;
        juce::Random rng (seed);
        double pos = 0.03;
        for (int phrase = 0; phrase < 4; ++phrase)
        {
            if (phrase > 0)
            {
                // the breath starts as the last note ends and runs into the next note
                s.parts.push_back ({ Part::breath, pos - 0.03, breathLen + 0.1 * rng.nextDouble(), breathGain, 0, 0 });
                pos += s.parts.back().length - 0.06;
            }
            const int syllables = 4 + rng.nextInt (3);
            for (int i = 0; i < syllables; ++i)
            {
                if (i > 0 && i % 3 == 0)
                {
                    s.parts.push_back ({ Part::sibilant, pos, 0.09, 0.22f, 0, 0 });
                    pos += 0.08;
                }
                const float db = -14.0f + 14.0f * rng.nextFloat();
                const double len = 0.18 + 0.2 * rng.nextDouble();
                s.parts.push_back ({ Part::vowel, pos, len, juce::Decibels::decibelsToGain (db),
                                     180.0 + 120.0 * rng.nextDouble(), rng.nextInt (5) });
                pos += len - 0.02;
            }
        }
        s.audio.assign ((size_t) ((pos + 0.05) * sr), 0.0f);
        render (s, rng);
        for (auto& v : s.audio) v += 0.0015f * (rng.nextFloat() * 2.0f - 1.0f); // noisy room, no silence
        return s;
    }

    void testRealTake (bool loudBreaths = false)
    {
        std::cout << (loudBreaths ? "Breaths close to the mic, almost as loud as the singing (LEO's 1:03)"
                                  : "Short take, all singing, breaths right between phrases") << std::endl;
        const double sr = 48000.0;
        const auto song = loudBreaths ? makeTightTake (sr, 5, 0.30f, 0.50) : makeTightTake (sr, 3);
        const auto a = LevelEngine::analyse (song.audio.data(), (juce::int64) song.audio.size(), sr);
        const auto mask = a.breathMask();
        auto share = [&] (const Part& p)
        {
            int in = 0, total = 0;
            for (int f = (int) ((p.start + 0.05) / LevelEngine::hopSeconds); f < (int) ((p.start + p.length - 0.05) / LevelEngine::hopSeconds); ++f)
                if (f >= 0 && f < (int) mask.size()) { ++total; in += mask[(size_t) f]; }
            return total > 0 ? (double) in / total : 0.0;
        };
        int breaths = 0, found = 0, sib = 0, sibAsBreath = 0, vowelAsBreath = 0;
        for (const auto& p : song.parts)
        {
            if (p.type == Part::breath) { ++breaths; if (share (p) > 0.6) ++found; }
            else if (p.type == Part::sibilant) { ++sib; if (share (p) > 0.3) ++sibAsBreath; }
            else if (share (p) > 0.1) ++vowelAsBreath;
        }
        std::cout << "         breaths found " << found << "/" << breaths << ", \"s\" taken for breath " << sibAsBreath << "/" << sib << std::endl;
        check (found == breaths, "breaths are found even with no pause around them");
        check (sibAsBreath == 0 && vowelAsBreath == 0, "no \"s\" or syllable is taken for a breath");

        LevelEngine::Settings s;
        const auto out = applyCurve (song.audio, LevelEngine::computeCurve (a, s), a.hop);
        s.breathDb = -12.0f;
        const auto quieter = applyCurve (song.audio, LevelEngine::computeCurve (a, s), a.hop);
        double change = 0; int nb = 0;
        for (const auto& p : song.parts)
            if (p.type == Part::breath)
            {
                const double m0 = p.start + 0.08, m1 = p.start + p.length - 0.08;
                change += rmsDb (quieter, m0, m1, sr) - rmsDb (out, m0, m1, sr); ++nb;
            }
        std::cout << "         RESPIRACIONES -12 dB moves the breaths " << change / juce::jmax (1, nb) << " dB" << std::endl;
        check (nb > 0 && change / nb < -8.0, "the RESPIRACIONES knob really moves these breaths");
    }

    void testSpeedAndEss()
    {
        std::cout << "VELOCIDAD and ESES" << std::endl;
        const double sr = 48000.0;
        auto song = makeSong (sr, 30.0, 21);
        // A swelling note inside each syllable (gets louder and softer), like real singing.
        for (const auto& p : song.parts)
            if (p.type == Part::vowel)
                for (int n = 0; n < (int) (p.length * sr); ++n)
                {
                    const auto k = (size_t) (p.start * sr) + (size_t) n;
                    if (k < song.audio.size())
                        song.audio[k] *= juce::Decibels::decibelsToGain (5.0f * (float) std::sin (juce::MathConstants<double>::pi * n / (p.length * sr)));
                }
        const auto a = LevelEngine::analyse (song.audio.data(), (juce::int64) song.audio.size(), sr);

        // How uneven the singing stays inside each syllable (60 ms pieces), per speed.
        auto unevenness = [&] (int speed)
        {
            LevelEngine::Settings st;
            st.speed = speed;
            const auto y = applyCurve (song.audio, LevelEngine::computeCurve (a, st), a.hop);
            double sum = 0; int c = 0;
            for (const auto& p : song.parts)
            {
                if (p.type != Part::vowel || p.length < 0.25) continue;
                std::vector<double> v;
                for (double t = p.start + 0.04; t + 0.06 <= p.start + p.length - 0.04; t += 0.03)
                    v.push_back (rmsDb (y, t, t + 0.06, sr));
                if (v.size() < 2) continue;
                sum += *std::max_element (v.begin(), v.end()) - *std::min_element (v.begin(), v.end());
                ++c;
            }
            return sum / juce::jmax (1, c);
        };
        const double slow = unevenness (LevelEngine::slow), autoS = unevenness (LevelEngine::autoSpeed), fast = unevenness (LevelEngine::fast);
        std::cout << "         movement left inside a syllable: LENTO " << slow << " dB, AUTO " << autoS << " dB, RAPIDO " << fast << " dB" << std::endl;
        check (fast < autoS && autoS < slow, "RAPIDO follows the voice closer than AUTO, and AUTO closer than LENTO");
        check (fast < 2.0, "RAPIDO levels nearly word by word");

        // Smooth in every speed.
        for (int sp = 0; sp < 3; ++sp)
        {
            LevelEngine::Settings st;
            st.speed = sp;
            st.essDb = -10.0f;
            const auto c = LevelEngine::computeCurve (a, st);
            double worst = 0;
            for (size_t i = 1; i < c.size(); ++i) worst = juce::jmax (worst, (double) std::abs (c[i] - c[i - 1]));
            const double perMs = worst / (LevelEngine::hopSeconds * 1000.0);
            if (sp == 2 || perMs >= 1.5)
                std::cout << "         fastest change at speed " << sp << ": " << perMs << " dB per ms" << std::endl;
            check (perMs < 1.5, "speed " + juce::String (sp) + ": still no jumps (no clicks)");
        }

        // ESES -8 dB: only the "s" sounds go down.
        LevelEngine::Settings st;
        const auto base = applyCurve (song.audio, LevelEngine::computeCurve (a, st), a.hop);
        st.essDb = -8.0f;
        const auto deEssed = applyCurve (song.audio, LevelEngine::computeCurve (a, st), a.hop);
        double sChange = 0, vChange = 0; int ns = 0, nv = 0;
        for (const auto& p : song.parts)
        {
            const double m0 = p.start + 0.03, m1 = p.start + p.length - 0.03;
            if (p.type == Part::sibilant) { sChange += rmsDb (deEssed, m0, m1, sr) - rmsDb (base, m0, m1, sr); ++ns; }
            if (p.type == Part::vowel) { vChange += std::abs (rmsDb (deEssed, p.start + 0.07, p.start + p.length - 0.07, sr)
                                                              - rmsDb (base, p.start + 0.07, p.start + p.length - 0.07, sr)); ++nv; }
        }
        std::cout << "         ESES -8 dB: \"s\" " << sChange / ns << " dB, syllables " << vChange / nv << " dB" << std::endl;
        check (sChange / ns < -6.0 && vChange / nv < 0.5, "ESES lowers the \"s\" sounds and leaves the singing alone");
    }
}

namespace
{
    /** "por qué": a "p" is a short closed silence and a sudden puff of air before the vowel.
        It must not be taken for a breath, and a real breath right before a "p" must stop
        before the puff (so RESPIRACIONES never eats the start of the word). */
    void testPlosive()
    {
        std::cout << "The \"p\" in \"por que\" is not a breath" << std::endl;
        const double sr = 48000.0;
        juce::Random rng (11);
        std::vector<float> x;
        auto vowel = [&] (double len, double f0)
        {
            const int n = (int) (len * sr);
            for (int i = 0; i < n; ++i)
            {
                const double t = i / sr;
                double v = 0;
                for (int h = 1; h <= 12; ++h) v += std::sin (juce::MathConstants<double>::twoPi * f0 * h * t) / h;
                const double env = juce::jmin (1.0, juce::jmin (i / (0.015 * sr), (n - i) / (0.015 * sr)));
                x.push_back ((float) (0.15 * v * env));
            }
        };
        auto noise = [&] (double len, float gain, double lowpass)
        {
            const int n = (int) (len * sr);
            float lp = 0;
            const float k = (float) std::exp (-juce::MathConstants<double>::twoPi * lowpass / sr);
            for (int i = 0; i < n; ++i)
            {
                lp = k * lp + (1 - k) * (rng.nextFloat() * 2 - 1);
                const double env = juce::jmin (1.0, juce::jmin (i / (0.06 * sr), (n - i) / (0.06 * sr)));
                x.push_back ((float) (gain * lp * env));
            }
        };
        auto puff = [&]
        {
            for (int i = 0; i < (int) (0.012 * sr); ++i) x.push_back (0.25f * (rng.nextFloat() * 2 - 1) * (1.0f - (float) i / (0.012f * (float) sr)));
        };
        auto closure = [&] (double len) { for (int i = 0; i < (int) (len * sr); ++i) x.push_back (0.0004f * (rng.nextFloat() * 2 - 1)); };
        std::vector<std::pair<double, double>> puffs;
        for (int phrase = 0; phrase < 6; ++phrase)
        {
            // a real breath, then the closed "p" and its puff, then "or"
            noise (0.40, 0.25f, 3000.0);
            closure (0.05);
            puffs.push_back ({ x.size() / sr, x.size() / sr + 0.012 });
            puff();
            vowel (0.35, 200.0 + 20 * phrase);
            vowel (0.30, 230.0);
            // a "p" between two words, no breath
            closure (0.07);
            puffs.push_back ({ x.size() / sr, x.size() / sr + 0.012 });
            puff();
            vowel (0.40, 210.0);
            closure (0.3);
        }
        const auto a = LevelEngine::analyse (x.data(), (juce::int64) x.size(), sr);
        const auto mask = a.breathMask();
        int puffAsBreath = 0;
        for (auto& p : puffs)
        {
            bool any = false;
            for (int f = (int) (p.first / LevelEngine::hopSeconds); f <= (int) ((p.second + 0.03) / LevelEngine::hopSeconds); ++f)
                any = any || (f < (int) mask.size() && mask[(size_t) f]);
            puffAsBreath += any ? 1 : 0;
        }
        int breaths = 0;
        for (auto& sg : a.segments) breaths += sg.breath ? 1 : 0;
        std::cout << "         \"p\" taken as breath " << puffAsBreath << "/" << puffs.size() << ", breaths found " << breaths << " (6 real)" << std::endl;
        check (puffAsBreath == 0, "a \"p\" (closed silence + puff) is never marked as breath, alone or right after a breath");
        check (breaths >= 6, "the real breaths before the \"p\" are still found");
    }
}

#ifndef PML_ENGINE_ONLY
void testPlugin (const juce::String& screenshot);
#endif

#ifndef PML_ENGINE_ONLY
// LACH Level Choirs: the coros in the song share their knobs (IGUAL A TODOS).
void testChoirLink()
{
    std::cout << "Choir link" << std::endl;
    LevelProcessor a, b;
    auto& link = a.getLink();
    check (&link == &b.getLink() && link.getMembers().size() >= 2, "every coro joins the same list");
    auto set = [] (LevelProcessor& p, const char* id, float v)
    { auto* prm = p.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
    auto get = [] (LevelProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
    link.syncNow();
    set (a, "amount", 70.0f);
    set (a, "breath", -20.0f);
    link.syncNow();
    check (std::abs (get (b, "amount") - 70.0f) < 0.6f && std::abs (get (b, "breath") + 20.0f) < 0.2f,
           "a knob moved on one coro moves on the others");
    set (b, "ess", -6.0f);
    link.syncNow();
    check (std::abs (get (a, "ess") + 6.0f) < 0.2f, "...in both directions");
    set (b, "together", 0.0f);
    set (a, "amount", 40.0f);
    link.syncNow();
    check (std::abs (get (b, "amount") - 70.0f) < 0.6f, "IGUAL A TODOS off: this coro keeps its own knobs");
    set (b, "together", 1.0f);
    link.syncNow();
    check (std::abs (get (b, "amount") - 40.0f) < 0.6f, "IGUAL A TODOS on again: it takes the group's knobs");
    {
        LevelProcessor c;
        link.syncNow();
        check (std::abs (get (c, "amount") - 40.0f) < 0.6f && std::abs (get (a, "amount") - 40.0f) < 0.6f,
               "a coro added later takes the group's knobs (and does not reset the others)");
        check (c.getTrackName().startsWith ("CORO "), "no name from the host: CORO n");
        c.updateTrackProperties ({ "Coro alto", {} });
        check (c.getTrackName() == "CORO ALTO", "the track's name from Ableton");
    }
    check (link.getMembers().size() == 2, "a deleted coro leaves the list");
    link.captureAll();
    check (a.getStage() == LevelProcessor::Stage::armed && b.getStage() == LevelProcessor::Stage::armed, "CAPTURAR TODOS arms every coro");
    link.captureAll();
    check (a.getStage() != LevelProcessor::Stage::armed && b.getStage() != LevelProcessor::Stage::armed, "DETENER TODOS");
}
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<LevelProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    testEngine (48000.0);
    testEngine (44100.0);
    testRealTake();
    testRealTake (true);
    testPlosive();
    testSpeedAndEss();
#ifndef PML_ENGINE_ONLY
    testChoirLink();
    testPlugin (argc > 1 ? juce::String (argv[1]) : juce::String());
#else
    juce::ignoreUnused (argc, argv);
#endif
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}

#ifndef PML_ENGINE_ONLY
//==============================================================================
void testPlugin (const juce::String& screenshot)
{
    std::cout << "Plugin (simulated Ableton)" << std::endl;
    const double sr = 48000.0;
    const int block = 512;
    const auto song = makeSong (sr, 24.0, 11);
    const int length = (int) song.audio.size();

    struct Head : juce::AudioPlayHead
    {
        juce::int64 pos = 0; bool playing = false;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (playing);
            p.setTimeInSamples (pos);
            p.setBpm (120.0);
            return p;
        }
    } head;

    LevelProcessor proc;
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    check (proc.setBusesLayout (layout), "accepts stereo in/out");
    proc.setPlayHead (&head);
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);

    const juce::int64 songOffset = (juce::int64) (2.0 * sr); // the vocal starts 2 s into the song
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    std::vector<float> outL ((size_t) length), outR ((size_t) length);
    auto inL = [&] (int i) { return song.audio[(size_t) i]; };
    auto inR = [&] (int i) { return 0.8f * song.audio[(size_t) i]; };

    auto runPass = [&] (LevelProcessor& p, bool tick)
    {
        head.playing = true;
        for (int s = 0; s < length; s += block)
        {
            head.pos = songOffset + s;
            const int n = juce::jmin (block, length - s);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, inL (s + i)); buf.setSample (1, i, inR (s + i)); }
            p.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) { outL[(size_t) (s + i)] = buf.getSample (0, i); outR[(size_t) (s + i)] = buf.getSample (1, i); }
            if (tick && (s / block) % 16 == 0) p.runBackgroundNow(); // the message thread keeps up
        }
        head.playing = false;
        buf.setSize (2, block, false, false, true);
        buf.clear();
        p.processBlock (buf, midi); // the host stops
    };
    auto untouched = [&]
    {
        for (int i = 0; i < length; ++i)
            if (outL[(size_t) i] != inL (i) || outR[(size_t) i] != inR (i)) return false;
        return true;
    };

    proc.startCapture();
    check (proc.getStage() == LevelProcessor::Stage::armed, "CAPTURAR arms the capture");
    runPass (proc, true);
    check (untouched(), "while recording, the track sounds exactly as it is");
    check (proc.getStage() == LevelProcessor::Stage::analysing, "STOP starts the analysis");
    check (proc.getCaptureOrigin() == songOffset && proc.getCaptureLength() == length, "the capture knows where it sits in the song");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    check (proc.waitUntilIdle (60000) && proc.getStage() == LevelProcessor::Stage::ready, "analysis finishes");
    check (std::abs (proc.getHostBpm() - 120.0) < 1.0e-6 && proc.getBeatsPerBar() == 4, "it knows Ableton's tempo and bars (for the bar numbers)");
    std::cout << "         24 s analysed in " << (int) (juce::Time::getMillisecondCounterHiRes() - t0) << " ms" << std::endl;

    // Playback = the input times the engine's curve.
    runPass (proc, false);
    std::vector<float> mono ((size_t) length);
    for (int i = 0; i < length; ++i) mono[(size_t) i] = 0.5f * (inL (i) + inR (i));
    const auto a = LevelEngine::analyse (mono.data(), length, sr);
    const auto expect = applyCurve (song.audio, LevelEngine::computeCurve (a, {}), a.hop);
    double maxErr = 0, ratioErr = 0;
    for (int i = 0; i < length; ++i)
    {
        maxErr = juce::jmax (maxErr, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        ratioErr = juce::jmax (ratioErr, (double) std::abs (outR[(size_t) i] - 0.8f * outL[(size_t) i]));
    }
    check (maxErr < 1.0e-5, "playback applies the leveling curve at the right spot of the song");
    check (ratioErr < 1.0e-6, "left and right get the same volume (stereo image untouched)");
    {
        std::vector<double> lv;
        for (const auto& p : song.parts)
            if (p.type == Part::vowel)
            {
                std::vector<float> o (outL.begin(), outL.end());
                lv.push_back (rmsDb (o, p.start + 0.06, p.start + p.length - 0.06, sr));
            }
        double mean = 0; for (auto v : lv) mean += v; mean /= (double) lv.size();
        double sd = 0; for (auto v : lv) sd += (v - mean) * (v - mean);
        sd = std::sqrt (sd / (double) lv.size());
        std::cout << "         syllable spread in the plugin's output: " << sd << " dB" << std::endl;
        check (sd < 1.0, "in the song, every syllable comes out at the same level");
    }

    // ESCUCHAR NIVELADA off, and CUANTO 0 %: bit for bit the original.
    proc.apvts.getParameter ("listen")->setValueNotifyingHost (0.0f);
    runPass (proc, false);
    check (untouched(), "ESCUCHAR NIVELADA off: exactly the original");
    proc.apvts.getParameter ("listen")->setValueNotifyingHost (1.0f);
    proc.apvts.getParameter ("amount")->setValueNotifyingHost (0.0f);
    proc.waitUntilIdle (5000);
    runPass (proc, false);
    check (untouched(), "CUANTO 0 %: exactly the original, bit for bit");
    proc.apvts.getParameter ("amount")->setValueNotifyingHost (1.0f);
    proc.waitUntilIdle (5000);

    // Outside the captured part, untouched.
    {
        head.playing = true;
        head.pos = 0; // before the vocal starts
        buf.setSize (2, block, false, false, true);
        for (int i = 0; i < block; ++i) { buf.setSample (0, i, 0.3f); buf.setSample (1, i, 0.3f); }
        proc.processBlock (buf, midi);
        bool same = true;
        for (int i = 0; i < block; ++i) same = same && buf.getSample (0, i) == 0.3f;
        head.playing = false;
        check (same, "before the captured part, the track is untouched");
    }

    // Edit one breath by hand.
    {
        LevelProcessor::Display d;
        int gen = -1;
        proc.getDisplay (d, gen);
        int idx = -1;
        for (int i = 0; i < (int) d.segments.size(); ++i) if (d.segments[(size_t) i].breath) { idx = i; break; }
        proc.setBreathOffset (idx, -9.0f);
        proc.getDisplay (d, gen);
        const int mid = (d.segments[(size_t) idx].start + d.segments[(size_t) idx].end) / 2;
        check (std::abs (d.curveDb[(size_t) mid] + 9.0f) < 1.0f, "dragging one breath changes its volume");
        proc.toggleBreath (idx);
        proc.getDisplay (d, gen);
        check (! d.segments[(size_t) idx].breath, "right-click turns a wrong breath into voice");
        proc.toggleBreath (idx);
        proc.resetBreath (idx);

        // DESHACER / REHACER: a knob move and a breath edit, back and forth.
        proc.runBackgroundNow();
        auto* amt = proc.apvts.getParameter ("amount");
        const float before = proc.apvts.getRawParameterValue ("amount")->load();
        amt->setValueNotifyingHost (amt->convertTo0to1 (40.0f));
        proc.runBackgroundNow();
        proc.setBreathOffset (idx, 5.0f);
        proc.undo(); // the breath goes back
        proc.getDisplay (d, gen);
        const bool breathBack = std::abs (d.segments[(size_t) idx].offsetDb) < 0.01f;
        proc.undo(); // then the knob
        const bool knobBack = std::abs (proc.apvts.getRawParameterValue ("amount")->load() - before) < 0.5f;
        proc.redo();
        const bool knobAgain = std::abs (proc.apvts.getRawParameterValue ("amount")->load() - 40.0f) < 0.5f;
        proc.redo();
        proc.getDisplay (d, gen);
        const bool breathAgain = std::abs (d.segments[(size_t) idx].offsetDb - 5.0f) < 0.01f;
        std::cout << "         undo breath " << breathBack << ", undo knob " << knobBack << ", redo knob " << knobAgain
                  << ", redo breath " << breathAgain << std::endl;
        check (breathBack && knobBack && knobAgain && breathAgain && ! proc.canRedo(), "DESHACER and REHACER step back and forth through knob moves and breath edits");
        proc.undo(); proc.undo();
        proc.resetBreath (idx);
        amt->setValueNotifyingHost (amt->convertTo0to1 (before));
        proc.runBackgroundNow();

        // Scissors (Alt + click): cut one breath in two, move only the second half, undo.
        {
            proc.getDisplay (d, gen);
            const int count = (int) d.segments.size();
            const auto sg = d.segments[(size_t) idx];
            const int cut = (sg.start + sg.end) / 2;
            const bool cutOk = proc.splitSegment (idx, cut);
            proc.setBreathOffset (idx + 1, -12.0f);
            proc.getDisplay (d, gen);
            const bool twoPieces = (int) d.segments.size() == count + 1 && d.segments[(size_t) idx].end == cut
                                   && d.segments[(size_t) idx + 1].start == cut && d.segments[(size_t) idx + 1].breath;
            const float leftDb = d.curveDb[(size_t) (sg.start + cut) / 2], rightDb = d.curveDb[(size_t) (cut + sg.end) / 2];
            proc.undo(); proc.undo();
            proc.getDisplay (d, gen);
            const bool back = (int) d.segments.size() == count;
            std::cout << "         scissors: left " << leftDb << " dB, right " << rightDb << " dB, undo back " << back << std::endl;
            check (cutOk && twoPieces && rightDb < leftDb - 6.0f && back, "Alt + click cuts a breath in two; each piece moves alone; DESHACER joins it again");
        }

        // The yellow voice: drag a whole phrase, cut a piece out of it and move only that.
        {
            proc.getDisplay (d, gen);
            const int count = (int) d.segments.size();
            int f = -1;
            for (int i = (int) d.kind.size() / 3; i < (int) d.kind.size(); ++i)
                if (d.kind[(size_t) i] == LevelEngine::voiced) { bool ok = true; for (int j = i; j < i + 60 && ok; ++j) ok = j < (int) d.kind.size() && d.kind[(size_t) j] == LevelEngine::voiced; if (ok) { f = i + 30; break; } }
            const auto before = d.curveDb;
            const int v = proc.voicePieceAt (f, true);
            proc.setBreathOffset (v, 4.0f);
            proc.getDisplay (d, gen);
            const auto& ph = d.segments[(size_t) v];
            const bool phraseUp = ph.user && ph.start < f - 20 && ph.end > f + 20 && std::abs (d.curveDb[(size_t) f] - before[(size_t) f] - 4.0f) < 0.2f;
            const bool cut = proc.cutVoice (f + 10);
            proc.getDisplay (d, gen);
            const int right = proc.voicePieceAt (f + 15, false);
            proc.setBreathOffset (right, -3.0f);
            proc.getDisplay (d, gen);
            const float leftNow = d.curveDb[(size_t) f] - before[(size_t) f], rightNow = d.curveDb[(size_t) f + 20] - before[(size_t) f + 20];
            float worstStep = 0.0f;
            for (int i = f - 5; i < f + 30; ++i) worstStep = juce::jmax (worstStep, std::abs ((d.curveDb[(size_t) i + 1] - before[(size_t) i + 1]) - (d.curveDb[(size_t) i] - before[(size_t) i])));
            std::cout << "         voice piece: phrase +4 " << phraseUp << ", after the cut left " << leftNow << " dB, right " << rightNow
                      << " dB, biggest step " << worstStep << " dB per 5 ms" << std::endl;
            check (phraseUp && cut && std::abs (leftNow - 4.0f) < 0.3f && std::abs (rightNow + 3.0f) < 0.3f && worstStep < 2.0f,
                   "dragging the yellow moves its phrase; Alt + click cuts the voice so one piece moves alone, with no jump");
            // dragging sideways: exactly the chosen frames, trimming the pieces it overlaps
            const int sel = proc.addVoicePiece (f + 5, f + 25);
            proc.getDisplay (d, gen);
            int users = 0; bool overlap = false;
            for (const auto& sg : d.segments) if (sg.user) { ++users; if (sg.start < f + 25 && sg.end > f + 5 && ! (sg.start == f + 5 && sg.end == f + 25)) overlap = true; }
            check (sel >= 0 && d.segments[(size_t) sel].start == f + 5 && d.segments[(size_t) sel].end == f + 25 && ! overlap,
                   "dragging sideways chooses exactly that piece (no automatic choice)");
            for (int i = (int) d.segments.size() - 1; i >= 0; --i) if (d.segments[(size_t) i].user) proc.removeSegment (i);
            juce::ignoreUnused (users, right, v);
            proc.getDisplay (d, gen);
            check ((int) d.segments.size() == count && std::abs (d.curveDb[(size_t) f] - before[(size_t) f]) < 0.01f, "right-click removes the pieces again");
        }

        // Cmd + drag: drawing the white line by hand, millimetric, with undo and saving.
        {
            proc.getDisplay (d, gen);
            const int f0 = (int) d.curveDb.size() / 2;
            const auto before = d.curveDb;
            proc.beginHandStroke();
            proc.drawHand (f0, 6.0f, f0 + 20, 6.0f);
            proc.drawHand (f0 + 20, 6.0f, f0 + 40, -6.0f);
            proc.endHandStroke();
            proc.getDisplay (d, gen);
            const bool flat = std::abs (d.curveDb[(size_t) f0 + 10] - 6.0f) < 0.1f;
            const bool slope = std::abs (d.curveDb[(size_t) f0 + 30] - 0.0f) < 0.4f;
            const bool outside = std::abs (d.curveDb[(size_t) f0 - 20] - before[(size_t) f0 - 20]) < 0.01f;
            juce::MemoryBlock state;
            proc.getStateInformation (state);
            LevelProcessor again;
            again.setStateInformation (state.getData(), (int) state.getSize());
            LevelProcessor::Display d2; int g2 = -1;
            again.getDisplay (d2, g2);
            const bool saved = d2.curveDb.size() == d.curveDb.size() && std::abs (d2.curveDb[(size_t) f0 + 10] - 6.0f) < 0.1f;
            proc.undo();
            proc.getDisplay (d, gen);
            const bool undone = std::abs (d.curveDb[(size_t) f0 + 10] - before[(size_t) f0 + 10]) < 0.01f;
            proc.redo();
            proc.getDisplay (d, gen);
            const bool redone = std::abs (d.curveDb[(size_t) f0 + 10] - 6.0f) < 0.1f;
            proc.clearHand (0, (int) d.curveDb.size());
            proc.getDisplay (d, gen);
            const bool cleared = std::abs (d.curveDb[(size_t) f0 + 10] - before[(size_t) f0 + 10]) < 0.01f;
            std::cout << "         drawn: flat " << flat << " slope " << slope << " outside untouched " << outside << " saved " << saved
                      << " undo " << undone << " redo " << redone << " rubbed out " << cleared << std::endl;
            check (flat && slope && outside && saved && undone && redone && cleared,
                   "Cmd + drag draws the white line exactly where the mouse goes; saved with the song; DESHACER/REHACER; Cmd + right-click rubs it out");
        }

        // Cmd + click: listening inside the plugin while the song is stopped.
        {
            head.playing = false;
            proc.getDisplay (d, gen);
            int f = -1;
            for (int i = 0; i < (int) d.curveDb.size(); ++i) if (d.kind[(size_t) i] == LevelEngine::voiced && std::abs (d.curveDb[(size_t) i]) > 2.0f) { f = i; break; }
            proc.startPreview (f);
            const auto end = juce::Time::getMillisecondCounter() + 10000;
            while (! proc.isPreviewing() && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (10);
            while (proc.getPreviewPosition() < 0 && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (10);
            juce::AudioBuffer<float> b (2, 4800);
            juce::MidiBuffer m;
            for (int k = 0; k < 3; ++k) { b.clear(); proc.processBlock (b, m); }
            const auto pos = proc.getPreviewPosition();
            // compare with the take at that spot times the curve
            const auto& take = song.audio;
            const int at = (int) (pos - 1);
            const float g = juce::Decibels::decibelsToGain (d.curveDb[(size_t) juce::jlimit (0, (int) d.curveDb.size() - 1, at / d.hop)]);
            double err = 0, ref = 0;
            for (int i = 0; i < 480; ++i)
            {
                const int si = at - 479 + i;
                const float want = take[(size_t) si] * g;
                err += std::pow (b.getSample (0, 4800 - 480 + i) - want, 2.0); ref += want * want;
            }
            const bool moving = pos > (juce::int64) f * d.hop + 3 * 4800 - 10;
            proc.stopPreview();
            for (int k = 0; k < 2; ++k) { b.clear(); proc.processBlock (b, m); }
            const bool stopped = proc.getPreviewPosition() < 0 && b.getMagnitude (0, 2400, 2400) < 1.0e-6f;
            std::cout << "         preview from frame " << f << ": position " << pos << ", error " << 10 * std::log10 ((err + 1e-20) / (ref + 1e-20)) << " dB, stopped " << stopped << std::endl;
            check (moving && err < ref * 0.01 && stopped, "Cmd + click plays the leveled voice from that point with the song stopped, and stops again");
            head.playing = false;
        }
    }

    // Leveled WAV for drag and drop.
    {
        const auto end = juce::Time::getMillisecondCounter() + 20000;
        while (! proc.isExportReady() && juce::Time::getMillisecondCounter() < end) { proc.runBackgroundNow(); juce::Thread::sleep (50); }
        proc.waitUntilIdle (10000);
        bool ok = proc.isExportReady();
        if (ok)
        {
            runPass (proc, false);
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (proc.getExportFile()));
            ok = r != nullptr && r->numChannels == 2 && r->lengthInSamples == songOffset + length && r->bitsPerSample == 32;
            if (ok)
            {
                juce::AudioBuffer<float> f (2, length);
                r->read (&f, 0, length, songOffset, true, true);
                double err = 0;
                for (int i = 0; i < length; ++i)
                    err = juce::jmax (err, (double) std::abs (f.getSample (0, i) - outL[(size_t) i]) + std::abs (f.getSample (1, i) - outR[(size_t) i]));
                ok = err < 1.0e-6;
            }
        }
        check (ok, "the leveled WAV (32-bit, stereo, starts at bar 1) matches what you hear");
    }

    // Saved with the song and brought back.
    {
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        std::cout << "         saved state: " << state.getSize() / 1024 << " KB for 24 s" << std::endl;
        LevelProcessor restored;
        restored.setBusesLayout (layout);
        restored.setPlayHead (&head);
        restored.setRateAndBufferSizeDetails (sr, block);
        restored.prepareToPlay (sr, block);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        const auto before = outL;
        runPass (restored, false);
        double err = 0;
        for (size_t i = 0; i < before.size(); ++i) err = juce::jmax (err, (double) std::abs (outL[i] - before[i]));
        std::cout << "         after reopening, biggest difference: " << err << std::endl;
        check (restored.getStage() == LevelProcessor::Stage::ready && err < 1.0e-3, "reopening the song brings the leveling back");
    }

    // Freeze in Ableton: rendered faster than real time, with no time for the message thread.
    {
        LevelProcessor frozen;
        frozen.setBusesLayout (layout);
        frozen.setPlayHead (&head);
        frozen.setRateAndBufferSizeDetails (sr, block);
        frozen.setNonRealtime (true);
        frozen.prepareToPlay (sr, block);
        frozen.startCapture();
        runPass (frozen, false); // no timer ticks at all
        const bool full = frozen.getCaptureLength() == length;
        frozen.waitUntilIdle (60000);
        frozen.setNonRealtime (false);
        const auto before = outL;
        runPass (frozen, false);
        double err = 0;
        for (int i = 0; i < length; ++i) err = juce::jmax (err, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        std::cout << "         freeze capture: " << frozen.getCaptureLength() << " of " << length << " samples, difference " << err << std::endl;
        check (full && frozen.getStage() == LevelProcessor::Stage::ready && err < 1.0e-4, "Freeze (faster than real time) captures the whole take with no gaps");
    }

    // Drag the vocal file in: analysed at once, then it finds its own place in the song.
    {
        const auto wavFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lach-level-test-voz.wav");
        wavFile.deleteFile();
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 32, {}, 0));
            os.release();
            juce::AudioBuffer<float> b (2, length);
            for (int i = 0; i < length; ++i) { b.setSample (0, i, inL (i)); b.setSample (1, i, inR (i)); }
            w->writeFromAudioSampleBuffer (b, 0, length);
        }
        LevelProcessor dropped;
        dropped.setBusesLayout (layout);
        dropped.setPlayHead (&head);
        dropped.setRateAndBufferSizeDetails (sr, block);
        dropped.prepareToPlay (sr, block);
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        dropped.loadFile (wavFile);
        dropped.waitUntilIdle (60000);
        const auto loadMs = juce::Time::getMillisecondCounterHiRes() - t1;
        check (dropped.getStage() == LevelProcessor::Stage::locating, "a dropped file is analysed and waits for PLAY");
        std::cout << "         24 s file loaded and analysed in " << (int) loadMs << " ms" << std::endl;

        // Press play 8 s into the vocal, like jumping into the middle of the song.
        head.playing = true;
        const int from = (int) (8.0 * sr);
        double heard = 0.0;
        for (int s = from; s < length && dropped.getStage() == LevelProcessor::Stage::locating; s += block)
        {
            head.pos = songOffset + s;
            const int nn = juce::jmin (block, length - s);
            buf.setSize (2, nn, false, false, true);
            for (int i = 0; i < nn; ++i) { buf.setSample (0, i, inL (s + i)); buf.setSample (1, i, inR (s + i)); }
            dropped.processBlock (buf, midi);
            if ((s / block) % 4 == 0) { dropped.runBackgroundNow(); juce::Thread::sleep (2); }
            heard = (s - from) / sr;
        }
        head.playing = false;
        dropped.waitUntilIdle (10000);
        const auto origin = dropped.getCaptureOrigin();
        std::cout << "         found its place after " << heard << " s of playing; start " << origin << " (real " << songOffset << ")" << std::endl;
        check (dropped.getStage() == LevelProcessor::Stage::ready && std::abs (origin - songOffset) <= 120,
               "it finds where the voice sits in the song by itself (within 2.5 ms)");

        runPass (dropped, false);
        double err = 0;
        for (int i = 0; i < length; ++i) err = juce::jmax (err, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        std::cout << "         biggest difference vs capturing: " << err << std::endl;
        check (err < 0.01, "a dropped file levels the same as a capture");

        // The clip placed off the 5 ms grid (any spot in the song), started near the end.
        {
            dropped.loadFile (wavFile);
            dropped.waitUntilIdle (60000);
            const juce::int64 off2 = (juce::int64) (31.7 * sr) + 77;
            head.playing = true;
            for (int s2 = (int) (15.0 * sr); s2 < length && dropped.getStage() == LevelProcessor::Stage::locating; s2 += block)
            {
                head.pos = off2 + s2;
                const int nn = juce::jmin (block, length - s2);
                buf.setSize (2, nn, false, false, true);
                for (int i = 0; i < nn; ++i) { buf.setSample (0, i, inL (s2 + i)); buf.setSample (1, i, inR (s2 + i)); }
                dropped.processBlock (buf, midi);
                if ((s2 / block) % 4 == 0) { dropped.runBackgroundNow(); juce::Thread::sleep (2); }
            }
            head.playing = false;
            dropped.waitUntilIdle (10000);
            std::cout << "         off-grid clip: found start " << dropped.getCaptureOrigin() << " (real " << off2 << ")" << std::endl;
            check (dropped.getStage() == LevelProcessor::Stage::ready && std::abs (dropped.getCaptureOrigin() - off2) <= 120,
                   "it also finds a clip placed anywhere, starting play near the end");
        }
        wavFile.deleteFile();
    }

    // BORRAR: back to the original.
    {
        LevelProcessor other;
        other.setBusesLayout (layout);
        other.setPlayHead (&head);
        other.setRateAndBufferSizeDetails (sr, block);
        other.prepareToPlay (sr, block);
        other.startCapture();
        runPass (other, true);
        other.waitUntilIdle (60000);
        other.clearAll();
        runPass (other, false);
        check (untouched(), "BORRAR: the track sounds as recorded again");
    }

    if (screenshot.isNotEmpty())
    {
        juce::PNGImageFormat png;
        const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
        auto save = [&] (juce::Component& c, const juce::File& f, float scale)
        {
            auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
            f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        };
        // Playing, somewhere in the middle.
        head.playing = true;
        head.pos = songOffset + (juce::int64) (9.3 * sr);
        buf.setSize (2, block, false, false, true);
        for (int i = 0; i < block; ++i) { buf.setSample (0, i, inL ((int) (9.3 * sr) + i)); buf.setSample (1, i, inR ((int) (9.3 * sr) + i)); }
        proc.processBlock (buf, midi);
        // More coros in the song, as Ableton names them (the list on the left).
        proc.updateTrackProperties ({ "Coro 1 Alto", juce::Colour (0xffffa64d) });
        LevelProcessor coro2, coro3, coro4;
        coro2.updateTrackProperties ({ "Coro 2 Medio", juce::Colour (0xffb08cff) });
        coro3.updateTrackProperties ({ "Coro 3 Bajo", juce::Colour (0xff6cc6e8) });
        coro4.updateTrackProperties ({ "Coro 4 Doble", juce::Colour (0xff8be07a) });
        {
            juce::MemoryBlock state;
            proc.getStateInformation (state);
            coro2.setStateInformation (state.getData(), (int) state.getSize());
            coro3.setStateInformation (state.getData(), (int) state.getSize());
            coro2.waitUntilIdle (30000); coro3.waitUntilIdle (30000);
            coro2.runBackgroundNow(); coro3.runBackgroundNow();
        }
        coro4.startCapture();
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<LevelEditor*> (ed.get());
        e->refreshNow();
        save (*ed, out, 2.0f);
        std::cout << "  interface picture: " << out.getFullPathName() << std::endl;

        // RAPIDO + ESES -6 dB: the "s" sounds being moved show in pink.
        {
            auto setParam = [&] (const char* id, float v)
            { auto* prm = proc.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
            setParam ("speed", 2.0f);
            setParam ("ess", -6.0f);
            proc.runBackgroundNow();
            e->refreshNow();
            e->getPanel().getScreen().setView (0.30, 0.25);
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-eses.png"), 2.0f);
            e->getPanel().getScreen().setView (0.0, 1.0);
            setParam ("speed", 1.0f);
            setParam ("ess", 0.0f);
            proc.runBackgroundNow();
            e->refreshNow();
        }

        // Zoomed in on a phrase with a breath selected.
        {
            LevelProcessor::Display d;
            int gen = -1;
            proc.getDisplay (d, gen);
            int idx = -1;
            for (int i = 0; i < (int) d.segments.size(); ++i) if (d.segments[(size_t) i].breath && d.segments[(size_t) i].start > 600) { idx = i; break; }
            proc.setBreathOffset (idx, -6.0f);
            const double n = (double) d.peak.size();
            e->getPanel().getScreen().setView ((d.segments[(size_t) idx].start - 60) / n, 700.0 / n);
            e->getPanel().getScreen().selectSegment (idx);
            e->refreshNow();
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-zoom.png"), 2.0f);
            proc.resetBreath (idx);
            e->getPanel().getScreen().setView (0.0, 1.0);
            e->getPanel().getScreen().selectSegment (-1);
        }
        // Cmd + drag: a hand-drawn dip and bump on the white line.
        {
            LevelProcessor::Display d;
            int gen = -1;
            proc.getDisplay (d, gen);
            const double n = (double) d.peak.size();
            const int f0 = 1300;
            proc.beginHandStroke();
            proc.drawHand (f0, -2.0f, f0 + 60, -9.0f);
            proc.drawHand (f0 + 60, -9.0f, f0 + 120, -9.0f);
            proc.drawHand (f0 + 120, -9.0f, f0 + 180, 4.0f);
            proc.drawHand (f0 + 180, 4.0f, f0 + 260, 2.0f);
            proc.endHandStroke();
            e->getPanel().getScreen().setView ((f0 - 200) / n, 700.0 / n);
            e->refreshNow();
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-dibujo.png"), 2.0f);
            proc.clearHand (0, (int) n);
            e->getPanel().getScreen().setView (0.0, 1.0);
        }
        // Cmd + Option + drag with a shaky hand: the line stays totally flat.
        {
            LevelProcessor::Display d;
            int gen = -1;
            proc.getDisplay (d, gen);
            const auto before = d.curveDb;
            auto& sc = e->getPanel().getScreen();
            sc.setView (0.3, 0.2);
            const auto b = sc.getLocalBounds().toFloat();
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            const auto mods = juce::ModifierKeys (juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier
                                                  | juce::ModifierKeys::leftButtonModifier);
            const juce::Point<float> down (b.getX() + b.getWidth() * 0.3f, b.getCentreY() - 25.0f);
            auto ev = [&] (juce::Point<float> p)
            {
                return juce::MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &sc, &sc, juce::Time::getCurrentTime(),
                                         down, juce::Time::getCurrentTime(), 1, p != down);
            };
            sc.mouseDown (ev (down));
            for (int i = 1; i <= 40; ++i)
                sc.mouseDrag (ev ({ down.x + i * b.getWidth() * 0.01f, down.y + (i % 3 - 1) * 30.0f + (i % 7) * 4.0f }));
            sc.mouseUp (ev ({ down.x + 40 * b.getWidth() * 0.01f, down.y + 20.0f }));
            proc.getDisplay (d, gen);
            int changed = 0; float lo = 1e9f, hi = -1e9f;
            for (size_t f = 0; f < d.curveDb.size(); ++f)
                if (std::abs (d.curveDb[f] - before[f]) > 0.05f) { ++changed; }
            // inside the stroke (away from its two soft edges) the gain must be one single value
            int first = -1, last = -1;
            for (size_t f = 0; f < d.curveDb.size(); ++f)
                if (std::abs (d.curveDb[f] - before[f]) > 0.05f) { if (first < 0) first = (int) f; last = (int) f; }
            for (int f = first + 4; f <= last - 4 && first >= 0; ++f) { lo = juce::jmin (lo, d.curveDb[(size_t) f]); hi = juce::jmax (hi, d.curveDb[(size_t) f]); }
            std::cout << "         flat stroke: " << changed << " frames, spread " << (hi - lo) << " dB" << std::endl;
            check (changed > 50 && hi - lo < 0.05f, "Cmd + Option + drag draws a totally flat line, even with a shaky hand");
            proc.clearHand (0, (int) d.curveDb.size());
            sc.setView (0.0, 1.0);
        }
        head.playing = false;

        // Resizing: corner drag keeps the shape, everything scales, and the size is remembered.
        {
            const bool resizable = ed->isResizable();
            ed->setSize (1620, 1140);
            const auto t = e->getPanel().getTransform();
            const bool scaled = std::abs (t.mat00 - 1.5f) < 0.01f;
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-grande.png"), 1.0f);
            ed.reset();
            std::unique_ptr<juce::AudioProcessorEditor> again (proc.createEditor());
            const bool remembered = again->getWidth() == 1620 && again->getHeight() == 1140;
            again->setSize (540, 380);
            const bool small = again->getWidth() == 540;
            again.reset();
            check (resizable && scaled && remembered && small, "plugin window resizes (50-200 %) and remembers its size");
            proc.apvts.state.setProperty ("uiWidth", LevelEditor::baseWidth, nullptr);
        }

        // Empty.
        proc.clearAll();
        std::unique_ptr<juce::AudioProcessorEditor> empty (proc.createEditor());
        dynamic_cast<LevelEditor*> (empty.get())->refreshNow();
        save (*empty, out.getSiblingFile (out.getFileNameWithoutExtension() + "-vacio.png"), 2.0f);
    }
}
#endif
