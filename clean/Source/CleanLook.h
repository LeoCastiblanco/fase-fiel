#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Clean: a modern studio rack unit. Graphite-black anodised plate, cream
    lettering, matte black knobs on brushed aluminium skirts, ivory keys and a mint-green
    screen: what sounds is mint, what is silenced is grey. ("amber" = the screen colour.) */
namespace Console
{
    const juce::Colour bgTop    { 0xff34383e };
    const juce::Colour bgBottom { 0xff1a1c20 };
    const juce::Colour panel    { 0xff2a2d32 };
    const juce::Colour screen   { 0xff0b0d0f };
    const juce::Colour edge     { 0xff07080a };
    const juce::Colour knobGreen { 0xff222428 };   // matte black knob cap
    const juce::Colour knobRed  { 0xff2fc497 };    // mint: lit keys and switches
    const juce::Colour knobBlue { 0xff222428 };    // matte black knob cap
    const juce::Colour knobGrey { 0xff8c9196 };
    const juce::Colour amber    { 0xff4fe3b4 };   // mint: screen, status, highlights
    const juce::Colour amberDim { 0xff1f6652 };
    const juce::Colour cream    { 0xfff4f1e8 };
    const juce::Colour textDim  { 0xffbcc4c8 };
    const juce::Colour ivory    { 0xffe6dcc2 };
    const juce::Colour air      { 0xff6cc6e8 };   // breaths
    const juce::Colour rec      { 0xffff5a4a };
    const juce::Colour original { 0xff5d6268 };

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

class CleanLook : public juce::LookAndFeel_V4
{
public:
    CleanLook();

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
