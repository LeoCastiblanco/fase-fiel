#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ToneEngine.h"

/** LACH Guitar Polish: EQ (LEO's curve, smart) -> funk COMP -> CINTA -> CUARTO, zero latency. */
class PolishProcessor : public juce::AudioProcessor
{
public:
    PolishProcessor();
    ~PolishProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    juce::UndoManager undoManager { 30000, 60 };
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void undo() { undoManager.undo(); }
    void redo() { undoManager.redo(); }
    /** Call when a knob/button gesture starts, so each move is one undo step. */
    void beginEdit() { undoManager.beginNewTransaction(); }

    // ---- Presets: LEO's factory ones + your own (saved in ~/Music/LACH Guitar Polish/Presets).
    struct Preset { juce::String name; juce::File file; };
    juce::Array<Preset> getPresets() const;
    static juce::File getUserPresetFolder();
    void loadPreset (int index);
    void stepPreset (int delta);
    bool saveUserPreset (const juce::String& name);
    juce::String getPresetName() const { return apvts.state.getProperty ("preset", "LEO").toString(); }

    // ---- Chain order (bottom row): swap two modules.
    std::array<int, tone::numModules> getOrder() const;
    void setOrder (const std::array<int, tone::numModules>&);

    // ---- For the screens.
    float getOutputPeak (int ch) const noexcept { return outPeak[juce::jlimit (0, 1, ch)].load(); }
    float getOutputVu (int ch) const noexcept   { return outVu[juce::jlimit (0, 1, ch)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }
    float getCompReductionDb() const noexcept { return engine.getCompReductionDb(); }
    double getTapeTravel() const noexcept { return engine.getTapeTravel(); }
    bool isActive() const noexcept { return active.load(); }
    /** The song is playing in the DAW (the tape reels turn), and where it is (seconds). */
    bool isSongPlaying() const noexcept { return songPlaying.load(); }
    bool hasTransport() const noexcept { return transportKnown.load(); }
    double getSongSeconds() const noexcept { return songSeconds.load(); }
    double eqResponseDb (double f) const { return engine.eqResponseDb (f); }
    float getExtraCutDb (int band) const noexcept { return engine.getExtraCutDb (band); }

    tone::Params readParams() const;

private:
    tone::Engine engine;
    std::atomic<float> outPeak[2] {}, outVu[2] {};
    std::atomic<bool> clipped { false }, active { false }, songPlaying { false }, transportKnown { false };
    std::atomic<double> songSeconds { 0.0 };
    float vuState[2] {};
    int silentBlocks = 0;
    juce::AudioBuffer<float> work;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PolishProcessor)
};
