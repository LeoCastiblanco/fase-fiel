#include "ChordsLook.h"

namespace Look
{
juce::Font font (float h, bool bold)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font wide (float h, float kerning, bool bold)
{
    return font (h, bold).withExtraKerningFactor (kerning);
}

juce::Font mono (float h)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain));
}

void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setFont (wide (10.5f, 0.35f, false));
        g.setColour (textDim);
        auto t = r.reduced (16.0f, 10.0f).removeFromTop (14.0f);
        g.drawText (title, t, juce::Justification::centredLeft, false);
        const float w = juce::jmin (t.getWidth(), g.getCurrentFont().getStringWidthFloat (title) + 6.0f);
        g.setColour (amber);
        g.fillRect (t.getX(), t.getBottom() + 4.0f, w, 2.0f);
    }
}
}

ChordsLook::ChordsLook()
{
    setColour (juce::PopupMenu::backgroundColourId, Look::panel);
    setColour (juce::PopupMenu::textColourId, Look::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Look::amber);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff2a1a05));
    setColour (juce::PopupMenu::headerTextColourId, Look::amber);
    setColour (juce::ComboBox::textColourId, Look::text);
    setColour (juce::ComboBox::arrowColourId, Look::amber);
    setColour (juce::Label::textColourId, Look::text);
    setColour (juce::TooltipWindow::backgroundColourId, Look::panel);
    setColour (juce::TooltipWindow::textColourId, Look::text);
    setColour (juce::AlertWindow::backgroundColourId, Look::panel);
    setColour (juce::AlertWindow::textColourId, Look::text);
    setColour (juce::TextEditor::backgroundColourId, Look::screen);
    setColour (juce::TextEditor::textColourId, Look::text);
    setColour (juce::TextEditor::outlineColourId, Look::edge);
    setColour (juce::TextEditor::focusedOutlineColourId, Look::amber);
}

void ChordsLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                   float startAngle, float endAngle, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();
    const float radius = size * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Track and amber arc
    juce::Path track, arc;
    track.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
    arc.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setGradientFill (juce::ColourGradient (Look::amber, c.x - radius, c.y, Look::pink, c.x + radius, c.y, false));
    g.strokePath (arc, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Knob body
    auto body = r.reduced (radius * 0.24f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3d3833), body.getX() + body.getWidth() * 0.35f, body.getY() + body.getHeight() * 0.3f,
                                             juce::Colour (0xff121110), body.getRight(), body.getBottom(), true));
    g.fillEllipse (body);
    g.setColour (juce::Colour (0xff0a0908));
    g.drawEllipse (body, 1.5f);

    // Pointer
    juce::Path p;
    const float pr = body.getWidth() * 0.5f;
    p.addRoundedRectangle (-1.6f, -pr + 3.0f, 3.2f, pr * 0.5f, 1.5f);
    g.setColour (Look::text);
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void ChordsLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (Look::amberHi, 0.0f, r.getY(), Look::amber.darker (0.15f), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 4.0f);
    }
    else
    {
        g.setColour (down ? Look::edge : highlighted ? juce::Colour (0xff2a2724) : Look::screen.withAlpha (0.6f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (highlighted ? Look::amber.withAlpha (0.6f) : juce::Colour (0xff4a453e));
        g.drawRoundedRectangle (r, 4.0f, 1.0f);
    }
}

void ChordsLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    g.setColour (on ? juce::Colour (0xff2a1a05) : Look::text.withAlpha (b.isEnabled() ? 0.85f : 0.4f));
    auto f = Look::wide (juce::jmin (12.0f, b.getHeight() * 0.42f), 0.12f, on);
    while (f.getHeight() > 8.0f && f.getStringWidthFloat (b.getButtonText()) > b.getWidth() - 8.0f)
        f = Look::wide (f.getHeight() - 0.5f, 0.08f, on);
    g.setFont (f);
    g.drawText (b.getButtonText(), b.getLocalBounds().reduced (2, 0), juce::Justification::centred, false);
}

void ChordsLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromLeft (34.0f).withSizeKeepingCentre (34.0f, 18.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? Look::amber : juce::Colour (0xff3a3631));
    g.fillRoundedRectangle (sw, 9.0f);
    g.setColour (on ? juce::Colour (0xff2a1a05) : Look::textDim);
    const float d = 14.0f;
    g.fillEllipse (on ? sw.getRight() - d - 2.0f : sw.getX() + 2.0f, sw.getCentreY() - d * 0.5f, d, d);
    g.setColour (highlighted ? Look::text : Look::text.withAlpha (0.85f));
    g.setFont (Look::wide (10.5f, 0.15f, true));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (8.0f), juce::Justification::centredLeft, false);
}

void ChordsLook::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    g.setColour (Look::screen);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (box.hasKeyboardFocus (false) || box.isMouseOver() ? Look::amber.withAlpha (0.7f) : juce::Colour (0xff4a453e));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (Look::amber);
    g.fillPath (arrow);
}

juce::Font ChordsLook::getComboBoxFont (juce::ComboBox& box) { return Look::font (juce::jmin (14.0f, box.getHeight() * 0.5f), true); }

void ChordsLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font ChordsLook::getPopupMenuFont() { return Look::font (14.0f); }

juce::Label* ChordsLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::textColourId, Look::text);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setFont (Look::mono (11.0f));
    return l;
}
