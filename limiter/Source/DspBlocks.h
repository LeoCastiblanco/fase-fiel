// LACH Wall: the small building blocks of the limiter. Plain C++ (no JUCE), so every piece can
// be tested on its own. Everything here is allocation-free once prepared, safe for the audio thread.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace lwall
{
constexpr double pi = 3.14159265358979323846;

inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -150.0f) noexcept
{
    return g > 0.0f ? std::max (floorDb, 20.0f * std::log10 (g)) : floorDb;
}
/** One-pole smoothing coefficient for a time constant in seconds: y += (1 - a) * (x - y). */
inline float poleFor (double seconds, double sampleRate) noexcept
{
    return seconds <= 0.0 ? 0.0f : (float) std::exp (-1.0 / (seconds * sampleRate));
}

//==============================================================================
/** Fixed-length delay line (integer samples). */
class DelayLine
{
public:
    void prepare (int maxDelay) { buf.assign ((size_t) std::max (1, maxDelay + 1), 0.0f); pos = 0; delay = 0; }
    void setDelay (int d) noexcept { delay = std::clamp (d, 0, (int) buf.size() - 1); }
    int getDelay() const noexcept { return delay; }
    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); }
    float process (float x) noexcept
    {
        if (delay == 0) return x;
        const int n = (int) buf.size();
        buf[(size_t) pos] = x;
        int r = pos - delay;
        if (r < 0) r += n;
        pos = pos + 1 == n ? 0 : pos + 1;
        return buf[(size_t) r];
    }

private:
    std::vector<float> buf;
    int pos = 0, delay = 0;
};

//==============================================================================
/** True-peak (inter-sample) detector, like ITU-R BS.1770-4 Annex 2 but finer: the signal is
    upsampled 8x (the standard asks for 4x) with a polyphase Kaiser-windowed sinc FIR and the largest
    absolute value among the original sample and the 7 in-between points is returned.
    More taps per phase = flatter up to Nyquist = reads bright, noisy material (hi-hats, clipped
    tops) more truthfully. Measured against ideal (FFT) reconstruction on full-band white noise,
    the worst case: 16 taps -1.0 dB, 32 taps -0.57 dB, 64 taps -0.40 dB (a BS.1770 4x meter: about -1.2 dB).
    Music sits far closer. The answer describes the signal `latency()` samples ago. */
class TruePeakDetector
{
public:
    static constexpr int factor = 8;

    explicit TruePeakDetector (int taps = 16) { setTaps (taps); }

    void setTaps (int taps)
    {
        tapsPerPhase = std::max (4, taps & ~1);
        const int n = factor * tapsPerPhase;
        const double centre = (n - 1) * 0.5, beta = tapsPerPhase >= 32 ? 10.0 : 7.0;
        auto bessel0 = [] (double x)
        {
            double s = 1.0, t = 1.0;
            for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
            return s;
        };
        std::vector<double> h ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double t = (i - centre) / factor;
            const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (pi * t) / (pi * t);
            const double r = (i - centre) / centre;
            h[(size_t) i] = sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
        }
        // Each phase normalised to unity DC gain, so a steady level reads exactly the same.
        coef.assign ((size_t) n, 0.0f);
        for (int p = 0; p < factor; ++p)
        {
            double sum = 0.0;
            for (int j = 0; j < tapsPerPhase; ++j) sum += h[(size_t) (j * factor + p)];
            for (int j = 0; j < tapsPerPhase; ++j) coef[(size_t) (p * tapsPerPhase + j)] = (float) (h[(size_t) (j * factor + p)] / sum);
        }
        hist.assign ((size_t) tapsPerPhase * 2, 0.0f);
        pos = 0;
    }

    int latency() const noexcept { return tapsPerPhase / 2; }
    void reset() noexcept { std::fill (hist.begin(), hist.end(), 0.0f); pos = 0; }

    /** Push one sample, get the true peak (absolute, linear) around latency() samples ago. */
    float process (float x) noexcept
    {
        // Written twice so the newest samples are always contiguous (no wrap inside the loop).
        hist[(size_t) pos] = x;
        hist[(size_t) (pos + tapsPerPhase)] = x;
        pos = pos + 1 == tapsPerPhase ? 0 : pos + 1;
        const float* w = hist.data() + pos; // w[0] oldest ... w[taps-1] newest
        const int last = tapsPerPhase - 1;
        float peak = std::abs (w[last - latency()]);
        for (int p = 0; p < factor; ++p)
        {
            const float* c = coef.data() + p * tapsPerPhase;
            float acc = 0.0f;
            for (int j = 0; j < tapsPerPhase; ++j) acc += c[j] * w[last - j];
            peak = std::max (peak, std::abs (acc));
        }
        return peak;
    }

private:
    std::vector<float> coef, hist;
    int tapsPerPhase = 16, pos = 0;
};

//==============================================================================
/** Running minimum over the last `window` values (monotonic deque, O(1) per sample). */
class SlidingMin
{
public:
    void prepare (int maxWindow)
    {
        cap = std::max (2, maxWindow + 2);
        idx.assign ((size_t) cap, 0);
        val.assign ((size_t) cap, 0.0f);
        reset();
    }
    void reset() noexcept { head = tail = 0; count = 0; n = 0; }
    void setWindow (int w) noexcept { window = std::clamp (w, 1, cap - 2); }

    float process (float x) noexcept
    {
        // Drop values from the back that can never be the minimum again.
        while (count > 0 && val[(size_t) back()] >= x) { tail = back(); --count; }
        idx[(size_t) tail] = n; val[(size_t) tail] = x;
        tail = (tail + 1) % cap; ++count;
        // Drop values that left the window.
        while (idx[(size_t) head] <= n - window) { head = (head + 1) % cap; --count; }
        ++n;
        return val[(size_t) head];
    }

private:
    int back() const noexcept { return (tail + cap - 1) % cap; }
    std::vector<long long> idx;
    std::vector<float> val;
    int cap = 2, head = 0, tail = 0, count = 0, window = 1;
    long long n = 0;
};

//==============================================================================
/** Moving average over the last `length` values (running sum in double, exact restart on change). */
class Boxcar
{
public:
    void prepare (int maxLength) { buf.assign ((size_t) std::max (1, maxLength), 0.0f); setLength (1); }
    void setLength (int l) noexcept
    {
        l = std::clamp (l, 1, (int) buf.size());
        if (l == length) return;
        length = l;
        // Restart holding the newest value, so a change never jumps.
        std::fill (buf.begin(), buf.end(), last);
        sum = (double) last * length;
        pos = 0;
    }
    void reset (float v) noexcept { last = v; std::fill (buf.begin(), buf.end(), v); sum = (double) v * length; pos = 0; }
    float process (float x) noexcept
    {
        sum += (double) x - buf[(size_t) pos];
        buf[(size_t) pos] = x;
        pos = pos + 1 >= length ? 0 : pos + 1;
        last = x;
        return (float) (sum / length);
    }

private:
    std::vector<float> buf;
    int length = 0, pos = 0;
    double sum = 0.0;
    float last = 0.0f;
};

//==============================================================================
/** Biquad, transposed direct form II (double state: stable for very low frequencies). */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() noexcept { z1 = z2 = 0.0; }
    float process (float xf) noexcept
    {
        const double x = xf, y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

//==============================================================================
/** Loudness meter after ITU-R BS.1770-4 / EBU R128: K-weighting, momentary (400 ms),
    short-term (3 s) and integrated (gated -70 LUFS absolute, -10 LU relative), stereo. */
class LoudnessMeter
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        // K-weighting filter (pre-filter shelf + RLB high-pass) for any sample rate, from the analog
        // prototype used by BS.1770 (same parameters as libebur128).
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (pi * f0 / sr), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }
        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (pi * f0 / sr), a0 = 1.0 + K / Q + K * K;
            rlb.b0 = 1.0; rlb.b1 = -2.0; rlb.b2 = 1.0;
            rlb.a1 = 2.0 * (K * K - 1.0) / a0;
            rlb.a2 = (1.0 - K / Q + K * K) / a0;
        }
        for (int c = 0; c < 2; ++c) { kf[(size_t) c][0] = shelf; kf[(size_t) c][1] = rlb; }
        blockLen = std::max (1, (int) std::lround (sr * 0.1)); // 100 ms sub-blocks
        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : kf) for (auto& f : ch) f.reset();
        blocks.fill (0.0);
        blockCount = 0; acc = 0.0; accN = 0;
        hist.fill (0);
        momentary = shortTerm = integrated = -150.0f;
    }

    void process (float l, float r) noexcept
    {
        const float kl = kf[0][1].process (kf[0][0].process (l));
        const float kr = kf[1][1].process (kf[1][0].process (r));
        acc += (double) kl * kl + (double) kr * kr;
        if (++accN >= blockLen)
        {
            blocks[(size_t) blockCount % blocks.size()] = acc / accN;
            ++blockCount;
            acc = 0.0; accN = 0;
            update();
        }
    }

    float momentary = -150.0f, shortTerm = -150.0f, integrated = -150.0f;

private:
    static float lufs (double meanSquare) noexcept { return meanSquare > 1e-20 ? (float) (-0.691 + 10.0 * std::log10 (meanSquare)) : -150.0f; }
    double meanOf (int nBlocks) const noexcept
    {
        const int n = (int) std::min<long long> (nBlocks, blockCount);
        double s = 0.0;
        for (int i = 1; i <= n; ++i) s += blocks[(size_t) (blockCount - i) % blocks.size()];
        return n > 0 ? s / n : 0.0;
    }
    void update() noexcept
    {
        momentary = lufs (meanOf (4));
        shortTerm = lufs (meanOf (30));
        if (blockCount >= 4 && momentary > -70.0f) // 400 ms gating blocks, 75 % overlap (one every 100 ms)
        {
            const int bin = std::clamp ((int) std::lround ((momentary + 70.0f) * 10.0f), 0, (int) hist.size() - 1);
            ++hist[(size_t) bin];
        }
        // Integrated: mean energy of blocks above -70, then again above (that - 10 LU).
        auto gatedMean = [this] (float gate)
        {
            double e = 0.0; long long n = 0;
            for (size_t b = 0; b < hist.size(); ++b)
            {
                if (hist[b] == 0) continue;
                const float l = -70.0f + (float) b * 0.1f;
                if (l < gate) continue;
                e += hist[b] * std::pow (10.0, (l + 0.691) / 10.0);
                n += hist[b];
            }
            return n > 0 ? e / (double) n : 0.0;
        };
        const double abs = gatedMean (-70.0f);
        integrated = abs > 0.0 ? lufs (gatedMean (lufs (abs) - 10.0f)) : -150.0f;
    }

    double sr = 48000.0;
    Biquad shelf, rlb;
    std::array<std::array<Biquad, 2>, 2> kf {};
    std::array<double, 30> blocks {};
    long long blockCount = 0;
    double acc = 0.0;
    int accN = 0, blockLen = 4800;
    std::array<unsigned, 800> hist {}; // -70 ... +10 LUFS in 0.1 dB steps
};
} // namespace lwall
