#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    using APF = juce::AudioParameterFloat;
    using APB = juce::AudioParameterBool;

    juce::String pct (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }
    juce::String dbText (float v, int) { return (v > 0.05f ? "+" : "") + juce::String (v, 1) + " dB"; }
    juce::String hzText (float v, int) { return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }

    std::unique_ptr<APF> hertz (const juce::String& id, const juce::String& name, float lo, float hi, float def, const juce::String& offText, bool offAtTop)
    {
        juce::NormalisableRange<float> range (lo, hi, 1.0f);
        range.setSkewForCentre (std::sqrt (lo * hi));
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, range, def,
                                      juce::AudioParameterFloatAttributes().withLabel ("Hz")
                                          .withStringFromValueFunction ([offText, offAtTop, lo, hi] (float v, int n)
                                          {
                                              if ((offAtTop && v >= hi - 50.0f) || (! offAtTop && v <= lo + 0.5f)) return offText;
                                              return hzText (v, n);
                                          }));
    }

    std::unique_ptr<APF> percent (const juce::String& id, const juce::String& name, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (pct).withLabel ("%"));
    }

    std::unique_ptr<APF> decibels (const juce::String& id, const juce::String& name, float lo, float hi, float def)
    {
        return std::make_unique<APF> (juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.1f), def,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withLabel ("dB"));
    }

    /** LEO's factory presets: name, then every knob (missing ones keep their defaults). */
    struct Factory { const char* name; std::initializer_list<std::pair<const char*, float>> values; };
    const Factory factory[] = {
        { "LEO", {} },
        { "LEO Limpio",        { { "comp", 0 }, { "cinta", 0 }, { "cuarto", 0 } } },
        { "Funk Strat",        { { "comp", 85 }, { "attack", 25 }, { "release", 35 }, { "filo", 60 }, { "brillo", 62 }, { "cinta", 15 }, { "cuarto", 10 } } },
        { "Rítmica Crunch",    { { "cuerpo", 70 }, { "medios", 40 }, { "filo", 65 }, { "comp", 35 }, { "cinta", 35 }, { "cuarto", 12 } } },
        { "Solo Cálido",       { { "brillo", 35 }, { "filo", 70 }, { "comp", 45 }, { "release", 60 }, { "cinta", 55 }, { "cuarto", 25 }, { "distancia", 45 } } },
        { "Acústica Brillante",{ { "cuerpo", 65 }, { "medios", 35 }, { "brillo", 70 }, { "comp", 30 }, { "cinta", 10 }, { "cuarto", 20 }, { "roomType", 1 } } },
        { "Cinta Soñadora",    { { "cinta", 85 }, { "wow", 75 }, { "brillo", 40 }, { "comp", 40 }, { "cuarto", 30 }, { "cola", 70 } } },
        { "Cuarto de Piedra",  { { "cuarto", 40 }, { "distancia", 60 }, { "roomType", 3 }, { "comp", 25 } } },
        { "Cabina Seca",       { { "cuarto", 25 }, { "roomType", 2 }, { "distancia", 20 }, { "comp", 40 } } },
    };
    constexpr int numFactory = (int) (sizeof (factory) / sizeof (factory[0]));
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout PolishProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<APB> (juce::ParameterID { "eqOn", 1 }, "EQ On", true));
    l.add (std::make_unique<APB> (juce::ParameterID { "compOn", 1 }, "Comp On", true));
    l.add (std::make_unique<APB> (juce::ParameterID { "tapeOn", 1 }, "Cinta On", true));
    l.add (std::make_unique<APB> (juce::ParameterID { "roomOn", 1 }, "Cuarto On", true));

    l.add (percent ("cuerpo", "Cuerpo", 50.0f));
    l.add (percent ("medios", "Medios", 50.0f));
    l.add (percent ("filo", "Filo", 50.0f));
    l.add (percent ("brillo", "Brillo", 50.0f));

    l.add (percent ("comp", "Comp", 60.0f));
    l.add (percent ("attack", "Ataque", 30.0f));
    l.add (percent ("release", "Release", 40.0f));
    l.add (decibels ("compLevel", "Nivel Comp", -12.0f, 12.0f, 0.0f));

    l.add (percent ("cinta", "Cinta", 25.0f));
    l.add (percent ("wow", "Wow", 20.0f));
    {
        juce::NormalisableRange<float> range (0.1f, 8.0f, 0.01f);
        range.setSkewForCentre (0.9f);
        l.add (std::make_unique<APF> (juce::ParameterID { "wowRate", 1 }, "Wow Velocidad", range, 0.9f,
                                      juce::AudioParameterFloatAttributes().withLabel ("Hz")
                                          .withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 1.0f ? 2 : 1) + " Hz"; })));
    }

    juce::StringArray rooms;
    for (int i = 0; i < tone::numRooms; ++i) rooms.add (tone::roomInfo (i).name);
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "roomType", 1 }, "Cuarto Tipo", rooms, 0));
    l.add (percent ("cuarto", "Cuarto", 15.0f));
    l.add (percent ("distancia", "Distancia", 30.0f));
    l.add (percent ("cola", "Cola", 50.0f));

    l.add (hertz ("lowCut", "Low Cut", 20.0f, 400.0f, 90.0f, "OFF", false));
    l.add (hertz ("highCut", "High Cut", 2000.0f, 20000.0f, 10000.0f, "OFF", true));
    l.add (decibels ("entrada", "Entrada", -12.0f, 12.0f, 0.0f));
    l.add (decibels ("salida", "Salida", -24.0f, 12.0f, 0.0f));
    l.add (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { "order", 1 }, "Orden", 0, 23, 0));
    return l;
}

PolishProcessor::PolishProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHGuitarPolish", createLayout())
{
    apvts.state.setProperty ("preset", "LEO", nullptr);
}

bool PolishProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    return ! (in == juce::AudioChannelSet::stereo() && out == juce::AudioChannelSet::mono());
}

void PolishProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    engine.setParams (readParams());
    work.setSize (2, juce::jmax (1, samplesPerBlock));
    setLatencySamples (0);
    vuState[0] = vuState[1] = 0.0f;
}

tone::Params PolishProcessor::readParams() const
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    tone::Params p;
    p.on[tone::modEq] = v ("eqOn") > 0.5f;
    p.on[tone::modComp] = v ("compOn") > 0.5f;
    p.on[tone::modTape] = v ("tapeOn") > 0.5f;
    p.on[tone::modRoom] = v ("roomOn") > 0.5f;
    p.cuerpo = v ("cuerpo") * 0.01f; p.medios = v ("medios") * 0.01f;
    p.filo = v ("filo") * 0.01f;     p.brillo = v ("brillo") * 0.01f;
    p.comp = v ("comp") * 0.01f;     p.attack = v ("attack") * 0.01f;
    p.release = v ("release") * 0.01f; p.compLevelDb = v ("compLevel");
    p.cinta = v ("cinta") * 0.01f;   p.wow = v ("wow") * 0.01f;
    p.wowHz = v ("wowRate");
    p.roomType = (int) v ("roomType");
    p.cuarto = v ("cuarto") * 0.01f; p.distancia = v ("distancia") * 0.01f; p.cola = v ("cola") * 0.01f;
    p.entradaDb = v ("entrada");     p.salidaDb = v ("salida");
    p.lowCutHz = v ("lowCut");       p.highCutHz = v ("highCut");
    p.order = (int) v ("order");
    return p;
}

void PolishProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels(), outCh = getTotalNumOutputChannels();
    if (n == 0 || outCh == 0) return;
    if (work.getNumSamples() < n) work.setSize (2, n, false, false, true);

    // Both engine channels always get audio: a mono guitar feeds both sides (the room makes it wide).
    work.copyFrom (0, 0, buffer, 0, 0, n);
    work.copyFrom (1, 0, buffer, (inCh > 1 ? 1 : 0), 0, n);

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            transportKnown = true;
            songPlaying = pos->getIsPlaying();
            if (auto t = pos->getTimeInSeconds()) songSeconds = *t;
        }

    engine.setParams (readParams());
    engine.process (work.getWritePointer (0), work.getWritePointer (1), n);

    if (outCh == 1)
        buffer.copyFrom (0, 0, work, 0, 0, n);
    else
    {
        buffer.copyFrom (0, 0, work, 0, 0, n);
        buffer.copyFrom (1, 0, work, 1, 0, n);
        for (int c = 2; c < outCh; ++c) buffer.clear (c, 0, n);
    }

    // Meters.
    const double sr = getSampleRate() > 0 ? getSampleRate() : 48000.0;
    const float vuA = 1.0f - std::exp (-1.0f / (float) (0.3 * sr / 1.0));
    float loudest = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        const float* d = work.getReadPointer (c);
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = std::fabs (d[i]);
            pk = juce::jmax (pk, a);
            vuState[c] += vuA * (a * a - vuState[c]);
        }
        const float fall = std::pow (0.5f, (float) n / (float) (0.15 * sr));
        outPeak[c] = juce::jmax (pk, outPeak[c].load() * fall);
        outVu[c] = std::sqrt (vuState[c]);
        if (pk > 1.0f) clipped = true;
        loudest = juce::jmax (loudest, pk);
    }
    silentBlocks = loudest > 1.0e-4f ? 0 : silentBlocks + 1;
    active = silentBlocks * n < (int) sr / 2;
}

//==============================================================================
juce::Array<PolishProcessor::Preset> PolishProcessor::getPresets() const
{
    juce::Array<Preset> list;
    for (int i = 0; i < numFactory; ++i) list.add ({ juce::String::fromUTF8 (factory[i].name), {} });
    auto files = getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.lachpreset");
    files.sort();
    for (auto& f : files) list.add ({ f.getFileNameWithoutExtension(), f });
    return list;
}

juce::File PolishProcessor::getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
               .getChildFile ("LACH Guitar Polish").getChildFile ("Presets");
}

void PolishProcessor::loadPreset (int index)
{
    const auto list = getPresets();
    if (! juce::isPositiveAndBelow (index, list.size())) return;
    undoManager.beginNewTransaction();

    // Start from the defaults, then apply the preset (factory list or saved file).
    std::map<juce::String, float> values;
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != "order")
                values[rp->getParameterID()] = rp->convertFrom0to1 (rp->getDefaultValue());

    const auto& pr = list.getReference (index);
    if (pr.file == juce::File())
    {
        for (const auto& kv : factory[index].values) values[kv.first] = kv.second;
    }
    else if (auto xml = juce::XmlDocument::parse (pr.file))
    {
        for (auto* e : xml->getChildWithTagNameIterator ("PARAM"))
            values[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    }

    for (const auto& kv : values)
        if (auto* rp = apvts.getParameter (kv.first))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->convertTo0to1 (kv.second));
            rp->endChangeGesture();
        }
    apvts.state.setProperty ("preset", pr.name, &undoManager);
}

void PolishProcessor::stepPreset (int delta)
{
    const auto list = getPresets();
    if (list.isEmpty()) return;
    int cur = 0;
    for (int i = 0; i < list.size(); ++i)
        if (list.getReference (i).name == getPresetName()) { cur = i; break; }
    loadPreset ((cur + delta + list.size()) % list.size());
}

bool PolishProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    auto folder = getUserPresetFolder();
    folder.createDirectory();
    juce::XmlElement xml ("LACHGuitarPolishPreset");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != "order")
            {
                auto* e = xml.createNewChildElement ("PARAM");
                e->setAttribute ("id", rp->getParameterID());
                e->setAttribute ("value", (double) rp->convertFrom0to1 (rp->getValue()));
            }
    if (! xml.writeTo (folder.getChildFile (name + ".lachpreset"))) return false;
    apvts.state.setProperty ("preset", name, nullptr);
    return true;
}

//==============================================================================
std::array<int, tone::numModules> PolishProcessor::getOrder() const
{
    return tone::orderOf ((int) apvts.getRawParameterValue ("order")->load());
}

void PolishProcessor::setOrder (const std::array<int, tone::numModules>& o)
{
    undoManager.beginNewTransaction();
    auto* p = apvts.getParameter ("order");
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 ((float) tone::indexOfOrder (o)));
    p->endChangeGesture();
}

//==============================================================================
void PolishProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void PolishProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            undoManager.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* PolishProcessor::createEditor() { return new PolishEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PolishProcessor(); }
