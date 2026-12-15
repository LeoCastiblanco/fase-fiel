#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "LachHelp.h"

//==============================================================================
/** Flat dark look (same family as LACH Phase Prism): round knobs with a white arc, dark buttons. */
class WallLook : public juce::LookAndFeel_V4
{
public:
    WallLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
};

//==============================================================================
/** A knob with its name inside and its value under it. Each drag is one undo step. */
struct LabelledKnob : public juce::Component
{
    LabelledKnob (WallProcessor&, const juce::String& paramId, const juce::String& title, const juce::String& tooltip, bool big = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    bool big;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** Pill switch tied to a choice parameter (MODO, OVERSAMPLING). */
class PillChoice : public juce::Component, public juce::SettableTooltipClient, private juce::AudioProcessorValueTreeState::Listener
{
public:
    PillChoice (WallProcessor&, const juce::String& paramId, juce::StringArray labels);
    ~PillChoice() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void parameterChanged (const juce::String&, float) override { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PillChoice> (this)] { if (sp) sp->repaint(); }); }
    WallProcessor& proc;
    juce::String id;
    juce::StringArray labels;
};

//==============================================================================
/** The big screen: the last ~8 seconds scrolling. Grey = what comes in (after GANANCIA),
    colour = what goes out, red curve from the top = how much the wall is pressing. */
class WallDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WallDisplay (WallProcessor&);
    void update();
    void paint (juce::Graphics&) override;

private:
    WallProcessor& proc;
    static constexpr int points = 480;
    std::array<float, points> in {}, out {}, gr {};
    int head = 0;
    int readPos = -1;
};

//==============================================================================
/** Right column: gain reduction bar and the numbers (LUFS, true peak, gain match). */
class NumbersPanel : public juce::Component
{
public:
    explicit NumbersPanel (WallProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    WallProcessor& proc;
    juce::TextButton resetButton { "REINICIAR" };
    float gr = 0, grMax = 0, grShown = 0;
    float m = -150, s = -150, i = -150, tp = 0, tpMax = 0, inTp = 0, match = 0, body = 0, low = 0;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin), with a CLIP light you click to clear. */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (WallProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    WallProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
/** Everything, laid out at the base size; the editor scales it as a whole. */
class WallPanel : public juce::Component, private juce::Timer
{
public:
    explicit WallPanel (WallProcessor&);
    ~WallPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refreshNow();

private:
    void timerCallback() override { refreshNow(); }
    WallProcessor& proc;
    juce::Image brandLogo;
    lach::HelpHotspot help;
    OutputMeter meter;
    juce::TextButton undoButton, redoButton;
    WallDisplay display;
    NumbersPanel numbers;
    PillChoice modes, oversampling;
    juce::TextButton matchButton { "GAIN MATCH" }, deltaButton { "DELTA" }, lowLatButton { "BAJA LATENCIA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> matchAtt, deltaAtt, lowLatAtt;
    LabelledKnob drive, ceiling, release, look, clip, body, lowProt, lowFreq, link;
};

//==============================================================================
class WallEditor : public juce::AudioProcessorEditor
{
public:
    explicit WallEditor (WallProcessor&);
    ~WallEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1100, baseHeight = 690;

private:
    WallLook look;
    WallProcessor& proc;
    WallPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WallEditor)
};
