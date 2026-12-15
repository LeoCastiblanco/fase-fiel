#include "Loudness.h"
#include <algorithm>
#include <cmath>

namespace lvis
{
//==============================================================================
void KWeighting::prepare (double fs)
{
    // BS.1770 pre-filter (shelf) and RLB high pass, worked out for this sample rate
    // (the published 48 kHz coefficients come out of these same analog prototypes).
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        b1 = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0 };
        a1 = { 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan (juce::MathConstants<double>::pi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        b2 = { 1.0, -2.0, 1.0 };
        a2 = { 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
    reset();
}

//==============================================================================
void TruePeak::prepare (double fs)
{
    factor = fs < 96000.0 ? 4 : (fs < 192000.0 ? 2 : 1);
    const int len = factor * taps;
    const double centre = (len - 1) * 0.5;
    std::vector<double> h ((size_t) len);
    for (int n = 0; n < len; ++n)
    {
        const double x = ((double) n - centre) / (double) factor;
        const double sinc = std::abs (x) < 1.0e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
        const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * ((double) n + 0.5) / (double) len);
        h[(size_t) n] = sinc * w;
    }
    for (int ph = 0; ph < 4; ++ph)
    {
        coeffs[(size_t) ph].fill (0.0f);
        if (ph >= factor) continue;
        double s = 0.0;
        for (int k = 0; k < taps; ++k) s += h[(size_t) (factor * k + ph)];
        for (int k = 0; k < taps; ++k) coeffs[(size_t) ph][(size_t) k] = (float) (h[(size_t) (factor * k + ph)] / s);
    }
    reset();
}

//==============================================================================
void LoudnessEngine::prepare (double fs)
{
    sr = fs;
    for (auto& k : kw) k.prepare (fs);
    for (auto& t : tp) t.prepare (fs);
    stepLen = juce::jmax (1, juce::roundToInt (fs * 0.1));
    reset();
}

void LoudnessEngine::reset()
{
    for (auto& k : kw) k.reset();
    for (auto& t : tp) t.reset();
    stepFill = 0;
    stepSum = 0.0;
    stepPeak = 0.0f;
    ring.fill (0.0);
    ringPos = ringCount = 0;
    for (auto& t : tpNow) t = silence;
    momNow = silence;
}

void LoudnessEngine::process (const float* l, const float* r, int n, bool stereo) noexcept
{
    const auto e = epoch.load();
    if (e != lastEpoch) { lastEpoch = e; reset(); }

    float pk[2] = { 0.0f, 0.0f }, live[2] = { 0.0f, 0.0f };
    for (int i = 0; i < n; ++i)
    {
        const double kl = kw[0].process ((double) l[i]);
        double energy = kl * kl;
        pk[0] = juce::jmax (pk[0], tp[0].process (l[i]));
        if (stereo)
        {
            const double kr = kw[1].process ((double) r[i]);
            energy += kr * kr;
            pk[1] = juce::jmax (pk[1], tp[1].process (r[i]));
        }
        live[0] = juce::jmax (live[0], pk[0]);
        live[1] = juce::jmax (live[1], pk[1]);
        stepSum += energy;
        if (++stepFill >= stepLen)
        {
            ring[(size_t) ringPos] = stepSum / (double) stepLen;
            ringPos = (ringPos + 1) % (int) ring.size();
            ringCount = juce::jmin (ringCount + 1, (int) ring.size());
            stepSum = 0.0;
            stepFill = 0;

            Step s;
            s.epoch = e;
            if (ringCount >= 4)
            {
                double m = 0.0;
                for (int k = 1; k <= 4; ++k) m += ring[(size_t) ((ringPos - k + 30) % 30)];
                s.momentaryEnergy = m / 4.0;
                momNow = energyToLufs (s.momentaryEnergy);
            }
            else s.momentaryEnergy = -1.0;
            if (ringCount >= 30)
            {
                double m = 0.0;
                for (auto v : ring) m += v;
                s.shortEnergy = m / 30.0;
            }
            else s.shortEnergy = -1.0;
            s.truePeakDb = juce::Decibels::gainToDecibels (juce::jmax (stepPeak, pk[0], pk[1]), silence);
            stepPeak = 0.0f;
            pk[0] = pk[1] = 0.0f;
            // Throw it away rather than block if nobody is reading (the meter keeps working).
            const auto scope = fifo.write (1);
            if (scope.blockSize1 > 0) steps[(size_t) scope.startIndex1] = s;
        }
    }
    stepPeak = juce::jmax (stepPeak, pk[0], pk[1]);

    // Live true-peak per side for the bars (falls ~20 dB/s).
    const float fall = 20.0f * (float) n / (float) sr;
    for (int c = 0; c < 2; ++c)
    {
        const float v = c == 1 && ! stereo ? live[0] : live[c];
        const float db = juce::Decibels::gainToDecibels (v, silence);
        tpNow[(size_t) c] = juce::jmax (db, tpNow[(size_t) c].load() - fall);
    }
}

int LoudnessEngine::pull (Step* dest, int maxSteps)
{
    const auto scope = fifo.read (juce::jmin (maxSteps, fifo.getNumReady()));
    int k = 0;
    for (int i = 0; i < scope.blockSize1; ++i) dest[k++] = steps[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i) dest[k++] = steps[(size_t) (scope.startIndex2 + i)];
    return k;
}

//==============================================================================
void LoudnessStats::clear()
{
    sum = {};
    gateBlocks.clear();
    shortValues.clear();
    momHist.clear();
    shortHist.clear();
    absSum = 0.0;
}

void LoudnessStats::add (const Step& s)
{
    sum.seconds += 0.1;
    sum.truePeakMax = juce::jmax (sum.truePeakMax, s.truePeakDb);
    const float m = s.momentaryEnergy >= 0.0 ? energyToLufs (s.momentaryEnergy) : silence;
    const float st = s.shortEnergy >= 0.0 ? energyToLufs (s.shortEnergy) : silence;
    sum.momentary = m;
    sum.shortTerm = st;
    momHist.push_back (m);
    shortHist.push_back (st);
    if (m > -70.0f)
    {
        gateBlocks.push_back (s.momentaryEnergy);
        absSum += s.momentaryEnergy;
    }
    // Maximums only count real sound (not the silence before the song starts).
    if (m > -70.0f) sum.momentaryMax = juce::jmax (sum.momentaryMax, m);
    if (st > -70.0f)
    {
        sum.shortMax = juce::jmax (sum.shortMax, st);
        shortValues.push_back (st);
    }
}

void LoudnessStats::finish()
{
    // Integrated: blocks over -70 LUFS, then only those within 10 LU of their average.
    if (! gateBlocks.empty())
    {
        const double relGate = absSum / (double) gateBlocks.size() * std::pow (10.0, -1.0);
        double s = 0.0;
        size_t n = 0;
        for (auto e : gateBlocks)
            if (e > relGate) { s += e; ++n; }
        sum.integrated = n > 0 ? energyToLufs (s / (double) n) : silence;
    }
    else sum.integrated = silence;

    // Loudness range (EBU Tech 3342): short-term values over -70, relative gate -20 LU,
    // then the spread between the 10th and the 95th percentile.
    if (shortValues.size() >= 10)
    {
        double e = 0.0;
        for (auto v : shortValues) e += lufsToEnergy (v);
        const float gate = energyToLufs (e / (double) shortValues.size()) - 20.0f;
        scratch.clear();
        for (auto v : shortValues) if (v > gate) scratch.push_back (v);
        if (scratch.size() >= 2)
        {
            std::sort (scratch.begin(), scratch.end());
            auto pct = [&] (double p)
            {
                const double idx = p * (double) (scratch.size() - 1);
                const size_t i0 = (size_t) std::floor (idx);
                const size_t i1 = juce::jmin (scratch.size() - 1, i0 + 1);
                return scratch[i0] + (float) (idx - (double) i0) * (scratch[i1] - scratch[i0]);
            };
            sum.lra = juce::jmax (0.0f, pct (0.95) - pct (0.10));
        }
        else sum.lra = 0.0f;
    }
}
} // namespace lvis
