#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DrumEngine.h"
#include "Capture.h"

class DrumGroup;

/** Pimp My Drums: one copy goes on every drum track (up to 15 or more). The copies find
    each other by themselves (they live in the same program inside Ableton), so there is
    no routing to do.

    Every copy records its track against the song timeline whenever the song plays.
    ALINEAR (in any copy) finds the hits on the GUÍA tracks (kick, snare), builds ONE
    edit map for the whole kit and from then on every copy plays its track through that
    same map: same cuts, same moves, so the kit stays in phase. The original clips are
    never touched: switch the plugin off in Ableton to hear the original. */
class DrumsProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    DrumsProcessor();
    ~DrumsProcessor() override;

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
    /** Window size chosen by dragging the corner (1 = normal), saved with the song. */
    float getEditorScale() const { return editorScale.load(); }
    /** Output meter: loudest sample since the last call (per channel), and whether anything clipped. */
    float takePeak (int ch) { return outPeak[ch & 1].exchange (0.0f); }
    bool hasClipped() const { return clipped.load(); }
    void resetClip() { clipped = false; }
    void setEditorScale (float s) { editorScale = s; }
    void setStateInformation (const void*, int) override;
    void updateTrackProperties (const TrackProperties&) override;

    //==============================================================================
    bool isGuide() const noexcept { return roleParam != nullptr && roleParam->load() > 0.5f; }
    void setGuide (bool shouldBeGuide);

    juce::String getTrackName() const;
    void setCustomName (const juce::String&);
    int getTrackNumber() const noexcept { return trackNumber; }
    juce::String getUid() const { return uid; }
    juce::Colour getTrackColour() const;

    const Capture& getCapture() const noexcept { return capture; }
    Capture& getCapture() noexcept { return capture; }
    double getRate() const noexcept { return currentRate; }

    juce::int64 getPlayPosition() const noexcept { return lastPos.load(); }
    bool isPlaying() const noexcept { return playing.load(); }
    float getLevel() const noexcept { return level.load(); }
    bool lostAudio() const noexcept { return missedWrite.load(); }

    /** Phase meter feed: low-passed mono of the original and of what the track plays now,
        every 4th sample, indexed by song position / 4. */
    static constexpr int phaseDecimation = 4;
    static constexpr int phaseRingSize = 1 << 14;
    bool readPhase (juce::int64 decimatedPos, float& original, float& output) const noexcept;
    juce::int64 getPhaseWritePos() const noexcept { return phaseWritePos.load(); }

    /** The group hands every copy the same map plus this track's crossfade shapes. */
    void installMap (std::shared_ptr<const DrumEngine::EditMap> map, std::vector<float> shapesL, std::vector<float> shapesR);
    void removeMap();
    bool hasMap() const noexcept { return mapInstalled.load(); }

    /** Renders this track through the current map (for the WAV export). */
    void renderOffline (juce::int64 start, int n, float* left, float* right) const;

    juce::AudioProcessorValueTreeState apvts;

    /** For the tests and the export. */
    static juce::File dataFolder();

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;

    DrumGroup& group;
    Capture capture;
    double currentRate = 0.0;
    juce::int64 freeRunningPos = 0;
    std::atomic<juce::int64> lastPos { 0 };
    std::atomic<bool> playing { false }, missedWrite { false }, mapInstalled { false }, needsMapRefresh { false };
    std::atomic<float> level { 0.0f };
    std::atomic<float>* roleParam = nullptr;

    // Current map and crossfade shapes; the audio thread only try-locks.
    struct Installed
    {
        std::shared_ptr<const DrumEngine::EditMap> map;
        std::vector<float> shapes[2];
    };
    std::unique_ptr<Installed> installed;
    mutable juce::SpinLock installLock;

    // Phase meter rings.
    std::unique_ptr<float[]> phaseIn, phaseOut;
    std::unique_ptr<juce::int64[]> phaseTag;
    std::atomic<juce::int64> phaseWritePos { -1 };
    float lpIn[2] {}, lpOut[2] {}, lpCoef = 0.03f;

    juce::String uid, hostName, customName;
    std::atomic<float> editorScale { 1.0f };
    std::atomic<float> outPeak[2] { {0.0f}, {0.0f} };
    std::atomic<bool> clipped { false };
    juce::Colour hostColour;
    mutable juce::SpinLock nameLock;
    int trackNumber = 0;

    std::vector<float> scratchL, scratchR;

    friend class DrumGroup;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumsProcessor)
};
