#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The look of LACH Melou: a purple stage synth (black knobs, LED buttons, red LED displays)
    standing in a recording studio with wooden walls. */
namespace Look
{
    const juce::Colour purpleTop  { 0xff8a45cf };
    const juce::Colour purpleMid  { 0xff6a2aa8 };
    const juce::Colour purpleLow  { 0xff58208f };
    const juce::Colour cheek      { 0xff2a262c };
    const juce::Colour cheekHi    { 0xff433e46 };
    const juce::Colour ink        { 0xffffffff };              // panel print
    const juce::Colour line       { 0x73ffffff };
    const juce::Colour capTop     { 0xff2c2c31 };
    const juce::Colour capLow     { 0xff141417 };
    const juce::Colour ledOn      { 0xffff3b6b };
    const juce::Colour ledOff     { 0xff3a1020 };
    const juce::Colour lcdBg      { 0xff140608 };
    const juce::Colour lcdText    { 0xffff3b4f };
    const juce::Colour waveText   { 0xffffb3c4 };
    const juce::Colour keyRoot    { 0xffff5d92 };
    const juce::Colour keyArp     { 0xffb685ff };
    const juce::Colour menuBg     { 0xff1c1520 };
    const juce::Colour text       { 0xffeee6f5 };
    const juce::Colour textDim    { 0xffa99bc0 };
    const juce::Colour rec        { 0xffff4b4b };

    juce::Font font (float height, bool bold = false);
    juce::Font wide (float height, float kerning, bool bold = true);
    juce::Font mono (float height, bool bold = true);
    juce::String upper (const juce::String&);

    /** Section title in white caps with the thin line under it. */
    void drawSectionTitle (juce::Graphics&, juce::Rectangle<float>, const juce::String& title);
    /** Red LED screen with glowing text. */
    void drawLcd (juce::Graphics&, juce::Rectangle<float>, const juce::StringArray& lines, float textHeight, bool centred);
}

class MelouLook : public juce::LookAndFeel_V4
{
public:
    MelouLook();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getPopupMenuFont() override;
    void drawBubble (juce::Graphics&, juce::BubbleComponent&, const juce::Point<float>& tip, const juce::Rectangle<float>& body) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};
