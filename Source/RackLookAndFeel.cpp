#include "RackLookAndFeel.h"

juce::Font Theme::sans (float height, bool bold)
{
    auto opts = juce::FontOptions().withHeight (height).withStyle (bold ? "Bold" : "Regular");
#if JUCE_MAC
    opts = opts.withName ("Helvetica Neue");
#elif JUCE_WINDOWS
    opts = opts.withName ("Segoe UI");
#else
    opts = opts.withName (juce::Font::getDefaultSansSerifFontName());
#endif
    return juce::Font (opts);
}

juce::Font Theme::mono (float height)
{
    return juce::Font (juce::FontOptions().withName (juce::Font::getDefaultMonospacedFontName())
                                          .withHeight (height).withStyle ("Bold"));
}

RackLookAndFeel::RackLookAndFeel()
{
    using namespace Theme;
    setColour (juce::Slider::textBoxTextColourId, text);
    setColour (juce::Slider::rotarySliderFillColourId, purple);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, purple.withAlpha (0.4f));
    setColour (juce::Label::textColourId, text);
    setColour (juce::TextButton::textColourOffId, face);
    setColour (juce::TextButton::textColourOnId, face);
    setColour (juce::ToggleButton::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff22262c));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, purple.withAlpha (0.5f));
}

//==============================================================================
void RackLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                        float startAngle, float endAngle, juce::Slider& slider)
{
    using namespace Theme;
    const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (2.0f);
    const float outer = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float knobR = outer * 0.70f;
    const float arcR  = outer * 0.90f;
    const float a = startAngle + pos * (endAngle - startAngle);

    // Track and value arc.
    juce::Path track;
    track.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.strokePath (track, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, startAngle, a, true);
    g.setColour (accent.withAlpha (0.35f));
    g.strokePath (value, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (value, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Shadow.
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (c.x - knobR + 1.0f, c.y - knobR + 3.0f, knobR * 2.0f, knobR * 2.0f);

    // Ridged black skirt.
    {
        juce::Path skirt;
        const int ridges = 36;
        for (int i = 0; i <= ridges * 2; ++i)
        {
            const float ang = juce::MathConstants<float>::twoPi * (float) i / (float) (ridges * 2);
            const float r = (i % 2 == 0) ? knobR : knobR * 0.96f;
            const auto p = juce::Point<float> (c.x + r * std::sin (ang), c.y - r * std::cos (ang));
            if (i == 0) skirt.startNewSubPath (p); else skirt.lineTo (p);
        }
        skirt.closeSubPath();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3d42), c.x, c.y - knobR,
                                                 juce::Colour (0xff050506), c.x, c.y + knobR, false));
        g.fillPath (skirt);
    }

    // Smooth top with a soft highlight.
    const float capR = knobR * 0.78f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2e3135), c.x - capR * 0.4f, c.y - capR * 0.9f,
                                             juce::Colour (0xff0a0a0b), c.x + capR * 0.5f, c.y + capR, true));
    g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

    // White pointer line.
    const auto tip  = juce::Point<float> (c.x + knobR * 0.92f * std::sin (a), c.y - knobR * 0.92f * std::cos (a));
    const auto base = juce::Point<float> (c.x + knobR * 0.35f * std::sin (a), c.y - knobR * 0.35f * std::cos (a));
    g.setColour (text);
    g.drawLine ({ base, tip }, 2.4f);
}

//==============================================================================
void RackLookAndFeel::drawLed (juce::Graphics& g, juce::Rectangle<float> r, float glow)
{
    using namespace Theme;
    const auto c = r.getCentre();
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;

    if (glow > 0.01f)
    {
        g.setGradientFill (juce::ColourGradient (ledBlue.withAlpha (0.6f * glow), c.x, c.y,
                                                 ledBlue.withAlpha (0.0f), c.x + rad * 2.2f, c.y, true));
        g.fillEllipse (r.expanded (rad * 1.2f));
    }

    g.setColour (juce::Colour (0xff050608));
    g.fillEllipse (r);
    const auto inner = r.reduced (rad * 0.3f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff222a36).interpolatedWith (led, glow), c.x, c.y,
                                             juce::Colour (0xff141a22).interpolatedWith (ledBlue, glow), c.x + rad, c.y + rad, true));
    g.fillEllipse (inner);
}

void RackLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    using namespace Theme;
    auto r = b.getLocalBounds().toFloat();
    const float keySize = juce::jmin (r.getHeight(), 20.0f);
    auto key = r.removeFromLeft (keySize + 2.0f).withSizeKeepingCentre (keySize, keySize);

    // Square illuminated key.
    const bool on = b.getToggleState();
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (key.translated (0.0f, down ? 0.5f : 1.5f), 3.0f);
    if (on)
    {
        g.setColour (led.withAlpha (0.25f));
        g.fillRoundedRectangle (key.expanded (3.0f), 5.0f);
    }
    g.setGradientFill (juce::ColourGradient (on ? juce::Colours::white : juce::Colour (0xffb9bec6), key.getX(), key.getY(),
                                             on ? led : juce::Colour (0xff80868f), key.getX(), key.getBottom(), false));
    g.fillRoundedRectangle (key, 3.0f);

    g.setColour (text.withAlpha (highlighted ? 1.0f : 0.85f));
    g.setFont (sans (12.0f, true));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);
}

void RackLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                            bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0.0f, down ? 0.5f : 2.0f), 3.0f);

    auto face = r.translated (0.0f, down ? 1.0f : 0.0f);
    g.setGradientFill (juce::ColourGradient (highlighted ? juce::Colour (0xfff2f4f7) : juce::Colour (0xffdfe2e7),
                                             face.getX(), face.getY(),
                                             juce::Colour (0xffa9aeb6), face.getX(), face.getBottom(), false));
    g.fillRoundedRectangle (face, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (face, 3.0f, 1.0f);
}

juce::Font RackLookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return Theme::sans (juce::jmin (13.0f, (float) h * 0.5f), true);
}

juce::Label* RackLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (Theme::sans (12.0f));
    l->setJustificationType (juce::Justification::centred);
    return l;
}

juce::Font RackLookAndFeel::getLabelFont (juce::Label& l)
{
    return Theme::sans (juce::jmax (11.0f, l.getFont().getHeight()));
}

//==============================================================================
void RackLookAndFeel::drawScrew (juce::Graphics& g, juce::Point<float> c, float r)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - r, c.y - r + 1.0f, r * 2.0f, r * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd5d9df), c.x - r, c.y - r,
                                             juce::Colour (0xff6c727b), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xff3a3f46));
    g.fillEllipse (c.x - r * 0.35f, c.y - r * 0.35f, r * 0.7f, r * 0.7f);
}

void RackLookAndFeel::drawFaceplate (juce::Graphics& g, juce::Rectangle<float> b)
{
    using namespace Theme;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 9.0f);
    g.setGradientFill (juce::ColourGradient (faceLight, 0, b.getY(), face, 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 9.0f);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (b.reduced (0.5f), 9.0f, 1.0f);

    const float s = 4.0f, inset = 10.0f;
    for (auto p : { juce::Point<float> (b.getX() + inset, b.getY() + inset), { b.getRight() - inset, b.getY() + inset },
                    { b.getX() + inset, b.getBottom() - inset }, { b.getRight() - inset, b.getBottom() - inset } })
        drawScrew (g, p, s);
}
