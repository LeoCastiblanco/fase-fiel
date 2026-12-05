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
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8d8d0), p.x - 3.0f, p.y - 3.0f, juce::Colour (0xff7a7c78), p.x + 3.0f, p.y + 3.0f, false));
        g.fillEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f);
        g.setColour (juce::Colour (0xff3a3d3a));
        g.drawEllipse (p.x - 3.5f, p.y - 3.5f, 7.0f, 7.0f, 0.8f);
        g.drawLine (p.x - 2.0f, p.y + 2.0f, p.x + 2.0f, p.y - 2.0f, 0.9f);
    }
}

const juce::Image& enamel (int w, int h)
{
    static juce::Image img;
    if (img.getWidth() != w || img.getHeight() != h)
    {
        img = juce::Image (juce::Image::ARGB, w, h, true);
        juce::Graphics g (img);
        juce::Random rng (1963);
        for (int i = 0; i < w * h / 9; ++i)
        {
            const float x = rng.nextFloat() * (float) w, y = rng.nextFloat() * (float) h, s = 0.8f + rng.nextFloat() * 1.8f;
            g.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.025f + rng.nextFloat() * 0.035f));
            g.fillEllipse (x, y, s, s);
        }
    }
    return img;
}

void drawCrtGlass (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Graphics::ScopedSaveState s (g);
    juce::Path clip;
    clip.addRoundedRectangle (r, 14.0f);
    g.reduceClipRegion (clip);
    for (float y = r.getY(); y < r.getBottom(); y += 3.0f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.fillRect (r.getX(), y, r.getWidth(), 1.0f);
    }
    juce::ColourGradient vig (juce::Colours::transparentBlack, r.getCentreX(), r.getCentreY(),
                              juce::Colours::black.withAlpha (0.55f), r.getX(), r.getY(), true);
    g.setGradientFill (vig);
    g.fillRect (r);
    // a soft reflection across the top of the glass
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), 0, r.getY(), juce::Colours::transparentWhite, 0, r.getY() + r.getHeight() * 0.35f, false));
    g.fillRoundedRectangle (r.reduced (6.0f).withHeight (r.getHeight() * 0.35f), 12.0f);
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    // A recessed enamel plate with a bevelled edge.
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.expanded (2.0f).translated (0.0f, 1.5f), 6.0f);
    g.setGradientFill (juce::ColourGradient (panel.brighter (0.08f), 0, r.getY(), panel.darker (0.15f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawLine (r.getX() + 6.0f, r.getBottom() - 0.5f, r.getRight() - 6.0f, r.getBottom() - 0.5f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.drawLine (r.getX() + 6.0f, r.getY() + 0.5f, r.getRight() - 6.0f, r.getY() + 0.5f, 1.2f);
    g.setColour (edge);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    if (title.isNotEmpty())
    {
        // engraved label: dark cut with a light lip below
        g.setFont (wide (11.0f, 0.3f));
        auto t = r.withHeight (26.0f).withTrimmedLeft (16.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawText (title, t.translated (0.0f, -1.0f), juce::Justification::centredLeft, false);
        g.setColour (cream);
        g.drawText (title, t, juce::Justification::centredLeft, false);
        g.setColour (cream.withAlpha (0.35f));
        g.fillRect (r.getX() + 16.0f, r.getY() + 24.0f, r.getWidth() - 32.0f, 1.0f);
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

    // Engraved scale 0..10, like the old desks.
    g.setFont (wide (8.5f, 0.0f));
    for (int i = 0; i <= 10; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 10.0f;
        const float r0 = r + 1.0f, r1 = r + (i % 5 == 0 ? 5.0f : 3.0f);
        g.setColour (cream.withAlpha (i % 5 == 0 ? 0.9f : 0.55f));
        g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.0f);
        if (i % 5 == 0 && w > 90)
        {
            const float rt = r + 12.0f;
            g.drawText (juce::String (i), juce::Rectangle<float> (c.x + rt * std::sin (a) - 8.0f, c.y - rt * std::cos (a) - 6.0f, 16.0f, 12.0f),
                        juce::Justification::centred, false);
        }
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

    // Bakelite knob: silver skirt, knurled black body, glossy cap, cream pointer line.
    const float kr = r - 8.0f;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - kr, c.y - kr + 3.0f, kr * 2.0f, kr * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe4e4dc), c.x - kr, c.y - kr, juce::Colour (0xff6d706b), c.x + kr, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    const float kb = kr * 0.80f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3632), c.x, c.y - kb, juce::Colour (0xff0b0a09), c.x, c.y + kb, false));
    g.fillEllipse (c.x - kb, c.y - kb, kb * 2.0f, kb * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    for (int i = 0; i < 36; ++i)
    {
        const float a = angle + juce::MathConstants<float>::twoPi * (float) i / 36.0f;
        g.drawLine (c.x + (kb - 3.0f) * std::sin (a), c.y - (kb - 3.0f) * std::cos (a), c.x + kb * std::sin (a), c.y - kb * std::cos (a), 1.0f);
    }
    const float ki = kb * 0.70f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4540), c.x - ki * 0.4f, c.y - ki, juce::Colour (0xff151311), c.x, c.y + ki, false));
    g.fillEllipse (c.x - ki, c.y - ki, ki * 2.0f, ki * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillEllipse (c.x - ki * 0.6f, c.y - ki * 0.85f, ki * 0.9f, ki * 0.45f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -kb + 2.0f, 3.0f, kb * 0.62f, 1.2f);
    g.setColour (cream);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void ConsoleLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    auto sw = r.removeFromLeft (40.0f).withSizeKeepingCentre (36.0f, 18.0f);
    g.setColour (on ? amber.withAlpha (0.9f) : juce::Colour (0xff222824));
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
        g.setGradientFill (juce::ColourGradient (ivory.brighter (highlighted ? 0.12f : 0.05f), 0, r.getY(), ivory.darker (0.28f), 0, r.getBottom(), false));
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 4.0f);
    if (on) g.setGradientFill (juce::ColourGradient (accent.brighter (0.25f), 0, r.getY(), accent.darker (0.2f), 0, r.getBottom(), false));
    else g.setGradientFill (juce::ColourGradient (ivory.brighter (highlighted ? 0.12f : 0.05f), 0, r.getY(), ivory.darker (0.28f), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawLine (r.getX() + 4.0f, r.getY() + 1.0f, r.getRight() - 4.0f, r.getY() + 1.0f, 1.0f);
    g.setColour (on ? accent.darker (0.5f) : juce::Colour (0xff6f6754));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    if (down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.2f));
        g.fillRoundedRectangle (r, 6.0f);
    }
}

void ConsoleLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    auto c = on ? b.findColour (juce::TextButton::textColourOnId) : juce::Colour (0xff2a2620);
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
    g.setColour (juce::Colour (0xf0262d28));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (amber.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    juce::AttributedString s;
    s.append (text, font (13.0f), cream);
    juce::TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 320.0f);
    tl.draw (g, r.reduced (11.0f, 8.0f));
}
