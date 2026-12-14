#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

static juce::NormalisableRange<float> skewed (float lo, float hi, float centre)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (centre);
    return r;
}

APVTS::ParameterLayout ChordsProcessor::createLayout()
{
    APVTS::ParameterLayout l;
    auto choice = [&] (const char* id, const juce::String& name, const juce::StringArray& items, int def)
    { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };
    auto flt = [&] (const char* id, const juce::String& name, juce::NormalisableRange<float> r, float def, const juce::String& unit = {})
    { l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def, juce::AudioParameterFloatAttributes().withLabel (unit))); };
    auto lin = [&] (const char* id, const juce::String& name, float lo, float hi, float def, const juce::String& unit = {})
    { flt (id, name, juce::NormalisableRange<float> (lo, hi), def, unit); };
    auto boolean = [&] (const char* id, const juce::String& name, bool def)
    { l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };
    auto u = [] (const char* s) { return juce::String::fromUTF8 (s); };

    // --- Chords
    choice ("key", "Tonalidad", Theory::keyNames(), 9);
    choice ("scale", "Escala", Theory::scaleNames(), 1);
    choice ("kbMode", "Teclado", { "Teclas blancas = grados", u ("Nota real (en tonalidad)") }, 0);
    choice ("chordType", "Tipo", { "Auto", "Mayor", "Menor", "Dism.", "Aum." }, 0);
    boolean ("col7", "Color 7", false);
    boolean ("col9", "Color 9", false);
    boolean ("col11", "Color 11", false);
    boolean ("colSus2", "Color sus2", false);
    boolean ("colSus4", "Color sus4", false);
    boolean ("colAdd9", "Color add9", false);
    boolean ("col6", "Color 6", false);
    boolean ("col10", "Color 10", false);
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "register", 1 }, "Registro", 40, 76, 60));
    choice ("spread", "Apertura", { "Cerrado", "Abierto", "Amplio" }, 0);
    boolean ("voiceLead", u ("Conducción de voces"), true);
    lin ("strum", "Rasgueo", 0.0f, 120.0f, 0.0f, "ms");
    lin ("humanize", "Humano", 0.0f, 1.0f, 0.2f);
    boolean ("bassOn", "Bajo encendido", true);
    choice ("bassMode", "Bajo", { "Apagado", u ("Raíz"), u ("Raíz + 8va"), u ("Raíz + 5ta") }, 1);
    choice ("bassOct", "Octava del bajo", { "Grave", "Medio", "Agudo" }, 1);
    choice ("genre", u ("Género"), Theory::genreNames(), 1);
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "progIndex", 1 }, u ("Progresión"), 0, 15, 0));
    boolean ("autoPlay", u ("Tocar progresión"), false);
    choice ("chordLen", u ("Duración"), { u ("1 compás"), "2 tiempos", u ("2 compases") }, 0);
    boolean ("arpOn", "Arpegiador", false);
    choice ("arpMode", "Modo arpegio", { "Arriba", "Abajo", "Arriba y abajo", "Abajo y arriba", "Al azar", u ("Acorde rítmico") }, 0);
    choice ("arpRate", "Velocidad arpegio", { "1/4", "1/8", "1/8 tresillo", "1/16", "1/16 tresillo", "1/32" }, 3);
    choice ("arpOct", "Octavas arpegio", { "1 oct", "2 oct", "3 oct" }, 0);
    boolean ("rhyOn", "Ritmo", false);
    choice ("rhyRate", "Figura ritmo", { "Redonda", "Blanca", "Negra", "Corchea", "Corchea tresillo", "Semicorchea" }, 2);
    lin ("arpGate", u ("Duración nota"), 0.05f, 1.0f, 0.6f);
    lin ("arpSwing", "Swing", 0.0f, 1.0f, 0.0f);

    // --- Sound (everything a preset stores)
    choice ("engine", "Motor", Sound::engineNames(), 0);
    choice ("wave1", "Wave 1", Sound::waveNames(), 0);
    choice ("wave2", "Wave 2", Sound::waveNames(), 0);
    choice ("osc2Oct", "Octave 2", { "-1", "0", "+1" }, 1);
    lin ("detune", "Detune", 0.0f, 50.0f, 7.0f, "ct");
    lin ("oscMix", "Osc Mix", 0.0f, 1.0f, 0.5f);
    lin ("sub", "Sub", 0.0f, 1.0f, 0.0f);
    lin ("noise", "Noise", 0.0f, 1.0f, 0.0f);
    choice ("fmRatio", "Ratio FM", Sound::fmRatioNames(), 1);
    lin ("fmIndex", "FM Index", 0.0f, 10.0f, 2.0f);
    flt ("fmDecay", "FM Decay", skewed (0.02f, 5.0f, 0.6f), 0.8f, "s");
    lin ("fmFeedback", "Feedback FM", 0.0f, 1.0f, 0.0f);
    lin ("epHard", "Dureza", 0.0f, 1.0f, 0.5f);
    lin ("epBell", "Campana", 0.0f, 1.0f, 0.3f);
    flt ("cutoff", "Cutoff", skewed (30.0f, 20000.0f, 1500.0f), 4000.0f, "Hz");
    lin ("reso", "Resonance", 0.0f, 1.0f, 0.2f);
    lin ("filterEnv", "Filter Env Amt", -1.0f, 1.0f, 0.3f);
    flt ("ampA", "Attack", skewed (0.001f, 5.0f, 0.3f), 0.01f, "s");
    flt ("ampD", "Decay", skewed (0.01f, 8.0f, 0.8f), 0.4f, "s");
    lin ("ampS", "Sustain", 0.0f, 1.0f, 0.8f);
    flt ("ampR", "Release", skewed (0.01f, 8.0f, 0.8f), 0.5f, "s");
    flt ("filA", "Filter Attack", skewed (0.001f, 5.0f, 0.3f), 0.01f, "s");
    flt ("filD", "Filter Decay", skewed (0.01f, 8.0f, 0.8f), 0.4f, "s");
    lin ("filS", "Filter Sustain", 0.0f, 1.0f, 0.3f);
    flt ("filR", "Filter Release", skewed (0.01f, 8.0f, 0.8f), 0.5f, "s");
    flt ("lfoRate", "LFO Rate", skewed (0.05f, 12.0f, 2.0f), 4.0f, "Hz");
    lin ("vibrato", "Vibrato", 0.0f, 40.0f, 0.0f, "ct");
    lin ("lfoFilter", "LFO Filter", 0.0f, 1.0f, 0.0f);
    lin ("tremolo", "Tremolo", 0.0f, 1.0f, 0.0f);
    lin ("analog", "Analog", 0.0f, 1.0f, 0.3f);
    lin ("velSens", "Velocity", 0.0f, 1.0f, 0.5f);
    lin ("width", "Width", 0.0f, 1.0f, 0.5f);
    lin ("chorusMix", "Chorus", 0.0f, 1.0f, 0.2f);
    flt ("chorusRate", "Chorus Rate", skewed (0.05f, 3.0f, 0.6f), 0.6f, "Hz");
    lin ("chorusDepth", "Chorus Depth", 0.0f, 1.0f, 0.3f);
    lin ("tapeDrive", "Tape Drive", 0.0f, 1.0f, 0.2f);
    lin ("tapeWow", "Tape Wow", 0.0f, 1.0f, 0.2f);
    lin ("tone", "Tone", 0.0f, 1.0f, 0.85f);
    lin ("delayMix", "Delay", 0.0f, 1.0f, 0.0f);
    choice ("delayDiv", "Delay Time", Sound::delayDivisionNames(), 3);
    lin ("delayFb", "Delay Feedback", 0.0f, 0.9f, 0.3f);
    lin ("reverbMix", "Reverb", 0.0f, 1.0f, 0.2f);
    lin ("reverbSize", "Reverb Size", 0.0f, 1.0f, 0.5f);
    choice ("bassType", "Sonido bajo", Sound::bassTypeNames(), 0);
    lin ("bassLevel", "Nivel bajo", -30.0f, 6.0f, -6.0f, "dB");
    lin ("volume", "Volume", -24.0f, 6.0f, 0.0f, "dB");
    return l;
}

ChordsProcessor::ChordsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHChords", createLayout())
{
    apvts.state.setProperty ("presetName", Presets::factory().front().name, nullptr);
    applyValues (Presets::factory().front().values);
    for (auto& c : cardEdit) c = 0;
    apvts.state.addListener (this);
}

void ChordsProcessor::syncCardEdits()
{
    auto parts = juce::StringArray::fromTokens (apvts.state.getProperty ("cardEdits").toString(), ",", "");
    for (int i = 0; i < (int) cardEdit.size(); ++i) cardEdit[(size_t) i] = i < parts.size() ? parts[i].getIntValue() : 0;
    cardEditProg = (int) apvts.state.getProperty ("cardEditsProg", -1);
}

int ChordsProcessor::getCardEdit (int step) const
{
    if (cardEditProg.load() != currentProgressionIndex()) return 0;
    const int n = (int) currentProgression().steps.size();
    return cardEdit[(size_t) ((((step % n) + n) % n) & 7)].load();
}

void ChordsProcessor::setCardEdit (int step, int code)
{
    const int cur = currentProgressionIndex();
    juce::StringArray parts;
    for (int i = 0; i < (int) cardEdit.size(); ++i)
        parts.add (juce::String (cardEditProg.load() == cur ? cardEdit[(size_t) i].load() : 0));
    parts.set (juce::jlimit (0, 7, step), juce::String (code));
    apvts.copyState();
    beginUndoStep();
    apvts.state.setProperty ("cardEditsProg", cur, &undoManager);
    apvts.state.setProperty ("cardEdits", parts.joinIntoString (","), &undoManager);
    syncCardEdits();
    undoManager.beginNewTransaction();
}

bool ChordsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ChordsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    synth.prepare (sr);
    fx.prepare (sr, samplesPerBlock);
    bassBuffer.setSize (2, juce::jmax (1, samplesPerBlock));
    uiQueue.reset (sr);
    for (auto& t : triggers) t = {};
    numPending = 0;
    chordCount.fill (0);
    bassCount.fill (0);
    autoStep = -1;
    numArpOffs = 0; arpIndex = 0; arpParity = 0; arpNextTime = -1;
    publishSounding();
}

//==============================================================================
static float raw (const APVTS& s, const char* id) { return s.getRawParameterValue (id)->load(); }
static int rawi (const APVTS& s, const char* id) { return juce::roundToInt (raw (s, id)); }

int ChordsProcessor::getKey() const          { return rawi (apvts, "key"); }
int ChordsProcessor::getScale() const        { return rawi (apvts, "scale"); }
int ChordsProcessor::getTypeOverride() const { return rawi (apvts, "chordType"); }
int ChordsProcessor::getColours() const
{
    int c = 0;
    if (raw (apvts, "col7") > 0.5f)    c |= Theory::c7;
    if (raw (apvts, "col9") > 0.5f)    c |= Theory::c9;
    if (raw (apvts, "col11") > 0.5f)   c |= Theory::c11;
    if (raw (apvts, "colSus2") > 0.5f) c |= Theory::sus2;
    if (raw (apvts, "colSus4") > 0.5f) c |= Theory::sus4;
    if (raw (apvts, "colAdd9") > 0.5f) c |= Theory::add9;
    if (raw (apvts, "col6") > 0.5f)    c |= Theory::six;
    if (raw (apvts, "col10") > 0.5f)   c |= Theory::c10;
    return c;
}

int ChordsProcessor::currentProgressionIndex() const
{
    const auto list = Theory::progressionsForGenre (rawi (apvts, "genre"));
    if (list.empty()) return 0;
    return list[(size_t) (rawi (apvts, "progIndex") % (int) list.size())];
}

const Theory::Progression& ChordsProcessor::currentProgression() const
{
    return Theory::library()[(size_t) currentProgressionIndex()];
}

void ChordsProcessor::selectProgression (int genre, int position)
{
    const auto list = Theory::progressionsForGenre (genre);
    if (list.empty()) return;
    beginUndoStep();
    position = ((position % (int) list.size()) + (int) list.size()) % (int) list.size();
    auto set = [this] (const char* id, float realValue)
    {
        auto* p = apvts.getParameter (id);
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
    };
    set ("genre", (float) genre);
    set ("progIndex", (float) position);
    set ("scale", (float) Theory::library()[(size_t) list[(size_t) position]].scale);
}

Theory::Chord ChordsProcessor::chordForStep (int step) const
{
    const auto& prog = currentProgression();
    const auto& s = prog.steps[(size_t) (((step % (int) prog.steps.size()) + (int) prog.steps.size()) % (int) prog.steps.size())];
    const int edit = getCardEdit (step);
    if (edit >= 2000)
    {
        const auto& alts = Theory::alternatives ((edit - 2000) / 100);
        const int idx = (edit - 2000) % 100;
        if (idx < (int) alts.size()) return Theory::customChord (getKey(), getScale(), alts[(size_t) idx]);
    }
    if (edit >= 1000)
        return Theory::diatonic (getKey(), getScale(), juce::jlimit (0, 6, edit - 1000), getColours(), getTypeOverride());
    if (s.fixed >= 0 && s.fixed < (int) Theory::fixedChords().size())
        return Theory::fixedChord (getKey(), getScale(), Theory::fixedChords()[(size_t) s.fixed]);
    return Theory::diatonic (getKey(), getScale(), s.degree, s.colours | getColours(), s.type != 0 ? s.type : getTypeOverride());
}

//==============================================================================
void ChordsProcessor::readParams()
{
    const auto& s = apvts;
    sp.engine = rawi (s, "engine");
    sp.wave1 = rawi (s, "wave1"); sp.wave2 = rawi (s, "wave2"); sp.osc2Oct = rawi (s, "osc2Oct");
    sp.detune = raw (s, "detune"); sp.oscMix = raw (s, "oscMix"); sp.sub = raw (s, "sub"); sp.noise = raw (s, "noise");
    sp.fmRatio = Sound::fmRatioValue (rawi (s, "fmRatio")); sp.fmIndex = raw (s, "fmIndex");
    sp.fmDecay = raw (s, "fmDecay"); sp.fmFeedback = raw (s, "fmFeedback");
    sp.epHard = raw (s, "epHard"); sp.epBell = raw (s, "epBell");
    sp.cutoff = raw (s, "cutoff"); sp.reso = raw (s, "reso"); sp.filterEnv = raw (s, "filterEnv");
    sp.ampA = raw (s, "ampA"); sp.ampD = raw (s, "ampD"); sp.ampS = raw (s, "ampS"); sp.ampR = raw (s, "ampR");
    sp.filA = raw (s, "filA"); sp.filD = raw (s, "filD"); sp.filS = raw (s, "filS"); sp.filR = raw (s, "filR");
    sp.lfoRate = raw (s, "lfoRate"); sp.vibrato = raw (s, "vibrato"); sp.lfoFilter = raw (s, "lfoFilter");
    sp.tremolo = raw (s, "tremolo"); sp.analogDrift = raw (s, "analog"); sp.velSens = raw (s, "velSens");
    sp.width = raw (s, "width");
    sp.bassType = rawi (s, "bassType"); sp.bassLevelDb = raw (s, "bassLevel");
    // With the arpeggiator (single short notes) a long held bass sounds too heavy: sit it 4 dB lower.
    if (raw (s, "arpOn") > 0.5f && raw (s, "rhyOn") < 0.5f) sp.bassLevelDb -= 4.0f;

    fp.chorusMix = raw (s, "chorusMix"); fp.chorusRate = raw (s, "chorusRate"); fp.chorusDepth = raw (s, "chorusDepth");
    fp.tapeDrive = raw (s, "tapeDrive"); fp.tapeWow = raw (s, "tapeWow"); fp.tone = raw (s, "tone");
    fp.delayMix = raw (s, "delayMix"); fp.delayDiv = rawi (s, "delayDiv"); fp.delayFb = raw (s, "delayFb");
    fp.reverbMix = raw (s, "reverbMix"); fp.reverbSize = raw (s, "reverbSize");
    fp.volumeDb = raw (s, "volume");
}

//==============================================================================
void ChordsProcessor::uiPress (Source src, int value, float velocity)
{
    auto m = juce::MidiMessage::noteOn ((int) src, juce::jlimit (0, 127, value), juce::jlimit (0.01f, 1.0f, velocity));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiQueue.addMessageToQueue (m);
}

void ChordsProcessor::uiRelease (Source src, int value)
{
    auto m = juce::MidiMessage::noteOff ((int) src, juce::jlimit (0, 127, value));
    m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001);
    uiQueue.addMessageToQueue (m);
}

void ChordsProcessor::chordFromSource (int channel, int value, Theory::Chord& chord, int& step) const
{
    const int key = getKey(), scale = getScale(), colours = getColours(), type = getTypeOverride();
    step = -1;
    if (channel == (int) Source::card)
    {
        step = value;
        chord = chordForStep (value);
        return;
    }
    int degree = 0, extra = 0;
    if (channel == (int) Source::pad)
        degree = juce::jlimit (0, 6, value);
    else if (channel == (int) Source::pianoKey || rawi (apvts, "kbMode") == 1)
        degree = Theory::degreeForPitchClass (key, scale, value % 12);
    else
    {
        // White keys C D E F G A B = degrees 1..7 of the key. A black key plays the chord of
        // the white key below it with a 7th added.
        static const int map[12]   = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        static const bool black[12] = { false, true, false, true, false, false, true, false, true, false, true, false };
        degree = map[value % 12];
        if (black[value % 12]) extra = Theory::c7;
    }
    chord = Theory::diatonic (key, scale, degree, colours | extra, type);
}

void ChordsProcessor::triggerOn (int sourceId, const Theory::Chord& chord, float velocity, int offset, juce::MidiBuffer& out)
{
    triggerOff (sourceId, offset, out);

    int slot = -1;
    for (int i = 0; i < (int) triggers.size(); ++i) if (! triggers[(size_t) i].active) { slot = i; break; }
    if (slot < 0) { triggerOff (triggers[0].source, offset, out); slot = 0; }

    const bool arp = arpOrRhythm();
    const bool arpWasEmpty = ! arpHasNotes();
    auto& t = triggers[(size_t) slot];
    t.active = true;
    t.source = sourceId;
    t.arp = arp;
    t.vel = velocity;
    t.chord = Theory::voice (chord, rawi (apvts, "register"), rawi (apvts, "spread"), lastVoicing, raw (apvts, "voiceLead") > 0.5f);
    t.bassV = Theory::bass (chord, raw (apvts, "bassOn") > 0.5f ? rawi (apvts, "bassMode") : 0, rawi (apvts, "bassOct"));
    lastVoicing = t.chord;

    const double strum = raw (apvts, "strum") * 0.001 * sr;
    const float human = raw (apvts, "humanize");
    auto add = [&] (int note, float vel, double delay, bool isBass)
    {
        if (numPending >= (int) pending.size()) return;
        pending[(size_t) numPending++] = { clock + offset + (juce::int64) delay, note, vel, isBass, slot };
    };
    if (arp && arpWasEmpty)
    {
        arpIndex = 0; arpParity = 0;
        arpNextTime = clock + offset;      // when the DAW is stopped, start right away
    }
    for (int i = 0; i < (arp ? 0 : t.chord.count); ++i)
    {
        const double jitter = human * rng.nextDouble() * 0.012 * sr;
        const float v = juce::jlimit (0.05f, 1.0f, velocity * (1.0f - human * 0.25f * rng.nextFloat()));
        add (t.chord.notes[(size_t) i], v, strum * i + jitter, false);
    }
    for (int i = 0; i < t.bassV.count; ++i)
        add (t.bassV.notes[(size_t) i], velocity, human * rng.nextDouble() * 0.004 * sr, true);

    lastDegree = chord.degree;
    lastExtra = 0;
}

void ChordsProcessor::triggerOff (int sourceId, int offset, juce::MidiBuffer& out)
{
    for (int ti = 0; ti < (int) triggers.size(); ++ti)
    {
        auto& t = triggers[(size_t) ti];
        if (! t.active || t.source != sourceId) continue;

        // Notes still waiting (strum) never start; the rest are released.
        auto notStarted = [&] (int note, bool isBass)
        {
            for (int i = 0; i < numPending; ++i)
                if (pending[(size_t) i].trigger == ti && pending[(size_t) i].note == note && pending[(size_t) i].bass == isBass)
                {
                    pending[(size_t) i] = pending[(size_t) --numPending];
                    return true;
                }
            return false;
        };
        for (int i = 0; i < (t.arp ? 0 : t.chord.count); ++i)
        {
            const int n = t.chord.notes[(size_t) i];
            if (notStarted (n, false)) continue;
            if (chordCount[(size_t) n] > 0 && --chordCount[(size_t) n] == 0)
            {
                synth.noteOff (n);
                out.addEvent (juce::MidiMessage::noteOff (1, n), offset);
            }
        }
        for (int i = 0; i < t.bassV.count; ++i)
        {
            const int n = t.bassV.notes[(size_t) i];
            if (notStarted (n, true)) continue;
            if (bassCount[(size_t) n] > 0 && --bassCount[(size_t) n] == 0)
            {
                synth.bassOff (n);
                out.addEvent (juce::MidiMessage::noteOff (2, n), offset);
            }
        }
        t.active = false;
    }
}

void ChordsProcessor::firePending (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out)
{
    for (int i = 0; i < numPending;)
    {
        const auto p = pending[(size_t) i];
        if (p.time > upTo) { ++i; continue; }
        pending[(size_t) i] = pending[(size_t) --numPending];
        const int offset = (int) juce::jmax ((juce::int64) 0, p.time - blockStart);
        if (p.bass)
        {
            synth.bassOn (p.note, p.vel);
            if (bassCount[(size_t) p.note]++ == 0) out.addEvent (juce::MidiMessage::noteOn (2, p.note, p.vel), offset);
        }
        else
        {
            synth.noteOn (p.note, p.vel);
            if (chordCount[(size_t) p.note]++ == 0) out.addEvent (juce::MidiMessage::noteOn (1, p.note, p.vel), offset);
        }
    }
}

bool ChordsProcessor::arpHasNotes() const
{
    for (auto& t : triggers) if (t.active && t.arp && t.chord.count > 0) return true;
    return false;
}

bool ChordsProcessor::arpOrRhythm() const
{
    return raw (apvts, "arpOn") > 0.5f || raw (apvts, "rhyOn") > 0.5f;
}

double ChordsProcessor::stepBeats() const
{
    // RITMO (whole chord repeated on a note value) wins over the arpeggiator's rate.
    if (raw (apvts, "rhyOn") > 0.5f)
    {
        static const double rhy[] = { 4.0, 2.0, 1.0, 0.5, 1.0 / 3.0, 0.25 };
        return rhy[juce::jlimit (0, 5, rawi (apvts, "rhyRate"))];
    }
    static const double beats[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    return beats[juce::jlimit (0, 5, rawi (apvts, "arpRate"))];
}

double ChordsProcessor::arpStepSamples (double bpm) const
{
    return stepBeats() * 60.0 / juce::jmax (30.0, bpm) * sr;
}

void ChordsProcessor::arpStep (int offset, double stepSamples, juce::MidiBuffer& out)
{
    // Notes held for the arpeggiator, low to high.
    std::array<int, 32> base {};
    int nb = 0;
    float vel = 0.8f;
    for (auto& t : triggers)
    {
        if (! (t.active && t.arp)) continue;
        vel = t.vel;
        for (int i = 0; i < t.chord.count && nb < (int) base.size(); ++i)
        {
            const int n = t.chord.notes[(size_t) i];
            bool dup = false;
            for (int k = 0; k < nb; ++k) dup = dup || base[(size_t) k] == n;
            if (! dup) base[(size_t) nb++] = n;
        }
    }
    if (nb == 0) return;
    std::sort (base.begin(), base.begin() + nb);

    const bool rhythm = raw (apvts, "rhyOn") > 0.5f;
    const int mode = rhythm ? 5 : rawi (apvts, "arpMode");
    const int octaves = rhythm ? 1 : rawi (apvts, "arpOct") + 1;
    const float human = raw (apvts, "humanize");
    const juce::int64 offTime = clock + offset + (juce::int64) juce::jmax (8.0, raw (apvts, "arpGate") * stepSamples * 0.98);

    // Arpeggio notes are short: their attack must fit inside the note (slow pads would never open),
    // and a single note is lifted to sit at the level of the full chord.
    const float noteSecs = (float) ((double) (offTime - clock - offset) / sr);
    const float attackCap = juce::jmax (0.003f, 0.3f * noteSecs);
    const float gain = mode == 5 ? 1.0f : 1.3f;
    auto play = [&] (int note)
    {
        note = juce::jlimit (0, 127, note);
        const float v = juce::jlimit (0.05f, 1.0f, vel * (1.0f - human * 0.3f * rng.nextFloat()));
        synth.noteOn (note, v, attackCap, gain);
        if (chordCount[(size_t) note]++ == 0) out.addEvent (juce::MidiMessage::noteOn (1, note, v), offset);
        if (numArpOffs < (int) arpOffs.size()) arpOffs[(size_t) numArpOffs++] = { offTime, note };
    };

    if (mode == 5)                                   // rhythmic chord: the whole chord on every step
    {
        for (int i = 0; i < nb; ++i) play (base[(size_t) i]);
    }
    else
    {
        const int n = nb * octaves;
        auto noteAt = [&] (int idx) { return base[(size_t) (idx % nb)] + 12 * (idx / nb); };
        const int i = arpIndex;
        int idx = 0;
        switch (mode)
        {
            case 0: idx = i % n; break;
            case 1: idx = n - 1 - i % n; break;
            case 2: case 3:
            {
                const int period = juce::jmax (1, 2 * n - 2);
                const int j = i % period;
                idx = j < n ? j : period - j;
                if (mode == 3) idx = n - 1 - idx;
                break;
            }
            default: idx = rng.nextInt (n); break;
        }
        play (noteAt (juce::jlimit (0, n - 1, idx)));
    }
    ++arpIndex;
}

void ChordsProcessor::fireArpOffs (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out)
{
    for (int i = 0; i < numArpOffs;)
    {
        const auto a = arpOffs[(size_t) i];
        if (a.time > upTo) { ++i; continue; }
        arpOffs[(size_t) i] = arpOffs[(size_t) --numArpOffs];
        const int offset = (int) juce::jmax ((juce::int64) 0, a.time - blockStart);
        if (chordCount[(size_t) a.note] > 0 && --chordCount[(size_t) a.note] == 0)
        {
            synth.noteOff (a.note);
            out.addEvent (juce::MidiMessage::noteOff (1, a.note), offset);
        }
    }
}

void ChordsProcessor::publishSounding()
{
    juce::uint64 lo = 0, hi = 0;
    for (int n = 0; n < 64; ++n)  if (chordCount[(size_t) n] > 0) lo |= (juce::uint64) 1 << n;
    for (int n = 64; n < 128; ++n) if (chordCount[(size_t) n] > 0) hi |= (juce::uint64) 1 << (n - 64);
    soundingLo = lo; soundingHi = hi;
    int b = -1;
    for (int n = 0; n < 128; ++n) if (bassCount[(size_t) n] > 0) { b = n; break; }
    bassNoteShown = b;
}

bool ChordsProcessor::isChordNoteOn (int note) const noexcept
{
    if (note < 0 || note > 127) return false;
    return note < 64 ? ((soundingLo.load() >> note) & 1) != 0 : ((soundingHi.load() >> (note - 64)) & 1) != 0;
}

//==============================================================================
void ChordsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (buffer.getNumChannels() < 2) return;
    if (bassBuffer.getNumSamples() < n) bassBuffer.setSize (2, n, false, false, true);
    bassBuffer.clear();

    readParams();
    synth.setParams (sp);

    // ---- Collect what happens in this block
    struct Action { int pos; int kind; int channel; int value; float vel; };   // kind: 0 on, 1 off, 2 all off, 3 auto step, 4 auto stop
    std::array<Action, 512> actions;
    int na = 0;
    auto push = [&] (Action a) { if (na < (int) actions.size()) actions[(size_t) na++] = a; };

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int pos = juce::jlimit (0, n - 1, meta.samplePosition);
        if (m.isNoteOn())       push ({ pos, 0, 1, m.getNoteNumber(), m.getFloatVelocity() });
        else if (m.isNoteOff()) push ({ pos, 1, 1, m.getNoteNumber(), 0.0f });
        else if (m.isAllNotesOff() || m.isAllSoundOff()) push ({ pos, 2, 0, 0, 0.0f });
    }

    juce::MidiBuffer ui;
    uiQueue.removeNextBlockOfMessages (ui, n);
    for (const auto meta : ui)
    {
        const auto m = meta.getMessage();
        const int pos = juce::jlimit (0, n - 1, meta.samplePosition);
        if (m.isNoteOn())       push ({ pos, 0, m.getChannel(), m.getNoteNumber(), m.getFloatVelocity() });
        else if (m.isNoteOff()) push ({ pos, 1, m.getChannel(), m.getNoteNumber(), 0.0f });
    }

    double bpm = 120.0;
    bool playing = false;
    double ppq = 0.0;
    int numerator = 4, denominator = 4;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto p = pos->getPpqPosition()) { ppq = *p; playing = pos->getIsPlaying(); }
            if (auto ts = pos->getTimeSignature()) { numerator = ts->numerator; denominator = ts->denominator; }
        }

    hostPlaying = playing;
    currentBpm = bpm;
    const double arpStepLen = arpStepSamples (bpm);
    const float swing = raw (apvts, "arpSwing") * 0.33f;
    if (playing && (arpOrRhythm() || arpHasNotes()))
    {
        // Arpeggiator steps locked to the song grid (with swing on the off-beats).
        const double stepBeats = this->stepBeats();
        const double ppqPerSample = bpm / 60.0 / sr;
        const double sw = swing * stepBeats;
        auto k = (juce::int64) std::floor ((ppq - sw) / stepBeats);
        for (int guard = 0; guard < 256; ++guard, ++k)
        {
            const double t = (double) k * stepBeats + ((k & 1) != 0 ? sw : 0.0);
            if (t < ppq - 1.0e-9) continue;
            const int off = (int) std::floor ((t - ppq) / ppqPerSample + 0.5);
            if (off >= n) break;
            push ({ juce::jmax (0, off), 5, 0, 0, 0.0f });
        }
    }

    if (raw (apvts, "autoPlay") > 0.5f && playing)
    {
        const int steps = (int) currentProgression().steps.size();
        const double bar = juce::jmax (1.0, numerator * 4.0 / juce::jmax (1, denominator));
        const int len = rawi (apvts, "chordLen");
        const double bpc = len == 1 ? 2.0 : len == 2 ? bar * 2.0 : bar;
        const double ppqPerSample = bpm / 60.0 / sr;
        auto stepAt = [&] (double q) { const auto s = (juce::int64) std::floor (q / bpc + 1.0e-9); return (int) (((s % steps) + steps) % steps); };
        const int st = stepAt (ppq);
        if (st != autoStep) push ({ 0, 3, 0, st, 0.8f });
        double b = (std::floor (ppq / bpc + 1.0e-9) + 1.0) * bpc;
        for (int guard = 0; guard < 64; ++guard, b += bpc)
        {
            const int off = (int) std::ceil ((b - ppq) / ppqPerSample);
            if (off >= n) break;
            if (off > 0) push ({ off, 3, 0, stepAt (b + 1.0e-6), 0.8f });
        }
    }
    else if (autoStep >= 0) push ({ 0, 4, 0, 0, 0.0f });

    std::stable_sort (actions.begin(), actions.begin() + na, [] (const Action& a, const Action& b) { return a.pos < b.pos; });

    // ---- Run them in order, rendering the audio in between
    juce::MidiBuffer out;
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    auto* BL = bassBuffer.getWritePointer (0);
    auto* BR = bassBuffer.getWritePointer (1);

    auto exec = [&] (const Action& a)
    {
        switch (a.kind)
        {
            case 0:
            {
                Theory::Chord chord; int step = -1;
                chordFromSource (a.channel, a.value, chord, step);
                triggerOn ((a.channel << 8) | a.value, chord, a.vel, a.pos, out);
                if (step >= 0) playingStep = step;
                break;
            }
            case 1: triggerOff ((a.channel << 8) | a.value, a.pos, out); break;
            case 2:
                for (auto& t : triggers) if (t.active) triggerOff (t.source, a.pos, out);
                fireArpOffs (std::numeric_limits<juce::int64>::max(), clock, out);
                numPending = 0;
                synth.allNotesOff();
                chordCount.fill (0); bassCount.fill (0);
                autoStep = -1; playingStep = -1;
                break;
            case 3:
                triggerOn (autoSource, chordForStep (a.value), a.vel, a.pos, out);
                autoStep = a.value; playingStep = a.value;
                break;
            case 5:
                fireArpOffs (clock + a.pos, clock, out);
                arpStep (a.pos, arpStepLen, out);
                break;
            default:
                triggerOff (autoSource, a.pos, out);
                autoStep = -1; playingStep = -1;
                break;
        }
    };

    int pos = 0, ai = 0;
    for (;;)
    {
        while (ai < na && actions[(size_t) ai].pos <= pos) exec (actions[(size_t) ai++]);
        fireArpOffs (clock + pos, clock, out);
        if (! hostPlaying && arpHasNotes())
        {
            // DAW stopped: the arpeggiator runs on its own clock at the song tempo.
            if (arpNextTime < clock) arpNextTime = clock + pos;
            while (arpNextTime <= clock + pos)
            {
                arpStep (pos, arpStepLen, out);
                arpNextTime += (juce::int64) std::llround (arpStepLen * ((arpParity++ & 1) == 0 ? 1.0 + swing : 1.0 - swing));
            }
        }
        firePending (clock + pos, clock, out);
        int next = n;
        if (ai < na) next = juce::jmin (next, actions[(size_t) ai].pos);
        for (int i = 0; i < numPending; ++i) next = juce::jmin (next, (int) juce::jmin ((juce::int64) n, pending[(size_t) i].time - clock));
        for (int i = 0; i < numArpOffs; ++i) next = juce::jmin (next, (int) juce::jmin ((juce::int64) n, arpOffs[(size_t) i].time - clock));
        if (! hostPlaying && arpHasNotes()) next = juce::jmin (next, (int) juce::jmin ((juce::int64) n, arpNextTime - clock));
        next = juce::jlimit (pos + 1, n, next);
        synth.render (L + pos, R + pos, BL + pos, BR + pos, next - pos);
        pos = next;
        if (pos >= n) break;
    }
    clock += n;

    fx.process (buffer, bassBuffer, n, fp, bpm);
    publishSounding();

    for (int c = 0; c < 2; ++c)
    {
        const float peak = buffer.getMagnitude (c, 0, n);
        outMeter[c] = juce::jmax (peak, outMeter[c].load() * 0.85f);
        if (peak > 1.0f) clipped = true;
    }

    midi.swapWith (out);
}

//==============================================================================
juce::File ChordsProcessor::writeProgressionMidi (bool bassOnly) const
{
    const auto& prog = currentProgression();
    const int ticks = 960;
    const int len = rawi (apvts, "chordLen");
    const int beats = len == 1 ? 2 : len == 2 ? 8 : 4;
    const int bassMode = juce::jmax (1, rawi (apvts, "bassMode"));

    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, bassOnly ? "LACH Chords Bajo" : "LACH Chords"), 0);
    Theory::Voicing prev;
    for (int s = 0; s < (int) prog.steps.size(); ++s)
    {
        const auto chord = chordForStep (s);
        const double t0 = (double) s * beats * ticks, t1 = t0 + beats * ticks - 12;
        Theory::Voicing v = bassOnly ? Theory::bass (chord, bassMode, rawi (apvts, "bassOct"))
                                     : Theory::voice (chord, rawi (apvts, "register"), rawi (apvts, "spread"), prev, raw (apvts, "voiceLead") > 0.5f);
        if (! bassOnly) prev = v;
        for (int i = 0; i < v.count; ++i)
        {
            seq.addEvent (juce::MidiMessage::noteOn (bassOnly ? 2 : 1, v.notes[(size_t) i], (juce::uint8) 100), t0);
            seq.addEvent (juce::MidiMessage::noteOff (bassOnly ? 2 : 1, v.notes[(size_t) i]), t1);
        }
    }
    seq.updateMatchedPairs();

    juce::MidiFile file;
    file.setTicksPerQuarterNote (ticks);
    file.addTrack (seq);

    auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Chords").getChildFile ("MIDI");
    folder.createDirectory();
    const auto keyName = Theory::noteName (getKey(), getKey(), getScale());
    const auto name = juce::File::createLegalFileName (juce::String ("LACH ") + juce::String::fromUTF8 (prog.name) + " " + keyName + " "
                                                       + Theory::scaleNames()[getScale()] + (bassOnly ? " - Bajo" : "") + ".mid");
    auto f = folder.getChildFile (name);
    f.deleteFile();
    if (auto os = f.createOutputStream()) file.writeTo (*os);
    return f;
}

//==============================================================================
juce::Array<juce::File> ChordsProcessor::userPresetFiles() const
{
    auto files = Presets::userFolder().findChildFiles (juce::File::findFiles, false, "*.lachpreset");
    files.sort();
    return files;
}

juce::StringArray ChordsProcessor::presetNames() const
{
    juce::StringArray names;
    for (auto& p : Presets::factory()) names.add (p.name);
    for (auto& f : userPresetFiles()) names.add (f.getFileNameWithoutExtension());
    return names;
}

int ChordsProcessor::getPresetIndex() const
{
    return presetNames().indexOf (getPresetName());
}

void ChordsProcessor::applyValues (const std::vector<std::pair<juce::String, float>>& values)
{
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

void ChordsProcessor::loadPreset (int index)
{
    const auto& fac = Presets::factory();
    if (index < 0) return;
    apvts.copyState();     // flush pending changes into the previous undo step first
    beginUndoStep();
    if (index < (int) fac.size())
    {
        applyValues (fac[(size_t) index].values);
        apvts.state.setProperty ("presetName", fac[(size_t) index].name, &undoManager);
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
        apvts.state.setProperty ("presetName", files[u].getFileNameWithoutExtension(), &undoManager);
    }
}

bool ChordsProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = juce::File::createLegalFileName (name.trim());
    if (clean.isEmpty()) return false;
    auto folder = Presets::userFolder();
    folder.createDirectory();
    juce::XmlElement xml ("LACHPreset");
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

//==============================================================================
void ChordsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void ChordsProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            syncCardEdits();
        }
}

juce::AudioProcessorEditor* ChordsProcessor::createEditor() { return new ChordsEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChordsProcessor(); }
