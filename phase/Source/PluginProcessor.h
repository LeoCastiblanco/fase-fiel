// LACH Phase: put it on the master. It measures, band by band (lows, mids, highs), whether
// the left and right sides are in phase, draws the stereo image and says what to fix.
// The sound goes through untouched.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PhaseAnalyzer.h"

class PhaseProcessor : public juce::AudioProcessor
{
public:
    PhaseProcessor();
    ~PhaseProcessor() override = default;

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
    lph::PhaseAnalyzer analyzer;

    /** Output peak per side (linear, decays), and whether it went over 0 dBFS (stays lit until reset). */
    float getOutputLevel (int channel) const noexcept { return outMeter[(size_t) juce::jlimit (0, 1, channel)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }

private:
    std::atomic<float>* lowX = nullptr;
    std::atomic<float>* highX = nullptr;
    std::atomic<float>* resp = nullptr;
    float shownResp = -1.0f;
    std::array<std::atomic<float>, 2> outMeter {};
    std::atomic<bool> clipped { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaseProcessor)
};
