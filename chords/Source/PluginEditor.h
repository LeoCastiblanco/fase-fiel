#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"
#include "ChordsLook.h"

using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

/** A knob with its title above and its value below. */
struct Knob : public juce::Component
{
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title, const juce::String& tip = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    juce::String title;
    std::unique_ptr<SliderAttachment> att;
};

/** A drop-down with a small title above. */
struct Choice : public juce::Component
{
    Choice (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title, const juce::String& tip = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::ComboBox box;
    juce::String title;
    std::unique_ptr<ComboAttachment> att;
};

/** The 7 chords of the key. Click (and hold) to play; a small dot marks good next chords. */
class PadRow : public juce::Component
{
public:
    explicit PadRow (ChordsProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool refresh();
private:
    int padAt (juce::Point<float>) const;
    ChordsProcessor& proc;
    int pressed = -1, shownDegree = -2, shownKey = -1, shownScale = -1, shownColours = -1, shownType = -1, shownMode = -1;
    bool shownSounding = false;
};

/** The progression: one card per chord; the one playing lights up. Click a card to hear it. */
class CardStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit CardStrip (ChordsProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool refresh();
private:
    ChordsProcessor& proc;
    int pressed = -1, shownStep = -2, shownProg = -1, shownKey = -1, shownScale = -1, shownColours = -1, shownType = -1;
    juce::String shownEdits;
    void showReplaceMenu (int step);
    int cardAt (float x) const;
};

/** Two octaves of piano: chord notes in amber, bass in blue. Click a key to play its chord. */
class Piano : public juce::Component
{
public:
    explicit Piano (ChordsProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool refresh();
    int getStartNote() const;
    void shiftOctave (int delta);
private:
    int noteAt (juce::Point<float>) const;
    juce::Rectangle<float> keyRect (int note, bool& black) const;
    ChordsProcessor& proc;
    int pressed = -1, shownBass = -2, shownStart = -1;
    std::array<bool, 128> shown {};
};

/** Drag the progression from here into the DAW as a MIDI clip. */
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    DragTile (ChordsProcessor&, bool bassOnly);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    ChordsProcessor& proc;
    bool bass, dragging = false;
};

/** Output meter (top right, same in every LACH plugin), with a CLIP light you click to reset. */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (ChordsProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool refresh();
private:
    ChordsProcessor& proc;
    float shown[2] { -1.0f, -1.0f };
    bool shownClip = false;
};

//==============================================================================
class ChordsPage : public juce::Component
{
public:
    explicit ChordsPage (ChordsProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
private:
    void updateProgressionUi();
    ChordsProcessor& proc;
    juce::AudioProcessorValueTreeState& s;

    Choice key, scale;
    juce::OwnedArray<juce::TextButton> genres;
    juce::TextButton prevProg { "<" }, nextProg { ">" }, randomProg { "AZAR" };
    juce::Label progName;
    juce::ToggleButton autoPlay { "TOCAR CON EL DAW" };
    std::unique_ptr<ButtonAttachment> autoAtt;
    Choice chordLen;
    CardStrip cards;
    PadRow pads;
    juce::TextButton octDown { "<" }, octUp { ">" };
    Piano piano;
    Choice chordType;
    juce::OwnedArray<juce::TextButton> colours;
    juce::OwnedArray<ButtonAttachment> colourAtts;
    Knob registerKnob, strum, humanize;
    Choice spread;
    juce::ToggleButton voiceLead { juce::String::fromUTF8 ("CONDUCCIÓN") };
    std::unique_ptr<ButtonAttachment> voiceAtt;
    Choice bassMode, bassOct;
    Knob bassLevel;
    juce::ToggleButton bassOnButton;
    std::unique_ptr<ButtonAttachment> bassOnAtt;
    DragTile dragChords, dragBass;
    Choice kbMode;
    juce::ToggleButton arpOn { "ACTIVAR" };
    std::unique_ptr<ButtonAttachment> arpAtt;
    Choice arpMode, arpRate, arpOct;
    Knob arpGate, arpSwing;
    juce::ToggleButton rhyOn { "ACTIVAR" };
    std::unique_ptr<ButtonAttachment> rhyAtt;
    Choice rhyRate;
    int shownGenre = -1, shownProg = -1;
};

class SoundPage : public juce::Component
{
public:
    explicit SoundPage (ChordsProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
private:
    ChordsProcessor& proc;
    juce::AudioProcessorValueTreeState& s;
    Choice engine, wave1, wave2, osc2Oct, fmRatio;
    Knob detune, oscMix, sub, noise, fmIndex, fmDecay, fmFeedback, epHard, epBell;
    Knob cutoff, reso, filterEnv, filA, filD, filS, filR;
    Knob ampA, ampD, ampS, ampR;
    Knob lfoRate, vibrato, lfoFilter, tremolo, analog, velSens, width;
    Knob chorusMix, chorusRate, chorusDepth, tapeDrive, tapeWow, tone, delayMix, delayFb, reverbMix, reverbSize;
    Choice delayDiv, bassType;
    Knob bassLevel, volume;
    int shownEngine = -1;
};

//==============================================================================
/** Everything at the base size; the editor scales it as a whole. */
/** Small header button with a curved arrow (undo or redo). */
class ArrowButton : public juce::TextButton
{
public:
    explicit ArrowButton (bool isRedo) : redo (isRedo) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool redo;
};

class MainPanel : public juce::Component, private juce::Timer
{
public:
    explicit MainPanel (ChordsProcessor&);
    ~MainPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (bool sound);
    void refreshPresetMenu();
    void refreshNow() { timerCallback(); }
    ChordsPage& getChordsPage() { return chordsPage; }
private:
    void timerCallback() override;
    void savePreset();
    ChordsProcessor& proc;
    juce::Image logo;
    juce::TextButton tabChords { "ACORDES" }, tabSound { "SONIDO" };
    juce::TextButton prevPreset { "<" }, nextPreset { ">" }, savePresetButton { "GUARDAR" };
    ArrowButton undoButton { false }, redoButton { true };
    Knob masterVolume;                       // the sound's Volumen, always visible next to the meter
    juce::ComboBox presetBox;
    OutputMeter meter;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    ChordsPage chordsPage;
    SoundPage soundPage;
    juce::String shownPreset;
    juce::TooltipWindow tooltips { this, 600 };
};

class ChordsEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int baseWidth = 1000, baseHeight = 790;
    explicit ChordsEditor (ChordsProcessor&);
    ~ChordsEditor() override;
    void resized() override;
    MainPanel& getPanel() { return panel; }
private:
    ChordsProcessor& proc;
    ChordsLook look;
    MainPanel panel;
};
