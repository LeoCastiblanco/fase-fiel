#include "LevelEngine.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <deque>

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
namespace
{
    struct SpeedShape
    {
        double fallDbPerSec; // how fast the level of a note may fade before the volume follows it
        int average;         // frames averaged on each side (LENTO: by phrase)
        double insideMs;     // how fast the curve may move while a note sounds
        double edgeMs;       // ...and right before a new note / after a pause
    };

    SpeedShape shapeFor (int speed) noexcept
    {
        switch (speed)
        {
            case slow: return { 1.0, 40, 90.0, 30.0 };  // by phrase: gentle, keeps more of your dynamics
            case fast: return { 5.0, 1, 12.0, 5.0 };   // note by note, as even as possible
            default:   return { 2.0, 4, 40.0, 12.0 };    // AUTO: each note keeps its own decay, moves between notes
        }
    }

    constexpr float onsetRiseDb = 3.0f;
    constexpr int onsetLookback = 8;   // frames (40 ms)
    constexpr int onsetMinGap = 10;    // frames (50 ms) between two new notes
    constexpr int peakSpan = 12;       // frames (60 ms): a note's level = its loudest moment after the attack
    constexpr int preRoll = 4;         // frames (20 ms): the volume is ready just before the attack
}

std::vector<std::uint8_t> findOnsets (const Analysis& a)
{
    if (a.onset.size() == a.kind.size()) return a.onset;
    // (an analysis without onsets: guess them from rises in loudness)
    const int n = (int) a.kind.size();
    std::vector<std::uint8_t> on ((size_t) n, 0);
    if (a.loud.size() != (size_t) n) return on;
    int last = -100000;
    for (int f = 0; f < n; ++f)
    {
        if (a.kind[(size_t) f] == silence) continue;
        float lo = a.loud[(size_t) f];
        for (int j = juce::jmax (0, f - onsetLookback); j < f; ++j) lo = juce::jmin (lo, a.loud[(size_t) j]);
        const bool first = f == 0 || a.kind[(size_t) f - 1] == silence;
        if ((first || a.loud[(size_t) f] - lo >= onsetRiseDb) && f - last >= onsetMinGap) { on[(size_t) f] = 1; last = f; }
    }
    return on;
}

/** The level of the note playing at each frame. A new note sets it to that note's loudest
    moment; while the note rings out its level may only fade slowly, so the natural decay of a
    piano, a guitar or a cymbal-like tail is kept instead of being pumped back up. If the
    sound grows (a trumpet crescendo, a bow pushing) the level follows it up at once. */
std::vector<float> syllableEnvelope (const Analysis& a, int speed)
{
    const int n = (int) a.kind.size();
    std::vector<float> env ((size_t) n, a.referenceDb);
    if (a.loud.size() != (size_t) n || n == 0) return env;
    const auto& loud = a.loud;
    const auto shape = shapeFor (speed);
    const auto on = findOnsets (a);
    const float fall = (float) (shape.fallDbPerSec * hopSeconds);

    std::vector<float> e ((size_t) n, -200.0f);
    float cur = -200.0f;
    for (int f = 0; f < n; ++f)
    {
        if (a.kind[(size_t) f] == silence) { cur = juce::jmax (-200.0f, cur - fall); continue; }
        if (on[(size_t) f])
        {
            float pk = loud[(size_t) f];
            for (int j = f; j <= juce::jmin (n - 1, f + peakSpan) && (j == f || ! on[(size_t) j]); ++j)
                if (a.kind[(size_t) j] != silence) pk = juce::jmax (pk, loud[(size_t) j]);
            // A soft note played while a loud one still rings: what it adds is its own level.
            const int pre = f - preRoll - 1;
            // (Only when the sound really grew: a beating chord is not a new, softer note.)
            if (pre >= 0 && a.kind[(size_t) pre] != silence && pk - loud[(size_t) pre] >= 1.0f)
            {
                const double pkE = std::pow (10.0, pk / 10.0), preE = std::pow (10.0, loud[(size_t) pre] / 10.0);
                pk = (float) (10.0 * std::log10 (juce::jmax (pkE - preE, pkE * 0.2)));
            }
            cur = pk;
            // the volume for this note is in place a moment before its attack
            for (int j = juce::jmax (0, f - preRoll); j < f; ++j)
                if (a.kind[(size_t) j] != silence) e[(size_t) j] = pk;
        }
        else
        {
            cur = juce::jmax (loud[(size_t) f], cur - fall);
        }
        e[(size_t) f] = cur;
    }
    for (int f = 0; f < n; ++f)
    {
        if (a.kind[(size_t) f] == silence) continue;
        double sum = 0; int c = 0;
        for (int j = juce::jmax (0, f - shape.average); j <= juce::jmin (n - 1, f + shape.average); ++j)
            if (a.kind[(size_t) j] != silence && e[(size_t) j] > -199.0f) { sum += e[(size_t) j]; ++c; }
        env[(size_t) f] = c > 0 ? (float) (sum / c) : loud[(size_t) f];
    }
    return env;
}

bool isSibilantFrame (const Analysis&, int) noexcept { return false; }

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

    // --- Per frame: loudness (K-weighted energy, as the ear hears it) and peak.
    std::vector<double> ek ((size_t) n, 0.0);
    a.peak.assign ((size_t) n, 0);
    {
        auto shelf = kShelf (sr), rlb = kHighpass (sr);
        for (int f = 0; f < n; ++f)
        {
            const juce::int64 s0 = (juce::int64) f * hop, s1 = juce::jmin (length, s0 + hop);
            double k = 0;
            float pk = 0.0f;
            for (auto i = s0; i < s1; ++i)
            {
                const float v = x[i];
                pk = juce::jmax (pk, std::abs (v));
                const float kw = rlb.process (shelf.process (v));
                k += (double) kw * kw;
            }
            ek[(size_t) f] = k / (double) juce::jmax ((juce::int64) 1, s1 - s0);
            a.peak[(size_t) f] = encodePeak (pk);
            if ((f & 4095) == 0 && cancelled (cancel)) return {};
        }
    }

    // Loudness over ~45 ms around each frame.
    std::vector<float> loud ((size_t) n);
    {
        constexpr int w = 4;
        for (int f = 0; f < n; ++f)
        {
            double k = 0;
            int c = 0;
            for (int j = juce::jmax (0, f - w); j <= juce::jmin (n - 1, f + w); ++j) { k += ek[(size_t) j]; ++c; }
            loud[(size_t) f] = toDb (k / c);
        }
    }

    // --- What is playing and what is a pause. Any instrument works (chords, distortion,
    //     noise-like sounds): only how loud it is matters, never whether it has a pitch.
    const float top = percentile (loud, 0.99);
    if (top < -90.0f)
    {
        a.referenceDb = top;
        a.envelope.assign ((size_t) n, top);
        a.kind.assign ((size_t) n, silence);
        a.loud = loud;
        return a;
    }
    float ref = 0.0f;
    {
        std::vector<float> v;
        for (auto l : loud) if (l > top - 40.0f) v.push_back (l);
        ref = percentile (v, 0.5);
    }
    const float floorDb = percentile (loud, 0.05);
    const float silenceDb = juce::jmax (juce::jmin (floorDb + 8.0f, ref - 32.0f), ref - 45.0f, -80.0f);
    a.kind.assign ((size_t) n, silence);
    for (int f = 0; f < n; ++f)
        if (loud[(size_t) f] >= silenceDb) a.kind[(size_t) f] = voiced;
    // Short holes inside a passage (staccato, the space between two strums) are not pauses.
    for (int f = 0; f < n;)
    {
        if (a.kind[(size_t) f] != silence) { ++f; continue; }
        int e = f;
        while (e < n && a.kind[(size_t) e] == silence) ++e;
        if (f > 0 && e < n && e - f <= 4)
            for (int j = f; j < e; ++j) a.kind[(size_t) j] = voiced;
        f = e;
    }

    // --- Where each note starts: new frequencies appearing (spectral flux), so a soft note
    //     played over a loud one that still rings is found too, chords and strums included.
    {
        constexpr int order = 10, size = 1 << order, bins = size / 2;
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) size), buf ((size_t) size * 2);
        for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (size - 1));
        std::vector<float> prev2 ((size_t) bins, 0.0f), prev1 ((size_t) bins, 0.0f), cur ((size_t) bins);
        std::vector<float> flux ((size_t) n, 0.0f);
        // Magnitudes are measured against the loudest moment of the take, so hiss and room
        // noise far below the playing count for (almost) nothing.
        float maxAbs = 0.0f;
        for (juce::int64 i = 0; i < length; ++i) maxAbs = juce::jmax (maxAbs, std::abs (x[i]));
        const float magRef = juce::jmax (1.0e-9f, maxAbs * (float) size * 0.25f * 1.0e-3f);
        for (int f = 0; f < n; ++f)
        {
            const juce::int64 c = (juce::int64) ((f + 0.5) * hop);
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < size; ++i)
            {
                const auto idx = c - size / 2 + i;
                if (idx >= 0 && idx < length) buf[(size_t) i] = x[idx] * win[(size_t) i];
            }
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            double sum = 0;
            for (int b = 1; b < bins; ++b)
            {
                cur[(size_t) b] = std::log1p (buf[(size_t) b] / magRef);
                // compare with 10 ms earlier, against the strongest neighbouring bin (vibrato is not a new note)
                const int lo = juce::jmax (1, b - 2), hi = juce::jmin (bins - 1, b + 2);
                float ref2 = 0.0f;
                for (int k = lo; k <= hi; ++k) ref2 = juce::jmax (ref2, prev2[(size_t) k]);
                const float d = cur[(size_t) b] - ref2;
                if (d > 0.0f) sum += d;
            }
            flux[(size_t) f] = (float) sum;
            std::swap (prev2, prev1);
            std::swap (prev1, cur);
            if ((f & 1023) == 0 && cancelled (cancel)) return {};
        }
        a.onset.assign ((size_t) n, 0);
        std::vector<float> active;
        for (int f = 0; f < n; ++f) if (a.kind[(size_t) f] != silence) active.push_back (flux[(size_t) f]);
        const float scale = juce::jmax (1.0e-6f, percentile (active, 0.99));
        int last = -100000;
        for (int f = 0; f < n; ++f)
        {
            bool sounding = false;
            for (int j = f; j <= juce::jmin (n - 1, f + 6); ++j) sounding = sounding || a.kind[(size_t) j] != silence;
            if (! sounding) continue;
            const float v = flux[(size_t) f] / scale;
            bool peak = true;
            for (int j = juce::jmax (0, f - 3); j <= juce::jmin (n - 1, f + 3) && peak; ++j)
                peak = j == f || flux[(size_t) j] < flux[(size_t) f] || (flux[(size_t) j] == flux[(size_t) f] && j > f);
            if (! peak) continue;
            double mean = 0; int cnt = 0;
            for (int j = juce::jmax (0, f - 30); j <= juce::jmin (n - 1, f + 6); ++j) { mean += flux[(size_t) j]; ++cnt; }
            mean /= (double) juce::jmax (1, cnt) * scale;
            if (v > 0.15f && v > 1.5 * mean + 0.05 && f - last >= onsetMinGap)
            {
                // the attack starts slightly before the peak of the change
                const int at = juce::jmax (0, f - 1);
                a.onset[(size_t) at] = 1;
                last = f;
            }
        }
        // a sound that starts after a pause always starts a note
        for (int f = 0; f < n; ++f)
            if (a.kind[(size_t) f] != silence && (f == 0 || a.kind[(size_t) f - 1] == silence))
            {
                bool near = false;
                for (int j = juce::jmax (0, f - 4); j <= juce::jmin (n - 1, f + 8); ++j) near = near || a.onset[(size_t) j];
                if (! near) a.onset[(size_t) f] = 1;
            }
    }

    a.loud = loud;
    a.bright.assign ((size_t) n, 0);
    a.referenceDb = ref;
    a.envelope = syllableEnvelope (a, autoSpeed);
    // Typical level = the typical note, as AUTO hears it.
    {
        std::vector<float> v;
        for (int f = 0; f < n; ++f) if (a.kind[(size_t) f] != silence) v.push_back (a.envelope[(size_t) f]);
        if (! v.empty()) a.referenceDb = percentile (v, 0.5);
    }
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
        if (! segments[(size_t) i].user && frame >= segments[(size_t) i].start && frame < segments[(size_t) i].end) return i;
    return -1;
}

void phraseAround (const Analysis& a, int frame, int& start, int& end)
{
    const int n = (int) a.kind.size();
    frame = juce::jlimit (0, juce::jmax (0, n - 1), frame);
    int lo = 0, hi = n;
    for (const auto& s : a.segments)
        if (s.user)
        {
            if (s.end <= frame) lo = juce::jmax (lo, s.end);
            if (s.start > frame) hi = juce::jmin (hi, s.start);
        }
    constexpr int pause = 12;
    start = frame;
    for (int quiet = 0; start > lo; --start)
    {
        quiet = a.kind[(size_t) start - 1] == silence ? quiet + 1 : 0;
        if (quiet >= pause) { start += quiet - 1; break; }
    }
    end = frame + 1;
    for (int quiet = 0; end < hi; ++end)
    {
        quiet = a.kind[(size_t) end] == silence ? quiet + 1 : 0;
        if (quiet >= pause) { end -= quiet - 1; break; }
    }
    start = juce::jmax (lo, start);
    end = juce::jlimit (start + 1, hi, end);
}

//==============================================================================
std::vector<float> computeCurve (const Analysis& a, const Settings& s)
{
    if (! a.isValid()) return {};
    const int n = a.numFrames();
    std::vector<double> t ((size_t) n, 0.0), w ((size_t) n, 0.0);
    const float amount = juce::jlimit (0.0f, 1.0f, s.amount);
    const auto env = syllableEnvelope (a, s.speed);
    constexpr float quietGateDb = 28.0f;
    for (int f = 0; f < n; ++f)
    {
        if (a.kind[(size_t) f] == silence)
        {
            t[(size_t) f] = 0.0;      // pauses stay as recorded (no noise pumped up)
            w[(size_t) f] = 0.02;     // ...but the curve may glide through short ones
            continue;
        }
        // Never pump up what is far below the playing (amp hiss, room, string noise).
        if (env[(size_t) f] < a.referenceDb - quietGateDb)
        {
            t[(size_t) f] = 0.0;
            w[(size_t) f] = 1.0;
            continue;
        }
        const float wanted = amount * (a.referenceDb - env[(size_t) f]);
        t[(size_t) f] = (double) (juce::jlimit (-s.maxCutDb, s.maxBoostDb, wanted) + s.levelDb);
        w[(size_t) f] = 1.0;
    }

    // How fast the curve may move: steady while a note sounds, quick right before a new note.
    const auto shape = shapeFor (s.speed);
    const double hopMs = hopSeconds * 1000.0;
    auto lamFor = [hopMs] (double ms) { return std::pow (juce::jmax (1.0, ms / hopMs), 2.0); };
    const double lamInside = lamFor (shape.insideMs), lamEdge = lamFor (shape.edgeMs);
    const double lamGap = 4.0;
    std::vector<std::uint8_t> edge ((size_t) n, 0);
    {
        const auto on = findOnsets (a);
        for (int f = 0; f < n; ++f)
            if (on[(size_t) f])
                for (int j = juce::jmax (0, f - preRoll - 4); j <= juce::jmin (n - 1, f + 1); ++j) edge[(size_t) j] = 1;
    }
    std::vector<double> lam ((size_t) juce::jmax (0, n - 1));
    for (int f = 0; f + 1 < n; ++f)
    {
        const bool gap = a.kind[(size_t) f] == silence || a.kind[(size_t) f + 1] == silence;
        if (gap) lam[(size_t) f] = lamGap;
        else lam[(size_t) f] = edge[(size_t) f] || edge[(size_t) f + 1] ? lamEdge : lamInside;
    }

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
    // Pieces of the voice moved by hand go on top, faded in and out over 20 ms (no clicks).
    {
        std::vector<float> o ((size_t) n, 0.0f);
        bool anyUser = false;
        for (const auto& sg : a.segments)
            if (sg.user && std::abs (sg.offsetDb) > 0.01f)
            {
                anyUser = true;
                for (int f = juce::jmax (0, sg.start); f < juce::jmin (n, sg.end); ++f)
                    o[(size_t) f] += sg.offsetDb;
            }
        if (anyUser)
        {
            std::vector<float> sm ((size_t) n, 0.0f);
            for (int f = 0; f < n; ++f)
            {
                double sum = 0; int c = 0;
                for (int j = juce::jmax (0, f - 2); j <= juce::jmin (n - 1, f + 2); ++j) { sum += o[(size_t) j]; ++c; }
                sm[(size_t) f] = (float) (sum / c);
            }
            for (int f = 0; f < n; ++f)
                if (g[(size_t) f] > -79.9f) g[(size_t) f] += sm[(size_t) f];
        }
    }
    // What was drawn by hand on the white line (Cmd + drag), softened over 15 ms (no clicks).
    // The drawn line is what you get: the softening is done on the drawn result, not on
    // the correction, so a flat line stays exactly flat even where the curve under it moves.
    if (a.handDb.size() == (size_t) n)
    {
        const auto base = g;
        for (int f = 0; f < n; ++f)
        {
            if (base[(size_t) f] <= -79.9f) continue;
            bool drawn = false;
            double sum = 0; int c = 0;
            for (int j = juce::jmax (0, f - 1); j <= juce::jmin (n - 1, f + 1); ++j)
            {
                drawn = drawn || a.handDb[(size_t) j] != 0.0f;
                if (base[(size_t) j] <= -79.9f) continue;
                sum += base[(size_t) j] + a.handDb[(size_t) j];
                ++c;
            }
            if (drawn && c > 0) g[(size_t) f] = (float) (sum / c);
        }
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
    o.writeInt (0x504d4c32); // "PML2" (PML1 + loudness and brightness per frame)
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
        o.writeByte ((char) ((s.breath ? 1 : 0) | (s.manual ? 2 : 0) | (s.user ? 4 : 0)));
        o.writeFloat (s.offsetDb);
    }
    const bool extra = loud.size() == envelope.size() && onset.size() == envelope.size();
    o.writeByte (extra ? 1 : 0);
    if (extra)
    {
        for (auto v : loud) o.writeShort ((short) juce::jlimit (-32000, 32000, juce::roundToInt (v * 100.0f)));
        o.write (onset.data(), onset.size());
    }
    // hand drawing (added later: old saves simply end before this)
    const bool hand = handDb.size() == envelope.size() && ! envelope.empty();
    o.writeByte (hand ? 1 : 0);
    if (hand)
        for (auto v : handDb) o.writeShort ((short) juce::jlimit (-32000, 32000, juce::roundToInt (v * 100.0f)));
    return o.getMemoryBlock();
}

Analysis Analysis::fromMemory (const juce::MemoryBlock& m)
{
    juce::MemoryInputStream in (m, false);
    Analysis a;
    if (m.getSize() < 32) return {};
    const int magic = in.readInt();
    if (magic != 0x504d4c31 && magic != 0x504d4c32) return {};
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
        s.user = (flags & 4) != 0;
        s.offsetDb = in.readFloat();
        a.segments.push_back (s);
    }
    if (magic == 0x504d4c32 && in.readByte() == 1)
    {
        a.loud.resize ((size_t) n);
        for (auto& v : a.loud) v = (float) in.readShort() / 100.0f;
        a.onset.resize ((size_t) n);
        if (in.read (a.onset.data(), n) != n) { a.loud.clear(); a.onset.clear(); }
    }
    if (a.loud.size() != (size_t) n) a.loud = a.envelope; // saved by the first version
    if (! in.isExhausted() && in.readByte() == 1)
    {
        a.handDb.resize ((size_t) n);
        for (auto& v : a.handDb) v = (float) in.readShort() / 100.0f;
    }
    return a;
}
}
