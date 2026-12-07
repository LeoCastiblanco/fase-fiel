#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"

namespace Look
{
    const juce::Colour bgTop    { 0xff26211c };
    const juce::Colour bgBottom { 0xff1b1714 };
    const juce::Colour header   { 0xff2a241f };
    const juce::Colour panel    { 0xff1e1a17 };
    const juce::Colour screen   { 0xff130f0d };
    const juce::Colour edge     { 0xff3a322a };
    const juce::Colour button   { 0xff2a241f };
    const juce::Colour buttonEdge { 0xff4a4036 };
    const juce::Colour amber    { 0xffe0a458 };
    const juce::Colour amberHi  { 0xfff0bd78 };
    const juce::Colour text     { 0xffe8e2d6 };
    const juce::Colour textMid  { 0xffcbbda8 };
    const juce::Colour textDim  { 0xff9d917f };
    const juce::Colour textLow  { 0xff6d6255 };

    juce::Font font (float h, bool bold = false);
    juce::Font wide (float h, float kerning, bool bold = false);
}

class StrumLook : public juce::LookAndFeel_V4
{
public:
    StrumLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
};

/** Knob with its value, name and a small hint below. */
class Knob : public juce::Component
{
public:
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& name, const juce::String& hint);
    void paint (juce::Graphics&) override;
    void resized() override;
    juce::Slider slider;
    juce::String name, hint;
    std::function<juce::String()> valueText;
private:
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

/** Curved undo / redo arrow. */
class ArrowButton : public juce::TextButton
{
public:
    explicit ArrowButton (bool isRedo) : redo (isRedo) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool redo;
};

/** One of the five DIRECTION buttons: name with an arrow, and a small explanation. */
class DirButton : public juce::Button
{
public:
    DirButton (const juce::String& name, const juce::String& hint, int icon);
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    juce::String hint;
    int icon;
};

/** The screen: a small piano roll that shows how the notes of the chord come out. */
class NotesView : public juce::Component
{
public:
    explicit NotesView (StrummerProcessor&);
    void paint (juce::Graphics&) override;
    bool refresh();
private:
    StrummerProcessor& proc;
    strum::Snapshot shown;
    strum::Settings shownSettings;
    double shownBpm = 0.0;
};

/** Top right: how hard (velocity) the notes going out are, with a 127 light. */
class VelocityMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit VelocityMeter (StrummerProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refresh();
private:
    StrummerProcessor& proc;
    float level = 0.0f;
    bool lit = false;
};

/** Everything, drawn at the base size (1000 x 620) and scaled as a whole. */
class MainPanel : public juce::Component, private juce::Timer
{
public:
    explicit MainPanel (StrummerProcessor&);
    ~MainPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    void updateDirection();
    void updateSyncView();

    StrummerProcessor& proc;
    juce::Image logo;
    lach::HelpHotspot help;
    ArrowButton undoButton { false }, redoButton { true };
    juce::ToggleButton activeSwitch { "ACTIVO" }, chordsOnlySwitch { "SOLO ACORDES" };
    VelocityMeter meter;
    NotesView notes;
    std::array<std::unique_ptr<DirButton>, 5> dirButtons;
    juce::ParameterAttachment dirAttachment;
    Knob speed, syncSpeed, curve, velocity, humanize;
    juce::TextButton msButton { "MS" }, syncButton { "SYNC" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> activeAtt, chordsOnlyAtt;
    juce::ParameterAttachment syncAttachment;
    int shownDirection = -1;
    bool shownSync = false;
};

class StrummerEditor : public juce::AudioProcessorEditor
{
public:
    explicit StrummerEditor (StrummerProcessor&);
    ~StrummerEditor() override;
    void resized() override;
    static constexpr int baseWidth = 1000, baseHeight = 620;
private:
    StrummerProcessor& proc;
    StrumLook look;
    MainPanel panel;
};
