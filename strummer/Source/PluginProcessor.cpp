#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
float raw (const juce::AudioProcessorValueTreeState& s, const char* id) { return s.getRawParameterValue (id)->load(); }
}

const juce::StringArray& StrummerProcessor::syncNames()
{
    static const juce::StringArray n { "1/64", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
    return n;
}

double StrummerProcessor::syncBeats (int i)
{
    static const double b[] { 0.0625, 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 1.0 };
    return b[juce::jlimit (0, 6, i)];
}

juce::AudioProcessorValueTreeState::ParameterLayout StrummerProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "active", 1 }, "Active", true));
    NormalisableRange<float> ms (0.0f, 500.0f, 0.1f);
    ms.setSkewForCentre (60.0f);
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Speed", ms, 40.0f,
        AudioParameterFloatAttributes().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return String (v < 10.0f ? v : std::round (v), v < 10.0f ? 1 : 0) + " ms"; })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "sync", 1 }, "Sync", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "syncDiv", 1 }, "Sync Speed", syncNames(), 1));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "direction", 1 }, "Direction",
        StringArray { "Up", "Down", "Alternate", "Groove", "Random" }, 0));
    auto pct = AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { const int i = roundToInt (v); return (i > 0 ? "+" : "") + String (i) + " %"; });
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "curve", 1 }, "Curve", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "velocity", 1 }, "Velocity", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f, pct));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "humanize", 1 }, "Humanize", NormalisableRange<float> (0.0f, 100.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("%")
            .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "chordsOnly", 1 }, "Chords Only", true));
    return l;
}

StrummerProcessor::StrummerProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHStrummer", createLayout())
{
}

bool StrummerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void StrummerProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
}

strum::Settings StrummerProcessor::currentSettings() const
{
    strum::Settings s;
    s.active = raw (apvts, "active") > 0.5f;
    s.totalMs = raw (apvts, "sync") > 0.5f
        ? syncBeats ((int) raw (apvts, "syncDiv")) * 60000.0 / lastBpm.load()
        : (double) raw (apvts, "speed");
    s.direction = (int) raw (apvts, "direction");
    s.curve = raw (apvts, "curve") / 100.0f;
    s.velocity = raw (apvts, "velocity") / 100.0f;
    s.humanize = raw (apvts, "humanize") / 100.0f;
    s.chordsOnly = raw (apvts, "chordsOnly") > 0.5f;
    return s;
}

void StrummerProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    audio.clear();   // no sound of its own

    double ppq = 0.0;
    bool hasPpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) if (*b > 1.0) lastBpm.store (*b);
            if (auto p = pos->getPpqPosition()) { ppq = *p; hasPpq = pos->getIsPlaying(); }
        }

    engine.process (midi, audio.getNumSamples(), currentSettings(), ppq, lastBpm.load(), hasPpq);
}

void StrummerProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void StrummerProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* StrummerProcessor::createEditor() { return new StrummerEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StrummerProcessor(); }
