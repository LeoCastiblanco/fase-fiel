#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Even: a classic British channel strip of the 70s. Deep blue hammertone
    enamel, white engraved lettering, red / blue / green plastic knobs with a grey skirt, ivory
    push buttons and an amber-phosphor CRT screen. ("amber" = the screen colour.) */
namespace Console
{
    const juce::Colour bgTop    { 0xff3566ad };
    const juce::Colour bgBottom { 0xff1f477f };
    const juce::Colour panel    { 0xff22497f };
    const juce::Colour screen   { 0xff120f09 };
    const juce::Colour edge     { 0xff0f2445 };
    const juce::Colour knobGreen { 0xff3d8c4e };
    const juce::Colour knobRed  { 0xffb3302a };
    const juce::Colour knobBlue { 0xff5b8fd6 };
    const juce::Colour knobGrey { 0xff8c9196 };
    const juce::Colour amber    { 0xffffb648 };
    const juce::Colour amberDim { 0xff8a5a1c };
    const juce::Colour cream    { 0xfff4f1e8 };
    const juce::Colour textDim  { 0xffc9d8ee };
    const juce::Colour ivory    { 0xffe6dcc2 };
    const juce::Colour air      { 0xff6cc6e8 };   // breaths
    const juce::Colour rec      { 0xffff5a4a };
    const juce::Colour original { 0xff6b645b };

    juce::Font font (float height, bool bold = false);
    juce::Font wide (float height, float kerning, bool bold = true);
    juce::Font mono (float height);

    void drawPanel (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
    void drawScrews (juce::Graphics&, juce::Rectangle<float>);
    /** Hammertone enamel speckle (made once, then reused). */
    const juce::Image& enamel (int w, int h);
    /** CRT glass over a screen: scanlines, a soft glow and darker corners. */
    void drawCrtGlass (juce::Graphics&, juce::Rectangle<float>);
}

class ConsoleLook : public juce::LookAndFeel_V4
{
public:
    ConsoleLook();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
};
