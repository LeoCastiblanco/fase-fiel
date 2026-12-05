#include "AlignEngine.h"

#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <limits>
#include <algorithm>

namespace AlignEngine
{
namespace
{
    constexpr int numBands = 28;
    constexpr int featureDims = numBands * 2; // band levels + their rise (onsets)

    bool cancelled (const CancelFlag* c) noexcept { return c != nullptr && c->load(); }

    /** Band levels (dB) every 'hop' samples, then onset strength and normalisation. */
    std::vector<float> computeFeatures (const float* x, int length, double sr, int hop, int& numFrames,
                                        std::vector<float>& loudness, const CancelFlag* cancel)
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

        // Everything 55 dB below the loudest moment counts as silence (breaths and noise floor).
        const float floorDb = maxDb - 55.0f;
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

Path findPath (const float* guide, int guideLength, const float* dub, int dubLength,
               double sampleRate, double maxShiftSeconds, const CancelFlag* cancel)
{
    Path path;
    if (guideLength <= 0 || dubLength <= 0 || sampleRate <= 0.0)
        return path;

    const int hop = hopFor (sampleRate);
    int n = 0, m = 0;
    std::vector<float> lg, ld;
    const auto fg = computeFeatures (guide, guideLength, sampleRate, hop, n, lg, cancel);
    const auto fd = computeFeatures (dub, dubLength, sampleRate, hop, m, ld, cancel);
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
    path.dubStepForGuideStep.resize ((size_t) n);
    for (int k = 0; k < n; ++k)
        path.dubStepForGuideStep[(size_t) k] = count[(size_t) k] > 0 ? (float) (sum[(size_t) k] / count[(size_t) k]) : (float) k;
    return path;
}

std::vector<double> buildTimeMap (const Path& path, const Settings& s)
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

    // FUERZA, then keep time moving forward (never backwards, never more than 4x faster).
    const double strength = juce::jlimit (0.0f, 1.0f, s.strength);
    for (int i = 0; i < n; ++i)
    {
        double v = i + strength * a[(size_t) i];
        if (i > 0) v = juce::jlimit (map[(size_t) i - 1] + 0.25, map[(size_t) i - 1] + 4.0, v);
        map[(size_t) i] = v;
    }

    for (auto& v : map) v *= path.hop; // steps -> samples
    return map;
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

std::vector<float> render (const float* dub, int dubLength, const std::vector<double>& map,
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

std::vector<float> align (const float* guide, int guideLength, const float* dub, int dubLength,
                          double sampleRate, const Settings& s)
{
    const auto path = findPath (guide, guideLength, dub, dubLength, sampleRate, s.maxShiftSeconds);
    if (! path.isValid()) return {};
    const auto map = buildTimeMap (path, s);
    return render (dub, dubLength, map, path.hop, guideLength, sampleRate);
}
}
