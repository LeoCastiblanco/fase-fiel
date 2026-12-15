// LACH Wall: mastering limiter. Put it last on the master: it raises the loudness up to a
// true-peak ceiling without letting anything through, keeping punch and the low end clean.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "WallEngine.h"

class WallProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    WallProcessor();
    ~WallProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    lwall::WallEngine engine;

    /** Reads the knobs into the engine's settings (also used by the tests). */
    lwall::Params readParams() const;
    /** Reports a new latency to the host when OVERSAMPLING or BAJA LATENCIA change. Public for tests. */
    void refreshLatency();

private:
    void timerCallback() override { refreshLatency(); }
    juce::AudioBuffer<float> monoCopy;
    struct P { std::atomic<float>* v = nullptr; float get() const { return v->load(); } };
    P drive, ceiling, release, look, clip, body, lowProt, lowFreq, link, mode, osf, match, delta, lowLat;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WallProcessor)
};
