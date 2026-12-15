#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace seventy;

namespace
{
const char* trackNames[numTracks] = { "BOMBO", "REDOBLANTE", "CROSS-STICK", "HI-HAT", "HAT ABIERTO", "TOMS", "CONGA", "PANDERETA" };
// General MIDI drum notes, so a keyboard or a MIDI clip plays the kit.
const int gmNote[numTracks][numVoices] = { { 36, 36, 36 }, { 38, 38, 38 }, { 37, 37, 37 }, { 42, 42, 42 }, { 46, 46, 46 },
                                           { 50, 47, 43 }, { 63, 62, 64 }, { 54, 54, 54 } };

bool sameSample (const SampleSettings& a, const SampleSettings& b)
{
    return a.mode == b.mode && a.start == b.start && a.end == b.end && a.reverse == b.reverse;
}

uint32_t hash32 (uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16;
    return x;
}

/** Undo step for anything written into the pattern bank. */
class BankAction : public juce::UndoableAction
{
public:
    struct Change { int index; uint32_t before, after; };
    struct LenChange { int p, s, t, before, after; };
    BankAction (Bank& b, std::vector<Change> c, std::vector<LenChange> l = {}) : bank (b), changes (std::move (c)), lens (std::move (l)) {}
    bool perform() override
    {
        for (auto& c : changes) bank.setRaw (c.index, c.after);
        for (auto& l : lens) bank.setLength (l.p, l.s, l.t, l.after);
        return true;
    }
    bool undo() override
    {
        for (auto& c : changes) bank.setRaw (c.index, c.before);
        for (auto& l : lens) bank.setLength (l.p, l.s, l.t, l.before);
        return true;
    }
    int getSizeInUnits() override { return (int) (changes.size() + lens.size()) * 12 + 16; }
private:
    Bank& bank;
    std::vector<Change> changes;
    std::vector<LenChange> lens;
};
} // namespace

double SeventyProcessor::trackSwing (int t) const
{
    const float own = tp (t, "swing");
    return ((own < 49.5f ? p ("swing") : own) - 50.0f) / 50.0f;
}

juce::String SeventyProcessor::trackName (int t) { return trackNames[juce::jlimit (0, numTracks - 1, t)]; }

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SeventyProcessor::makeLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto f01 = [&] (const String& id, const String& name, float def)
    {
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f), def));
    };
    auto u = [] (const char* s) { return String::fromUTF8 (s); };

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "kit", 1 }, "Kit", kitNames(), 0));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "swing", 1 }, "Swing", NormalisableRange<float> (50.0f, 75.0f, 0.1f), 54.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tempo", 1 }, "Tempo (sin DAW)", NormalisableRange<float> (60.0f, 200.0f, 0.1f), 100.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "autofill", 1 }, "Fill automatico",
                                                        StringArray { "NO", "CADA 4", "CADA 8", "CADA 16" }, 0));

    const float defTowel[numTracks]  = { 0.35f, 0.3f, 0.2f, 0.15f, 0.1f, 0.35f, 0.2f, 0.1f };
    const float defPan[numTracks]    = { 0.0f, 0.03f, 0.05f, 0.3f, 0.3f, -0.2f, -0.4f, 0.45f };
    for (int t = 0; t < numTracks; ++t)
    {
        const String n = trackName (t) + " ";
        f01 (pid (t, "tone"), n + "Tono", 0.5f);
        f01 (pid (t, "attack"), n + "Ataque", 0.5f);
        f01 (pid (t, "decay"), n + "Decay", 0.5f);
        f01 (pid (t, "towel"), n + "Toalla", defTowel[t]);
        f01 (pid (t, "damage"), n + u ("Dañar"), 0.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "vol"), 1 }, n + "Volumen",
                                                           NormalisableRange<float> (-48.0f, 6.0f, 0.1f, 2.0f), 0.0f));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "pan"), 1 }, n + "Pan",
                                                           NormalisableRange<float> (-1.0f, 1.0f), defPan[t]));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid (t, "colour"), 1 }, n + "Color", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid (t, "mute"), 1 }, n + "Mute", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid (t, "solo"), 1 }, n + "Solo", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid (t, "smode"), 1 }, n + "Fuente",
                                                            StringArray { "SINTE", "SAMPLE", "LOS DOS" }, 0));
        f01 (pid (t, "sstart"), n + "Inicio", 0.0f);
        f01 (pid (t, "send"), n + "Fin", 1.0f);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid (t, "srev"), 1 }, n + "Invertir", false));
        // own swing: all the way down = follows the global SWING
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid (t, "swing"), 1 }, n + "Swing",
                                                           NormalisableRange<float> (49.0f, 75.0f, 0.1f), 49.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                                                           { return v < 49.5f ? String ("GLOBAL") : String (roundToInt (v)) + " %"; })));
    }
    // effects: one full chain for every sound (prefix "t<n>_") and one for the whole mix (MASTER, no prefix)
    struct FxDefaults { float drive, bright, wow, noise, amount, pump, mix, time, rep, wear, dmix, size, rmix, lc, hc; };
    auto addFx = [&] (const String& pre, const String& n, const FxDefaults& d)
    {
        f01 (pre + "tape_drive", n + u ("Cinta Saturación"), d.drive);
        f01 (pre + "tape_bright", n + "Cinta Brillo", d.bright);
        f01 (pre + "tape_wow", n + "Cinta Wow", d.wow);
        f01 (pre + "tape_noise", n + "Cinta Ruido", d.noise);
        f01 (pre + "comp_amount", n + "Compresor Cantidad", d.amount);
        f01 (pre + "comp_pump", n + "Compresor Bombeo", d.pump);
        f01 (pre + "comp_mix", n + "Compresor Mezcla", d.mix);
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { pre + "comp_crush", 1 }, n + "Compresor Aplastar", false));
        f01 (pre + "dly_time", n + "Delay Tiempo", d.time);
        f01 (pre + "dly_rep", n + "Delay Repeticiones", d.rep);
        f01 (pre + "dly_wear", n + "Delay Desgaste", d.wear);
        f01 (pre + "dly_mix", n + "Delay Mezcla", d.dmix);
        f01 (pre + "room_size", n + u ("Cuarto Tamaño"), d.size);
        f01 (pre + "room_mix", n + "Cuarto Mezcla", d.rmix);
        f01 (pre + "room_lc", n + "Cuarto Low Cut", d.lc);
        f01 (pre + "room_hc", n + "Cuarto High Cut", d.hc);
    };
    for (int t = 0; t < numTracks; ++t)
    // everything starts OFF (LEO): the drums come out clean and you turn on what you want
    // (CINTA: saturation / wow / noise at 0 and brightness open; compressor at 0; echo and room at 0)
    for (int t = 0; t < numTracks; ++t)
        addFx (pid (t, ""), trackName (t) + " ", { 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.25f, 0.4f, 0.5f, 0.0f, 0.25f, 0.0f, 0.25f, 0.6f });
    addFx ("", "Master ", { 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.25f, 0.4f, 0.5f, 0.0f, 0.25f, 0.0f, 0.25f, 0.6f });
    return layout;
}

SeventyProcessor::SeventyProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("LACH Seventy sonidos"),
      apvts (*this, &undoManager, "SEVENTY", makeLayout())
{
    for (int i = 0; i <= masterStrip; ++i) { vuTape[(size_t) i] = -90.0f; grComp[(size_t) i] = 0.0f; vuDelay[(size_t) i] = -90.0f; }
    bank.loadFactory();
    for (int t = 0; t < numTracks; ++t) { trackStep[(size_t) t] = -1; trackFlash[(size_t) t] = 0.0f; hitCount[(size_t) t] = 0; }
}

SeventyProcessor::~SeventyProcessor() { stopThread (2000); }

bool SeventyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

//==============================================================================
SoundSettings SeventyProcessor::soundSettings (int t) const
{
    SoundSettings s;
    s.kit = (int) p ("kit");
    s.tone = tp (t, "tone");
    s.attack = tp (t, "attack");
    s.decay = tp (t, "decay");
    s.towel = tp (t, "towel");
    return s;
}

SampleSettings SeventyProcessor::sampleSettings (int t) const
{
    SampleSettings s;
    s.mode = (int) tp (t, "smode");
    s.start = tp (t, "sstart");
    s.end = juce::jmax (s.start + 0.001f, tp (t, "send"));
    s.reverse = tp (t, "srev") > 0.5f;
    return s;
}

bool SeventyProcessor::renderDirty (bool all)
{
    const double rate = renderRate.load();
    if (rate <= 0.0) return false;
    bool did = false;
    const juce::uint32 now = juce::Time::getMillisecondCounter();
    for (int t = 0; t < numTracks; ++t)
    {
        const auto base = soundSettings (t);
        const auto smp = sampleSettings (t);
        for (int v = 0; v < voicesForTrack (t); ++v)
            for (int c = 0; c < 2; ++c)
            {
                if (threadShouldExit() && ! all) return did;
                auto set = base;
                set.colour = c == 1;
                auto& r = sounds[t][v][c];
                const juce::ScopedLock sl (renderLock);
                if (! all && r.valid && r.set == set && sameSample (r.smp, smp) && r.sampleVersion == sampleVersion[t]) continue;
                auto data = std::make_shared<const std::vector<float>> (renderTrack (t, v, set, smp, &samples[t], rate));
                if (r.keep) graveyard.push_back ({ now, r.keep });
                r.keep = data;
                r.ptr.store (data.get());
                r.set = set; r.smp = smp; r.sampleVersion = sampleVersion[t]; r.valid = true;
                did = true;
            }
    }
    const juce::ScopedLock sl (renderLock);
    graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(),
                                     [now] (auto& g) { return now - g.first > 6000; }), graveyard.end());
    return did;
}

void SeventyProcessor::run()
{
    while (! threadShouldExit())
    {
        renderDirty (false);
        wait (25);
    }
}

void SeventyProcessor::renderAllNow() { renderDirty (true); }

void SeventyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    stopThread (2000);
    sr = sampleRate;
    blockSize = juce::jmax (16, samplesPerBlock);
    const bool rateChanged = renderRate.load() != sampleRate;
    renderRate = sampleRate;
    for (auto& v : voices) v.buf = nullptr;
    if (rateChanged) renderDirty (true);   // all sounds at the new rate before playing
    trackBuf.setSize (numTracks, blockSize);
    stripBuf.setSize (2, blockSize);
    roomIn.setSize (2, blockSize);
    keyBuf.setSize (1, blockSize);
    for (int t = 0; t < numTracks; ++t)
    {
        auto& f = tfx[(size_t) t];
        for (auto* s : { &f.gl, &f.gr, &f.dmg }) s->reset (sr, 0.02);
    }
    for (auto& st : strips)
    {
        st.tape.prepare (sr, blockSize);
        st.comp.prepare (sr);
        st.delay.prepare (sr);
        st.room.prepare (sr, blockSize);
        st.idle = true;
    }
    seqStarted = false;
    lastP1 = -1.0;
    startThread (juce::Thread::Priority::low);
}

void SeventyProcessor::releaseResources() { stopThread (2000); }

//==============================================================================
void SeventyProcessor::trigger (int track, int voice, bool colour, float gain, int offset)
{
    if (track < 0 || track >= numTracks) return;
    voice = juce::jlimit (0, voicesForTrack (track) - 1, voice);
    const auto* buf = sounds[track][voice][colour ? 1 : 0].ptr.load();
    if (buf == nullptr || buf->empty()) return;
    // closed hat chokes the open one (like a real hi-hat)
    if (track == hat)
        for (auto& v : voices)
            if (v.buf != nullptr && v.track == openHat && v.delay <= offset) v.choking = true;
    // free voice, or steal the oldest
    Voice* slot = nullptr;
    for (auto& v : voices) if (v.buf == nullptr) { slot = &v; break; }
    if (slot == nullptr)
    {
        int best = -1;
        for (int i = 0; i < (int) voices.size(); ++i)
            if (best < 0 || voices[(size_t) i].pos > voices[(size_t) best].pos) best = i;
        slot = &voices[(size_t) best];
    }
    slot->buf = buf; slot->pos = 0; slot->delay = juce::jmax (0, offset); slot->track = track;
    slot->gain = gain; slot->choke = 1.0f; slot->choking = false;
    hitCount[(size_t) track].fetch_add (1);
    trackFlash[(size_t) track] = gain;
}

void SeventyProcessor::audition (int track, int voice, float velocity, bool colour)
{
    int s1, n1, s2, n2;
    auditionFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) { auditionData[(size_t) s1] = { (float) track, (float) voice, velocity, colour ? 1.0f : 0.0f }; auditionFifo.finishedWrite (1); }
}

//==============================================================================
int SeventyProcessor::getEditPattern() const { return editPattern.load(); }
int SeventyProcessor::getEditSlot() const { return editSlot.load(); }

void SeventyProcessor::setEditPattern (int pt)
{
    pt = juce::jlimit (0, numPatterns - 1, pt);
    editPattern = pt;
    if (running.load()) queuedPattern = pt;      // switches at the end of the pattern
    else { playPattern = pt; queuedPattern = -1; }
    { const juce::ScopedLock sl (chainLock); chain.clear(); chainPos = 0; }
}

void SeventyProcessor::setEditSlot (int s)
{
    editSlot = juce::jlimit (0, numSlots - 1, s);
}

void SeventyProcessor::addToChain (int pt)
{
    const juce::ScopedLock sl (chainLock);
    if (chain.isEmpty()) chain.add (editPattern.load());
    if (chain.size() < 32) chain.add (juce::jlimit (0, numPatterns - 1, pt));
}

void SeventyProcessor::clearChain() { const juce::ScopedLock sl (chainLock); chain.clear(); chainPos = 0; }
juce::Array<int> SeventyProcessor::getChain() const { const juce::ScopedLock sl (chainLock); return chain; }

void SeventyProcessor::setStep (int pt, int slot, int track, int step, const Step& s, bool newTransaction)
{
    const int i = Bank::index (pt, slot, track, step);
    const uint32_t before = bank.raw (i), after = s.pack();
    if (before == after) return;
    if (newTransaction) undoManager.beginNewTransaction();
    undoManager.perform (new BankAction (bank, { { i, before, after } }));
}

void SeventyProcessor::setSteps (const std::vector<std::pair<int, uint32_t>>& ch)
{
    std::vector<BankAction::Change> c;
    for (auto& x : ch) if (bank.raw (x.first) != x.second) c.push_back ({ x.first, bank.raw (x.first), x.second });
    if (c.empty()) return;
    undoManager.beginNewTransaction();
    undoManager.perform (new BankAction (bank, std::move (c)));
}

void SeventyProcessor::setLength (int pt, int slot, int track, int len)
{
    const int before = bank.length (pt, slot, track);
    if (before == len) return;
    undoManager.beginNewTransaction();
    undoManager.perform (new BankAction (bank, {}, { { pt, slot, track, before, juce::jlimit (1, maxSteps, len) } }));
}

void SeventyProcessor::copySlot (int fp, int fs, int tpn, int ts)
{
    std::vector<BankAction::Change> c;
    std::vector<BankAction::LenChange> l;
    for (int t = 0; t < numTracks; ++t)
    {
        for (int s = 0; s < maxSteps; ++s)
        {
            const int a = Bank::index (fp, fs, t, s), b = Bank::index (tpn, ts, t, s);
            if (bank.raw (a) != bank.raw (b)) c.push_back ({ b, bank.raw (b), bank.raw (a) });
        }
        if (bank.length (fp, fs, t) != bank.length (tpn, ts, t))
            l.push_back ({ tpn, ts, t, bank.length (tpn, ts, t), bank.length (fp, fs, t) });
    }
    if (c.empty() && l.empty()) return;
    undoManager.beginNewTransaction();
    undoManager.perform (new BankAction (bank, std::move (c), std::move (l)));
}

void SeventyProcessor::clearSlot (int pt, int slot)
{
    std::vector<std::pair<int, uint32_t>> ch;
    for (int t = 0; t < numTracks; ++t)
        for (int s = 0; s < maxSteps; ++s) ch.push_back ({ Bank::index (pt, slot, t, s), 0u });
    setSteps (ch);
}

//==============================================================================
bool SeventyProcessor::loadSample (int track, const juce::File& file)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0) return false;
    const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
    juce::AudioBuffer<float> b ((int) juce::jmax (1u, reader->numChannels), len);
    reader->read (&b, 0, len, 0, true, true);
    UserSample us;
    us.name = file.getFileName();
    us.rate = reader->sampleRate;
    us.data.resize ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float s = 0.0f;
        for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i);
        us.data[(size_t) i] = s / (float) b.getNumChannels();
    }
    {
        const juce::ScopedLock sl (renderLock);
        samples[track] = std::move (us);
        ++sampleVersion[track];
    }
    undoManager.beginNewTransaction();
    auto set = [&] (const char* id, float v) { if (auto* pr = apvts.getParameter (pid (track, id))) pr->setValueNotifyingHost (pr->convertTo0to1 (v)); };
    set ("smode", 1.0f); set ("sstart", 0.0f); set ("send", 1.0f); set ("srev", 0.0f);
    return true;
}

void SeventyProcessor::clearSample (int track)
{
    {
        const juce::ScopedLock sl (renderLock);
        samples[track] = UserSample {};
        ++sampleVersion[track];
    }
    if (auto* pr = apvts.getParameter (pid (track, "smode"))) pr->setValueNotifyingHost (0.0f);
}

juce::String SeventyProcessor::getSampleName (int track) const
{
    const juce::ScopedLock sl (renderLock);
    return samples[track].name;
}

double SeventyProcessor::getSampleSeconds (int track) const
{
    const juce::ScopedLock sl (renderLock);
    return samples[track].empty() ? 0.0 : (double) samples[track].data.size() / samples[track].rate;
}

std::vector<float> SeventyProcessor::getSampleOverview (int track, int points) const
{
    const juce::ScopedLock sl (renderLock);
    std::vector<float> out ((size_t) juce::jmax (1, points), 0.0f);
    const auto& d = samples[track].data;
    if (d.empty()) return out;
    float mx = 1e-6f;
    for (int i = 0; i < points; ++i)
    {
        const size_t a = d.size() * (size_t) i / (size_t) points, b = juce::jmax (a + 1, d.size() * (size_t) (i + 1) / (size_t) points);
        float pk = 0.0f;
        for (size_t k = a; k < b && k < d.size(); ++k) pk = juce::jmax (pk, std::abs (d[k]));
        out[(size_t) i] = pk; mx = juce::jmax (mx, pk);
    }
    for (auto& x : out) x /= mx;
    return out;
}

juce::File SeventyProcessor::writePatternMidi() const
{
    const int pt = editPattern.load(), slot = editSlot.load();
    juce::MidiMessageSequence seq;
    const int tpq = 960, t16 = tpq / 4;
    const int len = bank.masterLength (pt, slot);
    for (int t = 0; t < numTracks; ++t)
    {
        const float sw = (float) trackSwing (t);
        const int tl = bank.length (pt, slot, t);
        for (int i = 0; i < len; ++i)
        {
            const auto s = bank.get (pt, slot, t, i % tl);
            if (! s.on()) continue;
            const double base = i * t16 + ((i & 1) ? sw * t16 : 0.0) + s.nudge * (tpq / 500.0);   // ~120 bpm ms -> ticks
            for (int r = 0; r < s.ratchet; ++r)
            {
                const double at = juce::jmax (0.0, base + r * (double) t16 / s.ratchet);
                const int note = gmNote[t][juce::jlimit (0, numVoices - 1, s.voice)];
                seq.addEvent (juce::MidiMessage::noteOn (10, note, (juce::uint8) juce::jlimit (1, 127, s.vel)), at);
                seq.addEvent (juce::MidiMessage::noteOff (10, note), at + t16 * 0.5);
            }
        }
    }
    seq.updateMatchedPairs();
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (tpq);
    mf.addTrack (seq);
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory)
                 .getChildFile ("LACH Seventy " + juce::String::charToString ((juce::juce_wchar) ('A' + pt))
                                + (slot == fillSlot ? " FILL" : " VAR " + juce::String (slot + 1)) + ".mid");
    f.deleteFile();
    juce::FileOutputStream os (f);
    if (os.openedOk()) mf.writeTo (os);
    return f;
}

//==============================================================================
void SeventyProcessor::resync (int64_t step)
{
    cur = Cycle {};
    cur.pattern = playPattern.load();
    cur.slot = editSlot.load();
    cur.len = bank.masterLength (cur.pattern, cur.slot);
    const int64_t s = juce::jmax<int64_t> (0, step);
    cur.start = s - (s % cur.len);
    cur.count = s / cur.len;
    cur.patternStart = 0;
    prev = cur;
    prev.start = cur.start - cur.len;
    seqStarted = true;
}

void SeventyProcessor::advanceCycle()
{
    prev = cur;
    Cycle n;
    n.start = cur.start + cur.len;
    n.count = cur.count + 1;
    n.pattern = cur.pattern;
    n.patternStart = cur.patternStart;
    const int q = queuedPattern.exchange (-1);
    if (q >= 0) n.pattern = q;
    else
    {
        const juce::ScopedLock sl (chainLock);
        if (chain.size() > 1)
        {
            chainPos = (chainPos + 1) % chain.size();
            n.pattern = chain[chainPos];
        }
    }
    if (n.pattern != cur.pattern) n.patternStart = n.start;
    const int af = (int) p ("autofill");
    const int every = af == 1 ? 4 : af == 2 ? 8 : af == 3 ? 16 : 0;
    if (fillRequested.exchange (false)) n.slot = fillSlot;
    else if (every > 0 && (n.count % every) == every - 1) n.slot = fillSlot;
    else n.slot = editSlot.load() == fillSlot ? 0 : editSlot.load();
    n.len = bank.masterLength (n.pattern, n.slot);
    cur = n;
    playPattern = cur.pattern;
    playSlot = cur.slot;
    if (cur.pattern != editPattern.load() && q >= 0) editPattern = cur.pattern;
}

void SeventyProcessor::scheduleBlock (double p0, double p1, int numSamples, double samplesPer16)
{
    if (! seqStarted || p0 < lastP1 - 0.01 || p0 > lastP1 + 1.0)
        resync ((int64_t) std::floor (p0));
    lastP1 = p1;

    double swingOf[numTracks];                                    // fraction of a 16th, per track
    for (int t = 0; t < numTracks; ++t) swingOf[t] = trackSwing (t);
    const double msTo16 = 1.0 / (1000.0 * 60.0 / bpm.load() / 4.0);
    bool anySolo = false;
    for (int t = 0; t < numTracks; ++t) anySolo |= tp (t, "solo") > 0.5f;

    const int64_t g0 = (int64_t) std::floor (p0) - 2, g1 = (int64_t) std::floor (p1) + 2;
    for (int64_t g = g0; g <= g1; ++g)
    {
        if (g < 0) continue;
        while (g >= cur.start + cur.len) advanceCycle();
        const Cycle& c = g >= cur.start ? cur : prev;
        if (g < c.start) continue;
        for (int t = 0; t < numTracks; ++t)
        {
            const int tl = bank.length (c.pattern, c.slot, t);
            const int64_t rel = g - (c.slot == fillSlot ? c.start : c.patternStart);
            const int si = (int) (((rel % tl) + tl) % tl);
            const auto s = bank.get (c.pattern, c.slot, t, si);
            const double base = (double) g + ((g & 1) ? swingOf[t] : 0.0) + s.nudge * msTo16;
            if (base >= p0 - 1e-9 && base < p1) trackStep[(size_t) t] = si;
            if (! s.on()) continue;
            if (tp (t, "mute") > 0.5f || (anySolo && tp (t, "solo") < 0.5f)) continue;
            // condition: which time round this track's loop is (1:2 = first of every two...)
            const int64_t iter = juce::jmax<int64_t> (0, rel) / tl;
            const bool isFill = c.slot == fillSlot;
            bool play = true;
            switch (s.cond)
            {
                case 1: play = iter % 2 == 0; break;
                case 2: play = iter % 2 == 1; break;
                case 3: play = iter % 3 == 0; break;
                case 4: play = iter % 3 == 1; break;
                case 5: play = iter % 3 == 2; break;
                case 6: play = iter % 4 == 0; break;
                case 7: play = iter % 4 == 1; break;
                case 8: play = iter % 4 == 2; break;
                case 9: play = iter % 4 == 3; break;
                case 10: play = isFill; break;
                case 11: play = ! isFill; break;
                default: break;
            }
            if (play && s.prob < 100)
                play = (int) (hash32 ((uint32_t) g * 2654435761u ^ (uint32_t) (t * 977) ^ seed) % 100) < s.prob;
            if (! play) continue;

            const bool colour = (tp (t, "colour") > 0.5f) != s.colour;
            const float gain = std::pow ((float) s.vel / 127.0f, 1.4f);
            auto fire = [&] (double at, float gn)
            {
                if (at >= p0 && at < p1)
                    trigger (t, s.voice, colour, gn, (int) std::floor ((at - p0) * samplesPer16));
            };
            for (int r = 0; r < s.ratchet; ++r)
                fire (base + (double) r / s.ratchet, gain * (s.ratchet > 1 ? 0.55f + 0.45f * (float) (r + 1) / (float) s.ratchet : 1.0f));
            if (s.flam) fire (base - 0.022 / (60.0 / bpm.load() / 4.0), gain * 0.5f);
        }
    }
    juce::ignoreUnused (numSamples);
}

void SeventyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (n > trackBuf.getNumSamples())
    {
        // the host gave a bigger block than promised: grow (rare)
        trackBuf.setSize (numTracks, n, false, false, true);
        stripBuf.setSize (2, n, false, false, true);
        roomIn.setSize (2, n, false, false, true);
        keyBuf.setSize (1, n, false, false, true);
        for (auto& st : strips) st.tape.prepare (sr, n);
    }

    // ---- transport ----
    bool hostPlay = false;
    double hostPpq = 0.0, hostBpm = 0.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) hostBpm = *b;
            hostPlay = pos->getIsPlaying();
            if (auto q = pos->getPpqPosition()) hostPpq = *q;
        }
    hostPlaying = hostPlay;
    bpm = hostBpm > 0.0 ? hostBpm : (double) p ("tempo");
    const double samplesPer16 = sr * 60.0 / bpm.load() / 4.0;
    double ppq = 0.0;
    bool run = false;
    if (hostPlay) { ppq = hostPpq; run = true; internalPpq = hostPpq; }
    else if (internalPlay.load()) { ppq = internalPpq; run = true; internalPpq += n / samplesPer16 / 4.0; }
    else internalPpq = 0.0;

    if (run && ! running.load()) seqStarted = false;
    running = run;
    if (run)
    {
        const double p0 = ppq * 4.0, p1 = p0 + n / samplesPer16;
        scheduleBlock (p0, p1, n, samplesPer16);
    }
    else
    {
        for (auto& s : trackStep) s = -1;
        playPattern = editPattern.load();
        playSlot = editSlot.load();
        queuedPattern = -1;
    }

    // ---- MIDI in: GM drum notes play the kit ----
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (! msg.isNoteOn()) continue;
        const int note = msg.getNoteNumber();
        for (int t = 0; t < numTracks; ++t)
            for (int v = 0; v < voicesForTrack (t); ++v)
                if (gmNote[t][v] == note || (t == kick && note == 35) || (t == snare && note == 40) || (t == hat && note == 44)
                    || (t == toms && ((v == 0 && note == 48) || (v == 1 && note == 45) || (v == 2 && note == 41))))
                {
                    trigger (t, v, tp (t, "colour") > 0.5f, std::pow (msg.getFloatVelocity(), 1.4f), m.samplePosition);
                    t = numTracks; break;
                }
    }
    midi.clear();

    // ---- auditions from the interface ----
    {
        int s1, n1, s2, n2;
        auditionFifo.prepareToRead (auditionFifo.getNumReady(), s1, n1, s2, n2);
        auto go = [&] (int start, int count)
        {
            for (int i = 0; i < count; ++i)
            {
                auto& a = auditionData[(size_t) (start + i)];
                trigger ((int) a[0], (int) a[1], (a[3] > 0.5f) != (tp ((int) a[0], "colour") > 0.5f), a[2], 0);
            }
        };
        go (s1, n1); go (s2, n2);
        auditionFifo.finishedRead (n1 + n2);
    }

    // ---- voices into their track buffers ----
    trackBuf.clear (0, n);
    for (auto& v : voices)
    {
        if (v.buf == nullptr) continue;
        auto* out = trackBuf.getWritePointer (v.track);
        const auto& b = *v.buf;
        const int len = (int) b.size();
        for (int i = v.delay; i < n; ++i)
        {
            if (v.pos >= len || v.choke < 0.0005f) { v.buf = nullptr; break; }
            if (v.choking) v.choke *= 0.995f;
            out[i] += b[(size_t) v.pos++] * v.gain * v.choke;
        }
        v.delay = juce::jmax (0, v.delay - n);
    }

    // ---- every sound: dañar, then its own chain (tape delay, room, compressor 70s, tape), then volume and pan ----
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    // the key for BOMBEO: the kick as it comes out of the drum, at its volume
    {
        auto* key = keyBuf.getWritePointer (0);
        const float kv = juce::Decibels::decibelsToGain (tp (kick, "vol"), -47.9f);
        const auto* kx = trackBuf.getReadPointer (kick);
        for (int i = 0; i < n; ++i) key[i] = kx[i] * kv;
    }
    auto* sl = stripBuf.getWritePointer (0);
    auto* sr2 = stripBuf.getWritePointer (1);
    for (int t = 0; t < numTracks; ++t)
    {
        auto& f = tfx[(size_t) t];
        auto* x = trackBuf.getWritePointer (t);
        const float vol = juce::Decibels::decibelsToGain (tp (t, "vol"), -47.9f);
        const float pan = tp (t, "pan");
        // headroom: with every effect off the kit sums dry, so each sound sits about 8 dB down
        // (kick + snare + hats together stay under 0 dBFS; the meters still show a healthy level)
        constexpr float headroom = 0.4f;
        f.gl.setTargetValue (vol * std::cos ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * 1.414f * headroom);
        f.gr.setTargetValue (vol * std::sin ((pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f) * 1.414f * headroom);
        f.dmg.setTargetValue (tp (t, "damage"));
        for (int i = 0; i < n; ++i)
        {
            float y = x[i];
            const float dm = f.dmg.getNextValue();
            if (dm > 0.002f)
            {
                // fewer bits and a lower sample rate, then a bit of grit
                f.holdPhase += 1.0f / (1.0f + dm * 11.0f);
                if (f.holdPhase >= 1.0f) { f.holdPhase -= 1.0f; f.holdVal = y; }
                const float q = std::pow (2.0f, 15.0f - dm * 11.5f);
                y = std::round (f.holdVal * q) / q;
                y = std::tanh (y * (1.0f + dm * 3.0f)) / (1.0f + dm);
            }
            x[i] = y;
        }
        juce::FloatVectorOperations::copy (sl, x, n);
        juce::FloatVectorOperations::copy (sr2, x, n);
        processStrip (t, sl, sr2, x, n);
        for (int i = 0; i < n; ++i)
        {
            L[i] += sl[i] * f.gl.getNextValue();
            R[i] += sr2[i] * f.gr.getNextValue();
        }
    }

    // ---- MASTER: the same chain on the whole mix ----
    {
        auto* mono = trackBuf.getWritePointer (0);   // free now: reuse it for the mono sum
        for (int i = 0; i < n; ++i) mono[i] = 0.5f * (L[i] + R[i]);
        processStrip (masterStrip, L, R, mono, n);
    }

    // ---- meters ----
    for (int c = 0; c < 2; ++c)
    {
        const float pk = buffer.getMagnitude (c, 0, n);
        if (pk > 1.0f) clipped = true;
        const float old = outLevel[c].load();
        outLevel[c] = pk > old ? pk : old * 0.92f;
    }
    for (int i = 0; i <= masterStrip; ++i)
    {
        auto& st = strips[(size_t) i];
        vuTape[(size_t) i] = st.idle ? -90.0f : st.tape.vuDb();
        grComp[(size_t) i] = st.idle ? 0.0f : st.comp.grDb();
        vuDelay[(size_t) i] = st.idle ? -90.0f : st.delay.vuDb();
    }
    for (auto& fl : trackFlash) fl = fl.load() * 0.85f;
}

//==============================================================================
void SeventyProcessor::processStrip (int strip, float* l, float* r, const float* monoIn, int n)
{
    auto& st = strips[(size_t) strip];
    const juce::String pre = fxPrefix (strip);
    auto q = [&] (const char* what) { return p (pre + what); };

    // a sound that is silent and has nothing left ringing costs nothing
    const float inPeak = juce::FloatVectorOperations::findMaximum (monoIn, n) - juce::FloatVectorOperations::findMinimum (monoIn, n);
    const bool silentIn = inPeak < 1.0e-6f;
    if (silentIn && st.idle && q ("tape_noise") < 0.0005f)
    {
        juce::FloatVectorOperations::clear (l, n);
        juce::FloatVectorOperations::clear (r, n);
        return;
    }

    // tape delay: the echoes of this sound
    st.delay.process (monoIn, l, r, n, bpm.load(), q ("dly_time"), q ("dly_rep"), q ("dly_wear"), q ("dly_mix"));
    // room: what comes out so far goes into the room
    auto* il = roomIn.getWritePointer (0);
    auto* ir = roomIn.getWritePointer (1);
    juce::FloatVectorOperations::copy (il, l, n);
    juce::FloatVectorOperations::copy (ir, r, n);
    st.room.process (il, ir, l, r, n, q ("room_size"), q ("room_mix"), q ("room_lc"), q ("room_hc"));
    // compressor 70s (BOMBEO listens to the kick), then the tape
    st.comp.process (l, r, keyBuf.getReadPointer (0), n, q ("comp_amount"), q ("comp_pump"), q ("comp_mix"), q ("comp_crush") > 0.5f);
    st.tape.process (l, r, n, q ("tape_drive"), q ("tape_bright"), q ("tape_wow"), q ("tape_noise"));

    const float outPeak = juce::jmax (juce::FloatVectorOperations::findMaximum (l, n), -juce::FloatVectorOperations::findMinimum (l, n),
                                      juce::FloatVectorOperations::findMaximum (r, n), -juce::FloatVectorOperations::findMinimum (r, n));
    st.idle = silentIn && outPeak < 2.0e-6f;
}

//==============================================================================
void SeventyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("pattern", editPattern.load(), nullptr);
    state.setProperty ("slot", editSlot.load(), nullptr);
    state.removeChild (state.getChildWithName ("BANK"), nullptr);
    juce::ValueTree b ("BANK");
    b.setProperty ("data", bank.toMemory().toBase64Encoding(), nullptr);
    state.addChild (b, -1, nullptr);
    for (int t = 0; t < numTracks; ++t)
    {
        state.removeChild (state.getChildWithName ("SAMPLE" + juce::String (t)), nullptr);
        const juce::ScopedLock sl (renderLock);
        if (samples[t].empty()) continue;
        juce::ValueTree s ("SAMPLE" + juce::String (t));
        s.setProperty ("name", samples[t].name, nullptr);
        s.setProperty ("rate", samples[t].rate, nullptr);
        juce::MemoryOutputStream os;
        for (auto x : samples[t].data) os.writeShort ((short) juce::jlimit (-32767, 32767, (int) std::lround (x * 32767.0f)));
        s.setProperty ("data", os.getMemoryBlock().toBase64Encoding(), nullptr);
        state.addChild (s, -1, nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void SeventyProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;
    auto b = state.getChildWithName ("BANK");
    if (b.isValid())
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (b["data"].toString())) bank.fromMemory (mb);
    }
    for (int t = 0; t < numTracks; ++t)
    {
        auto s = state.getChildWithName ("SAMPLE" + juce::String (t));
        UserSample us;
        if (s.isValid())
        {
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (s["data"].toString()))
            {
                us.name = s["name"].toString();
                us.rate = (double) s["rate"];
                juce::MemoryInputStream is (mb, false);
                us.data.resize (mb.getSize() / 2);
                for (auto& x : us.data) x = (float) is.readShort() / 32767.0f;
            }
        }
        const juce::ScopedLock sl (renderLock);
        samples[t] = std::move (us);
        ++sampleVersion[t];
    }
    editPattern = juce::jlimit (0, numPatterns - 1, (int) state.getProperty ("pattern", 0));
    editSlot = juce::jlimit (0, numSlots - 1, (int) state.getProperty ("slot", 0));
    playPattern = editPattern.load();
    for (auto name : { "BANK", "SAMPLE0", "SAMPLE1", "SAMPLE2", "SAMPLE3", "SAMPLE4", "SAMPLE5", "SAMPLE6", "SAMPLE7" })
        state.removeChild (state.getChildWithName (name), nullptr);
    apvts.replaceState (state);
    undoManager.clearUndoHistory();
}

juce::AudioProcessorEditor* SeventyProcessor::createEditor() { return new SeventyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SeventyProcessor(); }
