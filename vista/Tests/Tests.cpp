// LACH Vista tests: the EBU test signals must read what the standards say (EBU Tech 3341 / 3342,
// BS.1770-4), the sound must pass untouched, and a picture of the interface is rendered
// (argument: path of the PNG).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <iostream>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

juce::String fmt (float v) { return juce::String (v, 2); }

std::unique_ptr<VistaProcessor> fresh (double sr = 48000.0)
{
    auto p = std::make_unique<VistaProcessor>();
    p->setRateAndBufferSizeDetails (sr, 512);
    p->prepareToPlay (sr, 512);
    return p;
}

/** Feeds `seconds` of gen(i, l, r) through the processor; calls tick every 1/30 s. */
template <typename Gen>
void run (VistaProcessor& p, double sr, double seconds, Gen gen, std::function<void()> tick = {}, int channels = 2)
{
    juce::AudioBuffer<float> buf (channels, 512);
    juce::MidiBuffer midi;
    const juce::int64 total = (juce::int64) (seconds * sr);
    juce::int64 done = 0;
    int sinceTick = 0;
    while (done < total)
    {
        const int n = (int) juce::jmin ((juce::int64) 512, total - done);
        buf.setSize (channels, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            gen (done + i, l, r);
            buf.setSample (0, i, l);
            if (channels > 1) buf.setSample (1, i, r);
        }
        p.processBlock (buf, midi);
        done += n;
        sinceTick += n;
        if (sinceTick >= (int) (sr / 30.0)) { sinceTick = 0; p.pullSteps(); if (tick) tick(); }
    }
    p.pullSteps();
}

double dbToGain (double db) { return std::pow (10.0, db / 20.0); }

auto sine (double sr, double hz, double db, double phase = 0.0)
{
    const double a = dbToGain (db);
    return [=] (juce::int64 i, float& l, float& r)
    {
        l = r = (float) (a * std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) i / sr + phase));
    };
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<VistaProcessor>()) return 0;

    for (double sr : { 48000.0, 44100.0, 96000.0 })
    {
        std::cout << "EBU 3341 case 1/2 at " << sr << " Hz: 1 kHz stereo sine at -23 and -33 dBFS" << std::endl;
        for (double level : { -23.0, -33.0 })
        {
            auto p = fresh (sr);
            run (*p, sr, 20.0, sine (sr, 1000.0, level));
            const auto& s = p->getStats().get();
            check (std::abs (s.momentary - level) < 0.1f, "momentary " + fmt (s.momentary));
            check (std::abs (s.shortTerm - level) < 0.1f, "short-term " + fmt (s.shortTerm));
            check (std::abs (s.integrated - level) < 0.1f, "integrated " + fmt (s.integrated));
            check (std::abs (s.truePeakMax - (float) level) < 0.3f, "true peak " + fmt (s.truePeakMax));
        }
    }

    std::cout << "EBU 3341 case 3: 10 s at -36, 60 s at -23, 10 s at -36 -> -23 (gating)" << std::endl;
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        auto a = sine (sr, 1000.0, -36.0), b = sine (sr, 1000.0, -23.0);
        run (*p, sr, 80.0, [&] (juce::int64 i, float& l, float& r)
        {
            const double t = (double) i / sr;
            if (t < 10.0 || t >= 70.0) a (i, l, r); else b (i, l, r);
        });
        check (std::abs (p->getStats().get().integrated + 23.0f) < 0.1f, "integrated " + fmt (p->getStats().get().integrated));
    }

    std::cout << "EBU 3341 case 5: 20 s at -26, 20.1 s at -20, 20 s at -26 -> -23" << std::endl;
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        auto a = sine (sr, 1000.0, -26.0), b = sine (sr, 1000.0, -20.0);
        run (*p, sr, 60.1, [&] (juce::int64 i, float& l, float& r)
        {
            const double t = (double) i / sr;
            if (t < 20.0 || t >= 40.1) a (i, l, r); else b (i, l, r);
        });
        check (std::abs (p->getStats().get().integrated + 23.0f) < 0.1f, "integrated " + fmt (p->getStats().get().integrated));
    }

    std::cout << "EBU 3342 case 1/2: LRA of 20 s at -20 + 20 s at -30 (10 LU) and -20 / -15 (5 LU)" << std::endl;
    for (auto [lo, hi, want] : { std::tuple<double, double, float> { -30.0, -20.0, 10.0f }, { -20.0, -15.0, 5.0f } })
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        auto a = sine (sr, 1000.0, hi), b = sine (sr, 1000.0, lo);
        run (*p, sr, 40.0, [&] (juce::int64 i, float& l, float& r) { if ((double) i / sr < 20.0) a (i, l, r); else b (i, l, r); });
        check (std::abs (p->getStats().get().lra - want) < 1.0f, "LRA " + fmt (p->getStats().get().lra) + " (want " + fmt (want) + ")");
    }

    std::cout << "True peak: sine at fs/4 with 45 degrees offset (samples at -3 dB, true peak 0 dBTP)" << std::endl;
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        run (*p, sr, 3.0, sine (sr, sr / 4.0, -6.0, juce::MathConstants<double>::pi / 4.0));
        check (std::abs (p->getStats().get().truePeakMax + 6.0f) < 0.3f, "true peak " + fmt (p->getStats().get().truePeakMax) + " (samples peak at -9)");
        auto p2 = fresh (sr);
        run (*p2, sr, 3.0, sine (sr, 997.0, -0.5));
        check (std::abs (p2->getStats().get().truePeakMax + 0.5f) < 0.2f, "997 Hz at -0.5: " + fmt (p2->getStats().get().truePeakMax));
    }

    std::cout << "Silence and the absolute gate: nothing measured" << std::endl;
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        run (*p, sr, 5.0, [] (juce::int64, float& l, float& r) { l = r = 0.0f; });
        check (p->getStats().get().integrated <= lvis::silence, "integrated stays empty");
        auto adv = NumbersView::makeAdvice (p->getStats().get(), p->currentTarget(), {}, false);
        check (! adv.empty() && adv[0].text.contains ("play"), "advice: " + adv[0].text);
    }

    std::cout << "Mono track (one channel): -23 dBFS sine reads -26 LUFS (one channel)" << std::endl;
    {
        const double sr = 48000.0;
        auto p = std::make_unique<VistaProcessor>();
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add (juce::AudioChannelSet::mono());
        mono.outputBuses.add (juce::AudioChannelSet::mono());
        check (p->setBusesLayout (mono), "mono layout accepted");
        p->setRateAndBufferSizeDetails (sr, 512);
        p->prepareToPlay (sr, 512);
        run (*p, sr, 10.0, sine (sr, 1000.0, -23.0), {}, 1);
        check (std::abs (p->getStats().get().integrated + 26.01f) < 0.1f, "integrated " + fmt (p->getStats().get().integrated));
    }

    std::cout << "Sound passes untouched; PAUSA and REINICIAR" << std::endl;
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        juce::Random rnd (3);
        juce::AudioBuffer<float> buf (2, 512), copy;
        juce::MidiBuffer midi;
        bool same = true;
        for (int k = 0; k < 50; ++k)
        {
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) buf.setSample (c, i, rnd.nextFloat() * 2.0f - 1.0f);
            copy.makeCopyOf (buf);
            p->processBlock (buf, midi);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) same = same && buf.getSample (c, i) == copy.getSample (c, i);
        }
        check (same, "bit for bit");
        p->pullSteps();
        const double before = p->getStats().get().seconds;
        p->setPaused (true);
        run (*p, sr, 2.0, sine (sr, 1000.0, -10.0));
        check (std::abs (p->getStats().get().seconds - before) < 0.01, "paused: time stays at " + juce::String (before, 1) + " s");
        p->setPaused (false);
        p->resetMeasurements();
        check (p->getStats().get().seconds == 0.0 && p->getStats().shortHistory().empty(), "reset clears everything");
        run (*p, sr, 12.0, sine (sr, 1000.0, -23.0));
        check (std::abs (p->getStats().get().integrated + 23.0f) < 0.1f, "measures again after reset: " + fmt (p->getStats().get().integrated));
        check (p->makeLog().contains ("Integrado (LUFS),-23"), "log has the integrated value");
    }

    std::cout << "VU: 1 kHz sine at -18 dBFS reads 0 VU, at -28 reads -10" << std::endl;
    for (double lvl : { -18.0, -28.0 })
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        run (*p, sr, 2.0, sine (sr, 1000.0, lvl));   // AES17: a sine at -18 dBFS (peak)
        const float vu = VuView::vuOf (p->getVuLevel (0));
        check (std::abs (vu - (float) (lvl + 18.0)) < 0.2f, "VU " + fmt (vu));
    }

    std::cout << "Advice" << std::endl;
    {
        lvis::Summary s;
        s.integrated = -9.0f; s.truePeakMax = 0.2f; s.seconds = 60.0; s.lra = 4.0f;
        StereoState st; st.active = true; st.corr = -0.3f; st.balanceDb = 0.0f;
        auto a = NumbersView::makeAdvice (s, lvis::targets[0], st, true);
        check (a.size() >= 2 && a[0].level == 2 && a[0].text.contains ("pico real"), "1st: " + a[0].text);
        check (a[1].level == 2 && a[1].text.contains ("fase"), "2nd: " + a[1].text);
        s.truePeakMax = -1.5f; st.corr = 0.6f;
        a = NumbersView::makeAdvice (s, lvis::targets[0], st, true);
        check (a[0].text.contains ("-2") || a[0].text.contains (juce::String::fromUTF8 ("\xe2\x88\x92") + "2"), "Spotify asks -2 dBTP when loud: " + a[0].text);
        s.integrated = -14.3f; s.truePeakMax = -2.5f;
        a = NumbersView::makeAdvice (s, lvis::targets[0], st, true);
        check (a.size() == 1 && a[0].level == 0, "all good: " + a[0].text);
    }

    std::cout << "Accents" << std::endl;
    {
        juce::String all;
        auto h = vistaHelp();
        all << h.plugin << h.summary;
        for (auto& sec : h.sections) { all << sec.title; for (auto& it : sec.items) all << it.name << it.text; }
        lvis::Summary s; s.integrated = -20.0f; s.truePeakMax = 0.5f; s.seconds = 30.0; s.lra = 20.0f;
        StereoState st; st.active = true; st.corr = -0.5f; st.balanceDb = 3.0f;
        for (auto& t : lvis::targets)
            for (auto& a : NumbersView::makeAdvice (s, t, st, true)) all << a.text;
        check (! all.contains (juce::String::fromUTF8 ("\xc3\x83")) && ! all.contains (juce::String::fromUTF8 ("\xc3\x82")), "no broken accents in help or advice");
    }

    // Picture: a song-like signal (kick, bass, wide pads, hats) that gets louder in the chorus.
    if (argc > 1)
    {
        const double sr = 48000.0;
        auto p = fresh (sr);
        if (auto* prm = p->apvts.getParameter ("specch")) prm->setValueNotifyingHost (prm->convertTo0to1 (2.0f));   // Todo
        if (auto* prm = p->apvts.getParameter ("vuref")) prm->setValueNotifyingHost (prm->convertTo0to1 (2.0f));   // 0 VU = -10 (loud master)
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* editor = dynamic_cast<VistaEditor*> (ed.get());
        juce::Random rnd (11);
        juce::IIRFilter lpL, lpR, hpL, hpR, bp;
        lpL.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 900.0));
        lpR.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 900.0));
        hpL.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 7000.0));
        hpR.setCoefficients (juce::IIRCoefficients::makeHighPass (sr, 7000.0));
        bp.setCoefficients (juce::IIRCoefficients::makeBandPass (sr, 1500.0, 0.8));
        const double secs = 75.0;
        run (*p, sr, secs, [&] (juce::int64 i, float& l, float& r)
        {
            const double t = (double) i / sr;
            const double beat = std::fmod (t, 0.5);
            const double chorus = (t > 30.0 && t < 55.0) || t > 65.0 ? 1.0 : 0.45;
            const double env = std::exp (-beat * 18.0);
            const float kick = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * (50.0 + 80.0 * env) * beat) * env * 0.55);
            const float bass = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t) * 0.22 * chorus);
            const float padL = lpL.processSingleSampleRaw (rnd.nextFloat() - 0.5f) * 0.5f, padR = lpR.processSingleSampleRaw (rnd.nextFloat() - 0.5f) * 0.5f;
            const float voc = bp.processSingleSampleRaw (rnd.nextFloat() - 0.5f) * 0.5f * (float) (0.6 + 0.4 * std::sin (t * 3.0));
            const float hat = (std::fmod (t, 0.25) < 0.03 ? 1.0f : 0.0f);
            const float hL = hpL.processSingleSampleRaw (rnd.nextFloat() - 0.5f) * 0.35f * hat, hR = hpR.processSingleSampleRaw (rnd.nextFloat() - 0.5f) * 0.25f * hat;
            const float g = (float) (0.55 + 0.45 * chorus);
            l = juce::jlimit (-0.98f, 0.98f, (kick + bass + padL * (float) chorus + voc + hL) * g * 1.15f);
            r = juce::jlimit (-0.98f, 0.98f, (kick + bass + padR * (float) chorus + voc + hR) * g * 1.05f);
        }, [&] { editor->refreshNow(); });
        editor->refreshNow();
        const auto& s = p->getStats().get();
        std::cout << "  song: I " << s.integrated << " LRA " << s.lra << " TP " << s.truePeakMax << std::endl;
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png;
        out.deleteFile();
        juce::FileOutputStream os (out);
        check (os.openedOk() && png.writeImageToStream (img, os), "interface rendered to " + out.getFullPathName());
        ed.reset();
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
