#include "ClipLocator.h"
#include <cmath>
#include <algorithm>

namespace ClipLocator
{
std::vector<float> envelope (const float* x, juce::int64 n, int hop)
{
    const auto frames = (size_t) juce::jmax<juce::int64> (0, n / hop);
    std::vector<float> e (frames);
    for (size_t f = 0; f < frames; ++f)
    {
        double s = 0.0;
        const float* p = x + (juce::int64) f * hop;
        for (int i = 0; i < hop; ++i) s += (double) p[i] * p[i];
        const double db = 10.0 * std::log10 (s / hop + 1.0e-12);
        e[f] = (float) juce::jlimit (-80.0, 0.0, db);
    }
    return e;
}

Result locate (const float* listen, juce::int64 n, const float* clip, juce::int64 clipLength,
               const std::vector<float>& clipEnv, int hop)
{
    Result res;
    const auto q = envelope (listen, n, hop);
    const int nq = (int) q.size();
    const int nc = (int) clipEnv.size();
    if (nq < 100 || nc < 100) return res;

    // Is there anything to recognise? Needs some sound and some movement in level.
    {
        double m = 0.0, v = 0.0;
        for (auto x : q) m += x;
        m /= nq;
        for (auto x : q) v += (x - m) * (x - m);
        const float peak = *std::max_element (q.begin(), q.end());
        if (peak < -50.0f || std::sqrt (v / nq) < 3.0) { res.silent = true; return res; }
    }

    // Prefix sums so each lag only costs the dot product.
    std::vector<double> qs (nq + 1, 0.0), qq (nq + 1, 0.0), cs (nc + 1, 0.0), cc (nc + 1, 0.0);
    for (int i = 0; i < nq; ++i) { qs[i + 1] = qs[i] + q[i]; qq[i + 1] = qq[i] + (double) q[i] * q[i]; }
    for (int i = 0; i < nc; ++i) { cs[i + 1] = cs[i] + clipEnv[i]; cc[i + 1] = cc[i] + (double) clipEnv[i] * clipEnv[i]; }

    const int minOverlap = (int) (0.8 * nq);
    const int lagMin = -(nq - minOverlap), lagMax = nc - minOverlap;
    std::vector<float> score ((size_t) (lagMax - lagMin + 1), -1.0f);
    for (int lag = lagMin; lag <= lagMax; ++lag)
    {
        const int j0 = juce::jmax (0, -lag), j1 = juce::jmin (nq, nc - lag);
        const int m = j1 - j0;
        if (m < minOverlap) continue;
        double dot = 0.0;
        const float* c = clipEnv.data() + lag;
        for (int j = j0; j < j1; ++j) dot += (double) q[j] * c[j];
        const double sq = qs[j1] - qs[j0], sqq = qq[j1] - qq[j0];
        const double sc = cs[j1 + lag] - cs[j0 + lag], scc = cc[j1 + lag] - cc[j0 + lag];
        const double cov = dot - sq * sc / m;
        const double vq = sqq - sq * sq / m, vc = scc - sc * sc / m;
        if (vq <= 1.0e-9 || vc <= 1.0e-9) continue;
        score[(size_t) (lag - lagMin)] = (float) (cov / std::sqrt (vq * vc));
    }

    int best = -1;
    for (int i = 0; i < (int) score.size(); ++i)
        if (best < 0 || score[(size_t) i] > score[(size_t) best]) best = i;
    if (best < 0) return res;
    float second = -1.0f;
    for (int i = 0; i < (int) score.size(); ++i)
        if (std::abs (i - best) > 40) second = juce::jmax (second, score[(size_t) i]);

    res.score = score[(size_t) best];
    if (res.score < 0.85f) return res;
    if (res.score - second < 0.08f) { res.ambiguous = true; return res; }
    const int lag = best + lagMin;

    // Fine: sample-accurate, on the loudest second of what was heard (inside the clip).
    const int seg = (int) juce::jmin<juce::int64> (n, (juce::int64) hop * 200);
    juce::int64 segStart = 0;
    {
        double bestE = -1.0;
        for (juce::int64 s0 = 0; s0 + seg <= n; s0 += hop * 20)
        {
            const auto ci = s0 + (juce::int64) lag * hop;
            if (ci < 2 * hop || ci + seg + 2 * hop > clipLength) continue;
            double e = 0.0;
            for (int i = 0; i < seg; i += 4) e += (double) listen[s0 + i] * listen[s0 + i];
            if (e > bestE) { bestE = e; segStart = s0; }
        }
        if (bestE <= 0.0) { res.offset = (juce::int64) lag * hop; res.found = true; return res; }
    }
    double la = 0.0;
    for (int i = 0; i < seg; ++i) la += (double) listen[segStart + i] * listen[segStart + i];
    double bestR = -2.0;
    juce::int64 bestD = (juce::int64) lag * hop;
    for (juce::int64 d = (juce::int64) lag * hop - 2 * hop; d <= (juce::int64) lag * hop + 2 * hop; ++d)
    {
        const auto ci = segStart + d;
        if (ci < 0 || ci + seg > clipLength) continue;
        double dot = 0.0, cb = 0.0;
        const float* c = clip + ci;
        const float* l = listen + segStart;
        for (int i = 0; i < seg; ++i) { dot += (double) l[i] * c[i]; cb += (double) c[i] * c[i]; }
        if (cb <= 0.0) continue;
        const double r = dot / std::sqrt (la * cb);
        if (r > bestR) { bestR = r; bestD = d; }
    }
    res.offset = bestD;
    res.found = true;
    return res;
}
}
