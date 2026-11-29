#include "Analyzer.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>

const std::array<Band, numBands>& getBands()
{
    static const std::array<Band, numBands> bands { {
        { "GRAVES",        20.0f,   150.0f },
        { "MEDIOS BAJOS", 150.0f,   500.0f },
        { "MEDIOS",       500.0f,  2000.0f },
        { "MEDIOS ALTOS", 2000.0f, 5000.0f },
        { "ALTOS",        5000.0f, 10000.0f },
        { "AIRE",        10000.0f, 20000.0f },
    } };
    return bands;
}

namespace
{
    constexpr int numPoints = 480;
    constexpr float minHz = 20.0f, maxHz = 20000.0f;

    bool cancelled (const std::atomic<bool>* c) { return c != nullptr && c->load(); }

    float toDb (double power) { return (float) (10.0 * std::log10 (std::max (power, 1.0e-24))); }

    /** Plays a signal through the plugin block by block and keeps the first two output channels. */
    template <typename Source>
    bool render (juce::AudioProcessor& p, int blockSize, juce::int64 total, Source&& source,
                 std::vector<float> (&out)[2], const std::atomic<bool>* cancel)
    {
        const int numIn = p.getTotalNumInputChannels(), numOut = p.getTotalNumOutputChannels();
        const int chans = std::max ({ numIn, numOut, 2 });
        juce::AudioBuffer<float> buf (chans, blockSize);
        juce::MidiBuffer midi;
        out[0].assign ((size_t) total, 0.0f);
        out[1].assign ((size_t) total, 0.0f);

        for (juce::int64 pos = 0; pos < total; pos += blockSize)
        {
            if (cancelled (cancel)) return false;
            const int n = (int) std::min<juce::int64> (blockSize, total - pos);
            buf.setSize (chans, n, false, false, true);
            buf.clear();
            for (int c = 0; c < std::min (numIn, 2); ++c)
            {
                auto* d = buf.getWritePointer (c);
                for (int i = 0; i < n; ++i) d[i] = source (pos + i, c);
            }
            midi.clear();
            p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
            {
                const int src = numOut == 0 ? -1 : std::min (c, numOut - 1);
                if (src < 0) continue;
                std::copy (buf.getReadPointer (src), buf.getReadPointer (src) + n, out[c].begin() + (std::ptrdiff_t) pos);
            }
        }
        return true;
    }

    std::vector<std::complex<float>> spectrum (const float* x, int order)
    {
        const int n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<std::complex<float>> in ((size_t) n), out ((size_t) n);
        for (int i = 0; i < n; ++i) in[(size_t) i] = x[i];
        fft.perform (in.data(), out.data(), false);
        return out;
    }

    float bandPower (const std::vector<std::complex<float>>& X, int centre, int halfWidth)
    {
        double sum = 0.0;
        for (int k = std::max (1, centre - halfWidth); k <= centre + halfWidth && k < (int) X.size() / 2; ++k)
            sum += (double) std::norm (X[(size_t) k]);
        return (float) sum;
    }
}

//==============================================================================
AnalysisResult Analyzer::run (juce::AudioProcessor& p, const Settings& s, const std::atomic<bool>* cancel)
{
    AnalysisResult r;
    r.sampleRate = s.sampleRate;
    const double sr = s.sampleRate;
    const float amp = juce::Decibels::decibelsToGain (s.testLevelDb);

    p.setNonRealtime (true);
    p.setRateAndBufferSizeDetails (sr, s.blockSize);
    p.prepareToPlay (sr, s.blockSize);
    r.reportedLatency = std::max (0, p.getLatencySamples());
    const int lat = r.reportedLatency;

    std::vector<float> out[2];

    // ---- 1. Impulse: frequency response, phase and latency --------------------------------
    {
        const int order = (sr > 100000.0 ? 17 : 16) - (s.quick ? 1 : 0);
        const int n = 1 << order;
        const juce::int64 pre = (juce::int64) ((s.quick ? 0.1 : 0.2) * sr);
        const juce::int64 total = pre + n + std::min (lat, n / 2);
        p.reset();
        if (! render (p, s.blockSize, total, [&] (juce::int64 i, int) { return i == pre ? amp : 0.0f; }, out, cancel))
            return r;

        // Latency = where the biggest peak of the answer is (searched in the first second).
        float peak = 0.0f;
        int peakAt = -1;
        const int searchLen = (int) std::min<juce::int64> (n, (juce::int64) sr);
        for (int i = 0; i < searchLen; ++i)
        {
            const float v = std::abs (out[0][(size_t) (pre + i)]) + std::abs (out[1][(size_t) (pre + i)]);
            if (v > peak) { peak = v; peakAt = i; }
        }
        r.measuredLatency = peak > amp * 1.0e-5f ? peakAt : -1;

        // Phase is shown with the delay removed (like aligning the tracks by hand). Use what the
        // plugin reports, unless it lies by more than a couple of samples.
        int comp = lat;
        if (r.measuredLatency >= 0 && std::abs (r.measuredLatency - lat) > 2) comp = r.measuredLatency;

        r.freqs.resize (numPoints);
        for (int i = 0; i < numPoints; ++i)
            r.freqs[(size_t) i] = minHz * std::pow (maxHz / minHz, (float) i / (float) (numPoints - 1));

        const double binHz = sr / n;
        for (int c = 0; c < 2; ++c)
        {
            std::vector<float> seg ((size_t) n);
            for (int i = 0; i < n; ++i)
            {
                // Gentle fade on the last 5 % so long tails (reverbs) don't make ripples.
                const float fade = i > n * 0.95f ? 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (i - n * 0.95f) / (n * 0.05f)) : 1.0f;
                seg[(size_t) i] = out[c][(size_t) (pre + i)] / amp * fade;
            }
            const auto X = spectrum (seg.data(), order);

            r.magDb[c].resize (numPoints);
            r.phaseDeg[c].resize (numPoints);
            for (int i = 0; i < numPoints; ++i)
            {
                const float f = r.freqs[(size_t) i];
                const float step = std::pow (maxHz / minHz, 0.5f / (numPoints - 1));
                int k0 = (int) std::floor (f / step / binHz), k1 = (int) std::ceil (f * step / binHz);
                k0 = juce::jlimit (1, n / 2 - 1, k0);
                k1 = juce::jlimit (k0, n / 2 - 1, k1);
                double power = 0.0;
                std::complex<double> sum;
                for (int k = k0; k <= k1; ++k)
                {
                    const auto h = std::complex<double> (X[(size_t) k]);
                    power += std::norm (h);
                    const double w = 2.0 * juce::MathConstants<double>::pi * k * comp / n;
                    sum += h * std::polar (1.0, w);
                }
                r.magDb[c][(size_t) i] = juce::jmax (-120.0f, toDb (power / (k1 - k0 + 1)));
                r.phaseDeg[c][(size_t) i] = (float) juce::radiansToDegrees (std::arg (sum));
            }
        }

        for (int i = 0; i < numPoints; ++i)
            if (std::abs (r.magDb[0][(size_t) i] - r.magDb[1][(size_t) i]) > 0.1f) { r.stereoDiffers = true; break; }
    }

    // ---- 2. 1 kHz tone: harmonic distortion -----------------------------------------------
    if (! s.quick)
    {
        const int order = 15;
        const int n = 1 << order;
        const int k0 = juce::roundToInt (1000.0 * n / sr);
        r.toneHz = (float) (k0 * sr / n);
        const juce::int64 pre = (juce::int64) (0.5 * sr) + lat;
        const juce::int64 total = pre + n;
        const double w = 2.0 * juce::MathConstants<double>::pi * k0 / n;
        auto tone = [&] (juce::int64 i, int) { return amp * (float) std::sin (w * (double) (i % n)); };
        p.reset();
        if (! render (p, s.blockSize, total, tone, out, cancel))
            return r;

        std::vector<float> win ((size_t) n), seg ((size_t) n), ref ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const double x = 2.0 * juce::MathConstants<double>::pi * i / n; // Blackman-Harris
            win[(size_t) i] = (float) (0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) - 0.01168 * std::cos (3 * x));
            seg[(size_t) i] = out[0][(size_t) (pre + i)] * win[(size_t) i];
            ref[(size_t) i] = tone (pre + i, 0) * win[(size_t) i];
        }
        const auto X = spectrum (seg.data(), order);
        const auto R = spectrum (ref.data(), order);
        const float p1 = bandPower (X, k0, 4), p1in = bandPower (R, k0, 4);
        r.gainAtToneDb = toDb ((double) p1 / std::max (1.0e-30, (double) p1in));
        double harm = 0.0;
        r.harmonicsDb[0] = 0.0f;
        for (int h = 2; h <= 10; ++h)
        {
            const int k = k0 * h;
            if (k >= n / 2 - 5) { r.harmonicsDb[(size_t) (h - 1)] = -140.0f; continue; }
            const float ph = bandPower (X, k, 4);
            harm += ph;
            r.harmonicsDb[(size_t) (h - 1)] = p1 > 0.0f ? juce::jmax (-140.0f, toDb ((double) ph / p1)) : -140.0f;
        }
        r.thdPercent = p1 > 0.0f ? (float) (100.0 * std::sqrt (harm / p1)) : 0.0f;
    }

    // ---- 3. CPU: music-like noise, as fast as possible -------------------------------------
    if (! s.quick)
    {
        p.reset();
        juce::Random rnd (1234);
        const int chans = std::max ({ p.getTotalNumInputChannels(), p.getTotalNumOutputChannels(), 2 });
        juce::AudioBuffer<float> buf (chans, s.blockSize);
        juce::MidiBuffer midi;
        double busy = 0.0, audio = 0.0;
        const auto startWall = juce::Time::getMillisecondCounterHiRes();
        while (audio < 2.0 && juce::Time::getMillisecondCounterHiRes() - startWall < 1200.0)
        {
            if (cancelled (cancel)) return r;
            buf.clear();
            for (int c = 0; c < std::min (2, p.getTotalNumInputChannels()); ++c)
                for (int i = 0; i < s.blockSize; ++i)
                    buf.setSample (c, i, amp * (rnd.nextFloat() * 2.0f - 1.0f));
            midi.clear();
            const auto t0 = juce::Time::getHighResolutionTicks();
            p.processBlock (buf, midi);
            busy += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
            audio += s.blockSize / sr;
        }
        r.cpuPercent = audio > 0.0 ? (float) (100.0 * busy / audio) : 0.0f;
    }

    p.releaseResources();
    p.setNonRealtime (false);

    // ---- Bands ------------------------------------------------------------------------------
    const auto& bands = getBands();
    for (int b = 0; b < numBands; ++b)
    {
        double sum = 0.0;
        int count = 0;
        for (int i = 0; i < numPoints; ++i)
        {
            const float f = r.freqs[(size_t) i];
            if (f < bands[(size_t) b].lowHz || f > bands[(size_t) b].highHz || f >= sr * 0.5) continue;
            for (int c = 0; c < 2; ++c) { sum += r.magDb[c][(size_t) i]; ++count; }
        }
        r.bandDb[(size_t) b] = count > 0 ? (float) (sum / count) : 0.0f;
    }

    // Overall and spread; phase only where there is sound.
    {
        double sum = 0.0;
        int count = 0;
        float lo = 1000.0f, hi = -1000.0f;
        for (int i = 0; i < numPoints; ++i)
        {
            if (r.freqs[(size_t) i] >= sr * 0.5) continue;
            for (int c = 0; c < 2; ++c)
            {
                const float v = r.magDb[c][(size_t) i];
                sum += v; ++count;
                lo = std::min (lo, v); hi = std::max (hi, v);
            }
        }
        r.overallDb = count > 0 ? (float) (sum / count) : 0.0f;
        r.spreadDb = hi - lo;
        // Where the plugin lets almost nothing through (e.g. under a low cut) the phase is just
        // noise: mark it as "no sound" (NaN) so it isn't drawn or counted.
        for (int i = 0; i < numPoints; ++i)
            for (int c = 0; c < 2; ++c)
            {
                if (r.magDb[c][(size_t) i] < hi - 50.0f) { r.phaseDeg[c][(size_t) i] = std::numeric_limits<float>::quiet_NaN(); continue; }
                if (r.freqs[(size_t) i] < sr * 0.5)
                    r.maxPhaseDeg = std::max (r.maxPhaseDeg, std::abs (r.phaseDeg[c][(size_t) i]));
            }
    }

    r.ok = true;
    classify (r);
    return r;
}

void Analyzer::classify (AnalysisResult& r)
{
    r.strongestBand = -1;
    if (r.measuredLatency < 0) { r.kind = AnalysisResult::Kind::silent; return; }

    std::array<float, numBands> sorted = r.bandDb;
    std::sort (sorted.begin(), sorted.end());
    const float median = 0.5f * (sorted[2] + sorted[3]);

    // Biggest change inside each band, measured from the plugin's "normal" level.
    const auto& bands = getBands();
    if (! r.freqs.empty())
        for (int b = 0; b < numBands; ++b)
        {
            float best = r.bandDb[(size_t) b];
            for (size_t i = 0; i < r.freqs.size(); ++i)
            {
                const float f = r.freqs[i];
                if (f < bands[(size_t) b].lowHz || f > bands[(size_t) b].highHz || f >= r.sampleRate * 0.5) continue;
                for (int c = 0; c < 2; ++c)
                {
                    const float v = r.magDb[c][i];
                    if (std::abs (v - median) > std::abs (best - median)) best = v;
                }
            }
            r.bandPeakDb[(size_t) b] = best;
        }

    if (r.spreadDb < 0.2f && std::abs (r.overallDb) < 0.1f) { r.kind = AnalysisResult::Kind::flat; return; }
    if (r.spreadDb < 0.5f) { r.kind = AnalysisResult::Kind::gainOnly; return; }

    r.kind = AnalysisResult::Kind::eq;
    float bestScore = 0.0f;
    for (int b = 0; b < numBands; ++b)
    {
        const float score = std::max (std::abs (r.bandDb[(size_t) b] - median),
                                      0.5f * std::abs (r.bandPeakDb[(size_t) b] - median));
        if (score > bestScore) { bestScore = score; r.strongestBand = b; }
    }
}

static juce::String db (float v, int decimals = 1)
{
    return (v >= 0.0f ? "+" : "") + juce::String (v, decimals) + " dB";
}

juce::String Analyzer::verdict (const AnalysisResult& r)
{
    using K = AnalysisResult::Kind;
    if (r.ok && r.thdPercent > 0.5f && (r.kind == K::flat || r.kind == K::gainOnly))
        return juce::String::fromUTF8 ("Su efecto principal es saturar: agrega armónicos sin ecualizar.");
    switch (r.kind)
    {
        case K::none:     return juce::String::fromUTF8 ("Todavía no hay análisis.");
        case K::silent:   return juce::String::fromUTF8 ("El plugin no deja salir sonido (¿está en silencio o es un instrumento?).");
        case K::flat:     return juce::String::fromUTF8 ("No cambia el sonido: respuesta plana.");
        case K::gainOnly: return juce::String::fromUTF8 ("Solo cambia el volumen (") + db (r.overallDb) + juce::String::fromUTF8 (" parejo), sin ecualizar.");
        case K::eq:
            if (r.strongestBand >= 0)
            {
                const auto& b = getBands()[(size_t) r.strongestBand];
                const float v = std::abs (r.bandPeakDb[(size_t) r.strongestBand]) > std::abs (r.bandDb[(size_t) r.strongestBand]) + 1.0f
                                    ? r.bandPeakDb[(size_t) r.strongestBand] : r.bandDb[(size_t) r.strongestBand];
                if (v < -30.0f)
                {
                    const int sb = r.strongestBand;
                    if (sb <= 1) return juce::String::fromUTF8 ("Corta los graves (filtro low cut). Donde más actúa: ") + juce::String::fromUTF8 (b.name);
                    if (sb >= 4) return juce::String::fromUTF8 ("Corta los agudos (filtro high cut). Donde más actúa: ") + juce::String::fromUTF8 (b.name);
                    return juce::String::fromUTF8 ("Corta casi todo en ") + juce::String::fromUTF8 (b.name);
                }
                return juce::String::fromUTF8 ("Donde más actúa: ") + juce::String::fromUTF8 (b.name) + " (" + db (v) + ")";
            }
            return juce::String::fromUTF8 ("Cambia el sonido en varias bandas.");
    }
    return {};
}

juce::String Analyzer::distortionText (const AnalysisResult& r)
{
    if (r.kind == AnalysisResult::Kind::silent || ! r.ok) return {};
    if (r.thdPercent < 0.01f) return juce::String::fromUTF8 ("No agrega armónicos (sin distorsión).");
    // Which harmonic is the loudest: even = warm (tube-like), odd = edgier (tape/transistor).
    int loudest = 1;
    for (int h = 2; h < 10; ++h)
        if (r.harmonicsDb[(size_t) h] > r.harmonicsDb[(size_t) loudest]) loudest = h;
    const bool even = ((loudest + 1) % 2) == 0;
    juce::String t = juce::String::fromUTF8 ("Agrega armónicos: ") + juce::String (r.thdPercent, r.thdPercent < 1.0f ? 2 : 1) + " %";
    t << juce::String::fromUTF8 (even ? " (sobre todo pares: color cálido)." : " (sobre todo impares: más filo).");
    return t;
}
