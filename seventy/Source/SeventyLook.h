// SeventyLook — the 70s look: walnut cheeks, cream painted panel, console knobs,
// rubber pads, orange / mustard stripes. Shared drawing helpers live here too.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace look
{
const juce::Colour cream    { 0xffefe2c6 };
const juce::Colour creamDk  { 0xffdccaa3 };
const juce::Colour plate    { 0xffd9c49b };
const juce::Colour brown    { 0xff24170f };
const juce::Colour brownMd  { 0xff3a271a };
const juce::Colour brownLt  { 0xff5a3e28 };
const juce::Colour ink      { 0xff3a271a };
const juce::Colour inkDim   { 0xff8a6a44 };
const juce::Colour orange   { 0xffe06b2c };
const juce::Colour rust     { 0xffb5562a };
const juce::Colour mustard  { 0xffe8a33d };
const juce::Colour gold     { 0xfff0c75e };
const juce::Colour tan      { 0xffc9a46a };
const juce::Colour rec      { 0xffd63a2a };

juce::Colour trackColour (int t);

juce::Font title (float h);          // Bebas Neue
juce::Font bold (float h);           // Inter Bold
juce::Font heavy (float h);          // Inter ExtraBold
juce::Font serif (float h, bool italic = false);   // Libre Baskerville (VU meter faces)
juce::Font spaced (juce::Font f, float k);   // letter spacing

/** A console knob: knurled black skirt, cream cap, dot scale around. */
void drawKnob (juce::Graphics&, juce::Rectangle<float> r, float value01, bool enabled = true);
void drawScrew (juce::Graphics&, float cx, float cy, float r = 3.5f);
/** Raised plate (FX modules) or dark plate (sound panel). */
void drawPlate (juce::Graphics&, juce::Rectangle<float> r, bool dark, float radius = 10.0f);
/** Rubber pad (steps, pattern buttons). lit = colour of the light, or transparent. */
void drawPad (juce::Graphics&, juce::Rectangle<float> r, juce::Colour body, bool lit, float glow = 0.0f, float radius = 5.0f);

juce::Image woodImage (int w, int h, int seed);
juce::Image grainImage (int size);
} // namespace look

class SeventyLook : public juce::LookAndFeel_V4
{
public:
    SeventyLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;
};
