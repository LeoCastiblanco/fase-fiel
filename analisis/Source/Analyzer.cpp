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

    // ---- 1. Sine sweep: frequency response, phase and latency -----------------------------
    // A sweep from 10 Hz to almost the top, played at NIVEL DE PRUEBA, so compressors and
    // saturators react the way they do with real music (a single-sample click barely touches
    // them). Dividing what comes out by what went in gives the plugin's answer at every
    // frequency; the distortion it adds lands in a separate place and is cut away.
    {
        // Quick pass (while you turn a knob): a short sweep, so a new curve is ready many times
        // a second. Full pass (when you stop): a long sweep for the most exact low end.
        // CLIC: a single full sample instead of the sweep (a hit, like a drum transient): the
        // plugin barely has time to react, so dynamic plugins show their "quiet" answer.
        const bool click = s.click;
        const int sweepOrder = (sr > 100000.0 ? 17 : 16) - (s.quick ? 3 : 0);
        const int L = click ? 1 : 1 << sweepOrder;         // sweep length
        int order = sweepOrder + 1;                        // room for latency and tails
        while ((1 << order) / 2 < lat + L / 2 + 2048 && order < 21) ++order;
        const int n = 1 << order;
        const double f1 = 10.0, f2 = std::min (22000.0, 0.47 * sr);
        const double R = std::log (f2 / f1);
        // Silence before the sweep: the copy just received the knob settings, and many plugins
        // glide their knobs to the new value over a few hundred ms. Let them get there first,
        // so the low end (measured at the start of the sweep) sees the finished setting.
        const juce::int64 pre = (juce::int64) ((s.quick ? 0.25 : 0.6) * sr);

        std::vector<float> sweep ((size_t) L);
        const int fadeIn = L / 200, fadeOut = L / 100;
        if (click) sweep[0] = amp;
        else for (int i = 0; i < L; ++i)
        {
            const double ph = 2.0 * juce::MathConstants<double>::pi * f1 * ((double) L / sr) / R
                              * (std::exp ((double) i / L * R) - 1.0);
            float g = 1.0f;
            if (i < fadeIn) g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * i / fadeIn);
            if (i > L - fadeOut) g = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * (L - i) / fadeOut);
            sweep[(size_t) i] = amp * g * (float) std::sin (ph);
        }

        const juce::int64 total = pre + n;
        p.reset();
        if (! render (p, s.blockSize, total,
                      [&] (juce::int64 i, int) { const auto k = i - pre; return k >= 0 && k < L ? sweep[(size_t) k] : 0.0f; },
                      out, cancel))
            return r;

        // Spectrum of the sweep (what went in).
        std::vector<float> xin ((size_t) n, 0.0f);
        std::copy (sweep.begin(), sweep.end(), xin.begin());
        const auto X = spectrum (xin.data(), order);
        double maxX = 0.0;
        for (int k = 0; k < n / 2; ++k) maxX = std::max (maxX, (double) std::norm (X[(size_t) k]));
        const double eps = maxX * 1.0e-8;

        juce::dsp::FFT fft (order);
        std::vector<float> h[2];
        double energy = 0.0;
        for (int c = 0; c < 2; ++c)
        {
            std::vector<float> y ((size_t) n);
            for (int i = 0; i < n; ++i) y[(size_t) i] = out[c][(size_t) (pre + i)];
            for (float v : y) energy += (double) v * v;
            auto Y = spectrum (y.data(), order);
            std::vector<std::complex<float>> H ((size_t) n), hc ((size_t) n);
            for (int k = 0; k < n; ++k)
            {
                const auto xk = std::complex<double> (X[(size_t) k]);
                const auto v = std::complex<double> (Y[(size_t) k]) * std::conj (xk) / (std::norm (xk) + eps);
                H[(size_t) k] = std::complex<float> (v);
            }
            fft.perform (H.data(), hc.data(), true);
            h[c].resize ((size_t) n);
            for (int i = 0; i < n; ++i) h[c][(size_t) i] = hc[(size_t) i].real();
        }

        // juce's inverse FFT may or may not divide by n: find out with a flat spectrum (= 1).
        {
            std::vector<std::complex<float>> ones ((size_t) n, { 1.0f, 0.0f }), hc ((size_t) n);
            fft.perform (ones.data(), hc.data(), true);
            const float unit = hc[0].real();
            if (std::abs (unit) > 1.0e-12f && std::abs (unit - 1.0f) > 1.0e-3f)
                for (int c = 0; c < 2; ++c)
                    for (auto& v : h[c]) v /= unit;
        }

        // Latency = biggest peak of the answer (searched in the first second).
        float peak = 0.0f;
        int peakAt = -1;
        const int searchLen = std::min (n / 2, (int) sr);
        for (int i = 0; i < searchLen; ++i)
        {
            const float v = std::abs (h[0][(size_t) i]) + std::abs (h[1][(size_t) i]);
            if (v > peak) { peak = v; peakAt = i; }
        }
        const bool silent = energy < 1.0e-12 * n || peak < 1.0e-5f;
        r.measuredLatency = silent ? -1 : peakAt;

        int comp = lat;
        if (r.measuredLatency >= 0 && std::abs (r.measuredLatency - lat) > 2) comp = r.measuredLatency;

        r.freqs.resize (numPoints);
        for (int i = 0; i < numPoints; ++i)
            r.freqs[(size_t) i] = minHz * std::pow (maxHz / minHz, (float) i / (float) (numPoints - 1));

        // Keep the clean answer: from a little before 0 (pre-ringing of linear-phase plugins) up to
        // half the buffer. The distortion products sit before 0 (at the end of the buffer).
        const int harm2 = (int) (L * std::log (2.0) / std::log (f2 / f1));
        const int lead = click ? juce::jmin (2048, n / 8) : juce::jlimit (16, 2048, harm2 / 2);
        const double binHz = sr / n;
        for (int c = 0; c < 2; ++c)
        {
            std::vector<float> seg ((size_t) n, 0.0f);
            const int keep = n / 2;
            for (int i = 0; i < keep; ++i)
            {
                const int src = ((i - lead) % n + n) % n;
                float w = 1.0f;
                if (i < lead / 2) w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * i / (lead / 2));
                if (i > keep * 0.9f) w = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (i - keep * 0.9f) / (keep * 0.1f));
                seg[(size_t) i] = h[c][(size_t) src] * w;
            }
            const auto S = spectrum (seg.data(), order);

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
                    const auto hk = std::complex<double> (S[(size_t) k]);
                    power += std::norm (hk);
                    const double w = 2.0 * juce::MathConstants<double>::pi * k * (comp + lead) / n;
                    sum += hk * std::polar (1.0, w);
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
        // The band's average change decides; a peak only counts when it is a real cut
        // (a low/high cut or a deep notch), not the edge of a gentle slope.
        const float avgDev = std::abs (r.bandDb[(size_t) b] - median);
        const float peakDev = std::abs (r.bandPeakDb[(size_t) b] - median);
        const float score = peakDev > 20.0f ? std::max (avgDev, 0.5f * peakDev) : avgDev;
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
                // Same number as the band's card below (its average), unless it is a real cut.
                const float pk = r.bandPeakDb[(size_t) r.strongestBand], avg = r.bandDb[(size_t) r.strongestBand];
                const float v = pk < -30.0f ? pk : avg;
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
