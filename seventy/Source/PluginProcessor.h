// LACH Seventy — a drum machine with dry, compressed 60s/70s drums (funk, soul,
// indie), a groovebox sequencer, and tape / 70s compressor / tape delay / room.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "DrumSynth.h"
#include "Patterns.h"
#include "FX.h"

class SeventyProcessor : public juce::AudioProcessor, private juce::Thread
{
public:
    SeventyProcessor();
    ~SeventyProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LACH Seventy"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    static juce::String trackName (int t);
    /** The swing this track plays with (its own, or the global SWING), as a fraction of a 16th. */
    double trackSwing (int t) const;           // "BOMBO", "REDOBLANTE"...
    static juce::String pid (int track, const char* what) { return "t" + juce::String (track) + "_" + what; }

    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;
    seventy::Bank bank;

    // ---- editing (message thread) ----
    /** Changes a step, with undo. */
    void setStep (int pattern, int slot, int track, int step, const seventy::Step&, bool newTransaction = true);
    void setLength (int pattern, int slot, int track, int len);
    /** Writes many steps at once as one undo step (REPARTIR, borrar, pegar...). */
    void setSteps (const std::vector<std::pair<int, uint32_t>>& changes);
    void copySlot (int fromPattern, int fromSlot, int toPattern, int toSlot);
    void clearSlot (int pattern, int slot);

    int getEditPattern() const;
    int getEditSlot() const;
    void setEditPattern (int p);          // queues it if playing (switches at the end of the pattern)
    void setEditSlot (int s);
    void addToChain (int p);
    void clearChain();
    juce::Array<int> getChain() const;
    void requestFill() { fillRequested = true; }

    /** Plays a sound now (clicking a track name, the preview). */
    void audition (int track, int voice = 0, float velocity = 0.85f, bool colour = false);

    bool loadSample (int track, const juce::File&);
    void clearSample (int track);
    juce::String getSampleName (int track) const;
    std::vector<float> getSampleOverview (int track, int points) const;   // peak per point, 0..1
    double getSampleSeconds (int track) const;

    /** Writes the current pattern as a MIDI file (one note per hit, GM drum notes). */
    juce::File writePatternMidi() const;

    // ---- read by the interface ----
    float getOutputLevel (int ch) const noexcept { return outLevel[ch].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }
    /** strip = 0..7 one sound, masterStrip = the whole mix. */
    static constexpr int masterStrip = seventy::numTracks;
    static juce::String fxPrefix (int strip) { return strip >= masterStrip ? juce::String() : pid (strip, ""); }
    float getTapeVu (int strip) const { return vuTape[(size_t) juce::jlimit (0, masterStrip, strip)].load(); }
    float getCompGr (int strip) const { return grComp[(size_t) juce::jlimit (0, masterStrip, strip)].load(); }
    float getDelayVu (int strip) const { return vuDelay[(size_t) juce::jlimit (0, masterStrip, strip)].load(); }
    bool isRunning() const { return running.load(); }
    bool isInternalPlaying() const { return internalPlay.load(); }
    void setInternalPlaying (bool b) { internalPlay = b; }
    double getBpm() const { return bpm.load(); }
    bool hostIsPlaying() const { return hostPlaying.load(); }
    int getPlayingPattern() const { return playPattern.load(); }
    int getPlayingSlot() const { return playSlot.load(); }
    int getQueuedPattern() const { return queuedPattern.load(); }
    int getTrackStep (int t) const { return trackStep[(size_t) t].load(); }
    float getTrackFlash (int t) const { return trackFlash[(size_t) t].load(); }

    /** For the tests: render every sound now (normally a background thread does it). */
    void renderAllNow();
    /** For the tests: count of hits fired since the start, per track. */
    int getHitCount (int t) const { return hitCount[(size_t) t].load(); }

private:
    void run() override;   // background renderer
    bool renderDirty (bool all);
    seventy::SoundSettings soundSettings (int t) const;
    seventy::SampleSettings sampleSettings (int t) const;
    float p (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    float tp (int t, const char* what) const { return p (pid (t, what)); }

    void trigger (int track, int voice, bool colour, float gain, int offset);
    void scheduleBlock (double p0, double p1, int numSamples, double samplesPer16);
    struct Cycle { int64_t start = 0; int pattern = 0, slot = 0, len = 16; int64_t patternStart = 0; int64_t count = 0; };
    void advanceCycle();
    void resync (int64_t step);

    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();

    // rendered sounds: [track][voice][colour]; audio reads the raw pointer
    struct Rendered
    {
        std::shared_ptr<const std::vector<float>> keep;
        std::atomic<const std::vector<float>*> ptr { nullptr };
        seventy::SoundSettings set;
        seventy::SampleSettings smp;
        int sampleVersion = -1;
        bool valid = false;
    };
    Rendered sounds[seventy::numTracks][seventy::numVoices][2];
    std::vector<std::pair<juce::uint32, std::shared_ptr<const std::vector<float>>>> graveyard;
    juce::CriticalSection renderLock;    // renderer vs. sample loading
    seventy::UserSample samples[seventy::numTracks];
    int sampleVersion[seventy::numTracks] {};
    std::atomic<double> renderRate { 0.0 };

    struct Voice
    {
        const std::vector<float>* buf = nullptr;
        int pos = 0, delay = 0, track = 0;
        float gain = 0.0f, choke = 1.0f;
        bool choking = false;
    };
    std::array<Voice, 64> voices;

    // audition requests from the interface
    juce::AbstractFifo auditionFifo { 64 };
    std::array<std::array<float, 4>, 64> auditionData {};

    // sequencer
    Cycle cur, prev;
    bool seqStarted = false;
    double lastP1 = -1.0;
    double internalPpq = 0.0;
    std::atomic<bool> internalPlay { false }, running { false }, hostPlaying { false }, fillRequested { false };
    std::atomic<int> editPattern { 0 }, editSlot { 0 }, playPattern { 0 }, playSlot { 0 }, queuedPattern { -1 };
    std::atomic<double> bpm { 100.0 };
    juce::CriticalSection chainLock;
    juce::Array<int> chain;
    int chainPos = 0;
    std::array<std::atomic<int>, seventy::numTracks> trackStep;
    std::array<std::atomic<float>, seventy::numTracks> trackFlash;
    std::array<std::atomic<int>, seventy::numTracks> hitCount;
    uint32_t seed = 12345;

    // per-track processing
    juce::AudioBuffer<float> trackBuf, stripBuf, roomIn, keyBuf;
    struct TrackFx { float holdVal = 0.0f, holdPhase = 0.0f; juce::SmoothedValue<float> gl, gr, dmg; };
    std::array<TrackFx, seventy::numTracks> tfx;
    /** A full effects chain: tape delay, room, compressor 70s, tape. One per sound + the master. */
    struct Strip
    {
        seventy::TapeStage tape;
        seventy::Comp70 comp;
        seventy::TapeDelay delay;
        seventy::Room room;
        bool idle = true;      // nothing in and nothing left ringing: skipped (saves CPU)
    };
    std::array<Strip, seventy::numTracks + 1> strips;
    void processStrip (int strip, float* l, float* r, const float* monoIn, int n);

    std::atomic<float> outLevel[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };
    std::array<std::atomic<float>, seventy::numTracks + 1> vuTape, grComp, vuDelay;
    double sr = 48000.0;
    int blockSize = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeventyProcessor)
};
