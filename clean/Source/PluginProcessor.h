#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "CleanEngine.h"

/** LACH Clean: smart "strip silence" for one track.

    Drag the track's audio (consolidated from bar 1) onto the screen. The plugin decides
    what sounds and what is silence, you correct anything by hand, and EXPORTAR writes a
    clean WAV of the same length, ready to drag back into Ableton. The audio going through
    the track is never touched. (The engine can compare several tracks; the plugin uses one.) */
class CleanProcessor : public juce::AudioProcessor,
                       private juce::AudioProcessorValueTreeState::Listener,
                       private juce::AudioProcessorParameter::Listener,
                       private juce::AsyncUpdater,
                       private juce::Timer
{
public:
    CleanProcessor();
    ~CleanProcessor() override;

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

    //==========================================================================
    // Everything below is for the message thread only.
    struct Track
    {
        int uid = 0;
        juce::File file;
        juce::String name;
        double sampleRate = 0.0;
        juce::int64 length = 0;
        int channels = 0;
        bool analysed = false, failed = false;
        float progress = 0.0f;
        LevelEngine::Analysis analysis;
        std::vector<CleanEngine::Override> overrides;
        CleanEngine::Result result;
        juce::File exported;
        bool captured = false;        // recorded with CAPTURAR: cleaned live while the song plays
        juce::int64 origin = 0;       // song position (samples) where the capture starts

        double seconds() const noexcept { return sampleRate > 0.0 ? (double) length / sampleRate : 0.0; }
        double frameSeconds() const noexcept { return CleanEngine::frameSeconds (analysis); }
    };

    static bool isAudioFile (const juce::String& path);

    /** CAPTURAR: recording starts with the next PLAY and stops with STOP (or DETENER).
        Then the track is analysed and, from then on, cleaned live every time the song plays. */
    enum class Capture { off, armed, capturing, finishing };
    void startCapture();
    void stopCapture();
    Capture getCaptureState() const noexcept { return capture.load(); }
    double getCapturedSeconds() const noexcept { return captureRate > 0.0 ? (double) captureLength.load() / captureRate : 0.0; }
    /** Waveform while recording: one value per 5 ms (0..255, dB scale). */
    int getLiveFrames() const noexcept;
    std::uint8_t getLivePeak (int frame) const noexcept;
    /** Is the captured track being cleaned live right now? */
    bool isCleaningLive() const noexcept { return liveReady.load(); }

    /** Drag and drop / CARGAR: the first audio file replaces the current track. */
    void addFiles (const juce::StringArray& paths);
    void removeTrack (int index);
    void clearAll();

    int getNumTracks() const noexcept { return (int) tracks.size(); }
    const Track& getTrack (int i) const { return *tracks[(size_t) i]; }
    bool isAnalysing() const noexcept;
    double getLongestSeconds() const noexcept;
    /** Increases whenever anything on screen should change. */
    int getGeneration() const noexcept { return generation; }

    /** Hand edits, in seconds. Returns the index of the new piece. */
    int addOverride (int track, double start, double end, bool keep);
    /** While dragging an edge or a piece: change a piece already added. */
    void updateOverride (int track, int index, double start, double end, bool keep);
    /** Right click: forget the hand edits under this moment (back to automatic). */
    bool removeOverridesAt (int track, double seconds);
    /** Double click: a sounding stretch is silenced, a silent one sounds. */
    void toggleRunAt (int track, double seconds);

    /** DESHACER / REHACER. Call beginEdit() before a hand edit starts. */
    void beginEdit();
    /** The edit started with beginEdit() changed nothing: forget it. */
    void cancelEdit() { if (! undoStack.empty()) undoStack.pop_back(); }
    bool canUndo() const noexcept { return ! undoStack.empty(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    void undo();
    void redo();

    /** EXPORTAR: writes every track (same length as the original) to a new folder. */
    void exportAll();
    bool isExporting() const noexcept { return exporting.load(); }
    float getExportProgress() const noexcept { return exportProgress.load(); }
    /** The exported files, when they match what is on screen (empty otherwise). */
    juce::StringArray getExportedFiles() const;
    bool isExportCurrent() const noexcept { return exportCurrent; }
    juce::File getExportFolder() const noexcept { return exportFolder; }
    static juce::File dataFolder();

    /** Listening inside the plugin (Cmd + click), with Ableton stopped: every track mixed,
        already cleaned, from that moment (about 30 seconds). */
    void startPreview (double seconds);
    void stopPreview();
    bool isPreviewing() const noexcept { return previewOn.load() || previewLoading.load(); }
    /** Where the preview is, in seconds (-1 when not playing). */
    double getPreviewSeconds() const noexcept;

    /** Where the song is (for the playhead line and the bar numbers). */
    struct SongPosition { juce::int64 samples = 0; bool playing = false; double bpm = 0.0; int num = 4, den = 4; double rate = 44100.0; };
    SongPosition getSongPosition() const noexcept
    {
        SongPosition p;
        p.samples = songPos.load(); p.playing = songPlaying.load(); p.bpm = songBpm.load();
        p.num = songNum.load(); p.den = songDen.load(); p.rate = currentRate;
        return p;
    }

    float getOutputLevel (int channel) const noexcept { return outMeter[juce::jlimit (0, 1, channel)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }

    CleanEngine::Settings currentSettings() const;
    juce::AudioProcessorValueTreeState apvts;

    /** For the tests: wait for analysis / export (pumping nothing; call from a test thread loop). */
    void recomputeNow() { handleAsyncUpdate(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void parameterChanged (const juce::String&, float) override;
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override;
    void handleAsyncUpdate() override;
    void recompute();
    void touched();
    void analyseTrack (int uid);
    void loadTrack (const juce::File&, bool captured, juce::int64 origin);
    void timerCallback() override;
    void finishCapture();
    void freeChunks();
    void publishLive();
    Track* findTrack (int uid);

    std::vector<std::unique_ptr<Track>> tracks;
    int nextUid = 1;
    int generation = 0;
    juce::ThreadPool pool { 2 };
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

    static constexpr int numParams = 4;
    struct UndoState
    {
        float values[numParams] {};
        std::vector<std::pair<int, std::vector<CleanEngine::Override>>> overrides;
    };
    UndoState snapshot() const;
    void restore (const UndoState&);
    std::vector<UndoState> undoStack, redoStack;
    bool restoring = false;

    // Export
    std::atomic<bool> exporting { false };
    std::atomic<float> exportProgress { 0.0f };
    bool exportCurrent = false;
    juce::File exportFolder;
    std::unique_ptr<juce::Thread> exportThread;

    // Preview (audio thread reads it)
    std::unique_ptr<juce::AudioBuffer<float>> previewBuf;
    double previewStartSeconds = 0.0, previewRate = 44100.0;
    juce::SpinLock previewLock;
    std::atomic<bool> previewOn { false }, previewLoading { false };
    std::atomic<juce::int64> previewPos { 0 };
    std::unique_ptr<juce::Thread> previewThread;
    double currentRate = 44100.0;

    // Capture (the audio thread writes into chunks the message thread allocates ahead).
    static constexpr int maxChunks = 1200;             // 20 minutes
    std::array<std::atomic<float*>, (size_t) maxChunks> chunks {};
    std::vector<std::unique_ptr<float[]>> ownedChunks;
    int chunkLength = 48000, captureChannels = 2;
    std::atomic<Capture> capture { Capture::off };
    std::atomic<juce::int64> captureOrigin { 0 }, captureLength { 0 };
    std::atomic<bool> stopRequested { false };
    double captureRate = 0.0;
    std::vector<std::uint8_t> livePeaks;               // per 5 ms frame while recording
    int liveHop = 240;
    juce::int64 freeRunningPos = 0;

    // Live cleaning of a captured track (audio thread reads it).
    struct LiveCurve
    {
        std::vector<float> gain;
        int hop = 0;
        juce::int64 origin = 0, length = 0;
        double rate = 0.0;
    };
    std::unique_ptr<LiveCurve> live;
    juce::SpinLock liveLock;
    std::atomic<bool> liveReady { false };
    float lastLiveGain = 1.0f;

    std::atomic<juce::int64> songPos { 0 };
    std::atomic<bool> songPlaying { false };
    std::atomic<double> songBpm { 0.0 };
    std::atomic<int> songNum { 4 }, songDen { 4 };

    std::atomic<float> outMeter[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };

    juce::AudioFormatManager formats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanProcessor)
};
