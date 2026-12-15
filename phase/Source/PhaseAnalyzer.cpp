#include "PhaseAnalyzer.h"
#include <cmath>

namespace lph
{
namespace
{
    juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
    float db (double power) { return (float) (10.0 * std::log10 (juce::jmax (power, 1.0e-12))); }
    juce::String fmt1 (float v) { return juce::String (v, 1).replaceCharacter ('.', ','); }

    juce::String hz (float f)
    {
        return f >= 1000.0f ? fmt1 (f / 1000.0f).replace (",0", "") + " kHz" : juce::String (juce::roundToInt (f)) + " Hz";
    }
}

juce::String bandTitle (int b)
{
    switch (b)
    {
        case subs:     return "SUBS";
        case lowMids:  return "MEDIOS BAJOS";
        case mids:     return "MEDIOS";
        case highMids: return "MEDIOS ALTOS";
        case highs:    return "AGUDOS";
        default:       return "TOTAL";
    }
}
juce::String bandInSentence (int b)
{
    switch (b)
    {
        case subs:     return u8 ("los subs");
        case lowMids:  return u8 ("los medios bajos");
        case mids:     return u8 ("los medios");
        case highMids: return u8 ("los medios altos");
        case highs:    return u8 ("los agudos");
        default:       return u8 ("toda la mezcla");
    }
}

// Lows must be almost mono; the higher the band, the wider it may be.
float yellowBelow (int band)
{
    static const float t[] = { 0.8f, 0.6f, 0.3f, 0.2f, 0.1f, 0.3f };
    return t[juce::jlimit (0, numBands, band)];
}
float redBelow (int band)
{
    static const float t[] = { 0.5f, 0.2f, 0.0f, -0.1f, -0.2f, 0.0f };
    return t[juce::jlimit (0, numBands, band)];
}
int zoneOf (int band, float corr)
{
    return corr < redBelow (band) ? 2 : corr < yellowBelow (band) ? 1 : 0;
}

//==============================================================================
PhaseAnalyzer::PhaseAnalyzer() : ring (ringSize)
{
    for (int k = 0; k < numSplits; ++k)
    {
        split[(size_t) k].setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
        pending[(size_t) k] = defaultSplits[k];
        splitHz[k] = defaultSplits[k];
    }
    for (auto& s : shared) for (auto& v : s) v = 0.0f;
}

void PhaseAnalyzer::prepare (double sr)
{
    sampleRate = sr > 0.0 ? sr : 48000.0;
    juce::dsp::ProcessSpec spec { sampleRate, 4096, 2 };
    for (int k = 0; k < numSplits; ++k)
    {
        split[(size_t) k].prepare (spec);
        splitHz[k] = juce::jmin (pending[(size_t) k].load(), (float) sampleRate * 0.45f);
        split[(size_t) k].setCutoffFrequency (splitHz[k]);
    }
    setResponse (response);
    reset();
}

void PhaseAnalyzer::reset()
{
    for (auto& f : split) f.reset();
    for (auto& a : acc) a = {};
    for (auto& s : shared) for (auto& v : s) v.store (0.0f);
    std::fill (ring.begin(), ring.end(), Frame {});
    written.store (0);
}

void PhaseAnalyzer::setCrossovers (const float hz[numSplits])
{
    float prev = 15.0f;
    for (int k = 0; k < numSplits; ++k)
    {
        prev = juce::jlimit (prev * 1.25f, 18000.0f, hz[k]); // always in order, never on top of each other
        pending[(size_t) k].store (prev);
    }
}

void PhaseAnalyzer::setResponse (float seconds)
{
    response = juce::jlimit (0.05f, 10.0f, seconds);
    coeff = std::exp (-1.0 / (response * sampleRate));
}

void PhaseAnalyzer::process (const float* left, const float* right, int n)
{
    for (int k = 0; k < numSplits; ++k)
    {
        const float f = juce::jmin (pending[(size_t) k].load(), (float) sampleRate * 0.45f);
        if (f != splitHz[k]) { splitHz[k] = f; split[(size_t) k].setCutoffFrequency (f); }
    }

    const double a = coeff, b = 1.0 - a;
    auto pos = written.load (std::memory_order_relaxed);
    for (int i = 0; i < n; ++i)
    {
        const float l = left[i], r = right != nullptr ? right[i] : left[i];
        float band[2][numBands];
        const float in[2] = { l, r };
        for (int c = 0; c < 2; ++c)
        {
            float rest = in[c];
            for (int k = 0; k < numSplits; ++k)
            {
                float low, high;
                split[(size_t) k].processSample (c, rest, low, high);
                band[c][k] = low;
                rest = high;
            }
            band[c][numSplits] = rest;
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
        auto& t = acc[(size_t) full];
        t.ll = a * t.ll + b * (double) l * l;
        t.rr = a * t.rr + b * (double) r * r;
        t.lr = a * t.lr + b * (double) l * r;
        ++pos;
    }
    // Flush denormals out of the averages when it's quiet.
    for (auto& s : acc)
        if (s.ll + s.rr < 1.0e-20) s = {};
    written.store (pos, std::memory_order_release);
    for (size_t k = 0; k < acc.size(); ++k)
    {
        shared[k][0].store ((float) acc[k].ll);
        shared[k][1].store ((float) acc[k].rr);
        shared[k][2].store ((float) acc[k].lr);
    }
}

BandStats PhaseAnalyzer::get (int band) const
{
    const auto& s = shared[(size_t) juce::jlimit (0, (int) full, band)];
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
std::vector<Advice> makeAdvice (const BandStats s[numBands + 1], const float lagMs[numBands], const float splitHz[numSplits])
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
        add (Advice::info, -1, u8 ("Esperando sonido"), u8 ("Dale PLAY a tu canción para empezar a medir."));
        return out;
    }

    // A whole side flipped: almost everything cancels.
    int negative = 0, active = 0;
    for (int b = 0; b < numBands; ++b)
    {
        active += s[b].active ? 1 : 0;
        negative += (s[b].active && s[b].corr < -0.3f) ? 1 : 0;
    }
    if (s[full].corr < -0.3f && negative * 2 > active)
        add (Advice::bad, -1, u8 ("Un lado tiene la polaridad al revés"),
             u8 ("Casi todo se cancela entre izquierda y derecha: un canal completo está invertido. "
                 "Arréglalo aquí con el botón Ø R (o Ø L), o busca la pista que tiene la fase invertida."));

    // One side arriving late (two mics at different distances, a double stuck to the original...).
    // Said first: it's the precise cause, so the general advice for that band is left out.
    for (int k = 0; k < numBands; ++k)
    {
        if (! s[k].active || std::abs (lagMs[k]) < 0.04f) continue;
        const bool rightLate = lagMs[k] > 0.0f;
        add (zoneOf (k, s[k].corr) == 2 ? Advice::bad : Advice::warn, k,
             bandTitle (k) + u8 (": un lado llega tarde"),
             u8 ("El lado ") + (rightLate ? u8 ("derecho") : u8 ("izquierdo")) + u8 (" llega ")
             + fmt1 (std::abs (lagMs[k])) + u8 (" ms tarde. Pasa con micrófonos a distinta distancia o con un doble pegado al original: "
                                             "adelanta esa pista ") + fmt1 (std::abs (lagMs[k])) + u8 (" ms (Track Delay en Ableton) o déjala en mono."));
    }

    const auto side = [] (float bal) { return bal > 0.0f ? u8 ("izquierda") : u8 ("derecha"); };
    const auto loss = [] (const BandStats& b) { return fmt1 (-b.monoLossDb) + " dB"; };

    for (int k = 0; k < numBands; ++k)
    {
        const auto& b = s[k];
        if (! b.active) continue;
        const bool lateHere = std::abs (lagMs[k]) >= 0.04f;
        const int zone = zoneOf (k, b.corr);
        const juce::String name = bandTitle (k);
        if (lateHere) {}
        else if (k <= lowMids)
        {
            const juce::String upTo = hz (splitHz[k]);
            if (b.corr < 0.0f)
                add (Advice::bad, k, name + u8 (": se cancelan en mono"),
                     u8 ("En un celular o en un club pierdes ") + loss (b) + u8 (". Activa MONO en ") + name
                     + u8 (" (aquí abajo), o pon en mono hasta ") + upTo + u8 (" y quita ensanchadores o chorus del bajo, el bombo o los sintes graves."));
            else if (zone > 0)
                add (zone == 2 ? Advice::bad : Advice::warn, k, name + u8 (": muy abiertos"),
                     u8 ("En mono pierdes ") + loss (b) + u8 (". Los graves pegan más en el centro: baja el ANCHO de ") + name
                     + u8 (" o actívale MONO."));
        }
        else if (k <= highMids)
        {
            if (zone == 2)
                add (Advice::bad, k, name + u8 (": en contrafase"),
                     u8 ("Algo está invertido entre izquierda y derecha (en mono pierdes ") + loss (b)
                     + u8 ("). Revisa la polaridad de dobles de voz, guitarras con dos micrófonos o chorus y ensanchadores. "
                          "Para salir del paso: baja el ANCHO de ") + name + ".");
            else if (zone == 1)
                add (Advice::warn, k, name + u8 (": muy anchos"),
                     u8 ("Aquí viven la voz, la caja y el cuerpo de los instrumentos: deben sentirse al centro. "
                         "Baja el ensanchador o el chorus, o el ANCHO de ") + name + ".");
        }
        else if (zone == 2)
            add (Advice::bad, k, name + u8 (": en contrafase"),
                 u8 ("Reverbs, chorus o ensanchadores muy agresivos: en mono se pierde el brillo (") + loss (b)
                 + u8 ("). Baja el ancho de la reverb o de los platillos, o el ANCHO de AGUDOS."));

        const float maxBal = k <= lowMids ? 2.0f : k == highs ? 3.0f : 2.5f;
        if (std::abs (b.balanceDb) > maxBal)
            add (Advice::warn, k, name + u8 (": cargados a la ") + side (b.balanceDb),
                 u8 ("Hay ") + fmt1 (std::abs (b.balanceDb)) + u8 (" dB más a la ") + side (b.balanceDb)
                 + (k <= lowMids ? u8 (". Centra el bajo y el bombo (paneo en C).") : u8 (". Revisa los paneos.")));
    }

    std::stable_sort (out.begin(), out.end(), [] (const Advice& x, const Advice& y) { return x.level > y.level; });
    if (out.size() > 3) out.resize (3);

    if (out.empty())
    {
        if (s[full].width < 0.03f)
            add (Advice::info, -1, u8 ("Tu mezcla está casi en mono"),
                 u8 ("Todo al centro: en fase, pero sin amplitud. Para más espacio, abre un poco los medios altos y agudos "
                     "(guitarras dobladas, coros, reverb). Los subs y medios bajos, al centro."));
        else
            add (Advice::good, -1, u8 ("Todo en fase"),
                 u8 ("Graves firmes en el centro, buena amplitud arriba, y la mezcla aguanta en mono. ¡Bien!"));
    }
    return out;
}
} // namespace lph
