#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "LevelEngine.h"
#include "MirrorEngine.h"

/** LACH Mirror: realistic doubles of a take (voice or guitar), not a chorus.

    Capture like the other LACH plugins: CAPTURAR, play the song, stop (or drop a WAV).
    The take is analysed (breaths, "s" sounds) and two or four doubles are rendered offline
    (MirrorEngine). From then on, when the song plays, the plugin plays the doubles at the
    same spot: one hard left, one hard right, nothing in the centre (SALIDA mode). */
class MirrorProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    MirrorProcessor();
    ~MirrorProcessor() override;

    enum class Stage { empty, armed, capturing, analysing, loading, locating, ready, failed };

    //==============================================================================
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

    //==============================================================================
    // Buttons (message thread).
    void startCapture();   // CAPTURAR: recording starts with the next PLAY
    void stopCapture();    // DETENER: stop now and analyse
    void clearAll();       // BORRAR
    /** CARGAR VOZ / drag and drop: analyse a whole audio file at once (no need to play the
        song). When the song plays, the plugin finds by itself where the file sits. */
    void loadFile (const juce::File&);
    static bool isAudioFile (const juce::String& path);
    /** Why the last load failed: 0 none, 1 could not read the file, 2 no voice found. */
    int getLoadError() const noexcept { return loadError.load(); }
    /** Seconds of song heard so far while looking for where the loaded voice sits. */
    double getLocateSeconds() const noexcept;

    // Editing breaths on the screen (message thread). index = segment index.
    void setBreathOffset (int segment, float db);
    void toggleBreath (int segment);   // breath <-> voice, for a wrong guess
    bool splitSegment (int segment, int frame); // scissors: cut one piece in two at this frame
    /** Pieces of the voice by hand: the piece under a frame (made from its phrase if 'create'),
        a cut in the voice at a frame (Alt + click on the yellow), and removing a piece. */
    int voicePieceAt (int frame, bool create);
    bool cutVoice (int frame);
    /** A piece chosen by dragging across the wave: exactly [start, end). Pieces it overlaps are trimmed. */
    int addVoicePiece (int start, int end);
    void removeSegment (int segment);
    void resetBreath (int segment);

    /** Listening inside the plugin (Cmd + click), while Ableton is stopped: plays the voice
        from that point, leveled and with every edit, without moving Ableton's cursor. */
    void startPreview (int frame);
    void stopPreview();
    bool isPreviewing() const noexcept { return previewOn.load() || previewLoading.load(); }
    /** Where the preview is, in samples from the start of the take (-1 when not playing). */
    juce::int64 getPreviewPosition() const noexcept { return previewOn.load() ? previewPos.load() : -1; }

    /** DESHACER / REHACER: every knob move and every breath edit (message thread only). */
    bool canUndo() const noexcept { return ! undoStack.empty() || ! pendingIsCommitted(); }
    bool canRedo() const noexcept { return ! redoStack.empty(); }
    void undo();
    void redo();

    /** The doubles: being prepared (analysis + render), and how far along. */
    bool isRendering() const noexcept { return renderBusy.load(); }
    double getRenderProgress() const noexcept { return renderProgress.load(); }
    int getRenderPhase() const noexcept { return renderPhase.load(); } // 1 analysing voice, 2 making doubles
    bool hasDubs() const noexcept { return dubsReady.load(); }
    /** NUEVA TOMA: another random performance for the doubles. */
    void newTake();
    MirrorEngine::Settings mirrorSettings() const;
    /** Mixer gain of a channel (0 ORIGINAL, 1 DOBLE L, 2 DOBLE R) after mute / solo. */
    float channelGain (int c) const noexcept;

    Stage getStage() const noexcept { return stage.load(); }
    double getProgress() const noexcept { return progress.load(); }
    bool isHostPlaying() const noexcept { return hostPlaying.load(); }
    juce::int64 getPlayPosition() const noexcept { return lastTimelinePos.load(); }
    juce::int64 getCaptureOrigin() const noexcept { return captureOrigin.load(); }
    juce::int64 getCaptureLength() const noexcept { return captureLength.load(); }
    double getCaptureRate() const noexcept { return captureRate; }
    float getInputLevel() const noexcept { return inMeter.load(); }
    /** Output peak per side (linear, decays), and whether it went over 0 dBFS (stays lit until reset). */
    float getOutputLevel (int channel) const noexcept { return outMeter[juce::jlimit (0, 1, channel)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }
    /** Current volume change being applied (dB), for the meter. */
    float getCurrentGainDb() const noexcept { return currentGainDb.load(); }

    /** What the screen draws. */
    struct Display
    {
        int hop = 0;
        double sampleRate = 0.0;
        juce::int64 length = 0, origin = 0;
        std::vector<std::uint8_t> peak, kind;
        std::vector<std::uint8_t> ess;   // 1 where an "s" is being moved by ESES (empty when ESES is 0)
        std::vector<float> curveDb;
        std::vector<LevelEngine::Segment> segments;
        std::vector<std::uint8_t> peakL, peakR; // doubles, per frame (empty until ready)
        std::vector<float> srcL, srcR;          // per frame: which frame of the take each side sings
    };
    /** Fills 'd' and returns true if anything changed since 'generation'. */
    bool getDisplay (Display& d, int& generation) const;
    int getGeneration() const noexcept { return generation.load(); }

    /** Waveform while recording (one value per 5 ms frame). */
    int copyLivePeaks (std::vector<std::uint8_t>& dest) const;

    juce::File getExportFile() const;
    bool isExportReady() const noexcept { return exportReady.load(); }
    static juce::File dataFolder();

    juce::AudioProcessorValueTreeState apvts;

    /** For the tests. */
    bool waitUntilIdle (int timeoutMs);
    void runBackgroundNow() { timerCallback(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void process (juce::AudioBuffer<float>&, juce::MidiBuffer&);
    void applyOriginalOnly (juce::AudioBuffer<float>&, int numCh);
    void timerCallback() override;
    void cancelBackgroundWork();
    void launchAnalysis();
    void launchExport();
    void launchRender();
    void rebuildCurve();
    void ensureChunks (juce::int64 upToSample);
    void collectLocateFrames();
    void launchLocate();
    float* chunkForWriting (juce::int64 chunkIndex);
    void freeChunks();
    LevelEngine::Settings currentSettings() const;
    void markEdited();

    static constexpr int chunkSeconds = 1, maxChunks = 600; // up to 10 minutes

    // Capture, written by the audio thread into blocks allocated ahead by the message thread.
    std::array<std::atomic<float*>, (size_t) maxChunks> chunks {};
    std::vector<std::unique_ptr<float[]>> ownedChunks;
    std::mutex chunkMutex;
    int chunkLength = 48000;               // samples per channel in one chunk
    std::atomic<int> capturedChannels { 1 };
    std::vector<std::uint8_t> livePeaks;   // per frame, while recording
    std::atomic<int> liveHop { 240 };

    std::atomic<juce::int64> captureOrigin { 0 }, captureLength { 0 }, lastTimelinePos { 0 };
    std::atomic<Stage> stage { Stage::empty };
    std::atomic<bool> hostPlaying { false };
    std::atomic<float> inMeter { 0.0f }, currentGainDb { 0.0f };
    std::atomic<float> outMeter[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };
    std::atomic<double> progress { 0.0 };
    double currentRate = 44100.0, captureRate = 0.0;
    juce::int64 freeRunningPos = 0;

    // The analysis (message thread + worker) and the curve the audio thread reads.
    LevelEngine::Analysis analysis;
    int analysisId = 0; // changes whenever a new take replaces the analysis

    struct UndoState
    {
        float values[20] {};
        std::vector<LevelEngine::Segment> segments;
        int analysisId = 0;
        bool sameAs (const UndoState&) const noexcept;
    };
    UndoState captureUndoState() const;
    void applyUndoState (const UndoState&);
    void trackHistory();
    void commitPendingKnobs();
    bool pendingIsCommitted() const noexcept { return ! haveCommitted || seen.sameAs (committed); }
    std::vector<UndoState> undoStack, redoStack;
    UndoState committed, seen;
    bool haveCommitted = false;
    juce::uint32 seenSince = 0;
    mutable juce::CriticalSection analysisLock;
    struct Curve
    {
        std::vector<float> db, lin;
        int hop = 0;
        juce::int64 length = 0;
    };
    std::unique_ptr<Curve> curve;
    // Preview (Cmd + click): the take read from its WAV in Capturas, at the song's rate.
    std::unique_ptr<juce::AudioBuffer<float>> previewBuf;
    juce::String previewId;                  // which take previewBuf holds
    mutable juce::SpinLock previewLock;
    std::atomic<bool> previewOn { false }, previewLoading { false };
    std::atomic<juce::int64> previewPos { 0 }, previewStartAt { -1 };
    float previewFade = 0.0f;                // audio thread: 5 ms fade in/out (no clicks)
    mutable juce::SpinLock curveLock;
    std::atomic<int> generation { 0 };

    // Finding where a loaded file sits in the song: the audio thread sends the loudness of
    // every 5 ms of the song (frame = song position / hop), the message thread matches it.
    static constexpr int locFifoSize = 8192;
    juce::AbstractFifo locFifo { locFifoSize };
    std::array<juce::int64, (size_t) locFifoSize> locFrame {};
    std::array<float, (size_t) locFifoSize> locDb {};
    juce::int64 locCurFrame = -1;     // audio thread
    double locAcc = 0.0;              // audio thread
    int locCount = 0;                 // audio thread
    std::vector<float> fileEnv;       // loudness of the loaded file per frame
    std::vector<float> liveEnv;       // message thread
    juce::int64 liveStart = -1;
    std::atomic<int> liveFrames { 0 };
    int lastLocateTry = 0;
    std::atomic<int> loadError { 0 };
    bool curveDirty = false;
    float lastBreath = -99.0f, lastEss = -99.0f;

    // The doubles (audio thread reads them under dubLock).
    struct Dubs
    {
        MirrorEngine::Result res;
        std::vector<std::uint8_t> peakL, peakR;
        juce::int64 length = 0;
    };
    std::shared_ptr<Dubs> dubs;
    mutable juce::SpinLock dubLock;
    std::vector<float> take;           // the take, mono (worker / message thread only)
    double takeRate = 0.0;
    MirrorEngine::Model model;         // voice analysis (worker only)
    juce::String modelId;
    MirrorEngine::Settings renderedSettings, pendingSettings;
    bool haveRendered = false;
    juce::uint32 settingsChangedAt = 0;
    std::atomic<bool> renderBusy { false }, dubsReady { false };
    std::atomic<double> renderProgress { 0.0 };
    std::atomic<int> renderPhase { 0 };

    juce::ThreadPool pool { 1 };
    LevelEngine::CancelFlag cancelFlag { false };
    std::atomic<bool> busy { false }, wantAnalyse { false }, exportReady { false };
    int exportedGeneration = -1;
    juce::uint32 lastEditTime = 0;
    juce::String captureId;

    std::atomic<float>* breathParam = nullptr;
    std::atomic<float>* essParam = nullptr;
    std::atomic<float>* timingParam = nullptr;
    std::atomic<float>* pitchParam = nullptr;
    std::atomic<float>* vibratoParam = nullptr;
    std::atomic<float>* variParam = nullptr;
    std::atomic<float>* formantParam = nullptr;
    std::atomic<float>* widthParam = nullptr;
    std::atomic<float>* sourceParam = nullptr;
    std::atomic<float>* voicesParam = nullptr;
    std::atomic<float>* seedParam = nullptr;
    // Mixer: ORIGINAL, DOBLE L, DOBLE R (volume, mute, solo).
    std::atomic<float>* volParam[3] {};
    std::atomic<float>* muteParam[3] {};
    std::atomic<float>* soloParam[3] {};
    juce::LinearSmoothedValue<float> chanSmooth[3], widthSmooth;


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorProcessor)
};
