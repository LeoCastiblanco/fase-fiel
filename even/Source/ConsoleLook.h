#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Even: a dark graphite mixing console with mint-green light ("amber" = the accent colour).
    (Kept apart from the purple rack, the blue HUD and the sunburst wood of the other plugins.) */
namespace Console
{
    const juce::Colour bgTop    { 0xff24221f };
    const juce::Colour bgBottom { 0xff121110 };
    const juce::Colour panel    { 0xff1b1a18 };
    const juce::Colour screen   { 0xff0d0c0b };
    const juce::Colour edge     { 0xff3a3631 };
    const juce::Colour amber    { 0xff3fe0b5 };
    const juce::Colour amberDim { 0xff1d7a62 };
    const juce::Colour cream    { 0xfff3e6cf };
    const juce::Colour textDim  { 0xff9a8f80 };
    const juce::Colour air      { 0xff6cc6e8 };   // breaths
    const juce::Colour rec      { 0xffff5a4a };
    const juce::Colour original { 0xff6b645b };

    juce::Font font (float height, bool bold = false);
    juce::Font wide (float height, float kerning, bool bold = true);
    juce::Font mono (float height);

    void drawPanel (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
    void drawScrews (juce::Graphics&, juce::Rectangle<float>);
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
