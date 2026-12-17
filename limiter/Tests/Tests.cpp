// LACH Wall tests.
//   LACHWallTests                       -> runs every check (exit code = failures)
//   LACHWallTests shot.png              -> also renders the interface (and shot-ayuda.png via LACH_HELP_SHOT)
//   LACHWallTests render in.wav out.wav [mode 0-3] [driveDb] [clip 0-1] [body 0-1] [ceilingDb] [os 0-3] [graves 0-1] [releaseMs] [lookaheadMs]
//                                       -> processes a WAV file (for listening tests)
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include <random>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}
juce::String f2 (double v) { return juce::String (v, 2); }

constexpr double sr = 48000.0;

/** Independent true-peak measurement for the checks: 16x interpolation with a long Kaiser-windowed
    sinc (beta 12, +-64 samples, each phase normalised), much finer than the plugin's own detector
    and checked against scipy's resample_poly. */
double truePeakDb (const std::vector<float>& x)
{
    constexpr int up = 16, half = 64;
    auto bessel0 = [] (double v) { double s = 1.0, t = 1.0; for (int k = 1; k < 40; ++k) { t *= (v / (2.0 * k)) * (v / (2.0 * k)); s += t; } return s; };
    std::vector<double> k ((size_t) (2 * half * up + 1));
    for (size_t i = 0; i < k.size(); ++i)
    {
        const double t = ((double) i - half * up) / up;
        const double sinc = std::abs (t) < 1e-12 ? 1.0 : std::sin (lwall::pi * t) / (lwall::pi * t);
        const double r = t / half;
        k[i] = sinc * bessel0 (12.0 * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (12.0);
    }
    for (int p = 1; p < up; ++p)
    {
        double s = 0.0;
        for (int j = -half + 1; j <= half; ++j) s += k[(size_t) ((-j) * up + p + half * up)];
        for (int j = -half + 1; j <= half; ++j) k[(size_t) ((-j) * up + p + half * up)] /= s;
    }
    double peak = 0.0;
    const int n = (int) x.size();
    // The first and last 100 ms are skipped: a signal cut off abruptly at the end of a test buffer
    // makes interpolation ring there, which is not a real peak (in a song the audio goes on).
    const int edge = std::min (n / 4, (int) (sr * 0.1));
    for (int i = edge; i < n - edge; ++i)
    {
        peak = std::max (peak, (double) std::abs (x[(size_t) i]));
        // Only interpolate around loud samples (fast enough for long signals).
        if (std::abs (x[(size_t) i]) < 0.5f) continue;
        for (int p = 1; p < up; ++p)
        {
            double acc = 0.0;
            for (int j = -half + 1; j <= half; ++j)
            {
                const int idx = i + j;
                if (idx < 0 || idx >= n) continue;
                acc += x[(size_t) idx] * k[(size_t) ((-j) * up + p + half * up)];
            }
            peak = std::max (peak, std::abs (acc));
        }
    }
    return 20.0 * std::log10 (std::max (peak, 1e-12));
}

/** What a standard meter (ITU-R BS.1770-4, 4x, 12 taps per phase) reads: this is how Spotify,
    Apple and YouTube measure true peak. */
double bs1770PeakDb (const std::vector<float>& x)
{
    lwall::TruePeakDetector d (12);
    float pk = 0.0f;
    // A 4x reading = every second point of the 8x detector.
    for (float v : x) pk = std::max (pk, d.process (v));
    return lwall::gainToDb (pk);
}

std::unique_ptr<WallProcessor> fresh (std::function<void (WallProcessor&)> setup = {})
{
    auto p = std::make_unique<WallProcessor>();
    if (setup) setup (*p);
    p->setRateAndBufferSizeDetails (sr, 512);
    p->prepareToPlay (sr, 512);
    return p;
}

void setParam (WallProcessor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

/** Runs a stereo signal through, returns the output (same length, still delayed). */
void run (WallProcessor& p, const std::vector<float>& inL, const std::vector<float>& inR, std::vector<float>& outL, std::vector<float>& outR, int block = 512)
{
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    const int total = (int) inL.size();
    outL.assign ((size_t) total, 0.0f); outR.assign ((size_t) total, 0.0f);
    for (int done = 0; done < total; done += block)
    {
        const int n = std::min (block, total - done);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i) { buf.setSample (0, i, inL[(size_t) (done + i)]); buf.setSample (1, i, inR[(size_t) (done + i)]); }
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i) { outL[(size_t) (done + i)] = buf.getSample (0, i); outR[(size_t) (done + i)] = buf.getSample (1, i); }
    }
}

// ---- test signals ----------------------------------------------------------------------------
std::vector<float> sweep (double seconds, double amp)
{
    std::vector<float> s ((size_t) (seconds * sr));
    const double f0 = 20.0, f1 = 20000.0, k = std::log (f1 / f0);
    for (size_t i = 0; i < s.size(); ++i)
    {
        const double t = (double) i / sr;
        s[i] = (float) (amp * std::sin (2.0 * lwall::pi * f0 * seconds / k * (std::exp (t / seconds * k) - 1.0)));
    }
    return s;
}

/** Hard transients: clicks, decaying noise "snares" and pitched "kicks". */
std::vector<float> transients (double seconds, double amp, unsigned seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    std::vector<float> s ((size_t) (seconds * sr), 0.0f);
    const int step = (int) (sr * 0.25);
    for (size_t start = 0, hit = 0; start < s.size(); start += (size_t) step, ++hit)
    {
        for (int i = 0; i < (int) (sr * 0.2) && start + (size_t) i < s.size(); ++i)
        {
            const double t = i / sr;
            double v;
            if (hit % 4 == 0) v = std::sin (2.0 * lwall::pi * (50.0 + 120.0 * std::exp (-t * 30.0)) * t) * std::exp (-t * 8.0);
            else if (hit % 4 == 2) v = u (rng) * std::exp (-t * 25.0);
            else v = i == 0 ? 1.0 : (i == 1 ? -1.0 : 0.0);
            s[start + (size_t) i] += (float) (amp * v);
        }
    }
    return s;
}

/** The classic inter-sample peak trap: fs/4 sine at 45 degrees (samples at 0.707, real peak 1.0),
    plus near-Nyquist square-ish bursts. */
std::vector<float> ispTrap (double seconds, double amp)
{
    std::vector<float> s ((size_t) (seconds * sr), 0.0f);
    for (size_t i = 0; i < s.size(); ++i)
    {
        const double t = (double) i / sr;
        const bool burst = std::fmod (t, 0.5) < 0.2;
        double v = std::sin (2.0 * lwall::pi * (sr / 4.0) * t + lwall::pi / 4.0);
        if (! burst) v = (std::fmod (t * 11025.0, 1.0) < 0.5 ? 1.0 : -1.0) * 0.8;
        s[i] = (float) (amp * v);
    }
    return s;
}

/** A small "song": kick, snare, hats, a sub bass and a chord pad, wide stereo. */
void songLike (double seconds, std::vector<float>& L, std::vector<float>& R)
{
    std::mt19937 rng (7);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    const size_t n = (size_t) (seconds * sr);
    L.assign (n, 0.0f); R.assign (n, 0.0f);
    const double beat = 60.0 / 100.0;
    const double chordHz[4][3] = { { 220.0, 277.18, 329.63 }, { 196.0, 246.94, 293.66 }, { 174.61, 220.0, 261.63 }, { 196.0, 246.94, 329.63 } };
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        const double inBeat = std::fmod (t, beat), bar = std::floor (t / (beat * 4.0));
        const int beatNo = (int) std::floor (t / beat) % 4;
        double kick = (beatNo == 0 || beatNo == 2) ? std::sin (2.0 * lwall::pi * (45.0 + 90.0 * std::exp (-inBeat * 35.0)) * inBeat) * std::exp (-inBeat * 6.0) : 0.0;
        double snare = (beatNo == 1 || beatNo == 3) ? (u (rng) * 0.7 + 0.3 * std::sin (2.0 * lwall::pi * 190.0 * inBeat)) * std::exp (-inBeat * 18.0) : 0.0;
        const double eighth = std::fmod (t, beat * 0.5);
        double hat = u (rng) * std::exp (-eighth * 60.0) * 0.25;
        const auto& ch = chordHz[(int) bar % 4];
        double bass = std::sin (2.0 * lwall::pi * ch[0] * 0.25 * t) * 0.55;
        double padL = 0.0, padR = 0.0;
        for (int k = 0; k < 3; ++k)
        {
            padL += std::sin (2.0 * lwall::pi * ch[k] * 1.003 * t) * 0.09;
            padR += std::sin (2.0 * lwall::pi * ch[k] * 0.997 * t + 0.6) * 0.09;
        }
        const double mono = kick * 0.9 + snare * 0.5 + bass;
        L[i] = (float) ((mono + padL + hat * 0.6) * 0.5);
        R[i] = (float) ((mono + padR + hat * 1.0) * 0.5);
    }
}

// ---- checks --------------------------------------------------------------------------------
void testDetector()
{
    std::cout << "Detector de true peak" << std::endl;
    lwall::TruePeakDetector d;
    float sampleMax = 0.0f, tpMax = 0.0f;
    for (int i = 0; i < 4800; ++i)
    {
        const float x = (float) std::sin (2.0 * lwall::pi * 0.25 * i + lwall::pi / 4.0);
        sampleMax = std::max (sampleMax, std::abs (x));
        tpMax = std::max (tpMax, d.process (x));
    }
    check (std::abs (lwall::gainToDb (sampleMax) + 3.01f) < 0.05f, "fs/4 a 45 grados: las muestras marcan " + f2 (lwall::gainToDb (sampleMax)) + " dB");
    check (std::abs (lwall::gainToDb (tpMax)) < 0.15f, "... pero el true peak real (0 dB) se detecta: " + f2 (lwall::gainToDb (tpMax)) + " dBTP");
}

void testLoudness()
{
    std::cout << "Medidor LUFS (EBU Tech 3341)" << std::endl;
    lwall::LoudnessMeter m;
    m.prepare (sr);
    const float a = lwall::dbToGain (-23.0f);
    for (int i = 0; i < (int) (sr * 20); ++i)
    {
        const float x = a * (float) std::sin (2.0 * lwall::pi * 1000.0 * i / sr);
        m.process (x, x);
    }
    check (std::abs (m.momentary + 23.0f) < 0.1f, "Seno 1 kHz a -23 dBFS en L y R: momentáneo " + f2 (m.momentary) + " LUFS (debe ser -23)");
    check (std::abs (m.shortTerm + 23.0f) < 0.1f, "corto " + f2 (m.shortTerm) + " LUFS");
    check (std::abs (m.integrated + 23.0f) < 0.1f, "integrado " + f2 (m.integrated) + " LUFS");
}

void testTransparentWhenQuiet()
{
    std::cout << "Por debajo del techo no toca nada" << std::endl;
    auto p = fresh ([] (WallProcessor& w) { setParam (w, "os", 0); setParam (w, "lowprot", 0.0f); setParam (w, "ceiling", 0.0f); });
    const int lat = p->getLatencySamples();
    check (lat > 0 && lat < 700, "Latencia reportada: " + juce::String (lat) + " muestras (" + f2 (lat * 1000.0 / sr) + " ms)");
    std::vector<float> L ((size_t) (sr * 2)), R (L.size()), oL, oR;
    std::mt19937 rng (3);
    std::normal_distribution<float> g (0.0f, 0.05f);
    for (size_t i = 0; i < L.size(); ++i) { L[i] = g (rng); R[i] = g (rng); }
    run (*p, L, R, oL, oR);
    double err = 0.0;
    for (size_t i = (size_t) lat; i < L.size(); ++i)
        err = std::max ({ err, (double) std::abs (oL[i] - L[i - (size_t) lat]), (double) std::abs (oR[i] - R[i - (size_t) lat]) });
    check (err < 1.0e-5, "Salida = entrada retrasada exactamente la latencia (error máx " + juce::String (err, 8) + ")");
}

void testDeltaNull()
{
    std::cout << "DELTA" << std::endl;
    auto p = fresh ([] (WallProcessor& w) { setParam (w, "os", 0); setParam (w, "delta", 1.0f); setParam (w, "lowprot", 0.0f); });
    std::vector<float> L ((size_t) (sr * 2)), R (L.size()), oL, oR;
    for (size_t i = 0; i < L.size(); ++i) L[i] = R[i] = 0.1f * (float) std::sin (2.0 * lwall::pi * 440.0 * (double) i / sr);
    run (*p, L, R, oL, oR);
    float mx = 0.0f;
    for (size_t i = (size_t) sr; i < oL.size(); ++i) mx = std::max (mx, std::abs (oL[i]));
    check (mx < 1.0e-5f, "Sin limitar, DELTA es silencio (máx " + juce::String (mx, 8) + ")");
}

void testCeiling()
{
    std::cout << "El techo nunca se pasa (true peak medido aparte, 16x)" << std::endl;
    std::vector<float> songL, songR;
    songLike (8.0, songL, songR);
    struct Sig { const char* name; std::vector<float> l, r; };
    std::vector<Sig> sigs;
    { auto s = sweep (6.0, 1.0); sigs.push_back ({ "barrido 20 Hz-20 kHz", s, s }); }
    sigs.push_back ({ "golpes (bombo, ruido, clics)", transients (4.0, 1.0, 1), transients (4.0, 1.0, 2) });
    { auto s = ispTrap (3.0, 1.0); auto r = s; for (auto& v : r) v = -v; sigs.push_back ({ "trampa de picos entre muestras", s, r }); }
    sigs.push_back ({ "mini canción", songL, songR });

    const char* modeNames[] = { "Limpio", "Golpe", "Fuerte", "Suave" };
    double worstMeter = -100.0, worstIdeal = -100.0, worstIdeal1x = -100.0;
    int worstHits = 0;
    for (int mode = 0; mode < 4; ++mode)
        for (int osi : { 0, 2 })
            for (float clip : { 0.0f, 0.6f })
                for (auto& s : sigs)
                {
                    auto p = fresh ([&] (WallProcessor& w)
                    {
                        setParam (w, "mode", (float) mode); setParam (w, "os", (float) osi); setParam (w, "clip", clip);
                        setParam (w, "drive", 12.0f); setParam (w, "ceiling", -1.0f); setParam (w, "body", 0.5f);
                    });
                    std::vector<float> oL, oR;
                    run (*p, s.l, s.r, oL, oR, 480);
                    const double meter = std::max (bs1770PeakDb (oL), bs1770PeakDb (oR));
                    const double ideal = std::max (truePeakDb (oL), truePeakDb (oR));
                    worstHits = std::max (worstHits, p->engine.meters.safetyHits.load());
                    worstMeter = std::max (worstMeter, meter);
                    (osi == 0 ? worstIdeal1x : worstIdeal) = std::max (osi == 0 ? worstIdeal1x : worstIdeal, ideal);
                    if (ideal > -0.97)
                        check (false, juce::String (modeNames[mode]) + " OS " + juce::String (1 << osi) + "x clip " + f2 (clip) + ", " + s.name + ": " + f2 (ideal) + " dBTP");
                }
    check (worstIdeal <= -0.97 && worstIdeal1x <= -0.97, "Peor de 64 casos (4 modos x 1x/4x x clip x 4 señales, +12 dB de ganancia), reconstrucción ideal 16x: "
           + f2 (juce::jmax (worstIdeal, worstIdeal1x)) + " dBTP con techo -1,0");
    std::cout << "         (un medidor BS.1770 de 4x lee como máximo " << f2 (worstMeter) << " dBTP; la última seguridad tocó " << worstHits << " muestras)" << std::endl;
}

void testCpu()
{
    std::cout << "CPU" << std::endl;
    std::vector<float> L, R, oL, oR;
    songLike (20.0, L, R);
    for (int osi : { 2, 3 })
    {
        auto p = fresh ([&] (WallProcessor& w) { setParam (w, "os", (float) osi); setParam (w, "clip", 0.5f); setParam (w, "drive", 8.0f); setParam (w, "body", 0.5f); });
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (*p, L, R, oL, oR);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const double load = ms / 20000.0 * 100.0;
        check (load < 20.0, "Oversampling " + juce::String (1 << osi) + "x: 20 s de audio en " + juce::String (ms, 0) + " ms = " + f2 (load) + " % de un núcleo");
    }
}

void testGainReductionAndLoudness()
{
    std::cout << "Sube el volumen de verdad" << std::endl;
    std::vector<float> L, R, oL, oR;
    songLike (12.0, L, R);
    for (int mode = 0; mode < 4; ++mode)
    {
        auto p = fresh ([&] (WallProcessor& w) { setParam (w, "mode", (float) mode); setParam (w, "drive", 8.0f); });
        run (*p, L, R, oL, oR);
        auto& m = p->engine.meters;
        std::cout << "         modo " << mode << ": entrada " << f2 (m.inShortTerm.load()) << " LUFS -> salida " << f2 (m.integrated.load())
                  << " LUFS integrado, GR máx " << f2 (m.grMaxDb.load()) << " dB" << std::endl;
        check (m.integrated.load() > m.inShortTerm.load() + 4.0f, juce::String ("Modo ") + juce::String (mode) + ": más fuerte que la entrada");
    }
}


/** LEO's rule: a change must survive loading and editing while audio plays. Creates the plugin and
    its window, then plays a song while every control is moved between blocks of random sizes,
    switches sample rate, and checks the output stays finite and under the ceiling. */
void testLoadAndEdit()
{
    std::cout << "Cargar y editar mientras suena" << std::endl;
    std::mt19937 rng (11);
    std::vector<float> L, R;
    songLike (12.0, L, R);
    bool finite = true;
    float worst = 0.0f;
    for (double rate : { 48000.0, 44100.0, 96000.0 })
    {
        WallProcessor p;
        p.setRateAndBufferSizeDetails (rate, 1024);
        p.prepareToPlay (rate, 1024);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        setParam (p, "ceiling", -1.0f);
        juce::AudioBuffer<float> buf (2, 1024);
        juce::MidiBuffer midi;
        std::uniform_int_distribution<int> blk (1, 1024), pick (0, 9);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        size_t pos = 0;
        int blocks = 0;
        while (pos < L.size())
        {
            const int n = (int) std::min ((size_t) blk (rng), L.size() - pos);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, L[pos + (size_t) i] * 2.0f); buf.setSample (1, i, R[pos + (size_t) i] * 2.0f); }
            if (++blocks % 7 == 0)
            {
                switch (pick (rng))
                {
                    case 0: setParam (p, "mode", (float) (int) (u (rng) * 3.99f)); break;
                    case 1: setParam (p, "drive", u (rng) * 18.0f); break;
                    case 2: setParam (p, "os", (float) (int) (u (rng) * 3.99f)); break;
                    case 3: setParam (p, "release", 5.0f + u (rng) * 500.0f); break;
                    case 4: setParam (p, "look", 0.5f + u (rng) * 9.5f); break;
                    case 5: setParam (p, "lowprot", u (rng)); break;
                    case 6: setParam (p, "clip", u (rng)); break;
                    case 7: setParam (p, "lowlat", u (rng) > 0.5f ? 1.0f : 0.0f); break;
                    case 8: setParam (p, "body", u (rng)); break;
                    default: setParam (p, "link", u (rng)); break;
                }
            }
            p.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    const float v = buf.getSample (c, i);
                    if (! std::isfinite (v)) finite = false;
                    worst = std::max (worst, std::abs (v));
                }
            pos += (size_t) n;
        }
        ed.reset();
        p.releaseResources();
    }
    check (finite, "Salida siempre válida (sin NaN) moviendo todos los controles, 3 frecuencias de muestreo");
    check (worst <= lwall::dbToGain (-1.0f) * 1.0001f, "Nunca pasa el techo mientras se edita: pico " + juce::String (lwall::gainToDb (worst), 2) + " dBFS (techo -1)");
}

int renderFile (const juce::StringArray& args)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (args[2])));
    if (reader == nullptr) { std::cerr << "no puedo leer " << args[2] << std::endl; return 1; }
    const int n = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> buf (2, n);
    reader->read (&buf, 0, n, 0, true, true);
    WallProcessor p;
    setParam (p, "mode", args.size() > 4 ? args[4].getFloatValue() : 0.0f);
    setParam (p, "drive", args.size() > 5 ? args[5].getFloatValue() : 6.0f);
    setParam (p, "clip", args.size() > 6 ? args[6].getFloatValue() : 0.0f);
    setParam (p, "body", args.size() > 7 ? args[7].getFloatValue() : 0.0f);
    setParam (p, "ceiling", args.size() > 8 ? args[8].getFloatValue() : -1.0f);
    setParam (p, "os", args.size() > 9 ? args[9].getFloatValue() : 2.0f);
    setParam (p, "lowprot", args.size() > 10 ? args[10].getFloatValue() : 0.3f);
    if (args.size() > 11) setParam (p, "release", args[11].getFloatValue());
    if (args.size() > 12) setParam (p, "look", args[12].getFloatValue());
    const int block = juce::jmax (1, juce::SystemStats::getEnvironmentVariable ("LW_BLOCK", "512").getIntValue());
    for (auto id : { "link", "lowfreq", "lowlat", "match" })
    {
        auto v = juce::SystemStats::getEnvironmentVariable ("LW_" + juce::String (id).toUpperCase(), {});
        if (v.isNotEmpty()) setParam (p, id, v.getFloatValue());
    }
    p.setRateAndBufferSizeDetails (reader->sampleRate, block);
    p.prepareToPlay (reader->sampleRate, block);
    const int lat = p.getLatencySamples();
    juce::AudioBuffer<float> out (2, n + lat);
    out.clear();
    std::vector<float> l ((size_t) (n + lat), 0.0f), r ((size_t) (n + lat), 0.0f), ol, orr;
    for (int i = 0; i < n; ++i) { l[(size_t) i] = buf.getSample (0, i); r[(size_t) i] = buf.getSample (1, i); }
    run (p, l, r, ol, orr, block);
    juce::AudioBuffer<float> res (2, n);
    for (int i = 0; i < n; ++i) { res.setSample (0, i, ol[(size_t) (i + lat)]); res.setSample (1, i, orr[(size_t) (i + lat)]); }
    juce::File dst (args[3]);
    dst.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (dst), reader->sampleRate, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (res, 0, n);
    auto& m = p.engine.meters;
    std::cout << "entrada " << f2 (m.inShortTerm.load()) << " LUFS(3s) -> salida " << f2 (m.integrated.load()) << " LUFS integrado, true peak "
              << f2 (std::max (truePeakDb (ol), truePeakDb (orr))) << " dBTP, GR máx " << f2 (m.grMaxDb.load()) << " dB, seguridad " << m.safetyHits.load() << std::endl;
    return 0;
}

void renderShot (const juce::File& file)
{
    auto p = fresh ([] (WallProcessor& w) { setParam (w, "drive", 7.0f); setParam (w, "clip", 0.3f); setParam (w, "body", 0.25f); setParam (w, "mode", 1.0f); });
    std::vector<float> L, R, oL, oR;
    songLike (10.0, L, R);
    run (*p, L, R, oL, oR);
    WallEditor ed (*p);
    ed.setSize (WallEditor::baseWidth, WallEditor::baseHeight);
    for (int i = 0; i < 3; ++i)
    {
        // Feed a little more so the scrolling screen fills up, then refresh the interface.
        std::vector<float> l2 (L.begin(), L.begin() + (std::ptrdiff_t) (sr * 3)), r2 (R.begin(), R.begin() + (std::ptrdiff_t) (sr * 3));
        run (*p, l2, r2, oL, oR);
        if (auto* panel = dynamic_cast<WallPanel*> (ed.getChildComponent (0))) panel->refreshNow();
    }
    auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
    file.deleteFile();
    juce::FileOutputStream os (file);
    juce::PNGImageFormat png;
    png.writeImageToStream (img, os);
    std::cout << "Imagen: " << file.getFullPathName() << std::endl;
    lach::saveHelpSnapshot (ed, file.getSiblingFile (file.getFileNameWithoutExtension() + "-ayuda.png"));
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::StringArray args;
    for (int i = 0; i < argc; ++i) args.add (juce::String::fromUTF8 (argv[i]));
    if (args.size() >= 4 && args[1] == "render") return renderFile (args);

    testDetector();
    testLoudness();
    testTransparentWhenQuiet();
    testDeltaNull();
    testCeiling();
    testGainReductionAndLoudness();
    testLoadAndEdit();
    testCpu();
    if (args.size() >= 2 && args[1].endsWithIgnoreCase (".png")) renderShot (juce::File::getCurrentWorkingDirectory().getChildFile (args[1]));
    std::cout << (failures == 0 ? "TODO BIEN" : juce::String (failures) + " FALLAS") << std::endl;
    return failures;
}
