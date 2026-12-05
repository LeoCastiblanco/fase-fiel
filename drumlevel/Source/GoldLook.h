#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Gold
{
    // Same HUD look as LACH Background, but in yellow so the two are told apart at a glance:
    // dark mustard glass, yellow and amber light.
    const juce::Colour bgTop     { 0xff2a2108 };
    const juce::Colour bgBottom  { 0xff0d0a02 };
    const juce::Colour glass     { 0xff31270b };
    const juce::Colour line      { 0xff7a6122 };
    const juce::Colour cyan      { 0xffffd23f };   // main light (yellow)
    const juce::Colour blue      { 0xffffa31a };   // amber
    const juce::Colour indigo    { 0xffffe98a };
    const juce::Colour ice       { 0xfffff7dc };
    const juce::Colour text      { 0xfffff4dd };
    const juce::Colour textDim   { 0xffc2a970 };
    const juce::Colour alert     { 0xffff4d6d };
    const juce::Colour green     { 0xff3ddc6a };
    const juce::Colour pink      { 0xffff6b9a };
    const juce::Colour wave      { 0xff19d8ff };   // the drums (blue, LEO's choice)

    juce::Font font (float height, bool bold = false);
    juce::Font mono (float height);
    juce::Font wide (float height, float kerning, bool bold = true);

    /** A panel with cut corners (like a HUD). */
    juce::Path chamfered (juce::Rectangle<float> r, float cut);

    void drawPanel (juce::Graphics&, juce::Rectangle<float> r, const juce::String& title, juce::Colour accent);
    void drawGlowPath (juce::Graphics&, const juce::Path&, juce::Colour, float thickness);
    void drawGrid (juce::Graphics&, juce::Rectangle<float> r, float spacing, float alpha);
}

class GoldLook : public juce::LookAndFeel_V4
{
public:
    GoldLook();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;
};
