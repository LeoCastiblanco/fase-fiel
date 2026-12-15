#include "SeventyLook.h"
#include "BinaryData.h"

namespace look
{
juce::Colour trackColour (int t)
{
    const juce::uint32 c[] = { 0xffe8a33d, 0xffe06b2c, 0xffc9a46a, 0xffe8d28a, 0xffd9c070, 0xffb5562a, 0xffa0703a, 0xfff0c75e };
    return juce::Colour (c[juce::jlimit (0, 7, t)]);
}

static juce::Typeface::Ptr face (const void* d, int n)
{
    return juce::Typeface::createSystemTypefaceFor (d, (size_t) n);
}

juce::Font title (float h)
{
    static auto tf = face (BinaryData::BebasNeue_ttf, BinaryData::BebasNeue_ttfSize);
    return juce::Font (juce::FontOptions (tf).withHeight (h));
}
juce::Font bold (float h)
{
    static auto tf = face (BinaryData::InterBold_ttf, BinaryData::InterBold_ttfSize);
    return juce::Font (juce::FontOptions (tf).withHeight (h));
}
juce::Font heavy (float h)
{
    static auto tf = face (BinaryData::InterExtraBold_ttf, BinaryData::InterExtraBold_ttfSize);
    return juce::Font (juce::FontOptions (tf).withHeight (h));
}
juce::Font serif (float h, bool italic)
{
    static auto reg = face (BinaryData::LibreBaskervilleRegular_ttf, BinaryData::LibreBaskervilleRegular_ttfSize);
    static auto ita = face (BinaryData::LibreBaskervilleItalic_ttf, BinaryData::LibreBaskervilleItalic_ttfSize);
    return juce::Font (juce::FontOptions (italic ? ita : reg).withHeight (h));
}
juce::Font spaced (juce::Font f, float k) { f.setExtraKerningFactor (k); return f; }

void drawKnob (juce::Graphics& g, juce::Rectangle<float> r, float v, bool enabled)
{
    const float D = juce::jmin (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const float R = D * 0.5f - D * 0.12f;
    const float start = juce::MathConstants<float>::pi * -0.75f, span = juce::MathConstants<float>::pi * 1.5f;
    const float ang = start + span * juce::jlimit (0.0f, 1.0f, v);

    // dot scale
    for (int i = 0; i < 11; ++i)
    {
        const float a = start + span * (float) i / 10.0f, rr = R + D * 0.07f;
        const float d = (i % 5 == 0) ? D * 0.055f : D * 0.04f;
        g.setColour (juce::Colour (0xff5a3e28).withAlpha (enabled ? 1.0f : 0.4f));
        g.fillEllipse (c.x + rr * std::sin (a) - d * 0.5f, c.y - rr * std::cos (a) - d * 0.5f, d, d);
    }
    // shadow
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - R, c.y - R + D * 0.05f, R * 2.0f, R * 2.0f);
    // skirt (black, knurled)
    {
        juce::ColourGradient sk (juce::Colour (0xff4a3626), c.x, c.y - R * 0.3f, juce::Colour (0xff0e0906), c.x, c.y + R, true);
        g.setGradientFill (sk);
        g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        for (int i = 0; i < 48; ++i)
        {
            const float a = ang + (float) i * juce::MathConstants<float>::twoPi / 48.0f;
            g.drawLine (c.x + (R - 0.5f) * std::sin (a), c.y - (R - 0.5f) * std::cos (a),
                        c.x + (R - D * 0.06f) * std::sin (a), c.y - (R - D * 0.06f) * std::cos (a), 0.8f);
        }
    }
    // cap
    const float cap = R * 0.8f;
    {
        juce::ColourGradient cg (juce::Colour (0xfffffaf0), c.x - cap * 0.35f, c.y - cap * 0.45f,
                                 juce::Colour (0xff9c8258), c.x + cap * 0.6f, c.y + cap * 0.8f, true);
        cg.addColour (0.35, juce::Colour (0xffefe2c4));
        cg.addColour (0.8, juce::Colour (0xffc7ae80));
        g.setGradientFill (cg);
        g.fillEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f);
        g.setColour (juce::Colour (0xff6b5434));
        g.drawEllipse (c.x - cap, c.y - cap, cap * 2.0f, cap * 2.0f, 0.6f);
    }
    // pointer: light line on the skirt, dark line on the cap
    auto at = [&] (float rad) { return juce::Point<float> (c.x + rad * std::sin (ang), c.y - rad * std::cos (ang)); };
    g.setColour (juce::Colour (0xfff3e6c8));
    g.drawLine ({ at (R - 1.0f), at (cap * 0.25f) }, D * 0.045f);
    g.setColour (juce::Colour (0xff2a1d12));
    g.drawLine ({ at (cap - 0.5f), at (cap * 0.25f) }, D * 0.042f);
    // glossy highlight
    {
        juce::ColourGradient hl (juce::Colours::white.withAlpha (0.5f), c.x, c.y - cap * 0.8f,
                                 juce::Colours::white.withAlpha (0.0f), c.x, c.y, false);
        g.setGradientFill (hl);
        g.fillEllipse (c.x - cap * 0.8f, c.y - cap * 0.78f, cap * 1.1f, cap * 0.65f);
    }
    if (! enabled)
    {
        g.setColour (juce::Colour (0xffd9c49b).withAlpha (0.5f));
        g.fillEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f);
    }
}

void drawScrew (juce::Graphics& g, float cx, float cy, float r)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (cx - r, cy - r + 1.0f, r * 2, r * 2);
    juce::ColourGradient sg (juce::Colour (0xffd8cbb2), cx - r * 0.4f, cy - r * 0.4f, juce::Colour (0xff7a6a52), cx + r, cy + r, true);
    g.setGradientFill (sg);
    g.fillEllipse (cx - r, cy - r, r * 2, r * 2);
    g.setColour (juce::Colour (0xff4a3a2a));
    g.drawLine (cx - r * 0.7f, cy + r * 0.45f, cx + r * 0.7f, cy - r * 0.45f, 1.0f);
}

void drawPlate (juce::Graphics& g, juce::Rectangle<float> r, bool dark, float radius)
{
    g.setColour (juce::Colours::black.withAlpha (dark ? 0.45f : 0.3f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), radius);
    juce::ColourGradient pg (dark ? juce::Colour (0xff2a1d13) : juce::Colour (0xffe0cda5), r.getX(), r.getY(),
                             dark ? juce::Colour (0xff1a110b) : juce::Colour (0xffd2bc90), r.getX(), r.getBottom(), false);
    g.setGradientFill (pg);
    g.fillRoundedRectangle (r, radius);
    g.setColour (dark ? juce::Colours::white.withAlpha (0.07f) : juce::Colours::white.withAlpha (0.55f));
    g.drawLine (r.getX() + radius, r.getY() + 0.7f, r.getRight() - radius, r.getY() + 0.7f, 1.0f);
    g.setColour (dark ? juce::Colours::black.withAlpha (0.5f) : juce::Colour (0xffc4ae82));
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
}

void drawPad (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour body, bool lit, float glow, float radius)
{
    if (glow > 0.0f)
    {
        g.setColour (body.withAlpha (0.35f * glow));
        g.fillRoundedRectangle (r.expanded (3.0f), radius + 3.0f);
    }
    g.setColour (juce::Colour (0x593c2814));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), radius);
    juce::ColourGradient pg (body.brighter (lit ? 0.25f : 0.08f), r.getX(), r.getY(), body.darker (lit ? 0.12f : 0.08f), r.getX(), r.getBottom(), false);
    g.setGradientFill (pg);
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (lit ? 0.45f : 0.65f));
    g.drawLine (r.getX() + radius, r.getY() + 0.8f, r.getRight() - radius, r.getY() + 0.8f, 1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.12f));
    g.drawLine (r.getX() + radius * 0.6f, r.getBottom() - 1.0f, r.getRight() - radius * 0.6f, r.getBottom() - 1.0f, 2.0f);
}

/** Smooth value noise (for the wood grain). */
static float vnoise (float x, float y, int seed)
{
    auto h = [seed] (int xi, int yi)
    {
        juce::uint32 n = (juce::uint32) (xi * 374761393 + yi * 668265263 + seed * 2246822519u);
        n = (n ^ (n >> 13)) * 1274126177u;
        return (float) ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
    };
    const int xi = (int) std::floor (x), yi = (int) std::floor (y);
    const float fx = x - (float) xi, fy = y - (float) yi;
    const float sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
    const float a = h (xi, yi), b = h (xi + 1, yi), c = h (xi, yi + 1), d = h (xi + 1, yi + 1);
    return juce::jmap (sy, juce::jmap (sx, a, b), juce::jmap (sx, c, d));
}

juce::Image woodImage (int w, int h, int seed)
{
    juce::Image img (juce::Image::RGB, w, h, false);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            const float warp = vnoise (x * 0.05f, y * 0.004f, seed) * 6.0f + vnoise (x * 0.2f, y * 0.02f, seed + 1) * 1.2f;
            const float grain = 0.5f + 0.5f * std::sin ((x * 0.35f + warp) * 2.2f);
            const float fine = vnoise (x * 0.9f, y * 0.08f, seed + 2);
            const float v = juce::jlimit (0.0f, 1.0f, 0.55f * grain + 0.3f * fine + 0.15f);
            const juce::Colour dark (0xff3a1e0c), light (0xff7a4422);
            bd.setPixelColour (x, y, dark.interpolatedWith (light, v));
        }
    return img;
}

juce::Image grainImage (int size)
{
    juce::Image img (juce::Image::ARGB, size, size, true);
    juce::Random r (9);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const float v = r.nextFloat();
            bd.setPixelColour (x, y, (v > 0.5f ? juce::Colours::white : juce::Colour (0xff3a2410)).withAlpha (std::abs (v - 0.5f) * 0.16f));
        }
    return img;
}
} // namespace look

//==============================================================================
SeventyLook::SeventyLook()
{
    setColour (juce::PopupMenu::backgroundColourId, look::brown);
    setColour (juce::PopupMenu::textColourId, look::cream);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, look::orange);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, look::gold);
    setColour (juce::ComboBox::textColourId, look::cream);
    setColour (juce::ComboBox::arrowColourId, look::gold);
    setColour (juce::Label::textColourId, look::ink);
    setColour (juce::TextButton::textColourOffId, look::ink);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::Slider::textBoxTextColourId, look::cream);
    setColour (juce::TooltipWindow::backgroundColourId, look::brown);
    setColour (juce::TooltipWindow::textColourId, look::cream);
    setColour (juce::TooltipWindow::outlineColourId, look::brownLt);
    setColour (juce::BubbleComponent::backgroundColourId, look::brown);
    setColour (juce::BubbleComponent::outlineColourId, look::gold);
    setColour (juce::AlertWindow::backgroundColourId, look::brown);
}

void SeventyLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& s)
{
    look::drawKnob (g, juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h), pos, s.isEnabled());
}

void SeventyLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    const auto style = b.getProperties()["style"].toString();
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    if (style == "chip" || style == "box")
    {
        const auto base = on ? look::gold : (style == "box" ? juce::Colour (0xff342418) : look::brownMd);
        juce::ColourGradient cg (base.brighter (over ? 0.15f : 0.05f), r.getX(), r.getY(), base.darker (0.2f), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawLine (r.getX() + 3, r.getY() + 0.7f, r.getRight() - 3, r.getY() + 0.7f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
        return;
    }
    if (style == "crush")
    {
        if (on)
        {
            g.setColour (look::orange.withAlpha (0.35f));
            g.fillRoundedRectangle (r.expanded (3.0f), 7.0f);
        }
        g.setColour (look::brown);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (on ? look::orange : look::brownLt);
        g.drawRoundedRectangle (r, 4.0f, 1.2f);
        return;
    }
    if (style == "play")
    {
        const auto col = on ? look::orange.brighter (0.15f) : look::orange.darker (0.15f);
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.fillEllipse (r.translated (0, 1.5f));
        juce::ColourGradient cg (col.brighter (0.25f), r.getX(), r.getY(), col.darker (0.2f), r.getX(), r.getBottom(), false);
        g.setGradientFill (cg);
        g.fillEllipse (r);
        if (on) { g.setColour (look::orange.withAlpha (0.4f)); g.drawEllipse (r.expanded (2.0f), 2.0f); }
        return;
    }
    // rubber pad (patterns, variations, M / S)
    juce::Colour body = look::creamDk;
    if (on) body = style == "var" ? look::brown : style == "mute" ? look::rust : style == "solo" ? look::gold : look::orange;
    look::drawPad (g, r, body, on, on ? 0.8f : 0.0f, 5.0f);
    if (down) { g.setColour (juce::Colours::black.withAlpha (0.1f)); g.fillRoundedRectangle (r, 5.0f); }
    if (b.getProperties()["queued"]) { g.setColour (look::orange); g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 2.0f); }
}

void SeventyLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto style = b.getProperties()["style"].toString();
    const bool on = b.getToggleState();
    juce::Colour c = look::ink.withAlpha (0.85f);
    if (style == "chip" || style == "box") c = on ? look::brown : look::tan;
    else if (style == "crush") c = on ? look::gold : look::tan;
    else if (style == "var") c = on ? look::gold : look::ink.withAlpha (0.8f);
    else if (style == "play") c = juce::Colours::white;
    else if (on) c = juce::Colours::white;
    if (! b.isEnabled()) c = c.withAlpha (0.4f);
    g.setColour (c);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 1), juce::Justification::centred, 2, 0.8f);
}

juce::Font SeventyLook::getTextButtonFont (juce::TextButton& b, int h)
{
    const float sz = b.getProperties().contains ("fontSize") ? (float) b.getProperties()["fontSize"] : juce::jmin (12.0f, h * 0.45f);
    return look::heavy (sz);
}

void SeventyLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    juce::ColourGradient cg (juce::Colour (0xff3e2b1d), 0, 0, juce::Colour (0xff2a1c12), 0, (float) h, false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawLine (5, 1.2f, (float) w - 5, 1.2f, 1.0f);
    const auto caption = box.getProperties()["caption"].toString();
    if (caption.isNotEmpty())
    {
        g.setColour (look::tan);
        g.setFont (look::spaced (look::heavy (8.5f), 0.08f));
        g.drawText (caption, 12, 5, w - 16, 10, juce::Justification::left);
    }
    juce::Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * (caption.isNotEmpty() ? 0.62f : 0.5f);
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (look::gold);
    g.fillPath (arrow);
}

juce::Font SeventyLook::getComboBoxFont (juce::ComboBox&) { return look::heavy (13.0f); }

void SeventyLook::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    const bool cap = box.getProperties()["caption"].toString().isNotEmpty();
    l.setBounds (8, cap ? 14 : 1, box.getWidth() - 26, box.getHeight() - (cap ? 16 : 2));
    l.setFont (getComboBoxFont (box));
    l.setJustificationType (juce::Justification::centredLeft);
}

juce::Font SeventyLook::getPopupMenuFont() { return look::bold (14.0f); }

void SeventyLook::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (look::brown);
    g.setColour (look::brownLt);
    g.drawRect (0, 0, w, h, 1);
}

juce::Label* SeventyLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::textColourId, look::cream);
    l->setColour (juce::Label::backgroundColourId, look::brown);
    l->setColour (juce::Label::outlineColourId, look::brownLt);
    l->setFont (look::bold (12.0f));
    return l;
}

juce::Font SeventyLook::getLabelFont (juce::Label& l) { return l.getFont(); }
