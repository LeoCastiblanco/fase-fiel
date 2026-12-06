// Tests for LACH P.I Análisis: we know exactly what these little test "plugins" do, so the
// analyzer must find it (gain, EQ band, delay, distortion). Then pictures of the interface.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "../Source/Analyzer.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/PluginList.h"

namespace
{
    int failures = 0, checks = 0;

    void check (bool ok, const juce::String& what)
    {
        ++checks;
        if (! ok) ++failures;
        std::cout << (ok ? "  ok    " : "  FAIL  ") << what << std::endl;
    }

    /** Minimal stereo effect: subclasses only implement process(). */
    struct TestFx : public juce::AudioProcessor
    {
        TestFx() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo(), true)
                                                    .withOutput ("Out", juce::AudioChannelSet::stereo(), true)) {}
        void prepareToPlay (double sr, int) override { rate = sr; prepared(); }
        void releaseResources() override {}
        virtual void prepared() {}
        void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { process (b); }
        virtual void process (juce::AudioBuffer<float>&) {}
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        const juce::String getName() const override { return "test"; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        double getTailLengthSeconds() const override { return 0; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock&) override {}
        void setStateInformation (const void*, int) override {}
        double rate = 48000.0;
    };

    struct Bypass : TestFx {};

    struct Gain : TestFx
    {
        explicit Gain (float db) : g (juce::Decibels::decibelsToGain (db)) {}
        void process (juce::AudioBuffer<float>& b) override { b.applyGain (g); }
        float g;
    };

    struct Bell : TestFx
    {
        Bell (float hz, float db, float q = 1.0f) : f (hz), gainDb (db), qq (q) {}
        void prepared() override
        {
            for (auto& flt : filters)
            {
                flt.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (rate, f, qq, juce::Decibels::decibelsToGain (gainDb));
                flt.reset();
            }
        }
        void reset() override { for (auto& flt : filters) flt.reset(); }
        void process (juce::AudioBuffer<float>& b) override
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (c, i, filters[c].processSample (b.getSample (c, i)));
        }
        float f, gainDb, qq;
        juce::dsp::IIR::Filter<float> filters[2];
    };

    struct LowCut : Bell
    {
        explicit LowCut (float hz) : Bell (hz, 0.0f) {}
        void prepared() override
        {
            for (auto& flt : filters)
            {
                flt.coefficients = juce::dsp::IIR::Coefficients<float>::makeHighPass (rate, f);
                flt.reset();
            }
        }
    };

    struct Delay : TestFx
    {
        Delay (int samples, bool report) : d (samples) { if (report) setLatencySamples (samples); }
        void prepared() override { line.assign (2, std::vector<float> ((size_t) d + 1, 0.0f)); pos = 0; }
        void reset() override { prepared(); }
        void process (juce::AudioBuffer<float>& b) override
        {
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                for (int c = 0; c < 2; ++c)
                {
                    line[(size_t) c][(size_t) pos] = b.getSample (c, i);
                    b.setSample (c, i, line[(size_t) c][(size_t) ((pos + 1) % (d + 1))]);
                }
                pos = (pos + 1) % (d + 1);
            }
        }
        int d, pos = 0;
        std::vector<std::vector<float>> line;
    };

    struct Saturator : TestFx
    {
        void process (juce::AudioBuffer<float>& b) override
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i)
                    b.setSample (c, i, std::tanh (3.0f * b.getSample (c, i)) / 3.0f);
        }
    };

    struct LeftOnlyCut : Gain
    {
        LeftOnlyCut() : Gain (-6.0f) {}
        void process (juce::AudioBuffer<float>& b) override { b.applyGain (0, 0, b.getNumSamples(), g); }
    };

    AnalysisResult measure (juce::AudioProcessor& p, float level = -12.0f, bool click = false)
    {
        Analyzer::Settings s;
        s.sampleRate = 48000.0;
        s.blockSize = 512;
        s.testLevelDb = level;
        s.click = click;
        return Analyzer::run (p, s);
    }

    float magAt (const AnalysisResult& r, float hz)
    {
        size_t best = 0;
        for (size_t i = 0; i < r.freqs.size(); ++i)
            if (std::abs (r.freqs[i] - hz) < std::abs (r.freqs[best] - hz)) best = i;
        return r.magDb[0][best];
    }

    void savePicture (juce::Component& c, const juce::File& file, float scale = 1.0f)
    {
        auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
        file.deleteFile();
        juce::FileOutputStream os (file);
        juce::PNGImageFormat().writeImageToStream (img, os);
        std::cout << "  wrote " << file.getFullPathName() << std::endl;
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<PiProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    const auto t0 = juce::Time::getMillisecondCounterHiRes();

    std::cout << "Bypass (does nothing)" << std::endl;
    {
        Bypass p;
        auto r = measure (p);
        check (r.ok, "analysis finishes");
        check (r.kind == AnalysisResult::Kind::flat, "says it doesn't change the sound");
        check (r.measuredLatency == 0 && r.reportedLatency == 0, "latency 0");
        check (r.thdPercent < 0.01f, "no distortion (" + juce::String (r.thdPercent, 4) + " %)");
        check (r.maxPhaseDeg < 1.0f, "no phase change (" + juce::String (r.maxPhaseDeg, 2) + ")");
        check (std::abs (r.gainAtToneDb) < 0.05f, "0 dB at 1 kHz");
        std::cout << "  verdict: " << Analyzer::verdict (r) << std::endl;
    }

    std::cout << "Gain +6 dB (like LACH Level: only volume)" << std::endl;
    {
        Gain p (6.0f);
        auto r = measure (p);
        check (r.kind == AnalysisResult::Kind::gainOnly, "says it only changes volume");
        check (std::abs (r.overallDb - 6.0f) < 0.05f, "overall +6 dB (" + juce::String (r.overallDb, 3) + ")");
        bool allBands = true;
        for (float b : r.bandDb) allBands = allBands && std::abs (b - 6.0f) < 0.05f;
        check (allBands, "every band +6 dB");
        check (r.thdPercent < 0.01f && r.maxPhaseDeg < 1.0f, "no distortion, no phase change");
        check (std::abs (r.gainAtToneDb - 6.0f) < 0.05f, "+6 dB at 1 kHz");
        std::cout << "  verdict: " << Analyzer::verdict (r) << std::endl;
    }

    std::cout << "Bell +6 dB at 3 kHz" << std::endl;
    {
        Bell p (3000.0f, 6.0f);
        auto r = measure (p);
        check (r.kind == AnalysisResult::Kind::eq, "says it equalizes");
        check (r.strongestBand == 3, "strongest band = MEDIOS ALTOS (" + juce::String (r.strongestBand) + ")");
        check (std::abs (magAt (r, 3000.0f) - 6.0f) < 0.3f, "+6 dB at 3 kHz (" + juce::String (magAt (r, 3000.0f), 2) + ")");
        check (std::abs (magAt (r, 50.0f)) < 0.2f, "nothing at 50 Hz");
        check (r.maxPhaseDeg > 5.0f, "the EQ moves the phase (" + juce::String (r.maxPhaseDeg, 1) + ")");
        std::cout << "  verdict: " << Analyzer::verdict (r) << std::endl;
    }

    std::cout << "Bell -8 dB at 250 Hz and air boost" << std::endl;
    {
        Bell p (250.0f, -8.0f, 1.4f);
        auto r = measure (p);
        check (r.strongestBand == 1, "strongest band = MEDIOS BAJOS (" + juce::String (r.strongestBand) + ")");
        Bell air (14000.0f, 5.0f, 0.7f);
        auto ra = measure (air);
        check (ra.strongestBand == 5, "air boost -> AIRE (" + juce::String (ra.strongestBand) + ")");
    }

    std::cout << "Low cut at 100 Hz" << std::endl;
    {
        LowCut p (100.0f);
        auto r = measure (p);
        check (r.strongestBand == 0, "strongest band = GRAVES");
        check (magAt (r, 30.0f) < -15.0f, "30 Hz is cut (" + juce::String (magAt (r, 30.0f), 1) + ")");
        // A very steep low cut (like Pro-Q 96 dB/oct): below the cut there is no sound, so no phase.
        struct Steep : TestFx
        {
            void prepared() override
            {
                auto c = juce::dsp::FilterDesign<float>::designIIRHighpassHighOrderButterworthMethod (200.0f, rate, 16);
                stages.clear();
                for (auto& co : c) for (int ch = 0; ch < 2; ++ch) { stages.emplace_back(); stages.back().coefficients = co; }
            }
            void reset() override { for (auto& f : stages) f.reset(); }
            void process (juce::AudioBuffer<float>& b) override
            {
                for (size_t k = 0; k < stages.size(); ++k)
                {
                    const int ch = (int) (k % 2);
                    auto* d = b.getWritePointer (ch);
                    for (int i = 0; i < b.getNumSamples(); ++i) d[i] = stages[k].processSample (d[i]);
                }
            }
            std::vector<juce::dsp::IIR::Filter<float>> stages;
        } steep;
        auto rs = measure (steep);
        check (std::isnan (rs.phaseDeg[0][0]), "no phase drawn at 20 Hz under a steep cut");
        check (Analyzer::verdict (rs).contains ("low cut"), "verdict: " + Analyzer::verdict (rs));
        std::cout << "  verdict: " << Analyzer::verdict (r) << std::endl;
    }

    std::cout << "Delay 64 samples (reported) and 100 samples (not reported)" << std::endl;
    {
        Delay p (64, true);
        auto r = measure (p);
        check (r.reportedLatency == 64 && r.measuredLatency == 64, "latency 64 / 64 (" + juce::String (r.measuredLatency) + ")");
        check (r.kind == AnalysisResult::Kind::flat, "a pure delay doesn't change the sound");
        check (r.maxPhaseDeg < 1.0f, "phase flat once latency is removed (" + juce::String (r.maxPhaseDeg, 2) + ")");
        Delay q (100, false);
        auto rq = measure (q);
        check (rq.reportedLatency == 0 && rq.measuredLatency == 100, "catches the unreported 100 samples");
        check (rq.maxPhaseDeg < 1.0f, "phase still flat");
    }

    std::cout << "Saturator (tanh)" << std::endl;
    {
        Saturator p;
        auto r = measure (p, -6.0f);
        check (r.thdPercent > 1.0f, "finds distortion (" + juce::String (r.thdPercent, 2) + " %)");
        check (r.harmonicsDb[2] > -40.0f, "3rd harmonic is strong (" + juce::String (r.harmonicsDb[2], 1) + " dB)");
        check (r.harmonicsDb[1] < -100.0f, "no 2nd harmonic (symmetric)");
        std::cout << "  " << Analyzer::distortionText (r) << std::endl;
        auto quiet = measure (p, -36.0f);
        check (quiet.thdPercent < r.thdPercent / 10.0f, "less distortion at a lower test level");
    }

    std::cout << "Compressor (reacts to the music's level, like SausageFattener)" << std::endl;
    {
        // Simple RMS compressor: threshold -24 dB, ratio 4:1, 10 ms attack / 100 ms release.
        struct Comp : TestFx
        {
            float env = 0.0f;
            void reset() override { env = 0.0f; }
            void process (juce::AudioBuffer<float>& b) override
            {
                const float att = std::exp (-1.0f / (0.01f * (float) rate)), rel = std::exp (-1.0f / (0.1f * (float) rate));
                for (int i = 0; i < b.getNumSamples(); ++i)
                {
                    const float x = std::abs (b.getSample (0, i)) * 1.414f;
                    env = x > env ? att * env + (1 - att) * x : rel * env + (1 - rel) * x;
                    const float db = juce::Decibels::gainToDecibels (env, -120.0f);
                    const float gr = db > -24.0f ? (db + 24.0f) * (1.0f - 1.0f / 4.0f) : 0.0f;
                    const float g = juce::Decibels::decibelsToGain (-gr);
                    for (int c = 0; c < 2; ++c) b.setSample (c, i, b.getSample (c, i) * g);
                }
            }
        } comp;
        auto r = measure (comp, -12.0f);
        check (r.overallDb < -5.0f && r.overallDb > -12.0f,
               "measured with music-like level: shows the gain reduction (" + juce::String (r.overallDb, 1) + " dB)");
        auto rq = measure (comp, -36.0f);
        check (std::abs (rq.overallDb) < 0.5f, "under the threshold it does nothing (" + juce::String (rq.overallDb, 1) + " dB)");
    }

    std::cout << "Plugin that glides its knob to the new value (200 ms)" << std::endl;
    {
        // Like a real plugin that just received COLOR 100: its gain slides from 0 to +6 dB.
        struct Glide : TestFx
        {
            int done = 0;
            void process (juce::AudioBuffer<float>& b) override
            {
                const int rampLen = (int) (0.2 * rate);
                for (int i = 0; i < b.getNumSamples(); ++i, ++done)
                {
                    const float g = 1.0f + juce::jmin (1.0f, (float) done / (float) rampLen);
                    for (int c = 0; c < 2; ++c) b.setSample (c, i, b.getSample (c, i) * g);
                }
            }
        } glide;
        auto r = measure (glide);
        check (std::abs (magAt (r, 30.0f) - 6.02f) < 0.3f && std::abs (magAt (r, 5000.0f) - 6.02f) < 0.3f,
               "waits for the knob: +6 dB in the lows too (30 Hz " + juce::String (magAt (r, 30.0f), 2) + " dB)");
        Glide g2;
        Analyzer::Settings qs;
        qs.sampleRate = 48000.0; qs.blockSize = 512; qs.testLevelDb = -12.0f; qs.quick = true;
        auto rq = Analyzer::run (g2, qs);
        check (std::abs (magAt (rq, 30.0f) - 6.02f) < 0.3f, "quick pass waits too (30 Hz " + juce::String (magAt (rq, 30.0f), 2) + " dB)");
    }

    std::cout << "CLIC signal (one hit instead of the sweep)" << std::endl;
    {
        Bell p (3000.0f, 6.0f);
        auto r = measure (p, -12.0f, true);
        check (std::abs (magAt (r, 3000.0f) - 6.0f) < 0.3f, "CLIC: +6 dB at 3 kHz (" + juce::String (magAt (r, 3000.0f), 2) + ")");
        check (std::abs (magAt (r, 50.0f)) < 0.2f && r.strongestBand == 3, "CLIC: nothing at 50 Hz, MEDIOS ALTOS");
        Bell lo (250.0f, -8.0f);
        auto rl = measure (lo, -12.0f, true);
        check (std::abs (magAt (rl, 250.0f) + 8.0f) < 0.4f, "CLIC: -8 dB at 250 Hz (" + juce::String (magAt (rl, 250.0f), 2) + ")");
        Delay d (64, true);
        auto rd = measure (d, -12.0f, true);
        check (rd.measuredLatency == 64 && rd.maxPhaseDeg < 1.0f, "CLIC: latency 64, phase flat");
    }

    std::cout << "Left channel only -6 dB" << std::endl;
    {
        LeftOnlyCut p;
        auto r = measure (p);
        check (r.stereoDiffers, "notices left and right are different");
    }

    std::cout << "Speed" << std::endl;
    {
        Bell q (3000.0f, 6.0f);
        Analyzer::Settings qs;
        qs.quick = true;
        const auto q0 = juce::Time::getMillisecondCounterHiRes();
        auto rq = Analyzer::run (q, qs);
        const auto qms = juce::Time::getMillisecondCounterHiRes() - q0;
        check (rq.ok && rq.strongestBand == 3 && std::abs (magAt (rq, 3000.0f) - 6.0f) < 0.3f, "quick pass (while turning a knob) still finds +6 dB at 3 kHz");
        check (qms < 1000.0, "quick pass takes " + juce::String (juce::roundToInt (qms)) + " ms");
        const auto s0 = juce::Time::getMillisecondCounterHiRes();
        Bell p (1000.0f, 3.0f);
        measure (p);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - s0;
        check (ms < 4000.0, "one analysis takes " + juce::String (juce::roundToInt (ms)) + " ms");
    }

    std::cout << "Plugin menu: A-Z and by company" << std::endl;
    {
        auto dir = juce::File::createTempFile ("plugins");
        dir.createDirectory();
        auto bundle = [&] (const juce::String& name, const juce::String& id, const juce::String& info, const juce::String& moduleVendor = {})
        {
            auto b = dir.getChildFile (name);
            b.getChildFile ("Contents/Resources").createDirectory();
            b.getChildFile ("Contents/Info.plist").replaceWithText (
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\"><dict>"
                "<key>CFBundleIdentifier</key><string>" + id + "</string>"
                "<key>CFBundleGetInfoString</key><string>" + info + "</string></dict></plist>", false, false, nullptr);
            if (moduleVendor.isNotEmpty())
                b.getChildFile ("Contents/Resources/moduleinfo.json").replaceWithText ("{ \"Factory Info\": { \"Vendor\": \"" + moduleVendor + "\" } }");
            return b;
        };
        juce::Array<juce::File> files {
            bundle ("Pro-Q 3.vst3", "com.fabfilter.Pro-Q3", juce::String::fromUTF8 ("FabFilter Pro-Q 3.24, Copyright © 2002-2023 FabFilter")),
            bundle ("Battery 4.vst3", "Battery 4.vst3", juce::String::fromUTF8 ("4.3.1 (R0), Copyright © 2025 Native Instruments GmbH")),
            bundle ("LACH Level.vst3", "com.lachmusic.lachlevel", "", "LEO"),
            bundle ("ana 2.vst3", "com.sonicacademy.ana2", ""),
            bundle ("Mystery.vst3", "", ""),
            bundle ("Auto-Tune Pro.vst3", "com.Antares.AutoTune", ""),
        };
        const auto list = PluginList::describe (files);
        juce::StringArray names, vendors;
        for (auto& e : list) { names.add (e.name); vendors.add (e.vendor); }
        check (names.joinIntoString (",") == "ana 2,Auto-Tune Pro,Battery 4,LACH Level,Mystery,Pro-Q 3", "sorted A-Z: " + names.joinIntoString (","));
        check (vendors.joinIntoString (",") == "Sonic Academy,Antares,Native Instruments,LACH,Otros,FabFilter", "companies: " + vendors.joinIntoString (","));
        check (PluginList::vendors (list).joinIntoString (",") == "LACH,Antares,FabFilter,Native Instruments,Sonic Academy,Otros",
               "folders: " + PluginList::vendors (list).joinIntoString (","));
        dir.deleteRecursively();
    }

    std::cout << "Undo / redo" << std::endl;
    {
        PiProcessor p;
        auto* lvl = p.apvts.getParameter ("nivel");
        auto* lis = p.apvts.getParameter ("escuchar");
        p.undoManager.beginNewTransaction ("Nivel");
        auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (250); }; // the state tree updates on a timer
        lvl->setValueNotifyingHost (lvl->convertTo0to1 (-24.0f));
        pump();
        p.undoManager.beginNewTransaction ("Escuchar");
        lis->setValueNotifyingHost (0.0f);
        pump();
        check (p.undoManager.canUndo(), "can undo");
        p.undoManager.undo();
        check (lis->getValue() > 0.5f, "undo turns ESCUCHAR back on");
        p.undoManager.undo();
        check (std::abs (lvl->convertFrom0to1 (lvl->getValue()) + 12.0f) < 0.01f, "undo brings the test level back to -12 dB");
        p.undoManager.redo();
        check (std::abs (lvl->convertFrom0to1 (lvl->getValue()) + 24.0f) < 0.01f, "redo puts -24 dB again");
        p.removePluginUndoable();
        check (p.undoManager.canRedo(), "QUITAR with nothing loaded adds no step (redo still there)");
    }

    // ---- Pictures of the interface ------------------------------------------------------
    if (argc > 1)
    {
        const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
        const auto base = out.getFileNameWithoutExtension();
        auto pic = [&] (const juce::String& suffix) { return out.getSiblingFile (base + suffix + ".png"); };

        PiProcessor proc;
        {
            std::unique_ptr<PiEditor> ed (static_cast<PiEditor*> (proc.createEditor()));
            ed->getPanel().refreshNow();
            savePicture (ed->getPanel(), pic ("-vacio"));
        }

        Bell bell (3000.0f, 6.0f, 1.2f);
        auto r = measure (bell);
        proc.setResultForTests (r, "EQ de prueba");
        {
            std::unique_ptr<PiEditor> ed (static_cast<PiEditor*> (proc.createEditor()));
            ed->getPanel().refreshNow();
            savePicture (ed->getPanel(), pic ("-frecuencia"));
            ed->getPanel().showTab (GraphView::Mode::phase);
            savePicture (ed->getPanel(), pic ("-fase"));
            check (ExplainBox::aboutThisPlugin (GraphView::Mode::phase, r).contains ("fase"), "phase explanation talks about this plugin");
        }
        Saturator sat;
        proc.setResultForTests (measure (sat, -6.0f), "Saturador de prueba");
        {
            std::unique_ptr<PiEditor> ed (static_cast<PiEditor*> (proc.createEditor()));
            ed->getPanel().refreshNow();
            ed->getPanel().showTab (GraphView::Mode::distortion);
            savePicture (ed->getPanel(), pic ("-distorsion"));
        }
        // Plugin browser with a search.
        {
            std::vector<PluginEntry> fake;
            auto add = [&] (const char* n, const char* v, bool au = false) { fake.push_back ({ juce::File ("/tmp/" + juce::String (n) + ".vst3"), n, v, au }); };
            for (auto* n : { "LACH Level", "LACH Background", "LACH Drums", "LACH Sound Replacement" }) add (n, "LACH");
            for (auto* n : { "Pro-Q 3", "Pro-L 2", "Pro-C 2", "Pro-R 2", "Saturn 2", "Pro-DS", "Timeless 3", "Volcano 3" }) add (n, "FabFilter");
            for (auto* n : { "Ozone 11 Equalizer", "Nectar 4", "RX 11 Repair Assistant", "Neutron 4" }) add (n, "iZotope");
            for (auto* n : { "LA-2A Classic", "1176 Classic", "Pultec EQP-1A" }) add (n, "Universal Audio");
            add ("Auto-Tune Pro", "Antares"); add ("Battery 4", "Native Instruments"); add ("Serum", "Xfer Records");
            add ("Pro-Q 3", "FabFilter", true);
            std::sort (fake.begin(), fake.end(), [] (auto& a, auto& b) { return a.name.compareNatural (b.name) < 0; });
            std::unique_ptr<PiEditor> ed (static_cast<PiEditor*> (proc.createEditor()));
            auto& panel = ed->getPanel();
            panel.openBrowser();
            panel.getBrowser().setPlugins (fake);
            savePicture (panel, pic ("-buscador"));
            panel.getBrowser().setSearchText ("pro");
            check (panel.getBrowser().getNumShown() == 7, "search 'pro' finds 7 (Pro-*, Auto-Tune Pro): " + juce::String (panel.getBrowser().getNumShown()));
            savePicture (panel, pic ("-buscador-pro"));
            panel.getBrowser().setSearchText ("izotope");
            check (panel.getBrowser().getNumShown() == 4, "search by company 'izotope' finds 4");
            panel.getBrowser().setSearchText ("");
            panel.getBrowser().selectVendor (1);
            check (panel.getBrowser().getNumShown() == 4 && panel.getBrowser().getShownName (0) == "LACH Background", "folder LACH shows the 4 LACH plugins A-Z");
        }

        Gain gain (6.0f);
        proc.setResultForTests (measure (gain), "LACH Level");
        {
            std::unique_ptr<PiEditor> ed (static_cast<PiEditor*> (proc.createEditor()));
            ed->getPanel().refreshNow();
            savePicture (ed->getPanel(), pic ("-volumen"));
        }
    }

    std::cout << std::endl << (checks - failures) << " / " << checks << " checks passed in "
              << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, 1) << " s" << std::endl;
    return failures == 0 ? 0 : 1;
}
