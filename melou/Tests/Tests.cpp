// Tests for LACH Melou. Run: LACHMelouTests [folder for pictures]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <iostream>
#include <cmath>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "FALLA: " << msg << "\n"; } else std::cout << "ok: " << msg << "\n"; } while (0)

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0.0; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (120.0);
        p.setIsPlaying (playing);
        p.setPpqPosition (ppq);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static juce::String noteList (const Theory::ArpChord& c)
{
    juce::String s;
    for (int i = 0; i < c.count; ++i) s << c.notes[(size_t) i] << " ";
    return s.trim();
}

static void theoryTests()
{
    using namespace Theory;
    auto am = arpChord (57, 9, 1, t7 | t9);
    CHECK (noteList (am) == "57 60 64 67 71", "La menor, A + 7 + 9 = A C E G B (" + noteList (am) + ")");
    CHECK (chordName (am, 9, 1) == "Am9", "nombre Am9: " + chordName (am, 9, 1));
    auto g7 = arpChord (55, 0, 0, t7);
    CHECK (chordName (g7, 0, 0) == "G7", "V de Do mayor con 7 = G7");
    auto c11 = arpChord (60, 0, 0, t11);
    CHECK ((c11.skipped & t11) != 0 && c11.count == 3, "11 sobre acorde mayor se omite (nota de evitar)");
    auto dm11 = arpChord (62, 0, 0, t7 | t9 | t11);
    CHECK (chordName (dm11, 0, 0) == "Dm11", "ii con 7 9 11 = Dm11: " + chordName (dm11, 0, 0));
    auto f = arpChord (65, 0, 0, t7 | t11);
    CHECK (chordName (f, 0, 0).contains ("#11"), "IV de Do mayor con 11 = #11: " + chordName (f, 0, 0));
    auto e7b9 = arpChord (64, 9, 2, t7 | t9);
    CHECK (chordName (e7b9, 9, 2) == "E7(b9)", "V en La menor armónica con 9 = E7(b9): " + chordName (e7b9, 9, 2));
    auto c13 = arpChord (67, 0, 0, t7 | t13);
    CHECK (chordName (c13, 0, 0) == "G13", "G7 + 13 = G13: " + chordName (c13, 0, 0));
    auto am10 = arpChord (57, 9, 1, t7 | t9 | t10);
    CHECK (noteList (am10) == "57 60 64 67 71 72", "Am9 + 10 = la 3ra (C) una octava arriba (" + noteList (am10) + ")");
    CHECK (chordName (am10, 9, 1) == "Am9", "la 10 no cambia el nombre (no es #9): " + chordName (am10, 9, 1));
    auto c10 = arpChord (60, 0, 0, t10 | t13);
    CHECK (noteList (c10) == "60 64 67 76 81", "C + 10 + 13 = C E G E' A' (" + noteList (c10) + ")");
    CHECK (snapToScale (61, 9, 1) == 60, "C# en La menor cae a C");
    CHECK (snapToScale (69, 9, 1) == 69, "A queda igual");
    CHECK (keyDisplayName (9, 1) == "La menor", "nombre de tonalidad: " + keyDisplayName (9, 1));
}

static void ladderTests()
{
    const double sr = 48000.0;
    // Self-oscillation: top resonance, no input, it must sing near the cutoff.
    Sound::Ladder lad;
    lad.setSampleRate (sr);
    lad.reset();
    lad.setParams (1000.0f, 1.0f, 0.3f, false);
    std::vector<float> y ((size_t) sr);
    for (size_t i = 0; i < y.size(); ++i) y[i] = lad.process (i == 0 ? 0.1f : 0.0f);
    double rms = 0.0; int crossings = 0;
    for (size_t i = y.size() / 2; i < y.size(); ++i) { rms += y[i] * y[i]; if (y[i - 1] < 0.0f && y[i] >= 0.0f) ++crossings; }
    rms = std::sqrt (rms / (y.size() / 2));
    const double freq = crossings * 2.0;
    CHECK (rms > 0.05, "filtro auto-oscila con resonancia al tope (rms " + juce::String (rms, 3) + ")");
    CHECK (freq > 850.0 && freq < 1150.0, "auto-oscila cerca del corte: " + juce::String (freq, 0) + " Hz para 1000 Hz");

    // Slope: 24 dB per octave (about -48 dB two octaves above the cutoff).
    auto gainAt = [&] (double hz, float cutoff, float reso)
    {
        Sound::Ladder l; l.setSampleRate (sr); l.reset(); l.setParams (cutoff, reso, 0.0f, true);
        double in = 0.0, out = 0.0;
        for (int i = 0; i < (int) sr; ++i)
        {
            const float x = 0.1f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / sr);
            const float o = l.process (x);
            if (i > sr / 2) { in += x * x; out += o * o; }
        }
        return juce::Decibels::gainToDecibels ((float) std::sqrt (out / in));
    };
    const float pass = gainAt (100.0, 1000.0f, 0.0f), stop = gainAt (4000.0, 1000.0f, 0.0f);
    CHECK (pass > -1.5f, "pasa los graves: " + juce::String (pass, 1) + " dB a 100 Hz");
    CHECK (stop < -40.0f, "corta 24 dB/oct: " + juce::String (stop, 1) + " dB dos octavas arriba");
    const float peak = gainAt (1000.0, 1000.0f, 0.85f), low = gainAt (100.0, 1000.0f, 0.85f);
    CHECK (peak > low + 6.0f, "resonancia resalta el corte (" + juce::String (peak, 1) + " dB) y adelgaza los graves (" + juce::String (low, 1) + " dB), como el hardware");
}

static juce::MidiBuffer render (MelouProcessor& p, juce::AudioBuffer<float>& buf, juce::MidiBuffer in)
{
    p.processBlock (buf, in);
    return in;
}

static void presetTests()
{
    const auto& fac = Presets::factory();
    CHECK (fac.size() >= 60, "hay " + juce::String ((int) fac.size()) + " presets de fábrica");
    juce::StringArray names;
    bool allValid = true;
    for (auto& pr : fac)
    {
        names.addIfNotAlreadyThere (pr.name);
        for (auto& v : pr.values) allValid = allValid && Presets::soundParamIds().contains (v.first);
    }
    CHECK (names.size() == (int) fac.size(), "nombres de preset sin repetir");
    CHECK (allValid, "todos los valores de los presets existen");

    MelouProcessor p;
    p.prepareToPlay (48000.0, 512);
    juce::String report;
    bool allClean = true, allAudible = true;
    for (int i = 0; i < (int) fac.size(); ++i)
    {
        p.loadPreset (i);
        p.prepareToPlay (48000.0, 512);
        const bool bass = fac[(size_t) i].category == "Bajos";
        const int note = bass ? 40 : 60;
        juce::AudioBuffer<float> buf (2, 512);
        for (int b = 0; b < 20; ++b) { juce::MidiBuffer e; render (p, buf, e); }   // let knob smoothing settle after the preset change
        double sum = 0.0; float peak = 0.0f; long count = 0; bool finite = true;
        double dsum = 0.0, side = 0.0, mid = 0.0, tail = 0.0; float prevL = 0.0f;
        std::vector<float> envBlocks; int peakBlock = 0;
        for (int b = 0; b < 190; ++b)                       // ~2 s
        {
            juce::MidiBuffer m;
            if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), 0);
            if (b == 140) m.addEvent (juce::MidiMessage::noteOff (1, note), 0);
            render (p, buf, m);
            for (int c = 0; c < 2; ++c)
                for (int k = 0; k < 512; ++k)
                {
                    const float v = buf.getSample (c, k);
                    finite = finite && std::isfinite (v);
                    peak = juce::jmax (peak, std::abs (v));
                    if (b >= 4 && b < 140) { sum += v * v; ++count; }
                }
            float be = 0.0f;
            for (int k = 0; k < 512; ++k)
            {
                const float l = buf.getSample (0, k), r = buf.getSample (1, k);
                be = juce::jmax (be, std::abs (l));
                if (b < 140) { dsum += (l - prevL) * (l - prevL); mid += (l + r) * (l + r); side += (l - r) * (l - r); }
                else tail += l * l;
                prevL = l;
            }
            envBlocks.push_back (be);
            if (be >= peak && be > 0.0f) peakBlock = b;
        }
        const float rmsDb = juce::Decibels::gainToDecibels ((float) std::sqrt (sum / juce::jmax (1L, count)));
        report << fac[(size_t) i].name << ": " << juce::String (rmsDb, 1) << " dB rms, pico " << juce::String (peak, 2);
        {
            // Character, to keep presets varied: brightness (Hz), attack (ms), level at 1 s, stereo width, tail after release.
            double e2 = 0.0; for (int b = 0; b < 140; ++b) e2 += 0.0;
            const double bright = std::sqrt (dsum / juce::jmax (1e-12, sum * 0.5 + 1e-12)) * 48000.0 / juce::MathConstants<double>::twoPi;
            float mx = 0.0f; int mxAt = 0; for (int b = 0; b < 140; ++b) if (envBlocks[(size_t) b] > mx) { mx = envBlocks[(size_t) b]; mxAt = b; }
            int att = 0; while (att < 140 && envBlocks[(size_t) att] < 0.9f * mx) ++att;
            const float at1s = envBlocks[94] / juce::jmax (1e-6f, mx);
            const double w = side / juce::jmax (1e-12, mid + side);
            const double tl = 10.0 * std::log10 (juce::jmax (1e-12, tail / 50.0 / 512.0)) - rmsDb;
            report << " | brillo " << juce::String ((int) bright) << " Hz, ataque " << juce::String ((int) (att * 512 / 48.0)) << " ms, a 1s "
                   << juce::String (at1s, 2) << ", ancho " << juce::String (w, 2) << ", cola " << juce::String (tl, 0) << " dB, pico en " << juce::String (peakBlock * 512 / 48) << " ms";
            juce::ignoreUnused (e2, mxAt);
        }
        if (std::getenv ("LACH_ENV_DUMP") != nullptr && fac[(size_t) i].name.contains (std::getenv ("LACH_ENV_DUMP")))
            for (int b = 0; b < 40; ++b) std::cout << juce::String (envBlocks[(size_t) b], 2) << " ";
        report << "\n";
        if (! finite || peak > 1.0f) { allClean = false; std::cout << "  problema en " << fac[(size_t) i].name << "\n"; }
        if (rmsDb < -40.0f) { allAudible = false; std::cout << "  muy bajo: " << fac[(size_t) i].name << "\n"; }
    }
    std::cout << report;
    CHECK (allClean, "todos los presets suenan limpios (sin NaN, sin pasar 0 dB)");
    CHECK (allAudible, "todos los presets se oyen");
}

static void playTests()
{
    MelouProcessor p;
    FakeHead head;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 480);
    juce::AudioBuffer<float> buf (2, 480);
    auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };

    // Keys in "solo escala": C# in A minor plays C.
    set ("keysMode", 1.0f); set ("key", 9.0f); set ("scale", 1.0f); set ("arpOn", 0.0f);
    juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 61, (juce::uint8) 100), 0);
    auto out = render (p, buf, m);
    int got = -1;
    for (const auto meta : out) if (meta.getMessage().isNoteOn()) got = meta.getMessage().getNoteNumber();
    CHECK (got == 60, "modo ESCALA: C# en La menor suena C (salió " + juce::String (got) + ")");
    juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 61), 0);
    out = render (p, buf, off);
    bool released = false;
    for (const auto meta : out) released = released || (meta.getMessage().isNoteOff() && meta.getMessage().getNoteNumber() == 60);
    CHECK (released, "al soltar la tecla se apaga la nota corregida");

    // Arpeggiator, DAW stopped: A held with 7 + 9 -> A C E G B, one note per 1/16 at 120 BPM.
    set ("keysMode", 0.0f); set ("voiceMode", 1.0f); set ("arpOn", 1.0f); set ("arpMode", 0.0f); set ("arpRate", 6.0f); set ("arpOct", 0.0f);
    set ("t7", 1.0f); set ("t9", 1.0f); set ("t11", 0.0f); set ("t13", 0.0f);
    render (p, buf, {});
    juce::Array<int> seq;
    for (int b = 0; b < 100; ++b)                           // 1 s = 8 steps of 1/16
    {
        juce::MidiBuffer in;
        if (b == 0) in.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
        out = render (p, buf, in);
        for (const auto meta : out) if (meta.getMessage().isNoteOn()) seq.add (meta.getMessage().getNoteNumber());
    }
    juce::String s; for (auto n : seq) s << n << " ";
    CHECK (seq.size() == 8, "arpegio a 1/16 y 120 BPM: 8 notas en 1 s (" + juce::String (seq.size()) + ")");
    CHECK (s.startsWith ("57 60 64 67 71 57"), "arpegio sube A C E G B: " + s);
    CHECK (p.getArpRoot() == 57, "la pantalla sabe qué acorde arpegia");

    // MONO: no chord is built, only the notes you hold.
    {
        juce::MidiBuffer up; up.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
        render (p, buf, up);
        for (int b = 0; b < 30; ++b) render (p, buf, {});
        set ("voiceMode", 0.0f);
        auto run = [&] (std::initializer_list<int> keys, int blocks)
        {
            juce::Array<int> notes;
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer in;
                if (b == 0) for (auto k : keys) in.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 100), 0);
                auto o = render (p, buf, in);
                for (const auto meta : o) if (meta.getMessage().isNoteOn()) notes.add (meta.getMessage().getNoteNumber());
            }
            juce::MidiBuffer rel;
            for (auto k : keys) rel.addEvent (juce::MidiMessage::noteOff (1, k), 0);
            render (p, buf, rel);
            for (int b = 0; b < 30; ++b) render (p, buf, {});
            juce::String t; for (auto n : notes) t << n << " ";
            return t.trim();
        };
        const auto one = run ({ 57 }, 50);
        CHECK (one == "57 57 57 57", "MONO con arpegiador y una nota: solo esa nota, sin acorde (" + one + ")");
        const auto two = run ({ 64, 57 }, 50);
        CHECK (two == "57 64 57 64", "MONO con dos notas: arpegia solo tus notas A E (" + two + ")");
        CHECK (p.arpNotesFor (57).count == 2, "la pantalla en MONO muestra tus notas, no un acorde");
        set ("voiceMode", 1.0f);
        CHECK (p.arpNotesFor (57).count == 5, "en POLI vuelve a armar el acorde con tensiones");
    }

    // Locked to the DAW grid when playing.
    juce::MidiBuffer stop; stop.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
    render (p, buf, stop);
    for (int b = 0; b < 30; ++b) render (p, buf, {});
    head.playing = true; head.ppq = 0.1;                    // between grid lines
    juce::MidiBuffer in2; in2.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
    int firstAt = -1;
    for (int b = 0; b < 20 && firstAt < 0; ++b)
    {
        out = render (p, buf, b == 0 ? in2 : juce::MidiBuffer());
        for (const auto meta : out) if (meta.getMessage().isNoteOn() && firstAt < 0) firstAt = b * 480 + meta.samplePosition;
        head.ppq += 480.0 / 48000.0 * 2.0;
    }
    // Next 1/16 line is ppq 0.25: (0.25 - 0.1) beats = 0.075 s = 3600 samples.
    CHECK (std::abs (firstAt - 3600) <= 2, "con el DAW andando, el arpegio cae en la rejilla (muestra " + juce::String (firstAt) + ", esperada 3600)");
    head.playing = false;

    // Figures: every speed has the right length (half = 2 beats ... eighth triplet = 1/3 beat).
    CHECK (MelouProcessor::rateNames().size() == MelouProcessor::numRates, "9 velocidades: blanca, negra, corchea, semicorchea (con tresillos) y fusa");
    CHECK (std::abs (MelouProcessor::rateBeats (0) - 2.0) < 1e-9 && std::abs (MelouProcessor::rateBeats (2) - 1.0) < 1e-9
           && std::abs (MelouProcessor::rateBeats (5) - 1.0 / 3.0) < 1e-9 && std::abs (MelouProcessor::rateBeats (3) - 2.0 / 3.0) < 1e-9,
           "figuras con su duración correcta (blanca 2 tiempos, negra 1, tresillo de corchea 1/3)");

    // MIDI drag file
    const auto f = p.writeArpMidi();
    juce::MidiFile mf;
    juce::FileInputStream fis (f);
    const bool read = fis.openedOk() && mf.readFrom (fis);
    int notes = 0;
    if (read) for (int t = 0; t < mf.getNumTracks(); ++t) for (auto* e : *mf.getTrack (t)) if (e->message.isNoteOn()) ++notes;
    CHECK (read && notes == 32, "MIDI para arrastrar: 2 compases a 1/16 = 32 notas (" + juce::String (notes) + ")");

    // Mono + legato + glide renders without trouble.
    set ("arpOn", 0.0f); set ("voiceMode", 0.0f); set ("legato", 1.0f); set ("glide", 0.2f);
    juce::MidiBuffer a; a.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
    render (p, buf, a);
    juce::MidiBuffer b2; b2.addEvent (juce::MidiMessage::noteOn (1, 55, (juce::uint8) 100), 0);
    float pk = 0.0f;
    for (int b = 0; b < 50; ++b) { render (p, buf, b == 0 ? b2 : juce::MidiBuffer()); pk = juce::jmax (pk, buf.getMagnitude (0, 480)); }
    CHECK (pk > 0.01f && pk <= 1.0f, "mono legato con glide suena");

    // Stereo image data reaches the screen.
    float l[512], r[512];
    CHECK (p.readScope (l, r, 512) > 0, "la imagen estéreo recibe datos");

    // Save / load state
    juce::MemoryBlock mb;
    set ("cutoff", 777.0f);
    p.getStateInformation (mb);
    set ("cutoff", 5000.0f);
    p.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (std::abs (p.apvts.getRawParameterValue ("cutoff")->load() - 777.0f) < 1.0f, "guardar y abrir la sesión recupera el sonido");
    p.setPlayHead (nullptr);
}

/** FORMA must change the sound clearly on every wave, and each oscillator has its own unison. */
static void shapeUnisonTests()
{
    auto renderNote = [] (std::function<void (MelouProcessor&)> setup, std::vector<float>& L, std::vector<float>& R)
    {
        MelouProcessor p;
        p.prepareToPlay (48000.0, 512);
        auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
        set ("character", 1.0f); set ("drift", 0.0f); set ("cutoff", 8000.0f); set ("reso", 0.0f); set ("filterEnv", 0.0f);
        set ("chorus", 0.0f); set ("delay", 0.0f); set ("reverb", 0.0f); set ("tape", 0.0f); set ("vibrato", 0.0f);
        set ("width", 0.0f);                                // no random voice pan (keeps the level comparison fair)
        setup (p);
        juce::AudioBuffer<float> buf (2, 512);
        L.clear(); R.clear();
        for (int b = 0; b < 40; ++b)
        {
            juce::MidiBuffer m;
            if (b == 0) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
            p.processBlock (buf, m);
            if (b >= 10)
                for (int k = 0; k < 512; ++k) { L.push_back (buf.getSample (0, k)); R.push_back (buf.getSample (1, k)); }
        }
    };
    auto rms = [] (const std::vector<float>& v) { double s = 0; for (auto x : v) s += x * x; return std::sqrt (s / (double) v.size()); };
    const char* waveNames[] = { "sierra", "cuadrada", "triangulo", "seno" };
    for (int w = 0; w < 4; ++w)
    {
        std::vector<float> a, b, r;
        renderNote ([&] (MelouProcessor& p) { auto* pr = p.apvts.getParameter ("o1Wave"); pr->setValueNotifyingHost (pr->convertTo0to1 ((float) w)); }, a, r);
        renderNote ([&] (MelouProcessor& p) { auto* pr = p.apvts.getParameter ("o1Wave"); pr->setValueNotifyingHost (pr->convertTo0to1 ((float) w));
                                              auto* sh = p.apvts.getParameter ("o1Shape"); sh->setValueNotifyingHost (sh->convertTo0to1 (1.0f)); }, b, r);
        std::vector<float> d (a.size());
        for (size_t i = 0; i < a.size(); ++i) d[i] = a[i] - b[i];
        const double change = rms (d) / juce::jmax (1.0e-9, rms (a));
        const double level = juce::Decibels::gainToDecibels (rms (b) / juce::jmax (1.0e-9, rms (a)));
        CHECK (change > 0.5, juce::String ("FORMA cambia la onda ") + waveNames[w] + " (diferencia " + juce::String (change, 2) + ")");
        CHECK (std::abs (level) < 6.0, juce::String ("FORMA no cambia mucho el volumen en ") + waveNames[w] + " (" + juce::String (level, 1) + " dB)");
    }
    // Unison only on osc 2: the sound gets wide; with no unison it stays centred.
    auto corr = [&] (const std::vector<float>& L, const std::vector<float>& R)
    {
        double lr = 0, ll = 0, rr = 0;
        for (size_t i = 0; i < L.size(); ++i) { lr += L[i] * R[i]; ll += L[i] * L[i]; rr += R[i] * R[i]; }
        return lr / juce::jmax (1.0e-12, std::sqrt (ll * rr));
    };
    std::vector<float> L, R;
    auto twoOsc = [] (MelouProcessor& p, float uni2)
    {
        auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
        set ("o1Level", 0.0f); set ("o2Wave", 0.0f); set ("o2Level", 0.8f); set ("o2Uni", uni2); set ("width", 1.0f);
    };
    renderNote ([&] (MelouProcessor& p) { twoOsc (p, 0.0f); }, L, R);
    const double narrow = corr (L, R);
    renderNote ([&] (MelouProcessor& p) { twoOsc (p, 0.8f); }, L, R);
    const double wide = corr (L, R);
    CHECK (narrow > 0.99 && wide < 0.8, "UNÍSONO del oscilador 2 abre el estéreo (correlación " + juce::String (narrow, 3) + " -> " + juce::String (wide, 2) + ")");
    renderNote ([&] (MelouProcessor& p) { twoOsc (p, 0.0f); auto* pr = p.apvts.getParameter ("o1Uni"); pr->setValueNotifyingHost (1.0f); }, L, R);
    CHECK (corr (L, R) > 0.99, "UNÍSONO del oscilador 1 no toca al 2 (osc 1 en silencio, sigue centrado)");

    // Old sounds with one shared unison give it to every oscillator.
    MelouProcessor p;
    std::vector<std::pair<juce::String, float>> old { { "unison", 0.5f } };
    p.applyValues (old);
    CHECK (std::abs (p.apvts.getRawParameterValue ("o3Uni")->load() - 0.5f) < 0.01f, "sonidos guardados con el unísono viejo lo pasan a los 3 osciladores");
}

static void undoTests()
{
    MelouProcessor p;
    auto* cut = p.apvts.getParameter ("cutoff");
    auto tick = [&] (bool user, int n) { for (int i = 0; i < n; ++i) p.historyTick (user); };
    tick (false, 2);
    const float start = cut->getValue();
    cut->setValueNotifyingHost (0.2f); tick (true, 12);
    cut->setValueNotifyingHost (0.9f); tick (true, 12);
    CHECK (p.canUndo() && ! p.canRedo(), "dos cambios quedan en el historial");
    p.undo();
    CHECK (std::abs (cut->getValue() - 0.2f) < 1.0e-4f, "DESHACER vuelve al paso anterior");
    p.undo();
    CHECK (std::abs (cut->getValue() - start) < 1.0e-4f, "DESHACER otra vez vuelve al inicio");
    p.redo();
    CHECK (std::abs (cut->getValue() - 0.2f) < 1.0e-4f && p.canRedo(), "REHACER vuelve a aplicar el cambio");
    cut->setValueNotifyingHost (0.5f); tick (false, 12);       // DAW automation, nobody touched the plugin
    p.undo();
    CHECK (std::abs (cut->getValue() - start) < 1.0e-4f, "la automatización del DAW no llena el historial");
    p.loadPreset (5); tick (true, 12);
    const auto name = p.getPresetName();
    p.loadPreset (9); tick (true, 12);
    p.undo();
    CHECK (p.getPresetName() == name, "DESHACER también devuelve el sonido elegido (" + p.getPresetName() + ")");
    cut->setValueNotifyingHost (0.33f); tick (true, 2);         // still moving when you press DESHACER
    const float before = cut->getValue();
    p.undo();
    CHECK (std::abs (cut->getValue() - 0.33f) > 1.0e-3f && std::abs (before - 0.33f) < 1.0e-4f, "DESHACER justo después de mover una perilla la deshace");
}

/** Strum (rasgueo): chords you play and RITMO chords start note by note, in the chosen direction. */
static void strumTests()
{
    MelouProcessor p;
    FakeHead head;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 480);
    juce::AudioBuffer<float> buf (2, 480);
    auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
    set ("voiceMode", 1.0f); set ("arpOn", 0.0f); set ("keysMode", 0.0f);
    set ("strumOn", 1.0f); set ("strumSync", 0.0f); set ("strumSpeed", 30.0f); set ("strumCurve", 0.0f); set ("strumVel", 0.0f); set ("strumHuman", 0.0f);

    auto playChord = [&] (std::initializer_list<int> notes, int blocks)
    {
        juce::Array<std::pair<int, int>> ons;                         // (sample, note)
        for (int b = 0; b < blocks; ++b)
        {
            juce::MidiBuffer in;
            if (b == 0) for (auto k : notes) in.addEvent (juce::MidiMessage::noteOn (1, k, (juce::uint8) 100), 0);
            p.processBlock (buf, in);
            // Note-ons the synth started: read them from the output MIDI (MIDI out channel 1).
            for (const auto meta : in) if (meta.getMessage().isNoteOn()) ons.add ({ b * 480 + meta.samplePosition, meta.getMessage().getNoteNumber() });
        }
        juce::MidiBuffer off;
        for (auto k : notes) off.addEvent (juce::MidiMessage::noteOff (1, k), 0);
        p.processBlock (buf, off);
        for (int b = 0; b < 40; ++b) { juce::MidiBuffer e; p.processBlock (buf, e); }
        return ons;
    };
    auto describe = [] (const juce::Array<std::pair<int, int>>& ons)
    {
        juce::String t; for (auto& o : ons) t << o.second << "@" << o.first << " "; return t.trim();
    };

    auto up = playChord ({ 64, 60, 67 }, 20);
    const bool upOk = up.size() == 3 && up[0].second == 60 && up[1].second == 64 && up[2].second == 67
                      && std::abs ((up[2].first - up[0].first) - 1440) <= 2 && std::abs ((up[1].first - up[0].first) - 720) <= 2;
    CHECK (upOk && up[0].first == 0, "rasgueo hacia arriba: C E G, 30 ms del primero al último, sin retraso en acordes de clip (" + describe (up) + ")");

    set ("strumDir", 1.0f);
    auto down = playChord ({ 60, 64, 67 }, 20);
    CHECK (down.size() == 3 && down[0].second == 67 && down[2].second == 60, "rasgueo hacia abajo: G E C (" + describe (down) + ")");

    set ("strumDir", 2.0f);
    auto a1 = playChord ({ 60, 64, 67 }, 20), a2 = playChord ({ 60, 64, 67 }, 20);
    CHECK (a1.size() == 3 && a2.size() == 3 && a1[0].second != a2[0].second, "ALTERNATE: una vez sube, otra baja");
    set ("strumDir", 0.0f);

    set ("strumOn", 0.0f);
    auto plain = playChord ({ 60, 64, 67 }, 20);
    CHECK (plain.size() == 3 && plain[0].first == plain[2].first, "rasgueo apagado: el acorde suena junto");
    set ("strumOn", 1.0f);

    auto single = playChord ({ 60 }, 10);
    CHECK (single.size() == 1 && single[0].first <= 580, "una sola nota espera como mucho 12 ms (" + describe (single) + ")");

    set ("voiceMode", 0.0f);
    auto mono = playChord ({ 60, 64 }, 10);
    bool monoNow = true; for (auto& o : mono) monoNow = monoNow && o.first == 0;
    CHECK (monoNow, "en MONO el rasgueo no actúa");
    set ("voiceMode", 1.0f);

    // RITMO: the whole chord each step, strummed.
    set ("arpOn", 1.0f); set ("arpMode", 4.0f); set ("arpRate", 4.0f); set ("t7", 0.0f); set ("t9", 0.0f); set ("t10", 0.0f); set ("t11", 0.0f); set ("t13", 0.0f);
    set ("key", 0.0f); set ("scale", 0.0f); set ("strumSpeed", 40.0f);
    for (int b = 0; b < 5; ++b) { juce::MidiBuffer e; p.processBlock (buf, e); }
    juce::Array<std::pair<int, int>> r;
    for (int b = 0; b < 30; ++b)
    {
        juce::MidiBuffer in;
        if (b == 0) in.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0);
        p.processBlock (buf, in);
        for (const auto meta : in) if (meta.getMessage().isNoteOn() && r.size() < 3) r.add ({ b * 480 + meta.samplePosition, meta.getMessage().getNoteNumber() });
    }
    const bool ritmo = r.size() == 3 && r[0].second == 60 && r[1].second == 64 && r[2].second == 67 && std::abs ((r[2].first - r[0].first) - 1920) <= 2;
    CHECK (ritmo, "RITMO con rasgueo: C E G una tras otra, 40 ms (" + describe (r) + ")");
    juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 60), 0); p.processBlock (buf, off);

    set ("strumSync", 1.0f); set ("strumDiv", 3.0f);                  // 1/16 at 120 BPM = 125 ms
    CHECK (std::abs (p.strumSettings (120.0).totalMs - 125.0) < 0.01, "SYNC: 1/16 a 120 BPM = 125 ms");
}

// Accents must show as á é í ó ú ñ, never as "Ã©" (text built from UTF-8 bytes read as Latin-1).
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
    for (auto& c : Presets::categories()) if (garbled (c)) bad.add (c);
    const auto h = mwHelp();
    if (garbled (h.plugin) || garbled (h.summary)) bad.add (h.summary);
    for (auto& sec : h.sections)
    {
        if (garbled (sec.title)) bad.add (sec.title);
        for (auto& it : sec.items) { if (garbled (it.name)) bad.add (it.name); if (garbled (it.text)) bad.add (it.text); }
    }
    MelouProcessor p;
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
    CHECK (bad.isEmpty(), "tildes bien escritas en nombres, grupos, ayuda, parámetros y textos de la ventana ("
                          + juce::String (tips.size()) + " textos revisados)" + (bad.isEmpty() ? "" : ": " + bad.joinIntoString (" | ").substring (0, 300)));
}

static void chordTests()
{
    MelouProcessor p;
    FakeHead head;
    p.setPlayHead (&head);
    p.prepareToPlay (48000.0, 480);
    juce::AudioBuffer<float> buf (2, 480);
    auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
    set ("voiceMode", 1.0f); set ("arpOn", 0.0f); set ("keysMode", 0.0f); set ("strumOn", 0.0f);
    set ("t7", 0.0f); set ("t9", 0.0f); set ("t10", 0.0f); set ("t11", 0.0f); set ("t13", 0.0f);
    set ("key", 0.0f); set ("scale", 0.0f);                          // Do mayor
    set ("chordOn", 1.0f);
    CHECK (p.chordActive(), "ACORDE activo en POLI con el arpegiador apagado");

    auto block = [&] (std::initializer_list<std::pair<int, bool>> evs)   // (note, on?)
    {
        juce::MidiBuffer in;
        for (auto e : evs) in.addEvent (e.second ? juce::MidiMessage::noteOn (1, e.first, (juce::uint8) 100) : juce::MidiMessage::noteOff (1, e.first), 0);
        p.processBlock (buf, in);
        juce::Array<std::pair<int, int>> ons;
        for (const auto meta : in) if (meta.getMessage().isNoteOn()) ons.add ({ meta.samplePosition, meta.getMessage().getNoteNumber() });
        return ons;
    };
    auto rest = [&] (int blocks) { for (int b = 0; b < blocks; ++b) { juce::MidiBuffer e; p.processBlock (buf, e); } };
    auto soundingAll = [&] (const Theory::ArpChord& c) { for (int i = 0; i < c.count; ++i) if (! p.isNoteOn (c.notes[(size_t) i])) return false; return true; };
    auto soundingAny = [&] () { for (int n = 0; n < 128; ++n) if (p.isNoteOn (n)) return true; return false; };

    const auto cMaj = p.chordFor (60), eMin = p.chordFor (64);
    auto ons = block ({ { 60, true } });
    bool same = ons.size() == cMaj.count && cMaj.count == 3;
    for (auto& o : ons) same = same && o.first == 0;
    CHECK (same, "ACORDE: una tecla (C) suena el acorde completo C E G de una vez");
    rest (40);
    CHECK (soundingAll (cMaj), "ACORDE: el acorde queda sostenido mientras mantienes la tecla");
    block ({ { 64, true } });                                        // Em shares E and G
    block ({ { 60, false } });
    rest (2);
    CHECK (soundingAll (eMin) && ! p.isNoteOn (60), "ACORDE: dos acordes que comparten notas; al soltar C siguen sonando las de Em");
    block ({ { 64, false } });
    rest (2);
    CHECK (! soundingAny(), "ACORDE: al soltar todo, se apaga todo (no quedan notas pegadas)");
    rest (60);

    set ("t7", 1.0f);
    CHECK (p.chordFor (62).count == 4, "ACORDE usa las tensiones (Dm7 = 4 notas)");
    set ("t7", 0.0f);

    set ("strumOn", 1.0f); set ("strumSync", 0.0f); set ("strumSpeed", 30.0f); set ("strumDir", 0.0f);
    set ("strumCurve", 0.0f); set ("strumVel", 0.0f); set ("strumHuman", 0.0f);
    juce::Array<std::pair<int, int>> all;
    for (int b = 0; b < 20; ++b)
    {
        auto o = b == 0 ? block ({ { 60, true } }) : block ({});
        for (auto x : o) all.add ({ b * 480 + x.first, x.second });
    }
    CHECK (all.size() == 3 && all[0].second == 60 && all[2].second == 67 && std::abs ((all[2].first - all[0].first) - 1440) <= 2,
           "ACORDE + RASGUEO: una tecla y el acorde se rasguea (C E G en 30 ms)");
    block ({ { 60, false } }); rest (40);
    CHECK (! soundingAny(), "ACORDE + RASGUEO: al soltar se apaga todo");

    set ("arpOn", 1.0f);
    CHECK (! p.chordActive(), "con el arpegiador prendido manda el arpegiador (ACORDE no aplica)");
    set ("arpOn", 0.0f); set ("voiceMode", 0.0f);
    CHECK (! p.chordActive(), "en MONO ACORDE no aplica");
    set ("voiceMode", 1.0f);
    block ({ { 60, true } }); rest (3);
    set ("chordOn", 0.0f);
    rest (2);
    CHECK (! soundingAny(), "apagar ACORDE con la tecla abajo no deja notas pegadas");
    block ({ { 60, false } });
}

static void pictureTests (const juce::File& folder)
{
    MelouProcessor p;
    p.prepareToPlay (48000.0, 512);
    auto set = [&] (const char* id, float v) { auto* pr = p.apvts.getParameter (id); pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
    set ("arpOn", 1.0f); set ("t9", 1.0f); set ("arpOct", 1.0f);
    p.loadPreset (8);   // a stereo sound so the imager shows something
    set ("arpOn", 1.0f);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0);
    p.processBlock (buf, m);
    for (int b = 0; b < 30; ++b) { juce::MidiBuffer e; p.processBlock (buf, e); }

    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* editor = dynamic_cast<MelouEditor*> (ed.get());
    CHECK (editor != nullptr, "se abre la interfaz");
    if (editor == nullptr) return;
    auto& panel = editor->getPanel();
    for (int k = 0; k < 4; ++k) { juce::MidiBuffer e; p.processBlock (buf, e); panel.refreshNow(); }
    juce::PNGImageFormat png;
    auto img = panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f);
    auto file = folder.getChildFile ("interfaz.png");
    file.deleteFile();
    if (auto os = file.createOutputStream()) png.writeImageToStream (img, *os);
    CHECK (file.existsAsFile(), "foto de la interfaz: " + file.getFullPathName());
    // RITMO: the note figures replace the chord screen; eighth-note triplet chosen.
    set ("arpMode", 4.0f); set ("arpRate", 5.0f);
    panel.refreshNow();
    auto img2 = panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f);
    auto file2 = folder.getChildFile ("interfaz-ritmo.png");
    file2.deleteFile();
    if (auto os = file2.createOutputStream()) png.writeImageToStream (img2, *os);
    CHECK (file2.existsAsFile(), "foto con RITMO y figuras: " + file2.getFullPathName());
    // Strum on (POLI): the strip lights up and its screen draws the strum.
    set ("voiceMode", 1.0f); set ("strumOn", 1.0f); set ("strumSpeed", 60.0f); set ("strumCurve", 30.0f); set ("strumVel", -30.0f); set ("strumDir", 3.0f);
    panel.refreshNow();
    auto img3 = panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f);
    auto file3 = folder.getChildFile ("interfaz-rasgueo.png");
    file3.deleteFile();
    if (auto os = file3.createOutputStream()) png.writeImageToStream (img3, *os);
    CHECK (file3.existsAsFile(), "foto con RASGUEO: " + file3.getFullPathName());
    // ACORDE on: the chord screen shows the chord of the key you play.
    set ("arpOn", 0.0f); set ("chordOn", 1.0f);
    { juce::MidiBuffer m2; m2.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0); p.processBlock (buf, m2); }
    for (int k = 0; k < 4; ++k) { juce::MidiBuffer e; p.processBlock (buf, e); panel.refreshNow(); }
    auto img4 = panel.createComponentSnapshot (panel.getLocalBounds(), true, 2.0f);
    auto file4 = folder.getChildFile ("interfaz-acorde.png");
    file4.deleteFile();
    if (auto os = file4.createOutputStream()) png.writeImageToStream (img4, *os);
    CHECK (file4.existsAsFile(), "foto con ACORDE: " + file4.getFullPathName());
    editor->setSize (500, 437);
    CHECK (editor->getWidth() == 500, "la ventana cambia de tamaño (50 %)");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<MelouProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    theoryTests();
    ladderTests();
    presetTests();
    playTests();
    shapeUnisonTests();
    undoTests();
    strumTests();
    chordTests();
    accentTests();
    pictureTests (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]).getParentDirectory()
                           : juce::File::getCurrentWorkingDirectory());
    std::cout << (failures == 0 ? "\nTODO BIEN\n" : "\nHAY FALLAS: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
