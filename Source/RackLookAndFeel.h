#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Theme
{
    // Modern dark rack: slate metal, black faceplates, white text, cool LEDs, purple accents.
    const juce::Colour metalLight { 0xff4a5260 };
    const juce::Colour metalDark  { 0xff2b313b };
    const juce::Colour face       { 0xff141619 };
    const juce::Colour faceLight  { 0xff1d2024 };
    const juce::Colour text       { 0xffe8eaee };
    const juce::Colour textDim    { 0xff9aa1ab };
    const juce::Colour led        { 0xffcfe0ff };
    const juce::Colour ledBlue    { 0xff6f9dff };
    const juce::Colour purple     { 0xffb58cff };
    const juce::Colour green      { 0xff3ee07a };
    const juce::Colour lcdAmber   { 0xffff9a3c };

    juce::Font sans (float height, bool bold = false);
    juce::Font mono (float height);
}

class RackLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RackLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;

    /** Panel helpers used by the editor. */
    static void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius);
    static void drawLed (juce::Graphics&, juce::Rectangle<float> area, float glow);
    static void drawFaceplate (juce::Graphics&, juce::Rectangle<float> area);
};
