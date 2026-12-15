// LACH Phase: put it on the master. It measures, band by band (subs, low mids, mids, high mids,
// highs), whether the left and right sides are in phase, draws the stereo image and says what
// to fix. It can also fix it: per band MONO and ANCHO (width), and flip the polarity of L or R.
// With every fix off the sound goes through untouched, bit for bit.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PhaseAnalyzer.h"
#include "LinearFixer.h"

class PhaseProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    PhaseProcessor();
    ~PhaseProcessor() override { stopTimer(); }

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

    /** True when some fix is changing the sound (for the light at the top). */
    bool isFixing() const noexcept { return fixing.load(); }
    /** FASE LINEAL: rebuilds the linear-phase filters if the knobs changed and reports the latency.
        Runs on a timer; public for the tests. */
    void refreshLinear();
    bool isLinearOn() const noexcept { return linearOn.load(); }

    /** True when some band is in SOLO (you only hear the soloed bands). */
    bool isSoloing() const noexcept { return soloing.load(); }

    /** Output peak per side (linear, decays), and whether it went over 0 dBFS (stays lit until reset). */
    float getOutputLevel (int channel) const noexcept { return outMeter[(size_t) juce::jlimit (0, 1, channel)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }

private:
    std::array<std::atomic<float>*, lph::numSplits> splitParam {};
    std::array<std::atomic<float>*, lph::numBands> widthParam {}, monoParam {}, soloParam {};
    std::atomic<float>* flipL = nullptr;
    std::atomic<float>* flipR = nullptr;
    std::atomic<float>* resp = nullptr;
    std::atomic<float>* linearParam = nullptr;
    LinearFixer linFix;
    std::atomic<bool> linearOn { false };
    void timerCallback() override { refreshLinear(); }

    // The fixer: mid and side split into the same five bands; each band's side is scaled by
    // its width (MONO = 0). Mid goes through the same filters, so both stay lined up.
    std::array<juce::dsp::LinkwitzRileyFilter<float>, lph::numSplits> fixSplit;
    std::array<float, lph::numBands> gainNow {};
    float mixNow = 0.0f;           // 0 = untouched input, 1 = fixed signal (crossfades)
    std::atomic<bool> fixing { false }, soloing { false };
    std::array<float, lph::numBands> soloNow {};
    float shownResp = -1.0f;
    std::array<std::atomic<float>, 2> outMeter {};
    std::atomic<bool> clipped { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaseProcessor)
};
