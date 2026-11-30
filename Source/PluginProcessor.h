#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DrumSlot.h"

/** One column of the waveform screen: the original and the replacement, as heard at the output. */
struct DisplayColumn
{
    float dryMin = 0.0f, dryMax = 0.0f, wetMin = 0.0f, wetMax = 0.0f;
    juce::uint8 hits = 0; // bit 1 = a sample hit starts here
    float detector = 0.0f; // the level the detector compares with UMBRAL
};

class FaseFielProcessor : public juce::AudioProcessor
{
public:
    static constexpr int numSlots = 1; // one lane: your kick + the sample kick

    FaseFielProcessor();
    ~FaseFielProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LACH Sound Replacement"; }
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

    /** Waveform screen: columns covering this many seconds across the screen. */
    static constexpr int displayColumns = 928;
    static constexpr double displaySeconds = 3.0;
    /** Message thread: take the newest columns (returns how many were copied). */
    int popDisplayColumns (DisplayColumn* dest, int maxColumns);

    /** Undo / redo for every knob and switch (declared before apvts, which uses it). */
    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

    /** Output meter: the highest peak per channel since the screen last read it. */
    std::atomic<float> outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool>  outClipped { false };   // a sample reached 0 dBFS

    /** Window size (1.0 = 100 %), saved with the session. */
    std::atomic<float> uiScale { 1.0f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void installSample (int slot);

    struct SlotParams
    {
        std::atomic<float>* enabled = nullptr, *threshold = nullptr, *hold = nullptr, *focus = nullptr,
                          * dynamics = nullptr, *level = nullptr, *offset = nullptr, *polarity = nullptr, *lowCut = nullptr;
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

    std::vector<juce::uint8> hitMarks;
    std::vector<float> detector, detectorDelay; // delayed like the original so it lines up on screen
    std::array<DisplayColumn, 8192> displayBuffer;
    juce::AbstractFifo displayFifo { 8192 };
    DisplayColumn currentColumn;
    int columnLength = 1, columnFill = 0;
    void pushDisplay (float dry, float wet, juce::uint8 hits, float det) noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaseFielProcessor)
};
