// Tests for LACH Strummer. Run with an optional picture path: LACHStrummerTests interfaz.png
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

struct Out { juce::int64 time; bool on; int note, vel; };

/** Feeds a list of (sample, on, note, vel) through the engine in blocks and collects what comes out. */
static std::vector<Out> run (const strum::Settings& s, std::vector<Out> in, int totalSamples, double sr = 48000.0, int block = 256)
{
    strum::Engine e;
    e.prepare (sr);
    std::vector<Out> out;
    for (int start = 0; start < totalSamples; start += block)
    {
        juce::MidiBuffer m;
        for (auto& ev : in)
            if (ev.time >= start && ev.time < start + block)
                m.addEvent (ev.on ? juce::MidiMessage::noteOn (1, ev.note, (juce::uint8) ev.vel) : juce::MidiMessage::noteOff (1, ev.note),
                            (int) (ev.time - start));
        e.process (m, block, s, 0.0, 120.0, false);
        for (const auto meta : m)
        {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn()) out.push_back ({ start + meta.samplePosition, true, msg.getNoteNumber(), msg.getVelocity() });
            else if (msg.isNoteOff()) out.push_back ({ start + meta.samplePosition, false, msg.getNoteNumber(), 0 });
        }
    }
    return out;
}

static std::vector<Out> ons (const std::vector<Out>& v) { std::vector<Out> r; for (auto& e : v) if (e.on) r.push_back (e); return r; }

static bool balanced (const std::vector<Out>& v)
{
    std::map<int, int> count;
    for (auto& e : v)
    {
        count[e.note] += e.on ? 1 : -1;
        if (count[e.note] < 0) return false;   // off before on
    }
    for (auto& c : count) if (c.second != 0) return false;
    return true;
}

static std::vector<Out> chord (std::initializer_list<int> notes, juce::int64 at, juce::int64 len, int vel = 100)
{
    std::vector<Out> v;
    for (int n : notes) v.push_back ({ at, true, n, vel });
    for (int n : notes) v.push_back ({ at + len, false, n, 0 });
    return v;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<StrummerProcessor>()) return 0;

    const double sr = 48000.0;
    std::cout << "LACH Strummer tests" << std::endl;

    {
        strum::Settings s; s.totalMs = 60.0; s.direction = strum::Up;
        auto out = run (s, chord ({ 64, 60, 67 }, 1000, 24000), 48000);
        auto o = ons (out);
        check (o.size() == 3 && o[0].note == 60 && o[1].note == 64 && o[2].note == 67, "UP: low to high");
        check (o.size() == 3 && std::abs ((o[2].time - o[0].time) - 0.060 * sr) <= 2, "SPEED: first to last note = 60 ms");
        check (o.size() == 3 && std::abs ((o[1].time - o[0].time) - 0.030 * sr) <= 2, "notes evenly spread with CURVE 0");
        check (o.size() == 3 && o[0].time - 1000 <= (juce::int64) (0.013 * sr), "small wait to gather the chord (<= 13 ms)");
        check (balanced (out), "every note-on has its note-off");
        // Note lengths kept: each off is 24000 samples after its own on.
        bool lens = true;
        for (auto& on : o)
            for (auto& e : out) if (! e.on && e.note == on.note && std::abs ((e.time - on.time) - 24000) > 1) lens = false;
        check (lens, "note lengths kept (off moved with its on)");
    }
    {
        strum::Settings s; s.totalMs = 60.0; s.direction = strum::Down;
        auto o = ons (run (s, chord ({ 60, 64, 67 }, 0, 24000), 48000));
        check (o.size() == 3 && o[0].note == 67 && o[2].note == 60, "DOWN: high to low");
    }
    {
        strum::Settings s; s.totalMs = 30.0; s.direction = strum::Alternate;
        auto in = chord ({ 60, 64, 67 }, 0, 12000);
        auto b = chord ({ 60, 64, 67 }, 24000, 12000);
        in.insert (in.end(), b.begin(), b.end());
        auto o = ons (run (s, in, 48000));
        check (o.size() == 6 && o[0].note == 60 && o[3].note == 67, "ALTERNATE: up, then down");
    }
    {
        strum::Settings s; s.totalMs = 60.0; s.velocity = -0.5f;
        auto o = ons (run (s, chord ({ 60, 64, 67 }, 0, 24000, 100), 48000));
        check (o.size() == 3 && o[0].vel == 100 && o[2].vel == 50, "VELOCITY -50%: last note half as strong");
    }
    {
        strum::Settings s; s.totalMs = 60.0; s.curve = 1.0f;
        auto o = ons (run (s, chord ({ 60, 64, 67, 72 }, 0, 24000), 48000));
        check (o.size() == 4 && (o[1].time - o[0].time) > (o[3].time - o[2].time), "CURVE +: starts slow, speeds up");
    }
    {
        strum::Settings s; s.totalMs = 80.0; s.chordsOnly = true; s.velocity = -0.5f;
        auto out = run (s, { { 100, true, 60, 90 }, { 9000, false, 60, 0 } }, 24000);
        auto o = ons (out);
        check (o.size() == 1 && o[0].vel == 90 && balanced (out), "SOLO ACORDES: single note passes untouched");
    }
    {
        strum::Settings s; s.active = false; s.totalMs = 80.0;
        auto o = ons (run (s, chord ({ 60, 64, 67 }, 300, 2000), 8000));
        check (o.size() == 3 && o[0].time == 300 && o[2].time == 300, "ACTIVO off: notes pass right away");
    }
    {
        // Very short notes (shorter than the strum) are not lost.
        strum::Settings s; s.totalMs = 200.0;
        auto out = run (s, chord ({ 60, 64, 67, 71 }, 0, 480), 48000);
        check (ons (out).size() == 4 && balanced (out), "short chord: all notes still play, none stuck");
    }
    {
        // Fast repeated chords, humanize, random: never a stuck note.
        strum::Settings s; s.totalMs = 120.0; s.humanize = 1.0f; s.direction = strum::Random;
        std::vector<Out> in;
        for (int i = 0; i < 40; ++i) { auto c = chord ({ 60, 64, 67, 70, 74 }, i * 2400, 1000 + (i % 3) * 600); in.insert (in.end(), c.begin(), c.end()); }
        auto out = run (s, in, 48000 * 3, sr, 512);
        check (ons (out).size() >= 150 && balanced (out), "200 fast notes with HUMANIZE + RANDOM: nothing stuck");
    }
    {
        // Processor: state save/load and sync speed.
        StrummerProcessor p;
        p.setRateAndBufferSizeDetails (sr, 512);
        p.prepareToPlay (sr, 512);
        p.apvts.getParameter ("direction")->setValueNotifyingHost (p.apvts.getParameter ("direction")->convertTo0to1 (2.0f));
        p.apvts.getParameter ("sync")->setValueNotifyingHost (1.0f);
        check (std::abs (p.currentSettings().totalMs - 0.125 * 500.0) < 0.01, "SYNC 1/32 at 120 BPM = 62.5 ms");
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        StrummerProcessor q;
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.currentSettings().direction == strum::Alternate, "settings saved with the session");

        juce::AudioBuffer<float> audio (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        p.processBlock (audio, midi);
        check (audio.getMagnitude (0, 512) == 0.0f, "makes no sound of its own");

        // Interface pictures.
        if (argc > 1)
        {
            juce::MidiBuffer chordIn;
            for (int n : { 48, 55, 60, 64, 67, 72 }) chordIn.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
            p.apvts.getParameter ("sync")->setValueNotifyingHost (0.0f);
            p.apvts.getParameter ("direction")->setValueNotifyingHost (0.0f);
            for (int i = 0; i < 4; ++i) { p.processBlock (audio, chordIn); chordIn.clear(); }
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setSize (StrummerEditor::baseWidth, StrummerEditor::baseHeight);
            for (auto* c : ed->getChildren()) c->resized();
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat png;
            check (os.openedOk() && png.writeImageToStream (img, os), "interface picture saved to " + f.getFullPathName());
        }
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
