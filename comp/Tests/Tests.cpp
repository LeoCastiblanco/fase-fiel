// LACH Comp tests.
//   LACHCompTests            -> runs every check (exit code = failures)
//   LACHCompTests shot.png   -> also renders the interface (+ shot-ayuda.png and one picture per listen mode)
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <iostream>
#include <random>

namespace
{
using lach::u8;
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what.toRawUTF8() << std::endl;
    if (! ok) ++failures;
}
juce::String f2 (double v) { return juce::String (v, 2); }
constexpr double sr = 48000.0;

std::unique_ptr<CompProcessor> fresh (double rate = sr, int block = 512)
{
    auto p = std::make_unique<CompProcessor>();
    p->setPlayConfigDetails (2, 2, rate, block);
    p->prepareToPlay (rate, block);
    return p;
}

void setParam (CompProcessor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

void run (CompProcessor& p, const std::vector<float>& inL, const std::vector<float>& inR,
          std::vector<float>& outL, std::vector<float>& outR, int block = 512)
{
    const int n = (int) inL.size();
    outL.resize ((size_t) n); outR.resize ((size_t) n);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = std::min (block, n - pos);
        buf.setSize (2, len, false, false, true);
        buf.copyFrom (0, 0, inL.data() + pos, len);
        buf.copyFrom (1, 0, inR.data() + pos, len);
        p.processBlock (buf, midi);
        std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + len, outL.begin() + pos);
        std::copy (buf.getReadPointer (1), buf.getReadPointer (1) + len, outR.begin() + pos);
    }
}

double rmsDb (const std::vector<float>& x, size_t from = 0)
{
    double s = 0; size_t n = 0;
    for (size_t i = from; i < x.size(); ++i) { s += (double) x[i] * x[i]; ++n; }
    return 10.0 * std::log10 (std::max (1.0e-20, s / (double) std::max<size_t> (1, n)));
}
double peakDb (const std::vector<float>& x, size_t from = 0)
{
    float m = 0; for (size_t i = from; i < x.size(); ++i) m = std::max (m, std::abs (x[i]));
    return 20.0 * std::log10 (std::max (1.0e-10f, m));
}
bool allFinite (const std::vector<float>& x) { for (auto v : x) if (! std::isfinite (v)) return false; return true; }

void sine (double seconds, double freq, float amp, std::vector<float>& L, std::vector<float>& R)
{
    const auto n = (size_t) (seconds * sr);
    L.resize (n); R.resize (n);
    for (size_t i = 0; i < n; ++i) L[i] = R[i] = amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * (double) i / sr);
}

/** Kick-like hits (fast attack, decaying) on a quieter bed: a song-ish signal. */
void drums (double seconds, std::vector<float>& L, std::vector<float>& R, unsigned seed = 1)
{
    const auto n = (size_t) (seconds * sr);
    L.assign (n, 0.0f); R.assign (n, 0.0f);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const size_t beat = (size_t) (sr * 0.5);
    for (size_t i = 0; i < n; ++i)
    {
        const size_t t = i % beat;
        const float env = std::exp (-(float) t / (float) (sr * 0.08));
        const float hit = 0.9f * env * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 60.0 * (double) t / sr)
                        + 0.3f * std::exp (-(float) t / (float) (sr * 0.004)) * u (rng);
        const float bed = 0.06f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * (double) i / sr) + 0.02f * u (rng);
        L[i] = hit + bed; R[i] = hit * 0.95f + bed;
    }
}

void testCurve()
{
    std::cout << "Curva" << std::endl;
    check (std::abs (lcomp::staticGr (-8.0f, -20.0f, 4.0f, 0.0f) + 9.0f) < 1e-4f, "12 dB sobre el threshold a 4:1 baja 9 dB");
    check (lcomp::staticGr (-30.0f, -20.0f, 4.0f, 6.0f) == 0.0f, "debajo del threshold no toca nada");
    const float atThr = lcomp::staticGr (-20.0f, -20.0f, 4.0f, 6.0f);
    check (atThr < 0.0f && atThr > -1.0f, "con knee ya empieza suave justo en el threshold (" + f2 (atThr) + " dB)");
}

void testSteadyLevel()
{
    std::cout << "Nivel con un tono" << std::endl;
    auto p = fresh();
    setParam (*p, "thr", -18.0f); setParam (*p, "ratio", 4.0f); setParam (*p, "knee", 0.0f);
    setParam (*p, "attack", 1.0f); setParam (*p, "release", 100.0f); setParam (*p, "detect", 1.0f);
    std::vector<float> L, R, oL, oR;
    sine (2.0, 1000.0, lcomp::dbToGain (-6.0f), L, R);
    run (*p, L, R, oL, oR);
    const double pk = peakDb (oL, (size_t) sr);
    check (std::abs (pk - -15.0) < 0.8, "tono a -6 dB, threshold -18, 4:1 -> sale cerca de -15 dB (" + f2 (pk) + ")");
}

void testTransparent()
{
    std::cout << "Transparente debajo del threshold" << std::endl;
    auto p = fresh();
    setParam (*p, "thr", 0.0f);
    std::vector<float> L, R, oL, oR;
    sine (1.0, 440.0, 0.25f, L, R);
    run (*p, L, R, oL, oR);
    float d = 0; for (size_t i = 0; i < L.size(); ++i) d = std::max (d, std::abs (oL[i] - L[i]));
    check (d < 1.0e-5f, "sale idéntico a lo que entra (diferencia " + juce::String (d, 7) + ")");
}

double listenLevel (int mode, std::function<void (CompProcessor&)> setup, unsigned seed = 1, bool autoGain = false)
{
    auto p = fresh();
    p->engine.listenAutoGain = autoGain;
    setParam (*p, "thr", -24.0f); setParam (*p, "ratio", 4.0f); setParam (*p, "attack", 10.0f); setParam (*p, "release", 120.0f);
    if (setup) setup (*p);
    setParam (*p, "listen", (float) mode);
    std::vector<float> L, R, oL, oR;
    drums (4.0, L, R, seed);
    run (*p, L, R, oL, oR);
    if (! allFinite (oL) || ! allFinite (oR)) return 999.0;
    return rmsDb (oL, (size_t) sr);
}

void testListen()
{
    std::cout << u8 ("Audífonos (escuchar solo una perilla)") << std::endl;
    const double normal = listenLevel (lcomp::Off, nullptr);
    for (int m = 1; m < lcomp::numListen; ++m)
    {
        const double l = listenLevel (m, nullptr);
        check (l < 900.0 && l < normal + 12.0, "modo " + juce::String (m) + " suena y es estable (" + f2 (l) + " dB)");
    }
    const double todoNone = listenLevel (lcomp::Todo, [] (CompProcessor& p) { setParam (p, "ratio", 1.0f); });
    check (todoNone < -100.0, u8 ("TODO: sin compresión no se oye nada (") + f2 (todoNone) + ")");
    const double attFast = listenLevel (lcomp::Attack, [] (CompProcessor& p) { setParam (p, "attack", 0.05f); });
    const double attSlow = listenLevel (lcomp::Attack, [] (CompProcessor& p) { setParam (p, "attack", 40.0f); });
    check (attSlow > attFast + 15.0, "ATTACK: lento deja pasar mucho más golpe que rápido (" + f2 (attSlow) + " vs " + f2 (attFast) + ")");
    const double r2 = listenLevel (lcomp::Ratio, [] (CompProcessor& p) { setParam (p, "ratio", 2.0f); });
    const double r20 = listenLevel (lcomp::Ratio, [] (CompProcessor& p) { setParam (p, "ratio", 20.0f); });
    check (r2 > r20 + 6.0, "RATIO: 2:1 deja pasar más que 20:1 (" + f2 (r2) + " vs " + f2 (r20) + ")");
    const double relShort = listenLevel (lcomp::Release, [] (CompProcessor& p) { setParam (p, "release", 10.0f); });
    const double relLong = listenLevel (lcomp::Release, [] (CompProcessor& p) { setParam (p, "release", 800.0f); });
    check (relLong > relShort + 6.0, "RELEASE: largo mantiene abajo más que corto (" + f2 (relLong) + " vs " + f2 (relShort) + ")");
    const double k0 = listenLevel (lcomp::Knee, [] (CompProcessor& p) { setParam (p, "knee", 0.0f); });
    check (k0 < -100.0, "KNEE: con knee 0 no hay diferencia (" + f2 (k0) + ")");
    const double mix1 = listenLevel (lcomp::Mix, nullptr);
    const double mix50 = listenLevel (lcomp::Mix, [] (CompProcessor& p) { setParam (p, "mix", 0.5f); });
    check (mix1 < -100.0 && mix50 > -40.0, "MIX: a 100 % no devuelve original, a 50 % sí (" + f2 (mix50) + ")");
    const double look0 = listenLevel (lcomp::Look, nullptr);
    check (look0 < -100.0, "LOOKAHEAD: en 0 ms no hay diferencia (" + f2 (look0) + ")");
    // Auto-gain per knob: even an extreme setting plays near the normal volume, never louder.
    {
        const double fastRaw = attFast;
        const double fastAg = listenLevel (lcomp::Attack, [] (CompProcessor& p) { setParam (p, "attack", 0.05f); }, 1, true);
        const double r20Ag = listenLevel (lcomp::Ratio, [] (CompProcessor& p) { setParam (p, "ratio", 20.0f); }, 1, true);
        const double todoAg = listenLevel (lcomp::Todo, nullptr, 1, true);
        check (fastAg > fastRaw + 20.0 && fastAg < normal + 3.0 && fastAg > normal - 10.0,
               u8 ("AUTO-GAIN audífonos: ATTACK exagerado se sube solo (") + f2 (fastRaw) + " -> " + f2 (fastAg) + ", normal " + f2 (normal) + ")");
        check (std::abs (r20Ag - normal) < 6.0 && std::abs (todoAg - normal) < 6.0,
               u8 ("AUTO-GAIN audífonos: RATIO 20:1 y TODO suenan cerca del volumen normal (") + f2 (r20Ag) + ", " + f2 (todoAg) + ")");
        const double noneAg = listenLevel (lcomp::Todo, [] (CompProcessor& p) { setParam (p, "ratio", 1.0f); }, 1, true);
        check (noneAg < -100.0, u8 ("AUTO-GAIN no sube ruido cuando no hay nada que escuchar (") + f2 (noneAg) + ")");
    }
    // OUTPUT: level matched to the input.
    {
        auto p = fresh();
        setParam (*p, "thr", -30.0f); setParam (*p, "ratio", 6.0f); setParam (*p, "out", 12.0f); setParam (*p, "listen", (float) lcomp::Output);
        std::vector<float> L, R, oL, oR;
        drums (6.0, L, R);
        run (*p, L, R, oL, oR);
        const double d = rmsDb (oL, (size_t) (sr * 3)) - rmsDb (L, (size_t) (sr * 3));
        check (std::abs (d) < 1.5, "OUTPUT: escucha igualada suena al mismo volumen que entra (" + f2 (d) + " dB)");
    }
}

void testLookahead()
{
    std::cout << "Lookahead" << std::endl;
    auto p = fresh();
    setParam (*p, "look", 5.0f);
    setParam (*p, "thr", 0.0f);
    std::vector<float> L (4800, 0.0f), R, oL, oR;
    L[100] = 0.5f; R = L;
    run (*p, L, R, oL, oR);
    p->refreshLatency();
    check (p->getLatencySamples() == 240, "5 ms = 240 muestras de latencia reportadas (" + juce::String (p->getLatencySamples()) + ")");
    check (std::abs (oL[340] - 0.5f) < 1.0e-5f, "el audio sale retrasado exactamente esa latencia");
}

/** The regression test LEO asked for: load the plugin, play audio and edit everything while it plays. */
void testLoadAndEdit()
{
    std::cout << u8 ("Prueba de carga y edición con audio") << std::endl;
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    bool ok = true;
    double worst = -200.0;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        auto p = std::make_unique<CompProcessor>();
        p->setPlayConfigDetails (2, 2, rate, 512);
        p->prepareToPlay (rate, 512);
        CompEditor ed (*p); // editor open while it plays, like in Ableton
        ed.setSize (CompEditor::baseWidth, CompEditor::baseHeight);
        std::vector<float> L, R;
        drums (6.0, L, R, (unsigned) rate);
        juce::AudioBuffer<float> buf (2, 2048);
        juce::MidiBuffer midi;
        size_t pos = 0;
        int blocks = 0;
        while (pos < L.size())
        {
            const int len = std::min ((int) (L.size() - pos), 1 + (int) (u (rng) * 2047.0f)); // odd block sizes too
            buf.setSize (2, len, false, false, true);
            buf.copyFrom (0, 0, L.data() + pos, len);
            buf.copyFrom (1, 0, R.data() + pos, len);
            if (++blocks % 3 == 0)
                for (auto* prm : p->getParameters())
                    if (u (rng) < 0.3f) prm->setValueNotifyingHost (u (rng));
            p->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < len; ++i)
                {
                    const float v = buf.getSample (c, i);
                    if (! std::isfinite (v)) ok = false;
                    worst = std::max (worst, 20.0 * std::log10 (std::max (1.0e-10, (double) std::abs (v))));
                }
            if (blocks % 8 == 0)
                if (auto* panel = dynamic_cast<CompPanel*> (ed.getChildComponent (0))) panel->refreshNow();
            pos += (size_t) len;
        }
        p->refreshLatency();
        // Save and load the session.
        juce::MemoryBlock state;
        p->getStateInformation (state);
        auto q = fresh (rate);
        q->setStateInformation (state.getData(), (int) state.getSize());
        bool same = true;
        for (int i = 0; i < p->getParameters().size(); ++i)
            if (p->getParameters()[i]->getCurrentValueAsText() != q->getParameters()[i]->getCurrentValueAsText())
            {
                same = false;
                std::cout << "    distinto: " << p->getParameters()[i]->getName (40) << " " << p->getParameters()[i]->getValue() << " / " << q->getParameters()[i]->getValue() << std::endl;
            }
        check (same, "guardar y abrir la sesión devuelve todo igual (" + juce::String ((int) rate) + " Hz)");
        ed.createComponentSnapshot (ed.getLocalBounds()); // draws every screen once
    }
    check (ok, u8 ("tocando audio y moviendo todas las perillas, audífonos y menús: nunca da NaN"));
    check (worst < 40.0, "nunca explota de volumen (pico máximo " + f2 (worst) + " dB, con OUTPUT +24 posible)");
    // Mono track.
    {
        auto p = std::make_unique<CompProcessor>();
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
        mono.inputBuses.add (juce::AudioChannelSet::disabled());
        const bool accepted = p->setBusesLayout (mono);
        p->prepareToPlay (sr, 256);
        juce::AudioBuffer<float> b (1, 256);
        juce::MidiBuffer m;
        for (int i = 0; i < 256; ++i) b.setSample (0, i, 0.8f * std::sin ((float) i * 0.1f));
        for (int k = 0; k < 50; ++k) p->processBlock (b, m);
        check (accepted && std::isfinite (b.getSample (0, 100)), "funciona en pistas mono");
    }
    // External sidechain: the compressor reacts to the other track.
    {
        auto p = std::make_unique<CompProcessor>();
        auto layout = p->getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        const bool accepted = p->setBusesLayout (layout);
        p->prepareToPlay (sr, 512);
        setParam (*p, "scext", 1.0f); setParam (*p, "thr", -30.0f); setParam (*p, "ratio", 10.0f);
        juce::AudioBuffer<float> b (4, 512);
        juce::MidiBuffer m;
        double lastOut = 0;
        for (int k = 0; k < 100; ++k)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float s = 0.1f * std::sin ((float) (k * 512 + i) * 0.05f);
                b.setSample (0, i, s); b.setSample (1, i, s);
                b.setSample (2, i, 0.9f); b.setSample (3, i, 0.9f); // loud sidechain
            }
            p->processBlock (b, m);
            lastOut = b.getMagnitude (0, 0, 512);
        }
        check (accepted && lastOut < 0.05, "SIDECHAIN EXTERNO: la otra pista hace bajar esta (" + f2 (lastOut) + ")");
    }
}

void testCpu()
{
    std::cout << "CPU" << std::endl;
    auto p = fresh();
    setParam (*p, "listen", (float) lcomp::Attack);
    setParam (*p, "detect", 1.0f);
    std::vector<float> L, R, oL, oR;
    drums (30.0, L, R);
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    run (*p, L, R, oL, oR);
    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    check (ms < 3000.0, "30 s de audio estéreo (con audífonos) en " + f2 (ms) + " ms");
}

void testOpticoLocks()
{
    std::cout << u8 ("ÓPTICO (controles bloqueados)") << std::endl;
    std::vector<float> L, R, a1, a2, b1, b2;
    drums (4.0, L, R);
    auto render = [&] (float ratio, float att, float rel, float knee, float look, float hpf, float det, int listen,
                       std::vector<float>& oL, std::vector<float>& oR)
    {
        auto p = fresh();
        setParam (*p, "style", (float) lcomp::Optico); setParam (*p, "thr", -24.0f);
        setParam (*p, "ratio", ratio); setParam (*p, "attack", att); setParam (*p, "release", rel); setParam (*p, "knee", knee);
        setParam (*p, "look", look); setParam (*p, "schpf", hpf); setParam (*p, "detect", det); setParam (*p, "listen", (float) listen);
        p->prepareToPlay (sr, 512);
        run (*p, L, R, oL, oR);
        return p->getLatencySamples();
    };
    const int lat1 = render (2.0f, 1.0f, 50.0f, 0.0f, 0.0f, 20.0f, 0.0f, 0, a1, a2);
    const int lat2 = render (20.0f, 80.0f, 900.0f, 18.0f, 10.0f, 300.0f, 1.0f, lcomp::Ratio, b1, b2);
    float d = 0; for (size_t i = 0; i < a1.size(); ++i) d = std::max (d, std::abs (a1[i] - b1[i]));
    check (d < 1.0e-6f, u8 ("mover RATIO/ATTACK/RELEASE/KNEE/LOOKAHEAD/SC/DETECCIÓN (y sus audífonos) no cambia nada (dif ") + juce::String (d, 8) + ")");
    check (lat1 == 0 && lat2 == 0, u8 ("en ÓPTICO no hay latencia aunque LOOKAHEAD esté subido"));
    check (peakDb (a1, (size_t) sr) < peakDb (L, (size_t) sr) - 2.0, u8 ("THRESHOLD sí comprime en ÓPTICO (") + f2 (peakDb (a1, (size_t) sr)) + " vs " + f2 (peakDb (L, (size_t) sr)) + ")");
    std::vector<float> c1, c2;
    {
        auto p = fresh();
        setParam (*p, "style", (float) lcomp::Optico); setParam (*p, "thr", -24.0f); setParam (*p, "mix", 0.0f);
        run (*p, L, R, c1, c2);
    }
    float dm = 0; for (size_t i = (size_t) sr; i < c1.size(); ++i) dm = std::max (dm, std::abs (c1[i] - L[i]));
    check (dm < 1.0e-4f, u8 ("MIX sí funciona en ÓPTICO (a 0 % sale el original)"));
    // Back to LIMPIO: the user's own values come back.
    auto p = fresh();
    setParam (*p, "style", (float) lcomp::Optico); setParam (*p, "ratio", 20.0f);
    check (std::abs (p->readParams().ratio - lcomp::optico::ratio) < 1e-4f, u8 ("en ÓPTICO la ratio usada es la de la celda"));
    setParam (*p, "style", (float) lcomp::Limpio);
    check (std::abs (p->readParams().ratio - 20.0f) < 1e-3f, u8 ("al volver a LIMPIO vuelve tu ratio (20:1)"));
    // Interface: locked knobs, hover explains, locked listen goes back to normal.
    setParam (*p, "listen", (float) lcomp::Attack);
    setParam (*p, "style", (float) lcomp::Optico);
    CompEditor ed (*p);
    auto* panel = dynamic_cast<CompPanel*> (ed.getChildComponent (0));
    if (panel) panel->refreshNow();
    check ((int) p->apvts.getRawParameterValue ("listen")->load() == 0, u8 ("audífonos de ATTACK se apagan solos al pasar a ÓPTICO"));
    bool reasons = true;
    for (auto* k : { "ratio", "attack", "release", "knee", "look", "schpf", "detect", "scext" })
        if (! lcomp::isLocked (lcomp::Optico, k) || lcomp::lockReason (lcomp::Optico, k) == nullptr) reasons = false;
    check (reasons && ! lcomp::isLocked (lcomp::Optico, "thr") && ! lcomp::isLocked (lcomp::Optico, "mix") && ! lcomp::isLocked (lcomp::Optico, "out"),
           u8 ("cada control bloqueado explica por qué; THRESHOLD, MIX y OUTPUT quedan libres"));
}

void testStyles()
{
    std::cout << u8 ("Estilos: la ratio que pones es la que sale (tono de 1 kHz, threshold -30)") << std::endl;
    auto out = [] (int style, float ratio, float inDb)
    {
        auto p = fresh();
        setParam (*p, "style", (float) style); setParam (*p, "thr", -30.0f); setParam (*p, "ratio", ratio); setParam (*p, "knee", 0.0f);
        std::vector<float> L, R, oL, oR;
        sine (2.0, 1000.0, lcomp::dbToGain (inDb), L, R);
        run (*p, L, R, oL, oR);
        return peakDb (oL, (size_t) (sr * 1.8));
    };
    const char* names[] { "LIMPIO", "VINTAGE", "PUMP" };
    int i = 0;
    for (int st : { (int) lcomp::Limpio, (int) lcomp::Vintage, (int) lcomp::Pump })
    {
        for (float r : { 2.0f, 4.0f, 20.0f })
        {
            const double eff = 10.0 / (out (st, r, -10.0f) - out (st, r, -20.0f));
            check (std::abs (eff - r) < r * 0.1, juce::String (names[i]) + " " + juce::String ((int) r) + ":1 -> " + f2 (eff) + ":1");
        }
        ++i;
    }
    const double opt = 10.0 / (out (lcomp::Optico, 20.0f, -10.0f) - out (lcomp::Optico, 20.0f, -20.0f));
    check (std::abs (opt - 3.0) < 0.3, u8 ("ÓPTICO usa la ratio de la celda, ~3:1 (") + f2 (opt) + ")");
    // VINTAGE: locked like a FET (no knee, lookahead or detector filter).
    auto p = fresh();
    setParam (*p, "style", (float) lcomp::Vintage); setParam (*p, "knee", 18.0f); setParam (*p, "look", 10.0f); setParam (*p, "ratio", 8.0f);
    auto q = p->readParams();
    check (q.kneeDb == lcomp::vintage::kneeDb && q.lookMs == 0.0f && ! q.rms && std::abs (q.ratio - 8.0f) < 1e-3f,
           u8 ("VINTAGE: knee, lookahead y detección fijos; la ratio sigue siendo tuya"));
    bool reasons = true;
    for (auto* k : { "knee", "look", "schpf", "detect", "scext" })
        if (! lcomp::isLocked (lcomp::Vintage, k) || lcomp::lockReason (lcomp::Vintage, k) == nullptr) reasons = false;
    check (reasons && ! lcomp::isLocked (lcomp::Vintage, "ratio") && ! lcomp::isLocked (lcomp::Limpio, "knee") && ! lcomp::isLocked (lcomp::Pump, "knee"),
           u8 ("VINTAGE explica sus candados; LIMPIO y PUMP tienen todo libre"));
}

void renderShot (const juce::File& file)
{
    auto p = fresh();
    setParam (*p, "thr", -24.0f); setParam (*p, "ratio", 4.0f); setParam (*p, "attack", 12.0f); setParam (*p, "knee", 6.0f);
    setParam (*p, "autogain", 1.0f);
    setParam (*p, "listen", (float) lcomp::Attack);
    std::vector<float> L, R, oL, oR;
    drums (9.0, L, R);
    run (*p, L, R, oL, oR);
    CompEditor ed (*p);
    ed.setSize (CompEditor::baseWidth, CompEditor::baseHeight);
    auto* panel = dynamic_cast<CompPanel*> (ed.getChildComponent (0));
    for (int i = 0; i < 3; ++i)
    {
        std::vector<float> l2 (L.begin(), L.begin() + (std::ptrdiff_t) (sr * 3)), r2 (R.begin(), R.begin() + (std::ptrdiff_t) (sr * 3));
        run (*p, l2, r2, oL, oR);
        if (panel) panel->refreshNow();
    }
    auto save = [&] (const juce::File& f)
    {
        auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::cout << "Imagen: " << f.getFullPathName() << std::endl;
    };
    save (file);
    if (panel) { panel->setHoverKey ("release"); save (file.getSiblingFile (file.getFileNameWithoutExtension() + "-hover.png")); }
    if (panel)
    {
        setParam (*p, "style", (float) lcomp::Optico);
        panel->refreshNow();
        panel->setHoverKey ("ratio");
        save (file.getSiblingFile (file.getFileNameWithoutExtension() + "-optico.png"));
        panel->setHoverKey ({});
        setParam (*p, "style", (float) lcomp::Limpio);
        panel->refreshNow();
    }
    // Every hover text must fit in the bar: check the bar shows something for each key.
    bool allKeys = true;
    for (auto& t : lcomp::teachTexts()) if (lcomp::findTeach (t.key) == nullptr) allKeys = false;
    check (allKeys, "cada control tiene su explicación");
    lach::saveHelpSnapshot (ed, file.getSiblingFile (file.getFileNameWithoutExtension() + "-ayuda.png"));
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    testCurve();
    testSteadyLevel();
    testTransparent();
    testListen();
    testLookahead();
    testLoadAndEdit();
    testOpticoLocks();
    testStyles();
    testCpu();
    if (argc >= 2 && juce::String (argv[1]).endsWithIgnoreCase (".png"))
        renderShot (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    std::cout << (failures == 0 ? "TODO BIEN" : juce::String (failures) + " FALLAS") << std::endl;
    return failures;
}
