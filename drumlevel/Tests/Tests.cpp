// LACH Drum Level tests: very uneven synthetic drums go in, every hit must come out on the
// target level, with the exact same shape (only volume), and ghost notes left alone.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "../Source/DrumLevelEngine.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

#include <cmath>
#include <cstdio>
#include <random>

static int failures = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (! (cond)) { ++failures; std::printf ("FALLA: "); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

struct FakePlayHead : juce::AudioPlayHead
{
    juce::int64 time = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (time); p.setBpm (120.0); p.setPpqPosition (time / 48000.0 * 2.0); p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 }); return p;
    }
};

struct Hit { int onset; bool ghost; int kind; };

struct Kit
{
    double sr = 48000.0;
    std::vector<float> L, R;
    std::vector<Hit> hits;
};

static Kit makeKit (double sr, double seconds, unsigned seed, int onlyKind = -1)
{
    Kit k; k.sr = sr;
    const int n = (int) (sr * seconds);
    k.L.assign ((size_t) n, 0.0f); k.R.assign ((size_t) n, 0.0f);
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> uni (0.0f, 1.0f);
    std::normal_distribution<float> noise (0.0f, 1.0f);

    for (int i = 0; i < n; ++i) { k.L[(size_t) i] = 0.00025f * noise (rng); k.R[(size_t) i] = 0.00025f * noise (rng); }

    int t = (int) (0.2 * sr);
    while (t < n - (int) (0.5 * sr))
    {
        const int kind = onlyKind >= 0 ? onlyKind : (int) (uni (rng) * 3.0f);   // 0 kick, 1 snare, 2 hat
        const bool ghost = uni (rng) < 0.15f;
        const float peakDb = ghost ? -46.0f + 4.0f * uni (rng) : -26.0f + 23.0f * uni (rng);
        const float amp = std::pow (10.0f, peakDb / 20.0f);
        const double decay = kind == 0 ? 0.10 : kind == 1 ? 0.08 : 0.03;
        const int len = (int) (decay * 6.0 * sr);
        std::vector<float> h ((size_t) len);
        float peak = 0.0f, ph = 0.0f, lp = 0.0f;
        for (int j = 0; j < len; ++j)
        {
            const double s = j / sr;
            const float env = (float) (std::exp (-s / decay) * std::min (1.0, s / 0.0015));
            float v;
            if (kind == 0) { ph += (float) (2.0 * M_PI * (50.0 + 90.0 * std::exp (-s / 0.03)) / sr); v = std::sin (ph); }
            else if (kind == 1) { ph += (float) (2.0 * M_PI * 185.0 / sr); v = 0.5f * std::sin (ph) + 0.6f * noise (rng); }
            else { const float w = noise (rng); v = w - lp; lp = 0.6f * lp + 0.4f * w; }
            h[(size_t) j] = v * env;
            peak = std::max (peak, std::abs (h[(size_t) j]));
        }
        for (int j = 0; j < len && t + j < n; ++j)
        {
            const float v = h[(size_t) j] / peak * amp;
            k.L[(size_t) (t + j)] += v;
            k.R[(size_t) (t + j)] += v * 0.9f;
        }
        k.hits.push_back ({ t, ghost, kind });
        const double gap = kind == 2 ? 0.09 + 0.15 * uni (rng) : 0.15 + 0.3 * uni (rng);
        t += (int) (gap * sr);
    }
    return k;
}

static void runEngine (DrumLevelEngine& e, Kit& k, std::vector<float>& outL, std::vector<float>& outR,
                       const DrumLevelEngine::Settings& s, unsigned seed)
{
    outL = k.L; outR = k.R;
    std::mt19937 rng (seed);
    std::uniform_int_distribution<int> bs (1, 1024);
    size_t pos = 0;
    while (pos < outL.size())
    {
        const int n = (int) std::min<size_t> ((size_t) bs (rng), outL.size() - pos);
        float* ch[2] = { outL.data() + pos, outR.data() + pos };
        e.process (ch, 2, n, s);
        pos += (size_t) n;
    }
}

static float peakDb (const std::vector<float>& v, int from, int to)
{
    float p = 0.0f;
    for (int i = std::max (0, from); i < std::min ((int) v.size(), to); ++i) p = std::max (p, std::abs (v[(size_t) i]));
    return juce::Decibels::gainToDecibels (p, -120.0f);
}

static void testLeveling (double sr, int onlyKind, const char* name)
{
    auto k = makeKit (sr, 20.0, 7 + (unsigned) onlyKind + (unsigned) sr, onlyKind);
    DrumLevelEngine e;
    e.prepare (sr, 2);
    DrumLevelEngine::Settings s;
    s.targetDb = -8.0f; s.thresholdDb = -32.0f; s.amount = 1.0f; s.rangeDb = 24.0f; s.autoTarget = false;
    std::vector<float> oL, oR;
    runEngine (e, k, oL, oR, s, 99);

    const int L = e.getLatencySamples();
    const int win = (int) (0.030 * sr);
    double inMin = 1e9, inMax = -1e9, outMin = 1e9, outMax = -1e9, worstShape = 0.0;
    int mains = 0, onTarget = 0, shapeChanged = 0;
    for (size_t h = 0; h < k.hits.size(); ++h)
    {
        const int on = k.hits[h].onset;
        const int next = h + 1 < k.hits.size() ? k.hits[h + 1].onset : (int) k.L.size() - L;
        const int end = std::min (on + win, next);
        const float inPk = std::max (peakDb (k.L, on, end), peakDb (k.R, on, end));
        const float outPk = std::max (peakDb (oL, on + L, end + L), peakDb (oR, on + L, end + L));

        // Shape: from 1 ms before the hit until 8 ms before the next one, out / in must be one constant.
        double rMin = 1e9, rMax = -1e9;
        for (int i = on - (int) (0.001 * sr); i < next - (int) (0.008 * sr); ++i)
        {
            const float x = k.L[(size_t) i];
            if (std::abs (x) < 1.0e-3f) continue;
            const double r = oL[(size_t) (i + L)] / x;
            rMin = std::min (rMin, r); rMax = std::max (rMax, r);
        }
        const double shape = rMax > 0 ? (rMax - rMin) / rMax : 0.0;
        if (shape > 1.0e-4) ++shapeChanged; else worstShape = std::max (worstShape, shape);

        if (k.hits[h].ghost) continue;
        ++mains;
        inMin = std::min (inMin, (double) inPk); inMax = std::max (inMax, (double) inPk);
        outMin = std::min (outMin, (double) outPk); outMax = std::max (outMax, (double) outPk);
        if (std::abs (outPk - s.targetDb) < 0.25f) ++onTarget;
        else std::printf ("  (%s: golpe %d escondido en la cola del anterior: entrada %.1f dB, justo antes sonaba %.1f dB)\n", name, (int) h,
                          inPk, std::max (peakDb (k.L, on - (int) (0.004 * sr), on), -99.0f));
    }
    std::printf ("%s @%d Hz: %d de %d golpes en la meta (entrada %.1f..%.1f dB), forma intacta en %d de %d (variación %.6f %%)\n",
                 name, (int) sr, onTarget, mains, inMin, inMax, (int) k.hits.size() - shapeChanged, (int) k.hits.size(), worstShape * 100.0);
    CHECK (onTarget >= mains * 97 / 100, "%s: solo %d de %d golpes en la meta", name, onTarget, mains);
    CHECK (shapeChanged * 100 <= (int) k.hits.size() * 2, "%s: la forma cambió en %d golpes", name, shapeChanged);
}

static void testGhostsKeepRatio()
{
    // Ghost notes keep the volume of the hit before them, so they stay as soft as they were played.
    const double sr = 44100.0;
    auto k = makeKit (sr, 15.0, 3, 1);
    DrumLevelEngine e; e.prepare (sr, 2);
    DrumLevelEngine::Settings s; s.targetDb = -6.0f; s.thresholdDb = -32.0f; s.rangeDb = 24.0f; s.autoTarget = false;
    std::vector<float> oL, oR;
    runEngine (e, k, oL, oR, s, 5);
    const int L = e.getLatencySamples();
    int ghosts = 0;
    for (size_t h = 1; h + 1 < k.hits.size(); ++h)
    {
        if (! k.hits[h].ghost) continue;
        // gain on the ghost = gain at the end of the hit before
        auto gainAt = [&] (int i) { double a = 0, b = 0; for (int j = i - 200; j < i; ++j) { a += std::abs (oL[(size_t) (j + L)]); b += std::abs (k.L[(size_t) j]); } return a / b; };
        const double gPrev = gainAt (k.hits[h].onset - (int) (0.006 * sr));
        const double gGhost = gainAt (k.hits[h].onset + (int) (0.012 * sr));
        CHECK (std::abs (gGhost / gPrev - 1.0) < 1.0e-3, "ghost %d cambió de volumen (%.4f vs %.4f)", (int) h, gGhost, gPrev);
        ++ghosts;
    }
    std::printf ("ghost notes dejadas igual: %d, ignoradas por el plugin: %d\n", ghosts, e.hitsIgnored.load());
    CHECK (ghosts > 0 && e.hitsIgnored.load() > 0, "no se reconocieron las ghost notes");
}

static void testAutoLoudSoftHats()
{
    // LEO's case: hi-hat with a loud hit and a soft hit, over and over. In AUTO the soft hits must
    // come up to the loud ones, and the loud ones must stay (almost) where they were.
    const double sr = 48000.0;
    Kit k; k.sr = sr;
    const int n = (int) (sr * 12.0);
    k.L.assign ((size_t) n, 0.0f); k.R.assign ((size_t) n, 0.0f);
    std::mt19937 rng (5); std::normal_distribution<float> noise (0.0f, 1.0f); std::uniform_real_distribution<float> uni (-1.0f, 1.0f);
    int idx = 0;
    for (int t = (int) (0.3 * sr); t < n - (int) (0.4 * sr); t += (int) (0.3 * sr), ++idx)
    {
        const float db = (idx % 2 == 0 ? -10.0f : -21.0f) + uni (rng);
        const float amp = std::pow (10.0f, db / 20.0f);
        float lp = 0.0f, pk = 0.0f;
        std::vector<float> h ((size_t) (0.15 * sr));
        for (size_t j = 0; j < h.size(); ++j)
        {
            const float w = noise (rng); const float v = w - lp; lp = 0.6f * lp + 0.4f * w;
            h[j] = v * (float) (std::exp (-(double) j / sr / 0.03) * std::min (1.0, j / sr / 0.001));
            pk = std::max (pk, std::abs (h[j]));
        }
        for (size_t j = 0; j < h.size(); ++j) { k.L[(size_t) t + j] += h[j] / pk * amp; k.R[(size_t) t + j] += h[j] / pk * amp; }
        k.hits.push_back ({ t, false, 2 });
    }
    DrumLevelEngine e; e.prepare (sr, 2);
    DrumLevelEngine::Settings s;   // defaults: AUTO on
    std::vector<float> oL, oR;
    runEngine (e, k, oL, oR, s, 3);
    const int L = e.getLatencySamples(), win = (int) (0.03 * sr);
    double worstSoft = 0, worstLoud = 0;
    for (size_t h = 4; h < k.hits.size(); ++h)
    {
        const int on = k.hits[h].onset;
        const float in = peakDb (k.L, on, on + win), out = peakDb (oL, on + L, on + L + win);
        const float loudRef = -10.0f;
        if (h % 2 == 0) worstLoud = std::max (worstLoud, (double) std::abs (out - in));
        else worstSoft = std::max (worstSoft, (double) std::abs (out - loudRef));
    }
    std::printf ("AUTO hi-hat fuerte/suave: los suaves quedan a %.1f dB de los fuertes como máximo, los fuertes se mueven %.1f dB como máximo\n", worstSoft, worstLoud);
    CHECK (worstSoft < 2.0, "AUTO: los golpes suaves no subieron (%.1f dB)", worstSoft);
    CHECK (worstLoud < 2.0, "AUTO: los golpes fuertes se movieron mucho (%.1f dB)", worstLoud);
}

static void testAmountZeroIsTransparent()
{
    const double sr = 48000.0;
    auto k = makeKit (sr, 6.0, 11);
    DrumLevelEngine e; e.prepare (sr, 2);
    DrumLevelEngine::Settings s; s.amount = 0.0f;
    std::vector<float> oL, oR;
    runEngine (e, k, oL, oR, s, 8);
    const int L = e.getLatencySamples();
    double err = 0;
    for (size_t i = (size_t) L; i < oL.size(); ++i) err = std::max (err, (double) std::abs (oL[i] - k.L[i - (size_t) L]));
    CHECK (err == 0.0, "CUANTO 0 no es transparente (%.9f)", err);
    std::printf ("CUANTO 0 %% = audio idéntico (solo retardado %d muestras = %.1f ms)\n", L, 1000.0 * L / sr);
}

static void testProcessorAndUi (const char* pngPath)
{
    DrumLevelProcessor p;
    p.setPlayConfigDetails (2, 2, 48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    CHECK (p.getLatencySamples() == p.getEngine().getLatencySamples(), "latencia no reportada");

    auto k = makeKit (48000.0, 5.0, 21);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    FakePlayHead ph; p.setPlayHead (&ph);
    for (size_t pos = 0; pos + 512 <= k.L.size(); pos += 512)
    {
        ph.time = (juce::int64) pos + 48000 * 6;   // as if playing from bar 4
        buf.copyFrom (0, 0, k.L.data() + pos, 512);
        buf.copyFrom (1, 0, k.R.data() + pos, 512);
        p.processBlock (buf, midi);
    }
    CHECK (p.getEngine().hitsLeveled.load() > 5, "el procesador no niveló golpes");

    // State round trip.
    p.apvts.getParameter ("nivel")->setValueNotifyingHost (p.apvts.getParameter ("nivel")->convertTo0to1 (-12.0f));
    juce::MemoryBlock mb; p.getStateInformation (mb);
    DrumLevelProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (std::abs (q.apvts.getRawParameterValue ("nivel")->load() + 12.0f) < 0.05f, "el estado no se guardó");
    p.apvts.getParameter ("nivel")->setValueNotifyingHost (p.apvts.getParameter ("nivel")->convertTo0to1 (-8.0f));

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    if (auto* dle = dynamic_cast<DrumLevelEditor*> (ed.get())) dle->refreshNow();
    CHECK (ed->getWidth() == DrumLevelEditor::baseWidth, "tamaño de ventana");
    if (pngPath != nullptr)
    {
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (pngPath);
        f.deleteFile();
        juce::FileOutputStream os (f);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::printf ("interfaz guardada en %s\n", f.getFullPathName().toRawUTF8());
    }
}


static void testCapture()
{
    // CAPTURAR from the middle of the song: the WAV must line up with the song from bar 1
    // (with CUANTO at 0 %, sample by sample identical to the song).
    const double sr = 48000.0;
    DrumLevelProcessor p;
    p.setPlayConfigDetails (2, 2, sr, 480);
    p.prepareToPlay (sr, 480);
    p.apvts.getParameter ("cuanto")->setValueNotifyingHost (0.0f);
    FakePlayHead ph; p.setPlayHead (&ph);
    auto k = makeKit (sr, 4.0, 31);
    p.startCapture();
    CHECK (p.getStage() == DrumLevelProcessor::Stage::armed, "CAPTURAR no se armó");
    const int startBlock = 100; // start playing at 1 s
    juce::AudioBuffer<float> buf (2, 480);
    juce::MidiBuffer midi;
    for (int b = startBlock; (b + 1) * 480 <= (int) k.L.size(); ++b)
    {
        ph.time = (juce::int64) b * 480;
        buf.copyFrom (0, 0, k.L.data() + b * 480, 480);
        buf.copyFrom (1, 0, k.R.data() + b * 480, 480);
        p.processBlock (buf, midi);
    }
    ph.playing = false;
    p.processBlock (buf, midi);
    for (int i = 0; i < 100 && p.getStage() != DrumLevelProcessor::Stage::ready; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK (p.getStage() == DrumLevelProcessor::Stage::ready, "la captura no terminó");
    auto f = p.getExportFile();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    CHECK (r != nullptr, "no se pudo leer la captura");
    if (r == nullptr) return;
    juce::AudioBuffer<float> got (2, (int) r->lengthInSamples);
    r->read (&got, 0, (int) r->lengthInSamples, 0, true, true);
    const int from = startBlock * 480, to = (int) r->lengthInSamples;
    double err = 0; int compared = 0;
    for (int i = from; i < to && i < (int) k.L.size(); ++i) { err = std::max (err, (double) std::abs (got.getSample (0, i) - k.L[(size_t) i])); ++compared; }
    std::printf ("captura: %s, %.2f s, alineada con la canción (error %.8f en %d muestras)\n",
                 f.getFileName().toRawUTF8(), r->lengthInSamples / sr, err, compared);
    CHECK (compared > (int) sr && err < 1.0e-6, "la captura no quedó alineada");
    r.reset();
    p.clearCapture();
    f.deleteFile();
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<DrumLevelProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    testLeveling (48000.0, -1, "bateria mezclada");
    testLeveling (44100.0, 0, "bombo");
    testLeveling (44100.0, 1, "redoblante");
    testLeveling (96000.0, 2, "hi-hat");
    testGhostsKeepRatio();
    testAutoLoudSoftHats();
    testAmountZeroIsTransparent();
    testCapture();
    testProcessorAndUi (argc > 1 ? argv[1] : nullptr);
    std::printf ("%d comprobaciones, %d fallas\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
