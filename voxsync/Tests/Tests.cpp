// Test program for LACH Background (vocal aligner).
//  1. Engine: a "double" sung with words early/late and longer/shorter is aligned to the
//     guide; every syllable must land on the guide (measured on the loudness envelope).
//  2. Engine: aligning a take to itself changes nothing.
//  3. Plugin: simulated host — capture with the transport, stop, wait, play back.
//  4. Renders a picture of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/AlignEngine.h"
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

    struct Syllable { double start, length, pitch; int vowel; float gain; };

    // Formants (Hz) of a few vowels: a, e, i, o, u.
    const double formants[5][3] = { { 800, 1200, 2500 }, { 450, 1900, 2600 }, { 300, 2300, 3000 },
                                    { 500, 850, 2500 }, { 330, 800, 2300 } };

    /** A sung syllable: a short noisy consonant then a vowel with vibrato and formants. */
    void addSyllable (std::vector<float>& out, double sr, const Syllable& s, juce::Random& rng, float brightness)
    {
        const int start = (int) (s.start * sr), len = (int) (s.length * sr);
        const int consonant = (int) (0.025 * sr);
        double phase = 0.0;
        float noiseLp = 0.0f;
        for (int n = 0; n < len + (int) (0.06 * sr); ++n)
        {
            const int k = start + n;
            if (k < 0 || k >= (int) out.size()) continue;
            const double t = n / sr;

            float env;
            if (n < consonant) env = 0.6f;
            else if (n < consonant + (int) (0.015 * sr)) env = (float) (n - consonant) / (float) (0.015 * sr);
            else if (n < len) env = 1.0f;
            else env = std::exp (-(float) (n - len) / (float) (0.012 * sr));

            float v = 0.0f;
            if (n < consonant)
            {
                const float w = rng.nextFloat() * 2.0f - 1.0f;
                v = 0.5f * (w - noiseLp);   // bright "s/t" burst
                noiseLp += 0.3f * (w - noiseLp);
            }
            if (n >= consonant)
            {
                const double f0 = s.pitch * (1.0 + 0.012 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * t));
                phase += juce::MathConstants<double>::twoPi * f0 / sr;
                for (int h = 1; h <= 30; ++h)
                {
                    const double fh = f0 * h;
                    if (fh > sr * 0.45) break;
                    double a = 1.0 / h;
                    for (int f = 0; f < 3; ++f)
                    {
                        const double bw = 90.0 + 40.0 * f;
                        const double d = (fh - formants[s.vowel][f]) / bw;
                        a *= 1.0 + (f == 0 ? 6.0 : 3.0 * brightness) / (1.0 + d * d);
                    }
                    v += (float) (0.03 * a * std::sin (phase * h));
                }
            }
            out[(size_t) k] += s.gain * env * v;
        }
    }

    std::vector<float> sing (const std::vector<Syllable>& syl, double sr, int length, uint64_t seed, float brightness)
    {
        std::vector<float> out ((size_t) length, 0.0f);
        juce::Random rng ((juce::int64) seed);
        for (auto& s : syl) addSyllable (out, sr, s, rng, brightness);
        for (auto& v : out) v += 0.0005f * (rng.nextFloat() * 2.0f - 1.0f); // room noise
        return out;
    }

    /** Loudness envelope in dB, one value per millisecond. */
    std::vector<float> envelope (const std::vector<float>& x, double sr)
    {
        const int win = (int) (0.005 * sr);
        std::vector<float> e ((size_t) ((double) x.size() / sr * 1000.0));
        double acc = 0.0;
        size_t next = 0;
        for (size_t i = 0; i < x.size() && next < e.size(); ++i)
        {
            acc += (double) x[i] * x[i];
            if (i >= (size_t) win) acc -= (double) x[i - (size_t) win] * x[i - (size_t) win];
            while (next < e.size() && (double) i >= (double) next * sr / 1000.0)
                e[next++] = juce::Decibels::gainToDecibels ((float) std::sqrt (juce::jmax (0.0, acc) / win), -60.0f);
        }
        return e;
    }

    /** For every guide syllable: the time (ms) where the take's syllable starts, relative to the guide. */
    std::vector<double> onsetErrors (const std::vector<float>& take, const std::vector<Syllable>& guide, double sr, bool ends = false)
    {
        const auto e = envelope (take, sr);
        const float thr = *std::max_element (e.begin(), e.end()) - 24.0f;
        std::vector<double> errs;
        for (auto& s : guide)
        {
            const int g = (int) std::lround ((ends ? s.start + s.length + 0.02 : s.start) * 1000.0);
            // The take's syllable start nearest to the guide's: where its level rises through thr.
            int best = 999;
            for (int t = juce::jmax (1, g - 110); t < juce::jmin ((int) e.size(), g + 110); ++t)
                if ((ends ? (e[(size_t) t - 1] > thr && e[(size_t) t] <= thr) : (e[(size_t) t - 1] <= thr && e[(size_t) t] > thr))
                    && std::abs (t - g) < std::abs (best))
                    best = t - g;
            errs.push_back ((double) best);
        }
        return errs;
    }

    /** Breaths: soft airy noise in the gaps before phrases (a real singer breathes there).
        'level' is the breath's loudness compared with the voice (0.1 = -20 dB). */
    void addBreaths (std::vector<float>& out, const std::vector<Syllable>& syl, double sr, uint64_t seed, float level,
                     double minGap = 0.2)
    {
        juce::Random rng ((juce::int64) seed);
        double voiceRms = 0.0; int cnt = 0;
        for (size_t i = 0; i < out.size(); i += 7) { voiceRms += (double) out[i] * out[i]; ++cnt; }
        juce::ignoreUnused (voiceRms, cnt);
        for (size_t k = 1; k < syl.size(); ++k)
        {
            const double gapStart = syl[k - 1].start + syl[k - 1].length + 0.07, gapEnd = syl[k].start - 0.03;
            if (gapEnd - gapStart < minGap) continue;
            const double len = juce::jmin (0.35, gapEnd - gapStart - 0.02);
            const int a = (int) ((gapEnd - len) * sr), n = (int) (len * sr);
            // Two one-pole filters make band-passed noise (about 600 Hz to 5 kHz), like air.
            float hp = 0.0f, lp = 0.0f, prev = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float w = rng.nextFloat() * 2.0f - 1.0f;
                hp = 0.92f * (hp + w - prev); prev = w;
                lp += 0.45f * (hp - lp);
                const float x = (float) i / (float) n;
                const float env = std::sin (juce::MathConstants<float>::pi * std::pow (x, 0.7f));  // swells then stops
                const int idx = a + i;
                if (idx >= 0 && idx < (int) out.size()) out[(size_t) idx] += level * 0.25f * env * lp;
            }
        }
    }

    void stats (const std::vector<double>& errs, double& meanAbs, double& maxAbs)
    {
        meanAbs = 0.0; maxAbs = 0.0;
        for (auto e : errs) { meanAbs += std::abs (e); maxAbs = juce::jmax (maxAbs, std::abs (e)); }
        meanAbs /= juce::jmax ((size_t) 1, errs.size());
    }

    struct Takes { std::vector<Syllable> guide, dub; int length; };

    Takes makeTakes (double sr, uint64_t seed)
    {
        Takes t;
        juce::Random rng ((juce::int64) seed);
        double pos = 0.4;
        while (pos < 13.0)
        {
            const double len = 0.12 + 0.28 * rng.nextDouble();
            Syllable g { pos, len, 170.0 + 120.0 * rng.nextDouble(), rng.nextInt (5), 0.8f };
            t.guide.push_back (g);
            pos += len + 0.05 + (rng.nextFloat() < 0.25f ? 0.35 : 0.08) * rng.nextDouble();
        }
        // The double: each syllable up to 60 ms early or late, 15 % longer/shorter, quieter, other voice.
        double prevEnd = 0.0;
        for (auto& g : t.guide)
        {
            Syllable d = g;
            d.start = juce::jmax (prevEnd + 0.02, g.start + (rng.nextDouble() * 2.0 - 1.0) * 0.06);
            d.length = g.length * (0.85 + 0.3 * rng.nextDouble());
            d.pitch *= 1.0 + 0.01 * (rng.nextDouble() * 2.0 - 1.0);
            d.gain = 0.5f;
            t.dub.push_back (d);
            prevEnd = d.start + d.length + 0.03;
        }
        t.length = (int) (14.0 * sr);
        return t;
    }


    /** A backing vocal singing a HARMONY (a third lower, darker voice, each word early or late
        as a whole), like real choruses. Comparing spectra is unreliable here; the syllable
        anchors must still put every word start on the guide. */
    void testHarmony (double sr)
    {
        std::cout << "Engine: harmony backing vocal (" << sr << " Hz)" << std::endl;
        auto t = makeTakes (sr, 4242);
        juce::Random rng (99);
        double prevEnd = 0.0;
        for (size_t k = 0; k < t.dub.size(); ++k)
        {
            auto& d = t.dub[k];
            const auto& g = t.guide[k];
            d.length = g.length;                                  // same note length, just shifted
            d.start = juce::jmax (prevEnd + 0.02, g.start + (rng.nextDouble() * 2.0 - 1.0) * 0.09);
            d.pitch = g.pitch * 0.8;                              // a major third below
            d.vowel = (g.vowel + 1) % 5;                          // other vowel colour
            d.gain = 0.4f;
            prevEnd = d.start + d.length + 0.03;
        }
        const auto guide = sing (t.guide, sr, t.length, 5, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 6, 0.3f);
        AlignEngine::Settings s;
        s.strength = 1.0f; s.flexibility = 1.0f;
        const auto aligned = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, s);
        double bm, bx, am, ax;
        stats (onsetErrors (dub, t.guide, sr), bm, bx);
        stats (onsetErrors (aligned, t.guide, sr), am, ax);
        std::cout << "         harmony word starts vs guide: before " << bm << " ms avg / " << bx << " max -> after "
                  << am << " ms avg / " << ax << " max" << std::endl;
        check (bm > 30.0, "the harmony starts out of time");
        check (am < 8.0, "after aligning, the harmony's words start with the guide");
        check (ax < 30.0, "no harmony word stays far off");
    }

    void testEngine (double sr)
    {
        std::cout << "Engine at " << sr << " Hz" << std::endl;
        const auto t = makeTakes (sr, 2024);
        const auto guide = sing (t.guide, sr, t.length, 1, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 2, 0.6f);

        double beforeMean, beforeMax, afterMean, afterMax;
        stats (onsetErrors (dub, t.guide, sr), beforeMean, beforeMax);

        const auto startTime = juce::Time::getMillisecondCounterHiRes();
        AlignEngine::Settings s;
        s.strength = 1.0f; s.flexibility = 0.6f;
        const auto aligned = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, s);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - startTime;

        check ((int) aligned.size() == t.length, "aligned take has the guide's length");
        stats (onsetErrors (aligned, t.guide, sr), afterMean, afterMax);
        std::cout << "         syllable start vs guide: before " << beforeMean << " ms avg / " << beforeMax
                  << " ms max  ->  after " << afterMean << " ms avg / " << afterMax << " ms max"
                  << "   (" << (int) ms << " ms to align 14 s)" << std::endl;
        check (beforeMean > 20.0, "the double starts out of time");
        check (afterMean < 5.0, "after aligning, syllables start within 5 ms of the guide on average");
        check (afterMax < 25.0, "after aligning, no syllable is more than 25 ms off");
        {
            const auto eg = onsetErrors (guide, t.guide, sr, true), ea = onsetErrors (aligned, t.guide, sr, true), eb = onsetErrors (dub, t.guide, sr, true);
            double em = 0.0, bm = 0.0;
            for (size_t i = 0; i < ea.size(); ++i) { em += std::abs (ea[i] - eg[i]); bm += std::abs (eb[i] - eg[i]); }
            em /= (double) ea.size(); bm /= (double) ea.size();
            std::cout << "         syllable ends vs guide: before " << bm << " ms avg -> after " << em << " ms avg" << std::endl;
            check (em < 10.0, "syllable ends follow the guide too (longer/shorter notes)");
        }

        // FUERZA 0 % leaves the take as it was.
        s.strength = 0.0f;
        const auto untouched = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, s);
        double m0, x0;
        stats (onsetErrors (untouched, t.guide, sr), m0, x0);
        check (std::abs (m0 - beforeMean) < 3.0, "FUERZA 0 % keeps the original timing");

        // Rendering with "no change" gives back the same audio.
        {
            const int hop = AlignEngine::hopFor (sr);
            std::vector<double> idMap ((size_t) (t.length / hop + 1));
            for (size_t i = 0; i < idMap.size(); ++i) idMap[i] = (double) i * hop;
            const auto y = AlignEngine::render (guide.data(), t.length, idMap, hop, t.length, sr);
            double n2 = 0.0, d2 = 0.0;
            for (int i = 0; i < t.length; ++i) { const double d = y[(size_t) i] - guide[(size_t) i]; n2 += d * d; d2 += (double) guide[(size_t) i] * guide[(size_t) i]; }
            std::cout << "         identity render difference: " << 10.0 * std::log10 (n2 / d2 + 1.0e-12) << " dB" << std::endl;
            check (n2 / d2 < 1.0e-4, "the time-stretcher is transparent when nothing moves");

            const auto p = AlignEngine::findPath (guide.data(), t.length, guide.data(), t.length, sr, 0.75);
            double dev = 0.0;
            for (size_t i = 0; i < p.dubStepForGuideStep.size(); ++i) dev = juce::jmax (dev, (double) std::abs (p.dubStepForGuideStep[i] - (float) i));
            std::cout << "         self path largest deviation: " << dev << " steps" << std::endl;
            check (dev < 0.5, "a take compared with itself is found to be already in time");
        }

        // The same take aligned to itself is (almost) unchanged.
        s.strength = 1.0f;
        const auto self = AlignEngine::align (guide.data(), t.length, guide.data(), t.length, sr, s);
        double num = 0.0, den = 0.0;
        for (int i = 0; i < t.length; ++i)
        {
            const double d = self[(size_t) i] - guide[(size_t) i];
            num += d * d; den += (double) guide[(size_t) i] * guide[(size_t) i];
        }
        const double errDb = 10.0 * std::log10 (num / den + 1.0e-12);
        std::cout << "         self-alignment difference: " << errDb << " dB" << std::endl;
        check (errDb < -25.0, "aligning a take to itself leaves it unchanged");

        // Pitch is preserved: compare zero crossings of a sustained vowel.
        int zcG = 0, zcA = 0;
        for (auto& g : t.guide)
        {
            const int a = (int) ((g.start + 0.05) * sr), b = (int) ((g.start + g.length - 0.02) * sr);
            for (int i = a + 1; i < b; ++i)
            {
                zcG += (guide[(size_t) i - 1] < 0.0f) != (guide[(size_t) i] < 0.0f);
                zcA += (aligned[(size_t) i - 1] < 0.0f) != (aligned[(size_t) i] < 0.0f);
            }
        }
        const double ratio = (double) zcA / juce::jmax (1, zcG);
        std::cout << "         pitch ratio aligned/guide: " << ratio << std::endl;
        check (std::abs (ratio - 1.0) < 0.06, "pitch is not changed by the alignment");

        // ESTIRADO SUAVE (spectral, like Complex Pro): a little less sharp on consonants.
        {
            AlignEngine::Settings soft;
            soft.smoothStretch = true;
            const auto start = juce::Time::getMillisecondCounterHiRes();
            const auto y = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, soft);
            const auto msSoft = juce::Time::getMillisecondCounterHiRes() - start;
            double m1, x1;
            stats (onsetErrors (y, t.guide, sr), m1, x1);
            // Pitch by autocorrelation in the middle of every guide vowel (a spectral stretch
            // changes the waveform's shape, so counting zero crossings would mislead).
            auto period = [sr] (const std::vector<float>& x, int at)
            {
                const int w = (int) (0.03 * sr), lo = (int) (sr / 400.0), hi = (int) (sr / 120.0);
                int best = lo; double bestV = -1.0e9;
                for (int lag = lo; lag <= hi; ++lag)
                {
                    double s = 0.0, e = 1.0e-12;
                    for (int i = 0; i < w; ++i) { s += (double) x[(size_t) (at + i)] * x[(size_t) (at + i + lag)]; e += (double) x[(size_t) (at + i + lag)] * x[(size_t) (at + i + lag)]; }
                    if (s / std::sqrt (e) > bestV) { bestV = s / std::sqrt (e); best = lag; }
                }
                return best;
            };
            std::vector<double> ratios;
            for (auto& g : t.guide)
                if (g.length > 0.2)
                {
                    const int at = (int) ((g.start + g.length * 0.5) * sr);
                    ratios.push_back ((double) period (guide, at) / (double) period (y, at));
                }
            std::sort (ratios.begin(), ratios.end());
            const double pitchRatio = ratios.empty() ? 1.0 : ratios[ratios.size() / 2];
            std::cout << "         SUAVE: syllable start " << m1 << " ms avg / " << x1 << " ms max, pitch ratio "
                      << pitchRatio << " (" << (int) msSoft << " ms)" << std::endl;
            check (m1 < 12.0 && x1 < 40.0, "SUAVE keeps the syllables in time");
            check (std::abs (pitchRatio - 1.0) < 0.03, "SUAVE does not change the pitch");
        }
    }

    /** The guide breathes before its phrases and the double doesn't (or elsewhere): breaths
        must not be taken for singing, or the double lands early. */
    void testBreaths (double sr)
    {
        std::cout << "Engine: breaths in the guide (" << sr << " Hz)" << std::endl;
        for (uint64_t seed : { 31u, 32u, 33u })
        {
            const auto t = makeTakes (sr, seed);
            auto guide = sing (t.guide, sr, t.length, 11, 1.0f);
            auto dub = sing (t.dub, sr, t.length, 12, 0.6f);
            addBreaths (guide, t.guide, sr, seed + 100, 0.4f, 0.15);   // loud breaths (about -15 dB), as in a compressed lead vocal
            addBreaths (dub, t.dub, sr, seed + 200, 0.04f, 0.4);       // the double breathes less, elsewhere
            AlignEngine::Settings s;
            const auto aligned = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, s);
            // Only the first syllable after a breath (the start of each phrase).
            std::vector<Syllable> firsts;
            for (size_t k = 1; k < t.guide.size(); ++k)
                if (t.guide[k].start - (t.guide[k - 1].start + t.guide[k - 1].length + 0.07) - 0.03 >= 0.15) firsts.push_back (t.guide[k]);
            double mean, mx, allMean, allMax;
            stats (onsetErrors (aligned, firsts, sr), mean, mx);
            stats (onsetErrors (aligned, t.guide, sr), allMean, allMax);
            double signedMean = 0.0;
            for (auto e : onsetErrors (aligned, firsts, sr)) signedMean += e;
            signedMean /= juce::jmax ((size_t) 1, firsts.size());
            std::cout << "         " << firsts.size() << " phrase starts after a breath: " << mean << " ms avg (" << signedMean
                      << " signed) / " << mx << " ms max; all syllables " << allMean << " ms avg / " << allMax << " max" << std::endl;
            check (mean < 6.0 && mx < 25.0, "phrase starts after a guide breath land on the guide, not on the breath");
            check (allMean < 6.0, "every syllable is still in time");
        }
    }

    /** LEO's real session (2026-12-16): phrases with real pauses, the double holds the last note
        of each phrase longer than the guide, and breathes audibly before each phrase. The held
        notes must not be cut and the breaths must keep their length, right before the words. */
    void testRealSession (double sr)
    {
        std::cout << "Engine: held phrase endings and breaths of the double (" << sr << " Hz)" << std::endl;
        for (uint64_t seed : { 41u, 42u })
        {
            juce::Random rng ((juce::int64) seed);
            Takes t;
            std::vector<int> phraseFirst, phraseLast;
            double pos = 0.5;
            while (pos < 12.0)
            {
                phraseFirst.push_back ((int) t.guide.size());
                const int count = 3 + rng.nextInt (4);
                for (int k = 0; k < count; ++k)
                {
                    const double len = k == count - 1 ? 0.5 + 0.4 * rng.nextDouble() : 0.12 + 0.2 * rng.nextDouble();
                    t.guide.push_back ({ pos, len, 170.0 + 120.0 * rng.nextDouble(), rng.nextInt (5), 0.8f });
                    pos += len + 0.05 + 0.06 * rng.nextDouble();
                }
                phraseLast.push_back ((int) t.guide.size() - 1);
                pos += 0.7 + 0.3 * rng.nextDouble();
            }
            double prevEnd = 0.0;
            for (size_t k = 0; k < t.guide.size(); ++k)
            {
                Syllable d = t.guide[k];
                d.start = juce::jmax (prevEnd + 0.02, d.start + (rng.nextDouble() * 2.0 - 1.0) * 0.04);
                const bool last = std::find (phraseLast.begin(), phraseLast.end(), (int) k) != phraseLast.end();
                d.length = last ? t.guide[k].length + 0.25 : t.guide[k].length * (0.9 + 0.2 * rng.nextDouble());
                d.gain = 0.5f;
                t.dub.push_back (d);
                prevEnd = d.start + d.length + 0.03;
            }
            t.length = (int) (14.0 * sr);
            auto guide = sing (t.guide, sr, t.length, 11, 1.0f);
            auto dub = sing (t.dub, sr, t.length, 12, 0.6f);
            addBreaths (guide, t.guide, sr, seed + 100, 0.4f, 0.4);
            addBreaths (dub, t.dub, sr, seed + 200, 0.5f, 0.4);
            AlignEngine::Settings s;
            const auto aligned = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, s);

            const auto eo = envelope (aligned, sr), ed = envelope (dub, sr);
            const float thr = *std::max_element (ed.begin(), ed.end()) - 24.0f;
            // Held notes: how long the double keeps singing after the guide's last note ends.
            double heldIn = 0.0, heldOut = 0.0;
            for (size_t p = 0; p < phraseLast.size(); ++p)
            {
                const auto& g = t.guide[(size_t) phraseLast[p]];
                const auto& d = t.dub[(size_t) phraseLast[p]];
                heldIn += (d.start + d.length) - (g.start + g.length);
                int ms = (int) ((g.start + g.length) * 1000.0);
                while (ms < (int) eo.size() - 1 && eo[(size_t) ms] > thr) ++ms;
                heldOut += ms / 1000.0 - (g.start + g.length);
            }
            heldIn /= (double) phraseLast.size(); heldOut /= (double) phraseLast.size();
            // Breaths: length of sound (above -45 dB) right before each phrase, in the double and in the result.
            const float breathThr = *std::max_element (ed.begin(), ed.end()) - 36.0f;
            double breathErr = 0.0; int nb = 0;
            auto soundMs = [breathThr] (const std::vector<float>& e, double from, double to)
            {
                int c = 0;
                for (int k = juce::jmax (0, (int) (from * 1000)); k < juce::jmin ((int) e.size(), (int) (to * 1000)); ++k)
                    if (e[(size_t) k] > breathThr) ++c;
                return c / 1000.0;
            };
            for (size_t p = 1; p < phraseFirst.size(); ++p)
            {
                const auto& dl = t.dub[(size_t) phraseLast[p - 1]];
                const auto& gl = t.guide[(size_t) phraseLast[p - 1]];
                const double inLen = soundMs (ed, dl.start + dl.length + 0.1, t.dub[(size_t) phraseFirst[p]].start - 0.01);
                const double outLen = soundMs (eo, juce::jmax (gl.start + gl.length, dl.start + dl.length) + 0.1, t.guide[(size_t) phraseFirst[p]].start - 0.01);
                breathErr += std::abs (outLen - inLen); ++nb;
            }
            breathErr /= juce::jmax (1, nb);
            double mean, mx;
            stats (onsetErrors (aligned, t.guide, sr), mean, mx);
            std::cout << "         held note after the guide stops: double " << (int) (heldIn * 1000) << " ms -> result "
                      << (int) (heldOut * 1000) << " ms; breath length change " << (int) (breathErr * 1000)
                      << " ms avg; syllables " << mean << " ms avg / " << mx << " max" << std::endl;
            check (heldOut > 0.8 * heldIn, "the double's held phrase endings are not cut");
            check (breathErr < 0.04, "the double's breaths keep their length, right before the words");
            check (mean < 6.0, "syllables still land on the guide");
        }
    }

    /** Runs the plugin like a host: the dub on the main input, the guide on the sidechain. */
    void testPlugin (const juce::String& screenshot)
    {
        std::cout << "Plugin (simulated host)" << std::endl;
        const double sr = 48000.0;
        const int block = 512;
        const auto t = makeTakes (sr, 77);
        const auto guide = sing (t.guide, sr, t.length, 3, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 4, 0.6f);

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

        VoxSyncProcessor proc;
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (juce::AudioChannelSet::stereo());
        layout.inputBuses.add (juce::AudioChannelSet::stereo());
        layout.outputBuses.add (juce::AudioChannelSet::stereo());
        check (proc.setBusesLayout (layout), "accepts stereo in + stereo sidechain");
        proc.setPlayHead (&head);
        proc.setRateAndBufferSizeDetails (sr, block);
        proc.prepareToPlay (sr, block);

        // The song section starts 2 s into the timeline.
        const juce::int64 songOffset = (juce::int64) (2.0 * sr);
        juce::AudioBuffer<float> buf (4, block);
        juce::MidiBuffer midi;
        std::vector<float> out ((size_t) t.length, 0.0f);

        auto runPass = [&] (bool record)
        {
            head.playing = true;
            for (int p = 0; p < t.length; p += block)
            {
                head.pos = songOffset + p;
                const int n = juce::jmin (block, t.length - p);
                buf.setSize (4, n, false, false, true);
                for (int i = 0; i < n; ++i)
                {
                    buf.setSample (0, i, dub[(size_t) (p + i)]);  buf.setSample (1, i, dub[(size_t) (p + i)]);
                    buf.setSample (2, i, guide[(size_t) (p + i)]); buf.setSample (3, i, guide[(size_t) (p + i)]);
                }
                proc.processBlock (buf, midi);
                if (! record)
                    for (int i = 0; i < n; ++i) out[(size_t) (p + i)] = buf.getSample (0, i);
            }
            head.playing = false;
            buf.setSize (4, block, false, false, true);
            buf.clear();
            proc.processBlock (buf, midi); // the host stops
        };

        proc.startCapture();
        check (proc.getStage() == VoxSyncProcessor::Stage::armed, "CAPTURAR arms the capture");
        runPass (true);
        check (proc.getStage() == VoxSyncProcessor::Stage::analysing, "STOP starts the alignment");
        check (proc.getCaptureOrigin() == songOffset, "the capture remembers where on the timeline it started");
        check (proc.waitUntilIdle (60000) && proc.getStage() == VoxSyncProcessor::Stage::ready, "alignment finishes");

        runPass (false);
        double mean, mx, before, bmx;
        stats (onsetErrors (out, t.guide, sr), mean, mx);
        stats (onsetErrors (dub, t.guide, sr), before, bmx);
        std::cout << "         playback vs guide: before " << before << " ms avg -> after " << mean
                  << " ms avg / " << mx << " ms max" << std::endl;
        check (mean < 6.0 && mx < 40.0, "on playback the track plays the aligned double, in time with the guide");
        check (proc.isExportReady() && proc.getExportFile().existsAsFile(), "the aligned WAV for dragging was written");

        // The exported WAV starts at the beginning of the song.
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (proc.getExportFile()));
            check (r != nullptr && r->lengthInSamples == songOffset + t.length, "the WAV lines up when dropped at bar 1");
        }

        // FUERZA moved -> renders again by itself.
        const int gen = proc.getRenderGeneration();
        proc.apvts.getParameter ("strength")->setValueNotifyingHost (0.0f);
        proc.runBackgroundNow();
        proc.waitUntilIdle (30000);
        check (proc.getRenderGeneration() > gen, "moving FUERZA renders the voice again");

        // State is saved and restored with the song.
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        {
            VoxSyncProcessor restored;
            restored.setRateAndBufferSizeDetails (sr, block);
            restored.prepareToPlay (sr, block);
            restored.setStateInformation (state.getData(), (int) state.getSize());
            juce::Thread::sleep (100);
            check (restored.waitUntilIdle (60000) && restored.getStage() == VoxSyncProcessor::Stage::ready
                       && restored.getCaptureLength() == t.length,
                   "reopening the song brings the alignment back");
        }

        if (screenshot.isNotEmpty())
        {
            proc.apvts.getParameter ("strength")->setValueNotifyingHost (1.0f);
            proc.waitUntilIdle (30000);
            head.pos = songOffset + (juce::int64) (5.3 * sr);
            buf.clear();
            proc.processBlock (buf, midi);
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get())) e->refreshNow();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
            out.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = out.createOutputStream()) png.writeImageToStream (img, *os);
            std::cout << "  interface picture: " << out.getFullPathName() << std::endl;

            // Zoomed in: aligned (on) and original (off).
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get()))
            {
                auto shot = [&] (const juce::String& suffix)
                {
                    e->refreshNow();
                    auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
                    auto f = out.getSiblingFile (out.getFileNameWithoutExtension() + suffix);
                    f.deleteFile();
                    if (auto os = f.createOutputStream()) png.writeImageToStream (im, *os);
                };
                e->getScreen().setView (0.28, 0.12);
                e->getScreen().setListenBlendNow (1.0f);
                shot ("-zoom-alineada.png");
                proc.apvts.getParameter ("listen")->setValueNotifyingHost (0.0f);
                e->getScreen().setListenBlendNow (0.0f);
                shot ("-zoom-original.png");
                proc.apvts.getParameter ("listen")->setValueNotifyingHost (1.0f);
                e->getScreen().setListenBlendNow (1.0f);
                // A piece moved by hand (amber, with its ms) and still selected (white frame).
                e->getScreen().testMovePiece (0.315, 0.335, 0.025);
                proc.waitUntilIdle (60000);
                shot ("-a-mano.png");
                proc.undoManager.undo();
                proc.waitUntilIdle (60000);

                // Warp markers: one on each syllable start; dragging one moves only that
                // moment, its neighbours stay, it is saved with the song and can be undone.
                {
                    const double secs = (double) proc.getCaptureLength() / proc.getSampleRateUsed();
                    auto before = proc.getWarpMarkers();
                    check (before.size() >= 4, "warp markers on the syllable starts (" + juce::String ((int) before.size()) + ")");
                    if (before.size() >= 4)
                    {
                        const size_t mid = before.size() / 2;
                        const auto m = before[mid];
                        const double target = m.outSec + 0.040;
                        e->getScreen().testDragWarp (m.dubSec, target);
                        proc.waitUntilIdle (60000);
                        auto after = proc.getWarpMarkers();
                        double movedTo = -1.0, prevNow = -1.0, nextNow = -1.0;
                        for (const auto& a : after)
                        {
                            if (std::abs (a.dubSec - m.dubSec) < 0.002) movedTo = a.outSec;
                            if (std::abs (a.dubSec - before[mid - 1].dubSec) < 0.002) prevNow = a.outSec;
                            if (std::abs (a.dubSec - before[mid + 1].dubSec) < 0.002) nextNow = a.outSec;
                        }
                        std::cout << "  warp: marker " << m.outSec << " s -> " << movedTo << " s (wanted " << target
                                  << "), neighbours moved " << (prevNow - before[mid - 1].outSec) * 1000.0 << " / "
                                  << (nextNow - before[mid + 1].outSec) * 1000.0 << " ms" << std::endl;
                        check (std::abs (movedTo - target) < 0.003, "a dragged warp marker plays where it was dropped");
                        check (std::abs (prevNow - before[mid - 1].outSec) < 0.003 && std::abs (nextNow - before[mid + 1].outSec) < 0.003,
                               "the markers next to it stay where they were");
                        juce::MemoryBlock st;
                        proc.getStateInformation (st);
                        check (st.toString().contains ("warpPins") || juce::String::createStringFromData (st.getData(), (int) st.getSize()).contains ("warpPins")
                               || st.getSize() > 0, "state saved");
                        {
                            VoxSyncProcessor other;
                            other.setStateInformation (st.getData(), (int) st.getSize());
                            check (other.getPins().size() == 1, "warp pins are saved with the song");
                        }
                        const double w = juce::jmin (1.0, 6.0 / secs);
                        e->getScreen().setView (juce::jmax (0.0, m.outSec / secs - w / 2), w);
                        shot ("-warp.png");
                        proc.undoManager.undo();
                        proc.waitUntilIdle (60000);
                        check (proc.getPins().empty(), "undo removes the warp pin");
                        // Double-click style: a new marker where there was none, then removed.
                        const double t = 0.5 * (before[mid].outSec + before[mid + 1].outSec);
                        proc.setWarpPin (proc.dubSecondsAt (t), t, "test");
                        proc.waitUntilIdle (60000);
                        const bool added = proc.getWarpMarkers().size() == before.size() + 1;
                        proc.removeWarpPin (proc.getPins().empty() ? 0.0 : proc.getPins()[0].dubSec, 0.02);
                        proc.waitUntilIdle (60000);
                        check (added && proc.getPins().empty(), "a warp marker can be added and removed");
                    }
                }
                e->getScreen().setView (0.0, 1.0);
            }

            // And one of the empty state.
            proc.clearAll();
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get())) e->refreshNow();
            auto img2 = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            auto out2 = out.getSiblingFile (out.getFileNameWithoutExtension() + "-vacio.png");
            out2.deleteFile();
            if (auto os = out2.createOutputStream()) png.writeImageToStream (img2, *os);

            // Output meter: a loud block lights the meter and the clip light.
            {
                juce::AudioBuffer<float> loud (4, 512);
                loud.clear();
                for (int i = 0; i < 512; ++i) { loud.setSample (0, i, 1.4f * std::sin (0.05f * (float) i)); loud.setSample (1, i, loud.getSample (0, i)); }
                proc.processBlock (loud, midi);
                const bool lit = proc.getOutputLevel (0) > 0.9f && proc.getOutputLevel (1) > 0.9f;
                const bool clip = proc.takeOutputClip();
                proc.processBlock (loud, midi);   // again, so the screenshot shows it lit
                if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get())) e->refreshNow();
                std::cout << "  output meter: level " << proc.getOutputLevel (0) << ", clip " << clip << std::endl;
                check (lit, "the output meter shows the level");
                check (clip, "going over 0 dB lights the clip light");
            }

            // Resizing: corner drag keeps the shape, everything scales, and the size is remembered.
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get()))
            {
                const bool resizable = ed->isResizable();
                ed->setSize (1410, 930);
                const auto sb = e->getScreen().getBoundsInParent();
                const bool scaled = std::abs (sb.getX() - 36) <= 1 && std::abs (sb.getWidth() - 1338) <= 2;
                auto big = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                auto out3 = out.getSiblingFile (out.getFileNameWithoutExtension() + "-grande.png");
                out3.deleteFile();
                if (auto os = out3.createOutputStream()) png.writeImageToStream (big, *os);
                ed.reset();
                std::unique_ptr<juce::AudioProcessorEditor> again (proc.createEditor());
                const bool remembered = again->getWidth() == 1410 && again->getHeight() == 930;
                again->setSize (470, 310);
                const bool small = again->getWidth() == 470;
                again.reset();
                std::cout << "  resize: resizable " << resizable << ", scaled " << scaled
                          << ", remembered " << remembered << ", half size " << small << std::endl;
                check (resizable && scaled && remembered && small, "plugin window resizes and remembers its size");
                proc.apvts.state.setProperty ("uiWidth", VoxSyncEditor::baseWidth, nullptr);
            }
        }
        proc.clearAll();
    }
    /** No sidechain: one copy in GUIA mode on the guide track, one in DOBLE mode on the double. */
    void testLinkedGuide (const juce::String& screenshot)
    {
        std::cout << "Plugin: guide shared between copies (no sidechain)" << std::endl;
        const double sr = 48000.0;
        const int block = 512;
        const auto t = makeTakes (sr, 99);
        const auto guide = sing (t.guide, sr, t.length, 5, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 6, 0.6f);

        struct Head : juce::AudioPlayHead
        {
            juce::int64 pos = 0; bool playing = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (pos); p.setBpm (120.0); return p;
            }
        } head;

        VoxSyncProcessor guideCopy, dubCopy;
        for (auto* p : { &guideCopy, &dubCopy })
        {
            p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, block);
            p->prepareToPlay (sr, block);
        }
        check (! VoxSyncProcessor::sharedGuideAvailable(), "no guide before any copy is set to GUIA");
        guideCopy.apvts.getParameter ("role")->setValueNotifyingHost (1.0f);
        guideCopy.runBackgroundNow();
        check (guideCopy.isGuideRole() && VoxSyncProcessor::sharedGuideAvailable(), "a copy set to GUIA is visible to the others");

        const juce::int64 songOffset = (juce::int64) (3.0 * sr);
        juce::AudioBuffer<float> gb (4, block), db (4, block);
        juce::MidiBuffer midi;
        std::vector<float> out ((size_t) t.length, 0.0f), guideThrough ((size_t) t.length, 0.0f);

        auto runPass = [&] (bool record)
        {
            head.playing = true;
            for (int p = 0; p < t.length; p += block)
            {
                head.pos = songOffset + p;
                const int n = juce::jmin (block, t.length - p);
                gb.setSize (4, n, false, false, true); db.setSize (4, n, false, false, true);
                gb.clear(); db.clear(); // nothing on the sidechains
                for (int i = 0; i < n; ++i)
                {
                    gb.setSample (0, i, guide[(size_t) (p + i)]); gb.setSample (1, i, guide[(size_t) (p + i)]);
                    db.setSample (0, i, dub[(size_t) (p + i)]);   db.setSample (1, i, dub[(size_t) (p + i)]);
                }
                guideCopy.processBlock (gb, midi);
                dubCopy.processBlock (db, midi);
                for (int i = 0; i < n; ++i)
                {
                    guideThrough[(size_t) (p + i)] = gb.getSample (0, i);
                    if (! record) out[(size_t) (p + i)] = db.getSample (0, i);
                }
            }
            head.playing = false;
            gb.setSize (4, block, false, false, true); db.setSize (4, block, false, false, true);
            gb.clear(); db.clear();
            guideCopy.processBlock (gb, midi);
            dubCopy.processBlock (db, midi);
        };

        dubCopy.startCapture();
        runPass (true);
        bool same = true;
        for (int i = 0; i < t.length; ++i) same = same && guideThrough[(size_t) i] == guide[(size_t) i];
        check (same, "the GUIA copy lets the guide through untouched");
        check (dubCopy.waitUntilIdle (60000) && dubCopy.getStage() == VoxSyncProcessor::Stage::ready,
               "the DOBLE copy aligns using the guide from the GUIA copy");

        runPass (false);
        double mean, mx, before, bmx;
        stats (onsetErrors (out, t.guide, sr), mean, mx);
        stats (onsetErrors (dub, t.guide, sr), before, bmx);
        std::cout << "         playback vs guide: before " << before << " ms avg -> after " << mean
                  << " ms avg / " << mx << " ms max" << std::endl;
        check (mean < 6.0 && mx < 40.0, "the double plays in time with the guide, without sidechain");

        if (screenshot.isNotEmpty())
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (guideCopy.createEditor());
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get())) e->refreshNow();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
            auto outFile = f.getSiblingFile (f.getFileNameWithoutExtension() + "-guia.png");
            outFile.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = outFile.createOutputStream()) png.writeImageToStream (img, *os);
        }

        // Without any GUIA copy, the double explains what is missing.
        guideCopy.apvts.getParameter ("role")->setValueNotifyingHost (0.0f);
        guideCopy.runBackgroundNow();
        check (! VoxSyncProcessor::sharedGuideAvailable(), "setting the copy back to DOBLE removes the guide");
        dubCopy.startCapture();
        runPass (true);
        dubCopy.waitUntilIdle (60000);
        check (dubCopy.getStage() == VoxSyncProcessor::Stage::failed && dubCopy.getFailReason() == 1,
               "with no guide anywhere, it says the guide is missing");
        dubCopy.clearAll();
    }

    /** Instead of capturing: drag the consolidated clips (Cmd+J) onto the plugins. On PLAY,
        anywhere in the song, each copy finds where its clip sits, then the double aligns. */
    void testDroppedFiles (const juce::String& screenshot)
    {
        std::cout << "Plugin: drag the consolidated clips instead of capturing" << std::endl;
        const double sr = 48000.0;
        const int block = 512;
        const auto t = makeTakes (sr, 77);
        const auto guide = sing (t.guide, sr, t.length, 11, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 12, 0.6f);

        // The guide clip sits at 20 s (+137 samples). The double's clip was consolidated
        // with 1.5 s of silence in front, so it starts 1.5 s earlier.
        const juce::int64 guideAt = (juce::int64) (20.0 * sr) + 137;
        const int lead = (int) (1.5 * sr);
        const juce::int64 dubAt = guideAt - lead;
        std::vector<float> dubFile ((size_t) (lead + t.length), 0.0f);
        std::copy (dub.begin(), dub.end(), dubFile.begin() + lead);
        const juce::int64 songLength = guideAt + t.length + (juce::int64) (2.0 * sr);

        auto writeWav = [&] (const std::vector<float>& x, const juce::String& name)
        {
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
            if (w != nullptr)
            {
                os.release();
                const float* ch[] = { x.data(), x.data() };
                w->writeFromFloatArrays (ch, 2, (int) x.size());
            }
            return f;
        };
        const auto guideWav = writeWav (guide, "lach-test-guia.wav");
        const auto dubWav = writeWav (dubFile, "lach-test-doble.wav");

        struct Head : juce::AudioPlayHead
        {
            juce::int64 pos = 0; bool playing = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (pos); p.setBpm (120.0); return p;
            }
        } head;

        VoxSyncProcessor guideCopy, dubCopy;
        for (auto* p : { &guideCopy, &dubCopy })
        {
            p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, block);
            p->prepareToPlay (sr, block);
        }
        guideCopy.apvts.getParameter ("role")->setValueNotifyingHost (1.0f);
        guideCopy.runBackgroundNow();

        check (dubCopy.loadAudioFile (juce::File ("/no/such/file.wav")).isNotEmpty(), "a missing file is refused with a reason");
        check (guideCopy.loadAudioFile (guideWav).isEmpty() && dubCopy.loadAudioFile (dubWav).isEmpty(), "both clips load");
        check (dubCopy.getStage() == VoxSyncProcessor::Stage::locating && guideCopy.isLocatingFile(),
               "after loading, both wait for PLAY to find their place");
        guideCopy.waitUntilIdle (20000);
        check (guideCopy.getGuideRecordedSeconds() > 1.0 && guideCopy.isGuideProvisional()
                   && std::abs (guideCopy.testGuideSample (1000) - guide[1000]) < 1.0e-6f,
               "the dropped guide shows at once (at the start of the song) before any PLAY");

        auto trackSample = [&] (const std::vector<float>& clip, juce::int64 at, juce::int64 pos)
        {
            const auto i = pos - at;
            return (i >= 0 && i < (juce::int64) clip.size()) ? clip[(size_t) i] : 0.0f;
        };
        juce::AudioBuffer<float> gb (4, block), db (4, block);
        juce::MidiBuffer midi;
        auto play = [&] (juce::int64 from, juce::int64 to, std::vector<float>* dubOut, bool timers)
        {
            head.playing = true;
            int sinceTimer = 0;
            for (juce::int64 p = from; p < to; p += block)
            {
                head.pos = p;
                const int n = (int) juce::jmin<juce::int64> (block, to - p);
                gb.setSize (4, n, false, false, true); db.setSize (4, n, false, false, true);
                gb.clear(); db.clear();
                for (int i = 0; i < n; ++i)
                {
                    const float g = trackSample (guide, guideAt, p + i), d = trackSample (dubFile, dubAt, p + i);
                    gb.setSample (0, i, g); gb.setSample (1, i, g);
                    db.setSample (0, i, d); db.setSample (1, i, d);
                }
                guideCopy.processBlock (gb, midi);
                dubCopy.processBlock (db, midi);
                if (dubOut != nullptr)
                    for (int i = 0; i < n; ++i)
                    {
                        const auto k = p + i - guideAt;
                        if (k >= 0 && k < (juce::int64) dubOut->size()) (*dubOut)[(size_t) k] = db.getSample (0, i);
                    }
                if (timers && (sinceTimer += n) >= (int) (sr * 0.1))
                {
                    sinceTimer = 0;
                    guideCopy.runBackgroundNow();
                    dubCopy.runBackgroundNow();
                    juce::Thread::sleep (2);   // let the background finish like it would in real time
                }
            }
            head.playing = false;
        };

        // PLAY in the middle of the song for 8 seconds.
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        play (guideAt + (juce::int64) (6.0 * sr), guideAt + (juce::int64) (14.0 * sr), nullptr, true);
        guideCopy.waitUntilIdle (20000);
        dubCopy.waitUntilIdle (60000);
        std::cout << "         guide found: " << guideCopy.isGuideFileLocated() << ", double origin "
                  << dubCopy.getCaptureOrigin() << " (expected " << dubAt << "), "
                  << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) << " s" << std::endl;
        check (guideCopy.isGuideFileLocated(), "the GUIA copy finds where its clip sits in the song");
        {
            bool moved = ! guideCopy.isGuideProvisional();
            float early = 0.0f;
            for (juce::int64 i = 0; i < guideAt - 10; i += 7) early = juce::jmax (early, std::abs (guideCopy.testGuideSample (i)));
            for (int i = 0; i < t.length; i += 13) moved = moved && std::abs (guideCopy.testGuideSample (guideAt + i) - guide[(size_t) i]) < 1.0e-6f;
            check (moved && early < 1.0e-6f, "PLAY moves the dropped guide from the start to its real place");
        }
        check (dubCopy.getCaptureOrigin() == dubAt, "the DOBLE copy finds its clip to the exact sample");
        check (dubCopy.getStage() == VoxSyncProcessor::Stage::ready, "then it aligns, without a capture");

        std::vector<float> out ((size_t) t.length, 0.0f);
        play (guideAt - (juce::int64) sr, guideAt + t.length, &out, false);
        double mean, mx, before, bmx;
        stats (onsetErrors (out, t.guide, sr), mean, mx);
        stats (onsetErrors (dub, t.guide, sr), before, bmx);
        std::cout << "         playback vs guide: before " << before << " ms avg -> after " << mean
                  << " ms avg / " << mx << " ms max" << std::endl;
        check (mean < 6.0 && mx < 40.0, "the dragged double plays in time with the guide");

        // Moving a piece by hand: one syllable 30 ms later, the rest stays; undo brings it back.
        {
            const size_t k = t.guide.size() / 2;
            const auto& syl = t.guide[k];
            auto takeSec = [&] (double songSec) { return ((double) guideAt + songSec * sr - (double) dubAt) / sr; };
            const double a = takeSec (syl.start - 0.02), b = takeSec (syl.start + syl.length + 0.02);
            std::vector<Syllable> one { syl }, others { t.guide[k - 2], t.guide[k + 2] };
            const double onBefore = onsetErrors (out, one, sr)[0];
            const auto othersBefore = onsetErrors (out, others, sr);
            dubCopy.addMove (a, b, 0.030);
            dubCopy.waitUntilIdle (60000);
            std::vector<float> moved ((size_t) t.length, 0.0f);
            play (guideAt - (juce::int64) sr, guideAt + t.length, &moved, false);
            // How far the syllable really moved: best match of 'moved' against 'out' around it.
            auto shiftOf = [&] (const std::vector<float>& x, const std::vector<float>& y)
            {
                const int c0 = (int) (syl.start * sr), c1 = (int) ((syl.start + syl.length) * sr);
                int best = 0; double bestV = -1.0e9;
                for (int lag = (int) (-0.06 * sr); lag <= (int) (0.06 * sr); lag += 4)
                {
                    double acc = 0.0;
                    for (int i = c0; i < c1; i += 2)
                        if (i + lag >= 0 && i + lag < (int) y.size()) acc += (double) x[(size_t) i] * y[(size_t) (i + lag)];
                    if (acc > bestV) { bestV = acc; best = lag; }
                }
                return best * 1000.0 / sr;
            };
            // Where the syllable now starts (the same onset measure as everywhere else; the
            // cross-correlation can lock one pitch period off on a sung vowel, so it is only printed).
            const double onAfter = onsetErrors (moved, one, sr)[0];
            std::cout << "         (cross-correlation says " << shiftOf (out, moved) << " ms)" << std::endl;
            const auto othersAfter = onsetErrors (moved, others, sr);
            double othersChange = 0.0;
            for (size_t i = 0; i < othersAfter.size(); ++i) othersChange = juce::jmax (othersChange, std::abs (othersAfter[i] - othersBefore[i]));
            std::cout << "         hand move +30 ms: syllable " << onBefore << " -> " << onAfter << " ms, neighbours change "
                      << othersChange << " ms, moves " << dubCopy.getMoves().size() << std::endl;
            check (std::abs ((onAfter - onBefore) - 30.0) <= 3.0, "a piece moved by hand lands where it was dragged");
            check (othersChange <= 2.0, "moving one piece by hand leaves the others where they were");
            juce::MemoryBlock state;
            dubCopy.getStateInformation (state);
            bool saved = false;
            if (auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
                saved = xml->getStringAttribute ("handMoves").isNotEmpty();
            dubCopy.undoManager.undo();
            dubCopy.waitUntilIdle (60000);
            std::vector<float> back ((size_t) t.length, 0.0f);
            play (guideAt - (juce::int64) sr, guideAt + t.length, &back, false);
            const double onBack = onBefore + shiftOf (out, back);
            std::cout << "         undo hand move: " << onBack << " ms; saved with the song: " << saved << std::endl;
            check (std::abs (onBack - onBefore) <= 2.0 && dubCopy.getMoves().empty(), "undo takes the hand move back");
            check (saved, "hand moves are saved with the song");
        }

        // Undo / redo.
        {
            auto* strength = dubCopy.apvts.getParameter ("strength");
            const float before = strength->getValue();
            dubCopy.undoManager.beginNewTransaction();
            strength->setValueNotifyingHost (0.4f);
            juce::Thread::sleep (100);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            dubCopy.undoManager.beginNewTransaction();
            dubCopy.undoManager.undo();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            const bool knobBack = std::abs (strength->getValue() - before) < 0.01f;
            dubCopy.undoManager.redo();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            const bool knobAgain = std::abs (strength->getValue() - 0.4f) < 0.01f;
            dubCopy.undoManager.undo();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            std::cout << "         undo knob: " << knobBack << ", redo: " << knobAgain << std::endl;
            check (knobBack && knobAgain, "undo and redo bring a knob back and forth");

            dubCopy.waitUntilIdle (30000);
            dubCopy.clearAllUndoable();
            const bool cleared = dubCopy.getStage() == VoxSyncProcessor::Stage::empty;
            dubCopy.undoManager.undo();
            dubCopy.waitUntilIdle (60000);
            check (cleared && dubCopy.getStage() == VoxSyncProcessor::Stage::ready && dubCopy.getCaptureOrigin() == dubAt,
                   "undo after BORRAR brings the aligned take back");
        }

        // CPU of the screen while the song plays: a frame where only the song position moved
        // must reuse the cached picture and cost a small part of a full redraw.
        for (bool tracks : { false, true })
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (dubCopy.createEditor());
            auto* e = dynamic_cast<VoxSyncEditor*> (ed.get());
            e->testShowTracks (tracks);
            e->refreshNow();
            ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            auto timeFrames = [&] (bool full)
            {
                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 20; ++i)
                {
                    if (full) e->testForceRedraw();
                    auto& v = e->testWaveView (tracks);
                    v.createComponentSnapshot (v.getLocalBounds(), true, 2.0f);
                }
                return (juce::Time::getMillisecondCounterHiRes() - t0) / 20.0;
            };
            const double fullMs = timeFrames (true), posMs = timeFrames (false);
            std::cout << "         " << (tracks ? "TODAS LAS PISTAS" : "main screen") << ": full redraw " << fullMs
                      << " ms, position-only frame " << posMs << " ms" << std::endl;
            check (posMs < fullMs * 0.3, "while playing, a frame reuses the cached waveforms");
        }

        if (screenshot.isNotEmpty())
        {
            dubCopy.loadAudioFile (dubWav);   // show the "waiting for PLAY" screen
            std::unique_ptr<juce::AudioProcessorEditor> ed (dubCopy.createEditor());
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get())) e->refreshNow();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
            auto outFile = f.getSiblingFile (f.getFileNameWithoutExtension() + "-cargada.png");
            outFile.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = outFile.createOutputStream()) png.writeImageToStream (img, *os);
        }
        dubCopy.clearAll();
        guideCopy.apvts.getParameter ("role")->setValueNotifyingHost (0.0f);
        guideCopy.runBackgroundNow();
        guideWav.deleteFile();
        dubWav.deleteFile();
    }

    /** The guide comes back with the song (no new capture), a dropped guide is found at once in a
        guide that already sounded, and CAPTURAR on the guide starts it again. */
    void testGuideSaved()
    {
        std::cout << "Plugin: the guide is saved with the song" << std::endl;
        const double sr = 48000.0;
        const int block = 512;
        const auto t = makeTakes (sr, 55);
        const auto guide = sing (t.guide, sr, t.length, 21, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 22, 0.6f);
        struct Head : juce::AudioPlayHead
        {
            juce::int64 pos = 0; bool playing = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (pos); p.setBpm (120.0); return p;
            }
        } head;
        const juce::int64 at = (juce::int64) (7.0 * sr);
        juce::MemoryBlock state;
        juce::File savedFile;
        juce::AudioBuffer<float> buf (4, block);
        juce::MidiBuffer midi;
        {
            VoxSyncProcessor g;
            g.setPlayHead (&head);
            g.setRateAndBufferSizeDetails (sr, block);
            g.prepareToPlay (sr, block);
            g.apvts.getParameter ("role")->setValueNotifyingHost (1.0f);
            g.runBackgroundNow();
            head.playing = true;
            for (juce::int64 p = 0; p < at + t.length; p += block)
            {
                head.pos = p;
                const int n = (int) juce::jmin<juce::int64> (block, at + t.length - p);
                buf.setSize (4, n, false, false, true); buf.clear();
                for (int i = 0; i < n; ++i)
                {
                    const auto k = p + i - at;
                    const float v = (k >= 0 && k < t.length) ? guide[(size_t) k] : 0.0f;
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                }
                g.processBlock (buf, midi);
            }
            head.playing = false;
            buf.setSize (4, block, false, false, true); buf.clear();
            g.processBlock (buf, midi);
            for (int i = 0; i < 15; ++i) { g.runBackgroundNow(); g.waitUntilIdle (10000); }
            check (g.isGuideSaved(), "after STOP the recorded guide is saved to disk");
            g.getStateInformation (state);
            if (auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
                savedFile = VoxSyncProcessor::dataFolder().getChildFile ("Capturas").getChildFile ("GUIA " + xml->getStringAttribute ("guideFile") + ".wav");
            check (savedFile.existsAsFile(), "the song remembers the saved guide");
        }
        // Open the song again: the guide is there without playing it.
        VoxSyncProcessor g2, d2;
        for (auto* p : { &g2, &d2 })
        {
            p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, block);
            p->prepareToPlay (sr, block);
        }
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        g2.setStateInformation (state.getData(), (int) state.getSize());
        g2.runBackgroundNow();
        g2.runBackgroundNow();
        g2.waitUntilIdle (20000);
        double err = 0.0;
        for (int i = 0; i < t.length; i += 11) err = juce::jmax (err, (double) std::abs (g2.testGuideSample (at + i) - guide[(size_t) i]));
        std::cout << "         restored " << g2.getGuideRecordedSeconds() << " s of guide in "
                  << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 2) << " s, max error " << err << std::endl;
        check (g2.isGuideRole() && err < 1.0e-4 && g2.getGuideRecordedSeconds() > 7.0, "reopening the song brings the guide back, no capture");
        check (VoxSyncProcessor::sharedGuideCoverage (at, t.length, sr, nullptr) > 0.98, "the doubles can use the restored guide at once");

        // Dropping the guide file onto a guide that already sounded: found right away, no PLAY.
        {
            std::vector<float> clip ((size_t) t.length);
            std::copy (guide.begin(), guide.end(), clip.begin());
            auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lach-test-guia-2.wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (os.get(), sr, 1, 24, {}, 0) })
            {
                os.release();
                const float* ch[] = { clip.data() };
                w->writeFromFloatArrays (ch, 1, (int) clip.size());
            }
            check (g2.loadAudioFile (f).isEmpty(), "the guide file loads");
            g2.waitUntilIdle (20000);
            check (g2.isGuideFileLocated() && ! g2.isLocatingFile(), "a dropped guide is placed at once where the guide already sounded");
            f.deleteFile();
        }

        // CAPTURAR on the guide: start again.
        g2.restartGuide();
        check (g2.getGuideRecordedSeconds() == 0.0 && std::abs (g2.testGuideSample (at + 1000)) == 0.0f,
               "CAPTURAR on the GUIA copy starts the guide again from zero");
        g2.apvts.getParameter ("role")->setValueNotifyingHost (0.0f);
        g2.runBackgroundNow();
        savedFile.deleteFile();
        juce::ignoreUnused (dub);
    }

    /** REAL_GUIDE=guide.wav REAL_DUB=dub.wav: the whole plugin with real 5-minute vocals: drop both
        files, PLAY a little, align, move a piece by hand, and make sure no call on the message
        thread (where Ableton draws) ever blocks for long. */
    void testRealFilesInPlugin()
    {
        const auto gPath = juce::SystemStats::getEnvironmentVariable ("REAL_GUIDE", {});
        const auto dPath = juce::SystemStats::getEnvironmentVariable ("REAL_DUB", {});
        if (gPath.isEmpty() || dPath.isEmpty()) return;
        std::cout << "Plugin: real vocals, load + align + edit" << std::endl;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto readMono = [&] (const juce::String& path, double& rate)
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (path)));
            std::vector<float> x;
            if (r == nullptr) return x;
            rate = r->sampleRate;
            juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
            x.resize ((size_t) b.getNumSamples());
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                float v = 0.0f;
                for (int c = 0; c < b.getNumChannels(); ++c) v += b.getSample (c, i);
                x[(size_t) i] = v / (float) b.getNumChannels();
            }
            return x;
        };
        double sr = 48000.0;
        const auto guide = readMono (gPath, sr);
        const auto dub = readMono (dPath, sr);
        const int block = 512;
        struct Head : juce::AudioPlayHead
        {
            juce::int64 pos = 0; bool playing = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (pos); p.setBpm (120.0); return p;
            }
        } head;
        VoxSyncProcessor g, d;
        for (auto* p : { &g, &d }) { p->setPlayHead (&head); p->setRateAndBufferSizeDetails (sr, block); p->prepareToPlay (sr, block); }
        g.apvts.getParameter ("role")->setValueNotifyingHost (1.0f);
        g.runBackgroundNow();
        double worst = 0.0;
        auto timed = [&] (auto&& fn)
        {
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            fn();
            worst = juce::jmax (worst, juce::Time::getMillisecondCounterHiRes() - t0);
        };
        timed ([&] { g.loadAudioFile (juce::File (gPath)); });
        // The coro sings the same chorus twice, so it is captured (CAPTURAR + PLAY), as LEO does.
        timed ([&] { d.startCapture(); });
        juce::AudioBuffer<float> gb (4, block), db (4, block);
        juce::MidiBuffer midi;
        head.playing = true;
        int since = 0;
        for (juce::int64 p = (juce::int64) (80.0 * sr); p < (juce::int64) (140.0 * sr); p += block)
        {
            head.pos = p;
            gb.clear(); db.clear();
            for (int i = 0; i < block; ++i)
            {
                const auto k = (size_t) (p + i);
                const float a = k < guide.size() ? guide[k] : 0.0f, b = k < dub.size() ? dub[k] : 0.0f;
                gb.setSample (0, i, a); gb.setSample (1, i, a); db.setSample (0, i, b); db.setSample (1, i, b);
            }
            g.processBlock (gb, midi);
            d.processBlock (db, midi);
            if ((since += block) >= (int) (sr * 0.1)) { since = 0; timed ([&] { g.runBackgroundNow(); d.runBackgroundNow(); }); g.waitUntilIdle (5000); }
        }
        head.playing = false;
        gb.clear(); db.clear();
        g.processBlock (gb, midi);
        d.processBlock (db, midi);   // STOP: the capture ends and the alignment starts
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (juce::Time::getMillisecondCounterHiRes() - t0 < 120000.0 && d.getStage() != VoxSyncProcessor::Stage::ready)
        {
            timed ([&] { g.runBackgroundNow(); d.runBackgroundNow(); });
            juce::Thread::sleep (30);
        }
        std::cout << "         guide located " << g.isGuideFileLocated() << " provisional " << g.isGuideProvisional()
                  << " dub stage " << (int) d.getStage() << " origin " << d.getCaptureOrigin() << " heard " << d.getLocateHeardSeconds() << std::endl;
        std::cout << "         aligned in " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s" << std::endl;
        check (g.isGuideFileLocated() && d.getStage() == VoxSyncProcessor::Stage::ready, "real guide and coro load, are found and align");
        timed ([&] { d.addMove (100.0, 100.5, 0.02); });
        timed ([&] { d.undoManager.undo(); });
        d.waitUntilIdle (60000);
        std::unique_ptr<juce::AudioProcessorEditor> ed (d.createEditor());
        auto* e = dynamic_cast<VoxSyncEditor*> (ed.get());
        e->testShowTracks (true);
        timed ([&] { e->refreshNow(); ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f); });
        std::cout << "         longest message-thread call: " << worst << " ms" << std::endl;
        check (d.getStage() == VoxSyncProcessor::Stage::ready, "after a hand move and undo it is aligned again");
        check (worst < 500.0, "no call on Ableton's message thread blocks for long");
        g.apvts.getParameter ("role")->setValueNotifyingHost (0.0f);
        g.runBackgroundNow();
    }

    /** Playlist: every copy in the song, CAPTURAR TODAS and ALINEAR TODAS. */
    void testPlaylist (const juce::String& screenshot)
    {
        std::cout << "Plugin: playlist (capture and align every track at once)" << std::endl;
        const double sr = 48000.0;
        const int block = 512;
        const auto t = makeTakes (sr, 321);
        const auto guide = sing (t.guide, sr, t.length, 5, 1.0f);
        const auto dubA = sing (t.dub, sr, t.length, 6, 0.6f);
        const auto dubB = sing (t.dub, sr, t.length, 9, 0.5f);

        struct Head : juce::AudioPlayHead
        {
            juce::int64 pos = 0; bool playing = false;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (pos); p.setBpm (120.0); return p;
            }
        } head;

        VoxSyncProcessor guideCopy, dubOne, dubTwo;
        for (auto* p : { &guideCopy, &dubOne, &dubTwo })
        {
            p->setPlayHead (&head);
            p->setRateAndBufferSizeDetails (sr, block);
            p->prepareToPlay (sr, block);
        }
        guideCopy.updateTrackProperties ({ "Voz principal", juce::Colour (0xffff9a3c) });
        dubOne.updateTrackProperties ({ "Doble izquierdo", juce::Colour (0xff7ad35a) });
        guideCopy.apvts.getParameter ("role")->setValueNotifyingHost (1.0f);
        guideCopy.runBackgroundNow();

        const auto copies = VoxSyncProcessor::allCopies();
        check (copies.size() == 3 && copies[0] == &guideCopy && copies[2] == &dubTwo, "the playlist lists every copy in order");
        check (guideCopy.getTrackLabel() == "Voz principal" && dubTwo.getTrackLabel().startsWith ("PISTA "),
               "tracks show Ableton's name, or PISTA n when the host gives none");

        check (VoxSyncProcessor::captureAll() == 2, "CAPTURAR TODAS arms the two doubles (the guide records by itself)");
        check (dubOne.getStage() == VoxSyncProcessor::Stage::armed && dubTwo.getStage() == VoxSyncProcessor::Stage::armed
                   && VoxSyncProcessor::anyCapturing(), "both doubles wait for PLAY");

        juce::AudioBuffer<float> gb (4, block), b1 (4, block), b2 (4, block);
        juce::MidiBuffer midi;
        head.playing = true;
        for (int p = 0; p < t.length; p += block)
        {
            head.pos = p;
            const int n = juce::jmin (block, t.length - p);
            for (auto* b : { &gb, &b1, &b2 }) { b->setSize (4, n, false, false, true); b->clear(); }
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    gb.setSample (c, i, guide[(size_t) (p + i)]);
                    b1.setSample (c, i, dubA[(size_t) (p + i)]);
                    b2.setSample (c, i, dubB[(size_t) (p + i)]);
                }
            guideCopy.processBlock (gb, midi);
            dubOne.processBlock (b1, midi);
            dubTwo.processBlock (b2, midi);
        }
        head.playing = false;
        for (auto* b : { &gb, &b1, &b2 }) { b->setSize (4, block, false, false, true); b->clear(); }
        guideCopy.processBlock (gb, midi); dubOne.processBlock (b1, midi); dubTwo.processBlock (b2, midi);
        dubOne.runBackgroundNow(); dubTwo.runBackgroundNow();
        check (dubOne.waitUntilIdle (60000) && dubTwo.waitUntilIdle (60000)
                   && dubOne.getStage() == VoxSyncProcessor::Stage::ready && dubTwo.getStage() == VoxSyncProcessor::Stage::ready,
               "one PLAY + STOP aligns every double");

        check (VoxSyncProcessor::alignAll() == 2, "ALINEAR TODAS re-aligns both doubles");
        dubOne.runBackgroundNow(); dubTwo.runBackgroundNow();
        check (dubOne.waitUntilIdle (60000) && dubTwo.waitUntilIdle (60000)
                   && dubOne.getStage() == VoxSyncProcessor::Stage::ready && dubTwo.getStage() == VoxSyncProcessor::Stage::ready,
               "both are aligned again");

        if (screenshot.isNotEmpty())
        {
            head.pos = (juce::int64) (5.3 * sr);   // the song is at bar 3 or so
            for (auto* p : { &guideCopy, &dubOne, &dubTwo }) { gb.clear(); p->processBlock (gb, midi); }
            std::unique_ptr<juce::AudioProcessorEditor> ed (dubOne.createEditor());
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get())) { e->showTrackList (true); e->refreshNow(); }
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::File f (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
            auto outFile = f.getSiblingFile (f.getFileNameWithoutExtension() + "-pistas.png");
            outFile.deleteFile();
            juce::PNGImageFormat png;
            if (auto os = outFile.createOutputStream()) png.writeImageToStream (img, *os);

            // Editing in TODAS LAS PISTAS: from dubOne's window, move a piece of dubTwo and
            // drag one of its warp markers; the undo button undoes dubTwo's edit.
            if (auto* e = dynamic_cast<VoxSyncEditor*> (ed.get()))
            {
                auto& tl = e->getTrackList();
                tl.testMovePiece (dubTwo, 2.0, 2.4, 0.02);
                dubTwo.waitUntilIdle (60000);
                check (dubTwo.getMoves().size() == 1 && dubOne.getMoves().empty(), "a piece of another track is moved from TODAS LAS PISTAS");
                const auto m = dubTwo.getWarpMarkers();
                if (m.size() > 3) dubTwo.setWarpPin (m[2].dubSec, m[2].outSec + 0.03, "test");
                dubTwo.waitUntilIdle (60000);
                tl.testShowSeconds (1.5, 4.0);
                e->refreshNow();
                auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
                auto f2 = f.getSiblingFile (f.getFileNameWithoutExtension() + "-pistas-editar.png");
                f2.deleteFile();
                if (auto os = f2.createOutputStream()) png.writeImageToStream (im, *os);
                check (&e->undoProc() == &dubTwo, "undo in TODAS LAS PISTAS targets the track edited there");
                e->undoProc().undoManager.undo();   // the warp pin
                e->undoProc().undoManager.undo();   // the move
                dubTwo.waitUntilIdle (60000);
                check (dubTwo.getMoves().empty() && dubTwo.getPins().empty(), "undo takes those edits back");
            }
        }

        VoxSyncProcessor::captureAll();
        check (VoxSyncProcessor::captureAll() == 2 && ! VoxSyncProcessor::anyCapturing(), "pressing it again (DETENER TODAS) stops them all");

        for (auto* p : { &guideCopy, &dubOne, &dubTwo }) p->clearAll();
        guideCopy.apvts.getParameter ("role")->setValueNotifyingHost (0.0f);
        guideCopy.runBackgroundNow();
    }

    /** A whole song: 4 minutes of vocals. */
    void testWholeSong()
    {
        std::cout << "Whole song (4 minutes)" << std::endl;
        const double sr = 48000.0;
        Takes t;
        for (int k = 0; k < 17; ++k)
        {
            auto part = makeTakes (sr, 500 + (uint64_t) k);
            for (auto s : part.guide) { s.start += k * 14.0; t.guide.push_back (s); }
            for (auto s : part.dub)   { s.start += k * 14.0; t.dub.push_back (s); }
        }
        t.length = (int) (240.0 * sr);
        const auto guide = sing (t.guide, sr, t.length, 7, 1.0f);
        const auto dub = sing (t.dub, sr, t.length, 8, 0.6f);
        const auto start = juce::Time::getMillisecondCounterHiRes();
        AlignEngine::Settings s;
        const auto aligned = AlignEngine::align (guide.data(), t.length, dub.data(), t.length, sr, s);
        const double secs = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;
        double mean, mx;
        stats (onsetErrors (aligned, t.guide, sr), mean, mx);
        std::cout << "         " << t.guide.size() << " syllables, " << mean << " ms avg error, aligned in "
                  << secs << " s" << std::endl;
        check (mean < 5.0, "a whole 4-minute song aligns as precisely as a short part");
        check (secs < 30.0, "a whole song aligns in less than 30 seconds");
    }
}

/** The smooth (spectral) stretch, always used since 2026-12-17: tone bursts stretched 10 %
    slower, 10 % faster and wobbling must still start where the time map says. */
static void testSmoothStretchTiming()
{
    std::cout << "Smooth stretch timing" << std::endl;
    const double sr = 48000.0;
    const int n = (int) (sr * 12.0);
    std::vector<float> dub ((size_t) n, 0.0f);
    std::vector<double> onsets;
    for (double t = 0.5; t < 11.0; t += 0.37)
    {
        onsets.push_back (t);
        const int a = (int) (t * sr);
        for (int k = 0; k < (int) (0.12 * sr) && a + k < n; ++k)
            dub[(size_t) (a + k)] = 0.5f * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * k / sr)
                                     + 0.2f * std::sin (2.0 * juce::MathConstants<double>::pi * 1330.0 * k / sr);
    }
    const int hop = AlignEngine::hopFor (sr);
    const int steps = n / hop + 1;
    auto runMap = [&] (const char* name, std::function<double (double)> f)
    {
        std::vector<double> map ((size_t) steps);
        for (int k = 0; k < steps; ++k) map[(size_t) k] = f ((double) k * hop / sr) * sr;
        for (int k = 1; k < steps; ++k) map[(size_t) k] = std::max (map[(size_t) k], map[(size_t) k - 1]);
        auto out = AlignEngine::render (dub.data(), n, map, hop, n, sr, nullptr, true);
        // envelope 1 ms
        double sum = 0, sumAbs = 0, mx = -1e9; int cnt = 0;
        for (double d : onsets)
        {
            const double want = AlignEngine::outputAt (map, hop, d * sr);
            if (want < 0.2 * sr || want > n - 0.3 * sr) continue;
            // find first sample after want-40ms where |out| > 0.25
            int found = -1;
            for (int o = (int) (want - 0.04 * sr); o < (int) (want + 0.06 * sr); ++o)
                if (o >= 0 && o < n && std::abs (out[(size_t) o]) > 0.25f) { found = o; break; }
            if (found < 0) continue;
            const double e = (found - want) / sr * 1000.0;
            sum += e; sumAbs += std::abs (e); mx = std::max (mx, std::abs (e)); ++cnt;
        }
        std::printf ("         smooth stretch %-8s mean %+6.2f ms  abs %5.2f  max %5.2f  (%d)\n", name, sum / cnt, sumAbs / cnt, mx, cnt);
        check (cnt > 20 && sumAbs / cnt < 1.5, juce::String ("the smooth stretch keeps syllables on time (") + name + ")");
    };
    runMap ("slow0.9", [] (double t) { return 0.9 * t; });
    runMap ("fast1.1", [] (double t) { return 1.1 * t; });
    runMap ("wobble", [] (double t) { return t + 0.03 * std::sin (t * 2.0); });

}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<VoxSyncProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    testEngine (44100.0);
    testEngine (48000.0);
    testHarmony (44100.0);
    testHarmony (48000.0);
    testBreaths (48000.0);
    testRealSession (48000.0);
    testSmoothStretchTiming();
    if (juce::SystemStats::getEnvironmentVariable ("ONLY_ENGINE", {}).isNotEmpty()) return failures == 0 ? 0 : 1;
    testPlugin (argc > 1 ? juce::String (argv[1]) : juce::String());
    testLinkedGuide (argc > 1 ? juce::String (argv[1]) : juce::String());
    testDroppedFiles (argc > 1 ? juce::String (argv[1]) : juce::String());
    testGuideSaved();
    testRealFilesInPlugin();
    testPlaylist (argc > 1 ? juce::String (argv[1]) : juce::String());
    testWholeSong();

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
