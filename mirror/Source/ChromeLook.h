#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Mirror: a polished chrome plate (mirror), a dark screen and soft neon
    cyan / green (LEO asked for less glow than the first neon). Distinct from the purple rack,
    the blue HUD, the graphite console and the sunburst wood of the other LACH plugins. */
namespace Chrome
{
    const juce::Colour ink      { 0xff1b2430 };   // text on the chrome
    const juce::Colour inkDim   { 0xff3d4a5a };
    const juce::Colour screen   { 0xff0c1118 };
    const juce::Colour screenEdge { 0xff3b4552 };
    const juce::Colour grid     { 0xff1c2633 };
    const juce::Colour white    { 0xffe6edf5 };   // the original voice
    const juce::Colour textDim  { 0xff8a97a8 };
    const juce::Colour cyan     { 0xff2cc6dc };   // left double, timing / tuning knobs
    const juce::Colour green    { 0xff3fd68e };   // right double, sound knobs
    const juce::Colour rec      { 0xffe8506f };
    const juce::Colour air      { 0xff8fa3c0 };   // breaths
    const juce::Colour dark     { 0xff0b1016 };   // dark buttons

    juce::Font font (float height, bool bold = false);
    juce::Font wide (float height, float kerning, bool bold = true);
    juce::Font mono (float height);

    /** The chrome background. */
    void drawPlate (juce::Graphics&, juce::Rectangle<float>);
}

class ChromeLook : public juce::LookAndFeel_V4
{
public:
    ChromeLook();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawTooltip (juce::Graphics&, const juce::String&, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
};
