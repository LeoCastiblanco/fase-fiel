#include "DefaultSamples.h"

namespace DefaultSamples
{
    // Gentle tape-like saturation for the vintage colour.
    static float warm (float x) { return std::tanh (1.6f * x) / std::tanh (1.6f); }

    juce::AudioBuffer<float> makeKick (double sr)
    {
        const int len = (int) (0.45 * sr);
        juce::AudioBuffer<float> b (2, len);
        double phase = 0.0;
        for (int i = 0; i < len; ++i)
        {
            const double t = i / sr;
            const double freq = 48.0 + 110.0 * std::exp (-t / 0.035);  // pitch drop
            phase += juce::MathConstants<double>::twoPi * freq / sr;
            const double body  = std::sin (phase) * std::exp (-t / 0.22);
            const double click = std::exp (-t / 0.0015) * 0.35;
            const double attack = juce::jmin (1.0, t / 0.0008);        // tiny ramp, no digital click
            const float v = warm ((float) (0.9 * attack * (body + click)));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        b.applyGainRamp (len - len / 4, len / 4, 1.0f, 0.0f); // fade out
        return b;
    }

    juce::AudioBuffer<float> makeSnare (double sr)
    {
        const int len = (int) (0.35 * sr);
        juce::AudioBuffer<float> b (2, len);
        juce::Random rng (1974);
        double phase1 = 0.0, phase2 = 0.0;
        float hpState = 0.0f, lastNoise = 0.0f;
        for (int i = 0; i < len; ++i)
        {
            const double t = i / sr;
            phase1 += juce::MathConstants<double>::twoPi * 185.0 / sr;
            phase2 += juce::MathConstants<double>::twoPi * 330.0 / sr;
            const double tone = (std::sin (phase1) * 0.7 + std::sin (phase2) * 0.3) * std::exp (-t / 0.06);

            const float n = rng.nextFloat() * 2.0f - 1.0f;
            hpState = 0.92f * (hpState + n - lastNoise);  // simple high-pass for the wires
            lastNoise = n;
            const double wires = hpState * std::exp (-t / 0.13);

            const double attack = juce::jmin (1.0, t / 0.0005);
            const float v = warm ((float) (0.8 * attack * (0.8 * tone + 0.55 * wires)));
            b.setSample (0, i, v);
            b.setSample (1, i, v);
        }
        b.applyGainRamp (len - len / 4, len / 4, 1.0f, 0.0f); // fade out
        return b;
    }
}
