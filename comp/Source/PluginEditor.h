#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "LachHelp.h"

//==============================================================================
/** Futuristic blue HUD look (same family as LACH Background). */
class CompLook : public juce::LookAndFeel_V4
{
public:
    CompLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
};

//==============================================================================
/** Audífonos button: sets the "listen" parameter to its value; click again to go back to normal. */
class ListenButton : public juce::Component, private juce::AudioProcessorValueTreeState::Listener
{
public:
    ListenButton (CompProcessor&, int listenValue, juce::String text = {});
    ~ListenButton() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isOn() const;

private:
    void parameterChanged (const juce::String&, float) override;
    CompProcessor& proc;
    int value;
    juce::String text;
};

//==============================================================================
/** Name, knob, value box, audífonos and (optionally) an AUTO switch. */
class TeachKnob : public juce::Component
{
public:
    TeachKnob (CompProcessor&, const juce::String& paramId, const juce::String& title, int listenValue,
               juce::Colour colour, const juce::String& autoParamId = {});
    void resized() override;
    void paint (juce::Graphics&) override;

    /** ÓPTICO: greyed and deaf to the mouse (hover still explains why); shows the fixed value. */
    void setLocked (bool shouldLock, const juce::String& fixedValue = {});
    bool isLocked() const { return locked; }

    juce::Slider slider;

private:
    bool locked = false;
    juce::String fixedText;
    juce::String title;
    juce::Colour colour;
    ListenButton listen;
    juce::TextButton autoButton { "AUTO" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAttachment;
};

//==============================================================================
/** HUD segmented switch tied to a choice parameter. */
class PillChoice : public juce::Component, private juce::AudioProcessorValueTreeState::Listener
{
public:
    PillChoice (CompProcessor&, const juce::String& paramId, juce::StringArray labels, juce::Colour colour);
    ~PillChoice() override;
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Locked: shows fixedIndex as chosen, greyed, and ignores clicks. */
    void setLocked (bool shouldLock, int fixedIndex = 0);

private:
    void parameterChanged (const juce::String&, float) override;
    CompProcessor& proc;
    bool locked = false;
    int fixed = 0;
    juce::String id;
    juce::StringArray labels;
    juce::Colour colour;
};

//==============================================================================
/** Scrolling picture of the last 8 seconds: in (grey), out (blue), gain reduction (red), threshold. */
class CompDisplay : public juce::Component
{
public:
    explicit CompDisplay (CompProcessor&);
    void update();
    void paint (juce::Graphics&) override;

private:
    CompProcessor& proc;
    static constexpr int points = 480;
    std::array<float, points> in {}, out {}, gr {};
    float meterGr = 0.0f, holdGr = 0.0f, shownGr = 0.0f;
    int holdTicks = 0;
    int head = 0, readPos = -1;
};

/** Input -> output curve with the live ball. */
class CurveView : public juce::Component
{
public:
    explicit CurveView (CompProcessor&);
    void update();
    void paint (juce::Graphics&) override;

private:
    CompProcessor& proc;
    float level = -120.0f, grNow = 0.0f;
};

/** Output meter (top right, same in every LACH plugin), with a CLIP light you click to clear. */
class OutputMeter : public juce::Component
{
public:
    explicit OutputMeter (CompProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    CompProcessor& proc;
    float shown[2] { 0.0f, 0.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
class CompPanel : public juce::Component, private juce::Timer
{
public:
    explicit CompPanel (CompProcessor&);
    ~CompPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent& e) override { mouseMove (e); }
    void mouseExit (const juce::MouseEvent&) override;
    void refreshNow();

    /** Key of the text shown in the bottom bar (for tests). */
    juce::String barKey() const;
    void setHoverKey (const juce::String& k) { hoverKey = k; repaint (barArea); }

private:
    void timerCallback() override { refreshNow(); }
    CompProcessor& proc;
    juce::Image brandLogo;
    lach::HelpHotspot help;
    OutputMeter meter;
    juce::TextButton undoButton, redoButton;
    PillChoice style, detect, scSource;
    CompDisplay display;
    CurveView curve;
    ListenButton todo;
    TeachKnob thr, ratio, attack, release, knee, look, mix, out, schpf;
    juce::String hoverKey;
    int lastListen = -1, lastStyle = -1;
    void applyStyleLocks (int style);
    juce::Rectangle<int> barArea { 28, 662, 1044, 52 };
};

//==============================================================================
class CompEditor : public juce::AudioProcessorEditor
{
public:
    explicit CompEditor (CompProcessor&);
    ~CompEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1100, baseHeight = 726;

private:
    CompLook look;
    CompProcessor& proc;
    CompPanel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompEditor)
};
