#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "AlignEngine.h"
#include <mutex>

/** LACH Background (ex Pimp My Background): lines up a vocal double (the "dub", on the track's own input) with a
    guide vocal.

    Where the guide comes from: put another copy of the plugin on the guide track and set
    it to GUIA. Copies of a plugin live in the same program inside the host, so the GUIA
    copy records the guide against the song timeline and the DOBLE copies read it from
    there directly: no sidechain routing needed (a sidechain input still works if used).

    Hosts without ARA (Ableton Live) can't hand the plugin the audio clips, so it works
    by capture: press CAPTURAR, play the song section, stop. The plugin has recorded both
    voices against the song timeline, aligns the dub to the guide in the background, and
    from then on plays the aligned dub in place of the track, locked to the timeline. */
class VoxSyncProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    VoxSyncProcessor();
    ~VoxSyncProcessor() override;

    enum class Stage { empty, armed, capturing, locating, waitingGuide, analysing, ready, failed };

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
    // Buttons on the interface (message thread).
    void startCapture();     // CAPTURAR: arms, recording starts with the next PLAY
    void stopCapture();      // DETENER: stop now and align what was recorded
    void realign();          // ALINEAR: analyse the captured takes again
    void clearAll();         // BORRAR

    /** Instead of capturing: load a consolidated clip of this track (Cmd+J in Ableton).
        On the next PLAY the plugin listens a few seconds, finds where the clip sits in the
        song and from then on treats it like a capture. Works in GUIA and DOBLE mode.
        Returns an empty string, or why the file could not be used. */
    juce::String loadAudioFile (const juce::File& file);
    static bool isAudioFileName (const juce::String& path);
    /** A loaded file is waiting to be found in the song (GUIA or DOBLE). */
    bool isLocatingFile() const noexcept { return locatingActive.load(); }
    /** Seconds heard so far while looking for the file's place. */
    double getLocateHeardSeconds() const noexcept { return (double) listenCount.load() / juce::jmax (1.0, currentRate); }
    juce::String getLoadedFileName() const { return loadedFileName; }
    /** GUIA mode: the loaded guide file was found in the song. */
    bool isGuideFileLocated() const noexcept { return guideFileLocated.load(); }
    /** GUIA mode: a dropped guide is shown at the start of the song until PLAY finds its place. */
    bool isGuideProvisional() const noexcept { return provisionalOrigin.load() >= 0; }
    /** GUIA mode, CAPTURAR: forget the guide and record it again from the next PLAY. */
    void restartGuide();
    /** GUIA mode: the guide was saved to disk and comes back with the song (no new capture). */
    bool isGuideSaved() const noexcept { return guideFileId.isNotEmpty() && ! guideDirty.load(); }
    /** Fraction (0..1) of a timeline range that a GUIA copy has recorded. With 'mask'
        (peaks of the double, relative to start), only the parts where the double sings count. */
    static double sharedGuideCoverage (juce::int64 start, juce::int64 length, double rate,
                                       const std::vector<float>* mask = nullptr);

    Stage getStage() const noexcept { return stage.load(); }
    double getProgress() const noexcept { return progress.load(); }
    double getSampleRateUsed() const noexcept { return captureRate; }
    juce::int64 getCaptureLength() const noexcept { return captureLength.load(); }
    juce::int64 getCaptureOrigin() const noexcept { return captureOrigin.load(); }
    juce::int64 getPlayPosition() const noexcept { return lastTimelinePos.load(); }
    bool isHostPlaying() const noexcept { return hostPlaying.load(); }

    /** Ableton's bars: tempo, time signature and the beat position (in quarter notes) at
        getPlayPosition(). Used to draw bar numbers and the "COMPÁS 12 · 3" counter. */
    struct Musical { double bpm = 120.0, ppq = 0.0; int num = 4, den = 4; bool known = false; };
    Musical getMusical() const noexcept
    {
        Musical m;
        m.bpm = hostBpm.load(); m.ppq = hostPpq.load(); m.num = sigNum.load(); m.den = sigDen.load(); m.known = musicalKnown.load();
        return m;
    }

    /** Level meters for the two inputs (0..1, decays). Shows whether the guide arrives. */
    float getGuideLevel() const noexcept { return guideMeter.load(); }
    float getDubLevel() const noexcept { return dubMeter.load(); }
    /** Output meter (peak per channel, decays) and whether the output went over 0 dB. */
    float getOutputLevel (int channel) const noexcept { return outMeter[juce::jlimit (0, 1, channel)].load(); }
    bool takeOutputClip() noexcept { return outClipped.exchange (false); }
    bool guideWasMissingDuringCapture() const noexcept { return missingGuide.load(); }

    /** GUIA (this track is the guide others follow) or DOBLE (this track gets aligned). */
    bool isGuideRole() const noexcept { return roleParam != nullptr && roleParam->load() > 0.5f; }
    /** Is there a copy of the plugin in GUIA mode somewhere in the song? */
    static bool sharedGuideAvailable() noexcept;
    static float sharedGuideLevel() noexcept;
    /** Why the last alignment failed: 0 none, 1 no guide found, 2 could not align. */
    int getFailReason() const noexcept { return failReason.load(); }
    /** In GUIA mode: seconds of the song recorded so far. */
    double getGuideRecordedSeconds() const noexcept;

    /** Waveform overview at 'peakResolution' samples per value. */
    static constexpr int peakResolution = 256;
    int copyPeaks (std::vector<float>& guide, std::vector<float>& dub, std::vector<float>& aligned) const;

    /** The aligned dub as a WAV file (mono, starts at the beginning of the song). */
    juce::File getExportFile() const;
    bool isExportReady() const noexcept { return exportReady.load(); }

    /** Goes up by one every time a new aligned version is ready. */
    int getRenderGeneration() const noexcept { return renderGeneration.load(); }

    static juce::File dataFolder();

    /** Undo / redo: knob, switch and role changes, and BORRAR (the take comes back). */
    juce::UndoManager undoManager { 30000, 30 };
    juce::AudioProcessorValueTreeState apvts;
    /** BORRAR that can be undone (the aligned take is kept on disk). */
    void clearAllUndoable();

    //==============================================================================
    // Pieces moved by hand (seconds of the take). Message thread only.
    std::vector<AlignEngine::ManualMove> getMoves() const;
    /** Moves the piece start..end by 'shift' seconds (+ = later), as one undoable step. */
    void addMove (double start, double end, double shift);
    /** Removes the hand moves that touch start..end (undoable). */
    void removeMovesIn (double start, double end);
    /** How far the hand moves shift the time 'seconds' (for drawing). */
    double manualShiftAt (double seconds) const;
    void setMovesUndoable (std::vector<AlignEngine::ManualMove> newMoves, const juce::String& name);

    //==============================================================================
    // Warp markers (like Ableton's): one on each syllable start of the aligned voice.
    // Dragging one stretches the audio on both sides of it. Message thread only.
    std::vector<AlignEngine::WarpPin> getPins() const;
    /** The markers of the last render (seconds of the take). */
    std::vector<AlignEngine::WarpMarker> getWarpMarkers() const;
    /** Which moment of the original take plays at 'outSec' now (seconds of the take). */
    double dubSecondsAt (double outSec) const;
    /** Pins the marker at 'dubSec' (of the original take) to 'outSec' of the song (undoable). */
    void setWarpPin (double dubSec, double outSec, const juce::String& undoName);
    /** Removes the pin nearest to 'dubSec' (within 'tolerance' seconds). Returns false if none. */
    bool removeWarpPin (double dubSec, double tolerance);

    //==============================================================================
    // Playlist: every copy of LACH Background in the song (copies share one process).
    /** All copies, in the order they were added. Message thread only. */
    static std::vector<VoxSyncProcessor*> allCopies();
    /** The track's name from the host (Ableton), or "PISTA n" if the host doesn't say. */
    juce::String getTrackLabel() const;
    juce::Colour getTrackColour() const;
    int getCopyNumber() const noexcept { return copyNumber; }
    void updateTrackProperties (const TrackProperties&) override;
    /** Any DOBLE copy waiting for PLAY or recording right now? */
    static bool anyCapturing();
    /** CAPTURAR TODAS: arm every DOBLE copy (or stop them all if they are recording).
        The GUIA copy always records by itself. Returns how many copies changed. */
    static int captureAll();
    /** ALINEAR TODAS: analyse every DOBLE copy that has a take again. */
    static int alignAll();

    /** For the tests: wait until background work has finished. */
    bool waitUntilIdle (int timeoutMs);
    void runBackgroundNow() { timerCallback(); }
    /** For the tests: one sample of the recorded guide (GUIA mode). */
    float testGuideSample (juce::int64 i) const { return i >= 0 && i < (juce::int64) guideCap.size() ? guideCap[(size_t) i] : 0.0f; }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void timerCallback() override;
    void ensureCapacity (double sr);
    void launchJob (bool analyse);
    void saveCapturesToDisk();
    void loadCapturesFromDisk (juce::String id, double rate, juce::int64 length);
    struct ClearAction;
    void rebuildInputPeaks (juce::int64 length);
    void cancelBackgroundWork();
    void updateRole();
    bool copyRecordedGuide (juce::int64 start, juce::int64 length, double rate, float* dest) const;
    static bool fetchSharedGuide (juce::int64 start, juce::int64 length, double rate, float* dest);
    double guideCoverage (juce::int64 start, juce::int64 length, double rate, const std::vector<float>* mask) const;
    void feedLocator (const float* const* ch, int numCh, int n, juce::int64 pos, bool playing);
    void launchLocate();
    void applyLocatedFile (juce::int64 origin);

    struct Rendered
    {
        std::shared_ptr<const std::vector<float>> audio; // shared so the WAV export can read it unlocked
        std::vector<float> peaks;
    };

    // Capture: mono sums of the guide (sidechain) and the dub (main input), indexed by
    // position on the song timeline relative to captureOrigin.
    std::vector<float> guideCap, dubCap, guidePeaks, dubPeaks;
    std::atomic<juce::int64> captureLength { 0 }, captureOrigin { 0 }, lastTimelinePos { 0 };
    std::atomic<Stage> stage { Stage::empty };
    std::atomic<bool> hostPlaying { false }, missingGuide { false }, musicalKnown { false };
    std::atomic<double> hostBpm { 120.0 }, hostPpq { 0.0 };
    std::atomic<int> sigNum { 4 }, sigDen { 4 };
    std::atomic<float> guideMeter { 0.0f }, dubMeter { 0.0f };
    std::atomic<float> outMeter[2] { 0.0f, 0.0f };
    std::atomic<bool> outClipped { false };
    std::atomic<double> progress { 0.0 };
    double currentRate = 44100.0, captureRate = 0.0;
    juce::int64 freeRunningPos = 0;
    float guideSeenPeak = 0.0f;

    // Result, swapped in by the worker; the audio thread only try-locks it.
    std::unique_ptr<Rendered> rendered;
    mutable juce::SpinLock renderLock;

    // Background work.
    /** Waits until fewer than two alignments run in the whole process (or cancelled). */
    struct HeavySlot
    {
        explicit HeavySlot (const std::atomic<bool>& cancel);
        ~HeavySlot();
        bool held = false;
    };
    // Background work at low priority so Ableton and the Mac stay smooth while it aligns.
    juce::ThreadPool pool { 1, juce::Thread::osDefaultStackSize, juce::Thread::Priority::low };
    AlignEngine::CancelFlag cancelFlag { false };
    std::atomic<bool> busy { false }, wantAnalyse { false }, exportReady { false };
    std::atomic<int> renderGeneration { 0 };
    AlignEngine::Path path;          // only touched by the worker (or when idle)
    float lastStrength = -1.0f, lastFlex = -1.0f, lastMode = -1.0f;
    std::vector<AlignEngine::ManualMove> moves;   // message thread; the job takes a copy
    mutable juce::SpinLock movesLock;
    std::atomic<int> movesVersion { 0 };
    int lastMovesVersion = 0;
    struct MovesAction;
    void setMoves (std::vector<AlignEngine::ManualMove>);
    std::vector<AlignEngine::WarpPin> pins;       // guarded by movesLock, like moves
    void setPins (std::vector<AlignEngine::WarpPin>);
    void setEditsUndoable (std::vector<AlignEngine::ManualMove> newMoves, std::vector<AlignEngine::WarpPin> newPins, const juce::String& name);
    // Last render's time map and markers, for the screen.
    std::vector<double> shownMap;
    std::vector<AlignEngine::WarpMarker> shownMarkers;
    int shownHop = 0;
    double shownRate = 0.0;
    mutable juce::SpinLock shownLock;
    juce::String captureId;

    std::atomic<float>* strengthParam = nullptr;
    std::atomic<float>* flexParam = nullptr;
    std::atomic<float>* outputParam = nullptr;
    std::atomic<float>* listenParam = nullptr;
    std::atomic<float>* roleParam = nullptr;
    std::atomic<float>* modeParam = nullptr;
    std::atomic<bool> guideBuffersReady { false }, registeredAsGuide { false }, usedSidechain { false };
    std::atomic<juce::int64> guideRecorded { 0 };
    std::atomic<int> failReason { 0 };
    juce::LinearSmoothedValue<float> outGain;

    // Loaded file (drag and drop) and finding it in the song.
    // GUIA: the guide is saved next to the captures and restored with the song, so it does not
    // have to be played again every time the song is opened.
    juce::String guideFileId, pendingGuideId, pendingGuideCovered;
    std::atomic<bool> guideDirty { false };
    std::atomic<juce::int64> provisionalOrigin { -1 };   // dropped guide not yet confirmed by PLAY
    int stoppedTicks = 0;
    std::mutex guideFileLock;
    juce::File guideFileFor (const juce::String& id) const;
    bool writeGuideFile();                 // any thread; false if there was nothing to write
    void saveGuideSoon();
    void restoreGuideFromDisk();
    juce::String coveredRanges() const;
    void placeGuideFile (juce::int64 origin, bool confirmed);
    void findGuideFileInRecording();
    void rebuildGuidePeaks (juce::int64 from, juce::int64 to);
    std::vector<float> fileClip, fileEnv;         // mono, at currentRate
    juce::String loadedFileName;
    std::vector<float> listenBuf;                 // what the track played, contiguous
    juce::SpinLock listenLock;
    std::atomic<int> listenCount { 0 }, listenGen { 0 };
    std::atomic<juce::int64> listenStart { 0 }, listenNext { -1 };
    std::atomic<bool> locatingActive { false }, resetListen { false }, guideFileLocated { false };
    int lastLocateTry = 0;
    std::vector<uint8_t> guideCovered;            // GUIA: which peak blocks were recorded

    int copyNumber = 0;
    juce::String trackName;
    juce::Colour trackColour;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxSyncProcessor)
};
