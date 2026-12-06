#include "MirrorEngine.h"
#include "world/harvest.h"
#include "world/cheaptrick.h"
#include "world/d4c.h"
#include "world/codec.h"
#include "world/synthesis.h"
#include <thread>
#include <cmath>
#include <algorithm>
#include <numeric>

namespace MirrorEngine
{
namespace
{
    bool cancelled (const CancelFlag* c) noexcept { return c != nullptr && c->load(); }

    /** Small portable random generator (same numbers on every computer for the same seed). */
    struct Rng
    {
        std::uint64_t s;
        explicit Rng (std::uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) { next(); next(); }
        std::uint64_t next() noexcept
        {
            s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
            return s * 0x2545F4914F6CDD1Dull;
        }
        double uniform() noexcept { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }
        double uniform (double a, double b) noexcept { return a + (b - a) * uniform(); }
        double sign() noexcept { return uniform() < 0.5 ? -1.0 : 1.0; }
        double normal() noexcept
        {
            const double u1 = juce::jmax (1.0e-12, uniform()), u2 = uniform();
            return std::sqrt (-2.0 * std::log (u1)) * std::cos (juce::MathConstants<double>::twoPi * u2);
        }
    };

    std::vector<double> gaussianSmooth (const std::vector<double>& x, double sigma)
    {
        if (sigma <= 0.0 || x.empty()) return x;
        const int r = (int) std::ceil (sigma * 3.0);
        std::vector<double> k ((size_t) (2 * r + 1));
        double sum = 0.0;
        for (int i = -r; i <= r; ++i) sum += (k[(size_t) (i + r)] = std::exp (-0.5 * i * i / (sigma * sigma)));
        for (auto& v : k) v /= sum;
        const int n = (int) x.size();
        std::vector<double> y ((size_t) n, 0.0);
        for (int i = 0; i < n; ++i)
        {
            double acc = 0.0;
            for (int j = -r; j <= r; ++j)
                acc += k[(size_t) (j + r)] * x[(size_t) juce::jlimit (0, n - 1, i + j)];
            y[(size_t) i] = acc;
        }
        return y;
    }

    double frameFor (int hop, double sr) { return 1000.0 * hop / sr; }

    struct Note { int start, end; };

    /** Syllables: runs with pitch (voice) or with sound (guitar), split where the loudness dips. */
    std::vector<Note> findNotes (const std::vector<std::uint8_t>& active, const std::vector<float>& loudDb)
    {
        const int n = (int) active.size();
        std::vector<double> l ((size_t) n, -100.0);
        for (int i = 0; i < n && i < (int) loudDb.size(); ++i) l[(size_t) i] = loudDb[(size_t) i];
        const auto sm = gaussianSmooth (l, 3.0);
        std::vector<Note> notes;
        int i = 0;
        while (i < n)
        {
            if (! active[(size_t) i]) { ++i; continue; }
            int j = i;
            while (j < n && active[(size_t) j]) ++j;
            int last = i;
            for (int k = i + 20; k < j - 20; ++k)
            {
                const double v = sm[(size_t) k];
                if (! (v < sm[(size_t) k - 1] && v <= sm[(size_t) k + 1])) continue;
                double before = v, after = v;
                for (int q = juce::jmax (i, k - 15); q < k; ++q) before = juce::jmax (before, sm[(size_t) q]);
                for (int q = k; q < juce::jmin (j, k + 15); ++q) after = juce::jmax (after, sm[(size_t) q]);
                if (before - v > 4.0 && after - v > 4.0 && k - last > 20)
                {
                    notes.push_back ({ last, k });
                    last = k;
                }
            }
            notes.push_back ({ last, j });
            i = j;
        }
        return notes;
    }

    // WSOLA (from LACH Background): plays 'src' following map (source sample per output step).
    std::vector<float> wsola (const float* dub, int dubLength, const std::vector<double>& map,
                              int hop, int outputLength, double sr, const CancelFlag* cancel)
    {
        std::vector<float> out ((size_t) juce::jmax (0, outputLength), 0.0f);
        if (outputLength <= 0 || dubLength <= 0 || map.empty()) return out;
        int len = (int) std::lround (sr * 0.03);
        len += len & 1;
        const int synHop = len / 2;
        const int tol = juce::jmax (4, (int) std::lround (sr * 0.006));
        std::vector<float> window ((size_t) len);
        for (int n = 0; n < len; ++n)
            window[(size_t) n] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) len);
        auto at = [dub, dubLength] (long long k) { return (k >= 0 && k < dubLength) ? dub[k] : 0.0f; };
        auto mapAt = [&] (double t)
        {
            const double pos = t / hop;
            const int last = (int) map.size() - 1;
            if (pos <= 0.0) return map.front() + t;
            if (pos >= last) return map.back() + (t - (double) last * hop);
            const int i = (int) pos;
            const double mu = pos - i;
            return map[(size_t) i] + mu * (map[(size_t) i + 1] - map[(size_t) i]);
        };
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
            const double centre = mapAt ((double) (outStart + synHop));
            const long long nominal = (long long) std::llround (centre) - synHop;
            long long chosen = nominal;
            if (! first)
            {
                const long long target = prevStart + synHop;
                double energy = 0.0;
                for (int k = 0; k < synHop; k += 4) energy += (double) at (target + k) * at (target + k);
                if (energy >= 1.0e-9)
                {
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
                if (o >= 0 && o < outputLength) out[(size_t) o] += window[(size_t) k] * at (chosen + k);
            }
            prevStart = chosen;
            first = false;
        }
        return out;
    }

    int numThreads (int jobs)
    {
        const int hw = (int) std::thread::hardware_concurrency();
        return juce::jlimit (1, juce::jmax (1, jobs), juce::jlimit (1, 8, hw > 1 ? hw - 1 : 1));
    }

    template <typename Fn>
    void parallelFor (int jobs, Fn&& fn)
    {
        std::atomic<int> next { 0 };
        const int nt = numThreads (jobs);
        std::vector<std::thread> threads;
        for (int t = 1; t < nt; ++t)
            threads.emplace_back ([&] { for (int j; (j = next++) < jobs;) fn (j); });
        for (int j; (j = next++) < jobs;) fn (j);
        for (auto& t : threads) t.join();
    }
}

bool Settings::sameAs (const Settings& o) const noexcept
{
    return juce::approximatelyEqual (timingMs, o.timingMs) && juce::approximatelyEqual (pitchCents, o.pitchCents)
        && juce::approximatelyEqual (vibrato, o.vibrato) && juce::approximatelyEqual (levelDb, o.levelDb)
        && juce::approximatelyEqual (formant, o.formant) && guitar == o.guitar && voices == o.voices && seed == o.seed;
}

//==============================================================================
Model analyse (const float* mono, juce::int64 length, double sr, int hop,
               const std::vector<std::uint8_t>& kind, CancelFlag* cancel, std::atomic<double>* progress)
{
    Model m;
    if (mono == nullptr || length <= hop * 4 || sr <= 0.0 || hop <= 0) return m;
    const int fs = (int) std::lround (sr);
    const double fp = frameFor (hop, sr);
    const int N = (int) (length / hop) + 1;

    CheapTrickOption co;
    InitializeCheapTrickOption (fs, &co);
    co.f0_floor = 71.0;
    co.fft_size = GetFFTSizeForCheapTrick (fs, &co);
    m.sampleRate = sr;
    m.hop = hop;
    m.fftSize = co.fft_size;
    m.spDims = 128;
    m.apDims = GetNumberOfAperiodicities (fs);
    m.frames = N;
    m.f0.assign ((size_t) N, 0.0f);
    m.sp.assign ((size_t) N * (size_t) m.spDims, 0.0f);
    m.ap.assign ((size_t) N * (size_t) m.apDims, 0.0f);
    m.has.assign ((size_t) N, 0);

    // Which frames have sound (with 100 ms around), merged across short gaps.
    std::vector<std::uint8_t> act ((size_t) N, 0);
    for (int f = 0; f < N; ++f)
        if (f < (int) kind.size() && kind[(size_t) f] != LevelEngine::silence)
            for (int q = juce::jmax (0, f - 20); q <= juce::jmin (N - 1, f + 20); ++q) act[(size_t) q] = 1;
    struct Region { int a, b; };
    std::vector<Region> regions;
    for (int f = 0; f < N;)
    {
        if (! act[(size_t) f]) { ++f; continue; }
        int g = f;
        while (g < N && act[(size_t) g]) ++g;
        if (! regions.empty() && f - regions.back().b < 60) regions.back().b = g;
        else regions.push_back ({ f, g });
        f = g;
    }
    // Long stretches in pieces of 8 s so all the threads help (with context around each).
    std::vector<Region> jobs;
    for (const auto& r : regions)
        for (int a = r.a; a < r.b; a += 1600) jobs.push_back ({ a, juce::jmin (r.b, a + 1600) });
    if (jobs.empty()) return m;

    std::atomic<juce::int64> done { 0 };
    juce::int64 total = 0;
    for (const auto& j : jobs) total += j.b - j.a;
    const int pad = 40;

    parallelFor ((int) jobs.size(), [&] (int ji)
    {
        if (cancelled (cancel)) return;
        const auto job = jobs[(size_t) ji];
        const juce::int64 s0 = (juce::int64) juce::jmax (0, job.a - pad) * hop;
        const juce::int64 s1 = juce::jmin (length, (juce::int64) (job.b + pad) * hop + hop);
        const int xl = (int) (s1 - s0);
        if (xl <= hop * 4) return;
        std::vector<double> x ((size_t) xl);
        for (int i = 0; i < xl; ++i) x[(size_t) i] = mono[s0 + i];
        const int nl = GetSamplesForHarvest (fs, xl, fp);
        std::vector<double> t ((size_t) nl), f0 ((size_t) nl);
        HarvestOption ho;
        InitializeHarvestOption (&ho);
        ho.frame_period = fp;
        ho.f0_floor = 70.0;
        ho.f0_ceil = 1000.0;
        Harvest (x.data(), xl, fs, &ho, t.data(), f0.data());
        if (cancelled (cancel)) return;

        const int nb = co.fft_size / 2 + 1;
        std::vector<double> spBuf ((size_t) nl * nb), apBuf ((size_t) nl * nb);
        std::vector<double*> sp ((size_t) nl), ap ((size_t) nl);
        for (int i = 0; i < nl; ++i) { sp[(size_t) i] = spBuf.data() + (size_t) i * nb; ap[(size_t) i] = apBuf.data() + (size_t) i * nb; }
        CheapTrickOption c2 = co;
        CheapTrick (x.data(), xl, fs, t.data(), f0.data(), nl, &c2, sp.data());
        D4COption d4;
        InitializeD4COption (&d4);
        D4C (x.data(), xl, fs, t.data(), f0.data(), nl, co.fft_size, &d4, ap.data());
        if (cancelled (cancel)) return;

        const int first = (int) (s0 / hop);
        const int from = job.a - first, to = juce::jmin (nl, job.b - first);
        if (to <= from) return;
        const int cnt = to - from;
        std::vector<double> cs ((size_t) cnt * m.spDims), ca ((size_t) cnt * m.apDims);
        std::vector<double*> csp ((size_t) cnt), cap ((size_t) cnt);
        for (int i = 0; i < cnt; ++i) { csp[(size_t) i] = cs.data() + (size_t) i * m.spDims; cap[(size_t) i] = ca.data() + (size_t) i * m.apDims; }
        CodeSpectralEnvelope (sp.data() + from, cnt, fs, co.fft_size, m.spDims, csp.data());
        CodeAperiodicity (ap.data() + from, cnt, fs, co.fft_size, cap.data());
        for (int i = 0; i < cnt; ++i)
        {
            const int g = job.a + i;
            if (g < 0 || g >= N) continue;
            m.f0[(size_t) g] = (float) f0[(size_t) (from + i)];
            for (int d = 0; d < m.spDims; ++d) m.sp[(size_t) g * m.spDims + d] = (float) csp[(size_t) i][d];
            for (int d = 0; d < m.apDims; ++d) m.ap[(size_t) g * m.apDims + d] = (float) cap[(size_t) i][d];
            m.has[(size_t) g] = 1;
        }
        done += cnt;
        if (progress != nullptr) progress->store ((double) done.load() / (double) juce::jmax<juce::int64> (1, total));
    });
    if (cancelled (cancel)) return {};
    return m;
}

//==============================================================================
namespace
{
    struct Voice
    {
        std::vector<double> src;   // per output frame: source frame (fractional)
        std::vector<double> logF0; // per source frame: changed pitch (log2 Hz), 0 = none
        std::vector<double> gainDb;// per source frame
        double formant = 1.0;
    };

    /** WORLD resynthesis of one voice, in chunks cut where it is silent. */
    std::vector<float> synthVoice (const Model& m, const Voice& v, const std::vector<std::uint8_t>& srcSilent,
                                   juce::int64 length, const CancelFlag* cancel)
    {
        const int N = (int) v.src.size();
        const int hop = m.hop;
        const int fs = (int) std::lround (m.sampleRate);
        const double fp = frameFor (hop, m.sampleRate);
        const int nb = m.fftSize / 2 + 1;
        std::vector<float> out ((size_t) length, 0.0f);

        auto silentOut = [&] (int n)
        {
            const int s = juce::jlimit (0, m.frames - 1, (int) std::lround (v.src[(size_t) n]));
            return srcSilent[(size_t) s] != 0;
        };
        // Chunk borders: in the middle of silences, every 2..8 s.
        std::vector<int> borders { 0 };
        while (borders.back() < N)
        {
            const int start = borders.back();
            if (start + 1600 >= N) { borders.push_back (N); break; }
            int best = -1, bestRun = 0;
            for (int n = start + 400; n < start + 1600;)
            {
                if (! silentOut (n)) { ++n; continue; }
                int e = n;
                while (e < start + 1600 && silentOut (e)) ++e;
                if (e - n > bestRun) { bestRun = e - n; best = (n + e) / 2; }
                n = e;
            }
            if (best < 0) best = start + 1600;
            borders.push_back (best);
        }

        constexpr int X = 6; // crossfade half-width in frames
        for (size_t c = 0; c + 1 < borders.size(); ++c)
        {
            if (cancelled (cancel)) return {};
            const int c0 = borders[c], c1 = borders[c + 1];
            const int e0 = juce::jmax (0, c0 - X), e1 = juce::jmin (N, c1 + X);
            const int fr = e1 - e0;
            if (fr <= 1) continue;
            // Is there anything to sing in this chunk?
            bool any = false;
            for (int n = e0; n < e1 && ! any; ++n) any = ! silentOut (n);
            if (! any) continue;

            int lo = m.frames, hi = 0;
            for (int n = e0; n < e1; ++n)
            {
                const double s = v.src[(size_t) n];
                lo = juce::jmin (lo, (int) std::floor (s));
                hi = juce::jmax (hi, (int) std::floor (s) + 1);
            }
            lo = juce::jlimit (0, m.frames - 1, lo);
            hi = juce::jlimit (0, m.frames - 1, hi);
            const int dn = hi - lo + 1;

            // Decode the source frames this chunk uses.
            std::vector<double> csBuf ((size_t) dn * m.spDims), caBuf ((size_t) dn * m.apDims);
            std::vector<double*> cs ((size_t) dn), ca ((size_t) dn);
            for (int i = 0; i < dn; ++i)
            {
                cs[(size_t) i] = csBuf.data() + (size_t) i * m.spDims;
                ca[(size_t) i] = caBuf.data() + (size_t) i * m.apDims;
                for (int d = 0; d < m.spDims; ++d) cs[(size_t) i][d] = m.sp[(size_t) (lo + i) * m.spDims + d];
                for (int d = 0; d < m.apDims; ++d) ca[(size_t) i][d] = m.ap[(size_t) (lo + i) * m.apDims + d];
            }
            std::vector<double> dsBuf ((size_t) dn * nb), daBuf ((size_t) dn * nb);
            std::vector<double*> ds ((size_t) dn), da ((size_t) dn);
            for (int i = 0; i < dn; ++i) { ds[(size_t) i] = dsBuf.data() + (size_t) i * nb; da[(size_t) i] = daBuf.data() + (size_t) i * nb; }
            DecodeSpectralEnvelope (cs.data(), dn, fs, m.fftSize, m.spDims, ds.data());
            DecodeAperiodicity (ca.data(), dn, fs, m.fftSize, da.data());
            for (int i = 0; i < dn; ++i)
                if (! m.has[(size_t) (lo + i)])
                    for (int k = 0; k < nb; ++k) { ds[(size_t) i][k] = 1.0e-16; da[(size_t) i][k] = 1.0 - 1.0e-12; }

            std::vector<double> f0 ((size_t) fr, 0.0);
            std::vector<double> spBuf ((size_t) fr * nb), apBuf ((size_t) fr * nb), tmp ((size_t) nb);
            std::vector<double*> sp ((size_t) fr), ap ((size_t) fr);
            const double alpha = v.formant;
            for (int j = 0; j < fr; ++j)
            {
                sp[(size_t) j] = spBuf.data() + (size_t) j * nb;
                ap[(size_t) j] = apBuf.data() + (size_t) j * nb;
                const double s = juce::jlimit (0.0, (double) (m.frames - 1), v.src[(size_t) (e0 + j)]);
                const int i0 = juce::jlimit (lo, hi, (int) std::floor (s));
                const int i1 = juce::jmin (hi, i0 + 1);
                const double w = juce::jlimit (0.0, 1.0, s - i0);
                const double l0 = v.logF0[(size_t) i0], l1 = v.logF0[(size_t) i1];
                const int near = w < 0.5 ? i0 : i1;
                if (v.logF0[(size_t) near] > 0.0)
                    f0[(size_t) j] = std::exp2 ((l0 > 0.0 && l1 > 0.0) ? l0 + w * (l1 - l0) : v.logF0[(size_t) near]);
                const double g = std::pow (10.0, (v.gainDb[(size_t) i0] + w * (v.gainDb[(size_t) i1] - v.gainDb[(size_t) i0])) / 10.0);
                const double* a0 = ds[(size_t) (i0 - lo)]; const double* a1 = ds[(size_t) (i1 - lo)];
                const double* p0 = da[(size_t) (i0 - lo)]; const double* p1 = da[(size_t) (i1 - lo)];
                for (int k = 0; k < nb; ++k)
                {
                    tmp[(size_t) k] = a0[k] + w * (a1[k] - a0[k]);
                    ap[(size_t) j][k] = p0[k] + w * (p1[k] - p0[k]);
                }
                // Formant: stretch the spectral envelope along frequency.
                for (int k = 0; k < nb; ++k)
                {
                    const double q = juce::jlimit (0.0, (double) (nb - 1), k / alpha);
                    const int q0 = (int) q, q1 = juce::jmin (nb - 1, q0 + 1);
                    const double qa = q - q0;
                    sp[(size_t) j][k] = juce::jmax (1.0e-16, (tmp[(size_t) q0] + qa * (tmp[(size_t) q1] - tmp[(size_t) q0])) * g);
                }
            }
            const int yl = fr * hop;
            std::vector<double> y ((size_t) yl, 0.0);
            Synthesis (f0.data(), fr, sp.data(), ap.data(), m.fftSize, fp, fs, yl, y.data());

            // Into place, with crossfades around the borders (none at the start/end of the take).
            const juce::int64 base = (juce::int64) e0 * hop;
            const double rampL0 = (double) (c0 - X) * hop, rampL1 = (double) (c0 + X) * hop;
            const double rampR0 = (double) (c1 - X) * hop, rampR1 = (double) (c1 + X) * hop;
            for (int i = 0; i < yl; ++i)
            {
                const juce::int64 o = base + i;
                if (o < 0 || o >= length) continue;
                double wgt = 1.0;
                if (c0 > 0 && o < rampL1) wgt *= juce::jlimit (0.0, 1.0, (o - rampL0) / (rampL1 - rampL0));
                if (c1 < N && o >= rampR0) wgt *= juce::jlimit (0.0, 1.0, (rampR1 - o) / (rampR1 - rampR0));
                out[(size_t) o] += (float) (y[(size_t) i] * wgt);
            }
        }
        return out;
    }
}

Result render (const float* mono, juce::int64 length, const Model& model,
               const LevelEngine::Analysis& analysis, const Settings& s,
               CancelFlag* cancel, std::atomic<double>* progress)
{
    Result r;
    const bool guitar = s.guitar;
    if (length <= 0 || mono == nullptr) return r;
    if (! guitar && ! model.isValid()) return r;
    const int hop = guitar ? analysis.hop : model.hop;
    if (hop <= 0) return r;
    const int N = guitar ? (int) (length / hop) + 1 : model.frames;
    const double fp = 1000.0 * hop / (guitar ? analysis.sampleRate : model.sampleRate);

    // What sounds where (source frames).
    std::vector<std::uint8_t> voiced ((size_t) N, 0), active ((size_t) N, 0), silent ((size_t) N, 1);
    for (int f = 0; f < N; ++f)
    {
        const bool snd = f < (int) analysis.kind.size() && analysis.kind[(size_t) f] != LevelEngine::silence;
        silent[(size_t) f] = (snd || (! guitar && model.f0[(size_t) f] > 0.0f)) ? 0 : 1;
        if (! guitar && ! model.has[(size_t) f]) silent[(size_t) f] = 1;
        voiced[(size_t) f] = guitar ? (snd ? 1 : 0) : (model.f0[(size_t) f] > 0.0f ? 1 : 0);
        active[(size_t) f] = voiced[(size_t) f];
    }
    const auto notes = findNotes (active, analysis.loud);

    const int voices = s.voices >= 4 ? 4 : (s.voices <= 1 ? 1 : 2);
    const int pairs = voices == 4 ? 2 : 1;
    const double T = juce::jlimit (0.0, 60.0, (double) s.timingMs);
    const double P = juce::jlimit (0.0, 40.0, (double) s.pitchCents) * (guitar ? 0.5 : 1.0);
    const double V = juce::jlimit (0.0, 0.5, (double) s.vibrato);
    const double L = juce::jlimit (0.0, 6.0, (double) s.levelDb);
    const double F = juce::jlimit (0.0, 0.08, (double) s.formant);

    // One performance plan per pair: both sides follow it, a few ms apart.
    std::vector<Voice> vs ((size_t) voices);
    for (int p = 0; p < pairs; ++p)
    {
        Rng plan ((std::uint64_t) s.seed * 7919u + (std::uint64_t) p * 104729u + 17u);
        std::vector<double> tSide[2] = { std::vector<double> ((size_t) N, 0.0), std::vector<double> ((size_t) N, 0.0) };
        std::vector<double> gShared ((size_t) N, 0.0);
        int prevEnd = 0;
        double prev = 0.0;
        for (const auto& nt : notes)
        {
            double base = plan.uniform (0.5 * T, 1.5 * T) * plan.sign();
            if (std::abs (base - prev) > 2.0 * T) base = -base;
            const double d = plan.uniform (0.3 * T, 0.8 * T) * plan.sign();
            const int mid = (prevEnd + nt.start) / 2;
            for (int f = mid; f < N; ++f) { tSide[0][(size_t) f] = (base + d / 2) / fp; tSide[1][(size_t) f] = (base - d / 2) / fp; }
            const double g = plan.uniform (-L, L);
            for (int f = nt.start; f < nt.end; ++f) gShared[(size_t) f] = g;
            prevEnd = nt.end;
            prev = base;
        }
        for (int side = 0; side < 2 && p * 2 + side < voices; ++side)
        {
            const int vi = p * 2 + side;
            auto& v = vs[(size_t) vi];
            Rng rng ((std::uint64_t) s.seed * 31337u + (std::uint64_t) vi * 7777u + 3u);
            const auto& target = tSide[voices == 1 ? 0 : side];
            // Timing moves fast in the gaps, slowly inside sung notes (so vowels don't stretch).
            auto clampf = [&] (const std::vector<double>& tg, bool reverse)
            {
                std::vector<double> o ((size_t) N, 0.0);
                for (int k = 0; k < N; ++k)
                {
                    const int n = reverse ? N - 1 - k : k;
                    const double lim = voiced[(size_t) n] ? 0.15 : 0.5;
                    if (k == 0) { o[(size_t) n] = tg[(size_t) n]; continue; }
                    const int pn = reverse ? n + 1 : n - 1;
                    o[(size_t) n] = o[(size_t) pn] + juce::jlimit (-lim, lim, tg[(size_t) n] - o[(size_t) pn]);
                }
                return o;
            };
            const auto a = clampf (target, false), b = clampf (target, true);
            std::vector<double> offs ((size_t) N);
            for (int n = 0; n < N; ++n) offs[(size_t) n] = 0.5 * (a[(size_t) n] + b[(size_t) n]);
            offs = gaussianSmooth (offs, 2.0);
            v.src.resize ((size_t) N);
            double mx = 0.0;
            for (int n = 0; n < N; ++n)
            {
                mx = juce::jmax (mx, juce::jlimit (0.0, (double) (N - 1), n - offs[(size_t) n]));
                v.src[(size_t) n] = mx;
            }
            // Level per syllable: the shared plan plus a touch of its own.
            v.gainDb = gShared;
            for (const auto& nt : notes)
            {
                const double own = rng.uniform (-0.2 * L, 0.2 * L);
                for (int f = nt.start; f < nt.end; ++f) v.gainDb[(size_t) f] += own;
            }
            v.gainDb = gaussianSmooth (v.gainDb, 4.0);
            // Formant: one side a little up, the other a little down.
            const double sgn = side == 0 ? 1.0 : -1.0;
            v.formant = 1.0 + (p == 0 ? sgn * F : -sgn * F * 0.5);
            if (voices == 1) v.formant = 1.0 + F;
            // Pitch (voice): per note offset, slow drift, its own vibrato depth and scoop.
            if (! guitar)
            {
                v.logF0.assign ((size_t) N, 0.0);
                for (int f = 0; f < N; ++f)
                    if (model.f0[(size_t) f] > 0.0f) v.logF0[(size_t) f] = std::log2 ((double) model.f0[(size_t) f]);
                for (const auto& nt : notes)
                {
                    const int len = nt.end - nt.start;
                    if (len < 4) continue;
                    std::vector<double> seg (v.logF0.begin() + nt.start, v.logF0.begin() + nt.end);
                    const int w = juce::jmin (len, 40);
                    std::vector<double> slow ((size_t) len);
                    for (int i = 0; i < len; ++i)
                    {
                        double acc = 0.0;
                        for (int q = i - w / 2; q < i - w / 2 + w; ++q) acc += seg[(size_t) juce::jlimit (0, len - 1, q)];
                        slow[(size_t) i] = acc / w;
                    }
                    const double scale = P / 9.0;
                    std::vector<double> cents ((size_t) len);
                    double walk = 0.0;
                    const double off = rng.normal() * P;
                    for (int i = 0; i < len; ++i) { walk += rng.normal() * 0.6 * scale; cents[(size_t) i] = off + walk; }
                    const double drift = cents.back() - cents.front();
                    for (int i = 0; i < len; ++i) cents[(size_t) i] -= drift * 0.5 * i / juce::jmax (1, len - 1);
                    const int sl = juce::jmin (len, (int) rng.uniform (8.0, 20.0));
                    const double scoopAmt = rng.uniform (-25.0, 10.0) * scale;
                    const double vib = rng.uniform (1.0 - 1.6 * V, 1.0 + V);
                    for (int i = 0; i < len; ++i)
                    {
                        if (seg[(size_t) i] <= 0.0) continue;
                        double c = cents[(size_t) i];
                        if (i < sl) { const double q = 1.0 - (double) i / sl; c += scoopAmt * q * q; }
                        v.logF0[(size_t) (nt.start + i)] = slow[(size_t) i] + (seg[(size_t) i] - slow[(size_t) i]) * vib + c / 1200.0;
                    }
                }
            }
        }
    }
    if (cancelled (cancel)) return r;

    // Render every voice (in parallel).
    std::vector<std::vector<float>> outs ((size_t) voices);
    std::atomic<int> finished { 0 };
    parallelFor (voices, [&] (int vi)
    {
        const auto& v = vs[(size_t) vi];
        if (guitar)
        {
            std::vector<double> map ((size_t) N);
            for (int n = 0; n < N; ++n) map[(size_t) n] = v.src[(size_t) n] * hop;
            auto y = wsola (mono, (int) length, map, hop, (int) length, analysis.sampleRate, cancel);
            if (y.empty()) return;
            // Very slow tape-like tuning drift (keeps timing within ~1 ms).
            Rng rng ((std::uint64_t) s.seed * 911u + (std::uint64_t) vi * 13u + 5u);
            const double sr = analysis.sampleRate;
            double fq[2], ph[2], amp[2];
            for (int k = 0; k < 2; ++k)
            {
                fq[k] = rng.uniform (0.35, 1.1);
                ph[k] = rng.uniform (0.0, juce::MathConstants<double>::twoPi);
                amp[k] = (P * 0.5 / 1200.0 * std::log (2.0)) * sr / (juce::MathConstants<double>::twoPi * fq[k]);
            }
            std::vector<float> z ((size_t) length, 0.0f);
            for (juce::int64 i = 0; i < length; ++i)
            {
                const double t = (double) i / sr;
                double d = 0.0;
                for (int k = 0; k < 2; ++k) d += amp[k] * std::sin (juce::MathConstants<double>::twoPi * fq[k] * t + ph[k]);
                const double pos = (double) i + d;
                const auto i0 = (juce::int64) std::floor (pos);
                const float w = (float) (pos - (double) i0);
                const float a = (i0 >= 0 && i0 < length) ? y[(size_t) i0] : 0.0f;
                const float b = (i0 + 1 >= 0 && i0 + 1 < length) ? y[(size_t) i0 + 1] : 0.0f;
                const double src = juce::jlimit (0.0, (double) (N - 1), v.src[(size_t) juce::jlimit<juce::int64> (0, N - 1, i / hop)]);
                const int si = (int) src;
                const double gdb = v.gainDb[(size_t) si];
                z[(size_t) i] = (a + w * (b - a)) * (float) std::pow (10.0, gdb / 20.0);
            }
            outs[(size_t) vi] = std::move (z);
        }
        else
            outs[(size_t) vi] = synthVoice (model, v, silent, length, cancel);
        if (progress != nullptr) progress->store ((double) ++finished / voices);
    });
    if (cancelled (cancel)) return r;
    for (auto& o : outs) if (o.size() != (size_t) length) return r;

    // Sides.
    r.hop = hop;
    r.left.assign ((size_t) length, 0.0f);
    r.right.assign ((size_t) length, 0.0f);
    if (voices == 1)
    {
        r.left = outs[0];
        r.right = outs[0];
    }
    else
    {
        const float k = voices == 4 ? 0.7071f : 1.0f;
        for (int vi = 0; vi < voices; ++vi)
        {
            auto& dst = (vi % 2 == 0) ? r.left : r.right;
            for (juce::int64 i = 0; i < length; ++i) dst[(size_t) i] += outs[(size_t) vi][(size_t) i] * k;
        }
        // Same loudness on both sides, moment by moment (~60 ms), so neither side takes over.
        auto env = [&] (const std::vector<float>& x)
        {
            std::vector<float> e ((size_t) length);
            const double a = std::exp (-1.0 / (0.06 * (guitar ? analysis.sampleRate : model.sampleRate)));
            double st = 0.0;
            for (juce::int64 i = 0; i < length; ++i) { st = a * st + (1.0 - a) * (double) x[(size_t) i] * x[(size_t) i]; e[(size_t) i] = (float) st; }
            st = 0.0;
            for (juce::int64 i = length - 1; i >= 0; --i) { st = a * st + (1.0 - a) * (double) e[(size_t) i]; e[(size_t) i] = (float) std::sqrt (st + 1.0e-14); }
            return e;
        };
        const auto el = env (r.left), er = env (r.right);
        for (juce::int64 i = 0; i < length; ++i)
        {
            const float m = std::sqrt (el[(size_t) i] * er[(size_t) i]);
            r.left[(size_t) i]  *= juce::jlimit (0.7f, 1.41f, m / el[(size_t) i]);
            r.right[(size_t) i] *= juce::jlimit (0.7f, 1.41f, m / er[(size_t) i]);
        }
    }
    r.srcLeft.assign (vs[0].src.begin(), vs[0].src.end());
    const auto& vr = vs[voices == 1 ? 0 : 1].src;
    r.srcRight.assign (vr.begin(), vr.end());
    return r;
}
}
