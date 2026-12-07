#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "StrumEngine.h"

/** LACH Strummer: strums the chords it receives and sends them out as MIDI.
    Loaded like an instrument (it makes no sound): in Ableton, another track
    takes "MIDI From: LACH Strummer". */
class StrummerProcessor : public juce::AudioProcessor
{
public:
    StrummerProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LACH Strummer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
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
    static const juce::StringArray& syncNames();
    static double syncBeats (int index);

    /** Settings as the engine uses them right now (also used by the screen). */
    strum::Settings currentSettings() const;
    double getBpm() const { return lastBpm.load(); }

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    strum::Engine engine;

private:
    std::atomic<double> lastBpm { 120.0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StrummerProcessor)
};
