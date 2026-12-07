#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "Theory.h"
#include "Synth.h"
#include "Presets.h"

/** LACH Chords: play one note (or click a pad) and get a full chord that fits your key,
    with smooth voice leading, an automatic bass, genre progressions and its own warm synth.
    Chords also go out as MIDI (channel 1 = chords, channel 2 = bass), and the progression can
    be dragged into the DAW as a MIDI clip. */
class ChordsProcessor : public juce::AudioProcessor, private juce::ValueTree::Listener
{
public:
    ChordsProcessor();
    ~ChordsProcessor() override = default;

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

    std::array<std::atomic<int>, 8> cardEdit {};
    std::atomic<int> cardEditProg { -1 };
    void syncCardEdits();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& id) override
    {
        if (id.toString() == "cardEdits" || id.toString() == "cardEditsProg") syncCardEdits();
    }
public:
    juce::UndoManager undoManager;            // DESHACER / REHACER (declared before apvts)
    juce::AudioProcessorValueTreeState apvts;
    /** Starts a new undo step for a change made from code (preset, progression...). */
    void beginUndoStep() { undoManager.beginNewTransaction(); }

    //==========================================================================
    // From the interface (thread safe): press / release a pad, a piano key or a progression card.
    enum class Source { pad = 16, pianoKey = 15, card = 14 };
    void uiPress (Source, int value, float velocity = 0.8f);
    void uiRelease (Source, int value);

    // What is sounding now, for the screen.
    bool isChordNoteOn (int note) const noexcept;
    int getBassNote() const noexcept { return bassNoteShown.load(); }
    /** The chord last played: degree (0..6) or -1, its extra colours, and the progression step. */
    int getLastDegree() const noexcept { return lastDegree.load(); }
    int getLastExtraColours() const noexcept { return lastExtra.load(); }
    int getPlayingStep() const noexcept { return playingStep.load(); }

    float getOutputLevel (int ch) const noexcept { return outMeter[juce::jlimit (0, 1, ch)].load(); }
    bool hasClipped() const noexcept { return clipped.load(); }
    void resetClip() noexcept { clipped = false; }

    //==========================================================================
    // Settings helpers
    int getKey() const;
    int getScale() const;
    int getColours() const;            // colour buttons as Theory::Colour bits
    int getTypeOverride() const;
    /** The progression chosen by genre + number (index into Theory::library()). */
    int currentProgressionIndex() const;
    const Theory::Progression& currentProgression() const;
    /** Selects a progression (genre list position) and switches the scale to the one it's written in. */
    void selectProgression (int genre, int positionInGenre);
    Theory::Chord chordForStep (int step) const;
    /** Right click on a progression card: replace that chord. code 0 = original,
        1000 + degree = chord of the key, 2000 + table * 100 + index = Theory::alternatives(). Undoable. */
    void setCardEdit (int step, int code);
    int getCardEdit (int step) const;

    /** Writes the progression as a MIDI file (chords or bass) for drag & drop. */
    juce::File writeProgressionMidi (bool bassOnly) const;

    //==========================================================================
    // Presets
    juce::StringArray presetNames() const;          // factory first, then user presets
    int numFactoryPresets() const { return (int) Presets::factory().size(); }
    void loadPreset (int index);
    bool saveUserPreset (const juce::String& name);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "").toString(); }
    int getPresetIndex() const;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readParams();
    juce::Array<juce::File> userPresetFiles() const;
    void applyValues (const std::vector<std::pair<juce::String, float>>&);

    // Triggers: something pressed (a MIDI key, a pad, a card, the auto player) and the notes it plays.
    struct Trigger
    {
        bool active = false;
        int source = 0;                // (channel << 8) | value, or autoSource
        Theory::Voicing chord, bassV;
        bool arp = false;              // chord notes are played by the arpeggiator
        float vel = 0.8f;
    };
    struct ArpOff { juce::int64 time; int note; };
    struct Pending { juce::int64 time; int note; float vel; bool bass; int trigger; };

    void triggerOn (int sourceId, const Theory::Chord&, float velocity, int sampleOffset, juce::MidiBuffer& out);
    void triggerOff (int sourceId, int sampleOffset, juce::MidiBuffer& out);
    void chordFromSource (int channel, int value, Theory::Chord& chord, int& step) const;
    void firePending (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out);
    void publishSounding();

    static constexpr int autoSource = 0x7fff;
    std::array<Trigger, 24> triggers;
    std::array<Pending, 256> pending;
    int numPending = 0;
    std::array<int, 128> chordCount {};
    std::array<int, 128> bassCount {};
    Theory::Voicing lastVoicing;
    juce::int64 clock = 0;
    int autoStep = -1;

    // Arpeggiator
    void arpStep (int offset, double stepSamples, juce::MidiBuffer& out);
    void fireArpOffs (juce::int64 upTo, juce::int64 blockStart, juce::MidiBuffer& out);
    bool arpHasNotes() const;
    double arpStepSamples (double bpm) const;
    double stepBeats() const;
    bool arpOrRhythm() const;
    std::array<ArpOff, 128> arpOffs;
    int numArpOffs = 0, arpIndex = 0, arpParity = 0;
    juce::int64 arpNextTime = -1;      // free-running clock (DAW stopped)
    bool hostPlaying = false;
    double currentBpm = 120.0;
    juce::Random rng;

    Sound::Synth synth;
    Sound::Effects fx;
    Sound::Params sp;
    Sound::FxParams fp;
    juce::AudioBuffer<float> bassBuffer;
    juce::MidiMessageCollector uiQueue;
    double sr = 44100.0;

    std::atomic<juce::uint64> soundingLo { 0 }, soundingHi { 0 };
    std::atomic<int> bassNoteShown { -1 }, lastDegree { -1 }, lastExtra { 0 }, playingStep { -1 };
    std::atomic<float> outMeter[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordsProcessor)
};
