#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "DrumLevelEngine.h"

/** LACH Drum Level: levels every drum hit (kick, snare, hats, toms) to the same volume using only
    volume, like automation drawn by hand. No compression, no colour: the shape of each hit stays
    exactly the same. Works live, so Freeze / Flatten / Resample / Export in Ableton capture it. */
class DrumLevelProcessor : public juce::AudioProcessor
{
public:
    DrumLevelProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LACH Drum Level"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    DrumLevelEngine& getEngine() noexcept { return engine; }
    float getOutputLevel (int channel) const noexcept { return outMeter[juce::jlimit (0, 1, channel)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }
    double getRateForDisplay() const noexcept { return 1000.0; } // display entries per second

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    DrumLevelEngine engine;
    std::atomic<float>* pTarget = nullptr;
    std::atomic<float>* pThreshold = nullptr;
    std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pRange = nullptr;
    std::atomic<float>* pCompare = nullptr;
    std::atomic<float> outMeter[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumLevelProcessor)
};
