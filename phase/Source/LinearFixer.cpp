#include "LinearFixer.h"
#include <cmath>

namespace
{
double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

/** Linear-phase low-pass (Kaiser-windowed sinc), unity gain at DC. */
std::vector<double> lowPass (double sampleRate, int length, double cutoff)
{
    std::vector<double> h ((size_t) length);
    const double c = (length - 1) * 0.5, fc = cutoff / sampleRate, beta = 8.0, i0b = besselI0 (beta);
    double sum = 0.0;
    for (int n = 0; n < length; ++n)
    {
        const double t = n - c;
        const double sinc = t == 0.0 ? 2.0 * fc : std::sin (2.0 * juce::MathConstants<double>::pi * fc * t) / (juce::MathConstants<double>::pi * t);
        const double r = t / c;
        const double w = besselI0 (beta * std::sqrt (juce::jmax (0.0, 1.0 - r * r))) / i0b;
        h[(size_t) n] = sinc * w;
        sum += h[(size_t) n];
    }
    for (auto& v : h) v /= sum;
    return h;
}
} // namespace

std::vector<std::vector<float>> LinearFixer::designBands (double sampleRate, int length, const float splitHz[lph::numSplits])
{
    std::vector<std::vector<double>> lp;
    for (int k = 0; k < lph::numSplits; ++k)
        lp.push_back (lowPass (sampleRate, length, splitHz[k]));
    std::vector<std::vector<float>> out ((size_t) lph::numBands, std::vector<float> ((size_t) length, 0.0f));
    const int centre = (length - 1) / 2;
    for (int n = 0; n < length; ++n)
    {
        double prev = 0.0;
        for (int k = 0; k < lph::numBands; ++k)
        {
            const double cur = k < lph::numSplits ? lp[(size_t) k][(size_t) n] : (n == centre ? 1.0 : 0.0);
            out[(size_t) k][(size_t) n] = (float) (cur - prev);
            prev = cur;
        }
    }
    return out;
}

void LinearFixer::prepare (double sampleRate, int block)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock = juce::jmax (1, block);
    // About 170 ms of filter: sharp enough to split at 80 Hz. Always odd (symmetric, whole-sample delay).
    kernelLength = (int) (0.17 * sr) | 1;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 1 };
    midConv.prepare (spec);
    sideConv.prepare (spec);
    mid.setSize (1, maxBlock);
    side.setSize (1, maxBlock);
    lastSplits.fill (-1.0f);
    ready = false;
}

void LinearFixer::reset()
{
    midConv.reset();
    sideConv.reset();
}

bool LinearFixer::setTargets (const float splitHz[lph::numSplits], const float midGain[lph::numBands], const float sideGain[lph::numBands])
{
    bool splitsChanged = false, gainsChanged = false;
    for (int k = 0; k < lph::numSplits; ++k)
        splitsChanged = splitsChanged || std::abs (splitHz[k] - lastSplits[(size_t) k]) > 0.5f;
    for (int k = 0; k < lph::numBands; ++k)
        gainsChanged = gainsChanged || std::abs (midGain[k] - lastMid[(size_t) k]) > 1.0e-4f
                                    || std::abs (sideGain[k] - lastSide[(size_t) k]) > 1.0e-4f;
    if (! splitsChanged && ! gainsChanged && ready.load()) return false;

    if (splitsChanged || bands.empty())
    {
        float hz[lph::numSplits];
        for (int k = 0; k < lph::numSplits; ++k) hz[k] = juce::jmin (splitHz[k], (float) sr * 0.45f);
        bands = designBands (sr, kernelLength, hz);
        for (int k = 0; k < lph::numSplits; ++k) lastSplits[(size_t) k] = splitHz[k];
    }
    juce::AudioBuffer<float> m (1, kernelLength), s (1, kernelLength);
    m.clear();
    s.clear();
    for (int k = 0; k < lph::numBands; ++k)
    {
        m.addFrom (0, 0, bands[(size_t) k].data(), kernelLength, midGain[k]);
        s.addFrom (0, 0, bands[(size_t) k].data(), kernelLength, sideGain[k]);
        lastMid[(size_t) k] = midGain[k];
        lastSide[(size_t) k] = sideGain[k];
    }
    // The convolvers swap to the new filters with a short crossfade, so moving a slider never clicks.
    midConv.loadImpulseResponse (std::move (m), sr, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no,
                                 juce::dsp::Convolution::Normalise::no);
    sideConv.loadImpulseResponse (std::move (s), sr, juce::dsp::Convolution::Stereo::no, juce::dsp::Convolution::Trim::no,
                                  juce::dsp::Convolution::Normalise::no);
    ready = true;
    return true;
}

void LinearFixer::process (float* left, float* right, int n)
{
    for (int start = 0; start < n; start += maxBlock)
    {
        const int len = juce::jmin (maxBlock, n - start);
        float* l = left + start;
        float* r = right + start;
        auto* m = mid.getWritePointer (0);
        auto* s = side.getWritePointer (0);
        for (int i = 0; i < len; ++i) { m[i] = 0.5f * (l[i] + r[i]); s[i] = 0.5f * (l[i] - r[i]); }
        juce::dsp::AudioBlock<float> mb (mid.getArrayOfWritePointers(), 1, (size_t) len), sb (side.getArrayOfWritePointers(), 1, (size_t) len);
        midConv.process (juce::dsp::ProcessContextReplacing<float> (mb));
        sideConv.process (juce::dsp::ProcessContextReplacing<float> (sb));
        for (int i = 0; i < len; ++i) { l[i] = m[i] + s[i]; r[i] = m[i] - s[i]; }
    }
}
