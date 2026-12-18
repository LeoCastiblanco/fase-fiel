// LACH Comp: a complete compressor made to LEARN compression. Every control has its own
// "audífonos" button that lets you hear only what that control is doing.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "CompEngine.h"

class CompProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    CompProcessor();
    ~CompProcessor() override { stopTimer(); }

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
    lcomp::Engine engine;

    lcomp::Params readParams() const;
    void refreshLatency();

private:
    void timerCallback() override { refreshLatency(); }
    juce::AudioBuffer<float> work;
    struct P { std::atomic<float>* v = nullptr; float get() const { return v->load(); } };
    P thr, ratio, attack, release, autoRel, knee, look, mix, out, autoGain, style, detect, scHpf, scExt, listen;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompProcessor)
};
