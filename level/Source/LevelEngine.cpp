#include "LevelEngine.h"
#include <algorithm>
#include <cmath>

namespace LevelEngine
{
namespace
{
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        float process (float x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return (float) y;
        }
    };

    // ITU-R BS.1770 "K" weighting (how loud the ear finds each frequency), for any sample rate.
    Biquad kShelf (double fs)
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        Biquad b;
        b.b0 = (Vh + Vb * K / Q + K * K) / a0;
        b.b1 = 2.0 * (K * K - Vh) / a0;
        b.b2 = (Vh - Vb * K / Q + K * K) / a0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / Q + K * K) / a0;
        return b;
    }

    Biquad kHighpass (double fs)
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        Biquad b;
        b.b0 = 1.0; b.b1 = -2.0; b.b2 = 1.0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / Q + K * K) / a0;
        return b;
    }

    Biquad butter (double fs, double fc, bool high)
    {
        const double w = juce::MathConstants<double>::twoPi * juce::jmin (fc, fs * 0.45) / fs;
        const double c = std::cos (w), s = std::sin (w), alpha = s / (2.0 * 0.7071067811865476);
        const double a0 = 1.0 + alpha;
        Biquad b;
        if (high) { b.b0 = (1.0 + c) / 2.0; b.b1 = -(1.0 + c); b.b2 = (1.0 + c) / 2.0; }
        else      { b.b0 = (1.0 - c) / 2.0; b.b1 = 1.0 - c;    b.b2 = (1.0 - c) / 2.0; }
        b.b0 /= a0; b.b1 /= a0; b.b2 /= a0;
        b.a1 = -2.0 * c / a0;
        b.a2 = (1.0 - alpha) / a0;
        return b;
    }

    float toDb (double energy) noexcept { return (float) (10.0 * std::log10 (energy + 1.0e-12)); }

    float percentile (std::vector<float> v, double p)
    {
        if (v.empty()) return -120.0f;
        const auto k = (size_t) juce::jlimit (0.0, (double) v.size() - 1.0, p * (double) (v.size() - 1));
        std::nth_element (v.begin(), v.begin() + (std::ptrdiff_t) k, v.end());
        return v[k];
    }

    bool cancelled (CancelFlag* c) { return c != nullptr && c->load(); }
}

std::uint8_t encodePeak (float linear) noexcept
{
    if (! (linear > 3.2e-5f)) return 0;
    const float db = 20.0f * std::log10 (linear);
    return (std::uint8_t) juce::jlimit (1, 255, 1 + juce::roundToInt ((db + 90.0f) / 90.0f * 254.0f));
}

float decodePeak (std::uint8_t v) noexcept
{
    if (v == 0) return 0.0f;
    return std::pow (10.0f, ((float) (v - 1) / 254.0f * 90.0f - 90.0f) / 20.0f);
}

//==============================================================================
Analysis analyse (const float* x, juce::int64 length, double sr, CancelFlag* cancel)
{
    Analysis a;
    a.sampleRate = sr;
    a.hop = juce::jmax (1, juce::roundToInt (sr * hopSeconds));
    a.length = length;
    const int hop = a.hop;
    const int n = (int) ((length + hop - 1) / hop);
    if (n < 4 || x == nullptr) return {};

    // --- Per frame: loudness (K-weighted energy), brightness (share above 4 kHz), peak.
    std::vector<double> ek ((size_t) n, 0.0), eh ((size_t) n, 0.0), er ((size_t) n, 0.0);
    a.peak.assign ((size_t) n, 0);
    {
        auto shelf = kShelf (sr), rlb = kHighpass (sr);
        auto hp1 = butter (sr, 4000.0, true), hp2 = butter (sr, 4000.0, true);
        auto dc = butter (sr, 60.0, true);
        for (int f = 0; f < n; ++f)
        {
            const juce::int64 s0 = (juce::int64) f * hop, s1 = juce::jmin (length, s0 + hop);
            double k = 0, h = 0, r = 0;
            float pk = 0.0f;
            for (auto i = s0; i < s1; ++i)
            {
                const float v = x[i];
                pk = juce::jmax (pk, std::abs (v));
                const float kw = rlb.process (shelf.process (v));
                const float hi = hp2.process (hp1.process (v));
                const float d = dc.process (v);
                k += (double) kw * kw;
                h += (double) hi * hi;
                r += (double) d * d;
            }
            const double len = (double) juce::jmax ((juce::int64) 1, s1 - s0);
            ek[(size_t) f] = k / len;
            eh[(size_t) f] = h / len;
            er[(size_t) f] = r / len;
            a.peak[(size_t) f] = encodePeak (pk);
            if ((f & 4095) == 0 && cancelled (cancel)) return {};
        }
    }

    // Loudness over ~45 ms around each frame.
    std::vector<float> loud ((size_t) n), bright ((size_t) n);
    {
        constexpr int w = 4;
        for (int f = 0; f < n; ++f)
        {
            double k = 0, h = 0, r = 0;
            int c = 0;
            for (int j = juce::jmax (0, f - w); j <= juce::jmin (n - 1, f + w); ++j)
            {
                k += ek[(size_t) j]; h += eh[(size_t) j]; r += er[(size_t) j]; ++c;
            }
            loud[(size_t) f] = toDb (k / c);
            const int j0 = juce::jmax (0, f - 2), j1 = juce::jmin (n - 1, f + 2);
            double hh = 0, rr = 0;
            for (int j = j0; j <= j1; ++j) { hh += eh[(size_t) j]; rr += er[(size_t) j]; }
            bright[(size_t) f] = rr > 1.0e-14 ? (float) juce::jlimit (0.0, 1.0, hh / rr) : 0.0f;
        }
    }

    // --- Pitched or not: normalised autocorrelation on a ~8 kHz copy, 40 ms around each frame.
    std::vector<float> periodic ((size_t) n, 0.0f);
    {
        const int dec = juce::jmax (1, juce::roundToInt (sr / 8000.0));
        const double r = sr / dec;
        auto lp1 = butter (sr, 1800.0, false), lp2 = butter (sr, 1800.0, false);
        std::vector<float> d ((size_t) (length / dec + 1), 0.0f);
        for (juce::int64 i = 0; i < length; ++i)
        {
            const float v = lp2.process (lp1.process (x[i]));
            if (i % dec == 0) d[(size_t) (i / dec)] = v;
        }
        const int win = juce::roundToInt (0.040 * r);
        const int minLag = juce::jmax (2, (int) std::floor (r / 1000.0));
        const int maxLag = (int) std::ceil (r / 70.0);
        const int dn = (int) d.size();
        const float floorDb = percentile (loud, 0.05);
        for (int f = 0; f < n; ++f)
        {
            if (loud[(size_t) f] < floorDb + 3.0f) continue; // nothing there
            const int centre = (int) (((double) f + 0.5) * hop / dec);
            const int s = centre - win / 2;
            if (s < 0 || s + win + maxLag >= dn) continue;
            const float* p = d.data() + s;
            double e0 = 0;
            for (int i = 0; i < win; ++i) e0 += (double) p[i] * p[i];
            if (e0 < 1.0e-12) continue;
            double eL = 0;
            for (int i = 0; i < win; ++i) eL += (double) p[i + minLag] * p[i + minLag];
            float best = 0.0f;
            for (int lag = minLag; lag <= maxLag; ++lag)
            {
                double c = 0;
                for (int i = 0; i < win; ++i) c += (double) p[i] * p[i + lag];
                if (c > 0 && eL > 1.0e-12)
                    best = juce::jmax (best, (float) (c / std::sqrt (e0 * eL)));
                // slide the energy of the lagged window by one
                eL += (double) p[win + lag] * p[win + lag] - (double) p[lag] * p[lag];
            }
            periodic[(size_t) f] = best;
            if ((f & 1023) == 0 && cancelled (cancel)) return {};
        }
    }

    std::vector<std::uint8_t> isVoiced ((size_t) n, 0);
    for (int f = 0; f < n; ++f)
        isVoiced[(size_t) f] = periodic[(size_t) f] > 0.72f ? 1 : 0;
    // Close one-frame holes and drop one-frame blips.
    for (int f = 1; f + 1 < n; ++f)
    {
        const bool l = isVoiced[(size_t) f - 1], r = isVoiced[(size_t) f + 1];
        if (l && r) isVoiced[(size_t) f] = 1;
        else if (! l && ! r) isVoiced[(size_t) f] = 0;
    }

    // --- Typical level of the voice, and what counts as silence.
    {
        std::vector<float> v;
        for (int f = 0; f < n; ++f) if (isVoiced[(size_t) f]) v.push_back (loud[(size_t) f]);
        if (v.size() < 10)
        {
            // Nothing sung: keep everything as it is.
            a.referenceDb = percentile (loud, 0.9);
            a.envelope.assign ((size_t) n, a.referenceDb);
            a.kind.assign ((size_t) n, silence);
            return a;
        }
        a.referenceDb = percentile (v, 0.5);
    }
    const float floorDb = percentile (loud, 0.05);
    const float silenceDb = juce::jmax (floorDb + 8.0f, a.referenceDb - 45.0f, -80.0f);

    a.kind.assign ((size_t) n, silence);
    for (int f = 0; f < n; ++f)
    {
        if (loud[(size_t) f] < silenceDb) continue;
        a.kind[(size_t) f] = isVoiced[(size_t) f] ? voiced : unvoiced;
    }

    // --- Syllable loudness: the loudest pitched part within 60 ms, so consonants and the
    //     natural end of each note ride along with their syllable instead of being pumped up.
    a.envelope.assign ((size_t) n, a.referenceDb);
    {
        constexpr int reach = 8;
        std::vector<float> peakEnv ((size_t) n, -200.0f);
        for (int f = 0; f < n; ++f)
        {
            if (a.kind[(size_t) f] == silence) continue;
            float best = -200.0f, any = -200.0f;
            for (int j = juce::jmax (0, f - reach); j <= juce::jmin (n - 1, f + reach); ++j)
            {
                if (a.kind[(size_t) j] == voiced) best = juce::jmax (best, loud[(size_t) j]);
                if (a.kind[(size_t) j] != silence) any = juce::jmax (any, loud[(size_t) j]);
            }
            peakEnv[(size_t) f] = best > -199.0f ? best : any;
        }
        for (int f = 0; f < n; ++f)
        {
            if (a.kind[(size_t) f] == silence) continue;
            double s = 0; int c = 0;
            for (int j = juce::jmax (0, f - 3); j <= juce::jmin (n - 1, f + 3); ++j)
                if (peakEnv[(size_t) j] > -199.0f) { s += peakEnv[(size_t) j]; ++c; }
            a.envelope[(size_t) f] = c > 0 ? (float) (s / c) : loud[(size_t) f];
        }
    }

    // --- Unpitched runs: breath or consonant?
    {
        int f = 0;
        while (f < n)
        {
            if (a.kind[(size_t) f] != unvoiced) { ++f; continue; }
            int e = f;
            while (e < n && a.kind[(size_t) e] == unvoiced) ++e;

            Segment seg;
            seg.start = f;
            seg.end = e;
            const double dur = (e - f) * hopSeconds;
            double sumL = 0, sumH = 0, sumR = 0;
            for (int j = f; j < e; ++j)
            {
                sumL += std::pow (10.0, loud[(size_t) j] / 10.0);
                sumH += eh[(size_t) j];
                sumR += er[(size_t) j];
            }
            const float meanL = toDb (sumL / (e - f));
            const float hf = sumR > 1.0e-14 ? (float) (sumH / sumR) : 0.0f;
            int before = 0, after = 0;
            for (int j = f - 1; j >= 0 && a.kind[(size_t) j] == silence && before < 20; --j) ++before;
            for (int j = e; j < n && a.kind[(size_t) j] == silence && after < 20; ++j) ++after;
            const bool gapBefore = before >= 8 || f == 0;
            const bool gapAfter = after >= 8 || e == n;

            // Breaths: long-ish, quiet next to the singing, not hissy like an "s", and next
            // to a pause (you breathe before a phrase or between phrases).
            seg.breath = dur >= 0.10 && hf < 0.55f && meanL < a.referenceDb - 8.0f
                         && (gapBefore || (gapAfter && dur >= 0.18) || dur >= 0.30);
            a.segments.push_back (seg);
            f = e;
        }
    }
    juce::ignoreUnused (bright);
    return a;
}

std::vector<std::uint8_t> Analysis::breathMask() const
{
    std::vector<std::uint8_t> m (kind.size(), 0);
    for (const auto& s : segments)
        if (s.breath)
            for (int f = juce::jmax (0, s.start); f < juce::jmin ((int) m.size(), s.end); ++f) m[(size_t) f] = 1;
    return m;
}

int Analysis::segmentAtFrame (int frame) const
{
    for (int i = 0; i < (int) segments.size(); ++i)
        if (frame >= segments[(size_t) i].start && frame < segments[(size_t) i].end) return i;
    return -1;
}

//==============================================================================
std::vector<float> computeCurve (const Analysis& a, const Settings& s)
{
    if (! a.isValid()) return {};
    const int n = a.numFrames();
    std::vector<double> t ((size_t) n, 0.0), w ((size_t) n, 0.0);
    std::vector<int> segOf ((size_t) n, -1);
    for (int i = 0; i < (int) a.segments.size(); ++i)
        if (a.segments[(size_t) i].breath)
            for (int f = juce::jmax (0, a.segments[(size_t) i].start); f < juce::jmin (n, a.segments[(size_t) i].end); ++f)
                segOf[(size_t) f] = i;

    const double breathBase = s.breathDb <= -60.0f ? -80.0 : (double) s.breathDb;
    const float amount = juce::jlimit (0.0f, 1.0f, s.amount);
    for (int f = 0; f < n; ++f)
    {
        if (segOf[(size_t) f] >= 0)
        {
            const auto off = (double) a.segments[(size_t) segOf[(size_t) f]].offsetDb;
            t[(size_t) f] = breathBase <= -80.0 ? -80.0 : juce::jmax (-80.0, breathBase + off);
            w[(size_t) f] = 1.0;
            continue;
        }
        const auto k = a.kind[(size_t) f];
        if (k == silence)
        {
            t[(size_t) f] = 0.0;      // pauses stay as recorded (no noise pumped up)
            w[(size_t) f] = 0.02;     // ...but the curve may glide through short ones
            continue;
        }
        const float wanted = amount * (a.referenceDb - a.envelope[(size_t) f]);
        t[(size_t) f] = (double) (juce::jlimit (-s.maxCutDb, s.maxBoostDb, wanted) + s.levelDb);
        w[(size_t) f] = k == voiced ? 1.0 : 0.3; // consonants mostly follow their syllable
    }

    // Smooth curve: minimise sum w (g - t)^2 + lambda (g[i+1] - g[i])^2 (a tridiagonal system).
    const double hopMs = hopSeconds * 1000.0;
    const double lamVoice = std::pow (juce::jmax (1.0, (double) s.smoothMs / hopMs), 2.0);
    const double lamGap = 4.0;
    std::vector<double> lam ((size_t) juce::jmax (0, n - 1));
    for (int f = 0; f + 1 < n; ++f)
        lam[(size_t) f] = (a.kind[(size_t) f] == silence || a.kind[(size_t) f + 1] == silence) && segOf[(size_t) f] < 0
                          && segOf[(size_t) f + 1] < 0 ? lamGap : lamVoice;

    std::vector<double> diag ((size_t) n), upper ((size_t) n, 0.0), rhs ((size_t) n);
    for (int f = 0; f < n; ++f)
    {
        const double l0 = f > 0 ? lam[(size_t) f - 1] : 0.0, l1 = f + 1 < n ? lam[(size_t) f] : 0.0;
        diag[(size_t) f] = w[(size_t) f] + l0 + l1 + 1.0e-9;
        rhs[(size_t) f] = w[(size_t) f] * t[(size_t) f];
        if (f + 1 < n) upper[(size_t) f] = -l1;
    }
    // Thomas algorithm.
    std::vector<double> c ((size_t) n), d ((size_t) n);
    c[0] = upper[0] / diag[0];
    d[0] = rhs[0] / diag[0];
    for (int f = 1; f < n; ++f)
    {
        const double lower = upper[(size_t) f - 1];
        const double m = diag[(size_t) f] - lower * c[(size_t) f - 1];
        c[(size_t) f] = f + 1 < n ? upper[(size_t) f] / m : 0.0;
        d[(size_t) f] = (rhs[(size_t) f] - lower * d[(size_t) f - 1]) / m;
    }
    std::vector<float> g ((size_t) n);
    double next = d[(size_t) n - 1];
    g[(size_t) n - 1] = (float) next;
    for (int f = n - 2; f >= 0; --f)
    {
        next = d[(size_t) f] - c[(size_t) f] * next;
        g[(size_t) f] = (float) next;
    }
    for (auto& v : g)
    {
        v = juce::jlimit (-80.0f, s.maxBoostDb + 12.0f, v);
        if (std::abs (v) < 1.0e-4f) v = 0.0f; // untouched means untouched
    }
    return g;
}

//==============================================================================
juce::MemoryBlock Analysis::toMemory() const
{
    juce::MemoryOutputStream o;
    o.writeInt (0x504d4c31); // "PML1"
    o.writeDouble (sampleRate);
    o.writeInt (hop);
    o.writeInt64 (length);
    o.writeFloat (referenceDb);
    o.writeInt ((int) envelope.size());
    for (auto v : envelope) o.writeShort ((short) juce::jlimit (-32000, 32000, juce::roundToInt (v * 100.0f)));
    o.write (kind.data(), kind.size());
    o.write (peak.data(), peak.size());
    o.writeInt ((int) segments.size());
    for (const auto& s : segments)
    {
        o.writeInt (s.start);
        o.writeInt (s.end);
        o.writeByte ((char) ((s.breath ? 1 : 0) | (s.manual ? 2 : 0)));
        o.writeFloat (s.offsetDb);
    }
    return o.getMemoryBlock();
}

Analysis Analysis::fromMemory (const juce::MemoryBlock& m)
{
    juce::MemoryInputStream in (m, false);
    Analysis a;
    if (m.getSize() < 32 || in.readInt() != 0x504d4c31) return {};
    a.sampleRate = in.readDouble();
    a.hop = in.readInt();
    a.length = in.readInt64();
    a.referenceDb = in.readFloat();
    const int n = in.readInt();
    if (n <= 0 || n > 50'000'000 || a.hop <= 0) return {};
    a.envelope.resize ((size_t) n);
    for (auto& v : a.envelope) v = (float) in.readShort() / 100.0f;
    a.kind.resize ((size_t) n);
    a.peak.resize ((size_t) n);
    if (in.read (a.kind.data(), n) != n || in.read (a.peak.data(), n) != n) return {};
    const int ns = in.readInt();
    if (ns < 0 || ns > n) return {};
    for (int i = 0; i < ns; ++i)
    {
        Segment s;
        s.start = in.readInt();
        s.end = in.readInt();
        const auto flags = in.readByte();
        s.breath = (flags & 1) != 0;
        s.manual = (flags & 2) != 0;
        s.offsetDb = in.readFloat();
        a.segments.push_back (s);
    }
    return a;
}
}
