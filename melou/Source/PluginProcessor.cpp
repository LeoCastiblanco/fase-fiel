#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}

APVTS::ParameterLayout MelouProcessor::createLayout()
{
    APVTS::ParameterLayout l;
    auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };
    auto choice = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };
    auto flt = [&] (const juce::String& id, const juce::String& name, juce::NormalisableRange<float> r, float def, const juce::String& unit = {})
    { l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def, juce::AudioParameterFloatAttributes().withLabel (unit))); };
    auto lin = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float def, const juce::String& unit = {})
    { flt (id, name, juce::NormalisableRange<float> (lo, hi), def, unit); };
    auto boolean = [&] (const juce::String& id, const juce::String& name, bool def)
    { l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };

    // --- Song
    choice ("key", "Tonalidad", Theory::keyNames(), 9);
    choice ("scale", "Escala", Theory::scaleNames(), 1);
    choice ("keysMode", "Teclas", { "Libre", "Solo escala" }, 0);
    boolean ("t7", u ("Tensión 7"), true);
    boolean ("t9", u ("Tensión 9"), false);
    boolean ("t10", u ("Tensión 10"), false);
    boolean ("t11", u ("Tensión 11"), false);
    boolean ("t13", u ("Tensión 13"), false);

    // --- Arpeggiator
    boolean ("arpOn", "Arpegiador", false);
    choice ("arpMode", "Modo arpegio", { "Arriba", "Arriba y abajo", "Abajo", "Al azar", u ("Ritmo (acorde)") }, 0);
    choice ("arpRate", "Arp Rate", MelouProcessor::rateNames(), 6);
    choice ("arpOct", "Arp Octaves", { "1", "2", "3" }, 0);
    lin ("arpGate", u ("Duración nota"), 0.05f, 1.0f, 0.6f);
    lin ("arpSwing", "Swing", 0.0f, 1.0f, 0.0f);

    // --- Strum (rasgueo)
    boolean ("strumOn", "Strum", false);
    flt ("strumSpeed", "Strum Speed", skewed (0.0f, 500.0f, 60.0f), 40.0f, "ms");
    boolean ("strumSync", "Strum Sync", false);
    choice ("strumDiv", "Strum Sync Speed", MelouProcessor::strumSyncNames(), 1);
    choice ("strumDir", "Strum Direction", MelouProcessor::strumDirNames(), 0);
    lin ("strumCurve", "Strum Curve", -100.0f, 100.0f, 0.0f, "%");
    lin ("strumVel", "Strum Velocity", -100.0f, 100.0f, 0.0f, "%");
    lin ("strumHuman", "Strum Humanize", 0.0f, 100.0f, 0.0f, "%");

    // --- Chord (ACORDE): one key plays the whole chord of the key, sustained (POLI, arpeggiator off)
    boolean ("chordOn", "Chord", false);

    // --- Voice
    choice ("voiceMode", "Voces", { "Mono", "Poli" }, 0);
    boolean ("legato", "Legato", true);
    flt ("glide", "Glide", skewed (0.0f, 2.0f, 0.15f), 0.0f, "s");

    // --- Oscillators
    for (int o = 1; o <= 3; ++o)
    {
        const auto n = juce::String (o);
        choice ("o" + n + "Wave", "Wave " + n, Sound::waveNames(), o == 2 ? 1 : 0);
        choice ("o" + n + "Oct", "Octave " + n, Sound::octaveNames(), 2);
        lin ("o" + n + "Tune", "Tune " + n, -12.0f, 12.0f, 0.0f, "st");
        lin ("o" + n + "Shape", "Shape " + n, 0.0f, 1.0f, 0.0f);
        lin ("o" + n + "Level", "Level " + n, 0.0f, 1.0f, o == 1 ? 0.8f : 0.0f);
        lin ("o" + n + "Uni", u ("Unísono ") + n, 0.0f, 1.0f, 0.0f);
    }
    lin ("subLevel", "Sub", 0.0f, 1.0f, 0.0f);
    choice ("subOct", "Sub Octave", { "-1", "-2" }, 0);
    lin ("noise", "Noise", 0.0f, 1.0f, 0.0f);
    lin ("drift", "Deriva", 0.0f, 1.0f, 0.3f);
    boolean ("sync", "Sync", false);
    lin ("fm", "FM 3 a 1", 0.0f, 1.0f, 0.0f);
    choice ("character", u ("Carácter"), { u ("Analógico"), "Digital" }, 0);

    // --- Filter & envelopes
    flt ("cutoff", "Cutoff", skewed (20.0f, 20000.0f, 1000.0f), 2500.0f, "Hz");
    lin ("reso", "Resonance", 0.0f, 1.0f, 0.2f);
    lin ("filterEnv", "Envolvente filtro", -1.0f, 1.0f, 0.4f);
    lin ("drive", "Drive", 0.0f, 1.0f, 0.3f);
    lin ("keyTrack", "Teclado", 0.0f, 1.0f, 0.5f);
    lin ("lfoFilter", "LFO al filtro", 0.0f, 1.0f, 0.0f);
    flt ("ampA", "Attack", skewed (0.001f, 5.0f, 0.3f), 0.005f, "s");
    flt ("ampD", "Decay", skewed (0.01f, 8.0f, 0.8f), 0.4f, "s");
    lin ("ampS", "Sustain", 0.0f, 1.0f, 0.8f);
    flt ("ampR", "Release", skewed (0.005f, 8.0f, 0.8f), 0.3f, "s");
    flt ("filA", "Filter Attack", skewed (0.001f, 5.0f, 0.3f), 0.005f, "s");
    flt ("filD", "Filter Decay", skewed (0.01f, 8.0f, 0.8f), 0.4f, "s");
    lin ("filS", "Filter Sustain", 0.0f, 1.0f, 0.3f);
    flt ("filR", "Filter Release", skewed (0.005f, 8.0f, 0.8f), 0.3f, "s");
    flt ("lfoRate", "LFO", skewed (0.05f, 15.0f, 2.5f), 5.0f, "Hz");
    lin ("vibrato", "Vibrato", 0.0f, 50.0f, 0.0f, "ct");
    lin ("width", "Width", 0.0f, 1.0f, 0.5f);
    lin ("velSens", "Velocidad", 0.0f, 1.0f, 0.3f);

    // --- Effects
    lin ("chorus", "Chorus", 0.0f, 1.0f, 0.0f);
    lin ("delay", "Delay", 0.0f, 1.0f, 0.0f);
    choice ("delayDiv", "Tiempo delay", Sound::delayDivisionNames(), 2);
    lin ("reverb", "Reverb", 0.0f, 1.0f, 0.0f);
    lin ("tape", "Tape", 0.0f, 1.0f, 0.0f);
    lin ("volume", "Volume", -24.0f, 6.0f, 0.0f, "dB");
    return l;
}

MelouProcessor::MelouProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LACHMelou", createLayout())
{
    apvts.state.setProperty ("presetName", Presets::factory().front().name, nullptr);
    applyValues (Presets::factory().front().values);
}

bool MelouProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void MelouProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    synth.prepare (sr);
    fx.prepare (sr, samplesPerBlock);
    strummer.prepare (sr);
    numArpOns = 0; strumNextUp = true;
    uiQueue.reset (sr);
    numHeld = 0; numArpOffs = 0; arpIndex = 0; arpParity = 0; arpNextTime = -1;
    noteCount.fill (0);
    soundingLo = 0; soundingHi = 0;
    sLL = sRR = sLR = 0.0;
}

//==============================================================================
static float raw (const APVTS& s, const juce::String& id) { return s.getRawParameterValue (id)->load(); }
static int rawi (const APVTS& s, const juce::String& id) { return juce::roundToInt (raw (s, id)); }

int MelouProcessor::getKey() const   { return rawi (apvts, "key"); }
int MelouProcessor::getScale() const { return rawi (apvts, "scale"); }
int MelouProcessor::getTensions() const
{
    int t = 0;
    if (raw (apvts, "t7") > 0.5f)  t |= Theory::t7;
    if (raw (apvts, "t9") > 0.5f)  t |= Theory::t9;
    if (raw (apvts, "t10") > 0.5f) t |= Theory::t10;
    if (raw (apvts, "t11") > 0.5f) t |= Theory::t11;
    if (raw (apvts, "t13") > 0.5f) t |= Theory::t13;
    return t;
}

Theory::ArpChord MelouProcessor::chordFor (int rootNote) const
{
    return Theory::arpChord (rootNote, getKey(), getScale(), getTensions());
}

bool MelouProcessor::arpBuildsChord() const { return rawi (apvts, "voiceMode") == 1; }

bool MelouProcessor::chordActive() const
{
    return raw (apvts, "chordOn") > 0.5f && rawi (apvts, "voiceMode") == 1 && raw (apvts, "arpOn") < 0.5f;
}

void MelouProcessor::clearChords()
{
    for (auto& c : chordOf) c.count = 0;
    chordRef.fill (0);
}

void MelouProcessor::expandChords (juce::MidiBuffer& in, int numSamples)
{
    // ACORDE: each key becomes its chord (same sample, so the strum sees one chord).
    // A note shared by two held chords is started once and stopped when the last one lets go.
    juce::MidiBuffer outBuf;
    for (const auto meta : in)
    {
        const auto m = meta.getMessage();
        const int pos = juce::jlimit (0, juce::jmax (0, numSamples - 1), meta.samplePosition);
        auto release = [&] (int key)
        {
            auto& c = chordOf[(size_t) key];
            for (int i = 0; i < c.count; ++i)
            {
                const int nn = c.notes[(size_t) i];
                if (chordRef[(size_t) nn] > 0 && --chordRef[(size_t) nn] == 0)
                    outBuf.addEvent (juce::MidiMessage::noteOff (m.getChannel(), nn), pos);
            }
            const bool had = c.count > 0;
            c.count = 0;
            return had;
        };
        if (m.isNoteOn())
        {
            const int key = m.getNoteNumber();
            release (key);
            const int root = Theory::snapToScale (key, getKey(), getScale());
            const auto chord = chordFor (root);
            arpRootShown = root;                     // the chord screen shows it
            auto& c = chordOf[(size_t) key];
            for (int i = 0; i < chord.count; ++i)
            {
                const int nn = juce::jlimit (0, 127, chord.notes[(size_t) i]);
                c.notes[(size_t) c.count++] = nn;
                if (chordRef[(size_t) nn]++ == 0)
                    outBuf.addEvent (juce::MidiMessage::noteOn (m.getChannel(), nn, m.getVelocity()), pos);
            }
        }
        else if (m.isNoteOff())
        {
            if (! release (m.getNoteNumber())) outBuf.addEvent (m, pos);   // a key held from before ACORDE
        }
        else
        {
            if (m.isAllNotesOff() || m.isAllSoundOff()) clearChords();
            outBuf.addEvent (m, pos);
        }
    }
    in.swapWith (outBuf);
}

Theory::ArpChord MelouProcessor::heldNotes() const
{
    Theory::ArpChord c;
    std::array<int, 32> v {};
    int n = 0;
    for (int i = 0; i < numHeld; ++i) v[(size_t) n++] = held[(size_t) i].played;
    std::sort (v.begin(), v.begin() + n);
    for (int i = 0; i < n && c.count < (int) c.notes.size(); ++i)
        if (c.count == 0 || c.notes[(size_t) c.count - 1] != v[(size_t) i]) c.notes[(size_t) c.count++] = v[(size_t) i];
    return c;
}

void MelouProcessor::updateHeldShown()
{
    if (numHeld == 0) return;                        // keep showing the last notes you played together
    const auto c = heldNotes();
    for (int i = 0; i < c.count; ++i) heldShown[(size_t) i] = c.notes[(size_t) i];
    heldShownCount = c.count;
}

Theory::ArpChord MelouProcessor::arpNotesFor (int rootNote) const
{
    if (arpBuildsChord()) return chordFor (rootNote);
    Theory::ArpChord c;
    const int n = juce::jlimit (0, (int) c.notes.size(), heldShownCount.load());
    for (int i = 0; i < n; ++i) c.notes[(size_t) c.count++] = heldShown[(size_t) i].load();
    if (c.count == 0) c.notes[(size_t) c.count++] = juce::jlimit (0, 127, rootNote);
    return c;
}

void MelouProcessor::readParams()
{
    const auto& s = apvts;
    for (int o = 0; o < 3; ++o)
    {
        const auto n = juce::String (o + 1);
        auto& op = sp.osc[(size_t) o];
        op.wave = rawi (s, "o" + n + "Wave");
        op.octave = rawi (s, "o" + n + "Oct");
        op.tune = raw (s, "o" + n + "Tune");
        op.shape = raw (s, "o" + n + "Shape");
        op.level = raw (s, "o" + n + "Level");
        op.unison = raw (s, "o" + n + "Uni");
    }
    sp.sub = raw (s, "subLevel"); sp.subOct = rawi (s, "subOct");
    sp.noise = raw (s, "noise"); sp.drift = raw (s, "drift");
    sp.sync = raw (s, "sync") > 0.5f; sp.fm = raw (s, "fm"); sp.character = rawi (s, "character");
    sp.cutoff = raw (s, "cutoff"); sp.reso = raw (s, "reso"); sp.filterEnv = raw (s, "filterEnv");
    sp.drive = raw (s, "drive"); sp.keyTrack = raw (s, "keyTrack"); sp.lfoFilter = raw (s, "lfoFilter");
    sp.ampA = raw (s, "ampA"); sp.ampD = raw (s, "ampD"); sp.ampS = raw (s, "ampS"); sp.ampR = raw (s, "ampR");
    sp.filA = raw (s, "filA"); sp.filD = raw (s, "filD"); sp.filS = raw (s, "filS"); sp.filR = raw (s, "filR");
    sp.glide = raw (s, "glide"); sp.lfoRate = raw (s, "lfoRate"); sp.vibrato = raw (s, "vibrato");
    sp.width = raw (s, "width"); sp.velSens = raw (s, "velSens");
    sp.bendSemis = bend * 2.0f; sp.modWheel = mod;

    fp.chorus = raw (s, "chorus"); fp.delay = raw (s, "delay"); fp.delayDiv = rawi (s, "delayDiv");
    fp.reverb = raw (s, "reverb"); fp.tape = raw (s, "tape"); fp.volumeDb = raw (s, "volume");
}

//==============================================================================
void MelouProcessor::uiNoteOn (int note, float velocity)
{
    auto m = juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, note), juce::jlimit (0.01f, 1.0f, velocity));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiQueue.addMessageToQueue (m);
}

void MelouProcessor::uiNoteOff (int note)
{
    auto m = juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, note));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiQueue.addMessageToQueue (m);
}

void MelouProcessor::uiPitchBend (float v)
{
    auto m = juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, juce::roundToInt (8192.0f + v * 8191.0f)));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiQueue.addMessageToQueue (m);
}

void MelouProcessor::uiModWheel (float v)
{
    auto m = juce::MidiMessage::controllerEvent (1, 1, juce::jlimit (0, 127, juce::roundToInt (v * 127.0f)));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiQueue.addMessageToQueue (m);
}

bool MelouProcessor::isNoteOn (int note) const noexcept
{
    if (note < 0 || note > 127) return false;
    return note < 64 ? ((soundingLo.load() >> note) & 1) != 0 : ((soundingHi.load() >> (note - 64)) & 1) != 0;
}

//==============================================================================
void MelouProcessor::playNote (int note, float vel, int offset, juce::MidiBuffer& out)
{
    note = juce::jlimit (0, 127, note);
    synth.noteOn (note, vel);
    if (noteCount[(size_t) note]++ == 0) out.addEvent (juce::MidiMessage::noteOn (1, note, vel), offset);
}

void MelouProcessor::stopNote (int note, int offset, juce::MidiBuffer& out)
{
    note = juce::jlimit (0, 127, note);
    if (noteCount[(size_t) note] > 0 && --noteCount[(size_t) note] == 0)
    {
        synth.noteOff (note);
        out.addEvent (juce::MidiMessage::noteOff (1, note), offset);
    }
}

void MelouProcessor::stopEverything (int offset, juce::MidiBuffer& out)
{
    numArpOns = 0;
    for (int n = 0; n < 128; ++n)
        if (noteCount[(size_t) n] > 0) { noteCount[(size_t) n] = 0; out.addEvent (juce::MidiMessage::noteOff (1, n), offset); }
    numArpOffs = 0;
    synth.allNotesOff();
}

void MelouProcessor::keyDown (int note, float vel, int offset, juce::MidiBuffer& out)
{
    keyUp (note, offset, out);                       // same key twice: restart it
    const int played = rawi (apvts, "keysMode") == 1 ? Theory::snapToScale (note, getKey(), getScale()) : note;
    if (numHeld >= (int) held.size()) keyUp (held[0].key, offset, out);
    const bool wasEmpty = numHeld == 0;
    held[(size_t) numHeld++] = { note, played, vel };
    updateHeldShown();

    if (arpOnNow)
    {
        arpRootShown = played;
        if (wasEmpty)
        {
            arpIndex = 0; arpParity = 0;
            arpNextTime = clock + offset;            // DAW stopped: start right away
        }
    }
    else playNote (played, vel, offset, out);
}

void MelouProcessor::keyUp (int note, int offset, juce::MidiBuffer& out)
{
    for (int i = 0; i < numHeld; ++i)
    {
        if (held[(size_t) i].key != note) continue;
        const int played = held[(size_t) i].played;
        for (int j = i; j < numHeld - 1; ++j) held[(size_t) j] = held[(size_t) j + 1];
        --numHeld;
        if (! arpOnNow) stopNote (played, offset, out);
        else if (numHeld > 0) arpRootShown = held[(size_t) numHeld - 1].played;
        return;
    }
}

//==============================================================================
juce::StringArray MelouProcessor::rateNames()
{
    return { "1/2", "1/2T", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
}

double MelouProcessor::rateBeats (int index)
{
    // Half, quarter, eighth, sixteenth (each straight then triplet), and thirty-second, in beats.
    static const double b[] = { 2.0, 4.0 / 3.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return b[juce::jlimit (0, 8, index)];
}

double MelouProcessor::arpStepSamples (double bpm) const
{
    return rateBeats (rawi (apvts, "arpRate")) * 60.0 / juce::jmax (30.0, bpm) * sr;
}

void MelouProcessor::arpStep (int offset, double stepSamples, juce::MidiBuffer& out)
{
    if (numHeld == 0) return;
    const auto& top = held[(size_t) numHeld - 1];
    const auto chord = arpBuildsChord() ? chordFor (top.played) : heldNotes();   // MONO: only your notes
    if (chord.count == 0) return;

    const int mode = rawi (apvts, "arpMode");
    const int octaves = rawi (apvts, "arpOct") + 1;
    const juce::int64 offTime = clock + offset + (juce::int64) juce::jmax (8.0, raw (apvts, "arpGate") * stepSamples * 0.98);
    auto play = [&] (int note)
    {
        note = juce::jlimit (0, 127, note);
        playNote (note, top.vel, offset, out);
        if (numArpOffs < (int) arpOffs.size()) arpOffs[(size_t) numArpOffs++] = { offTime, note };
        else stopNote (note, offset, out);
    };

    if (mode == 4)                                   // rhythm: the whole chord every step
    {
        if (! strumActive() || chord.count < 2)
        {
            for (int i = 0; i < chord.count; ++i) play (chord.notes[(size_t) i]);
        }
        else
        {
            // Strummed: the notes start one after another (never longer than most of the step).
            double bpm = 120.0;
            if (auto* ph = getPlayHead()) if (auto p = ph->getPosition()) if (auto b = p->getBpm()) bpm = *b;
            const auto st = strumSettings (bpm);
            const double total = juce::jmin (st.totalMs * 0.001 * sr, stepSamples * 0.9);
            bool up = true;
            switch (st.direction)
            {
                case strum::Down:      up = false; break;
                case strum::Alternate: up = strumNextUp; strumNextUp = ! strumNextUp; break;
                case strum::Groove:    up = (arpIndex & 1) == 0; break;      // down-beat up, off-beat down
                case strum::Random:    up = rng.nextBool(); break;
                default: break;
            }
            const int nc = chord.count;
            for (int k = 0; k < nc; ++k)
            {
                const int note = juce::jlimit (0, 127, chord.notes[(size_t) k]);
                const int order = up ? k : nc - 1 - k;
                const double x = (double) order / (double) (nc - 1);
                double delay = total * strum::onsetFraction (order, nc, st.curve);
                float vel = top.vel * (1.0f + st.velocity * (float) x);
                if (st.humanize > 0.0f)
                {
                    if (order > 0) delay += rng.nextDouble() * st.humanize * 0.010 * sr;
                    vel *= 1.0f + st.humanize * 0.15f * (rng.nextFloat() * 2.0f - 1.0f);
                }
                vel = juce::jlimit (0.01f, 1.0f, vel);
                const auto d = (juce::int64) delay;
                if (d <= 0) { playNote (note, vel, offset, out);
                              if (numArpOffs < (int) arpOffs.size()) arpOffs[(size_t) numArpOffs++] = { offTime, note }; else stopNote (note, offset, out); }
                else if (numArpOns < (int) arpOns.size())
                    arpOns[(size_t) numArpOns++] = { clock + offset + d, offTime + d, note, vel };
            }
        }
    }
    else
    {
        const int nb = chord.count, n = nb * octaves, i = arpIndex;
        auto noteAt = [&] (int idx) { return chord.notes[(size_t) (idx % nb)] + 12 * (idx / nb); };
        int idx = 0;
        switch (mode)
        {
            case 0: idx = i % n; break;
            case 1: { const int period = juce::jmax (1, 2 * n - 2); const int j = i % period; idx = j < n ? j : period - j; break; }
            case 2: idx = n - 1 - i % n; break;
            default: idx = rng.nextInt (n); break;
        }
        play (noteAt (juce::jlimit (0, n - 1, idx)));
    }
    ++arpIndex;
}

void MelouProcessor::fireArpOns (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out)
{
    for (int i = 0; i < numArpOns;)
    {
        const auto a = arpOns[(size_t) i];
        if (a.time > upTo) { ++i; continue; }
        arpOns[(size_t) i] = arpOns[(size_t) --numArpOns];
        const int pos = (int) juce::jmax ((juce::int64) 0, a.time - blockStart);
        playNote (a.note, a.vel, pos, out);
        if (numArpOffs < (int) arpOffs.size()) arpOffs[(size_t) numArpOffs++] = { a.offTime, a.note };
        else stopNote (a.note, pos, out);
    }
}

juce::StringArray MelouProcessor::strumSyncNames() { return { "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" }; }

double MelouProcessor::strumSyncBeats (int i)
{
    static const double b[] = { 1.0 / 16.0, 1.0 / 8.0, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 };
    return b[juce::jlimit (0, 6, i)];
}

juce::StringArray MelouProcessor::strumDirNames() { return { "Up", "Down", "Alternate", "Groove", "Random" }; }

bool MelouProcessor::strumActive() const
{
    return raw (apvts, "strumOn") > 0.5f && rawi (apvts, "voiceMode") == 1;
}

strum::Settings MelouProcessor::strumSettings (double bpm) const
{
    strum::Settings s;
    s.active = strumActive();
    s.totalMs = raw (apvts, "strumSync") > 0.5f ? strumSyncBeats (rawi (apvts, "strumDiv")) * 60000.0 / juce::jmax (30.0, bpm)
                                                 : (double) raw (apvts, "strumSpeed");
    s.direction = rawi (apvts, "strumDir");
    s.curve = raw (apvts, "strumCurve") * 0.01f;
    s.velocity = raw (apvts, "strumVel") * 0.01f;
    s.humanize = raw (apvts, "strumHuman") * 0.01f;
    s.chordsOnly = true;
    return s;
}

void MelouProcessor::fireArpOffs (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out)
{
    for (int i = 0; i < numArpOffs;)
    {
        const auto a = arpOffs[(size_t) i];
        if (a.time > upTo) { ++i; continue; }
        arpOffs[(size_t) i] = arpOffs[(size_t) --numArpOffs];
        stopNote (a.note, (int) juce::jmax ((juce::int64) 0, a.time - blockStart), out);
    }
}

//==============================================================================
void MelouProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (buffer.getNumChannels() < 2) return;

    juce::MidiBuffer out;

    // Mode switches that need the notes stopped first.
    const bool arpParam = raw (apvts, "arpOn") > 0.5f;
    const bool monoParam = rawi (apvts, "voiceMode") == 0;
    const bool chordParam = chordActive();
    if (chordParam != chordNow)
    {
        // ACORDE switched: let go of everything so no chord note hangs.
        stopEverything (0, out);
        numHeld = 0;
        clearChords();
        chordNow = chordParam;
    }
    if (arpParam != arpOnNow || monoParam != monoNow)
    {
        stopEverything (0, out);
        if (arpParam && ! arpOnNow && numHeld > 0) { arpIndex = 0; arpNextTime = clock; arpRootShown = held[(size_t) numHeld - 1].played; }
        if (! arpParam && arpOnNow) for (int i = 0; i < numHeld; ++i) playNote (held[(size_t) i].played, held[(size_t) i].vel, 0, out);
        arpOnNow = arpParam;
        monoNow = monoParam;
    }
    synth.setMono (monoNow, raw (apvts, "legato") > 0.5f);

    // ---- Collect what happens in this block
    struct Action { int pos; int kind; int value; float vel; };    // kind: 0 on, 1 off, 2 all off, 3 bend, 4 mod, 5 arp step
    std::array<Action, 512> actions;
    int na = 0;
    auto push = [&] (Action a) { if (na < (int) actions.size()) actions[(size_t) na++] = a; };
    auto collect = [&] (const juce::MidiBuffer& b)
    {
        for (const auto meta : b)
        {
            const auto m = meta.getMessage();
            const int pos = juce::jlimit (0, n - 1, meta.samplePosition);
            if (m.isNoteOn())                          push ({ pos, 0, m.getNoteNumber(), m.getFloatVelocity() });
            else if (m.isNoteOff())                    push ({ pos, 1, m.getNoteNumber(), 0.0f });
            else if (m.isAllNotesOff() || m.isAllSoundOff()) push ({ pos, 2, 0, 0.0f });
            else if (m.isPitchWheel())                 push ({ pos, 3, m.getPitchWheelValue(), 0.0f });
            else if (m.isControllerOfType (1))         push ({ pos, 4, m.getControllerValue(), 0.0f });
        }
    };
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, hasPpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; hasPpq = true; playing = pos->getIsPlaying(); }
        }

    // Notes from the DAW and the screen keyboard; chords you play are strummed (POLI, arpeggiator off).
    juce::MidiBuffer in;
    in.addEvents (midi, 0, n, 0);
    juce::MidiBuffer ui;
    uiQueue.removeNextBlockOfMessages (ui, n);
    in.addEvents (ui, 0, n, 0);
    if (chordNow) expandChords (in, n);
    auto st = strumSettings (bpm);
    st.active = st.active && ! arpOnNow;
    strummer.process (in, n, st, ppq, bpm, hasPpq);
    collect (in);
    hostPlaying = playing;
    const double stepLen = arpStepSamples (bpm);
    const float swing = raw (apvts, "arpSwing") * 0.33f;
    if (playing && arpOnNow)
    {
        // Arpeggio steps locked to the song grid (swing delays the off-beats).
        const double stepBeats = rateBeats (rawi (apvts, "arpRate"));
        const double ppqPerSample = bpm / 60.0 / sr;
        const double sw = swing * stepBeats;
        auto k = (juce::int64) std::floor ((ppq - sw) / stepBeats);
        for (int guard = 0; guard < 256; ++guard, ++k)
        {
            const double t = (double) k * stepBeats + ((k & 1) != 0 ? sw : 0.0);
            if (t < ppq - 1.0e-9) continue;
            const int off = (int) std::floor ((t - ppq) / ppqPerSample + 0.5);
            if (off >= n) break;
            push ({ juce::jmax (0, off), 5, 0, 0.0f });
        }
    }
    std::stable_sort (actions.begin(), actions.begin() + na, [] (const Action& a, const Action& b) { return a.pos < b.pos; });

    // ---- Run them in order, rendering the audio in between
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    readParams();
    synth.setParams (sp);

    auto exec = [&] (const Action& a)
    {
        switch (a.kind)
        {
            case 0: keyDown (a.value, a.vel, a.pos, out); break;
            case 1: keyUp (a.value, a.pos, out); break;
            case 2: numHeld = 0; stopEverything (a.pos, out); break;
            case 3: bend = (float) (a.value - 8192) / 8192.0f; out.addEvent (juce::MidiMessage::pitchWheel (1, a.value), a.pos); readParams(); synth.setParams (sp); break;
            case 4: mod = (float) a.value / 127.0f; out.addEvent (juce::MidiMessage::controllerEvent (1, 1, a.value), a.pos); readParams(); synth.setParams (sp); break;
            default:
                fireArpOffs (clock + a.pos, clock, out);
                arpStep (a.pos, stepLen, out);
                break;
        }
    };

    int pos = 0, ai = 0;
    for (;;)
    {
        while (ai < na && actions[(size_t) ai].pos <= pos) exec (actions[(size_t) ai++]);
        fireArpOns (clock + pos, clock, out);
        fireArpOffs (clock + pos, clock, out);
        if (! hostPlaying && arpRunning())
        {
            // DAW stopped: the arpeggiator runs on its own clock at the song tempo.
            if (arpNextTime < clock) arpNextTime = clock + pos;
            while (arpNextTime <= clock + pos)
            {
                arpStep (pos, stepLen, out);
                arpNextTime += (juce::int64) std::llround (stepLen * ((arpParity++ & 1) == 0 ? 1.0 + swing : 1.0 - swing));
            }
        }
        int next = n;
        if (ai < na) next = juce::jmin (next, actions[(size_t) ai].pos);
        for (int i = 0; i < numArpOffs; ++i) next = juce::jmin (next, (int) juce::jmin ((juce::int64) n, arpOffs[(size_t) i].time - clock));
        for (int i = 0; i < numArpOns; ++i) next = juce::jmin (next, (int) juce::jmin ((juce::int64) n, arpOns[(size_t) i].time - clock));
        if (! hostPlaying && arpRunning()) next = juce::jmin (next, (int) juce::jmin ((juce::int64) n, arpNextTime - clock));
        next = juce::jlimit (pos + 1, n, next);
        synth.render (L + pos, R + pos, next - pos);
        pos = next;
        if (pos >= n) break;
    }
    clock += n;

    fx.process (buffer, n, fp, bpm);

    // ---- For the screen: meter, sounding notes, stereo image
    for (int c = 0; c < 2; ++c)
    {
        const float peak = buffer.getMagnitude (c, 0, n);
        outMeter[c] = juce::jmax (peak, outMeter[c].load() * 0.85f);
        if (peak > 1.0f) clipped = true;
    }
    juce::uint64 lo = 0, hi = 0;
    for (int k = 0; k < 128; ++k)
        if (noteCount[(size_t) k] > 0) { if (k < 64) lo |= (juce::uint64) 1 << k; else hi |= (juce::uint64) 1 << (k - 64); }
    soundingLo = lo; soundingHi = hi;
    bendShown = bend; modShown = mod;

    const double a = 1.0 - std::exp (-1.0 / (0.3 * sr));
    for (int i = 0; i < n; ++i)
    {
        sLL += a * ((double) L[i] * L[i] - sLL);
        sRR += a * ((double) R[i] * R[i] - sRR);
        sLR += a * ((double) L[i] * R[i] - sLR);
    }
    const double den = std::sqrt (sLL * sRR);
    correlation = den > 1.0e-9 ? (float) juce::jlimit (-1.0, 1.0, sLR / den) : 1.0f;
    for (int i = 0; i < n; ++i)
    {
        if (++scopeDecim < 2) continue;
        scopeDecim = 0;
        int s1, z1, s2, z2;
        scopeFifo.prepareToWrite (1, s1, z1, s2, z2);
        if (z1 > 0) { scopeL[(size_t) s1] = L[i]; scopeR[(size_t) s1] = R[i]; scopeFifo.finishedWrite (1); }
    }

    midi.swapWith (out);
}

int MelouProcessor::readScope (float* left, float* right, int maxPoints)
{
    int s1, z1, s2, z2;
    scopeFifo.prepareToRead (juce::jmin (maxPoints, scopeFifo.getNumReady()), s1, z1, s2, z2);
    for (int i = 0; i < z1; ++i) { left[i] = scopeL[(size_t) (s1 + i)]; right[i] = scopeR[(size_t) (s1 + i)]; }
    for (int i = 0; i < z2; ++i) { left[z1 + i] = scopeL[(size_t) (s2 + i)]; right[z1 + i] = scopeR[(size_t) (s2 + i)]; }
    scopeFifo.finishedRead (z1 + z2);
    return z1 + z2;
}

//==============================================================================
juce::File MelouProcessor::writeArpMidi() const
{
    const int root = getArpRoot() >= 0 ? getArpRoot() : 60 + getKey() - (getKey() > 6 ? 12 : 0);
    const auto chord = arpNotesFor (root);
    const double stepBeats = rateBeats (rawi (apvts, "arpRate"));
    const int ticks = 960;
    const int steps = (int) std::round (8.0 / stepBeats);              // 2 bars of 4/4
    const int mode = rawi (apvts, "arpMode"), octaves = rawi (apvts, "arpOct") + 1;
    const double gate = raw (apvts, "arpGate"), swing = raw (apvts, "arpSwing") * 0.33;
    juce::Random r (1234);

    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, "LACH Mellow"), 0);
    const int nb = juce::jmax (1, chord.count), n = nb * octaves;
    for (int i = 0; i < steps; ++i)
    {
        const double t0 = (i * stepBeats + ((i & 1) ? swing * stepBeats : 0.0)) * ticks;
        const double t1 = t0 + juce::jmax (0.05, gate * 0.98) * stepBeats * ticks;
        auto add = [&] (int note)
        {
            seq.addEvent (juce::MidiMessage::noteOn (1, juce::jlimit (0, 127, note), (juce::uint8) 100), t0);
            seq.addEvent (juce::MidiMessage::noteOff (1, juce::jlimit (0, 127, note)), t1);
        };
        if (mode == 4) { for (int k = 0; k < chord.count; ++k) add (chord.notes[(size_t) k]); continue; }
        int idx = 0;
        switch (mode)
        {
            case 0: idx = i % n; break;
            case 1: { const int period = juce::jmax (1, 2 * n - 2); const int j = i % period; idx = j < n ? j : period - j; break; }
            case 2: idx = n - 1 - i % n; break;
            default: idx = r.nextInt (n); break;
        }
        add (chord.notes[(size_t) (idx % nb)] + 12 * (idx / nb));
    }
    seq.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticks);
    file.addTrack (seq);
    auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Mellow").getChildFile ("MIDI");
    folder.createDirectory();
    auto f = folder.getChildFile (juce::File::createLegalFileName ("LACH Mellow arpegio " + Theory::chordName (chord, getKey(), getScale()) + ".mid"));
    f.deleteFile();
    if (auto os = f.createOutputStream()) file.writeTo (*os);
    return f;
}

//==============================================================================
juce::Array<juce::File> MelouProcessor::userPresetFiles() const
{
    auto files = Presets::userFolder().findChildFiles (juce::File::findFiles, false, "*.lachpreset");
    files.sort();
    return files;
}

juce::StringArray MelouProcessor::presetNames() const
{
    juce::StringArray names;
    for (auto& p : Presets::factory()) names.add (p.name);
    for (auto& f : userPresetFiles()) names.add (f.getFileNameWithoutExtension());
    return names;
}

int MelouProcessor::getPresetIndex() const { return presetNames().indexOf (getPresetName()); }

void MelouProcessor::applyValues (const std::vector<std::pair<juce::String, float>>& valuesIn)
{
    // Older sounds had one unison for all oscillators: give it to each one.
    auto values = valuesIn;
    for (auto& v : valuesIn)
        if (v.first == "unison")
            for (auto id : { "o1Uni", "o2Uni", "o3Uni" })
            {
                bool has = false;
                for (auto& w : valuesIn) has = has || w.first == id;
                if (! has) values.push_back ({ id, v.second });
            }
    for (auto& id : Presets::soundParamIds())
    {
        auto* p = apvts.getParameter (id);
        if (p == nullptr) continue;
        float norm = p->getDefaultValue();
        for (auto& v : values)
            if (v.first == id) { norm = p->convertTo0to1 (v.second); break; }
        p->setValueNotifyingHost (norm);
    }
}

void MelouProcessor::loadPreset (int index)
{
    const auto& fac = Presets::factory();
    if (index < 0) return;
    if (index < (int) fac.size())
    {
        applyValues (fac[(size_t) index].values);
        apvts.state.setProperty ("presetName", fac[(size_t) index].name, nullptr);
        return;
    }
    const auto files = userPresetFiles();
    const int u = index - (int) fac.size();
    if (u >= files.size()) return;
    if (auto xml = juce::XmlDocument::parse (files[u]))
    {
        std::vector<std::pair<juce::String, float>> values;
        for (auto* e : xml->getChildWithTagNameIterator ("P"))
            values.push_back ({ e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("v") });
        applyValues (values);
        apvts.state.setProperty ("presetName", files[u].getFileNameWithoutExtension(), nullptr);
    }
}

bool MelouProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = Presets::userFolder();
    folder.createDirectory();
    juce::XmlElement xml ("LACHMelouPreset");
    xml.setAttribute ("name", clean);
    for (auto& id : Presets::soundParamIds())
    {
        auto* e = xml.createNewChildElement ("P");
        e->setAttribute ("id", id);
        e->setAttribute ("v", (double) apvts.getRawParameterValue (id)->load());
    }
    const bool ok = xml.writeTo (folder.getChildFile (clean + ".lachpreset"));
    if (ok) apvts.state.setProperty ("presetName", clean, nullptr);
    return ok;
}

void MelouProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void MelouProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            // Sessions saved before unison was per oscillator: copy the old value to all three.
            juce::String oldUni;
            bool hasNew = false;
            for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            {
                if (e->getStringAttribute ("id") == "unison") oldUni = e->getStringAttribute ("value");
                if (e->getStringAttribute ("id") == "o1Uni") hasNew = true;
            }
            if (oldUni.isNotEmpty() && ! hasNew)
                for (auto id : { "o1Uni", "o2Uni", "o3Uni" })
                {
                    auto* e = xml->createNewChildElement ("PARAM");
                    e->setAttribute ("id", id);
                    e->setAttribute ("value", oldUni);
                }
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

//==============================================================================
std::vector<float> MelouProcessor::snapshot() const
{
    std::vector<float> v;
    for (auto* p : getParameters()) v.push_back (p->getValue());
    return v;
}

void MelouProcessor::restore (const Snap& snap)
{
    auto params = getParameters();
    const auto& v = snap.values;
    for (int i = 0; i < params.size() && i < (int) v.size(); ++i)
    {
        auto* p = params[i];
        if (std::abs (p->getValue() - v[(size_t) i]) < 1.0e-6f) continue;
        p->beginChangeGesture();
        p->setValueNotifyingHost (v[(size_t) i]);
        p->endChangeGesture();
    }
    apvts.state.setProperty ("presetName", snap.presetName, nullptr);
    committed = snap;
    lastSeen = v;
    stableTicks = 0;
    changeFromUser = false;
}

void MelouProcessor::historyTick (bool userTouchedRecently)
{
    const auto now = snapshot();
    if (committed.values.empty()) { committed = { now, getPresetName() }; lastSeen = now; return; }
    if (now != lastSeen)
    {
        lastSeen = now;
        stableTicks = 0;
        changeFromUser = changeFromUser || userTouchedRecently;
        return;
    }
    if (now == committed.values) { changeFromUser = false; return; }
    if (++stableTicks < 9) return;                       // ~0.3 s without movement: one step
    if (changeFromUser)
    {
        undoStack.push_back (committed);
        if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }
    committed = { now, getPresetName() };
    changeFromUser = false;
}

bool MelouProcessor::undo()
{
    // A change still moving (not yet saved as a step) counts as the last step.
    const auto now = snapshot();
    if (! committed.values.empty() && now != committed.values)
    {
        undoStack.push_back (committed);
        redoStack.clear();
        committed = { now, getPresetName() };
    }
    if (undoStack.empty()) return false;
    redoStack.push_back (committed);
    auto s = undoStack.back();
    undoStack.pop_back();
    restore (s);
    return true;
}

bool MelouProcessor::redo()
{
    if (redoStack.empty()) return false;
    undoStack.push_back ({ snapshot(), getPresetName() });
    auto s = redoStack.back();
    redoStack.pop_back();
    restore (s);
    return true;
}

juce::AudioProcessorEditor* MelouProcessor::createEditor() { return new MelouEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MelouProcessor(); }
