#include "SunburstLook.h"

namespace
{
    float hash2 (int x, int y, unsigned seed)
    {
        unsigned h = (unsigned) x * 374761393u + (unsigned) y * 668265263u + seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        h ^= h >> 16;
        return (float) (h & 0xffffff) / (float) 0xffffff;
    }

    float smooth (float t) { return t * t * (3.0f - 2.0f * t); }

    float valueNoise (float x, float y, unsigned seed)
    {
        const int xi = (int) std::floor (x), yi = (int) std::floor (y);
        const float fx = smooth (x - (float) xi), fy = smooth (y - (float) yi);
        const float a = hash2 (xi, yi, seed), b = hash2 (xi + 1, yi, seed);
        const float c = hash2 (xi, yi + 1, seed), d = hash2 (xi + 1, yi + 1, seed);
        return juce::jmap (fy, juce::jmap (fx, a, b), juce::jmap (fx, c, d));
    }

    float fbm (float x, float y, unsigned seed)
    {
        float v = 0.0f, amp = 0.5f;
        for (int o = 0; o < 4; ++o)
        {
            v += amp * valueNoise (x, y, seed + (unsigned) o * 101u);
            x *= 2.03f; y *= 2.03f; amp *= 0.5f;
        }
        return v;
    }

    juce::PixelARGB toPixel (float r, float g, float b)
    {
        auto c = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, (int) std::lround (v * 255.0f)); };
        return juce::PixelARGB (255, c (r), c (g), c (b));
    }
}

namespace Sun
{
    juce::Font font (float height, bool bold)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    juce::Font wide (float height, float kerning, bool bold)
    {
        return font (height, bold).withExtraKerningFactor (kerning);
    }

    juce::Font mono (float height)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::bold));
    }

    juce::Image makeWood (int w, int h, juce::Colour base, unsigned seed, bool vertical)
    {
        juce::Image img (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), false);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
        const float br = base.getFloatRed(), bg = base.getFloatGreen(), bb = base.getFloatBlue();
        for (int py = 0; py < h; ++py)
            for (int px = 0; px < w; ++px)
            {
                // Grain runs along x (or y when vertical).
                const float along = (float) (vertical ? py : px), across = (float) (vertical ? px : py);
                const float warp = 9.0f * fbm (along * 0.004f, across * 0.03f, seed);
                const float rings = 0.5f + 0.5f * std::sin (across * 0.55f + warp * 2.2f);
                const float fine = valueNoise (along * 0.02f, across * 1.3f, seed + 7u);
                const float pores = hash2 ((int) (along * 0.25f), (int) across, seed + 3u) > 0.985f ? -0.18f : 0.0f;
                const float k = 0.72f + 0.22f * rings + 0.16f * (fine - 0.5f) + pores;
                bd.setPixelColour (px, py, juce::Colour (toPixel (br * k, bg * k, bb * k)));
            }
        return img;
    }

    juce::Image makeSunburst (int w, int h)
    {
        juce::Image img (juce::Image::RGB, juce::jmax (1, w), juce::jmax (1, h), false);
        juce::Image::BitmapData bd (img, juce::Image::BitmapData::writeOnly);
        struct Stop { float pos, r, g, b; };
        const Stop stops[] = { { 0.00f, 1.00f, 0.83f, 0.42f }, { 0.22f, 0.96f, 0.65f, 0.19f },
                               { 0.42f, 0.85f, 0.40f, 0.10f }, { 0.62f, 0.61f, 0.18f, 0.05f },
                               { 0.82f, 0.29f, 0.07f, 0.02f }, { 1.00f, 0.11f, 0.02f, 0.01f } };
        const float cx = w * 0.5f, cy = h * 0.42f, rx = w * 0.62f, ry = h * 0.78f;
        for (int py = 0; py < h; ++py)
            for (int px = 0; px < w; ++px)
            {
                const float dx = ((float) px - cx) / rx, dy = ((float) py - cy) / ry;
                // Flamed maple: the figure wiggles the burst a little.
                const float flame = 0.035f * std::sin ((float) px * 0.09f + 5.0f * fbm ((float) px * 0.006f, (float) py * 0.0025f, 11u));
                float d = juce::jlimit (0.0f, 1.0f, std::sqrt (dx * dx + dy * dy) + flame);
                int s = 0;
                while (s < 4 && d > stops[s + 1].pos) ++s;
                const auto& a = stops[s];
                const auto& b = stops[s + 1];
                const float t = (d - a.pos) / (b.pos - a.pos);
                const float grain = 0.94f + 0.06f * valueNoise ((float) px * 0.5f, (float) py * 0.01f, 5u);
                bd.setPixelColour (px, py, juce::Colour (toPixel ((a.r + (b.r - a.r) * t) * grain,
                                                                  (a.g + (b.g - a.g) * t) * grain,
                                                                  (a.b + (b.b - a.b) * t) * grain)));
            }
        return img;
    }

    void drawBinding (juce::Graphics& g, juce::Rectangle<float> r, float radius)
    {
        g.setColour (cream);
        g.drawRoundedRectangle (r, radius, 2.4f);
        g.setColour (darkWood);
        g.drawRoundedRectangle (r.reduced (2.4f), juce::jmax (0.0f, radius - 2.4f), 2.4f);
        g.setColour (cream.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (4.6f), juce::jmax (0.0f, radius - 4.6f), 1.2f);
    }

    void drawScreen (juce::Graphics& g, juce::Rectangle<float> r, const juce::Image& wood)
    {
        // Shadow.
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 5.0f).expanded (4.0f), 14.0f);
        // Wood bezel.
        {
            juce::Graphics::ScopedSaveState s (g);
            juce::Path p;
            p.addRoundedRectangle (r.expanded (8.0f), 14.0f);
            g.reduceClipRegion (p);
            g.drawImage (wood, r.expanded (8.0f), juce::RectanglePlacement::fillDestination);
            g.setColour (juce::Colours::black.withAlpha (0.25f));
            g.fillPath (p);
        }
        g.setColour (cream);
        g.drawRoundedRectangle (r.expanded (8.0f), 14.0f, 1.8f);
        g.setColour (cream.withAlpha (0.7f));
        g.drawRoundedRectangle (r.expanded (1.0f), 10.0f, 1.2f);
        // Glass.
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff160803), r.getX(), r.getY(),
                                                 juce::Colour (0xff070201), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 10.0f, 1.0f);
    }

    void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::Image& wood, const juce::String& title)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (r.translated (0.0f, 6.0f).expanded (3.0f), 14.0f);
        {
            juce::Graphics::ScopedSaveState s (g);
            juce::Path p;
            p.addRoundedRectangle (r, 12.0f);
            g.reduceClipRegion (p);
            g.drawImage (wood, r, juce::RectanglePlacement::fillDestination);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), r.getX(), r.getY(),
                                                     juce::Colours::black.withAlpha (0.25f), r.getX(), r.getBottom(), false));
            g.fillPath (p);
        }
        drawBinding (g, r, 12.0f);
        if (title.isNotEmpty())
        {
            const juce::Point<float> dot (r.getX() + 26.0f, r.getY() + 28.0f);
            g.setColour (amber.withAlpha (0.35f));
            g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (dot));
            g.setColour (amber);
            g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (dot));
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.setFont (wide (16.0f, 0.42f));
            g.drawText (title, juce::Rectangle<float> (r.getX() + 40.0f, r.getY() + 16.0f, 400.0f, 26.0f).translated (0, 1.5f),
                        juce::Justification::centredLeft);
            g.setColour (juce::Colour (0xffffe2a8));
            g.drawText (title, juce::Rectangle<float> (r.getX() + 40.0f, r.getY() + 16.0f, 400.0f, 26.0f),
                        juce::Justification::centredLeft);
        }
    }

    void drawScrew (juce::Graphics& g, juce::Point<float> c, float radius)
    {
        auto r = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (r.translated (0.0f, 1.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff0cc), r.getX() + radius * 0.6f, r.getY() + radius * 0.5f,
                                                 juce::Colour (0xff4a3015), r.getRight(), r.getBottom(), true));
        g.fillEllipse (r);
        g.setColour (juce::Colour (0xff3a2410));
        juce::Path slot;
        slot.addRectangle (-radius * 0.75f, -0.8f, radius * 1.5f, 1.6f);
        g.fillPath (slot, juce::AffineTransform::rotation (0.6f).translated (c));
    }

    void drawLcd (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, float h,
                  juce::Justification j, juce::Colour colour)
    {
        g.setColour (glass);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r.reduced (1.0f), 5.0f, 1.5f);
        g.setColour (cream.withAlpha (0.9f));
        g.drawRoundedRectangle (r, 5.0f, 1.3f);
        g.setFont (mono (h));
        const auto tr = r.reduced (10.0f, 0.0f);
        g.setColour (colour.withAlpha (0.28f));
        g.drawText (text, tr.translated (0.0f, 0.5f).expanded (0.6f, 0.0f), j, true);
        g.setColour (colour);
        g.drawText (text, tr, j, true);
    }

    void drawLabel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& text, float h,
                    juce::Justification j, juce::Colour colour)
    {
        g.setFont (wide (h, 0.28f, false));
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawText (text, r.translated (0.0f, 1.0f), j, true);
        g.setColour (colour);
        g.drawText (text, r, j, true);
    }

    void drawBadge (juce::Graphics& g, juce::Point<float> c, float radius)
    {
        auto r = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (c);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (r.translated (0.0f, 4.0f).expanded (3.0f));
        g.setColour (juce::Colour (0xff3a1606));
        g.fillEllipse (r.expanded (5.0f));
        g.setColour (cream);
        g.drawEllipse (r.expanded (3.0f), 2.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6b3a1a), r.getX() + radius * 0.7f, r.getY() + radius * 0.6f,
                                                 juce::Colour (0xff2b1206), r.getRight(), r.getBottom(), true));
        g.fillEllipse (r);

        // A snare drum with two sticks.
        const float s = radius / 35.0f;
        juce::Path drum;
        drum.addCentredArc (c.x, c.y - 6.0f * s, 22.0f * s, 7.5f * s, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
        juce::Path body;
        body.startNewSubPath (c.x - 22.0f * s, c.y - 6.0f * s);
        body.lineTo (c.x - 22.0f * s, c.y + 10.0f * s);
        body.addCentredArc (c.x, c.y + 10.0f * s, 22.0f * s, 7.5f * s, 0.0f,
                            -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, false);
        body.lineTo (c.x + 22.0f * s, c.y - 6.0f * s);
        g.setColour (juce::Colour (0xffffcf6e));
        g.strokePath (drum, juce::PathStrokeType (3.0f * s));
        g.strokePath (body, juce::PathStrokeType (3.0f * s));
        g.setColour (juce::Colour (0xfffff1cc));
        g.drawLine (c.x - 15.0f * s, c.y - 27.0f * s, c.x + 3.0f * s, c.y - 10.0f * s, 3.2f * s);
        g.drawLine (c.x + 17.0f * s, c.y - 27.0f * s, c.x - 1.0f * s, c.y - 10.0f * s, 3.2f * s);
    }
}

//==============================================================================
SunburstLookAndFeel::SunburstLookAndFeel()
{
    setColour (juce::TextEditor::backgroundColourId, Sun::glass);
    setColour (juce::TextEditor::textColourId, Sun::amber);
    setColour (juce::TextEditor::outlineColourId, Sun::cream);
    setColour (juce::TextEditor::focusedOutlineColourId, Sun::amber);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff2a1206));
    setColour (juce::TooltipWindow::textColourId, Sun::creamText);
    setColour (juce::TooltipWindow::outlineColourId, Sun::cream);
}

void SunburstLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                            float startAngle, float endAngle, juce::Slider&)
{
    auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto c = bounds.getCentre();
    const float rTicks = size * 0.5f;
    const float rKnob = size * 0.34f;

    // LED ticks.
    const int ticks = 31;
    for (int i = 0; i < ticks; ++i)
    {
        const float t = (float) i / (float) (ticks - 1);
        const float a = startAngle + t * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
        const bool on = t <= pos + 1.0e-4f;
        const juce::Point<float> p1 (c.x + std::cos (a) * (rTicks - 9.0f), c.y + std::sin (a) * (rTicks - 9.0f));
        const juce::Point<float> p2 (c.x + std::cos (a) * (rTicks - 2.0f), c.y + std::sin (a) * (rTicks - 2.0f));
        if (on)
        {
            g.setColour (Sun::amber.withAlpha (0.35f));
            g.drawLine ({ p1, p2 }, 5.0f);
        }
        g.setColour (on ? Sun::amberHot : juce::Colour (0xff3a1d0c));
        g.drawLine ({ p1, p2 }, 2.4f);
    }

    // Knob body: dark wood with a cream ring.
    auto kr = juce::Rectangle<float> (rKnob * 2.0f, rKnob * 2.0f).withCentre (c);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (kr.translated (0.0f, 4.0f));
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8a5326), kr.getX() + rKnob * 0.7f, kr.getY() + rKnob * 0.5f,
                                             juce::Colour (0xff1d0a03), kr.getRight(), kr.getBottom(), true));
    g.fillEllipse (kr);
    g.setColour (Sun::cream);
    g.drawEllipse (kr, 2.4f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.fillEllipse (kr.reduced (rKnob * 0.25f).translated (-rKnob * 0.15f, -rKnob * 0.2f));

    const float a = startAngle + pos * (endAngle - startAngle) - juce::MathConstants<float>::halfPi;
    g.setColour (juce::Colour (0xfffff1cc));
    g.drawLine (c.x + std::cos (a) * rKnob * 0.32f, c.y + std::sin (a) * rKnob * 0.32f,
                c.x + std::cos (a) * rKnob * 0.86f, c.y + std::sin (a) * rKnob * 0.86f, 4.0f);
}

void SunburstLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r.translated (0.0f, down ? 1.0f : 3.0f), 8.0f);
    const auto top = juce::Colour (0xff3a1a08), bottom = juce::Colour (0xff1d0a03);
    g.setGradientFill (juce::ColourGradient (hi ? top.brighter (0.25f) : top, r.getX(), r.getY(),
                                             bottom, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r.translated (0.0f, down ? 1.0f : 0.0f), 8.0f);
    g.setColour (Sun::cream);
    g.drawRoundedRectangle (r.translated (0.0f, down ? 1.0f : 0.0f), 8.0f, 1.6f);
}

void SunburstLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    g.setFont (Sun::wide (13.0f, 0.25f));
    g.setColour (b.isEnabled() ? juce::Colour (0xffffdca0) : juce::Colour (0xff8a6a4a));
    g.drawText (b.getButtonText(), b.getLocalBounds().translated (0, down ? 1 : 0), juce::Justification::centred);
}
