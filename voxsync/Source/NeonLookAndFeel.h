#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Neon
{
    // Futuristic blue: deep navy glass, electric blue and cyan light.
    const juce::Colour bgTop     { 0xff071226 };
    const juce::Colour bgBottom  { 0xff02060f };
    const juce::Colour glass     { 0xff0b1a36 };
    const juce::Colour line      { 0xff1f4f8f };
    const juce::Colour cyan      { 0xff3fe0ff };
    const juce::Colour blue      { 0xff2f7bff };
    const juce::Colour indigo    { 0xff6a7dff };
    const juce::Colour ice       { 0xffd8f6ff };
    const juce::Colour text      { 0xffe6f4ff };
    const juce::Colour textDim   { 0xff7f9cc4 };
    const juce::Colour alert     { 0xffff4d6d };

    juce::Font font (float height, bool bold = false);
    juce::Font mono (float height);
    juce::Font wide (float height, float kerning, bool bold = true);

    /** A panel with cut corners (like a HUD). */
    juce::Path chamfered (juce::Rectangle<float> r, float cut);

    void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title, juce::Colour accent);
    void drawGlowPath (juce::Graphics&, const juce::Path&, juce::Colour, float thickness);
    void drawGrid (juce::Graphics&, juce::Rectangle<float> r, float spacing, float alpha);
}

class NeonLookAndFeel : public juce::LookAndFeel_V4
{
public:
    NeonLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;
};
