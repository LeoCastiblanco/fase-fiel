#include "MelouLook.h"

namespace Look
{
juce::Font font (float h, bool bold) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Font wide (float h, float kerning, bool bold) { return font (h, bold).withExtraKerningFactor (kerning); }
juce::Font mono (float h, bool bold)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, bold ? juce::Font::bold : juce::Font::plain));
}

juce::String upper (const juce::String& in)
{
    juce::String out;
    for (auto c : in)
    {
        switch (c)
        {
            case 0xe1: c = 0xc1; break; case 0xe9: c = 0xc9; break; case 0xed: c = 0xcd; break;
            case 0xf3: c = 0xd3; break; case 0xfa: c = 0xda; break; case 0xf1: c = 0xd1; break;
            default: c = juce::CharacterFunctions::toUpperCase (c); break;
        }
        out += juce::String::charToString (c);
    }
    return out;
}

void drawSectionTitle (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setColour (ink);
    g.setFont (wide (11.0f, 0.25f, true));
    g.drawText (title, r.withTrimmedBottom (4.0f), juce::Justification::bottomLeft, false);
    g.setColour (line);
    g.fillRect (r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f);
}

void drawLcd (juce::Graphics& g, juce::Rectangle<float> r, const juce::StringArray& lines, float th, bool centred)
{
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 4.0f);
    auto in = r.reduced (2.0f);
    g.setColour (lcdBg);
    g.fillRoundedRectangle (in, 3.0f);
    g.setColour (juce::Colours::white.withAlpha (0.04f));
    g.fillRoundedRectangle (in.withHeight (in.getHeight() * 0.45f), 3.0f);
    auto t = in.reduced (8.0f, 3.0f);
    const float lh = t.getHeight() / (float) juce::jmax (1, lines.size());
    g.setFont (mono (th, true));
    for (int i = 0; i < lines.size(); ++i)
    {
        auto lr = t.withY (t.getY() + lh * i).withHeight (lh);
        const auto just = centred ? juce::Justification::centred : juce::Justification::centredLeft;
        g.setColour (lcdText.withAlpha (0.25f));                     // glow
        g.drawFittedText (lines[i], lr.translated (0.0f, 0.6f).toNearestInt(), just, 1, 0.6f);
        g.setColour (lcdText);
        g.drawFittedText (lines[i], lr.toNearestInt(), just, 1, 0.6f);
    }
}
}

MelouLook::MelouLook()
{
    using namespace Look;
    setColour (juce::PopupMenu::backgroundColourId, menuBg);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, purpleTop);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, ledOn);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, text);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TooltipWindow::backgroundColourId, menuBg);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, purpleTop);
    setColour (juce::AlertWindow::backgroundColourId, menuBg);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::TextEditor::backgroundColourId, juce::Colours::black);
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, purpleMid);
    setColour (juce::TextEditor::focusedOutlineColourId, purpleTop);
    setColour (juce::BubbleComponent::backgroundColourId, lcdBg);
    setColour (juce::BubbleComponent::outlineColourId, juce::Colours::black);
    setColour (juce::TextButton::buttonColourId, capLow);
    setColour (juce::TextButton::textColourOffId, text);
}

void MelouLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float startAngle, float endAngle, juce::Slider&)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (1.5f);
    const float size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();
    const float radius = size * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);

    // Shadow on the panel, then the black knob with a soft top light.
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (r.translated (0.0f, 2.0f));
    g.setColour (juce::Colours::black);
    g.fillEllipse (r);
    auto body = r.reduced (1.6f);
    juce::ColourGradient grad (juce::Colour (0xff505058), body.getX() + body.getWidth() * 0.35f, body.getY() + body.getHeight() * 0.25f,
                               juce::Colour (0xff111114), body.getRight(), body.getBottom(), true);
    g.setGradientFill (grad);
    g.fillEllipse (body);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawEllipse (body.reduced (radius * 0.18f), 1.0f);

    // White pointer
    juce::Path p;
    const float len = radius * 0.78f;
    p.addRoundedRectangle (-1.4f, -len, 2.8f, len * 0.62f, 1.4f);
    g.setColour (juce::Colours::white);
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void MelouLook::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox&)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);
    g.setColour (juce::Colours::black.withAlpha (0.65f));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (juce::Colour (0xff3d2e52));
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (Look::text);
    g.fillPath (arrow);
}

juce::Font MelouLook::getComboBoxFont (juce::ComboBox&) { return Look::wide (11.0f, 0.15f, true); }

void MelouLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

juce::Font MelouLook::getPopupMenuFont() { return Look::font (14.0f); }

void MelouLook::drawBubble (juce::Graphics& g, juce::BubbleComponent&, const juce::Point<float>&, const juce::Rectangle<float>& body)
{
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (body, 4.0f);
    g.setColour (Look::lcdBg);
    g.fillRoundedRectangle (body.reduced (1.5f), 3.0f);
}

juce::Font MelouLook::getSliderPopupFont (juce::Slider&) { return Look::mono (13.0f, true); }

void MelouLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (juce::ColourGradient (down ? Look::capLow : Look::capTop, 0.0f, r.getY(), Look::capLow, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r.reduced (1.2f), 2.5f);
    if (highlighted) { g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (r.reduced (1.2f), 2.5f); }
}

void MelouLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (Look::text);
    g.setFont (Look::wide (10.0f, 0.12f, true));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}
