#include "PluginProcessor.h"
#include "PluginEditor.h"

WallProcessor::WallProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHWall", createLayout())
{
    auto get = [this] (const char* id) { return P { apvts.getRawParameterValue (id) }; };
    drive = get ("drive"); ceiling = get ("ceiling"); release = get ("release"); look = get ("look");
    clip = get ("clip"); body = get ("body"); lowProt = get ("lowprot"); lowFreq = get ("lowfreq");
    link = get ("link"); mode = get ("mode"); osf = get ("os"); match = get ("match"); delta = get ("delta");
    lowLat = get ("lowlat");
    startTimerHz (10);
}

juce::AudioProcessorValueTreeState::ParameterLayout WallProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto dbText = [] (int decimals) { return [decimals] (float v, int) { return String (v, decimals) + " dB"; }; };
    auto pct = [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; };
    auto ms = [] (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; };
    auto attr = [] (const char* label, std::function<String (float, int)> f)
    { return AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (std::move (f)); };

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "drive", 1 }, "Ganancia", NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f, attr ("dB", dbText (1))));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "ceiling", 1 }, "Techo", NormalisableRange<float> (-6.0f, 0.0f, 0.1f), -1.0f, attr ("dBTP", dbText (1))));
    NormalisableRange<float> rel (5.0f, 1000.0f, 1.0f); rel.setSkewForCentre (120.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", rel, 150.0f, attr ("ms", ms)));
    NormalisableRange<float> la (0.5f, 10.0f, 0.1f); la.setSkewForCentre (3.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "look", 1 }, "Lookahead", la, 5.0f, attr ("ms", ms)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "clip", 1 }, "Clip", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, attr ("%", pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "body", 1 }, "Cuerpo", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.0f, attr ("%", pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lowprot", 1 }, "Graves", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, attr ("%", pct)));
    NormalisableRange<float> lf (40.0f, 200.0f, 1.0f); lf.setSkewForCentre (100.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lowfreq", 1 }, "Frec. Graves", lf, 100.0f,
                                                  attr ("Hz", [] (float v, int) { return String (roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "link", 1 }, "Link", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, attr ("%", pct)));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Modo", StringArray { "Limpio", "Golpe", "Fuerte", "Suave" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "os", 1 }, "Oversampling", StringArray { "1x", "2x", "4x", "8x" }, 2));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "match", 1 }, "Gain Match", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "delta", 1 }, "Delta", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "lowlat", 1 }, "Baja Latencia", false));
    return l;
}

lwall::Params WallProcessor::readParams() const
{
    lwall::Params p;
    p.driveDb = drive.get(); p.ceilingDb = ceiling.get(); p.releaseMs = release.get(); p.lookaheadMs = look.get();
    p.clip = 0.0f; // CLIP removed (LEO 2026-12-17)
    p.body = body.get(); p.lowProtect = lowProt.get(); p.lowFreq = lowFreq.get(); p.link = link.get();
    p.mode = (lwall::Mode) juce::jlimit (0, 3, (int) mode.get());
    p.oversampling = juce::jlimit (0, 3, (int) osf.get());
    p.gainMatch = match.get() > 0.5f; p.delta = delta.get() > 0.5f; p.lowLatency = lowLat.get() > 0.5f;
    return p;
}

bool WallProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void WallProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, juce::jmax (64, samplesPerBlock));
    monoCopy.setSize (1, juce::jmax (64, samplesPerBlock) * 2);
    setLatencySamples (engine.getLatency());
}

void WallProcessor::refreshLatency()
{
    if (engine.getLatency() != getLatencySamples()) setLatencySamples (engine.getLatency());
}

void WallProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals; // flush denormals to zero for the whole block
    const int n = buffer.getNumSamples();
    engine.setParams (readParams());
    if (buffer.getNumChannels() >= 2)
    {
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    }
    else if (buffer.getNumChannels() == 1)
    {
        if (monoCopy.getNumSamples() < n) monoCopy.setSize (1, n, false, false, true);
        monoCopy.copyFrom (0, 0, buffer, 0, 0, n);
        engine.process (buffer.getWritePointer (0), monoCopy.getWritePointer (0), n);
    }
}

void WallProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void WallProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* WallProcessor::createEditor() { return new WallEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new WallProcessor(); }
