#include "VintageLookAndFeel.h"

juce::Font Vintage::serif (float height, bool bold)
{
    auto opts = juce::FontOptions().withHeight (height).withStyle (bold ? "Bold" : "Regular");
#if JUCE_MAC
    opts = opts.withName ("Georgia");
#elif JUCE_WINDOWS
    opts = opts.withName ("Georgia");
#else
    opts = opts.withName (juce::Font::getDefaultSerifFontName());
#endif
    return juce::Font (opts);
}

VintageLookAndFeel::VintageLookAndFeel()
{
    using namespace Vintage;
    setColour (juce::Slider::textBoxTextColourId, ivory);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, brass.withAlpha (0.4f));
    setColour (juce::Label::textColourId, ivory);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::ToggleButton::textColourId, ivory);
    setColour (juce::TooltipWindow::backgroundColourId, ivory);
    setColour (juce::TooltipWindow::textColourId, ink);
}

//==============================================================================
void VintageLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                           float startAngle, float endAngle, juce::Slider&)
{
    using namespace Vintage;
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float outer = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float knobR = outer * 0.72f;

    // Scale ticks printed on the panel.
    const int ticks = 11;
    for (int i = 0; i < ticks; ++i)
    {
        const float a = startAngle + (endAngle - startAngle) * (float) i / (float) (ticks - 1);
        const bool major = (i % 5) == 0;
        const float r1 = outer * (major ? 0.84f : 0.88f), r2 = outer * 0.98f;
        g.setColour (ivoryDark.withAlpha (major ? 0.95f : 0.6f));
        g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a),
                    c.x + r2 * std::sin (a), c.y - r2 * std::cos (a), major ? 1.6f : 1.0f);
    }

    // Drop shadow.
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - knobR + 2.0f, c.y - knobR + 3.5f, knobR * 2.0f, knobR * 2.0f);

    // Knurled skirt.
    {
        juce::Path skirt;
        const int teeth = 28;
        for (int i = 0; i <= teeth * 2; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) (teeth * 2);
            const float r = (i % 2 == 0) ? knobR : knobR * 0.94f;
            const auto p = juce::Point<float> (c.x + r * std::sin (a), c.y - r * std::cos (a));
            if (i == 0) skirt.startNewSubPath (p); else skirt.lineTo (p);
        }
        skirt.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b302a), c.x - knobR, c.y - knobR,
                                                 juce::Colour (0xff0e0b09), c.x + knobR, c.y + knobR, false));
        g.fillPath (skirt);
    }

    // Brass cap.
    const float capR = knobR * 0.68f;
    g.setGradientFill (juce::ColourGradient (brass.brighter (0.5f), c.x - capR * 0.6f, c.y - capR * 0.8f,
                                             brassDark, c.x + capR * 0.7f, c.y + capR, true));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    // Concentric machining rings.
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    for (float r = capR * 0.25f; r < capR; r += capR * 0.18f)
        g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.8f);

    // Pointer.
    const float a = startAngle + pos * (endAngle - startAngle);
    const auto tip  = juce::Point<float> (c.x + knobR * 0.92f * std::sin (a), c.y - knobR * 0.92f * std::cos (a));
    const auto base = juce::Point<float> (c.x + capR * 0.25f * std::sin (a), c.y - capR * 0.25f * std::cos (a));
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawLine ({ base.translated (0.8f, 1.2f), tip.translated (0.8f, 1.2f) }, 3.2f);
    g.setColour (ivory);
    g.drawLine ({ base, tip }, 2.6f);
}

//==============================================================================
void VintageLookAndFeel::drawLamp (juce::Graphics& g, juce::Rectangle<float> r, float glow, bool halo)
{
    using namespace Vintage;
    const auto c = r.getCentre();
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;

    if (halo && glow > 0.01f)
    {
        g.setGradientFill (juce::ColourGradient (amber.withAlpha (0.55f * glow), c.x, c.y,
                                                 amber.withAlpha (0.0f), c.x + rad * 2.4f, c.y, true));
        g.fillEllipse (r.expanded (rad * 1.4f));
    }

    // Chrome bezel.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe0d8c8), c.x, c.y - rad,
                                             juce::Colour (0xff5a5048), c.x, c.y + rad, false));
    g.fillEllipse (r);

    // Jewel.
    const auto inner = r.reduced (rad * 0.22f);
    const auto lit = amber.interpolatedWith (juce::Colour (0xffffe6b0), 0.35f);
    const auto off = juce::Colour (0xff5a2e10);
    g.setGradientFill (juce::ColourGradient (off.interpolatedWith (lit, glow).brighter (0.3f), c.x - rad * 0.3f, c.y - rad * 0.3f,
                                             off.interpolatedWith (amber.darker (0.4f), glow), c.x + rad, c.y + rad, true));
    g.fillEllipse (inner);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (inner.getX() + inner.getWidth() * 0.22f, inner.getY() + inner.getHeight() * 0.15f,
                   inner.getWidth() * 0.3f, inner.getHeight() * 0.22f);
}

void VintageLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    using namespace Vintage;
    auto r = b.getLocalBounds().toFloat();
    const float lampSize = juce::jmin (r.getHeight(), 18.0f);
    auto lamp = r.removeFromLeft (lampSize + 4.0f).withSizeKeepingCentre (lampSize, lampSize);
    drawLamp (g, lamp, b.getToggleState() ? 1.0f : 0.0f, false);

    g.setColour (ivory.withAlpha (highlighted ? 1.0f : 0.85f));
    g.setFont (serif (13.0f, true));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), juce::Justification::centredLeft, false);
}

void VintageLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                               bool highlighted, bool down)
{
    using namespace Vintage;
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r.translated (0.0f, down ? 0.5f : 2.0f), 3.0f);

    auto face = r.translated (0.0f, down ? 1.0f : 0.0f);
    auto top = highlighted ? ivory.brighter (0.15f) : ivory;
    g.setGradientFill (juce::ColourGradient (top, face.getX(), face.getY(),
                                             ivoryDark, face.getX(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 3.0f);
    g.setColour (brassDark.withAlpha (0.8f));
    g.drawRoundedRectangle (face, 3.0f, 1.0f);
}

juce::Font VintageLookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return Vintage::serif (juce::jmin (14.0f, (float) h * 0.55f), true);
}

juce::Label* VintageLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Vintage::serif (12.0f));
    l->setJustificationType (juce::Justification::centred);
    l->setColour (juce::Label::textColourId, Vintage::ivoryDark);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    return l;
}

juce::Font VintageLookAndFeel::getLabelFont (juce::Label& l)
{
    return Vintage::serif (juce::jmax (11.0f, l.getFont().getHeight()));
}

//==============================================================================
void VintageLookAndFeel::drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r + 0.8f, c.y - r + 1.2f, r * 2.0f, r * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8cdb8), c.x - r, c.y - r,
                                             juce::Colour (0xff5f564c), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xff2a241f));
    const float dx = r * 0.75f * std::cos (angle), dy = r * 0.75f * std::sin (angle);
    g.drawLine (c.x - dx, c.y - dy, c.x + dx, c.y + dy, 1.6f);
}
