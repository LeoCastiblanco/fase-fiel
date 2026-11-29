// Tests for LACH Chords. Run: LACHChordsTests [folder for pictures]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "FALLA: " << msg << "\n"; } else std::cout << "ok: " << msg << "\n"; } while (0)

static juce::String notes (const Theory::Chord& c)
{
    juce::String s;
    for (int i = 0; i < c.count; ++i) s << ((c.root + c.iv[(size_t) i]) % 12) << " ";
    return s.trim();
}

static void theoryTests()
{
    // C major
    CHECK (notes (Theory::diatonic (0, 0, 0, 0)) == "0 4 7", "I de C mayor = C E G");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 6, 0), 0, 0) == juce::String::fromUTF8 ("B°"), "vii de C mayor = B°");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 0, Theory::c7), 0, 0) == "Cmaj7", "C + 7 = Cmaj7");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 4, Theory::c7), 0, 0) == "G7", "V7 = G7");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 1, Theory::c9), 0, 0) == "Dm9", "ii9 = Dm9");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 0, Theory::add9), 0, 0) == "Cadd9", "Cadd9");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 0, Theory::sus4), 0, 0) == "Csus4", "Csus4");
    // A minor
    juce::StringArray am;
    for (int d = 0; d < 7; ++d) am.add (Theory::chordName (Theory::diatonic (9, 1, d, 0), 9, 1));
    CHECK (am.joinIntoString (" ") == juce::String::fromUTF8 ("Am B° C Dm Em F G"), "acordes de La menor: " + am.joinIntoString (" "));
    // Flats in F major, harmonic minor V is major
    CHECK (Theory::chordName (Theory::diatonic (5, 0, 3, 0), 5, 0) == "Bb", "IV de F mayor = Bb");
    CHECK (Theory::chordName (Theory::diatonic (9, 2, 4, 0), 9, 2) == "E", "V de La menor armónica = E");
    CHECK (Theory::chordName (Theory::diatonic (4, 4, 1, 0), 4, 4) == "F", "II de Mi frigio = F");
    CHECK (Theory::roman (Theory::diatonic (9, 1, 5, 0)) == "VI", "romano VI");
    CHECK (Theory::degreeForPitchClass (0, 0, 1) == 0, "C# en C mayor cae al grado I");

    // Voice leading: C G Am F should move little.
    Theory::Voicing prev;
    int total = 0, maxJump = 0;
    for (int d : { 0, 4, 5, 3, 0 })
    {
        auto v = Theory::voice (Theory::diatonic (0, 0, d, 0), 60, 0, prev, true);
        if (prev.count > 0)
        {
            int moved = 0;
            for (int i = 0; i < v.count; ++i) moved += std::abs (v.notes[(size_t) i] - prev.notes[(size_t) i]);
            total += moved; maxJump = juce::jmax (maxJump, moved);
        }
        prev = v;
    }
    CHECK (maxJump <= 5, "conducción de voces suave (salto máximo " + juce::String (maxJump) + " semitonos)");

    // Library is valid
    bool ok = true;
    for (auto& p : Theory::library())
        for (auto& s : p.steps) ok = ok && s.degree >= 0 && s.degree < 7 && ! p.steps.empty();
    CHECK (ok && Theory::library().size() >= 36, "biblioteca: " + juce::String ((int) Theory::library().size()) + " progresiones");
    for (int g = 0; g < Theory::numGenres; ++g)
        CHECK (Theory::progressionsForGenre (g).size() >= 5, "género " + Theory::genreNames()[g] + " tiene progresiones");
}

static void processorTests (const juce::File& pics)
{
    ChordsProcessor proc;
    const double sr = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);

    // MIDI in: key C (white key = degree I) in A minor -> Am chord + bass A on channel 2.
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    proc.processBlock (buf, midi);
    juce::Array<int> ch1, ch2;
    for (int b = 0; b < 4; ++b)
    {
        for (const auto m : midi)
        {
            if (m.getMessage().isNoteOn())
                (m.getMessage().getChannel() == 2 ? ch2 : ch1).add (m.getMessage().getNoteNumber() % 12);
        }
        midi.clear();
        proc.processBlock (buf, midi);
    }
    ch1.sort(); ch2.sort();
    juce::String s1; for (int n : ch1) s1 << n << " ";
    CHECK (ch1.size() == 3 && ch1.contains (9) && ch1.contains (0) && ch1.contains (4), "MIDI sale el acorde Am por el canal 1 (" + s1.trim() + ")");
    CHECK (ch2.size() == 1 && ch2[0] == 9, "MIDI sale el bajo A por el canal 2");
    CHECK (proc.isChordNoteOn (60) || proc.isChordNoteOn (57) || proc.isChordNoteOn (64), "la pantalla sabe qué notas suenan");

    // Release
    midi.clear();
    midi.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    proc.processBlock (buf, midi);
    int offs = 0;
    for (const auto m : midi) if (m.getMessage().isNoteOff()) ++offs;
    CHECK (offs == 4, "al soltar se apagan las 4 notas (acorde + bajo)");

    // Every preset: render a held chord for 1.5 s, then 1.5 s of release.
    const auto& fac = Presets::factory();
    CHECK (fac.size() == 50, "50 presets de fábrica");
    bool allClean = true;
    juce::String loudness;
    for (int i = 0; i < (int) fac.size(); ++i)
    {
        proc.loadPreset (i);
        proc.prepareToPlay (sr, block);
        double sum = 0.0; float peak = 0.0f; bool finite = true; long count = 0;
        for (int b = 0; b < (int) (3.0 * sr / block); ++b)
        {
            juce::MidiBuffer m;
            if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            if (b == (int) (1.5 * sr / block)) m.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            proc.processBlock (buf, m);
            for (int c = 0; c < 2; ++c)
            {
                const float* d = buf.getReadPointer (c);
                for (int k = 0; k < block; ++k)
                {
                    finite = finite && std::isfinite (d[k]);
                    peak = juce::jmax (peak, std::abs (d[k]));
                    if (b < (int) (1.5 * sr / block)) { sum += d[k] * d[k]; ++count; }
                }
            }
        }
        const double rmsDb = juce::Decibels::gainToDecibels (std::sqrt (sum / juce::jmax (1L, count)));
        loudness << fac[(size_t) i].name << ": " << juce::String (rmsDb, 1) << " dB RMS, pico " << juce::String (peak, 2) << "\n";
        if (! finite || peak > 1.2f || rmsDb < -40.0) { allClean = false; std::cout << "  preset con problema: " << fac[(size_t) i].name << "\n"; }
    }
    std::cout << loudness;
    CHECK (allClean, "los 50 presets suenan limpios (sin silencio, sin saturar, sin errores)");

    // User preset save / load
    proc.loadPreset (10);
    proc.apvts.getParameter ("cutoff")->setValueNotifyingHost (0.25f);
    const float cut = proc.apvts.getRawParameterValue ("cutoff")->load();
    CHECK (proc.saveUserPreset ("Prueba LACH"), "guardar preset propio");
    proc.loadPreset (0);
    const int idx = proc.presetNames().indexOf ("Prueba LACH");
    proc.loadPreset (idx);
    CHECK (std::abs (proc.apvts.getRawParameterValue ("cutoff")->load() - cut) < 1.0f, "cargar preset propio devuelve los mismos ajustes");
    Presets::userFolder().getChildFile ("Prueba LACH.lachpreset").deleteFile();

    // Progression + MIDI file
    proc.selectProgression (1, 0);
    CHECK (proc.chordForStep (0).degree == 0 && proc.chordForStep (1).degree == 5, "progresión reggaetón clásica i-VI-III-VII");
    auto f = proc.writeProgressionMidi (false);
    CHECK (f.existsAsFile() && f.getSize() > 50, "archivo MIDI para arrastrar: " + f.getFileName());
    auto fb = proc.writeProgressionMidi (true);
    CHECK (fb.existsAsFile(), "archivo MIDI del bajo");

    // Pictures of the interface
    if (pics != juce::File())
    {
        proc.loadPreset (0);
        proc.prepareToPlay (sr, block);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        proc.processBlock (buf, m);
        for (int b = 0; b < 8; ++b) { juce::MidiBuffer e; proc.processBlock (buf, e); }
        std::unique_ptr<ChordsEditor> ed (dynamic_cast<ChordsEditor*> (proc.createEditor()));
        ed->setSize (ChordsEditor::baseWidth, ChordsEditor::baseHeight);
        auto& panel = ed->getPanel();
        panel.refreshNow();
        juce::PNGImageFormat png;
        auto save = [&] (const juce::String& name)
        {
            panel.refreshNow();
            auto img = panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f);
            auto file = pics.getChildFile (name);
            file.deleteFile();
            if (auto os = file.createOutputStream()) png.writeImageToStream (img, *os);
            CHECK (file.existsAsFile(), "imagen " + name);
        };
        save ("interfaz.png");
        panel.showPage (true);
        save ("interfaz-sonido.png");
        proc.apvts.getParameter ("engine")->setValueNotifyingHost (proc.apvts.getParameter ("engine")->convertTo0to1 (1.0f));
        save ("interfaz-sonido-fm.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    theoryTests();
    processorTests (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getParentDirectory() : juce::File());
    std::cout << (failures == 0 ? "\nTODO OK\n" : "\nHAY FALLAS: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
