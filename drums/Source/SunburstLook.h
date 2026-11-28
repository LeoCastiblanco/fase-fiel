#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Guitar sunburst + wood: the look of Pimp My Drums. */
namespace Sun
{
    const juce::Colour cream     { 0xffe7c58e };   // binding
    const juce::Colour creamText { 0xfff7e6c4 };
    const juce::Colour amber     { 0xffffb43a };
    const juce::Colour amberHot  { 0xffffc65c };
    const juce::Colour amberDim  { 0xff8a4a1c };
    const juce::Colour ember     { 0xffd9661a };
    const juce::Colour darkWood  { 0xff2a1206 };
    const juce::Colour glass     { 0xff0d0502 };
    const juce::Colour label     { 0xfff7dcae };
    const juce::Colour labelDim  { 0xffd8b98a };
    const juce::Colour good      { 0xff9be36a };
    const juce::Colour bad       { 0xffff5a3a };

    juce::Font font (float height, bool bold = false);
    juce::Font wide (float height, float kerning, bool bold = true);
    juce::Font mono (float height);

    /** Walnut with grain, for frames and panels. Generated once. */
    juce::Image makeWood (int w, int h, juce::Colour base, unsigned seed, bool vertical = false);
    /** Sunburst flame top (bright amber centre to almost black edge). */
    juce::Image makeSunburst (int w, int h);

    /** Guitar-style binding around a rounded rectangle (cream / dark / cream). */
    void drawBinding (juce::Graphics&, juce::Rectangle<float>, float radius);
    /** A dark glass screen with a wood bezel. */
    void drawScreen (juce::Graphics&, juce::Rectangle<float>, const juce::Image& wood);
    /** Wood panel with a title and a small glowing dot. */
    void drawPanel (juce::Graphics&, juce::Rectangle<float>, const juce::Image& wood, const juce::String& title);
    void drawScrew (juce::Graphics&, juce::Point<float> centre, float radius);
    /** A little amber display. */
    void drawLcd (juce::Graphics&, juce::Rectangle<float>, const juce::String& text, float textHeight,
                  juce::Justification = juce::Justification::centred, juce::Colour colour = amber);
    void drawLabel (juce::Graphics&, juce::Rectangle<float>, const juce::String& text, float height,
                    juce::Justification = juce::Justification::centredLeft, juce::Colour colour = label);
    /** The drum badge in the header. */
    void drawBadge (juce::Graphics&, juce::Point<float> centre, float radius);
}

class SunburstLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SunburstLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};
