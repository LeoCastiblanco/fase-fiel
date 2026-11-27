#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Vintage
{
    // Palette: dark lacquered panel, warm brass, ivory and amber.
    const juce::Colour panel      { 0xff2b2420 };
    const juce::Colour panelLight { 0xff3a302a };
    const juce::Colour brass      { 0xffc9a25a };
    const juce::Colour brassDark  { 0xff7a5c2a };
    const juce::Colour ivory      { 0xfff1e6cc };
    const juce::Colour ivoryDark  { 0xffcdbf9f };
    const juce::Colour ink        { 0xff231c17 };
    const juce::Colour amber      { 0xffffa53a };
    const juce::Colour woodDark   { 0xff4a2a17 };
    const juce::Colour woodLight  { 0xff7b4a2b };

    juce::Font serif (float height, bool bold = false);
}

class VintageLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VintageLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;

    /** Panel helpers used by the editor. */
    static void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius, float angle);
    static void drawLamp (juce::Graphics&, juce::Rectangle<float> area, float glow, bool halo = true);
};
