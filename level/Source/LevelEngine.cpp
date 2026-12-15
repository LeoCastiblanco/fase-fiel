#include "LevelEngine.h"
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
namespace
{
    struct SpeedShape
    {
        int reach;        // frames: the loudest pitched part this close sets the syllable level
        int average;      // frames: then averaged over this many on each side
        double insideMs;  // how fast the curve may move in the middle of a note
        double edgeMs;    // ...and between syllables / around consonants
    };

    SpeedShape shapeFor (int speed) noexcept
    {
        switch (speed)
        {
            case slow: return { 14, 5, 60.0, 40.0 };  // by phrase: gentle, keeps more movement
            case fast: return { 2, 1, 8.0, 6.0 };     // word by word, syllable by syllable
            default:   return { 6, 2, 25.0, 8.0 };    // AUTO: holds notes steady, moves between syllables
        }
    }
}

std::vector<float> syllableEnvelope (const Analysis& a, int speed)
{
    const int n = (int) a.kind.size();
    const auto& loud = a.loud.size() == a.kind.size() ? a.loud : a.envelope;
    std::vector<float> env ((size_t) n, a.referenceDb);
    if (loud.size() != (size_t) n) return env;
    const auto shape = shapeFor (speed);

    // The loudest pitched part nearby, so consonants and the natural end of each note ride
    // along with their syllable instead of being pumped up.
    std::vector<float> peakEnv ((size_t) n, -200.0f);
    for (int f = 0; f < n; ++f)
    {
        if (a.kind[(size_t) f] == silence) continue;
        float best = -200.0f, any = -200.0f;
        for (int j = juce::jmax (0, f - shape.reach); j <= juce::jmin (n - 1, f + shape.reach); ++j)
        {
            if (a.kind[(size_t) j] == voiced) best = juce::jmax (best, loud[(size_t) j]);
            if (a.kind[(size_t) j] != silence) any = juce::jmax (any, loud[(size_t) j]);
        }
        peakEnv[(size_t) f] = best > -199.0f ? best : any;
    }
    // The fading end of a note (or its echo) belongs to that note: if singing 15 dB louder is
    // within 150 ms, follow it instead of pumping the tail up.
    {
        std::vector<float> near ((size_t) n, -200.0f);
        std::deque<int> q; // sliding max of voiced loudness over +-30 frames
        constexpr int span = 30;
        auto vl = [&] (int j) { return a.kind[(size_t) j] == voiced ? loud[(size_t) j] : -200.0f; };
        for (int f = 0, j = 0; f < n; ++f)
        {
            for (; j < n && j <= f + span; ++j)
            {
                while (! q.empty() && vl (q.back()) <= vl (j)) q.pop_back();
                q.push_back (j);
            }
            while (! q.empty() && q.front() < f - span) q.pop_front();
            near[(size_t) f] = q.empty() ? -200.0f : vl (q.front());
        }
        // Only short stretches count as a tail; a soft syllable that lasts is sung on purpose.
        for (int f = 0; f < n;)
        {
            auto isTail = [&] (int j) { return a.kind[(size_t) j] != silence && loud[(size_t) j] < near[(size_t) j] - 15.0f; };
            if (! isTail (f)) { ++f; continue; }
            int e = f;
            while (e < n && isTail (e)) ++e;
            // ...and it must end the sound: next to a pause or a noise, not between two sung bits.
            const bool endsSound = (f == 0 || a.kind[(size_t) f - 1] != voiced) || (e == n || a.kind[(size_t) e] != voiced);
            if (e - f <= 24 && endsSound)
                for (int j = f; j < e; ++j) peakEnv[(size_t) j] = juce::jmax (peakEnv[(size_t) j], near[(size_t) j]);
            f = e;
        }
    }
    for (int f = 0; f < n; ++f)
    {
        if (a.kind[(size_t) f] == silence) continue;
        double sum = 0; int c = 0;
        for (int j = juce::jmax (0, f - shape.average); j <= juce::jmin (n - 1, f + shape.average); ++j)
            if (peakEnv[(size_t) j] > -199.0f) { sum += peakEnv[(size_t) j]; ++c; }
        env[(size_t) f] = c > 0 ? (float) (sum / c) : loud[(size_t) f];
    }
    return env;
}

bool isSibilantFrame (const Analysis& a, int f) noexcept
{
    if (f < 0 || f >= (int) a.kind.size() || a.kind[(size_t) f] != unvoiced) return false;
    if (a.bright.size() != a.kind.size() || a.bright[(size_t) f] < sibilantBright) return false;
    const int s = a.segmentAtFrame (f);
    return s < 0 || ! a.segments[(size_t) s].breath;
}

//==============================================================================
namespace
{
    /** A breath run may cross short quiet holes, and then it often holds three different
        things: the end of the phrase before, the breath, and the start of the next phrase.
        Each piece between holes becomes its own segment, so it can be moved alone. The
        pieces glued to the singing (the end of a phrase, the start of the next one) are
        not the breath: they stay as recorded / ride with their words. */
    void pushPieces (Analysis& a, Segment seg)
    {
        std::vector<Segment> pieces;
        for (int f = seg.start; f < seg.end;)
        {
            if (a.kind[(size_t) f] != unvoiced) { ++f; continue; }
            int e = f;
            while (e < seg.end && a.kind[(size_t) e] != silence) ++e;
            // a hole of only 5 ms is not a real gap
            while (e + 1 < seg.end && a.kind[(size_t) e] == silence && a.kind[(size_t) e + 1] != silence)
            {
                ++e;
                while (e < seg.end && a.kind[(size_t) e] != silence) ++e;
            }
            Segment p = seg;
            p.start = f;
            p.end = e;
            pieces.push_back (p);
            f = e;
        }
        if (pieces.size() <= 1 || ! seg.breath)
        {
            if (pieces.size() > 1) for (auto& p : pieces) a.segments.push_back (p);
            else a.segments.push_back (seg);
            return;
        }
        const int n = (int) a.kind.size();
        auto& first = pieces.front();
        auto& last = pieces.back();
        const bool tail = first.start > 0 && a.kind[(size_t) first.start - 1] == voiced;
        const bool onset = last.end < n && a.kind[(size_t) last.end] == voiced;
        if (tail) first.breath = false;
        if (onset) last.breath = false;
        for (auto& p : pieces) if (p.end - p.start < 16) p.breath = false; // under 80 ms: a crumb, not a breath
        bool any = false;
        for (auto& p : pieces) any = any || p.breath;
        if (! any)
        {
            // only the two glued ends: the longer one is the breath (if it is long enough)
            auto& longer = (first.end - first.start) >= (last.end - last.start) ? first : last;
            longer.breath = longer.end - longer.start >= 16;
        }
        for (auto& p : pieces) a.segments.push_back (p);
    }
}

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
            // A real pitch: the correlation first falls away (between the waves) and then comes
            // back up at the period. Dark, low noise like a breath stays correlated at short lags
            // and fades slowly, without that dip, so it must not count as singing.
            double eL = 0;
            for (int i = 0; i < win; ++i) eL += (double) p[i + 1] * p[i + 1];
            float best = 0.0f, lowest = 1.0f;
            for (int lag = 1; lag <= maxLag; ++lag)
            {
                double c = 0;
                for (int i = 0; i < win; ++i) c += (double) p[i] * p[i + lag];
                const float r = eL > 1.0e-12 ? (float) (c / std::sqrt (e0 * eL)) : 0.0f;
                lowest = juce::jmin (lowest, r);
                if (lag >= minLag && lowest < 0.2f)
                    best = juce::jmax (best, r);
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
    // The quietest 5 % of the take is only "background noise" when it is far below the voice.
    // In a short take that is nearly all singing those frames are breaths or soft singing, and
    // calling them silence would hide the breaths (they would never turn blue).
    const float floorDb = percentile (loud, 0.05);
    const float silenceDb = juce::jmax (juce::jmin (floorDb + 8.0f, a.referenceDb - 32.0f), a.referenceDb - 45.0f, -80.0f);

    a.kind.assign ((size_t) n, silence);
    for (int f = 0; f < n; ++f)
    {
        if (loud[(size_t) f] < silenceDb) continue;
        a.kind[(size_t) f] = isVoiced[(size_t) f] ? voiced : unvoiced;
    }
    // A breath can have a few frames that look pitched (a bit of voice, a hum). Up to 15 ms of
    // "pitch" inside a noisy run is still the noisy run, so the breath is not cut in pieces.
    for (int f = 0; f < n;)
    {
        if (a.kind[(size_t) f] != voiced) { ++f; continue; }
        int e = f;
        while (e < n && a.kind[(size_t) e] == voiced) ++e;
        const bool lNoise = f > 0 && a.kind[(size_t) f - 1] == unvoiced;
        const bool rNoise = e < n && a.kind[(size_t) e] == unvoiced;
        const bool lOk = f == 0 || a.kind[(size_t) f - 1] != voiced;
        const bool rOk = e == n || a.kind[(size_t) e] != voiced;
        if (e - f <= 3 && lOk && rOk && lNoise && rNoise)
            for (int j = f; j < e; ++j) a.kind[(size_t) j] = unvoiced;
        f = e;
    }

    // A short, quiet bit of "pitch" on its own (the edge of a breath, a hum, a lip noise) is
    // not a sung syllable: it must not be leveled up like one.
    for (int f = 0; f < n;)
    {
        if (a.kind[(size_t) f] != voiced) { ++f; continue; }
        int e = f;
        double sum = 0;
        while (e < n && a.kind[(size_t) e] == voiced) sum += std::pow (10.0, loud[(size_t) e++] / 10.0);
        if (((e - f <= 8 && toDb (sum / (e - f)) < a.referenceDb - 12.0f)
            || (e - f <= 16 && toDb (sum / (e - f)) < a.referenceDb - 16.0f)))
            for (int j = f; j < e; ++j) a.kind[(size_t) j] = unvoiced;
        f = e;
    }

    a.loud = loud;
    a.bright.assign ((size_t) n, 0);
    for (int f = 0; f < n; ++f)
        a.bright[(size_t) f] = (std::uint8_t) juce::jlimit (0, 255, juce::roundToInt (bright[(size_t) f] * 255.0f));

    a.envelope = syllableEnvelope (a, autoSpeed);

    // --- Unpitched runs: breath or consonant? A run may cross short quiet holes (a breath
    //     often fades in and out), but never pitched singing.
    {
        int f = 0;
        while (f < n)
        {
            if (a.kind[(size_t) f] != unvoiced) { ++f; continue; }
            int e = f;
            for (;;)
            {
                while (e < n && a.kind[(size_t) e] == unvoiced) ++e;
                int g = e;
                while (g < n && a.kind[(size_t) g] == silence && g - e <= 6) ++g;
                if (g < n && g > e && g - e <= 6 && a.kind[(size_t) g] == unvoiced) { e = g; continue; }
                break;
            }

            Segment seg;
            seg.start = f;
            seg.end = e;
            const double dur = (e - f) * hopSeconds;
            double sumL = 0, sumH = 0, sumR = 0, sumB = 0;
            int active = 0;
            for (int j = f; j < e; ++j)
            {
                if (a.kind[(size_t) j] != unvoiced) continue;
                sumL += std::pow (10.0, loud[(size_t) j] / 10.0);
                sumH += eh[(size_t) j];
                sumR += er[(size_t) j];
                sumB += bright[(size_t) j];
                ++active;
            }
            const float meanL = toDb (sumL / juce::jmax (1, active));
            const float hf = sumR > 1.0e-14 ? (float) (sumH / sumR) : 0.0f;
            int before = 0, after = 0;
            for (int j = f - 1; j >= 0 && a.kind[(size_t) j] == silence && before < 20; --j) ++before;
            for (int j = e; j < n && a.kind[(size_t) j] == silence && after < 20; ++j) ++after;
            const bool gapBefore = before >= 8 || f == 0;
            const bool gapAfter = after >= 8 || e == n;
            // Glued to singing on both sides (a consonant inside a word: "j", "f", "h")?
            const bool insideWord = f > 0 && e < n && a.kind[(size_t) f - 1] == voiced && a.kind[(size_t) e] == voiced;

            // Breaths: air, not hiss like an "s", clearly quieter than the singing. Real takes
            // rarely have a clean pause around a breath, so a pause is not needed: a quiet one
            // is a breath on its own; a louder one needs a pause or enough length; a short one
            // stuck inside a word is a consonant.
            const bool airy = hf < 0.6f;
            const bool veryQuiet = meanL < a.referenceDb - 14.0f;
            const bool quiet = meanL < a.referenceDb - 6.0f;
            seg.breath = airy && quiet && dur >= 0.08
                         && ((veryQuiet && ! (insideWord && dur < 0.12))
                             || gapBefore || gapAfter
                             || (dur >= 0.15 && ! insideWord) || dur >= 0.25);
            // Singers who breathe close to the mic, with no pause (legato), give breaths almost as
            // loud as the singing, glued to the words on both sides. No consonant lasts this long
            // without being a hissy "s", so a long, not hissy noise between words is a breath.
            // A short dark one (air through the nose or mouth, no hiss) quieter than the singing
            // is one too. Air always has some highs: a sound with none at all is a hum or a low
            // sung bit the pitch finder missed, and must not be treated as a breath.
            const float meanB = (float) (sumB / juce::jmax (1, active));
            if (! seg.breath)
                seg.breath = (dur >= 0.30 && meanB >= 0.05f && meanB < 0.45f && meanL < a.referenceDb + 1.0f)
                             || (dur >= 0.12 && meanB >= 0.05f && meanB < 0.20f && meanL < a.referenceDb - 8.0f)
                             || (dur >= 0.10 && meanB < 0.50f && meanL < a.referenceDb - 20.0f);
            // A "p", "t" or "k" is a short closed silence and then a sudden puff of air, right
            // before the vowel: it looks like a short breath. A breath swells slowly; the puff
            // jumps up 15 dB or more in a few ms. The puff and what follows go with the word.
            // A quick sung word right after a breath ("por" in "porque", or the last "s" of the
            // word before) has no pitch the finder can lock on, so it sticks to the breath. Air
            // never jumps 15 dB in 10 ms; a lip opening or an "s" after a closure does. From
            // each such jump until the next closed silence it is the word, not the breath.
            if (seg.breath)
            {
                auto raw = [&ek] (int j) { return toDb (ek[(size_t) j]); };
                const float closedDb = a.referenceDb - 30.0f;
                const bool gluedLeft0 = f > 0 && a.kind[(size_t) f - 1] == voiced;
                bool firstPart = true;
                int partStart = f;
                for (int j = f + 8; j < e;) // the first 40 ms are the breath's own onset
                {
                    const float lo = juce::jmin (raw (j - 1), raw (j - 2));
                    if (raw (j) - lo >= 15.0f && raw (j) > closedDb)
                    {
                        int w = j + 1;
                        while (w < e && ! (raw (w) < closedDb && (w + 1 >= e || raw (w + 1) < closedDb))) ++w;
                        if (w - j >= 6) // shorter is a lip click inside the breath
                        {
                            Segment part = seg;
                            part.start = partStart;
                            part.end = j - 1;
                            if (part.end > part.start)
                            {
                                const int len = part.end - part.start;
                                if ((firstPart && gluedLeft0 && len < 30) || len < 16) part.breath = false;
                                pushPieces (a, part);
                            }
                            Segment word = seg;
                            word.start = j - 1;
                            word.end = w;
                            word.breath = false;
                            a.segments.push_back (word);
                            partStart = w;
                            firstPart = false;
                            j = w + 2;
                            continue;
                        }
                    }
                    ++j;
                }
                if (! firstPart)
                {
                    seg.start = juce::jmin (partStart, e);
                    if (seg.end - seg.start < 16) seg.breath = false;
                }
            }
            if (seg.start >= seg.end) { f = e; continue; }
            const bool gluedRight = e < n && (a.kind[(size_t) e] == voiced
                                              || (e + 1 < n && a.kind[(size_t) e + 1] == voiced));
            if (seg.breath && gluedRight)
            {
                auto raw = [&ek] (int j) { return toDb (ek[(size_t) j]); };
                int burst = -1;
                for (int j = juce::jmax (seg.start + 2, e - 30); j < e && burst < 0; ++j)
                {
                    float lo = 1.0e9f;
                    for (int k = juce::jmax (seg.start, j - 6); k < j; ++k) lo = juce::jmin (lo, raw (k));
                    if (raw (j) - lo >= 15.0f && raw (j) > a.referenceDb - 30.0f) burst = j;
                }
                if (burst >= 0)
                {
                    const int cut = juce::jmax (seg.start, burst - 1);
                    const bool gluedLeft = seg.start > 0 && a.kind[(size_t) seg.start - 1] == voiced;
                    Segment plosive = seg;
                    plosive.start = cut;
                    plosive.breath = false;
                    if ((gluedLeft && cut - seg.start < 30) || cut - seg.start < 16)
                    {
                        seg.breath = false; // only the closed silence and the puff: no breath at all
                    }
                    else
                    {
                        seg.end = cut;
                        pushPieces (a, seg);
                        seg = plosive;
                    }
                }
            }
            pushPieces (a, seg);
            f = e;
        }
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
    std::vector<int> segOf ((size_t) n, -1);
    for (int i = 0; i < (int) a.segments.size(); ++i)
        if (a.segments[(size_t) i].breath)
            for (int f = juce::jmax (0, a.segments[(size_t) i].start); f < juce::jmin (n, a.segments[(size_t) i].end); ++f)
                segOf[(size_t) f] = i;

    const double breathBase = s.breathDb <= -60.0f ? -80.0 : (double) s.breathDb;
    const float amount = juce::jlimit (0.0f, 1.0f, s.amount);
    const auto env = syllableEnvelope (a, s.speed);
    const auto& loudV = a.loud.size() == (size_t) n ? a.loud : a.envelope;
    auto loudOf = [&loudV] (int f) { return loudV[(size_t) f]; };
    constexpr float quietGateDb = 28.0f;
    // A consonant rides with its syllable only if singing is right next to it (80 ms).
    std::vector<std::uint8_t> attached ((size_t) n, 0);
    {
        int lastV = -100000;
        std::vector<int> prevV ((size_t) n), nextV ((size_t) n);
        for (int f = 0; f < n; ++f) { if (a.kind[(size_t) f] == voiced) lastV = f; prevV[(size_t) f] = lastV; }
        lastV = 100000000;
        for (int f = n - 1; f >= 0; --f) { if (a.kind[(size_t) f] == voiced) lastV = f; nextV[(size_t) f] = lastV; }
        for (int f = 0; f < n; ++f)
            attached[(size_t) f] = (f - prevV[(size_t) f] <= 16 || nextV[(size_t) f] - f <= 16) ? 1 : 0;
    }
    const bool hasBright = a.bright.size() == (size_t) n;
    const bool moveEss = std::abs (s.essDb) > 0.05f && hasBright;
    std::vector<std::uint8_t> ess ((size_t) n, 0);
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
        // Never pump up what is far below the singing (room, reverb tails, mouth noise),
        // nor a noisy sound that is not stuck to a sung syllable: leave it as recorded.
        if (loudOf (f) < a.referenceDb - quietGateDb || (k == unvoiced && ! attached[(size_t) f]))
        {
            t[(size_t) f] = 0.0;
            w[(size_t) f] = 1.0;
            continue;
        }
        const float wanted = amount * (a.referenceDb - env[(size_t) f]);
        t[(size_t) f] = (double) (juce::jlimit (-s.maxCutDb, s.maxBoostDb, wanted) + s.levelDb);
        w[(size_t) f] = k == voiced ? 1.0 : 0.3; // consonants mostly follow their syllable
        if (moveEss && k == unvoiced && a.bright[(size_t) f] >= sibilantBright)
        {
            ess[(size_t) f] = 1;
            t[(size_t) f] += (double) s.essDb;  // ESES: the "s" goes down (or up) on top of its word
            w[(size_t) f] = 1.0;
        }
    }

    // A consonant never goes up more than the singing right next to it.
    {
        std::vector<double> vt ((size_t) n, -1.0e9);
        for (int f = 0; f < n; ++f)
            if (a.kind[(size_t) f] == voiced && segOf[(size_t) f] < 0 && w[(size_t) f] >= 1.0) vt[(size_t) f] = t[(size_t) f];
        for (int f = 0; f < n; ++f)
        {
            if (a.kind[(size_t) f] != unvoiced || segOf[(size_t) f] >= 0 || w[(size_t) f] >= 1.0 && t[(size_t) f] == 0.0 && ! ess[(size_t) f]) continue;
            // the syllable it belongs to = the loudest singing within 80 ms
            double m = -1.0e9;
            float loudest = -1.0e9f;
            for (int j = juce::jmax (0, f - 16); j <= juce::jmin (n - 1, f + 16); ++j)
                if (vt[(size_t) j] > -1.0e8 && loudOf (j) > loudest) { loudest = loudOf (j); m = vt[(size_t) j]; }
            // only an over-boost is pulled back (a few dB of slack keeps the curve smooth)
            if (m > -1.0e8)
                t[(size_t) f] = juce::jmin (t[(size_t) f], juce::jmax (m, 0.0) + 3.0 + (ess[(size_t) f] ? (double) s.essDb : 0.0));
        }
    }

    // How fast the curve may move. AUTO holds a note steady and saves the moves for the joins
    // between syllables (consonants, dips in the singing), like riding the fader by hand.
    const auto shape = shapeFor (s.speed);
    const double hopMs = hopSeconds * 1000.0;
    auto lamFor = [hopMs] (double ms) { return std::pow (juce::jmax (1.0, ms / hopMs), 2.0); };
    const double lamInside = lamFor (shape.insideMs), lamEdge = lamFor (shape.edgeMs), lamEss = lamFor (6.0);
    const double lamGap = 4.0;
    std::vector<std::uint8_t> edge ((size_t) n, 0);
    {
        const auto& loud = a.loud.size() == (size_t) n ? a.loud : a.envelope;
        for (int f = 0; f < n; ++f)
        {
            bool e = false;
            for (int j = juce::jmax (0, f - 3); j <= juce::jmin (n - 1, f + 3) && ! e; ++j)
                e = a.kind[(size_t) j] != voiced;
            if (! e && f > 0 && f + 1 < n)
            {
                // a dip in the singing: quieter than the loudest point on both sides
                float l = -200.0f, r = -200.0f;
                for (int j = juce::jmax (0, f - 20); j < f; ++j) l = juce::jmax (l, loud[(size_t) j]);
                for (int j = f + 1; j <= juce::jmin (n - 1, f + 20); ++j) r = juce::jmax (r, loud[(size_t) j]);
                e = loud[(size_t) f] < l - 3.0f && loud[(size_t) f] < r - 3.0f;
            }
            edge[(size_t) f] = e ? 1 : 0;
        }
    }
    std::vector<double> lam ((size_t) juce::jmax (0, n - 1));
    for (int f = 0; f + 1 < n; ++f)
    {
        const bool gap = (a.kind[(size_t) f] == silence || a.kind[(size_t) f + 1] == silence)
                         && segOf[(size_t) f] < 0 && segOf[(size_t) f + 1] < 0;
        if (gap) lam[(size_t) f] = lamGap;
        else if (ess[(size_t) f] || ess[(size_t) f + 1]) lam[(size_t) f] = juce::jmin (lamEss, lamEdge);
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
                    o[(size_t) f] += sg.offsetDb; // breaths and "s" inside the piece too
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
    const bool extra = loud.size() == envelope.size() && bright.size() == envelope.size();
    o.writeByte (extra ? 1 : 0);
    if (extra)
    {
        for (auto v : loud) o.writeShort ((short) juce::jlimit (-32000, 32000, juce::roundToInt (v * 100.0f)));
        o.write (bright.data(), bright.size());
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
        a.bright.resize ((size_t) n);
        if (in.read (a.bright.data(), n) != n) { a.loud.clear(); a.bright.clear(); }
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
