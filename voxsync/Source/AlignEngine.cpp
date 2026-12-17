#include "AlignEngine.h"

#include <juce_dsp/juce_dsp.h>
#include "signalsmith-stretch.h"

#include <cmath>
#include <limits>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace AlignEngine
{
namespace
{
    constexpr int numBands = 28;
    constexpr int featureDims = numBands * 2; // band levels + their rise (onsets)

    bool cancelled (const CancelFlag* c) noexcept { return c != nullptr && c->load(); }

    /** Band levels (dB) every 'hop' samples, then onset strength and normalisation. */
    std::vector<float> computeFeatures (const float* x, int length, double sr, int hop, int& numFrames,
                                        std::vector<float>& loudness, std::vector<uint8_t>& audible,
                                        const CancelFlag* cancel)
    {
        const int order = sr > 50000.0 ? 11 : 10;
        const int fftSize = 1 << order;
        juce::dsp::FFT fft (order);

        numFrames = juce::jmax (1, length / hop + 1);
        std::vector<float> f ((size_t) numFrames * featureDims, 0.0f);

        // Log-spaced bands between 100 Hz and 8 kHz.
        std::vector<int> edges (numBands + 1);
        const double lo = 100.0, hi = juce::jmin (8000.0, sr * 0.45);
        for (int b = 0; b <= numBands; ++b)
        {
            const double hz = lo * std::pow (hi / lo, (double) b / numBands);
            edges[(size_t) b] = juce::jlimit (1, fftSize / 2 - 1, (int) std::lround (hz * fftSize / sr));
        }
        for (int b = 1; b <= numBands; ++b)
            edges[(size_t) b] = juce::jmax (edges[(size_t) b], edges[(size_t) b - 1] + 1);

        std::vector<float> window ((size_t) fftSize);
        for (int n = 0; n < fftSize; ++n)
            window[(size_t) n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) fftSize);

        std::vector<float> buf ((size_t) fftSize * 2);
        float maxDb = -200.0f;

        for (int t = 0; t < numFrames; ++t)
        {
            if ((t & 1023) == 0 && cancelled (cancel)) return {};

            const int start = t * hop - fftSize / 2;
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int n = 0; n < fftSize; ++n)
            {
                const int k = start + n;
                if (k >= 0 && k < length)
                    buf[(size_t) n] = x[k] * window[(size_t) n];
            }
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);

            float* row = f.data() + (size_t) t * featureDims;
            for (int b = 0; b < numBands; ++b)
            {
                double e = 0.0;
                for (int k = edges[(size_t) b]; k < edges[(size_t) b + 1]; ++k)
                    e += (double) buf[(size_t) k] * buf[(size_t) k];
                const float db = 10.0f * (float) std::log10 (e + 1.0e-12);
                row[b] = db;
                maxDb = juce::jmax (maxDb, db);
            }
        }

        // Everything 55 dB below the loudest moment counts as silence (noise floor).
        const float floorDb = maxDb - 55.0f;

        // Breaths count as silence too. A breath is air: almost nothing below 900 Hz (a sung
        // vowel always has its pitch and first formant down there), clearly quieter than the
        // singing, and lasting a while (a "s" or "t" is loud and short). Without this, a loud
        // breath before a phrase in the guide looked like the start of the words and pulled
        // the doubles early.
        {
            int lowBands = 0;
            for (int b = 0; b < numBands; ++b)
                if ((double) edges[(size_t) b + 1] * sr / fftSize <= 900.0) lowBands = b + 1;
            std::vector<float> total ((size_t) numFrames), lowShare ((size_t) numFrames);
            std::vector<float> loudFrames;
            for (int t = 0; t < numFrames; ++t)
            {
                const float* row = f.data() + (size_t) t * featureDims;
                double all = 0.0, low = 0.0;
                for (int b = 0; b < numBands; ++b)
                {
                    const double e = std::pow (10.0, row[b] / 10.0);
                    all += e;
                    if (b < lowBands) low += e;
                }
                total[(size_t) t] = 10.0f * (float) std::log10 (all + 1.0e-12);
                lowShare[(size_t) t] = (float) (low / (all + 1.0e-12));
                if (total[(size_t) t] > maxDb - 40.0f + 10.0f * std::log10 ((float) numBands)) loudFrames.push_back (total[(size_t) t]);
            }
            // Anything you can hear (voice or breath), measured before breaths are muted.
            audible.assign ((size_t) numFrames, 0);
            for (int k = 0; k < numFrames; ++k)
                audible[(size_t) k] = total[(size_t) k] <= maxDb - 42.0f ? 0
                                    : (lowShare[(size_t) k] >= 0.25f ? 2 : 1);   // 2 = voiced (has the voice's low end)
            float singing = maxDb;
            if (! loudFrames.empty())
            {
                auto q = loudFrames.begin() + (std::ptrdiff_t) (loudFrames.size() * 9 / 10);
                std::nth_element (loudFrames.begin(), q, loudFrames.end());
                singing = *q;
            }
            const int minRun = juce::jmax (1, (int) std::lround (0.06 * sr / hop));
            int t = 0;
            while (t < numFrames)
            {
                auto airy = [&] (int k) { return lowShare[(size_t) k] < 0.25f && total[(size_t) k] < singing - 8.0f; };
                if (! airy (t)) { ++t; continue; }
                int e = t;
                while (e < numFrames && airy (e)) ++e;
                if (e - t >= minRun)
                    for (int k = t; k < e; ++k)
                        for (int b = 0; b < numBands; ++b)
                            f[(size_t) k * featureDims + (size_t) b] = floorDb;
                t = e;
            }
        }
        loudness.assign ((size_t) numFrames, 0.0f);
        for (int t = 0; t < numFrames; ++t)
        {
            double sum = 0.0;
            for (int b = 0; b < numBands; ++b)
            {
                float& v = f[(size_t) t * featureDims + (size_t) b];
                sum += std::pow (10.0, v / 10.0);
                v = juce::jmax (v, floorDb);
            }
            // 0 = silence, 1 = within 15 dB of the loudest moment.
            const float db = 10.0f * (float) std::log10 (sum + 1.0e-12);
            loudness[(size_t) t] = juce::jlimit (0.0f, 1.0f, (db - (maxDb - 45.0f)) / 30.0f);
        }

        // Rise of each band over 10 ms: a sharp positive value at every syllable start.
        for (int t = 0; t < numFrames; ++t)
        {
            const int a = juce::jmax (0, t - 1), c = juce::jmin (numFrames - 1, t + 1);
            for (int b = 0; b < numBands; ++b)
            {
                const float d = f[(size_t) c * featureDims + (size_t) b] - f[(size_t) a * featureDims + (size_t) b];
                f[(size_t) t * featureDims + (size_t) (numBands + b)] = juce::jmax (0.0f, d);
            }
        }

        // Normalise: remove each band's average (a different mic or EQ still matches) and scale
        // levels and onsets to the same overall size (a quieter take still matches).
        for (int part = 0; part < 2; ++part)
        {
            double sumSq = 0.0;
            for (int b = part * numBands; b < (part + 1) * numBands; ++b)
            {
                double mean = 0.0;
                for (int t = 0; t < numFrames; ++t) mean += f[(size_t) t * featureDims + (size_t) b];
                mean /= numFrames;
                for (int t = 0; t < numFrames; ++t)
                {
                    float& v = f[(size_t) t * featureDims + (size_t) b];
                    v -= (float) mean;
                    sumSq += (double) v * v;
                }
            }
            const float scale = (float) (1.0 / std::sqrt (sumSq / ((double) numFrames * numBands) + 1.0e-9));
            const float weight = part == 0 ? 1.0f : 0.8f;
            for (int t = 0; t < numFrames; ++t)
                for (int b = part * numBands; b < (part + 1) * numBands; ++b)
                    f[(size_t) t * featureDims + (size_t) b] *= scale * weight;
        }

        return f;
    }

    inline float distance (const float* a, const float* b) noexcept
    {
        float s = 0.0f;
        for (int k = 0; k < featureDims; ++k)
        {
            const float d = a[k] - b[k];
            s += d * d;
        }
        return std::sqrt (s);
    }
}

int hopFor (double sampleRate) noexcept
{
    return juce::jmax (32, (int) std::lround (sampleRate * 0.005));
}

namespace
{
    // ---------------------------------------------------------------------------------
    // Syllable anchors (the main alignment since 2026-12-16).
    //
    // Why: a backing vocal usually sings a DIFFERENT note (harmony) with a softer, legato
    // delivery. Comparing spectra frame by frame (DTW) then matches the wrong things and
    // warps inside vowels, which sounds robotic and can even move words away from the
    // guide. What both takes always share is WHEN each syllable starts: a clear jump in
    // loudness after a dip. So we find those jumps in both takes, pair each strong jump of
    // the double with the guide's jump it belongs to, and move the double so the pairs
    // line up, like dropping warp markers on each word start. Between markers the audio
    // just slides (speed 1 = untouched); the speed changes are put in the quiet gaps.
    // ---------------------------------------------------------------------------------

    /** Loudness in dB every step (RMS), lightly smoothed (3 taps). */
    std::vector<float> stepLoudnessDb (const float* x, int length, int hop)
    {
        const int n = length / hop;
        std::vector<float> e ((size_t) juce::jmax (0, n));
        for (int t = 0; t < n; ++t)
        {
            double s = 0.0;
            for (int k = 0; k < hop; ++k) { const double v = x[(size_t) (t * hop + k)]; s += v * v; }
            e[(size_t) t] = (float) (20.0 * std::log10 (std::sqrt (s / hop) + 1.0e-9));
        }
        std::vector<float> sm (e);
        for (int t = 1; t + 1 < n; ++t)
            sm[(size_t) t] = 0.25f * e[(size_t) t - 1] + 0.5f * e[(size_t) t] + 0.25f * e[(size_t) t + 1];
        return sm;
    }

    float percentile95 (const std::vector<float>& e)
    {
        std::vector<float> v;
        for (auto x : e) if (x > -100.0f) v.push_back (x);
        if (v.empty()) return -100.0f;
        auto it = v.begin() + (std::ptrdiff_t) (0.95 * (double) (v.size() - 1));
        std::nth_element (v.begin(), it, v.end());
        return *it;
    }

    struct Rise { double step; float size; };

    /** Syllable starts: a dip followed, within 120 ms, by a rise of at least 5 dB to a
        level no more than 30 dB under the take's loud parts. The time given is when the
        rise gets within 6 dB of its top (when the ear hears the word "arrive"), with
        sub-step precision. */
    std::vector<Rise> findRises (std::vector<float> e)
    {
        std::vector<Rise> out;
        const int n = (int) e.size();
        if (n < 8) return out;
        const float top = percentile95 (e);
        for (auto& v : e) v = juce::jmax (v, top - 40.0f);   // ignore noise below the floor

        int k = 2;
        while (k < n - 2)
        {
            if (e[(size_t) k] <= e[(size_t) k - 1] && e[(size_t) k] <= e[(size_t) k + 1])
            {
                int j = k + 1;
                while (j < n - 1 && j - k < 24 && e[(size_t) j + 1] >= e[(size_t) j] - 0.3f) ++j;
                int jp = k;
                for (int q = k; q <= j; ++q) if (e[(size_t) q] > e[(size_t) jp]) jp = q;
                const float peak = e[(size_t) jp];
                if (peak - e[(size_t) k] >= 5.0f && peak > top - 30.0f)
                {
                    const float level = peak - 6.0f;
                    int q = k;
                    while (q < jp && e[(size_t) q] < level) ++q;
                    double t = q;
                    if (q > k)
                        t = (q - 1) + (level - e[(size_t) q - 1]) / juce::jmax (1.0e-6f, e[(size_t) q] - e[(size_t) q - 1]);
                    out.push_back ({ t, peak - e[(size_t) k] });
                    k = jp;
                    continue;
                }
            }
            ++k;
        }
        return out;
    }

    /** Pairs each strong rise of the double (6 dB or more) with a guide rise at most
        'maxSteps' away, in order (no crossings), maximising: guide rise size (capped at
        15 dB) minus 0.15 per step of distance. Strong, close guide syllables win; weak
        ornaments of the lead singer are left out. */
    std::vector<std::pair<float, float>> pairRises (const std::vector<Rise>& g, const std::vector<Rise>& d, int maxSteps)
    {
        struct Node { int guide; int dub; int parent; double score; };
        std::vector<Node> nodes;
        const int ng = (int) g.size();
        std::vector<int> bestAt ((size_t) ng, -1);       // best chain ending at each guide rise
        std::vector<int> prefix ((size_t) ng + 1, -1);   // best chain ending before guide rise i

        for (int j = 0; j < (int) d.size(); ++j)
        {
            if (d[(size_t) j].size < 6.0f) continue;
            const double t = d[(size_t) j].step;
            // best chain using only guide rises before each index (a snapshot, so this
            // double rise is used at most once)
            for (int i = 0; i < ng; ++i)
            {
                const int a = prefix[(size_t) i], b = bestAt[(size_t) i];
                prefix[(size_t) i + 1] = (b >= 0 && (a < 0 || nodes[(size_t) b].score > nodes[(size_t) a].score)) ? b : a;
            }
            std::vector<std::pair<int, int>> updates;
            auto lo = std::lower_bound (g.begin(), g.end(), t - maxSteps, [] (const Rise& r, double v) { return r.step < v; });
            for (auto it = lo; it != g.end() && it->step <= t + maxSteps; ++it)
            {
                const int i = (int) (it - g.begin());
                const double sc = juce::jmin (15.0f, it->size) - 0.15 * std::abs (it->step - t);
                if (sc <= 0.0) continue;
                const int p = prefix[(size_t) i];
                const double total = sc + (p >= 0 ? nodes[(size_t) p].score : 0.0);
                if (bestAt[(size_t) i] < 0 || nodes[(size_t) bestAt[(size_t) i]].score < total)
                {
                    nodes.push_back ({ i, j, p, total });
                    updates.push_back ({ i, (int) nodes.size() - 1 });
                }
            }
            for (auto& u : updates) bestAt[(size_t) u.first] = u.second;
        }

        int best = -1;
        for (int i = 0; i < ng; ++i)
            if (bestAt[(size_t) i] >= 0 && (best < 0 || nodes[(size_t) bestAt[(size_t) i]].score > nodes[(size_t) best].score))
                best = bestAt[(size_t) i];
        std::vector<std::pair<float, float>> pairs;
        for (int k = best; k >= 0; k = nodes[(size_t) k].parent)
            pairs.push_back ({ (float) g[(size_t) nodes[(size_t) k].guide].step, (float) d[(size_t) nodes[(size_t) k].dub].step });
        std::reverse (pairs.begin(), pairs.end());
        return pairs;
    }
}

Path findPath (const float* guide, int guideLength, const float* dub, int dubLength,
               double sampleRate, double maxShiftSeconds, const CancelFlag* cancel)
{
    Path path;
    if (guideLength <= 0 || dubLength <= 0 || sampleRate <= 0.0)
        return path;

    const int hop = hopFor (sampleRate);
    int n = 0, m = 0;
    std::vector<float> lg, ld;
    std::vector<uint8_t> ag, ad;
    const auto fg = computeFeatures (guide, guideLength, sampleRate, hop, n, lg, ag, cancel);
    const auto fd = computeFeatures (dub, dubLength, sampleRate, hop, m, ld, ad, cancel);
    if (fg.empty() || fd.empty())
        return path;

    // Only look for matches within +-maxShift of the same moment (Sakoe-Chiba band).
    const int w = juce::jmax (4, (int) std::lround (maxShiftSeconds * sampleRate / hop));
    const int width = 2 * w + 1;
    const float inf = std::numeric_limits<float>::infinity();

    auto centreOf = [n, m] (int i) { return n > 1 ? (int) std::lround ((double) i * (m - 1) / (n - 1)) : 0; };

    // A cost for holding or skipping keeps the path straight where both takes agree, so
    // only real timing differences move the audio. It is cheap in silence and expensive
    // while singing: gaps between words absorb the stretching, the voice itself stays natural.
    double diagSum = 0.0;
    int diagCount = 0;
    for (int i = 0; i < n; i += 4)
    {
        diagSum += distance (fg.data() + (size_t) i * featureDims, fd.data() + (size_t) centreOf (i) * featureDims);
        ++diagCount;
    }
    const float penalty = (float) (0.4 * diagSum / juce::jmax (1, diagCount));

    std::vector<uint8_t> dirs ((size_t) n * (size_t) width, 0);
    std::vector<int> los ((size_t) n);
    std::vector<float> prev ((size_t) width, inf), cur ((size_t) width, inf);
    int prevLo = 0, prevHi = -1;

    for (int i = 0; i < n; ++i)
    {
        if ((i & 511) == 0 && cancelled (cancel)) return {};

        const int c = centreOf (i);
        const int lo = juce::jmax (0, c - w), hi = juce::jmin (m - 1, c + w);
        los[(size_t) i] = lo;
        std::fill (cur.begin(), cur.end(), inf);
        const float* gi = fg.data() + (size_t) i * featureDims;
        uint8_t* drow = dirs.data() + (size_t) i * (size_t) width;

        for (int j = lo; j <= hi; ++j)
        {
            const float cost = distance (gi, fd.data() + (size_t) j * featureDims);
            float best;
            uint8_t dir = 0;

            if (i == 0 && j == 0)
                best = cost;
            else
            {
                auto prevAt = [&] (int jj) { return (jj >= prevLo && jj <= prevHi) ? prev[(size_t) (jj - prevLo)] : inf; };
                const float diag = i > 0 && j > 0 ? prevAt (j - 1) + 2.0f * cost : inf;
                const float pen = penalty * (0.25f + 1.5f * juce::jmax (lg[(size_t) i], ld[(size_t) j]));
                const float up   = i > 0 ? prevAt (j) + cost + pen : inf;                       // dub holds
                const float left = j > lo ? cur[(size_t) (j - 1 - lo)] + cost + pen : inf;     // dub skips
                best = diag; dir = 0;
                if (up < best)   { best = up;   dir = 1; }
                if (left < best) { best = left; dir = 2; }
            }
            cur[(size_t) (j - lo)] = best;
            drow[j - lo] = dir;
        }
        std::swap (prev, cur);
        prevLo = lo; prevHi = hi;
    }

    // Walk back from the end and average the dub positions that match each guide step.
    std::vector<double> sum ((size_t) n, 0.0);
    std::vector<int> count ((size_t) n, 0);
    int i = n - 1, j = m - 1;
    if (j < los[(size_t) i] || j > los[(size_t) i] + width - 1)
        j = juce::jlimit (los[(size_t) i], los[(size_t) i] + width - 1, j);
    while (true)
    {
        sum[(size_t) i] += j;
        ++count[(size_t) i];
        if (i == 0 && j == 0) break;
        const uint8_t d = dirs[(size_t) i * (size_t) width + (size_t) (j - los[(size_t) i])];
        if (i == 0)      --j;
        else if (j == 0) --i;
        else if (d == 0) { --i; --j; }
        else if (d == 1) --i;
        else             --j;
        j = juce::jlimit (los[(size_t) i], los[(size_t) i] + width - 1, j); // never leave the band
    }

    path.hop = hop;
    path.sampleRate = sampleRate;
    path.dubLoudness = ld;
    path.dubAudible = ad;
    path.guideLoudness = lg;

    // Syllable anchors (see above): what the time map is built from.
    {
        const auto eg = stepLoudnessDb (guide, guideLength, hop);
        const auto ed = stepLoudnessDb (dub, dubLength, hop);
        const int maxSteps = (int) std::lround (juce::jmin (0.2, maxShiftSeconds) * sampleRate / hop);
        const auto dubRises = findRises (ed);
        path.anchors = pairRises (findRises (eg), dubRises, maxSteps);
        path.dubOnsets.clear();
        for (const auto& r : dubRises) path.dubOnsets.push_back ((float) r.step);
        const float top = percentile95 (ed);
        path.dubQuiet.resize (ed.size());
        for (size_t k = 0; k < ed.size(); ++k) path.dubQuiet[k] = ed[k] < top - 30.0f ? 1 : 0;
    }

    path.dubStepForGuideStep.resize ((size_t) n);
    for (int k = 0; k < n; ++k)
        path.dubStepForGuideStep[(size_t) k] = count[(size_t) k] > 0 ? (float) (sum[(size_t) k] / count[(size_t) k]) : (float) k;
    return path;
}

namespace
{
    /** Time map from syllable anchors. Returns an empty map when there are too few. */
    std::vector<double> anchorMap (const Path& path, const Settings& s)
    {
        const int n = (int) path.dubStepForGuideStep.size();
        auto P = path.anchors;
        if (n == 0 || P.size() < 2) return {};

        // FLEXIBILIDAD: how different one syllable's correction may be from its neighbours'
        // (within 1.5 s). 0 = 30 ms (only clear, consistent moves), 1 = 80 ms (each syllable
        // on its own). An anchor further off than that is a mistake of the detector: dropped.
        const double stepsPerSecond = path.sampleRate / juce::jmax (1, path.hop);
        const double tolerance = juce::jmap ((double) juce::jlimit (0.0f, 1.0f, s.flexibility), 0.03, 0.08) * stepsPerSecond;
        const double near = 1.5 * stepsPerSecond;
        {
            std::vector<std::pair<float, float>> kept;
            std::vector<double> nb;
            for (size_t k = 0; k < P.size(); ++k)
            {
                nb.clear();
                for (auto& q : P)
                    if (std::abs (q.first - P[k].first) <= near) nb.push_back (q.second - q.first);
                if (nb.size() >= 3)
                {
                    auto mid = nb.begin() + (std::ptrdiff_t) (nb.size() / 2);
                    std::nth_element (nb.begin(), mid, nb.end());
                    if (std::abs ((P[k].second - P[k].first) - *mid) > tolerance) continue;
                }
                kept.push_back (P[k]);
            }
            P.swap (kept);
        }
        if (P.size() < 2) return {};

        // Offset (dub minus guide, in steps) for every guide step. Before the first and after
        // the last anchor it stays put. Between two anchors it changes from one to the other;
        // steps where the double is quiet take 20 times more of that change, so the double
        // waits or catches up in the gaps and the voice itself keeps its natural speed.
        const auto& quiet = path.dubQuiet;
        auto isQuiet = [&] (double dubStep)
        {
            if (quiet.empty()) return false;
            const int k = juce::jlimit (0, (int) quiet.size() - 1, (int) dubStep);
            return quiet[(size_t) k] != 0;
        };
        std::vector<double> off ((size_t) n, 0.0);
        const double first = P.front().second - P.front().first, last = P.back().second - P.back().first;
        for (int t = 0; t < n; ++t)
            off[(size_t) t] = t <= P.front().first ? first : last;
        std::vector<double> w;
        for (size_t k = 0; k + 1 < P.size(); ++k)
        {
            const int a = juce::jlimit (0, n - 1, (int) std::lround (P[k].first));
            const int b = juce::jlimit (0, n - 1, (int) std::lround (P[k + 1].first));
            const double da = P[k].second - P[k].first, db = P[k + 1].second - P[k + 1].first;
            if (b <= a) continue;
            w.assign ((size_t) (b - a + 1), 0.0);
            for (int t = a; t < b; ++t)
                w[(size_t) (t - a + 1)] = w[(size_t) (t - a)] + (isQuiet (t + da) ? 20.0 : 1.0);
            for (int t = a; t <= b; ++t)
                off[(size_t) t] = da + (db - da) * w[(size_t) (t - a)] / w.back();
        }

        // FUERZA scales the correction; then never go backwards in the double.
        const double strength = juce::jlimit (0.0f, 1.0f, s.strength);
        const double dubSteps = path.dubLoudness.empty() ? (double) n : (double) path.dubLoudness.size();
        std::vector<double> map ((size_t) n);
        double prev = 0.0;
        for (int t = 0; t < n; ++t)
        {
            double v = juce::jlimit (0.0, juce::jmax (0.0, dubSteps - 1.0), t + strength * off[(size_t) t]);
            if (t > 0) v = juce::jmax (v, prev);
            map[(size_t) t] = prev = v;
        }
        for (auto& v : map) v *= path.hop; // steps -> samples
        return map;
    }
}

static std::vector<double> dtwMap (const Path& path, const Settings& s);

std::vector<double> buildTimeMap (const Path& path, const Settings& s)
{
    // Two ways to build the map; pick the one this take needs.
    // A real double (same melody, same voice) gives DTW a clear match everywhere, and DTW
    // also follows how long each note is held. A harmony or a very different voice
    // confuses DTW (it matches the wrong things), and then it disagrees with the syllable
    // starts heard in both takes. So: where DTW lands on the syllable anchors (median
    // difference under 12 ms), trust DTW; otherwise use the anchors.
    auto dtw = dtwMap (path, s);
    auto anchored = anchorMap (path, s);
    if (anchored.empty() || dtw.empty()) return dtw;

    std::vector<double> diffs;
    const double strength = juce::jlimit (0.0f, 1.0f, s.strength);
    for (auto& a : path.anchors)
    {
        const int g = (int) std::lround (a.first);
        if (g < 0 || g >= (int) dtw.size()) continue;
        const double want = g + strength * (a.second - a.first);
        diffs.push_back (std::abs (dtw[(size_t) g] / path.hop - want));
    }
    if (diffs.empty()) return dtw;
    auto mid = diffs.begin() + (std::ptrdiff_t) (diffs.size() / 2);
    std::nth_element (diffs.begin(), mid, diffs.end());
    const double disagreeMs = *mid * path.hop * 1000.0 / path.sampleRate;
    return disagreeMs < 12.0 ? dtw : anchored;
}

static std::vector<double> dtwMap (const Path& path, const Settings& s)
{

    const auto& raw = path.dubStepForGuideStep;
    const int n = (int) raw.size();
    std::vector<double> map ((size_t) n);
    if (n == 0) return map;

    // How far each moment moves (smoothing this, not the positions, keeps the ends put).
    std::vector<double> a ((size_t) n), b ((size_t) n);
    for (int i = 0; i < n; ++i) a[(size_t) i] = raw[(size_t) i] - i;

    // FLEXIBILIDAD: a median filter removes jitter but keeps the jumps between words
    // sharp. Its window goes from 200 ms (only broad moves) down to 20 ms (every detail).
    const float flex = juce::jlimit (0.0f, 1.0f, s.flexibility);
    const int half = juce::jmax (2, (int) std::lround (juce::jmap (flex, 20.0f, 2.0f)));
    {
        std::vector<double> win;
        for (int i = 0; i < n; ++i)
        {
            const int lo = juce::jmax (0, i - half), hi = juce::jmin (n - 1, i + half);
            win.assign (a.begin() + lo, a.begin() + hi + 1);
            auto mid = win.begin() + (std::ptrdiff_t) (win.size() / 2);
            std::nth_element (win.begin(), mid, win.end());
            b[(size_t) i] = *mid;
        }
        std::swap (a, b);
    }

    // Then a light 15 ms smoothing so moves glide instead of stepping in 5 ms jumps.
    for (int pass = 0; pass < 2; ++pass)
    {
        double acc = 0.0;
        int lo = 0, hi = -1;
        for (int i = 0; i < n; ++i)
        {
            const int wantLo = juce::jmax (0, i - 1), wantHi = juce::jmin (n - 1, i + 1);
            while (hi < wantHi) acc += a[(size_t) ++hi];
            while (lo < wantLo) acc -= a[(size_t) lo++];
            b[(size_t) i] = acc / (hi - lo + 1);
        }
        std::swap (a, b);
    }

    // FUERZA, then keep time moving forward (never backwards), with rules that came from
    // LEO's real session (2026-12-16):
    //  - while the double sings it may only go 1.5x slower or faster (more sounds digital);
    //  - when the guide's note has ended but the double still holds its note, the double plays
    //    at normal speed: its long notes are never squeezed or cut;
    //  - a breath plays at normal speed (never stretched or repeated);
    //  - only in real silence may it wait or jump as much as needed.
    const double strength = juce::jlimit (0.0f, 1.0f, s.strength);
    const auto& loud = path.dubLoudness;
    const auto& aud = path.dubAudible;
    const auto& gl = path.guideLoudness;
    auto near = [] (const auto& v, double step, auto&& pred)
    {
        const int k = juce::jlimit (0, (int) v.size() - 1, (int) std::lround (step));
        for (int d = -1; d <= 1; ++d)   // 5 ms either side: the very start of a word already counts
        {
            const int kk = k + d;
            if (kk >= 0 && kk < (int) v.size() && pred (v[(size_t) kk])) return true;
        }
        return false;
    };
    // Breaths of the double: air (no low end of a voice) lasting 60 ms or more. A short "s" or
    // "t" stays part of its word.
    std::vector<uint8_t> breathStep (loud.size(), 0);
    if (aud.size() == loud.size())
    {
        const int minRun = (int) std::lround (0.06 * path.sampleRate / juce::jmax (1, path.hop));
        int k = 0;
        const int total = (int) aud.size();
        while (k < total)
        {
            if (aud[(size_t) k] != 1) { ++k; continue; }
            int e = k;
            while (e < total && aud[(size_t) e] == 1) ++e;
            if (e - k >= minRun)
                for (int q = k; q < e; ++q) breathStep[(size_t) q] = 1;
            k = e;
        }
    }
    auto singingAt = [&] (double step)
    {
        if (loud.empty()) return true;
        const int k = juce::jlimit (0, (int) loud.size() - 1, (int) std::lround (step));
        for (int d = -1; d <= 1; ++d)   // 5 ms either side: the very start of a word already counts
        {
            const int kk = k + d;
            if (kk >= 0 && kk < (int) loud.size() && loud[(size_t) kk] > 0.15f && ! breathStep[(size_t) kk]) return true;
        }
        return false;
    };
    auto breathAt = [&] (double step)
    {
        if (breathStep.empty()) return false;
        return breathStep[(size_t) juce::jlimit (0, (int) breathStep.size() - 1, (int) std::lround (step))] != 0;
    };
    auto guideSingingAt = [&] (int i) { return gl.empty() || near (gl, (double) i, [] (float x) { return x > 0.15f; }); };

    const int tailSteps = (int) std::lround (0.4 * path.sampleRate / juce::jmax (1, path.hop));
    int lastGuideSinging = -1000000;
    // Steps where the guide is in a real pause (silent for 250 ms or more), not a gap between words.
    std::vector<uint8_t> guidePause ((size_t) n, 0);
    {
        const int minPause = (int) std::lround (0.25 * path.sampleRate / juce::jmax (1, path.hop));
        int k = 0;
        while (k < n)
        {
            if (guideSingingAt (k)) { ++k; continue; }
            int e = k;
            while (e < n && ! guideSingingAt (e)) ++e;
            if (e - k >= minPause || e == n)
                for (int q = k; q < e; ++q) guidePause[(size_t) q] = 1;
            k = e;
        }
    }
    // Syllable starts and note ends of the double (its own steps), used below.
    const int m = (int) loud.size();
    std::vector<uint8_t> event ((size_t) m, 0), noteStart ((size_t) m, 0);
    {
        auto rise = [&loud, m] (int t) { return t >= 3 && t < m ? loud[(size_t) t] - loud[(size_t) t - 3] : 0.0f; };
        for (int t = 1; t < m; ++t)
        {
            const bool crossing = (loud[(size_t) t - 1] <= 0.15f) != (loud[(size_t) t] <= 0.15f);
            bool peak = rise (t) > 0.08f;
            for (int d = -6; d <= 6 && peak; ++d)
                if (d != 0 && (rise (t + d) > rise (t) || (d < 0 && rise (t + d) == rise (t)))) peak = false;
            // ...and where a note fades out (its level falls through -30 dB).
            bool fade = loud[(size_t) t - 1] > 0.5f && loud[(size_t) t] <= 0.5f;
            for (int d = 1; d <= 8 && fade; ++d)   // and stays down for 40 ms: a real note end, not a dip
                if (t + d < m && loud[(size_t) (t + d)] > 0.5f) fade = false;
            if (crossing || peak || fade) event[(size_t) t] = 1;
            if (crossing || (peak && rise (t) > 0.2f)) noteStart[(size_t) t] = 1;   // clear new notes only
        }
    }
    auto noteStartBetween = [&noteStart, m] (double from, double to)
    {
        for (int t = juce::jlimit (0, m, (int) std::ceil (from)); t <= juce::jlimit (-1, m - 1, (int) std::ceil (to)); ++t)
            if (noteStart[(size_t) t]) return true;
        return false;
    };

    std::vector<uint8_t> held ((size_t) n, 0);
    const int maxNoteSteps = (int) std::lround (2.0 * path.sampleRate / juce::jmax (1, path.hop));
    for (int i = 0; i < n; ++i)
    {
        if (guideSingingAt (i)) lastGuideSinging = i;
        double v = i + strength * a[(size_t) i];
        if (i > 0)
        {
            if (guidePause[(size_t) i] && ! guidePause[(size_t) i - 1])
            {
                // The guide's phrase just ended. If the double was squeezed to end with it (its
                // last note cut short), play that whole note at its own speed from where it
                // started instead, so held notes are never cut.
                int j = i - 1;
                while (j > 0 && i - j < tailSteps && ! singingAt (map[(size_t) j])) --j;
                if (singingAt (map[(size_t) j]))
                {
                    int k0 = j;
                    while (k0 > 0 && j - k0 < maxNoteSteps && singingAt (map[(size_t) k0 - 1])
                           && ! noteStartBetween (map[(size_t) k0 - 1], map[(size_t) k0]))
                        --k0;
                    for (int q = k0 + 1; q < i; ++q)
                    {
                        map[(size_t) q] = juce::jmin (map[(size_t) q], map[(size_t) k0] + (double) (q - k0));
                        held[(size_t) q] = 1;
                    }
                }
            }
            const double prev = map[(size_t) i - 1];
            if (singingAt (prev))
            {
                // Only the note that was sounding when the guide stopped (never the next phrase).
                const bool heldNote = guidePause[(size_t) i] && i - lastGuideSinging <= maxNoteSteps
                                       && (held[(size_t) i - 1] || ! guidePause[(size_t) i - 1]);
                if (heldNote)
                {
                    v = map[(size_t) i - 1] + 1.0;
                    held[(size_t) i] = 1;
                }
                else
                    v = juce::jlimit (prev + 0.25, prev + 4.0, v);   // at most 4x slower/faster while singing
            }
            else
                v = juce::jlimit (prev, prev + 16.0, v);            // silence or breath: wait or jump
                                                                    // (breaths are placed further down)
        }
        map[(size_t) i] = v;
    }

    // Never move the double further than a real double can be off (a held note may run longer).
    {
        const double maxMove = juce::jmax (1.0, s.maxMoveSeconds * path.sampleRate / juce::jmax (1, path.hop));
        for (int i = 0; i < n; ++i)
            if (! held[(size_t) i])
                map[(size_t) i] = juce::jlimit ((double) i - maxMove, (double) i + maxMove, map[(size_t) i]);
        for (int i = 1; i < n; ++i)
            map[(size_t) i] = juce::jmax (map[(size_t) i], map[(size_t) i - 1]);   // still never backwards
    }


    // A breath belongs to the word after it: it ends right where that word starts and keeps its
    // own length. The silence before it absorbs the move. (Before, the breath was stretched or
    // left behind, which sounded like the double coming in early.)
    {
        auto isBreath = [&] (double pos) { return breathAt (pos) && ! singingAt (pos); };
        int i = n - 1;
        while (i > 0)
        {
            // The first sung step of a phrase whose double has a breath just before it (up to 60 ms).
            int gap = 0;
            if (singingAt (map[(size_t) i]) && ! singingAt (map[(size_t) i - 1]))
                for (int g = 1; g <= 12 && gap == 0; ++g)
                    if (isBreath (map[(size_t) i] - g)) gap = g;
            if (gap == 0)
            {
                --i;
                continue;
            }
            const int e = i;
            int k = e - 1;
            // Walk the breath backwards at its own speed, as long as the guide's pause leaves room.
            while (k > 0 && (e - k <= gap || isBreath (map[(size_t) e] - (double) (e - k))) && ! singingAt (map[(size_t) k - 1]))
            {
                map[(size_t) k] = map[(size_t) e] - (double) (e - k);
                --k;
            }
            map[(size_t) k] = juce::jmin (map[(size_t) k], map[(size_t) k + 1]);
            // Before the breath: silence waits (never runs into the breath or backwards).
            for (int q = k - 1; q >= 0 && map[(size_t) q] > map[(size_t) q + 1]; --q)
                map[(size_t) q] = map[(size_t) q + 1];
            i = k - 1;
        }
    }

    // Like warp markers in Ableton: the double is pinned at the start and end of every
    // syllable, and in between it plays at one even speed. Before, the speed changed in
    // sudden jumps inside the notes, which is what sounded "digital".
    if (! loud.empty())
    {
        std::vector<uint8_t> anchor ((size_t) n, 0);
        anchor[0] = 1; anchor[(size_t) n - 1] = 1;
        for (int i = 1; i < n; ++i)
        {
            if (! singingAt (map[(size_t) i]) || ! singingAt (map[(size_t) i - 1])) { anchor[(size_t) i] = 1; continue; }   // silence, and the first sung step
            const int from = juce::jlimit (0, m - 1, (int) std::ceil (map[(size_t) i - 1])), to = juce::jlimit (0, m - 1, (int) std::ceil (map[(size_t) i]));
            for (int t = from; t <= to && ! anchor[(size_t) i]; ++t)
                if (event[(size_t) t]) anchor[(size_t) i] = 1;
        }
        int a = 0;
        for (int b = 1; b < n; ++b)
        {
            if (! anchor[(size_t) b]) continue;
            for (int i = a + 1; i < b; ++i)
                map[(size_t) i] = map[(size_t) a] + (map[(size_t) b] - map[(size_t) a]) * (double) (i - a) / (double) (b - a);
            a = b;
        }
    }

    for (auto& v : map) v *= path.hop; // steps -> samples
    return map;
}

void applyMoves (std::vector<double>& map, int hop, double sr, const std::vector<ManualMove>& moves)
{
    if (moves.empty() || map.empty() || hop <= 0 || sr <= 0.0) return;
    const int n = (int) map.size();
    for (const auto& mv : moves)
    {
        if (mv.end <= mv.start || std::abs (mv.shift) < 1.0e-6) continue;
        // Ramp length: long enough that the speed never changes by more than half.
        const double ramp = juce::jmax (0.03, 3.0 * std::abs (mv.shift));
        const int k0 = juce::jmax (0, (int) std::floor ((mv.start - ramp) * sr / hop));
        const int k1 = juce::jmin (n - 1, (int) std::ceil ((mv.end + ramp) * sr / hop));
        for (int k = k0; k <= k1; ++k)
        {
            const double t = (double) k * hop / sr;
            double w = 1.0;
            if (t < mv.start)    w = 1.0 - (mv.start - t) / ramp;
            else if (t > mv.end) w = 1.0 - (t - mv.end) / ramp;
            w = juce::jlimit (0.0, 1.0, w);
            w = w * w * (3.0 - 2.0 * w);   // smooth start and stop of the glide
            map[(size_t) k] -= w * mv.shift * sr;
        }
    }
    map[0] = juce::jmax (0.0, map[0]);
    for (int k = 1; k < n; ++k)
        map[(size_t) k] = juce::jmax (map[(size_t) k], map[(size_t) k - 1]);   // never backwards
}

double outputAt (const std::vector<double>& map, int hop, double d) noexcept
{
    if (map.empty()) return d;
    if (d <= map.front()) return d - map.front();
    if (d >= map.back())  return (double) (map.size() - 1) * hop + (d - map.back());
    // The map never goes backwards: find the step where it passes d.
    const auto it = std::lower_bound (map.begin(), map.end(), d);
    const int i = (int) (it - map.begin());
    if (i <= 0) return 0.0;
    const double a = map[(size_t) i - 1], b = map[(size_t) i];
    const double mu = b > a ? (d - a) / (b - a) : 0.0;
    return ((double) (i - 1) + mu) * hop;
}

std::vector<WarpMarker> warpMarkers (const std::vector<double>& map, int hop, double sr,
                                     const std::vector<double>& onsets, const std::vector<WarpPin>& pins)
{
    std::vector<WarpMarker> out;
    if (map.empty() || hop <= 0 || sr <= 0.0) return out;
    for (double d : onsets)
    {
        // A pin replaces the syllable start it sits on (closer than 15 ms).
        bool covered = false;
        for (const auto& p : pins) if (std::abs (p.dubSec - d) < 0.015) { covered = true; break; }
        if (! covered) out.push_back ({ d, outputAt (map, hop, d * sr) / sr, false });
    }
    for (const auto& p : pins) out.push_back ({ p.dubSec, outputAt (map, hop, p.dubSec * sr) / sr, true });
    std::sort (out.begin(), out.end(), [] (const WarpMarker& a, const WarpMarker& b) { return a.dubSec < b.dubSec; });
    return out;
}

void applyWarps (std::vector<double>& map, int hop, double sr, const std::vector<double>& onsets, const std::vector<WarpPin>& pins)
{
    if (pins.empty() || map.empty() || hop <= 0 || sr <= 0.0) return;
    const int n = (int) map.size();
    const double total = (double) (n - 1) * hop;

    // Every marker: where it plays now (before) and where it must play (after). Markers
    // without a pin stay put, so only the audio next to a dragged marker changes.
    auto markers = warpMarkers (map, hop, sr, onsets, {});
    std::vector<std::pair<double, double>> pts;   // (new output time, old output time), samples
    {
        std::vector<WarpMarker> all;
        for (const auto& m : markers)
        {
            bool covered = false;
            for (const auto& p : pins) if (std::abs (p.dubSec - m.dubSec) < 0.015) { covered = true; break; }
            if (! covered) all.push_back (m);
        }
        for (const auto& p : pins) all.push_back ({ p.dubSec, p.outSec, true });
        std::sort (all.begin(), all.end(), [] (const WarpMarker& a, const WarpMarker& b) { return a.dubSec < b.dubSec; });
        const double gap = 0.005 * sr;   // markers never cross: at least 5 ms apart
        double last = -1.0e18;
        for (const auto& m : all)
        {
            const double oldOut = outputAt (map, hop, m.dubSec * sr);
            double newOut = m.pinned ? m.outSec * sr : oldOut;
            newOut = juce::jmax (newOut, last + gap);
            last = newOut;
            pts.push_back ({ newOut, oldOut });
        }
    }
    if (pts.empty()) return;
    // Ends of the take stay where they are.
    if (pts.front().first > 0.0 && pts.front().second > 0.0) pts.insert (pts.begin(), { 0.0, 0.0 });
    if (pts.back().first < total && pts.back().second < total) pts.push_back ({ total, total });

    const auto old = map;
    size_t j = 0;
    for (int k = 0; k < n; ++k)
    {
        const double t = (double) k * hop;
        double src;
        if (t <= pts.front().first)      src = pts.front().second + (t - pts.front().first);
        else if (t >= pts.back().first)  src = pts.back().second + (t - pts.back().first);
        else
        {
            while (j + 1 < pts.size() && pts[j + 1].first < t) ++j;
            const auto& a = pts[j];
            const auto& b = pts[j + 1];
            const double mu = b.first > a.first ? (t - a.first) / (b.first - a.first) : 0.0;
            src = a.second + mu * (b.second - a.second);
        }
        map[(size_t) k] = mapAt (old, hop, src);
    }
    map[0] = juce::jmax (0.0, map[0]);
    for (int k = 1; k < n; ++k)
        map[(size_t) k] = juce::jmax (map[(size_t) k], map[(size_t) k - 1]);
}

double mapAt (const std::vector<double>& map, int hop, double t) noexcept
{
    if (map.empty()) return t;
    const double pos = t / hop;
    const int last = (int) map.size() - 1;
    if (pos <= 0.0)  return map.front() + t;                      // before the first step: 1:1
    if (pos >= last) return map.back() + (t - (double) last * hop); // after the last step: 1:1
    const int i = (int) pos;
    const double mu = pos - i;
    return map[(size_t) i] + mu * (map[(size_t) i + 1] - map[(size_t) i]);
}

std::vector<float> renderSpectral (const float* dub, int dubLength, const std::vector<double>& map,
                           int hop, int outputLength, double sr, const CancelFlag* cancel)
{
    std::vector<float> out ((size_t) juce::jmax (0, outputLength), 0.0f);
    if (outputLength <= 0 || dubLength <= 0) return out;

    auto at = [dub, dubLength] (long long k) { return (k >= 0 && k < dubLength) ? dub[k] : 0.0f; };

    // Two versions of the moved voice, mixed moment by moment:
    //  - "copy": where the voice only moves in time (same speed), the original audio is
    //    simply played earlier or later. Nothing is processed, so it sounds exactly like the take.
    //  - "stretch": where it has to get longer or shorter, a high quality phase-vocoder
    //    time-stretch (Signalsmith Stretch, the same family of method as Ableton's
    //    Complex / Complex Pro warp modes) instead of the old grain method, which sounded digital.
    const int n = outputLength;
    std::vector<float> keep ((size_t) n, 0.0f);   // 1 = copy, 0 = stretch
    {
        const int span = juce::jmax (8, (int) std::lround (sr * 0.015));
        bool anyStretch = false;
        for (int o = 0; o < n; o += 16)
        {
            const double a = mapAt (map, hop, (double) (o - span)), b = mapAt (map, hop, (double) (o + span));
            const double slope = (b - a) / (2.0 * span);
            const float v = std::abs (slope - 1.0) < 0.005 ? 1.0f : 0.0f;
            for (int k = o; k < juce::jmin (n, o + 16); ++k) keep[(size_t) k] = v;
            anyStretch = anyStretch || v < 0.5f;
        }
        if (! anyStretch)
        {
            for (int o = 0; o < n; ++o)
            {
                const double pos = mapAt (map, hop, (double) o);
                const auto i = (long long) std::floor (pos);
                const float mu = (float) (pos - (double) i);
                out[(size_t) o] = at (i) + mu * (at (i + 1) - at (i));
            }
            return out;
        }
        // Use "copy" only where it stays copy for 12 ms on both sides, then fade over 12 ms,
        // so a fade never reaches into a part that really is stretched.
        const int fade = juce::jmax (8, (int) std::lround (sr * 0.012));
        std::vector<float> eroded ((size_t) n);
        {
            int lastStretch = -1000000000;
            std::vector<int> nextStretch ((size_t) n);
            int nxt = 1000000000;
            for (int o = n - 1; o >= 0; --o) { if (keep[(size_t) o] < 0.5f) nxt = o; nextStretch[(size_t) o] = nxt; }
            for (int o = 0; o < n; ++o)
            {
                if (keep[(size_t) o] < 0.5f) lastStretch = o;
                eroded[(size_t) o] = (o - lastStretch > fade && nextStretch[(size_t) o] - o > fade) ? 1.0f : 0.0f;
            }
        }
        double acc = 0.0;
        for (int o = 0; o < n + fade / 2; ++o)
        {
            if (o < n) acc += eroded[(size_t) o];
            if (o - fade >= 0) acc -= eroded[(size_t) (o - fade)];
            const int centre = o - fade / 2;
            if (centre >= 0 && centre < n) keep[(size_t) centre] = (float) (acc / fade);
        }
    }

    // Syllable attacks are never stretched: a phase vocoder smears an attack (it starts up
    // to ~30 ms early and soft). So around every syllable start of the double, the original
    // audio is played at its own speed, pinned so the syllable start lands exactly where the
    // map puts it; the stretch takes over again 40 ms after it (12 ms cross-fades).
    std::vector<float> attackW ((size_t) n, 0.0f);
    std::vector<double> attackPos ((size_t) n, 0.0);
    {
        const int h = hopFor (sr);
        const auto rises = findRises (stepLoudnessDb (dub, dubLength, h));
        const int pre = (int) std::lround (sr * 0.045), post = (int) std::lround (sr * 0.040);
        const int xf = juce::jmax (8, (int) std::lround (sr * 0.012));
        for (const auto& r : rises)
        {
            const double d = r.step * h;
            const double oOn = outputAt (map, hop, d);
            const int a = (int) std::floor (oOn) - pre - xf, b = (int) std::ceil (oOn) + post + xf;
            for (int o = juce::jmax (0, a); o < juce::jmin (n, b); ++o)
            {
                float w = 1.0f;
                if (o < a + xf)      w = (float) (o - a) / (float) xf;
                else if (o > b - xf) w = (float) (b - o) / (float) xf;
                w = juce::jlimit (0.0f, 1.0f, w);
                if (w > attackW[(size_t) o]) { attackW[(size_t) o] = w; attackPos[(size_t) o] = d + ((double) o - oOn); }
            }
        }
    }

    signalsmith::stretch::SignalsmithStretch<float> stretch (12345);
    // 60 ms blocks (half the library's default): consonants smear less.
    stretch.configure (1, (int) std::lround (sr * 0.06), (int) std::lround (sr * 0.015));
    // Input is fed this far ahead of where the stretcher should be centred. (Measured: feeding
    // only inputLatency() ahead came out one inputLatency() late.)
    // Timing (measured with tone bursts): the sound coming out at output time o was taken
    // from input position fed - inputLatency - speed * outputLatency, where 'fed' is how
    // much input had been given when o came out (outputLatency samples later) and 'speed'
    // is how fast the map runs there. So the input is fed up to
    // map(o) + inputLatency + speed * outputLatency. (A fixed 2 * inputLatency was exact
    // only at speed 1: about 3 ms off when stretching 10 %.)
    const int inLat = stretch.inputLatency(), outLat = stretch.outputLatency();
    auto feedTarget = [&] (double o)
    {
        const double span = juce::jmax (1, outLat);
        const double speed = (mapAt (map, hop, o + span) - mapAt (map, hop, o - span)) / (2.0 * span);
        return mapAt (map, hop, o) + inLat + juce::jlimit (0.25, 4.0, speed) * outLat;
    };
    const int block = 256;

    // Processing time of stretcher output sample k is k - outLat (output comes out late);
    // at processing time t the stretcher must be centred on the dub at map(t), so it is
    // fed input up to map(t) + inLat.
    std::vector<float> inBuf, outBuf ((size_t) block);
    long long fed = (long long) std::llround (feedTarget ((double) -outLat));
    {
        const int len = stretch.seekLength();
        inBuf.resize ((size_t) len);
        for (int k = 0; k < len; ++k) inBuf[(size_t) k] = at (fed - len + k);
        float* ins[] = { inBuf.data() };
        stretch.seek (ins, len, 1.0);
    }

    for (long long k0 = 0; k0 < (long long) n + outLat; k0 += block)
    {
        if (((k0 / block) & 255) == 0 && cancelled (cancel)) return {};
        const long long want = (long long) std::llround (feedTarget ((double) (k0 - outLat + block)));
        const int len = (int) juce::jmax (0LL, want - fed);
        inBuf.resize ((size_t) juce::jmax (1, len));
        for (int k = 0; k < len; ++k) inBuf[(size_t) k] = at (fed + k);
        fed += len;
        float* ins[] = { inBuf.data() };
        float* outs[] = { outBuf.data() };
        stretch.process (ins, len, outs, block);
        for (int k = 0; k < block; ++k)
        {
            const long long o = k0 + k - outLat;
            if (o >= 0 && o < n) out[(size_t) o] = outBuf[(size_t) k];
        }
    }

    for (int o = 0; o < n; ++o)
    {
        const float w = keep[(size_t) o];
        if (w <= 0.0f) continue;
        const double pos = mapAt (map, hop, (double) o);
        const auto i = (long long) std::floor (pos);
        const float mu = (float) (pos - (double) i);
        const float copy = at (i) + mu * (at (i + 1) - at (i));
        out[(size_t) o] = w * copy + (1.0f - w) * out[(size_t) o];
    }
    for (int o = 0; o < n; ++o)
    {
        const float w = attackW[(size_t) o] * (1.0f - keep[(size_t) o]);   // where it is already a plain copy, nothing to do
        if (w <= 0.0f) continue;
        const double pos = attackPos[(size_t) o];
        const auto i = (long long) std::floor (pos);
        const float mu = (float) (pos - (double) i);
        const float copy = at (i) + mu * (at (i + 1) - at (i));
        out[(size_t) o] = w * copy + (1.0f - w) * out[(size_t) o];
    }
    return out;
}

std::vector<float> renderWsola (const float* dub, int dubLength, const std::vector<double>& map,
                           int hop, int outputLength, double sr, const CancelFlag* cancel)
{
    std::vector<float> out ((size_t) juce::jmax (0, outputLength), 0.0f);
    if (outputLength <= 0 || dubLength <= 0) return out;

    // WSOLA: 30 ms grains overlapping by half. Each grain is taken where the time map says,
    // nudged by up to 6 ms so its waveform continues the previous grain smoothly.
    int len = (int) std::lround (sr * 0.03);
    len += len & 1;
    const int synHop = len / 2;
    const int tol = juce::jmax (4, (int) std::lround (sr * 0.006));

    std::vector<float> window ((size_t) len);
    for (int n = 0; n < len; ++n)
        window[(size_t) n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) len);

    auto at = [dub, dubLength] (long long k) { return (k >= 0 && k < dubLength) ? dub[k] : 0.0f; };

    // How well the grain starting at 'cand' continues the natural continuation 'target'
    // (normalised, so a louder spot doesn't win just for being loud; a tiny preference for
    // staying where the time map says keeps grains from hopping between pitch periods).
    auto similarity = [&] (long long cand, long long target, int step, long long nominal)
    {
        float s = 0.0f, e = 1.0e-9f;
        for (int k = 0; k < synHop; k += step)
        {
            const float c = at (cand + k);
            s += c * at (target + k);
            e += c * c;
        }
        return s / std::sqrt (e) * (1.0f - 0.25f * (float) std::abs (cand - nominal) / (float) tol);
    };

    long long prevStart = 0;
    bool first = true;

    for (long long outStart = -synHop; outStart < outputLength; outStart += synHop)
    {
        if (((outStart / synHop) & 255) == 0 && cancelled (cancel)) return {};

        const double centre = mapAt (map, hop, (double) (outStart + synHop));
        const long long nominal = (long long) std::llround (centre) - synHop;
        long long chosen = nominal;

        if (! first)
        {
            const long long target = prevStart + synHop;
            double energy = 0.0;
            for (int k = 0; k < synHop; k += 4) energy += (double) at (target + k) * at (target + k);

            if (energy < 1.0e-9)
                chosen = nominal; // silence: nothing to match
            else
            {
                // Coarse search on every 4th sample, then refine around the best.
                long long best = nominal;
                float bestScore = -std::numeric_limits<float>::infinity();
                for (int d = -(tol / 4) * 4; d <= tol; d += 4)
                {
                    const float sc = similarity (nominal + d, target, 4, nominal);
                    if (sc > bestScore) { bestScore = sc; best = nominal + d; }
                }
                const long long coarse = best;
                bestScore = -std::numeric_limits<float>::infinity();
                for (int d = -4; d <= 4; ++d)
                {
                    if (std::abs (coarse + d - nominal) > tol) continue;
                    const float sc = similarity (coarse + d, target, 1, nominal);
                    if (sc > bestScore) { bestScore = sc; best = coarse + d; }
                }
                chosen = best;
            }
        }

        for (int k = 0; k < len; ++k)
        {
            const long long o = outStart + k;
            if (o >= 0 && o < outputLength)
                out[(size_t) o] += window[(size_t) k] * at (chosen + k);
        }
        prevStart = chosen;
        first = false;
    }
    return out;
}

std::vector<float> render (const float* dub, int dubLength, const std::vector<double>& map,
                           int hop, int outputLength, double sr, const CancelFlag* cancel, bool smooth)
{
    if (smooth)
        return renderSpectral (dub, dubLength, map, hop, outputLength, sr, cancel);
    return renderWsola (dub, dubLength, map, hop, outputLength, sr, cancel);
}

std::vector<float> align (const float* guide, int guideLength, const float* dub, int dubLength,
                          double sampleRate, const Settings& s)
{
    const auto path = findPath (guide, guideLength, dub, dubLength, sampleRate, s.maxShiftSeconds);
    if (! path.isValid()) return {};
    const auto map = buildTimeMap (path, s);
    return render (dub, dubLength, map, path.hop, guideLength, sampleRate, nullptr, s.smoothStretch);
}
}
