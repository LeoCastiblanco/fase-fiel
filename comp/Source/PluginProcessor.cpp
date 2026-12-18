#include "PluginProcessor.h"
#include "PluginEditor.h"

CompProcessor::CompProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undoManager, "LACHComp", createLayout())
{
    auto get = [this] (const char* id) { return P { apvts.getRawParameterValue (id) }; };
    thr = get ("thr"); ratio = get ("ratio"); attack = get ("attack"); release = get ("release"); autoRel = get ("autorel");
    knee = get ("knee"); look = get ("look"); mix = get ("mix"); out = get ("out"); autoGain = get ("autogain");
    style = get ("style"); detect = get ("detect"); scHpf = get ("schpf"); scExt = get ("scext"); listen = get ("listen");
    startTimerHz (10);
}

juce::AudioProcessorValueTreeState::ParameterLayout CompProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto attr = [] (const char* label, std::function<String (float, int)> f)
    { return AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (std::move (f)); };
    auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    auto ms = [] (float v, int) { return v < 10.0f ? String (v, 1) + " ms" : String (roundToInt (v)) + " ms"; };

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "thr", 1 }, "Threshold", NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -18.0f, attr ("dB", db)));
    NormalisableRange<float> ra (1.0f, 20.0f, 0.01f); ra.setSkewForCentre (4.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "ratio", 1 }, "Ratio", ra, 4.0f,
                                                  attr (":1", [] (float v, int) { return String (v, v < 10.0f ? 1 : 0) + " : 1"; })));
    NormalisableRange<float> at (0.05f, 250.0f, 0.01f); at.setSkewForCentre (10.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack", at, 10.0f, attr ("ms", ms)));
    NormalisableRange<float> re (5.0f, 2500.0f, 0.1f); re.setSkewForCentre (150.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release", re, 120.0f, attr ("ms", ms)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autorel", 1 }, "Release Auto", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "knee", 1 }, "Knee", NormalisableRange<float> (0.0f, 24.0f, 0.1f), 6.0f, attr ("dB", db)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "look", 1 }, "Lookahead", NormalisableRange<float> (0.0f, 20.0f, 0.1f), 0.0f, attr ("ms", ms)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f,
                                                  attr ("%", [] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "out", 1 }, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                  attr ("dB", [] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "autogain", 1 }, "Output Auto", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "style", 1 }, "Estilo", StringArray { "Limpio", "Optico", "Vintage", "Pump" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "detect", 1 }, "Deteccion", StringArray { "Pico", "RMS" }, 0));
    NormalisableRange<float> hp (20.0f, 500.0f, 1.0f); hp.setSkewForCentre (100.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "schpf", 1 }, "SC Filtro", hp, 20.0f,
                                                  attr ("Hz", [] (float v, int) { return v < 20.5f ? String ("OFF") : String (roundToInt (v)) + " Hz"; })));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "scext", 1 }, "Sidechain", StringArray { "Interno", "Externo" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "listen", 1 }, "Escuchar",
                                                   StringArray { "Normal", "Todo", "Threshold", "Ratio", "Attack", "Release", "Knee", "Lookahead", "Mix", "Output", "SC Filtro" }, 0));
    return l;
}

lcomp::Params CompProcessor::readParams() const
{
    lcomp::Params p;
    p.thresholdDb = thr.get(); p.ratio = ratio.get(); p.attackMs = attack.get(); p.releaseMs = release.get();
    p.autoRelease = autoRel.get() > 0.5f; p.kneeDb = knee.get(); p.lookMs = look.get(); p.mix = mix.get();
    p.outDb = out.get(); p.autoGain = autoGain.get() > 0.5f; p.style = juce::jlimit (0, 3, (int) style.get());
    p.rms = detect.get() > 0.5f; p.scHpf = scHpf.get(); p.scExternal = scExt.get() > 0.5f;
    p.listen = juce::jlimit (0, (int) lcomp::numListen - 1, (int) listen.get());
    return lcomp::effectiveParams (p);
}

bool CompProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto o = layouts.getMainOutputChannelSet();
    if (o != juce::AudioChannelSet::stereo() && o != juce::AudioChannelSet::mono()) return false;
    if (layouts.getMainInputChannelSet() != o) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::stereo() && sc != juce::AudioChannelSet::mono()) return false;
    }
    return true;
}

void CompProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate, juce::jmax (64, samplesPerBlock));
    work.setSize (2, juce::jmax (64, samplesPerBlock) * 2);
    setLatencySamples (engine.getLatency());
}

void CompProcessor::refreshLatency()
{
    if (engine.getLatency() != getLatencySamples()) setLatencySamples (engine.getLatency());
}

void CompProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    auto mainIn = getBusBuffer (buffer, true, 0);
    const float* scL = nullptr;
    const float* scR = nullptr;
    if (getBusCount (true) > 1)
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0) { scL = sc.getReadPointer (0); scR = sc.getNumChannels() > 1 ? sc.getReadPointer (1) : scL; }
    }
    engine.setParams (readParams());
    const int ch = mainIn.getNumChannels();
    if (ch >= 2)
        engine.process (mainIn.getWritePointer (0), mainIn.getWritePointer (1), scL, scR, n);
    else if (ch == 1)
    {
        if (work.getNumSamples() < n) work.setSize (2, n, false, false, true);
        work.copyFrom (0, 0, mainIn, 0, 0, n);
        engine.process (mainIn.getWritePointer (0), work.getWritePointer (0), scL, scR, n);
    }
    for (int c = ch; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

void CompProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void CompProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* CompProcessor::createEditor() { return new CompEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CompProcessor(); }
