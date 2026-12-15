#include "PhaseAnalyzer.h"
#include <cmath>

namespace lph
{
namespace
{
    juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
    float db (double power) { return (float) (10.0 * std::log10 (juce::jmax (power, 1.0e-12))); }
    juce::String fmt1 (float v) { return juce::String (v, 1).replaceCharacter ('.', ','); }

    juce::String bandName (int b)
    {
        switch (b)
        {
            case lows:  return u8 ("graves");
            case mids:  return u8 ("medios");
            case highs: return u8 ("agudos");
            default:    return u8 ("toda la mezcla");
        }
    }
    juce::String hz (float f)
    {
        return f >= 1000.0f ? fmt1 (f / 1000.0f).replace (",0", "") + " kHz" : juce::String (juce::roundToInt (f)) + " Hz";
    }
}

float yellowBelow (int band)
{
    switch (band) { case lows: return 0.7f; case mids: return 0.3f; case highs: return 0.1f; default: return 0.3f; }
}
float redBelow (int band)
{
    switch (band) { case lows: return 0.3f; case mids: return 0.0f; case highs: return -0.2f; default: return 0.0f; }
}
int zoneOf (int band, float corr)
{
    return corr < redBelow (band) ? 2 : corr < yellowBelow (band) ? 1 : 0;
}

//==============================================================================
PhaseAnalyzer::PhaseAnalyzer() : ring (ringSize)
{
    splitLow.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    splitHigh.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    for (auto& s : shared) for (auto& v : s) v = 0.0f;
}

void PhaseAnalyzer::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 48000.0;
    juce::dsp::ProcessSpec spec { sampleRate, 4096, 2 };
    splitLow.prepare (spec);
    splitHigh.prepare (spec);
    lowHz = pendingLow.load();
    highHz = pendingHigh.load();
    splitLow.setCutoffFrequency (lowHz);
    splitHigh.setCutoffFrequency (highHz);
    setResponse (response);
    reset();
}

void PhaseAnalyzer::reset()
{
    splitLow.reset();
    splitHigh.reset();
    for (auto& a : acc) a = {};
    for (auto& s : shared) for (auto& v : s) v.store (0.0f);
    std::fill (ring.begin(), ring.end(), Frame {});
    written.store (0);
}

void PhaseAnalyzer::setCrossovers (float lo, float hi)
{
    lo = juce::jlimit (20.0f, 2000.0f, lo);
    hi = juce::jlimit (lo * 1.5f, 18000.0f, hi);
    pendingLow.store (lo);
    pendingHigh.store (hi);
}

void PhaseAnalyzer::setResponse (float seconds)
{
    response = juce::jlimit (0.05f, 10.0f, seconds);
    coeff = std::exp (-1.0 / (response * sampleRate));
}

void PhaseAnalyzer::process (const float* left, const float* right, int n)
{
    const float lo = pendingLow.load(), hi = juce::jmin (pendingHigh.load(), (float) sampleRate * 0.45f);
    if (lo != lowHz)  { lowHz = lo;  splitLow.setCutoffFrequency (lo); }
    if (hi != highHz) { highHz = hi; splitHigh.setCutoffFrequency (hi); }

    const double a = coeff, b = 1.0 - a;
    auto pos = written.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        const float l = left[i], r = right != nullptr ? right[i] : left[i];
        float band[2][3];
        const float in[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float low, rest, mid, high;
            splitLow.processSample (c, in[c], low, rest);
            splitHigh.processSample (c, rest, mid, high);
            band[c][0] = low; band[c][1] = mid; band[c][2] = high;
        }
        auto& f = ring[(size_t) (pos & (ringSize - 1))];
        for (int k = 0; k < numBands; ++k)
        {
            const double x = band[0][k], y = band[1][k];
            acc[(size_t) k].ll = a * acc[(size_t) k].ll + b * x * x;
            acc[(size_t) k].rr = a * acc[(size_t) k].rr + b * y * y;
            acc[(size_t) k].lr = a * acc[(size_t) k].lr + b * x * y;
            f.l[k] = band[0][k];
            f.r[k] = band[1][k];
        }
        acc[3].ll = a * acc[3].ll + b * (double) l * l;
        acc[3].rr = a * acc[3].rr + b * (double) r * r;
        acc[3].lr = a * acc[3].lr + b * (double) l * r;
        ++pos;
    }
    // Flush denormals out of the averages when it's quiet.
    for (auto& s : acc)
        if (s.ll + s.rr < 1.0e-20) s = {};
    written.store (pos, std::memory_order_release);
    for (size_t k = 0; k < 4; ++k)
    {
        shared[k][0].store ((float) acc[k].ll);
        shared[k][1].store ((float) acc[k].rr);
        shared[k][2].store ((float) acc[k].lr);
    }
}

BandStats PhaseAnalyzer::get (int band) const
{
    const auto& s = shared[(size_t) juce::jlimit (0, 3, band)];
    const double ll = s[0].load(), rr = s[1].load(), lr = s[2].load();
    BandStats st;
    const double sum = ll + rr;
    st.levelDb = db (sum * 0.5);
    if (sum < 1.0e-14) return st; // silence: show "in phase", inactive
    const double den = std::sqrt (ll * rr);
    st.corr = den > 1.0e-14 ? (float) juce::jlimit (-1.0, 1.0, lr / den) : 0.0f;
    st.monoLossDb = juce::jmax (-40.0f, db ((sum + 2.0 * lr) / (2.0 * sum)));
    st.balanceDb = juce::jlimit (-40.0f, 40.0f, db (ll) - db (rr));
    st.width = (float) juce::jlimit (0.0, 1.0, (sum - 2.0 * lr) / (2.0 * sum));
    st.active = st.levelDb > -70.0f;
    return st;
}

int PhaseAnalyzer::copyFrames (juce::int64 from, int n, Frame* dest) const
{
    const auto end = written.load (std::memory_order_acquire);
    from = juce::jmax (from, end - (juce::int64) ringSize + 1024);
    n = (int) juce::jmin ((juce::int64) n, end - from);
    for (int i = 0; i < n; ++i)
        dest[i] = ring[(size_t) ((from + i) & (ringSize - 1))];
    return juce::jmax (0, n);
}

int PhaseAnalyzer::estimateLag (int band, int numFrames) const
{
    band = juce::jlimit (0, numBands - 1, band);
    numFrames = juce::jlimit (1024, ringSize / 2, numFrames);
    std::vector<Frame> f ((size_t) numFrames);
    const int n = copyFrames (getWritePosition() - numFrames, numFrames, f.data());
    if (n < 1024) return 0;
    const int maxLag = juce::jlimit (4, 240, (int) std::round (sampleRate * 0.0025));
    std::vector<float> l ((size_t) n), r ((size_t) n);
    double el = 0, er = 0;
    for (int i = 0; i < n; ++i)
    {
        l[(size_t) i] = f[(size_t) i].l[band];
        r[(size_t) i] = f[(size_t) i].r[band];
        el += (double) l[(size_t) i] * l[(size_t) i];
        er += (double) r[(size_t) i] * r[(size_t) i];
    }
    if (el < 1.0e-9 || er < 1.0e-9) return 0;
    const double norm = std::sqrt (el * er);
    auto xc = [&] (int k)
    {
        double s = 0;
        const int i0 = juce::jmax (0, -k), i1 = juce::jmin (n, n - k);
        for (int i = i0; i < i1; i += 2) s += (double) l[(size_t) i] * r[(size_t) (i + k)];
        return 2.0 * s / norm;
    };
    double best = -2.0;
    int bestK = 0;
    for (int k = -maxLag; k <= maxLag; ++k)
    {
        const double c = xc (k);
        if (c > best) { best = c; bestK = k; }
    }
    const double atZero = xc (0);
    if (std::abs (bestK) >= 2 && best > 0.6 && best - atZero > 0.15)
        return bestK;
    return 0;
}

//==============================================================================
std::vector<Advice> makeAdvice (const BandStats s[4], const float lagMs[numBands], float lowHz, float highHz)
{
    std::vector<Advice> out;
    auto add = [&] (Advice::Level lv, int band, const juce::String& title, const juce::String& text)
    {
        out.push_back ({ lv, band, title, text });
    };

    bool anyActive = false;
    for (int b = 0; b < numBands; ++b) anyActive = anyActive || s[b].active;
    if (! anyActive)
    {
        add (Advice::info, -1, u8 ("Esperando sonido"), u8 ("Dale PLAY a tu canción. El plugin solo mide: no cambia nada del sonido."));
        return out;
    }

    // A whole side flipped: almost everything cancels.
    int negative = 0;
    for (int b = 0; b < numBands; ++b) negative += (s[b].active && s[b].corr < -0.3f) ? 1 : 0;
    if (s[full].corr < -0.3f && negative >= 2)
        add (Advice::bad, -1, u8 ("Un lado tiene la polaridad al revés"),
             u8 ("Casi todo se cancela entre izquierda y derecha: un canal completo está invertido. "
                 "Busca la pista (o el bus) con la fase invertida. Para salir del paso: Utility de Ableton > botón de fase en L o en R."));

    const auto side = [] (float bal) { return bal > 0.0f ? u8 ("izquierda") : u8 ("derecha"); };

    // Lows: should be almost mono.
    if (s[lows].active)
    {
        const auto& b = s[lows];
        if (b.corr < 0.0f)
            add (Advice::bad, lows, u8 ("Los graves se cancelan en mono"),
                 u8 ("Hay graves con la fase al revés entre izquierda y derecha: en un celular o en un club pierdes ")
                 + fmt1 (-b.monoLossDb) + u8 (" dB de graves. Pon en mono todo lo que está debajo de ") + hz (lowHz)
                 + u8 (" (Utility > Bass Mono) y quita ensanchadores o chorus del bajo, el bombo y los sintes graves."));
        else if (b.corr < yellowBelow (lows))
            add (b.corr < redBelow (lows) ? Advice::bad : Advice::warn, lows, u8 ("Graves muy abiertos"),
                 u8 ("Los graves están muy anchos (en mono pierdes ") + fmt1 (-b.monoLossDb)
                 + u8 (" dB). Los graves pegan más en el centro: Utility > Bass Mono debajo de ") + hz (lowHz)
                 + u8 (", o baja el ancho estéreo del bajo y de los pads."));
        if (std::abs (b.balanceDb) > 2.0f)
            add (Advice::warn, lows, u8 ("Graves cargados a la ") + side (b.balanceDb),
                 u8 ("Hay ") + fmt1 (std::abs (b.balanceDb)) + u8 (" dB más de graves a la ") + side (b.balanceDb)
                 + u8 (". Centra el bajo y el bombo (paneo en C)."));
    }

    if (s[mids].active)
    {
        const auto& b = s[mids];
        if (b.corr < redBelow (mids))
            add (Advice::bad, mids, u8 ("Medios en contrafase"),
                 u8 ("Algo en los medios está invertido entre izquierda y derecha (en mono pierdes ") + fmt1 (-b.monoLossDb)
                 + u8 (" dB). Revisa la polaridad de dobles de voz, guitarras con dos micrófonos o efectos estéreo como chorus o ensanchadores."));
        else if (b.corr < yellowBelow (mids))
            add (Advice::warn, mids, u8 ("Medios muy anchos"),
                 u8 ("La voz, la caja y el cuerpo de los instrumentos viven aquí y deben sentirse en el centro. "
                     "Baja el ensanchador o el chorus y escucha la mezcla en mono para comprobar."));
        if (std::abs (b.balanceDb) > 2.0f)
            add (Advice::warn, mids, u8 ("Medios cargados a la ") + side (b.balanceDb),
                 u8 ("Hay ") + fmt1 (std::abs (b.balanceDb)) + u8 (" dB más de medios a la ") + side (b.balanceDb)
                 + u8 (". Revisa los paneos de guitarras, teclados y coros."));
    }

    if (s[highs].active)
    {
        const auto& b = s[highs];
        if (b.corr < redBelow (highs))
            add (Advice::bad, highs, u8 ("Agudos en contrafase"),
                 u8 ("Reverbs, chorus o ensanchadores muy agresivos arriba de ") + hz (highHz)
                 + u8 (": en mono se pierde el brillo. Baja el ancho de la reverb, de los platillos o del ensanchador."));
        if (std::abs (b.balanceDb) > 3.0f)
            add (Advice::warn, highs, u8 ("Agudos cargados a la ") + side (b.balanceDb),
                 u8 ("Hay ") + fmt1 (std::abs (b.balanceDb)) + u8 (" dB más de brillo a la ") + side (b.balanceDb)
                 + u8 (". Revisa el paneo de los hi-hats, shakers y overheads."));
    }

    // One side arriving late (two mics at different distances, a double stuck to the original...).
    for (int k = 0; k < numBands; ++k)
    {
        if (! s[k].active || std::abs (lagMs[k]) < 0.04f) continue;
        const bool rightLate = lagMs[k] > 0.0f;
        add (s[k].corr < redBelow (k) ? Advice::bad : Advice::warn, k,
             u8 ("Un lado llega tarde en los ") + bandName (k),
             u8 ("El lado ") + (rightLate ? u8 ("derecho") : u8 ("izquierdo")) + u8 (" llega ")
             + fmt1 (std::abs (lagMs[k])) + u8 (" ms tarde que el otro. Pasa con micrófonos a distinta distancia o con un doble pegado al original. "
                                             "Adelanta esa pista ") + fmt1 (std::abs (lagMs[k]))
             + u8 (" ms (Track Delay en Ableton) o deja esa fuente en mono."));
    }

    std::stable_sort (out.begin(), out.end(), [] (const Advice& x, const Advice& y) { return x.level > y.level; });
    if (out.size() > 4) out.resize (4);

    if (out.empty())
    {
        if (s[full].width < 0.03f)
            add (Advice::info, -1, u8 ("Tu mezcla está casi en mono"),
                 u8 ("Todo suena al centro: en fase, pero sin amplitud. Si quieres más espacio, abre un poco los medios y agudos "
                     "(guitarras dobladas, coros, reverb). Los graves déjalos al centro."));
        else
            add (Advice::good, -1, u8 ("Todo en fase"),
                 u8 ("Graves firmes en el centro, medios y agudos con buena amplitud, y la mezcla aguanta en mono. ¡Bien!"));
    }
    return out;
}
} // namespace lph
