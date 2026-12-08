#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "MelouLook.h"
#include "HelpText.h"

using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

/** Black knob with its label printed under it; shows the value while you turn it. */
struct Knob : public juce::Component
{
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label, const juce::String& tip = {});
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::Slider slider;
    juce::String label;
    std::unique_ptr<SliderAttachment> att;
};

/** Hardware-style button: red LED above a black cap. Either a toggle (bool parameter),
    one choice of a choice parameter (radio), or a plain action. */
class LedButton : public juce::Button
{
public:
    explicit LedButton (const juce::String& text);
    void bindToggle (juce::AudioProcessorValueTreeState&, const juce::String& id);
    void bindChoice (juce::AudioProcessorValueTreeState&, const juce::String& id, int index);
    /** Re-reads the parameter; returns true if the LED changed. */
    bool refresh();
    void setLit (bool on) { if (lit != on) { lit = on; repaint(); } }
    bool showLed = true;
protected:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void clicked() override;
private:
    juce::RangedAudioParameter* param = nullptr;
    int choiceIndex = -1;
    bool lit = false;
    std::unique_ptr<ButtonAttachment> att;
};

/** RITMO figures: half, quarter, eighth, sixteenth note (drawn as music notes) and a triplet
    switch. They set the arpeggio speed parameter, so everything stays automatable in the DAW. */
class FigureButton : public juce::Button
{
public:
    enum Figure { half = 0, quarter, eighth, sixteenth, triplet };
    FigureButton (juce::AudioProcessorValueTreeState&, Figure);
    bool refresh();
protected:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    void clicked() override;
private:
    juce::RangedAudioParameter* param = nullptr;
    Figure figure;
    bool lit = false;
};

/** Small black label with the current choice (wave, sub octave); click to step through. */
class CycleButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    CycleButton (juce::AudioProcessorValueTreeState&, const juce::String& id);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool refresh();
private:
    juce::RangedAudioParameter* param = nullptr;
    int shown = -1;
};

/** Red LED screen; click to open its menu. */
class LcdDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void setLines (const juce::StringArray& l) { if (l != lines) { lines = l; repaint(); } }
    std::function<void()> onClick;
    float textHeight = 13.0f;
    bool centred = false;
private:
    juce::StringArray lines;
};

/** Thin keys, 5 octaves: sounding notes pink, the arpeggio chord lilac. Click to play. */
class Keyboard : public juce::Component
{
public:
    explicit Keyboard (MelouProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool refresh();
    static constexpr int lowNote = 36, numWhite = 36;
private:
    int noteAt (juce::Point<float>) const;
    juce::Rectangle<float> keyRect (int note, bool& black) const;
    MelouProcessor& proc;
    int pressed = -1;
    std::array<juce::uint8, 128> shown {};
};

/** Pitch (springs back to the centre) and modulation wheels. */
class Wheel : public juce::Component, public juce::SettableTooltipClient
{
public:
    Wheel (MelouProcessor&, bool pitch);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool refresh();
private:
    MelouProcessor& proc;
    bool isPitch;
    float value = 0.0f, startValue = 0.0f, shown = -9.0f;
};

/** Small LED screen that draws the strum: when each note of a chord starts and how loud. */
class StrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StrumView (MelouProcessor&);
    void paint (juce::Graphics&) override;
    bool refresh();
private:
    MelouProcessor& proc;
    juce::String shown;
};

/** Drag the arpeggio from here into the DAW as a MIDI clip. */
class DragMidi : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragMidi (MelouProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    MelouProcessor& proc;
    bool dragging = false;
};

/** Output meter (top right, same in every LACH plugin) with a CLIP light you click to reset. */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (MelouProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool refresh();
private:
    MelouProcessor& proc;
    float shown[2] { -1.0f, -1.0f };
    bool shownClip = false;
};

/** Visual stereo image (only to look at, it doesn't change the sound): a goniometer cloud
    (tall = mono centre, wide = stereo) and a correlation bar under it. */
class StereoImager : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StereoImager (MelouProcessor&);
    void paint (juce::Graphics&) override;
    void refresh();
private:
    MelouProcessor& proc;
    static constexpr int numPoints = 600;
    std::array<float, numPoints> xs {}, ys {};
    int writePos = 0;
    float corr = 1.0f;
    std::array<float, 1024> tmpL {}, tmpR {};
};

//==============================================================================
/** Everything at the base size; the editor scales it as a whole. */
class MainPanel : public juce::Component, private juce::Timer
{
public:
    explicit MainPanel (MelouProcessor&);
    ~MainPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshNow() { timerCallback(); }
    std::function<void (int percent)> onSizeChosen;
    void setSizeShown (int percent);
    /** The user touched the plugin: changes in the next moments go into the undo history. */
    void touched() { lastTouchMs = juce::Time::getMillisecondCounter(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void refreshUndo();
    juce::uint32 lastTouchMs = 0;
    LedButton undoButton { juce::String::fromUTF8 ("↶ DESHACER") }, redoButton { juce::String::fromUTF8 ("REHACER ↷") };
    void timerCallback() override;
    void showPresetMenu();
    void showKeyMenu();
    void savePreset();
    void showEnvelope (bool filter);
    void paintStudio (juce::Graphics&);
    void paintSynthBody (juce::Graphics&);

    MelouProcessor& proc;
    juce::AudioProcessorValueTreeState& s;
    juce::Image logo;
    juce::ComboBox sizeBox;
    StereoImager imager;
    OutputMeter meter;
    lach::HelpHotspot help; // click the plugin's name: what every control does

    // PROGRAMA / CANCIÓN
    LcdDisplay progNumber, progName, keyDisplay;
    LedButton prevPreset { juce::String::fromUTF8 ("◀") }, nextPreset { juce::String::fromUTF8 ("▶") }, savePresetButton { "GUARDAR" };
    LedButton scaleKeys { "ESCALA" }, freeKeys { "LIBRE" }, monoButton { "MONO" }, polyButton { "POLI" }, legatoButton { "LEGATO" };
    Knob glide, volume;

    // ARPEGIADOR
    LedButton arpOn { "ON" }, arpUp { juce::String::fromUTF8 ("↑") }, arpUpDown { juce::String::fromUTF8 ("↑↓") }, arpDown { juce::String::fromUTF8 ("↓") },
              arpRandom { "AZAR" }, arpRhythm { "RITMO" }, chordOn { "ACORDE" };
    LedButton t7 { "7" }, t9 { "9" }, t10 { "10" }, t11 { "11" }, t13 { "13" };
    LcdDisplay chordDisplay;
    juce::OwnedArray<FigureButton> figures;
    Knob arpRate, arpOct, arpGate, arpSwing;
    DragMidi dragMidi;

    // RASGUEO (STRUM)
    LedButton strumOn { "ON" }, strumUp { juce::String::fromUTF8 ("↑") }, strumDown { juce::String::fromUTF8 ("↓") },
              strumAlt { juce::String::fromUTF8 ("↑↓") }, strumGroove { "GROOVE" }, strumRandom { "AZAR" }, strumSync { "SYNC" };
    Knob strumSpeed, strumDiv, strumCurve, strumVel, strumHuman;
    StrumView strumView;

    // OSCILADORES
    std::array<std::unique_ptr<CycleButton>, 3> waves;
    CycleButton subOct;
    juce::OwnedArray<Knob> oscKnobs;
    Knob subLevel, noise, drift, fm;
    LedButton syncButton { "SYNC" }, analogButton { "ANALOG" }, digitalButton { "DIGITAL" };
    Knob lfoRate, vibrato, width, velSens;

    // FILTRO / ENVOLVENTES / EFECTOS
    Knob cutoff, reso, filterEnv, drive, keyTrack, lfoFilter;
    LedButton envAmp { "AMP" }, envFilter { "FILTER" };
    Knob ampA, ampD, ampS, ampR, filA, filD, filS, filR;
    Knob chorus, delay, reverb, tape;

    Wheel pitchWheel, modWheel;
    Keyboard keyboard;

    juce::Array<LedButton*> leds;
    juce::Array<CycleButton*> cycles;
    juce::String shownPreset;
    juce::TooltipWindow tooltips { this, 700 };
};

class MelouEditor : public juce::AudioProcessorEditor
{
public:
    static constexpr int baseWidth = 1000, baseHeight = 874;
    explicit MelouEditor (MelouProcessor&);
    ~MelouEditor() override;
    void resized() override;
    MainPanel& getPanel() { return panel; }
private:
    MelouProcessor& proc;
    MelouLook look;
    MainPanel panel;
};
