#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DrumSlot.h"

class FaseFielProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numSlots = 2; // 0 = kick, 1 = snare

    FaseFielProcessor();
    ~FaseFielProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Fase Fiel"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    /** Message thread. Returns false (and keeps the old sound) if the file can't be read. */
    bool loadSample (int slot, const juce::File& file);
    /** Message thread. Go back to the built-in sound. */
    void useBuiltInSample (int slot);

    juce::String getSampleName (int slot) const { return slots[(size_t) slot]->getSampleName(); }
    bool consumeHit (int slot) { return slots[(size_t) slot]->consumeHitFlag(); }
    DrumSlot& getSlot (int slot) { return *slots[(size_t) slot]; }

    static juce::String slotPrefix (int slot) { return slot == 0 ? "kick_" : "snare_"; }

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void installSample (int slot);

    struct SlotParams
    {
        std::atomic<float>* enabled = nullptr, *threshold = nullptr, *hold = nullptr, *focus = nullptr,
                          * dynamics = nullptr, *level = nullptr, *offset = nullptr, *polarity = nullptr;
    };

    std::array<std::unique_ptr<DrumSlot>, numSlots> slots;
    std::array<SlotParams, numSlots> slotParams;
    std::atomic<float>* mixParam = nullptr, *outputParam = nullptr;

    // Original files as loaded (kept so they can be re-converted if the sample rate changes).
    struct Source { juce::AudioBuffer<float> audio; double rate = 0.0; juce::File file; };
    std::array<Source, numSlots> sources;
    juce::CriticalSection sourceLock;

    juce::AudioFormatManager formatManager;

    double currentRate = 44100.0;
    int latency = 0;
    juce::int64 sampleCounter = 0;

    juce::AudioBuffer<float> dryDelay;   // the original, delayed by the latency
    int dryWritePos = 0;
    juce::AudioBuffer<float> wetBuffer;
    std::vector<float> mono;
    juce::SmoothedValue<float> mixSmooth, outSmooth;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaseFielProcessor)
};
