#include "NeonLookAndFeel.h"

namespace Neon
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

juce::Font mono (float height)
{
    return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultMonospacedFontName())
                                          .withHeight (height).withStyle ("Bold"));
}

juce::Font wide (float height, float kerning, bool bold)
{
    return font (height, bold).withExtraKerningFactor (kerning);
}

juce::Path chamfered (juce::Rectangle<float> r, float c)
{
    juce::Path p;
    p.startNewSubPath (r.getX() + c, r.getY());
    p.lineTo (r.getRight(), r.getY());
    p.lineTo (r.getRight(), r.getBottom() - c);
    p.lineTo (r.getRight() - c, r.getBottom());
    p.lineTo (r.getX(), r.getBottom());
    p.lineTo (r.getX(), r.getY() + c);
    p.closeSubPath();
    return p;
}

void drawGlowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float t)
{
    g.setColour (c.withAlpha (0.10f));
    g.strokePath (p, juce::PathStrokeType (t * 6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.22f));
    g.strokePath (p, juce::PathStrokeType (t * 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (t, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void drawGrid (juce::Graphics& g, juce::Rectangle<float> r, float s, float alpha)
{
    g.setColour (cyan.withAlpha (alpha));
    for (float x = r.getX() + s; x < r.getRight(); x += s) g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
    for (float y = r.getY() + s; y < r.getBottom(); y += s) g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour accent)
{
    const float cut = 16.0f;
    auto shape = chamfered (r, cut);

    g.setGradientFill (juce::ColourGradient (glass.withAlpha (0.85f), 0, r.getY(),
                                             juce::Colour (0xff060e20).withAlpha (0.9f), 0, r.getBottom(), false));
    g.fillPath (shape);
    g.setColour (line.withAlpha (0.8f));
    g.strokePath (shape, juce::PathStrokeType (1.0f));

    // Bright corner brackets.
    juce::Path brackets;
    brackets.startNewSubPath (r.getX(), r.getY() + cut + 18.0f);
    brackets.lineTo (r.getX(), r.getY() + cut);
    brackets.lineTo (r.getX() + cut, r.getY());
    brackets.lineTo (r.getX() + cut + 30.0f, r.getY());
    brackets.startNewSubPath (r.getRight(), r.getBottom() - cut - 18.0f);
    brackets.lineTo (r.getRight(), r.getBottom() - cut);
    brackets.lineTo (r.getRight() - cut, r.getBottom());
    brackets.lineTo (r.getRight() - cut - 30.0f, r.getBottom());
    drawGlowPath (g, brackets, accent, 1.5f);

    if (title.isNotEmpty())
    {
        auto header = juce::Rectangle<float> (r.getX() + 26.0f, r.getY() + 10.0f, r.getWidth() - 40.0f, 20.0f);
        g.setColour (accent);
        g.fillRect (header.getX() - 10.0f, header.getCentreY() - 1.0f, 5.0f, 2.0f);
        g.setFont (wide (12.5f, 0.25f));
        g.setColour (text);
        g.drawText (title, header, juce::Justification::centredLeft, false);
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title);
        g.setColour (line.withAlpha (0.7f));
        g.drawHorizontalLine ((int) header.getCentreY(), header.getX() + tw + 12.0f, r.getRight() - 18.0f);
    }
}
}

using namespace Neon;

NeonLookAndFeel::NeonLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::rotarySliderFillColourId, cyan);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, cyan.withAlpha (0.3f));
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextButton::textColourOffId, cyan);
    setColour (juce::TextButton::textColourOnId, bgBottom);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff0b1a36));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, cyan.withAlpha (0.5f));
}

void NeonLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                        float startAngle, float endAngle, juce::Slider& slider)
{
    const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float outer = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
    const auto c = b.getCentre();
    const float a = startAngle + pos * (endAngle - startAngle);

    // Tick ring: lit up to the value.
    const int ticks = 36;
    for (int i = 0; i <= ticks; ++i)
    {
        const float t = (float) i / ticks;
        const float ang = startAngle + t * (endAngle - startAngle);
        const bool lit = t <= pos + 1.0e-4f;
        const float r1 = outer * 0.86f, r2 = outer * (i % 6 == 0 ? 1.0f : 0.94f);
        g.setColour (lit ? accent : line.withAlpha (0.6f));
        g.drawLine (c.x + r1 * std::sin (ang), c.y - r1 * std::cos (ang),
                    c.x + r2 * std::sin (ang), c.y - r2 * std::cos (ang), lit ? 1.6f : 1.0f);
    }

    // Glowing value arc.
    const float arcR = outer * 0.74f;
    juce::Path track, value;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (line.withAlpha (0.5f));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, a, true);
    drawGlowPath (g, value, accent, 3.0f);

    // Glass centre with a light dot pointer.
    const float capR = outer * 0.56f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff132a52), c.x, c.y - capR,
                                             juce::Colour (0xff040a16), c.x, c.y + capR, false));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (accent.withAlpha (0.35f));
    g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    const auto dot = juce::Point<float> (c.x + capR * 0.68f * std::sin (a), c.y - capR * 0.68f * std::cos (a));
    g.setColour (accent.withAlpha (0.3f));
    g.fillEllipse (dot.x - 5.0f, dot.y - 5.0f, 10.0f, 10.0f);
    g.setColour (ice);
    g.fillEllipse (dot.x - 2.5f, dot.y - 2.5f, 5.0f, 5.0f);
}

void NeonLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromLeft (40.0f).withSizeKeepingCentre (38.0f, 18.0f);
    const bool on = b.getToggleState();

    g.setColour (on ? cyan.withAlpha (0.18f) : juce::Colour (0xff050c1a));
    g.fillRoundedRectangle (sw, 9.0f);
    g.setColour (on ? cyan : line);
    g.drawRoundedRectangle (sw, 9.0f, 1.2f);

    const float kx = on ? sw.getRight() - 16.0f : sw.getX() + 2.0f;
    auto knob = juce::Rectangle<float> (kx, sw.getY() + 2.0f, 14.0f, 14.0f);
    if (on)
    {
        g.setColour (cyan.withAlpha (0.35f));
        g.fillEllipse (knob.expanded (3.0f));
    }
    g.setColour (on ? ice : textDim);
    g.fillEllipse (knob);

    g.setColour (on || highlighted ? text : textDim);
    g.setFont (wide (11.0f, 0.12f));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (8.0f), juce::Justification::centredLeft, false);
}

void NeonLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                            bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    auto shape = chamfered (r, 8.0f);
    const auto accent = b.findColour (juce::TextButton::buttonOnColourId);
    const bool enabled = b.isEnabled();

    g.setColour (accent.withAlpha (! enabled ? 0.02f : (down || b.getToggleState()) ? 0.32f : highlighted ? 0.18f : 0.06f));
    g.fillPath (shape);
    if (enabled && (highlighted || b.getToggleState()))
        drawGlowPath (g, shape, accent, 1.0f);
    else
    {
        g.setColour (enabled ? accent.withAlpha (0.8f) : line.withAlpha (0.6f));
        g.strokePath (shape, juce::PathStrokeType (1.2f));
    }
}

void NeonLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto accent = b.findColour (juce::TextButton::buttonOnColourId);
    auto f = wide (12.0f, 0.2f);
    const float room = (float) b.getWidth() - 10.0f;
    if (juce::GlyphArrangement::getStringWidth (f, b.getButtonText()) > room)
        f = wide (11.0f, 0.08f);   // narrow buttons: tighter letters
    g.setFont (f);
    g.setColour (b.isEnabled() ? accent.interpolatedWith (ice, 0.35f) : textDim.withAlpha (0.45f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

juce::Label* NeonLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (mono (12.5f));
    l->setJustificationType (juce::Justification::centred);
    return l;
}

juce::Font NeonLookAndFeel::getLabelFont (juce::Label& l)
{
    return font (juce::jmax (11.0f, l.getFont().getHeight()));
}
