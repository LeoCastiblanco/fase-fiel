// LACH Vista: a studio meter for the master. Loudness (LUFS momentary / short-term /
// integrated, LRA), true peak, PLR, loudness history, 1/3-octave spectrum, stereo image,
// correlation and balance, with targets for each platform and advice in plain words.
// It never touches the sound.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Loudness.h"
#include "Targets.h"

class VistaProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    VistaProcessor();
    ~VistaProcessor() override { stopTimer(); }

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

    //==========================================================================
    /** Loudness numbers and history (message thread). */
    const lvis::LoudnessStats& getStats() const noexcept { return stats; }
    /** Moves the newest 100 ms steps into the stats (a timer does it; public for the tests). */
    void pullSteps();
    float getTruePeakNow (int ch) const noexcept { return engine.getTruePeakNow (ch); }
    float getMomentaryNow() const noexcept { return engine.getMomentaryNow(); }

    /** PAUSA: the meters stop adding up (the sound still passes). */
    void setPaused (bool p) noexcept { paused = p; }
    bool isPaused() const noexcept { return paused.load(); }
    /** REINICIAR: starts every measurement from zero. */
    void resetMeasurements();

    const lvis::Target& currentTarget() const;
    int currentTargetIndex() const;

    /** The newest raw samples (for the stereo image and the spectrum). */
    juce::int64 getWritePosition() const noexcept { return writePos.load(); }
    /** Copies up to n samples per side starting at absolute position `from`; returns how many. */
    int copySamples (juce::int64 from, int n, float* l, float* r) const;
    static constexpr int ringSize = 1 << 15;
    bool isStereoInput() const noexcept { return stereoIn.load(); }

    /** Output peak per side (linear, decays), and whether it went over 0 dBFS (stays lit until reset). */
    float getOutputLevel (int channel) const noexcept { return outMeter[(size_t) juce::jlimit (0, 1, channel)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    /** VU level per side: rectified average (a sine reads its peak level, linear), for the VU meter. */
    float getVuLevel (int channel) const noexcept { return vuLevel[(size_t) juce::jlimit (0, 1, channel)].load(); }
    void resetClip() noexcept { clipped = false; }

    /** The measurement as text (CSV), for GUARDAR. */
    juce::String makeLog() const;

private:
    void timerCallback() override { pullSteps(); }

    lvis::LoudnessEngine engine;
    lvis::LoudnessStats stats;
    std::vector<lvis::Step> pulled = std::vector<lvis::Step> (1 << 15);
    juce::uint32 epoch = 0;
    std::atomic<bool> paused { false };
    std::atomic<bool> stereoIn { true };

    std::vector<float> ringL = std::vector<float> (ringSize), ringR = std::vector<float> (ringSize);
    std::atomic<juce::int64> writePos { 0 };

    std::array<std::atomic<float>, 2> outMeter {};
    std::atomic<bool> clipped { false };
    std::array<std::atomic<float>, 2> vuLevel {};
    std::array<float, 2> vuEnv {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VistaProcessor)
};
