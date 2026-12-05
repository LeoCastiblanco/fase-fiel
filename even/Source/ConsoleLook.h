#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Even: a classic British channel strip of the 70s. Vivid green hammertone
    enamel, white engraved lettering, matte brown plastic knobs, purple accents, purple-phosphor CRT with a grey skirt, ivory
    push buttons and an amber-phosphor CRT screen. ("amber" = the screen colour.) */
namespace Console
{
    const juce::Colour bgTop    { 0xff2fa356 };
    const juce::Colour bgBottom { 0xff176b34 };
    const juce::Colour panel    { 0xff1c7a3c };
    const juce::Colour screen   { 0xff120f09 };
    const juce::Colour edge     { 0xff0b3519 };
    const juce::Colour knobGreen { 0xff6a4a36 };   // (matte brown plastic)
    const juce::Colour knobRed  { 0xff8a4fd0 };    // (purple: CAPTURAR key and switches)
    const juce::Colour knobBlue { 0xff6a4a36 };    // (matte brown plastic)
    const juce::Colour knobGrey { 0xff8c9196 };
    const juce::Colour amber    { 0xffc08cff };   // (purple: screen, status, highlights)
    const juce::Colour amberDim { 0xff5d3a8c };
    const juce::Colour cream    { 0xfff4f1e8 };
    const juce::Colour textDim  { 0xffdcefd8 };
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
    /** Walnut grain for the wooden knob caps (made once). */
    const juce::Image& woodTexture();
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
