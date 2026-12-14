#include <vector>
#include <functional>
// Tests for LACH Chords. Run: LACHChordsTests [folder for pictures]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <iostream>

static int failures = 0;

/** A fake DAW transport: playing at 120 BPM, position advanced by the test. */
struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (120.0);
        p.setIsPlaying (true);
        p.setPpqPosition (ppq);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};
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
    // 10th: the chord's 3rd again on top (major on C, minor on Am)
    {
        auto top10 = [] (int degree, int colours) -> std::pair<int, int>
        {
            auto v = Theory::voice (Theory::diatonic (0, 0, degree, colours), 60, 0, {}, false);
            int top = 0, second = 0;
            for (int i = 0; i < v.count; ++i) top = juce::jmax (top, v.notes[(size_t) i]);
            for (int i = 0; i < v.count; ++i) if (v.notes[(size_t) i] < top) second = juce::jmax (second, v.notes[(size_t) i]);
            return { top, top - second };
        };
        auto [cTop, cGap] = top10 (0, Theory::c10);
        CHECK (cTop % 12 == 4 && cGap > 0, "C + 10: la nota mas aguda es E (3a mayor arriba)");
        auto [aTop, aGap] = top10 (5, Theory::c10);
        CHECK (aTop % 12 == 0 && aGap > 0, "Am + 10: la nota mas aguda es C (3a menor arriba)");
        auto [c7Top, c7Gap] = top10 (0, Theory::c10 | Theory::c7);
        CHECK (c7Top % 12 == 4, "Cmaj7 + 10: E arriba de todo");
        CHECK ((Theory::diatonic (0, 0, 0, Theory::c10 | Theory::sus4).dropped & Theory::c10) != 0, "sus4 + 10: sin 10 (no hay 3a)");
        CHECK (Theory::chordName (Theory::diatonic (0, 0, 0, Theory::c10), 0, 0) == "C", "C + 10 se sigue llamando C");
    }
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
    // Tensions follow the scale
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 3, Theory::c11), 0, 0) == "Fmaj7(#11)", "IV con 11 en C mayor = Fmaj7(#11) (B, no Bb)");
    CHECK (Theory::diatonic (0, 0, 4, Theory::c11).dropped == Theory::c11, "V con 11: la 11 es nota de evitar, se omite");
    CHECK (Theory::chordName (Theory::diatonic (9, 2, 4, Theory::c9), 9, 2) == "E7(b9)", "V9 en La menor armónica = E7(b9)");
    CHECK (Theory::diatonic (4, 4, 0, Theory::c9).dropped != 0, "i con 9 en Mi frigio: b9 se omite");
    CHECK (Theory::diatonic (0, 0, 2, Theory::six).dropped == Theory::six, "iii con 6 en C mayor: b6 se omite");
    CHECK (Theory::chordName (Theory::diatonic (9, 1, 0, Theory::c11), 9, 1) == "Am11", "i con 11 en La menor = Am11");
    CHECK (Theory::chordName (Theory::diatonic (0, 0, 4, Theory::c9), 0, 0) == "G9", "V9 en C mayor = G9");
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
        CHECK (Theory::progressionsForGenre (g).size() == (g == 9 ? 4u : 16u), "género " + Theory::genreNames()[g] + " tiene sus progresiones (" + juce::String ((int) Theory::progressionsForGenre (g).size()) + ")");
    CHECK (Theory::genreNames().size() == Theory::numGenres, "10 géneros con nombre");
    {
        // POP ELECTRÓNICO: hand-designed voicings, exact notes, transposed with the key
        const auto list = Theory::progressionsForGenre (9);
        const auto& neon = Theory::library()[(size_t) list[0]];
        auto notesOf = [] (const Theory::Voicing& v) { juce::String s; for (int i = 0; i < v.count; ++i) s << v.notes[(size_t) i] << " "; return s.trim(); };
        juce::StringArray namesB, notesB, bassB;
        for (auto& s : neon.steps)
        {
            const auto c = Theory::fixedChord (11, 0, Theory::fixedChords()[(size_t) s.fixed]);
            namesB.add (Theory::chordName (c, 11, 0));
            notesB.add (notesOf (Theory::voice (c, 60, 2, {}, true)));
            bassB.add (notesOf (Theory::bass (c, 1, 1)));
        }
        CHECK (namesB.joinIntoString (" ") == "Eadd9(no3) F#sus4/A# B F#add11 G#m7", "Neón en Si mayor: " + namesB.joinIntoString (" "));
        CHECK (notesB[0] == "52 59 66 71" && bassB[0] == "40", "Neón: E add9 con Si y Fa# arriba, como la captura (" + notesB[0] + " / bajo " + bassB[0] + ")");
        CHECK (notesB[1] == "61 66 71 73" && bassB[1] == "46", "Neón: F#sus4 sobre La# (" + notesB[1] + " / bajo " + bassB[1] + ")");
        CHECK (notesB[3] == "61 70 71 73", "Neón: cluster La#-Si-Do# en F#add11 (" + notesB[3] + ")");
        bool pedal = true;
        for (auto& n : notesB) pedal = pedal && n.contains ("71");
        CHECK (pedal, "Neón: el Si (B4) queda pedal en todos los acordes");
        const auto cC = Theory::fixedChord (0, 0, Theory::fixedChords()[(size_t) neon.steps[0].fixed]);
        CHECK (Theory::chordName (cC, 0, 0) == "Fadd9(no3)" && notesOf (Theory::voice (cC, 60, 0, {}, false)) == "53 60 67 72", "Neón transpuesto a C: Fadd9(no3) igual de conducido");
        bool allOk = true;
        for (int i : list)
            for (auto& s : Theory::library()[(size_t) i].steps)
                for (int k = 0; k < 12; ++k)
                {
                    const auto c = Theory::fixedChord (k, Theory::library()[(size_t) i].scale, Theory::fixedChords()[(size_t) s.fixed]);
                    const auto v = Theory::voice (c, 60, 0, {}, false);
                    const auto b = Theory::bass (c, 1, 1);
                    for (int n = 0; n < v.count; ++n) allOk = allOk && v.notes[(size_t) n] >= 40 && v.notes[(size_t) n] <= 90 && v.notes[(size_t) n] > b.notes[0];
                }
        CHECK (allOk, "ELECTROPOP: en las 12 tonalidades las notas quedan en registro y el bajo siempre abajo");
    }
    {
        // IV - V - vi in afrobeat (the Beéle-style loop), and every hit is marked
        bool found = false; int hitCount = 0;
        for (int i : Theory::progressionsForGenre (3))
        {
            const auto& p = Theory::library()[(size_t) i];
            if (p.steps.size() >= 3 && p.steps[0].degree == 3 && p.steps[1].degree == 4 && p.steps[2].degree == 5 && p.scale == 0) found = true;
        }
        for (auto& p : Theory::library()) if (Theory::isHit (p)) ++hitCount;
        CHECK (found, "AFROBEAT tiene IV - V - vi");
        CHECK (hitCount >= 40, "progresiones marcadas HIT: " + juce::String (hitCount));
        // names must be unique inside a genre
        bool unique = true;
        for (int g = 0; g < Theory::numGenres; ++g)
        {
            juce::StringArray names;
            for (int i : Theory::progressionsForGenre (g)) names.add (juce::String::fromUTF8 (Theory::library()[(size_t) i].name));
            const int n = names.size(); names.removeDuplicates (false);
            unique = unique && names.size() == n;
        }
        CHECK (unique, "nombres de progresión sin repetir dentro de cada género");
        bool noDup = true;
        for (int g = 0; g < Theory::numGenres; ++g)
        {
            const auto list = Theory::progressionsForGenre (g);
            for (size_t i = 0; i < list.size(); ++i)
                for (size_t j = i + 1; j < list.size(); ++j)
                {
                    const auto& a = Theory::library()[(size_t) list[i]];
                    const auto& b = Theory::library()[(size_t) list[j]];
                    bool same = a.scale == b.scale && a.steps.size() == b.steps.size();
                    for (size_t s = 0; same && s < a.steps.size(); ++s)
                        same = a.steps[s].degree == b.steps[s].degree && a.steps[s].colours == b.steps[s].colours && a.steps[s].type == b.steps[s].type;
                    if (same) { noDup = false; std::cout << "  repetida: " << a.name << " = " << b.name << "\n"; }
                }
        }
        CHECK (noDup, "ninguna progresión repetida dentro de un género");
        // printable list of the whole library (docs/progresiones.md), shown in C (major-like) or A (minor-like)
        juce::String md ("# LACH Chords: progresiones\n\n");
        for (int g = 0; g < Theory::numGenres; ++g)
        {
            md << "## " << Theory::genreNames()[g] << "\n\n";
            int k = 0;
            for (int i : Theory::progressionsForGenre (g))
            {
                const auto& p = Theory::library()[(size_t) i];
                const int key = Theory::isMinorLike (p.scale) ? 9 : 0;
                juce::StringArray ch, ro;
                for (auto& s : p.steps)
                {
                    const auto c = s.fixed >= 0 ? Theory::fixedChord (key, p.scale, Theory::fixedChords()[(size_t) s.fixed])
                                                : Theory::diatonic (key, p.scale, s.degree, s.colours, s.type);
                    ch.add (Theory::chordName (c, key, p.scale)); ro.add (Theory::roman (c));
                }
                md << ++k << ". **" << juce::String::fromUTF8 (p.name) << "**" << (Theory::isHit (p) ? juce::String::fromUTF8 (" ★ HIT") : juce::String())
                   << " (" << Theory::scaleNames()[p.scale] << "): " << ch.joinIntoString (" - ") << "  (" << ro.joinIntoString (" - ") << ")\n";
            }
            md << "\n";
        }
        juce::File::getCurrentWorkingDirectory().getChildFile ("docs/progresiones.md").replaceWithText (md);
    }
    {
        // Right-click replacements (C major and A minor)
        auto nameOf = [] (int table, const char* roman, int key, int scale)
        {
            for (auto& a : Theory::alternatives (table))
                if (juce::String::fromUTF8 (a.roman) == juce::String::fromUTF8 (roman))
                    return Theory::chordName (Theory::customChord (key, scale, a), key, scale);
            return juce::String ("?");
        };
        CHECK (nameOf (0, "V7/V", 0, 0) == "D7", "C mayor: V7/V = D7 (" + nameOf (0, "V7/V", 0, 0) + ")");
        CHECK (nameOf (0, "V7/vi", 0, 0) == "E7", "C mayor: V7/vi = E7");
        CHECK (nameOf (0, "bVII", 0, 0) == "Bb", "C mayor: bVII = Bb (" + nameOf (0, "bVII", 0, 0) + ")");
        CHECK (nameOf (0, "iv", 0, 0) == "Fm", "C mayor: iv prestado = Fm");
        CHECK (nameOf (0, "#iv°7", 0, 0) == juce::String::fromUTF8 ("F#°7"), "C mayor: #iv°7 = F#°7 (" + nameOf (0, "#iv°7", 0, 0) + ")");
        CHECK (nameOf (1, "V7", 9, 1) == "E7", "A menor: V7 = E7");
        CHECK (nameOf (1, "bII", 9, 1) == "Bb", "A menor: bII (napolitano) = Bb (" + nameOf (1, "bII", 9, 1) + ")");
        bool allNamed = true;
        for (int tb = 0; tb < 2; ++tb)
            for (auto& a : Theory::alternatives (tb))
                allNamed = allNamed && Theory::chordName (Theory::customChord (0, tb == 0 ? 0 : 1, a), 0, tb == 0 ? 0 : 1).isNotEmpty();
        CHECK (allNamed, "todos los acordes de reemplazo tienen nombre");
        // menu listing for C major (used for the picture in the docs)
        juce::String menu;
        for (int d = 0; d < 7; ++d) { auto c = Theory::diatonic (0, 0, d, 0); menu << "De la tonalidad|" << Theory::chordName (c, 0, 0) << "|" << Theory::roman (c) << "\n"; }
        for (auto& a : Theory::alternatives (0))
            menu << juce::String::fromUTF8 (a.group) << "|" << Theory::chordName (Theory::customChord (0, 0, a), 0, 0) << "|" << juce::String::fromUTF8 (a.roman) << "\n";
        juce::File::getCurrentWorkingDirectory().getChildFile ("docs/menu-clic-derecho.txt").replaceWithText (menu);
    }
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

    // Bass on/off switch keeps the bass settings but stops the bass
    {
        auto* bp = proc.apvts.getParameter ("bassOn");
        bp->setValueNotifyingHost (0.0f);
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        proc.processBlock (buf, m);
        int bassOns = 0, chordOns = 0;
        for (int b = 0; b < 4; ++b)
        {
            for (const auto e : m) if (e.getMessage().isNoteOn()) (e.getMessage().getChannel() == 2 ? bassOns : chordOns)++;
            m.clear(); proc.processBlock (buf, m);
        }
        CHECK (bassOns == 0 && chordOns == 3 && proc.getBassNote() < 0, "bajo apagado: suena el acorde sin bajo");
        CHECK (proc.apvts.getRawParameterValue ("bassMode")->load() > 0.5f, "bajo apagado conserva el modo de bajo");
        m.clear(); m.addEvent (juce::MidiMessage::noteOff (1, 60), 0); proc.processBlock (buf, m);
        bp->setValueNotifyingHost (1.0f);
    }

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

    // Arpeggiator (DAW stopped: runs on its own clock at 120 BPM, 1/16 = 8 notes per second)
    {
        proc.loadPreset (0);
        proc.prepareToPlay (sr, block);
        auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        setP ("arpOn", 1.0f); setP ("arpRate", 3.0f); setP ("arpMode", 0.0f); setP ("bassMode", 0.0f);
        int ons = 0, maxTogether = 0, together = 0;
        juce::Array<int> seq;
        for (int b = 0; b < (int) (1.0 * sr / block); ++b)
        {
            juce::MidiBuffer m;
            if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            proc.processBlock (buf, m);
            for (const auto e : m)
            {
                if (e.getMessage().isNoteOn()) { ++ons; ++together; seq.add (e.getMessage().getNoteNumber()); maxTogether = juce::jmax (maxTogether, together); }
                if (e.getMessage().isNoteOff()) --together;
            }
        }
        CHECK (ons >= 7 && ons <= 9, "arpegiador: ~8 notas por segundo a 1/16 y 120 BPM (" + juce::String (ons) + ")");
        CHECK (maxTogether == 1, "arpegiador: una nota a la vez");
        CHECK (seq.size() >= 4 && seq[0] < seq[1] && seq[1] < seq[2] && seq[3] == seq[0], "arpegiador hacia arriba repite el ciclo de 3 notas");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        proc.processBlock (buf, off);
        for (int b = 0; b < 4; ++b) { juce::MidiBuffer e; proc.processBlock (buf, e); }
        CHECK (! proc.isChordNoteOn (seq[0]) && ! proc.isChordNoteOn (seq[1]) && ! proc.isChordNoteOn (seq[2]), "al soltar, el arpegio se detiene");
        // Same with the DAW playing: steps land on the song's 1/16 grid.
        FakeHead head;
        proc.setPlayHead (&head);
        head.ppq = 0.1;    // start a little after a grid line
        int ons2 = 0, firstOff = -1, blocksRun = 0;
        for (int b = 0; b < (int) (1.0 * sr / block); ++b, ++blocksRun)
        {
            juce::MidiBuffer m;
            if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 62, 0.8f), 0);
            proc.processBlock (buf, m);
            for (const auto e : m)
                if (e.getMessage().isNoteOn()) { if (firstOff < 0) firstOff = b * block + e.samplePosition; ++ons2; }
            head.ppq += block * 2.0 / sr;
        }
        const int expectedFirst = (int) std::round ((0.25 - 0.1) / 2.0 * sr);
        CHECK (ons2 >= 7 && ons2 <= 9, "arpegiador con el DAW: ~8 notas por segundo (" + juce::String (ons2) + ")");
        CHECK (std::abs (firstOff - expectedFirst) <= 2, "arpegiador con el DAW: la primera nota cae en la rejilla de 1/16");
        juce::MidiBuffer off2; off2.addEvent (juce::MidiMessage::noteOff (1, 62), 0);
        proc.processBlock (buf, off2);
        proc.setPlayHead (nullptr);
        setP ("arpOn", 0.0f); setP ("bassMode", 1.0f);

        // RITMO: whole chord repeated on the chosen note value (120 BPM, DAW playing)
        const char* figs[] = { "redonda", "blanca", "negra", "corchea", "tresillo de corchea", "semicorchea" };
        const int hitsPer4s[] = { 2, 4, 8, 16, 24, 32 };
        setP ("rhyOn", 1.0f); setP ("bassMode", 0.0f);
        for (int f = 0; f < 6; ++f)
        {
            setP ("rhyRate", (float) f);
            proc.setPlayHead (&head);
            head.ppq = 0.0;
            int chordOns = 0, maxT = 0, tog = 0;
            for (int b = 0; b < (int) (4.0 * sr / block); ++b)
            {
                juce::MidiBuffer m;
                if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                proc.processBlock (buf, m);
                for (const auto e : m)
                {
                    if (e.getMessage().isNoteOn()) { ++chordOns; maxT = juce::jmax (maxT, ++tog); }
                    if (e.getMessage().isNoteOff()) --tog;
                }
                head.ppq += block * 2.0 / sr;
            }
            juce::MidiBuffer offR; offR.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            proc.processBlock (buf, offR);
            for (int b = 0; b < 4; ++b) { juce::MidiBuffer e; proc.processBlock (buf, e); }
            const int hits = maxT > 0 ? chordOns / maxT : 0;
            CHECK (maxT >= 3 && std::abs (hits - hitsPer4s[f]) <= 1,
                   juce::String ("ritmo en ") + figs[f] + ": " + juce::String (hits) + " golpes del acorde en 4 s (esperado " + juce::String (hitsPer4s[f]) + ")");
        }
        proc.setPlayHead (nullptr);
        setP ("rhyOn", 0.0f); setP ("bassMode", 1.0f);
    }

    // DESHACER / REHACER
    {
        auto real = [&] (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); };
        auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        proc.apvts.copyState(); proc.undoManager.clearUndoHistory();
        const float cut0 = real ("cutoff");
        proc.beginUndoStep(); setP ("cutoff", 900.0f); proc.apvts.copyState();
        proc.beginUndoStep(); setP ("key", 5.0f); proc.apvts.copyState();
        proc.beginUndoStep();
        CHECK (proc.undoManager.canUndo(), "deshacer disponible tras un cambio");
        proc.undoManager.undo();
        CHECK ((int) real ("key") != 5 && std::abs (real ("cutoff") - 900.0f) < 1.0f, "deshacer revierte solo el ultimo cambio (tonalidad)");
        proc.undoManager.undo();
        CHECK (std::abs (real ("cutoff") - cut0) < 1.0f, "deshacer otra vez revierte el filtro");
        proc.undoManager.redo();
        CHECK (std::abs (real ("cutoff") - 900.0f) < 1.0f, "rehacer vuelve a aplicar el filtro");
        const auto name0 = proc.getPresetName();
        proc.loadPreset (5); proc.apvts.copyState(); proc.beginUndoStep();
        CHECK (proc.getPresetName() != name0, "cargar otro preset");
        proc.undoManager.undo();
        CHECK (proc.getPresetName() == name0 && std::abs (real ("cutoff") - 900.0f) < 1.0f, "deshacer el cambio de preset vuelve al sonido anterior");
        proc.undoManager.clearUndoHistory();
    }

    // Balance: arpeggio vs. held chord vs. bass, for every factory preset
    {
        auto setP = [&] (const char* id, float v) { auto* p = proc.apvts.getParameter (id); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        auto measure = [&] (int preset, bool arpOn, bool bassOn, bool average = false) -> double
        {
            proc.loadPreset (preset);
            setP ("arpOn", arpOn ? 1.0f : 0.0f); setP ("arpRate", 3.0f); setP ("arpMode", 0.0f); setP ("arpGate", 0.6f);
            setP ("bassMode", bassOn ? 1.0f : 0.0f);
            proc.prepareToPlay (sr, block);
            FakeHead head; proc.setPlayHead (&head);
            // Loudest 250 ms window (a decaying pluck is judged at its attack, like the ear does).
            double sum = 0.0, best = 0.0, all = 0.0; long cnt = 0, allCnt = 0;
            const int blocks = (int) (3.0 * sr / block), win = (int) (0.25 * sr / block);
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer m;
                if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                proc.processBlock (buf, m);
                head.ppq += block * 2.0 / sr;
                for (int c = 0; c < 2; ++c) for (int i = 0; i < block; ++i) { const double x = buf.getSample (c, i); sum += x * x; ++cnt; if (b * block > sr / 2) { all += x * x; ++allCnt; } }
                if ((b + 1) % win == 0) { best = juce::jmax (best, sum / juce::jmax (1L, cnt)); sum = 0.0; cnt = 0; }
            }
            if (average) { sum = all; cnt = allCnt; } else { sum = best; cnt = 1; }
            juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
            proc.processBlock (buf, off);
            proc.setPlayHead (nullptr);
            return sum / juce::jmax (1L, cnt);
        };
        double worstArp = 0.0, worstArpLoud = -100.0, worstBass = -100.0; juce::String worstArpName, worstBassName;
        const auto& fac = Presets::factory();
        juce::String report;
        for (int i = 0; i < (int) fac.size(); ++i)
        {
            const double chord = measure (i, false, false), arp = measure (i, true, false);
            const double arpAvg = measure (i, true, false, true), arpBass = measure (i, true, true, true);
            const double arpDb = 10.0 * std::log10 (arp / chord);                    // arpeggio vs. held chord
            const double bassDb = 10.0 * std::log10 (juce::jmax (1e-12, arpBass - arpAvg) / arpAvg);   // bass vs. arpeggio
            report << fac[(size_t) i].name << ": arpegio " << juce::String (arpDb, 1) << " dB vs acorde, bajo " << juce::String (bassDb, 1) << " dB vs arpegio\n";
            if (arpDb < worstArp) { worstArp = arpDb; worstArpName = fac[(size_t) i].name; }
            worstArpLoud = juce::jmax (worstArpLoud, arpDb);
            if (bassDb > worstBass) { worstBass = bassDb; worstBassName = fac[(size_t) i].name; }
        }
        if (pics != juce::File()) pics.getChildFile ("balance-arpegio.txt").replaceWithText (report);
        CHECK (worstArp > -5.0 && worstArpLoud < 7.0, "arpegio al nivel del acorde (entre " + juce::String (worstArp, 1) + " dB en " + worstArpName + " y +" + juce::String (worstArpLoud, 1) + " dB)");
        CHECK (worstBass < 3.0, "con arpegio el bajo no tapa las notas (peor: " + worstBassName + " +" + juce::String (worstBass, 1) + " dB)");
        setP ("arpOn", 0.0f); setP ("bassMode", 1.0f);
    }

    // Right click: replace a card's chord (undoable, cleared when the progression changes)
    {
        proc.selectProgression (0, 0);          // POP Clásica: I V vi IV
        proc.apvts.getParameter ("key")->setValueNotifyingHost (proc.apvts.getParameter ("key")->convertTo0to1 (0.0f));
        proc.apvts.getParameter ("scale")->setValueNotifyingHost (0.0f);
        for (auto id : { "col7", "col9", "col11", "colSus2", "colSus4", "colAdd9", "col6", "col10" })
            if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (0.0f);
        proc.apvts.getParameter ("chordType")->setValueNotifyingHost (0.0f);
        auto nameAt = [&] (int s) { return Theory::chordName (proc.chordForStep (s), proc.getKey(), proc.getScale()); };
        const auto before = nameAt (1);
        int vOfV = -1;
        const auto& alts = Theory::alternatives (0);
        for (int i = 0; i < (int) alts.size(); ++i) if (juce::String (alts[(size_t) i].roman) == "V7/V") vOfV = i;
        proc.setCardEdit (1, 2000 + vOfV);
        CHECK (before == "G" && nameAt (1) == "D7", "clic derecho: G cambiado por D7 (" + before + " -> " + nameAt (1) + ")");
        proc.setCardEdit (2, 1000 + 3);
        CHECK (nameAt (2) == "F" && nameAt (0) == "C", "clic derecho: Am cambiado por F, los demás igual");
        proc.undoManager.undo();
        CHECK (nameAt (2) == "Am" && nameAt (1) == "D7", "deshacer el cambio de acorde");
        juce::MemoryBlock mb; proc.getStateInformation (mb);
        proc.selectProgression (0, 1);
        CHECK (proc.getCardEdit (1) == 0, "otra progresión: sin cambios de acorde");
        proc.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (nameAt (1) == "D7", "el cambio de acorde se guarda con la sesión");
        proc.setCardEdit (1, 0);
        CHECK (nameAt (1) == "G", "volver al original");
        proc.undoManager.clearUndoHistory();
    }

    // Hits genre: borrowed V (major) in the Andalusian cadence
    {
        const auto hits = Theory::progressionsForGenre (6);
        CHECK (hits.size() >= 12 && hits.size() <= 16, "género HITS: " + juce::String ((int) hits.size()) + " progresiones");
        int andaluza = -1;
        for (int i = 0; i < (int) hits.size(); ++i) if (juce::String::fromUTF8 (Theory::library()[(size_t) hits[(size_t) i]].name) == "Andaluza") andaluza = i;
        proc.selectProgression (6, andaluza);
        proc.apvts.getParameter ("key")->setValueNotifyingHost (proc.apvts.getParameter ("key")->convertTo0to1 (5.0f));  // F minor
        CHECK (Theory::chordName (proc.chordForStep (3), 5, 1) == "C", "cadencia andaluza en Fa menor termina en C mayor");
        proc.apvts.getParameter ("key")->setValueNotifyingHost (proc.apvts.getParameter ("key")->convertTo0to1 (9.0f));
    }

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
        proc.selectProgression (9, 0);                   // POP ELECTRÓNICO "Neón" in B major
        proc.apvts.getParameter ("key")->setValueNotifyingHost (proc.apvts.getParameter ("key")->convertTo0to1 (11.0f));
        {
            juce::MidiBuffer m; proc.uiPress (ChordsProcessor::Source::card, 3, 0.85f);
            for (int b = 0; b < 6; ++b) { juce::MidiBuffer e; proc.processBlock (buf, e); }
        }
        save ("interfaz.png");
        proc.uiRelease (ChordsProcessor::Source::card, 3);
        for (int b = 0; b < 4; ++b) { juce::MidiBuffer e; proc.processBlock (buf, e); }
        panel.showPage (true);
        save ("interfaz-sonido.png");
        proc.apvts.getParameter ("engine")->setValueNotifyingHost (proc.apvts.getParameter ("engine")->convertTo0to1 (1.0f));
        save ("interfaz-sonido-fm.png");
        // COLOR buttons: click = one at a time, shift + click = combine
        {
            std::function<juce::TextButton* (juce::Component&, const juce::String&)> find = [&] (juce::Component& c, const juce::String& txt) -> juce::TextButton*
            {
                for (auto* ch : c.getChildren())
                {
                    if (auto* tb = dynamic_cast<juce::TextButton*> (ch); tb != nullptr && tb->getButtonText() == txt) return tb;
                    if (auto* r = find (*ch, txt)) return r;
                }
                return nullptr;
            };
            auto click = [&] (const juce::String& txt, bool shift)
            {
                juce::ModifierKeys::currentModifiers = shift ? juce::ModifierKeys (juce::ModifierKeys::shiftModifier) : juce::ModifierKeys();
                if (auto* b = find (panel, txt)) static_cast<juce::Component&> (*b).handleCommandMessage (0x2f3f4f99);
                juce::ModifierKeys::currentModifiers = juce::ModifierKeys();
            };
            auto on = [&] (const char* id) { return proc.apvts.getRawParameterValue (id)->load() > 0.5f; };
            CHECK (find (panel, "7") != nullptr && find (panel, "9") != nullptr, "botones de color encontrados");
            click ("7", false); click ("9", false);
            CHECK (on ("col9") && ! on ("col7"), "click en 9 apaga el 7");
            click ("sus4", true);
            CHECK (on ("col9") && on ("colSus4"), "shift + click combina 9 y sus4");
            click ("sus4", false);
            CHECK (! on ("colSus4") && on ("col9"), "click en un color activo lo apaga");
            click ("9", false);
            CHECK (! on ("col9"), "todo apagado");
        }
    }
}

// Clicks: biggest sample-to-sample jump around a chord change vs. steady playing.
static void clickTests()
{
    const double sr = 48000.0;
    auto run = [&] (bool bass, int engine, bool steal) -> std::pair<float, float>
    {
        Sound::Synth syn;
        syn.prepare (sr);
        Sound::Params p;
        p.engine = engine; p.wave1 = p.wave2 = 3; p.cutoff = 18000.0f; p.reso = 0.0f; p.filterEnv = 0.0f;
        p.analogDrift = 0.0f; p.vibrato = 0.0f; p.ampA = 0.001f; p.ampR = 0.01f; p.bassType = 0;
        syn.setParams (p);
        const int blk = 64, total = (int) sr;
        std::vector<float> L ((size_t) total, 0.0f), R ((size_t) total, 0.0f), BL ((size_t) total, 0.0f), BR ((size_t) total, 0.0f);
        const int change = total / 2;
        if (bass) syn.bassOn (36, 0.9f);
        else if (steal) for (int n = 40; n < 56; ++n) syn.noteOn (n, 0.9f);
        else for (int n : { 60, 64, 67 }) syn.noteOn (n, 0.9f);
        for (int pos = 0; pos < total; pos += blk)
        {
            if (pos == change)
            {
                if (bass) { syn.bassOff (36); syn.bassOn (41, 0.9f); }
                else if (steal) syn.noteOn (70, 0.9f);          // all 16 voices busy: steal one
                else { for (int n : { 60, 64, 67 }) syn.noteOff (n); for (int n : { 60, 65, 69 }) syn.noteOn (n, 0.9f); }
            }
            syn.render (L.data() + pos, R.data() + pos, BL.data() + pos, BR.data() + pos, blk);
        }
        auto& x = bass ? BL : L;
        float steady = 0.0f, around = 0.0f, onset = 0.0f;
        for (int i = 1; i < 2000; ++i) onset = juce::jmax (onset, std::abs (x[(size_t) i] - x[(size_t) i - 1]));
        for (int i = change - 4000; i < change - 10; ++i) steady = juce::jmax (steady, std::abs (x[(size_t) i] - x[(size_t) i - 1]));
        for (int i = change - 2; i < change + 2000; ++i) around = juce::jmax (around, std::abs (x[(size_t) i] - x[(size_t) i - 1]));
        // A change may be as bright as a normal note attack (FM / piano hammer), never sharper.
        return { juce::jmax (steady, onset * 0.65f), around };
    };
    for (int e = 0; e < 3; ++e)
    {
        auto [s, a] = run (false, e, false);
        CHECK (a < s * 2.5f, "sin click al cambiar de acorde con nota en comun, motor " + std::to_string (e) + " (" + std::to_string (a / s) + "x)");
    }
    { auto [s, a] = run (false, 0, true); CHECK (a < s * 2.5f, "sin click al robar una voz (" + std::to_string (a / s) + "x)"); }
    // RITMO / arpeggio: the same chord struck again while it still sounds (pure sine, so any jump shows)
    for (int e = 0; e < 3; ++e)
    {
        Sound::Synth syn;
        syn.prepare (sr);
        Sound::Params p;
        p.engine = e; p.wave1 = p.wave2 = 0; p.fmIndex = 0.0f; p.epHard = 0.0f; p.epBell = 0.0f; p.cutoff = 18000.0f; p.reso = 0.0f; p.filterEnv = 0.0f;
        p.analogDrift = 0.0f; p.vibrato = 0.0f; p.ampA = 0.001f; p.ampD = 1.0f; p.ampS = 1.0f; p.ampR = 0.4f; p.bassType = 0;
        syn.setParams (p);
        const int blk = 32, step = (int) (0.25 * sr), total = step * 6;
        std::vector<float> L ((size_t) total, 0.0f), R ((size_t) total, 0.0f), BL ((size_t) total, 0.0f), BR ((size_t) total, 0.0f);
        float v = 0.9f;
        for (int pos = 0; pos < total; pos += blk)
        {
            if (pos % step == 0) { for (int n : { 60, 64, 67 }) syn.noteOn (n, v, 0.07f, 1.0f); v = v > 0.7f ? 0.55f : 0.9f; }   // humanized velocity
            if (pos % step == (int) (0.6 * step) / blk * blk) for (int n : { 60, 64, 67 }) syn.noteOff (n);
            syn.render (L.data() + pos, R.data() + pos, BL.data() + pos, BR.data() + pos, blk);
        }
        auto d2 = [&] (int a, int b) { float m = 0; for (int i = juce::jmax (2, a); i < b; ++i) m = juce::jmax (m, std::abs (L[(size_t) i] - 2 * L[(size_t) i - 1] + L[(size_t) i - 2])); return m; };
        float around = 0, steady = 0;
        for (int k = 2; k < 6; ++k) { around = juce::jmax (around, d2 (k * step - 50, k * step + 2000)); steady = juce::jmax (steady, d2 (k * step + 4000, k * step + 7000)); }
        CHECK (around < steady * 2.0f, "ritmo: acorde repetido sin click, motor " + std::to_string (e) + " (" + std::to_string (around / steady) + "x)");
    }
    { auto [s, a] = run (true, 0, false); CHECK (a < s * 2.5f, "sin click al cambiar la nota del bajo (" + std::to_string (a / s) + "x)"); }
}

static bool garbled (const juce::String& t) { return t.containsChar ((juce::juce_wchar) 0xC3) || t.containsChar ((juce::juce_wchar) 0xC2); }
static void collectTips (juce::Component& c, juce::StringArray& out)
{
    if (auto* tc = dynamic_cast<juce::SettableTooltipClient*> (&c)) out.add (tc->getTooltip());
    if (auto* b = dynamic_cast<juce::Button*> (&c)) out.add (b->getButtonText());
    if (auto* l = dynamic_cast<juce::Label*> (&c)) out.add (l->getText());
    for (auto* ch : c.getChildren()) collectTips (*ch, out);
}
static void accentTests()
{
    juce::StringArray bad;
    for (auto& pr : Presets::factory()) { if (garbled (pr.name)) bad.add (pr.name); if (garbled (pr.category)) bad.add (pr.category); }
    const auto h = chordsHelp();
    if (garbled (h.plugin) || garbled (h.summary)) bad.add (h.summary);
    for (auto& sec : h.sections)
    {
        if (garbled (sec.title)) bad.add (sec.title);
        for (auto& it : sec.items) { if (garbled (it.name)) bad.add (it.name); if (garbled (it.text)) bad.add (it.text); }
    }
    for (auto& pr : Theory::library()) if (garbled (juce::String::fromUTF8 (pr.name))) bad.add (pr.name);
    for (auto& g : Theory::genreNames()) if (garbled (g)) bad.add (g);
    ChordsProcessor p;
    for (auto* prm : p.getParameters())
    {
        if (garbled (prm->getName (100))) bad.add (prm->getName (100));
        if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (prm)) for (auto& c : ch->choices) if (garbled (c)) bad.add (c);
    }
    for (auto& n : p.presetNames()) if (garbled (n)) bad.add (n);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    juce::StringArray tips;
    collectTips (*ed, tips);
    for (auto& t : tips) if (garbled (t)) bad.add (t);
    CHECK (bad.isEmpty(), "tildes bien escritas en presets, ayuda, progresiones, parametros y textos de la ventana ("
                          + juce::String (tips.size()) + " textos revisados)" + (bad.isEmpty() ? "" : ": " + bad.joinIntoString (" | ").substring (0, 300)));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<ChordsProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    theoryTests();
    clickTests();
    accentTests();
    processorTests (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getParentDirectory() : juce::File());
    std::cout << (failures == 0 ? "\nTODO OK\n" : "\nHAY FALLAS: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
