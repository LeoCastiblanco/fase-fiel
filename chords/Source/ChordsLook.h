#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Chords: warm dark wood-brown with amber light and a sunset-pink glow
    (its own style, apart from the other LACH plugins). */
namespace Look
{
    const juce::Colour bgTop    { 0xff2e2a25 };
    const juce::Colour bgBottom { 0xff171513 };
    const juce::Colour panel    { 0xff1f1d1a };
    const juce::Colour screen   { 0xff0e0d0c };
    const juce::Colour edge     { 0xff3a3631 };
    const juce::Colour amber    { 0xfff5a93b };
    const juce::Colour amberHi  { 0xffffc56e };
    const juce::Colour pink     { 0xffff6f91 };
    const juce::Colour bass     { 0xff5ab4e0 };
    const juce::Colour text     { 0xffe8e2d8 };
    const juce::Colour textDim  { 0xffa59c8e };
    const juce::Colour rec      { 0xffff5a4a };

    juce::Font font (float height, bool bold = false);
    juce::Font wide (float height, float kerning, bool bold = true);
    juce::Font mono (float height);

    /** Panel with its spaced title and amber underline. */
    void drawPanel (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
}

class ChordsLook : public juce::LookAndFeel_V4
{
public:
    ChordsLook();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};
