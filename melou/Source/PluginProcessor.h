#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "Theory.h"
#include "Synth.h"
#include "Presets.h"
#include "StrumEngine.h"

/** LACH Melou: a synth for melodies, basses and textures. Keys can follow the song's key,
    and the arpeggiator builds the chord of the note you hold from the key (with 7, 9, 11, 13).
    Played and arpeggiated notes also go out as MIDI, and the arpeggio can be dragged into the DAW. */
class MelouProcessor : public juce::AudioProcessor
{
public:
    MelouProcessor();
    ~MelouProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    //==========================================================================
    // From the interface (thread safe)
    void uiNoteOn (int note, float velocity = 0.8f);
    void uiNoteOff (int note);
    void uiPitchBend (float minus1to1);
    void uiModWheel (float zeroTo1);
    float getBend() const noexcept { return bendShown.load(); }
    float getModWheel() const noexcept { return modShown.load(); }

    // What is sounding, for the screen
    bool isNoteOn (int note) const noexcept;
    /** Root of the arpeggio being played (or last played), -1 if none. */
    int getArpRoot() const noexcept { return arpRootShown.load(); }

    float getOutputLevel (int ch) const noexcept { return outMeter[juce::jlimit (0, 1, ch)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }

    /** Stereo image: recent (left, right) pairs for the screen, and the correlation (-1..+1). */
    int readScope (float* left, float* right, int maxPoints);
    float getCorrelation() const noexcept { return correlation.load(); }

    //==========================================================================
    int getKey() const;
    int getScale() const;
    int getTensions() const;
    /** The arpeggio chord on a note, with the current key and tension buttons. */
    Theory::ArpChord chordFor (int rootNote) const;
    /** True in POLI: the arpeggio builds the chord (with tensions) from one note.
        In MONO it just uses the notes you hold, as you play them. */
    bool arpBuildsChord() const;
    /** ACORDE: one key plays the whole chord (with tensions) of the key, sustained, no rhythm.
        Only in POLI with the arpeggiator off (it works with the strum). */
    bool chordActive() const;
    /** The notes the arpeggio uses: the chord in POLI, the held notes in MONO (safe from the UI). */
    Theory::ArpChord arpNotesFor (int rootNote) const;

    /** Arpeggio speeds: 0 half, 1 half triplet, 2 quarter, 3 quarter triplet, 4 eighth, 5 eighth triplet,
        6 sixteenth, 7 sixteenth triplet, 8 thirty-second. */
    static juce::StringArray rateNames();
    static double rateBeats (int index);
    static constexpr int numRates = 9;

    /** Strum (rasgueo): sync speeds, their length in beats, direction names. */
    static juce::StringArray strumSyncNames();
    static double strumSyncBeats (int index);
    static juce::StringArray strumDirNames();
    /** Current strum settings (time from first to last note in ms at the given tempo). */
    strum::Settings strumSettings (double bpm) const;
    /** Strum applies in POLI: to chords you play (arpeggiator off) and to RITMO steps. */
    bool strumActive() const;

    /** Writes 2 bars of the current arpeggio as a MIDI file, for drag & drop. */
    juce::File writeArpMidi() const;

    //==========================================================================
    // Presets
    juce::StringArray presetNames() const;
    int numFactoryPresets() const { return (int) Presets::factory().size(); }
    void loadPreset (int index);
    bool saveUserPreset (const juce::String& name);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "").toString(); }
    int getPresetIndex() const;
    //==========================================================================
    /** Undo / redo for everything you change on the plugin (message thread only).
        The editor calls historyTick about 30 times a second; a change is saved as one step
        once the knobs stop moving, but only if it came from the user touching the plugin
        (DAW automation doesn't fill the history). */
    void historyTick (bool userTouchedRecently);
    bool undo();
    bool redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    bool historyPending() const { return ! committed.values.empty() && lastSeen != committed.values; }

    /** Sets the sound parameters (anything not listed goes back to its default). */
    void applyValues (const std::vector<std::pair<juce::String, float>>&);

private:
    struct Snap { std::vector<float> values; juce::String presetName; };
    std::vector<float> snapshot() const;
    void restore (const Snap&);
    std::vector<Snap> undoStack, redoStack;
    Snap committed;
    std::vector<float> lastSeen;
    int stableTicks = 0;
    bool changeFromUser = false;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParams();
    juce::Array<juce::File> userPresetFiles() const;

    void keyDown (int note, float vel, int offset, juce::MidiBuffer& out);
    void keyUp (int note, int offset, juce::MidiBuffer& out);
    void playNote (int note, float vel, int offset, juce::MidiBuffer& out);
    void stopNote (int note, int offset, juce::MidiBuffer& out);
    void stopEverything (int offset, juce::MidiBuffer& out);

    // Arpeggiator
    void arpStep (int offset, double stepSamples, juce::MidiBuffer& out);
    void fireArpOffs (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out);
    double arpStepSamples (double bpm) const;
    bool arpRunning() const { return arpOnNow && numHeld > 0; }

    struct Held { int key; int played; float vel; };
    std::array<Held, 32> held {};
    int numHeld = 0;
    Theory::ArpChord heldNotes() const;              // held notes, low to high, no repeats (audio thread)
    void updateHeldShown();
    std::array<std::atomic<int>, 8> heldShown {};
    std::atomic<int> heldShownCount { 0 };
    strum::Engine strummer;
    struct KeyChord { int count = 0; std::array<int, 8> notes {}; };
    std::array<KeyChord, 128> chordOf {};            // ACORDE: the chord each key started
    std::array<int, 128> chordRef {};                // how many held chords use each note
    bool chordNow = false;
    void expandChords (juce::MidiBuffer& in, int numSamples);
    void clearChords();
    struct ArpOn { juce::int64 time, offTime; int note; float vel; };
    std::array<ArpOn, 64> arpOns {};                 // strummed RITMO notes still waiting to start
    int numArpOns = 0;
    bool strumNextUp = true;
    void fireArpOns (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out);
    struct ArpOff { juce::int64 time; int note; };
    std::array<ArpOff, 64> arpOffs {};
    int numArpOffs = 0, arpIndex = 0, arpParity = 0;
    juce::int64 arpNextTime = -1, clock = 0;
    bool arpOnNow = false, hostPlaying = false, monoNow = true;
    std::array<int, 128> noteCount {};
    juce::Random rng;

    Sound::Synth synth;
    Sound::Effects fx;
    Sound::Params sp;
    Sound::FxParams fp;
    juce::MidiMessageCollector uiQueue;
    double sr = 44100.0;
    float bend = 0.0f, mod = 0.0f;

    // For the screen
    std::atomic<juce::uint64> soundingLo { 0 }, soundingHi { 0 };
    std::atomic<int> arpRootShown { -1 };
    std::atomic<float> outMeter[2] { { 0.0f }, { 0.0f } }, correlation { 1.0f }, bendShown { 0.0f }, modShown { 0.0f };
    std::atomic<bool> clipped { false };
    juce::AbstractFifo scopeFifo { 2048 };
    std::array<float, 2048> scopeL {}, scopeR {};
    double sLL = 0.0, sRR = 0.0, sLR = 0.0;
    int scopeDecim = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MelouProcessor)
};
