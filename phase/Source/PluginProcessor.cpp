#include "PluginProcessor.h"
#include "PluginEditor.h"

PhaseProcessor::PhaseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHPhase", createLayout())
{
    lowX = apvts.getRawParameterValue ("lowx");
    highX = apvts.getRawParameterValue ("highx");
    resp = apvts.getRawParameterValue ("resp");
    for (auto& m : outMeter) m = 0.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout PhaseProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto hzText = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    NormalisableRange<float> lowRange (40.0f, 500.0f, 1.0f);
    lowRange.setSkewForCentre (150.0f);
    NormalisableRange<float> highRange (1500.0f, 12000.0f, 10.0f);
    highRange.setSkewForCentre (4000.0f);
    NormalisableRange<float> respRange (0.2f, 3.0f, 0.01f);
    respRange.setSkewForCentre (0.8f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "lowx", 1 }, "Corte Graves", lowRange, 150.0f,
                                                  AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "highx", 1 }, "Corte Agudos", highRange, 4000.0f,
                                                  AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "resp", 1 }, "Respuesta", respRange, 0.8f,
                                                  AudioParameterFloatAttributes().withLabel ("s")
                                                      .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " s"; })));
    return l;
}

bool PhaseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void PhaseProcessor::prepareToPlay (double sampleRate, int)
{
    analyzer.setCrossovers (lowX->load(), highX->load());
    shownResp = resp->load();
    analyzer.setResponse (shownResp);
    analyzer.prepare (sampleRate);
}

void PhaseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    analyzer.setCrossovers (lowX->load(), highX->load());
    if (resp->load() != shownResp) { shownResp = resp->load(); analyzer.setResponse (shownResp); }

    const int n = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (chans == 0 || n == 0) return;
    const float* l = buffer.getReadPointer (0);
    const float* r = chans > 1 ? buffer.getReadPointer (1) : nullptr;
    analyzer.process (l, r, n);

    // Output meter (the sound is untouched, so this is also the input).
    const float decay = std::pow (0.5f, (float) n / (float) (getSampleRate() * 0.12));
    for (int c = 0; c < 2; ++c)
    {
        const int ch = juce::jmin (c, chans - 1);
        const float peak = buffer.getMagnitude (ch, 0, n);
        if (peak > 1.0f) clipped = true;
        outMeter[(size_t) c] = juce::jmax (peak, outMeter[(size_t) c].load() * decay);
    }
}

juce::AudioProcessorEditor* PhaseProcessor::createEditor() { return new PhaseEditor (*this); }

void PhaseProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void PhaseProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaseProcessor(); }
