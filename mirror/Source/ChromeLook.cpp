#include "ChromeLook.h"

namespace Chrome
{
juce::Font font (float height, bool bold)
{
    auto opts = juce::FontOptions().withHeight (height).withStyle (bold ? "Bold" : "Regular");
#if JUCE_MAC
    opts = opts.withName (bold ? "Helvetica Neue Bold" : "Helvetica Neue");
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

void drawPlate (juce::Graphics& g, juce::Rectangle<float> b)
{
    // Polished chrome: diagonal bands of light and shade.
    juce::ColourGradient cg (juce::Colour (0xffe9edf2), b.getX(), b.getY(), juce::Colour (0xff8f98a3), b.getRight(), b.getBottom(), false);
    cg.addColour (0.18, juce::Colour (0xffaeb6c0));
    cg.addColour (0.34, juce::Colour (0xfff4f6f8));
    cg.addColour (0.52, juce::Colour (0xff9aa3ad));
    cg.addColour (0.70, juce::Colour (0xffd9dee4));
    g.setGradientFill (cg);
    g.fillRoundedRectangle (b, 14.0f);
    // fine brushed lines
    for (float y = b.getY(); y < b.getBottom(); y += 2.0f)
    {
        g.setColour (juce::Colours::white.withAlpha (((int) y / 2) % 3 == 0 ? 0.05f : 0.0f));
        g.drawHorizontalLine ((int) y, b.getX(), b.getRight());
    }
    g.setColour (juce::Colours::white.withAlpha (0.5f));
    g.drawRoundedRectangle (b.reduced (1.0f), 14.0f, 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.drawRoundedRectangle (b.reduced (0.5f), 14.0f, 1.0f);
}
}

using namespace Chrome;

ChromeLook::ChromeLook()
{
    setColour (juce::Slider::textBoxTextColourId, inkDim);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, cyan);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::arrowColourId, ink);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xfff0f3f6));
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, dark);
    setColour (juce::PopupMenu::highlightedTextColourId, cyan);
}

void ChromeLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                   float a0, float a1, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight()) - 2.0f;
    const auto c = bounds.getCentre();
    const float R = size * 0.5f;
    const auto neon = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float angle = a0 + pos * (a1 - a0);

    // Tick scale.
    g.setColour (ink.withAlpha (0.8f));
    for (int i = 0; i <= 20; ++i)
    {
        const float a = a0 + (a1 - a0) * (float) i / 20.0f;
        const float r0 = R * 0.88f, r1 = R * (i % 5 == 0 ? 1.0f : 0.95f);
        g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), i % 5 == 0 ? 1.4f : 1.0f);
    }
    // Neon ring (soft glow).
    {
        const float rr = R * 0.80f;
        juce::Path back, arc;
        back.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0, a1, true);
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.strokePath (back, juce::PathStrokeType (3.0f));
        arc.addCentredArc (c.x, c.y, rr, rr, 0.0f, a0, angle, true);
        g.setColour (neon.withAlpha (0.22f));
        g.strokePath (arc, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (neon);
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // Knurled dark skirt.
    const float rs = R * 0.70f;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (c.x - rs, c.y - rs + 3.0f, rs * 2.0f, rs * 2.0f);
    g.setColour (juce::Colour (0xff1b2029));
    g.fillEllipse (c.x - rs, c.y - rs, rs * 2.0f, rs * 2.0f);
    g.setColour (juce::Colour (0xff3a4250));
    for (int i = 0; i < 48; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 48.0f + angle;
        g.drawLine (c.x + rs * 0.86f * std::sin (a), c.y - rs * 0.86f * std::cos (a), c.x + rs * std::sin (a), c.y - rs * std::cos (a), 1.6f);
    }
    // Brushed metal cap (conic shading).
    const float rc = R * 0.56f;
    {
        juce::Path cap;
        cap.addEllipse (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f);
        juce::ColourGradient cg (juce::Colour (0xfff7f9fb), c.x - rc, c.y - rc, juce::Colour (0xff7f8893), c.x + rc, c.y + rc, false);
        cg.addColour (0.5, juce::Colour (0xffc9d0d8));
        g.setGradientFill (cg);
        g.fillPath (cap);
        for (int i = 0; i < 12; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 12.0f;
            g.setColour ((i % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (0.07f));
            juce::Path wedge;
            wedge.addPieSegment (c.x - rc, c.y - rc, rc * 2.0f, rc * 2.0f, a, a + 0.26f, 0.0f);
            g.fillPath (wedge);
        }
        g.setColour (juce::Colour (0xff11161d));
        g.strokePath (cap, juce::PathStrokeType (1.0f));
    }
    // Pointer.
    {
        const float p0 = rc * 0.25f, p1 = rc * 0.92f;
        juce::Line<float> ln (c.x + p0 * std::sin (angle), c.y - p0 * std::cos (angle), c.x + p1 * std::sin (angle), c.y - p1 * std::cos (angle));
        g.setColour (neon.withAlpha (0.3f));
        g.drawLine (ln, 5.0f);
        g.setColour (neon);
        g.drawLine (ln, 2.6f);
    }
}

void ChromeLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                   juce::Slider::SliderStyle, juce::Slider& s)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y + h * 0.5f - 3.0f, (float) w, 6.0f);
    g.setColour (dark);
    g.fillRoundedRectangle (r, 3.0f);
    const auto neon = s.findColour (juce::Slider::rotarySliderFillColourId);
    g.setColour (neon);
    g.fillRoundedRectangle (r.withRight (pos), 3.0f);
    juce::ColourGradient cg (juce::Colour (0xfffafbfc), pos, r.getY() - 6.0f, juce::Colour (0xffaab2bc), pos, r.getBottom() + 6.0f, false);
    g.setGradientFill (cg);
    const auto knob = juce::Rectangle<float> (pos - 7.0f, r.getCentreY() - 8.0f, 14.0f, 16.0f);
    g.fillRoundedRectangle (knob, 3.0f);
    g.setColour (juce::Colour (0xff5d6774));
    g.drawRoundedRectangle (knob, 3.0f, 1.0f);
}

void ChromeLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool isDark = (bool) b.getProperties().getWithDefault ("dark", false);
    const bool on = b.getToggleState() && b.getClickingTogglesState() == false && (bool) b.getProperties().getWithDefault ("segment", false);
    const float rad = 6.0f;
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), rad);
    if (isDark || on)
    {
        g.setColour (dark.brighter (down ? 0.2f : (highlighted ? 0.1f : 0.0f)));
        g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }
    else
    {
        juce::ColourGradient cg (juce::Colour (0xfffafbfc).darker (down ? 0.12f : 0.0f), 0, r.getY(),
                                 juce::Colour (0xffc3cad3).darker (down ? 0.12f : 0.0f).brighter (highlighted ? 0.05f : 0.0f), 0, r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (r, rad);
        g.setColour (juce::Colour (0xff7d8794));
        g.drawRoundedRectangle (r, rad, 1.0f);
    }
    if (! b.isEnabled())
    {
        g.setColour (juce::Colour (0x66d0d5db));
        g.fillRoundedRectangle (r, rad);
    }
}

void ChromeLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool isDark = (bool) b.getProperties().getWithDefault ("dark", false);
    const bool on = b.getToggleState() && (bool) b.getProperties().getWithDefault ("segment", false);
    auto neon = b.findColour (juce::TextButton::textColourOnId);
    auto col = (isDark || on) ? neon : ink;
    if (! b.isEnabled()) col = col.withAlpha (0.4f);
    const float fh = juce::jmin (13.0f, b.getHeight() * 0.45f);
    g.setFont (wide (fh, 0.1f));
    if (isDark || on)
    {
        g.setColour (col.withAlpha (0.25f));
        g.drawText (b.getButtonText(), b.getLocalBounds().translated (0, 0).expanded (1), juce::Justification::centred, false);
    }
    g.setColour (col);
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

juce::Label* ChromeLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (12.0f));
    l->setJustificationType (juce::Justification::centred);
    l->setColour (juce::Label::textColourId, inkDim);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}

void ChromeLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (1.0f);
    juce::ColourGradient cg (juce::Colour (0xfffafbfc), 0, 0, juce::Colour (0xffc3cad3), 0, (float) h, false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colour (0xff7d8794));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 5.0f, ay - 2.5f, ax + 5.0f, ay - 2.5f, ax, ay + 3.5f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId));
    g.fillPath (arrow);
}

juce::Font ChromeLook::getComboBoxFont (juce::ComboBox&) { return wide (11.5f, 0.06f); }

void ChromeLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 28, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font ChromeLook::getPopupMenuFont() { return wide (13.0f, 0.05f); }

juce::Rectangle<int> ChromeLook::getTooltipBounds (const juce::String& text, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const int w = 320;
    juce::AttributedString s;
    s.append (text, font (13.0f), white);
    juce::TextLayout tl;
    tl.createLayout (s, (float) w - 20.0f);
    const int h = (int) tl.getHeight() + 16;
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - w - 8 : pos.x + 12,
                                 pos.y + 18 + h > parent.getBottom() ? pos.y - h - 8 : pos.y + 18, w, h)
        .constrainedWithin (parent);
}

void ChromeLook::drawTooltip (juce::Graphics& g, const juce::String& text, int w, int h)
{
    const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h);
    g.setColour (juce::Colour (0xf0121821));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (cyan.withAlpha (0.6f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    juce::AttributedString s;
    s.append (text, font (13.0f), white);
    juce::TextLayout tl;
    tl.createLayout (s, (float) w - 20.0f);
    tl.draw (g, r.reduced (10.0f, 8.0f));
}
