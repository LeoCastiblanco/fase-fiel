// Tests for LACH Seventy: sounds, sequencer timing, conditions, state, accents, pictures.
// Usage: LACHSeventyTests [interfaz.png]   (with a path it also saves pictures of the interface)
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <iostream>

using namespace seventy;

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

struct FakeHead : public juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

/** Plays `bars` bars at 120 bpm through the processor; returns the audio. */
static juce::AudioBuffer<float> playBars (SeventyProcessor& p, FakeHead& head, double bars, int block = 480)
{
    const double sr = 48000.0;
    const int total = (int) (bars * 4.0 * 60.0 / head.bpm * sr);
    juce::AudioBuffer<float> out (2, total);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < total; pos += block)
    {
        const int n = juce::jmin (block, total - pos);
        juce::AudioBuffer<float> b (buf.getArrayOfWritePointers(), 2, n);
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, n);
        head.ppq += n / sr * head.bpm / 60.0;
    }
    return out;
}

static void testSounds()
{
    std::cout << "Sounds" << std::endl;
    for (int kit = 0; kit < kitNames().size(); ++kit)
    {
        bool allOk = true;
        juce::String bad;
        for (int t = 0; t < numTracks; ++t)
            for (int v = 0; v < voicesForTrack (t); ++v)
                for (int c = 0; c < 2; ++c)
                {
                    SoundSettings s; s.kit = kit; s.colour = c == 1;
                    auto b = renderTrack (t, v, s, {}, nullptr, 48000.0);
                    float pk = 0.0f; bool finite = true;
                    for (auto x : b) { pk = juce::jmax (pk, std::abs (x)); finite &= std::isfinite (x); }
                    const bool ok = finite && ! b.empty() && pk > 0.05f && pk < 0.95f && b.size() < 48000 * 3;
                    if (! ok) { allOk = false; bad << SeventyProcessor::trackName (t) << "/" << v << "/" << c << " pk=" << pk << " len=" << (int) b.size() << " "; }
                }
        check (allOk, "kit " + kitNames()[kit] + ": every sound renders cleanly " + bad);
    }
    // knobs change the sound
    SoundSettings a, b; b.towel = 0.9f; b.decay = 0.1f;
    const auto sa = renderTrack (snare, 0, a, {}, nullptr, 48000.0), sb = renderTrack (snare, 0, b, {}, nullptr, 48000.0);
    check (sb.size() < sa.size(), "TOALLA + DECAY shorten the snare (" + juce::String ((int) sa.size()) + " -> " + juce::String ((int) sb.size()) + ")");
    SoundSettings hi; hi.attack = 1.0f;
    const auto sh = renderTrack (kick, 0, hi, {}, nullptr, 48000.0), sn = renderTrack (kick, 0, a, {}, nullptr, 48000.0);
    auto energyAfter = [] (const std::vector<float>& v, int from, int to) { double e = 0; for (int i = from; i < to && i < (int) v.size(); ++i) e += v[(size_t) i] * v[(size_t) i]; return e; };
    const double ratioHard = energyAfter (sh, 0, 240) / (energyAfter (sh, 240, 4800) + 1e-9);
    const double ratioNorm = energyAfter (sn, 0, 240) / (energyAfter (sn, 240, 4800) + 1e-9);
    check (ratioHard > ratioNorm * 1.3, "ATAQUE up makes the hit snap (" + juce::String (ratioNorm, 3) + " -> " + juce::String (ratioHard, 3) + ")");
}

static void testSequencer()
{
    std::cout << "Sequencer" << std::endl;
    SeventyProcessor p;
    FakeHead head;
    p.setPlayHead (&head);
    p.setRateAndBufferSizeDetails (48000.0, 480);
    p.prepareToPlay (48000.0, 480);
    p.renderAllNow();

    // pattern A (factory funk): count kicks in VAR 1
    int expected = 0;
    for (int i = 0; i < 16; ++i) expected += p.bank.get (0, 0, kick, i).on() ? 1 : 0;
    auto audio = playBars (p, head, 2.0);
    check (p.getHitCount (kick) == expected * 2, "pattern A: " + juce::String (p.getHitCount (kick)) + " kicks in 2 bars (expected " + juce::String (expected * 2) + ")");
    float pk = 0.0f; bool finite = true;
    for (int c = 0; c < 2; ++c) for (int i = 0; i < audio.getNumSamples(); ++i) { const float x = audio.getSample (c, i); finite &= std::isfinite (x); pk = juce::jmax (pk, std::abs (x)); }
    check (finite && pk > 0.05f && pk < 1.2f, "output is clean (peak " + juce::String (pk, 3) + ")");

    // first kick on time: the first loud sample should be at the very start
    int first = -1;
    for (int i = 0; i < audio.getNumSamples(); ++i) if (std::abs (audio.getSample (0, i)) > 0.02f) { first = i; break; }
    check (first >= 0 && first < 200, "first hit on the downbeat (sample " + juce::String (first) + ")");

    // a custom pattern: ratchet x3 + condition 1:2 + probability 0
    const int P = 9;
    p.clearSlot (P, 0);
    Step r; r.vel = 100; r.ratchet = 3;
    p.setStep (P, 0, snare, 0, r);
    Step c; c.vel = 100; c.cond = 1;     // 1:2
    p.setStep (P, 0, rim, 4, c);
    Step z; z.vel = 100; z.prob = 0;
    p.setStep (P, 0, hat, 8, z);
    Step f; f.vel = 100; f.flam = true;
    p.setStep (P, 0, conga, 12, f);
    auto stopAndRewind = [&]
    {
        head.playing = false;
        playBars (p, head, 0.05);
        head.ppq = 0.0;
        head.playing = true;
    };
    stopAndRewind();
    p.setEditPattern (P);
    const int s0 = p.getHitCount (snare), r0 = p.getHitCount (rim), h0 = p.getHitCount (hat), c0 = p.getHitCount (conga);
    playBars (p, head, 4.0);
    check (p.getHitCount (snare) - s0 == 12, "REDOBLE x3: 12 snare hits in 4 bars (" + juce::String (p.getHitCount (snare) - s0) + ")");
    check (p.getHitCount (rim) - r0 == 2, lach::u8 ("CONDICIÓN 1:2: 2 hits in 4 bars (") + juce::String (p.getHitCount (rim) - r0) + ")");
    check (p.getHitCount (hat) - h0 == 0, "PROB 0 %: never plays (" + juce::String (p.getHitCount (hat) - h0) + ")");
    check (p.getHitCount (conga) - c0 == 8, "FLAM: 2 hits per step (" + juce::String (p.getHitCount (conga) - c0) + ")");

    // polyrhythm: a 3-step track over 16-step master
    p.clearSlot (P, 1);
    stopAndRewind();
    p.setEditSlot (1);
    Step k; k.vel = 100;
    p.setStep (P, 1, tamb, 0, k);
    p.setLength (P, 1, tamb, 3);
    const int t0 = p.getHitCount (tamb);
    playBars (p, head, 3.0);   // 48 steps / 3 = 16 hits
    check (p.getHitCount (tamb) - t0 == 16, "3-step track: 16 hits in 3 bars (" + juce::String (p.getHitCount (tamb) - t0) + ")");

    // undo
    const auto before = p.bank.get (P, 1, tamb, 0);
    p.setStep (P, 1, tamb, 0, Step {});
    p.undoManager.undo();
    check (p.bank.get (P, 1, tamb, 0) == before, "undo brings a step back");
    p.setPlayHead (nullptr);
    p.releaseResources();
}

static void testSpread()
{
    std::cout << "Repartir" << std::endl;
    auto v = spreadHits (3, 8, 0);
    juce::String s; for (bool b : v) s << (b ? "x" : ".");
    check (s == "x..x..x." || s == "x..x.x.." || s == "x.x..x..", "3 in 8 = " + s);
    int n = 0; for (bool b : spreadHits (5, 16, 2)) n += b ? 1 : 0;
    check (n == 5, "5 in 16 rotated keeps 5 hits");
}

static void testState()
{
    std::cout << "State" << std::endl;
    SeventyProcessor a;
    a.prepareToPlay (48000.0, 512);
    Step s; s.vel = 77; s.ratchet = 2; s.cond = 3; s.nudge = -9; s.voice = 2; s.colour = true;
    a.setStep (12, 2, toms, 5, s);
    a.setLength (12, 2, toms, 24);
    a.apvts.getParameter ("t3_towel")->setValueNotifyingHost (0.81f);
    // a small sample
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("seventy-test.wav");
    {
        tmp.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (tmp), 44100.0, 1, 16, {}, 0));
        juce::AudioBuffer<float> b (1, 8820);
        for (int i = 0; i < 8820; ++i) b.setSample (0, i, 0.6f * std::sin (i * 0.05f) * std::exp (-i / 2000.0f));
        w->writeFromAudioSampleBuffer (b, 0, 8820);
    }
    check (a.loadSample (snare, tmp), "loads a WAV sample");
    a.renderAllNow();
    juce::MemoryBlock mb;
    a.getStateInformation (mb);
    SeventyProcessor b;
    b.setStateInformation (mb.getData(), (int) mb.getSize());
    check (b.bank.get (12, 2, toms, 5) == s, "a step survives save / load");
    check (b.bank.length (12, 2, toms) == 24, "track length survives save / load");
    check (std::abs (b.apvts.getRawParameterValue ("t3_towel")->load() - 0.81f) < 0.01f, "a knob survives save / load");
    check (b.getSampleName (snare) == "seventy-test.wav" && std::abs (b.getSampleSeconds (snare) - 0.2) < 0.01, "the sample is saved inside the project");
    tmp.deleteFile();
}

static bool hasMojibake (const juce::String& s) { return s.contains (juce::String::fromUTF8 ("Ã")) || s.contains (juce::String::fromUTF8 ("Â")); }

static void testAccents()
{
    std::cout << "Accents" << std::endl;
    juce::StringArray bad;
    auto h = seventyHelp();
    for (auto& sec : h.sections)
    {
        if (hasMojibake (sec.title)) bad.add (sec.title);
        for (auto& it : sec.items) if (hasMojibake (it.name) || hasMojibake (it.text)) bad.add (it.name);
    }
    SeventyProcessor p;
    for (auto* prm : p.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm)) if (hasMojibake (r->getName (100))) bad.add (r->getName (100));
    for (int c = 0; c < numConditions; ++c) if (hasMojibake (conditionName (c))) bad.add (conditionName (c));
    // every text in the editor
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    std::function<void (juce::Component*)> scan = [&] (juce::Component* c)
    {
        if (auto* b = dynamic_cast<juce::Button*> (c)) { if (hasMojibake (b->getButtonText()) || hasMojibake (b->getTooltip())) bad.add (b->getButtonText()); }
        if (auto* tc = dynamic_cast<juce::SettableTooltipClient*> (c)) if (hasMojibake (tc->getTooltip())) bad.add (tc->getTooltip());
        if (auto* k = dynamic_cast<Knob*> (c)) if (hasMojibake (k->title)) bad.add (k->title);
        for (auto* ch : c->getChildren()) scan (ch);
    };
    scan (ed.get());
    check (bad.isEmpty(), "no broken accents anywhere " + bad.joinIntoString (" | "));
    ed.reset();
}

static void savePng (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png;
    check (os.openedOk() && png.writeImageToStream (img, os), "picture " + f.getFileName());
}

static void testPictures (const juce::File& file)
{
    std::cout << "Pictures" << std::endl;
    SeventyProcessor p;
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    ed->setSize (MainPanel::W, MainPanel::H);
    auto* se = dynamic_cast<SeventyEditor*> (ed.get());
    auto& grid = se->getPanel().getGrid();
    grid.selectedTrack = 1; grid.selectedStep = 12;
    if (grid.onSelectionChanged) grid.onSelectionChanged();
    se->getPanel().refreshNow();
    savePng (*ed, file);

    // with a sample on the snare
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("mi-redoblante-seco.wav");
    {
        tmp.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (tmp), 44100.0, 1, 16, {}, 0));
        juce::AudioBuffer<float> b (1, 18000);
        juce::Random r (3);
        for (int i = 0; i < 18000; ++i) b.setSample (0, i, (r.nextFloat() * 2.0f - 1.0f) * std::exp (-i / 2500.0f) * (0.6f + 0.4f * std::sin (i * 0.03f)));
        w->writeFromAudioSampleBuffer (b, 0, 18000);
    }
    p.loadSample (snare, tmp);
    se->getPanel().refreshNow();
    savePng (*ed, file.getSiblingFile (file.getFileNameWithoutExtension() + "-sample.png"));
    tmp.deleteFile();
    ed.reset();
    // help panel
    SeventyProcessor q;
    q.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed2 (q.createEditor());
    ed2->setSize (MainPanel::W, MainPanel::H);
    check (lach::saveHelpSnapshot (*ed2, file.getSiblingFile (file.getFileNameWithoutExtension() + "-ayuda.png")), "help panel picture");
}

/** LSV_RENDER=/path/demo.wav: plays patterns A..H (2 bars each, 100 bpm) and saves them; prints the CPU cost. */
static bool renderDemo()
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("LSV_RENDER", {});
    if (path.isEmpty()) return false;
    SeventyProcessor p;
    FakeHead head; head.bpm = 100.0;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 480);
    p.renderAllNow();
    juce::AudioBuffer<float> all (2, 0);
    double secs = 0.0, cpu = 0.0;
    for (int pt = 0; pt < 8; ++pt)
    {
        head.playing = false; playBars (p, head, 0.02); head.ppq = 0.0; head.playing = true;
        p.setEditPattern (pt);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto a = playBars (p, head, 2.0);
        cpu += juce::Time::getMillisecondCounterHiRes() - t0;
        secs += a.getNumSamples() / 48000.0;
        const int old = all.getNumSamples();
        all.setSize (2, old + a.getNumSamples(), true);
        for (int c = 0; c < 2; ++c) all.copyFrom (c, old, a, c, 0, a.getNumSamples());
    }
    juce::File f (path);
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), 48000.0, 2, 24, {}, 0));
    w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
    std::cout << "rendered " << secs << " s in " << cpu << " ms (" << (cpu / 10.0 / secs) << " % of one core)" << std::endl;
    p.setPlayHead (nullptr);
    return true;
}

static void setP (SeventyProcessor& p, const juce::String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

/** Plays one snare (audition, transport stopped) and returns 1.2 s of audio. */
static juce::AudioBuffer<float> oneSnare (std::function<void (SeventyProcessor&)> setup)
{
    SeventyProcessor p;
    p.setRateAndBufferSizeDetails (48000.0, 480);
    p.prepareToPlay (48000.0, 480);
    setup (p);
    p.renderAllNow();
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> out (2, 57600), b (2, 480);
    // let the knobs settle, then hit
    for (int i = 0; i < 20; ++i) { b.clear(); p.processBlock (b, midi); }
    p.audition (snare, 0, 0.9f);
    for (int pos = 0; pos < out.getNumSamples(); pos += 480)
    {
        p.processBlock (b, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, b, c, 0, 480);
    }
    return out;
}

static void testFx()
{
    std::cout << "Effects per sound" << std::endl;
    // TAPE DELAY: MEZCLA up on the snare alone gives an echo 1/4 later (0.6 s at 100 bpm)
    auto dry = oneSnare ([] (SeventyProcessor&) {});
    auto echo = oneSnare ([] (SeventyProcessor& p) { setP (p, "t1_dly_mix", 0.6f); setP (p, "t1_dly_time", 0.5f); });
    const float e0 = dry.getRMSLevel (0, 27500, 6000), e1 = echo.getRMSLevel (0, 27500, 6000);
    check (e1 > 0.01f && e1 > e0 * 4.0f, "TAPE DELAY of the snare: echo at 1/4 (" + juce::String (e0, 4) + " -> " + juce::String (e1, 4) + ")");

    // extreme effects on the KICK do not touch a snare hit
    auto kickFx = oneSnare ([] (SeventyProcessor& p)
    {
        setP (p, "t0_tape_drive", 1.0f); setP (p, "t0_comp_amount", 1.0f); setP (p, "t0_comp_crush", 1.0f);
        setP (p, "t0_dly_mix", 1.0f); setP (p, "t0_room_mix", 1.0f); setP (p, "t0_tape_bright", 0.0f);
    });
    float diff = 0.0f;
    for (int i = 0; i < dry.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (dry.getSample (0, i) - kickFx.getSample (0, i)));
    check (diff < 1.0e-5f, "kick effects leave the snare alone (max difference " + juce::String (diff, 7) + ")");

    // the snare's own tape does change it
    auto snFx = oneSnare ([] (SeventyProcessor& p) { setP (p, "t1_tape_drive", 1.0f); setP (p, "t1_tape_bright", 0.0f); });
    diff = 0.0f;
    for (int i = 0; i < dry.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (dry.getSample (0, i) - snFx.getSample (0, i)));
    check (diff > 0.01f, "the snare's own CINTA changes the snare (" + juce::String (diff, 4) + ")");

    // everything starts off (LEO): no saturation, compression, echo or room until you turn it on
    {
        SeventyProcessor d;
        bool allOff = true;
        for (int st = 0; st <= SeventyProcessor::masterStrip; ++st)
            for (auto* id : { "tape_drive", "tape_wow", "tape_noise", "comp_amount", "comp_pump", "dly_mix", "room_mix" })
                allOff &= d.apvts.getRawParameterValue (SeventyProcessor::fxPrefix (st) + id)->load() < 1e-6f;
        check (allOff, "all effects start OFF (every sound and MASTER)");
    }

    // a knob moved while on the kick, then pointed at the snare: the snare keeps its value
    SeventyProcessor p;
    {
        Knob k (p.apvts, "t0_tape_drive", "SATURACION");
        k.slider.setValue (0.9, juce::sendNotificationSync);
        k.attach ("t1_tape_drive");
        const float kv = p.apvts.getRawParameterValue ("t0_tape_drive")->load();
        const float sv = p.apvts.getRawParameterValue ("t1_tape_drive")->load();
        check (std::abs (kv - 0.9f) < 0.01f && std::abs (sv - 0.0f) < 0.01f,
               "knob on BOMBO moves only BOMBO (bombo " + juce::String (kv, 2) + ", redoblante " + juce::String (sv, 2) + ")");
        k.slider.setValue (0.4, juce::sendNotificationSync);
        check (std::abs (p.apvts.getRawParameterValue ("t0_tape_drive")->load() - 0.9f) < 0.01f
               && std::abs (p.apvts.getRawParameterValue ("t1_tape_drive")->load() - 0.4f) < 0.01f, "after switching, the knob moves only REDOBLANTE");
    }
}

static void testSwing()
{
    std::cout << "Swing per sound" << std::endl;
    SeventyProcessor p;
    setP (p, "swing", 50.0f);
    setP (p, "t3_swing", 66.0f);
    check (std::abs (p.trackSwing (kick)) < 1e-6 && std::abs (p.trackSwing (hat) - 0.32) < 0.002,
           "GLOBAL straight, HI-HAT with its own 66 % (" + juce::String (p.trackSwing (kick), 3) + " / " + juce::String (p.trackSwing (hat), 3) + ")");
    setP (p, "swing", 58.0f);
    check (std::abs (p.trackSwing (kick) - 0.16) < 0.002 && std::abs (p.trackSwing (hat) - 0.32) < 0.002, "moving the global SWING moves the GLOBAL sounds only");
    setP (p, "t3_swing", 49.0f);
    check (std::abs (p.trackSwing (hat) - 0.16) < 0.002, "back to GLOBAL follows the global SWING");
    check (p.apvts.getParameter ("t3_swing")->getText (0.0f, 20) == "GLOBAL", "the knob says GLOBAL");

    // timing: a snare on step 2 (an off 16th) lands later with its own swing
    auto onset = [] (float own)
    {
        SeventyProcessor q;
        FakeHead head;
        q.setPlayHead (&head);
        q.setRateAndBufferSizeDetails (48000.0, 480);
        q.prepareToPlay (48000.0, 480);
        setP (q, "swing", 50.0f);
        setP (q, "t1_swing", own);
        for (int t = 0; t < numTracks; ++t) for (int i = 0; i < 64; ++i) q.bank.set (0, 0, t, i, Step {});
        Step st; st.vel = 120; st.ratchet = 1; st.prob = 100;
        q.bank.set (0, 0, snare, 1, st);
        q.renderAllNow();
        auto out = playBars (q, head, 0.25);
        for (int i = 0; i < out.getNumSamples(); ++i) if (std::abs (out.getSample (0, i)) > 0.01f) return i;
        return -1;
    };
    const int straight = onset (49.0f), swung = onset (66.0f);
    // at 120 bpm a 16th = 6000 samples; 66 % pushes it by 0.32 of a 16th = 1920
    check (straight > 0 && std::abs ((swung - straight) - 1920) < 60, "own swing moves the snare " + juce::String (swung - straight) + " samples (expected ~1920)");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<SeventyProcessor>()) return 0;
    if (renderDemo()) return 0;
    testSounds();
    testSpread();
    testSequencer();
    testFx();
    testSwing();
    testState();
    testAccents();
    if (argc > 1) testPictures (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
