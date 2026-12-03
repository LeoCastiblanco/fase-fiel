#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

namespace dl
{
    // Palette: black drum shell, red sparkle wrap, chrome hardware.
    const juce::Colour bg       { 0xff121214 };
    const juce::Colour panel    { 0xff1d1d21 };
    const juce::Colour chrome   { 0xffc9ccd3 };
    const juce::Colour red      { 0xffe8473a };
    const juce::Colour redDark  { 0xff8f2219 };
    const juce::Colour green    { 0xff3ddc6a };
    const juce::Colour orange   { 0xffffa53a };
    const juce::Colour text     { 0xffe9e6e1 };
    const juce::Colour textDim  { 0xff8d8c93 };
}

class ShellLook : public juce::LookAndFeel_V4
{
public:
    ShellLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
};

//==============================================================================
struct LabelledKnob : public juce::Component
{
    LabelledKnob (DrumLevelProcessor&, const juce::String& paramId, const juce::String& title,
                  const juce::String& tooltip, juce::Colour accent);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    juce::Colour accent;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** The screen: the drums as they come in (grey), as they leave (red), a mark on every hit with
    the volume it got, the NIVEL line (green, where hits land) and the UMBRAL line (orange, softer
    hits are left alone). Both lines can be dragged up and down. */
class HitScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit HitScreen (DrumLevelProcessor&);
    bool update();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;

    static constexpr int secondsShown = 4;

private:
    DrumLevelProcessor& proc;
    std::int64_t shownWritten = -1;
    juce::RangedAudioParameter* dragging = nullptr;

    juce::Rectangle<float> area() const;
    juce::Rectangle<float> gainLane() const;
    float yOfDb (float db, bool top) const;
    float dbOfY (float y) const;
    juce::RangedAudioParameter* lineAt (float y) const;
};

//==============================================================================
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (DrumLevelProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    DrumLevelProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
class DrumLevelPanel : public juce::Component, private juce::Timer
{
public:
    explicit DrumLevelPanel (DrumLevelProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refreshNow() { timerCallback(); }

private:
    void timerCallback() override;

    DrumLevelProcessor& proc;
    juce::Image brandLogo;
    HitScreen screen;
    OutputMeter meter;
    juce::TextButton undoButton { "DESHACER" }, redoButton { "REHACER" };
    juce::ToggleButton compare { "ESCUCHAR ORIGINAL" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compareAtt;
    LabelledKnob level, threshold, amount, range;
    juce::String readout;
};

//==============================================================================
class DrumLevelEditor : public juce::AudioProcessorEditor
{
public:
    explicit DrumLevelEditor (DrumLevelProcessor&);
    ~DrumLevelEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1000, baseHeight = 580;
    void refreshNow() { panel.refreshNow(); }

private:
    DrumLevelProcessor& proc;
    ShellLook look;
    DrumLevelPanel panel;
};
