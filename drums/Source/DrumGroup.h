#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <mutex>
#include "DrumEngine.h"

class DrumsProcessor;

/** All the copies of Pimp My Drums in the song, together. Copies of a plugin share one
    program inside the host, so this single object connects them: it knows every track,
    runs ALINEAR for the whole kit, and hands every copy the same edit map. */
class DrumGroup
{
public:
    static DrumGroup& get();

    enum class Stage { idle, analysing, ready, failed };
    enum class Fail { none, noGuide, nothingRecorded, noTempo, noHits };

    // Membership (constructor / destructor of each copy).
    void add (DrumsProcessor*);
    void remove (DrumsProcessor*);
    int nextTrackNumber() { return ++trackCounter; }

    /** The tracks, in the order they were created. Message thread. */
    std::vector<DrumsProcessor*> getMembers();
    int size();

    // Song tempo, reported by every copy while it plays.
    void reportTempo (double bpm, double ppq, juce::int64 sample, double sampleRate);
    bool tempoKnown() const noexcept { return haveTempo.load(); }
    double getBpm() const noexcept { return bpm.load(); }
    DrumEngine::Grid currentGrid() const;

    // Settings shared by the whole kit.
    void setAmount (float percent);              // CUÁNTO, 0..100
    float getAmount() const noexcept { return amount.load(); }
    void setDivision (int division);             // 4, 8, 16 or 32
    int getDivision() const noexcept { return division.load(); }
    void setFeel (int feel);                     // 0 recto, 1 tresillo, 2 auto
    /** Move one hit by hand (dragging its arrow): every track follows. key = Hit::onset. */
    void setManualTarget (juce::int64 key, juce::int64 target);
    void clearManualTarget (juce::int64 key);    // back to automatic
    int getFeel() const noexcept { return feel.load(); }

    // DESHACER / REHACER (CUÁNTO, grid, feel, hand-moved hits and ALINEAR itself).
    void pushUndo();                             // call before a change
    bool undo();
    bool redo();
    bool canUndo() const;
    bool canRedo() const;

    // ALINEAR, export, state.
    void align();
    void exportWavs();
    Stage getStage() const noexcept { return stage.load(); }
    Fail getFail() const noexcept { return fail.load(); }
    double getProgress() const noexcept { return progress.load(); }
    bool isBusy() const noexcept { return busy.load(); }
    bool isExporting() const noexcept { return exporting.load(); }
    juce::File getLastExportFolder() const;
    int getGeneration() const noexcept { return generation.load(); }

    std::shared_ptr<const DrumEngine::EditMap> getMap() const;

    /** Message thread, ~10 times a second (from any copy): re-renders when CUÁNTO or the
        grid changed, frees old maps. */
    void tick();

    /** Saved with every copy so the edit survives closing the song. */
    void writeState (juce::XmlElement&) const;
    void restoreState (const juce::XmlElement&);
    juce::String getSessionId() const;
    juce::File captureFileFor (const juce::String& sessionId, const juce::String& uid) const;
    /** A copy finished loading its saved recording: give it the map. */
    void trackLoaded (DrumsProcessor*);
    void loadCaptureInBackground (DrumsProcessor*, juce::String sessionId);

    /** For the tests: wait for the background work. */
    bool waitUntilIdle (int timeoutMs);
    /** For the tests: forget everything. */
    void resetForTests();

    /** Phase meter: correlation of one track with the reference track over the last
        ~0.35 s, for what plays now (out) and for the original recording (orig). */
    struct PhaseReading { bool valid = false; float out = 0.0f, orig = 0.0f; };
    PhaseReading measurePhase (DrumsProcessor& track, DrumsProcessor& reference);
    DrumsProcessor* referenceTrack();

private:
    DrumGroup() = default;
    void launchRebuild();
    void publish (std::shared_ptr<const DrumEngine::EditMap>);
    void installOn (DrumsProcessor*, std::shared_ptr<const DrumEngine::EditMap>);

    std::mutex lock;                      // members
    std::vector<DrumsProcessor*> members;
    std::atomic<int> trackCounter { 0 };

    std::atomic<bool> haveTempo { false };
    std::atomic<double> bpm { 120.0 }, anchorPpq { 0.0 }, rate { 44100.0 };
    std::atomic<juce::int64> anchorSample { 0 };

    std::atomic<float> amount { 100.0f };
    std::atomic<int> division { 16 }, feel { 0 };

    std::atomic<Stage> stage { Stage::idle };
    std::atomic<Fail> fail { Fail::none };
    std::atomic<double> progress { 0.0 };
    std::atomic<bool> busy { false }, exporting { false };
    std::atomic<int> generation { 0 };

    // The result of the last ALINEAR (hits found), so CUÁNTO can re-render quickly.
    mutable std::mutex resultLock;
    std::vector<DrumEngine::Onset> onsets;
    DrumEngine::ManualTargets manual;            // under resultLock
    std::atomic<int> manualVersion { 0 };

    struct Snapshot
    {
        float amount = 100.0f;
        int division = 16, feel = 0;
        std::vector<DrumEngine::Onset> onsets;
        DrumEngine::ManualTargets manual;
        DrumEngine::Grid grid;
        juce::int64 regionStart = 0, regionEnd = 0;
        double regionRate = 0.0;
        juce::String sessionId;
    };
    Snapshot snapshot() const;
    void restore (const Snapshot&);
    mutable std::mutex undoLock;
    std::vector<Snapshot> undoStack, redoStack;
    std::atomic<bool> forceRebuild { false };
    DrumEngine::Grid grid;
    juce::int64 regionStart = 0, regionEnd = 0;
    double regionRate = 0.0;
    juce::String sessionId;
    std::shared_ptr<const DrumEngine::EditMap> map;
    juce::File lastExport;

    juce::ThreadPool pool { 1 };
};
