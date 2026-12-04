#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DrumLevelEngine.h"
#include <thread>

/** LACH Drum Level: levels every drum hit (kick, snare, hats, toms) to the same volume using only
    volume, like automation drawn by hand. No compression, no colour: the shape of each hit stays
    exactly the same. Works live, so Freeze / Flatten / Resample / Export in Ableton capture it. */
class DrumLevelProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    DrumLevelProcessor();
    ~DrumLevelProcessor() override;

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

    //==========================================================================
    // CAPTURAR: records the leveled drums while the song plays and makes a WAV that starts at
    // bar 1, ready to drag into Ableton.
    enum class Stage { idle, armed, capturing, finishing, ready };
    Stage getStage() const noexcept { return (Stage) stage.load(); }
    void startCapture();     // arm (message thread)
    void stopCapture();      // finish now (message thread)
    void clearCapture();
    juce::File getExportFile() const { return exportFile; }
    double getCapturedSeconds() const noexcept { return captured.load() / juce::jmax (1.0, sampleRateNow.load()); }
    juce::String getLastError() const { return lastError; }
    static juce::File dataFolder();
    void updateTrackProperties (const TrackProperties& p) override { trackName = p.name; }

    /** Song position for the screen. */
    bool hasSongPosition() const noexcept { return hasHostPosition.load(); }
    bool isHostPlaying() const noexcept { return hostPlaying.load(); }
    juce::int64 getPlayPosition() const noexcept { return playPos.load(); }      // output song time, samples
    double getSampleRateNow() const noexcept { return sampleRateNow.load(); }
    int getBeatsPerBar() const noexcept { return juce::jmax (1, sigNum.load()); }
    double getBeatLengthPpq() const noexcept { return 4.0 / juce::jmax (1, sigDen.load()); }
    /** Song time (samples) -> quarter notes from the start of the song. */
    double ppqAt (juce::int64 t) const noexcept
    {
        return refPpq.load() + (double) (t - refTime.load()) / sampleRateNow.load() * hostBpm.load() / 60.0;
    }
    juce::int64 timeAtPpq (double q) const noexcept
    {
        return refTime.load() + (juce::int64) std::llround ((q - refPpq.load()) * 60.0 / juce::jmax (1.0, hostBpm.load()) * sampleRateNow.load());
    }
    bool getBarBeat (int& bar, int& beat) const noexcept
    {
        if (! hasHostPosition.load()) return false;
        const double beatLen = getBeatLengthPpq(), barLen = beatLen * getBeatsPerBar();
        const double q = juce::jmax (0.0, ppqAt (playPos.load()));
        bar = (int) std::floor (q / barLen + 1.0e-6) + 1;
        beat = (int) std::floor (std::fmod (q + 1.0e-6, barLen) / beatLen) + 1;
        return true;
    }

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
    std::atomic<float>* pAuto = nullptr;
    std::atomic<float> outMeter[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };
    std::atomic<double> hostBpm { 120.0 }, refPpq { 0.0 };
    std::atomic<juce::int64> refTime { 0 }, playPos { 0 };
    std::atomic<int> sigNum { 4 }, sigDen { 4 };
    std::atomic<bool> hostPlaying { false }, hasHostPosition { false };

    void timerCallback() override;
    void finishCapture();
    void writeCapture (const juce::AudioBuffer<float>&, int numSamples);

    std::atomic<int> stage { (int) Stage::idle };
    std::atomic<bool> stopRequested { false };
    std::atomic<double> sampleRateNow { 44100.0 };
    std::atomic<juce::int64> captured { 0 };
    juce::int64 startStamp = 0, nextStamp = 0;
    juce::TimeSliceThread writerThread { "LACH Drum Level capture" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> threaded;
    juce::File tempFile, exportFile;
    juce::String trackName, lastError;
    std::thread finisher;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
    juce::AudioBuffer<float> captureScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumLevelProcessor)
};
