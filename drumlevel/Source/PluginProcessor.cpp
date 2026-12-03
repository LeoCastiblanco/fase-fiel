#include "PluginProcessor.h"
#include "PluginEditor.h"

DrumLevelProcessor::DrumLevelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHDrumLevel", createLayout())
{
    pTarget    = apvts.getRawParameterValue ("nivel");
    pThreshold = apvts.getRawParameterValue ("umbral");
    pAmount    = apvts.getRawParameterValue ("cuanto");
    pRange     = apvts.getRawParameterValue ("rango");
    pCompare   = apvts.getRawParameterValue ("comparar");
    engine.prepare (44100.0, 2);
    setLatencySamples (engine.getLatencySamples());
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumLevelProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "nivel", 1 }, "Nivel",
        NormalisableRange<float> (-36.0f, 0.0f, 0.1f), -6.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "umbral", 1 }, "Umbral",
        NormalisableRange<float> (-70.0f, 0.0f, 0.1f), -40.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "cuanto", 1 }, String::fromUTF8 ("Cuánto"),
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "rango", 1 }, String::fromUTF8 ("Rango máximo"),
        NormalisableRange<float> (1.0f, 24.0f, 0.5f), 12.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String::fromUTF8 ("±") + String (v, 1) + " dB"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "comparar", 1 }, "Escuchar original", false));
    return layout;
}

bool DrumLevelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void DrumLevelProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, juce::jmax (1, getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatencySamples());
}

void DrumLevelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, buffer.getNumSamples());

    DrumLevelEngine::Settings s;
    s.targetDb    = pTarget->load();
    s.thresholdDb = pThreshold->load();
    s.amount      = pAmount->load() / 100.0f;
    s.rangeDb     = pRange->load();
    s.bypassGain  = pCompare->load() > 0.5f;

    const int nc = juce::jmin (numOut, buffer.getNumChannels());
    engine.process (buffer.getArrayOfWritePointers(), nc, buffer.getNumSamples(), s);

    for (int c = 0; c < 2; ++c)
    {
        const int src = juce::jmin (c, nc - 1);
        const float pk = src >= 0 ? buffer.getMagnitude (src, 0, buffer.getNumSamples()) : 0.0f;
        if (pk > 1.0f) clipped = true;
        // Simple peak meter with a gentle fall, read by the UI.
        const float prev = outMeter[c].load();
        outMeter[c].store (juce::jmax (pk, prev * 0.9f));
    }
}

void DrumLevelProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DrumLevelProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            undoManager.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* DrumLevelProcessor::createEditor() { return new DrumLevelEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrumLevelProcessor(); }
