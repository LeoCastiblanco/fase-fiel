#include "ConsoleLook.h"

namespace Console
{
juce::Font font (float height, bool bold)
{
    auto opts = juce::FontOptions().withHeight (height).withStyle (bold ? "Bold" : "Regular");
#if JUCE_MAC
    opts = opts.withName (bold ? "Avenir Next Demi Bold" : "Avenir Next");
#elif JUCE_WINDOWS
    opts = opts.withName ("Segoe UI");
#else
    opts = opts.withName (juce::Font::getDefaultSansSerifFontName());
#endif
    return juce::Font (opts);
}

juce::Font wide (float height, float kerning, bool bold)
{
    return font (height, bold).withExtraKerningFactor (kerning);
}

juce::Font mono (float height)
{
    return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultMonospacedFontName())
                                          .withHeight (height).withStyle ("Bold"));
}

void drawScrews (juce::Graphics& g, juce::Rectangle<float> r)
{
    const float in = 9.0f;
    for (auto p : { juce::Point<float> (r.getX() + in, r.getY() + in), juce::Point<float> (r.getRight() - in, r.getY() + in),
                    juce::Point<float> (r.getX() + in, r.getBottom() - in), juce::Point<float> (r.getRight() - in, r.getBottom() - in) })
    {
        g.setColour (juce::Colour (0xff0a0a09));
        g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
        g.setColour (edge.brighter (0.3f));
        g.drawEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f, 0.8f);
        g.drawLine (p.x - 2.0f, p.y + 2.0f, p.x + 2.0f, p.y - 2.0f, 0.9f);
    }
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setGradientFill (juce::ColourGradient (panel.brighter (0.06f), 0, r.getY(), panel.darker (0.2f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r.translated (0.0f, 1.0f), 8.0f, 1.2f);
    g.setColour (edge);
    g.drawRoundedRectangle (r, 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setFont (wide (11.0f, 0.25f));
        g.setColour (textDim);
        g.drawText (title, r.withHeight (26.0f).withTrimmedLeft (16.0f), juce::Justification::centredLeft, false);
        g.setColour (amber.withAlpha (0.65f));
        g.fillRect (r.getX() + 16.0f, r.getY() + 24.0f, 18.0f, 1.5f);
    }
}
}

using namespace Console;

ConsoleLook::ConsoleLook()
{
    setColour (juce::Slider::textBoxTextColourId, cream);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::textColourOffId, cream);
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1a1206));
    setColour (juce::TextButton::buttonOnColourId, amber);
    setColour (juce::ToggleButton::textColourId, cream);
}

void ConsoleLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float a0, float a1, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 6.0f;
    const auto c = bounds.getCentre();
    const float r = size / 2.0f;
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float angle = a0 + pos * (a1 - a0);

    // Scale ticks.
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 10.0f;
        const float r0 = r + 1.0f, r1 = r + (i % 5 == 0 ? 5.0f : 3.0f);
        g.setColour (textDim.withAlpha (i % 5 == 0 ? 0.8f : 0.45f));
        g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
    }

    // Amber arc from the knob's centre value.
    const double centreValue = s.getDoubleClickReturnValue();
    const float centrePos = (float) s.valueToProportionOfLength (centreValue);
    const float from = a0 + juce::jlimit (0.0f, 1.0f, centrePos) * (a1 - a0);
    juce::Path track, arc;
    track.addCentredArc (c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, a0, a1, true);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (std::abs (angle - from) > 0.01f)
    {
        arc.addCentredArc (c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        g.setColour (accent.withAlpha (0.25f));
        g.strokePath (arc, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (accent);
        g.strokePath (arc, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Black console knob with a cream line.
    const float kr = r - 10.0f;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - kr, c.y - kr + 2.5f, kr * 2.0f, kr * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b3833), c.x, c.y - kr, juce::Colour (0xff141312), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (juce::Colour (0xff4a463f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);
    const float ki = kr * 0.72f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2a26), c.x, c.y - ki, juce::Colour (0xff1c1b19), c.x, c.y + ki, false));
    g.fillEllipse (c.x - ki, c.y - ki, ki * 2.0f, ki * 2.0f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.6f, -kr + 3.0f, 3.2f, kr * 0.55f, 1.5f);
    g.setColour (cream);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void ConsoleLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    auto sw = r.removeFromLeft (40.0f).withSizeKeepingCentre (36.0f, 18.0f);
    g.setColour (on ? amber.withAlpha (0.9f) : juce::Colour (0xff2b2925));
    g.fillRoundedRectangle (sw, 9.0f);
    g.setColour (edge.brighter (highlighted ? 0.4f : 0.1f));
    g.drawRoundedRectangle (sw, 9.0f, 1.0f);
    const float kx = on ? sw.getRight() - 16.0f : sw.getX() + 2.0f;
    g.setColour (on ? juce::Colour (0xff1a1206) : textDim);
    g.fillEllipse (kx, sw.getY() + 2.0f, 14.0f, 14.0f);
    g.setColour (on ? cream : textDim);
    g.setFont (wide (11.5f, 0.15f));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
}

void ConsoleLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const auto accent = b.findColour (juce::TextButton::buttonOnColourId);
    if (on)
    {
        g.setColour (accent.withAlpha (0.25f));
        g.fillRoundedRectangle (r.expanded (1.0f), 7.0f);
        g.setGradientFill (juce::ColourGradient (accent.brighter (0.2f), 0, r.getY(), accent.darker (0.25f), 0, r.getBottom(), false));
    }
    else
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff35322d), 0, r.getY(), juce::Colour (0xff1e1d1a), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? accent.brighter (0.4f) : edge.brighter (highlighted ? 0.5f : 0.15f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    if (down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.2f));
        g.fillRoundedRectangle (r, 6.0f);
    }
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    auto c = on ? b.findColour (juce::TextButton::textColourOnId) : b.findColour (juce::TextButton::textColourOffId);
    if (! b.isEnabled()) c = c.withAlpha (0.35f);
    g.setColour (c);
    g.setFont (wide (juce::jmin (14.0f, (float) b.getHeight() * 0.42f), 0.18f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

juce::Label* ConsoleLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (mono (12.5f));
    l->setColour (juce::Label::textColourId, cream);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setJustificationType (juce::Justification::centred);
    return l;
}

juce::Rectangle<int> ConsoleLook::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::AttributedString s;
    s.append (text, font (13.0f), cream);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 320.0f);
    const int w = (int) tl.getWidth() + 22, h = (int) tl.getHeight() + 16;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 12,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}

void ConsoleLook::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (juce::Colour (0xf01c1a17));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (amber.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    juce::AttributedString s;
    s.append (text, font (13.0f), cream);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 320.0f);
    tl.draw (g, r.reduced (11.0f, 8.0f));
}
