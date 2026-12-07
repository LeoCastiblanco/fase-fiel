#include "PluginEditor.h"
#include "BinaryData.h"

using lach::u8;

namespace Look
{
juce::Font font (float h, bool bold) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }
juce::Font wide (float h, float k, bool bold) { return font (h, bold).withExtraKerningFactor (k); }

static void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setColour (panel);
    g.fillRoundedRectangle (r, 9.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.0f);
    g.setColour (textDim);
    g.setFont (wide (11.0f, 0.4f));
    g.drawText (title, r.reduced (17.0f, 0.0f).withTrimmedTop (13.0f).withHeight (16.0f), juce::Justification::centredLeft, false);
}
}
using namespace Look;

//==============================================================================
StrumLook::StrumLook()
{
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, header);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::BubbleComponent::backgroundColourId, header);
    setColour (juce::BubbleComponent::outlineColourId, buttonEdge);
    setColour (juce::TooltipWindow::outlineColourId, buttonEdge);
}

void StrumLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float a0, float a1, juce::Slider& s)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
    const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    const auto c = r.getCentre();
    const float ring = rad - 3.0f;

    juce::Path track;
    track.addCentredArc (c.x, c.y, ring, ring, 0.0f, a0, a1, true);
    g.setColour (juce::Colour (0xff2f2822));
    g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Bipolar knobs (curve, velocity) light up from the middle.
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (a0 + a1) * 0.5f : a0;
    const float to = a0 + pos * (a1 - a0);
    if (std::abs (to - from) > 0.01f)
    {
        juce::Path val;
        val.addCentredArc (c.x, c.y, ring, ring, 0.0f, juce::jmin (from, to), juce::jmax (from, to), true);
        g.setColour (s.isEnabled() ? amber : textLow);
        g.strokePath (val, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float body = rad * 0.70f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff443b33), c.x, c.y - body, juce::Colour (0xff2f2923), c.x, c.y + body, false));
    g.fillEllipse (c.x - body, c.y - body, body * 2.0f, body * 2.0f);
    g.setColour (juce::Colour (0xff55493d));
    g.drawEllipse (c.x - body, c.y - body, body * 2.0f, body * 2.0f, 1.0f);

    const float ang = to - juce::MathConstants<float>::halfPi;
    const juce::Point<float> tip (c.x + std::cos (ang) * body * 0.82f, c.y + std::sin (ang) * body * 0.82f);
    const juce::Point<float> mid (c.x + std::cos (ang) * body * 0.15f, c.y + std::sin (ang) * body * 0.15f);
    g.setColour (juce::Colour (0xfff0e2cc));
    g.drawLine ({ mid, tip }, 3.0f);
}

void StrumLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    g.setColour (on ? amber : (down ? button.brighter (0.15f) : (over ? button.brighter (0.07f) : button)));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? amber : buttonEdge);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

void StrumLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? juce::Colour (0xff1d1814) : textDim);
    g.setFont (wide (10.5f, 0.12f, b.getToggleState()));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

void StrumLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto pill = r.removeFromLeft (44.0f).withSizeKeepingCentre (44.0f, 22.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? amber : juce::Colour (0xff3a322a));
    g.fillRoundedRectangle (pill, 11.0f);
    if (over) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (pill, 11.0f); }
    const float d = 16.0f;
    const float kx = on ? pill.getRight() - d - 3.0f : pill.getX() + 3.0f;
    g.setColour (on ? juce::Colour (0xff2a241f) : textDim);
    g.fillEllipse (kx, pill.getCentreY() - d * 0.5f, d, d);
    g.setColour (on ? text : textDim);
    g.setFont (wide (12.0f, 0.25f));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (12.0f), juce::Justification::centredLeft, false);
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& n, const juce::String& h)
    : name (n), hint (h)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (220);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* p = s.getParameter (id))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized() { slider.setBounds (getLocalBounds().removeFromTop (84).withSizeKeepingCentre (84, 84)); }

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().withTrimmedTop (88);
    const auto v = valueText ? valueText() : slider.getTextFromValue (slider.getValue());
    g.setColour (amber);
    g.setFont (wide (13.0f, 0.08f));
    g.drawText (v, r.removeFromTop (18), juce::Justification::centred, false);
    g.setColour (textMid);
    g.setFont (wide (12.5f, 0.3f));
    g.drawText (name, r.removeFromTop (20), juce::Justification::centred, false);
    g.setColour (textDim.darker (0.15f));
    g.setFont (font (10.5f));
    g.drawText (hint, r.removeFromTop (16), juce::Justification::centred, false);
}

//==============================================================================
void ArrowButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? button.brighter (0.15f) : (over && isEnabled() ? button.brighter (0.07f) : button));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (buttonEdge);
    g.drawRoundedRectangle (r, 7.0f, 1.0f);

    const float cx = r.getCentreX(), cy = r.getCentreY() + 3.0f, rad = 8.0f;
    juce::Path arc;
    const float s = redo ? 1.0f : -1.0f;
    arc.addCentredArc (cx, cy, rad, rad, 0.0f, s * 1.35f, s * -1.2f, true);
    const auto col = isEnabled() ? (over ? amberHi : textMid) : textLow;
    g.setColour (col);
    g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const auto tip = arc.getPointAlongPath (0.0f);
    juce::Path head;
    head.addTriangle (tip.x + s * 5.0f, tip.y, tip.x - s * 1.0f, tip.y - 5.0f, tip.x - s * 1.0f, tip.y + 5.0f);
    g.fillPath (head);
}

//==============================================================================
DirButton::DirButton (const juce::String& n, const juce::String& h, int ic) : juce::Button (n), hint (h), icon (ic)
{
    setClickingTogglesState (false);
}

static void drawArrow (juce::Graphics& g, float x, float cy, bool up, float size)
{
    juce::Path p;
    const float y0 = up ? cy + size * 0.5f : cy - size * 0.5f, y1 = up ? cy - size * 0.5f : cy + size * 0.5f;
    p.startNewSubPath (x, y0);
    p.lineTo (x, y1);
    const float d = up ? 1.0f : -1.0f;
    p.startNewSubPath (x - size * 0.32f, y1 + d * size * 0.32f);
    p.lineTo (x, y1);
    p.lineTo (x + size * 0.32f, y1 + d * size * 0.32f);
    g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
}

void DirButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();
    g.setColour (on ? amber : (down ? button.brighter (0.15f) : (over ? button.brighter (0.07f) : button)));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (on ? amber : buttonEdge);
    g.drawRoundedRectangle (r, 7.0f, 1.0f);

    const auto ink = on ? juce::Colour (0xff1d1814) : textMid;
    const auto f = wide (13.0f, 0.22f, on);
    const float tw = lach::textWidth (f, getButtonText());
    const float iconW = icon == 2 ? 18.0f : 12.0f;
    const float total = iconW + 8.0f + tw;
    float x = r.getCentreX() - total * 0.5f;
    const float cy = r.getY() + 17.0f;
    g.setColour (ink);
    switch (icon)
    {
        case 0: drawArrow (g, x + 5.0f, cy, true, 11.0f); break;
        case 1: drawArrow (g, x + 5.0f, cy, false, 11.0f); break;
        case 2: drawArrow (g, x + 4.0f, cy, true, 11.0f); drawArrow (g, x + 13.0f, cy, false, 11.0f); break;
        case 3: // a quarter note
            g.fillEllipse (x + 1.0f, cy + 1.0f, 7.0f, 5.0f);
            g.fillRect (x + 7.0f, cy - 7.0f, 1.4f, 11.0f);
            break;
        default: // dice-like dots
            g.fillEllipse (x + 0.0f, cy + 1.0f, 3.5f, 3.5f);
            g.fillEllipse (x + 7.0f, cy + 1.0f, 3.5f, 3.5f);
            g.fillEllipse (x + 3.5f, cy - 5.0f, 3.5f, 3.5f);
            break;
    }
    x += iconW + 8.0f;
    g.setFont (f);
    g.drawText (getButtonText(), juce::Rectangle<float> (x, cy - 9.0f, tw + 4.0f, 18.0f), juce::Justification::centredLeft, false);
    g.setColour (on ? juce::Colour (0xff4a3a28) : textLow.brighter (0.2f));
    g.setFont (font (10.5f));
    g.drawText (hint, r.withTrimmedTop (28.0f).withHeight (14.0f), juce::Justification::centred, false);
}

//==============================================================================
NotesView::NotesView (StrummerProcessor& p) : proc (p) { setInterceptsMouseClicks (false, false); }

bool NotesView::refresh()
{
    const auto snap = proc.engine.snapshot();
    const auto s = proc.currentSettings();
    const bool changed = snap.serial != shown.serial || s.totalMs != shownSettings.totalMs || s.direction != shownSettings.direction
                      || s.curve != shownSettings.curve || s.velocity != shownSettings.velocity;
    if (changed)
    {
        shown = snap;
        shownSettings = s;
        repaint();
    }
    return changed;
}

void NotesView::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    g.setColour (screen);
    g.fillRoundedRectangle (area, 7.0f);
    g.setColour (juce::Colour (0xff2e2722));
    g.drawRoundedRectangle (area.reduced (0.5f), 7.0f, 1.0f);

    // The chord to draw: the last one played, or an example until you play.
    std::vector<int> notes;
    std::vector<float> vels;
    if (shown.count >= 2)
        for (int i = 0; i < shown.count; ++i) { notes.push_back (shown.notes[(size_t) i]); vels.push_back (shown.velocity[(size_t) i]); }
    else
        for (int n : { 48, 52, 55, 59, 62, 67 }) { notes.push_back (n); vels.push_back (0.8f); }
    const int n = (int) notes.size();

    const auto& s = shownSettings;
    bool up = true;
    if (s.direction == strum::Down) up = false;
    else if (s.direction != strum::Up && shown.count >= 2) up = shown.up;

    // Time axis: always a bit longer than the strum.
    const double total = s.totalMs;
    double axis = 60.0;
    for (double c : { 60.0, 100.0, 160.0, 200.0, 300.0, 400.0, 600.0, 800.0, 1200.0, 2000.0 })
        if (c >= total * 1.2) { axis = c; break; }

    auto plot = area.reduced (14.0f, 14.0f).withTrimmedBottom (16.0f);
    const float keyW = 46.0f;
    auto keys = plot.removeFromLeft (keyW);
    plot.removeFromLeft (14.0f);
    const float x0 = plot.getX(), w = plot.getWidth();

    g.setFont (font (10.5f));
    for (int i = 0; i <= 4; ++i)
    {
        const float x = x0 + w * 0.85f * (float) i / 4.0f;
        g.setColour (juce::Colour (0xff2a231e));
        g.fillRect (x, plot.getY(), 1.0f, plot.getHeight());
        g.setColour (textLow);
        const double ms = axis * i / 4.0;
        g.drawText (i == 0 ? "0 ms" : juce::String (juce::roundToInt (ms)), juce::Rectangle<float> (x + 3.0f, plot.getBottom() + 2.0f, 60.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }

    const float rowH = juce::jmin (32.0f, plot.getHeight() / (float) n);
    const float top = plot.getCentreY() - rowH * n * 0.5f;
    juce::Path path;
    for (int i = 0; i < n; ++i)                       // i = 0 is the lowest note, drawn at the bottom
    {
        const float cy = top + rowH * (float) (n - 1 - i) + rowH * 0.5f;
        const int pos = up ? i : n - 1 - i;
        const double frac = strum::onsetFraction (pos, n, s.curve);
        const float x = x0 + (float) (total * frac / axis) * w * 0.85f;
        const float xv = n > 1 ? (float) pos / (float) (n - 1) : 0.0f;
        const float v = juce::jlimit (0.05f, 1.0f, vels[(size_t) i] * (1.0f + s.velocity * xv));

        g.setColour (juce::Colour (0xff241e19));
        g.fillRect (keys.getRight(), cy - 0.5f, plot.getRight() - keys.getRight(), 1.0f);

        auto key = juce::Rectangle<float> (keys.getX(), cy - rowH * 0.44f, keyW, rowH * 0.88f);
        const bool black = juce::MidiMessage::isMidiNoteBlack (notes[(size_t) i]);
        g.setColour (black ? juce::Colour (0xff3a332c) : juce::Colour (0xffe9e1d2));
        g.fillRoundedRectangle (key, 3.0f);
        g.setColour (black ? text : juce::Colour (0xff3a332c));
        g.setFont (font (juce::jmin (11.0f, rowH * 0.42f)));
        g.drawText (juce::MidiMessage::getMidiNoteName (notes[(size_t) i], true, true, 3), key.withTrimmedLeft (6.0f), juce::Justification::centredLeft, false);

        const float bh = juce::jmin (16.0f, rowH * 0.55f);
        g.setColour (amber.withAlpha (0.35f + 0.65f * v));
        g.fillRoundedRectangle (juce::Rectangle<float> (x, cy - bh * 0.5f, plot.getRight() - x, bh), juce::jmin (4.0f, bh * 0.3f));
        if (pos == 0) path.startNewSubPath (x, cy);
    }
    // Dashed line along the starts, in strum order.
    juce::Path line;
    for (int pos = 0; pos < n; ++pos)
    {
        const int i = up ? pos : n - 1 - pos;
        const float cy = top + rowH * (float) (n - 1 - i) + rowH * 0.5f;
        const float x = x0 + (float) (total * strum::onsetFraction (pos, n, s.curve) / axis) * w * 0.85f;
        if (pos == 0) line.startNewSubPath (x, cy); else line.lineTo (x, cy);
    }
    if (total > 0.5 && n > 1)
    {
        juce::Path dashed;
        const float dash[] { 4.0f, 4.0f };
        juce::PathStrokeType (1.6f).createDashedStroke (dashed, line, dash, 2);
        g.setColour (juce::Colour (0xfffff3df).withAlpha (0.7f));
        g.fillPath (dashed);
    }

    // Direction badge, in the empty corner.
    const float br = 22.0f;
    const juce::Point<float> bc (x0 + 50.0f, up ? top + br + 6.0f : top + rowH * n - br - 22.0f);
    g.setColour (juce::Colour (0xff2a221c));
    g.fillEllipse (bc.x - br, bc.y - br, br * 2.0f, br * 2.0f);
    g.setColour (amber);
    g.drawEllipse (bc.x - br, bc.y - br, br * 2.0f, br * 2.0f, 1.5f);
    {
        juce::Path a;
        const float d = up ? -1.0f : 1.0f;
        a.startNewSubPath (bc.x, bc.y - d * 11.0f);
        a.lineTo (bc.x, bc.y + d * 11.0f);
        a.startNewSubPath (bc.x - 8.0f, bc.y + d * 3.0f);
        a.lineTo (bc.x, bc.y + d * 11.0f);
        a.lineTo (bc.x + 8.0f, bc.y + d * 3.0f);
        g.strokePath (a, juce::PathStrokeType (2.6f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
    g.setFont (wide (11.0f, 0.2f));
    g.drawText (up ? "UP" : "DOWN", juce::Rectangle<float> (bc.x - 40.0f, bc.y + br + 3.0f, 80.0f, 14.0f), juce::Justification::centred, false);

    if (shown.count < 2)
    {
        g.setColour (textLow);
        g.setFont (font (10.5f));
        g.drawText (u8 ("Ejemplo: toca un acorde para verlo"), area.reduced (14.0f, 6.0f).removeFromTop (14.0f), juce::Justification::topRight, false);
    }
}

//==============================================================================
VelocityMeter::VelocityMeter (StrummerProcessor& p) : proc (p)
{
    setTooltip (u8 ("Qué tan fuerte salen las notas (velocity). La luz 127 se enciende si alguna nota sale al máximo; clic para apagarla."));
}

void VelocityMeter::refresh()
{
    const float in = proc.engine.lastVelocity.exchange (0.0f);
    const float nl = juce::jmax (in, level * 0.93f);
    const bool nlit = proc.engine.hit127.load();
    if (std::abs (nl - level) > 0.002f || nlit != lit) { level = nl < 0.003f ? 0.0f : nl; lit = nlit; repaint(); }
}

void VelocityMeter::mouseDown (const juce::MouseEvent&) { proc.engine.hit127.store (false); refresh(); }

void VelocityMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto lab = r.removeFromLeft (92.0f);
    g.setColour (textDim);
    g.setFont (wide (10.0f, 0.3f));
    g.drawText ("MIDI OUT", lab.removeFromTop (lab.getHeight() * 0.5f), juce::Justification::bottomRight, false);
    g.drawText ("VELOCITY", lab, juce::Justification::topRight, false);

    auto light = r.removeFromRight (44.0f).withSizeKeepingCentre (44.0f, 22.0f);
    r.removeFromRight (12.0f);
    auto bar = r.withTrimmedLeft (12.0f).withSizeKeepingCentre (r.getWidth() - 12.0f, 12.0f);
    g.setColour (juce::Colour (0xff120f0d));
    g.fillRoundedRectangle (bar, 3.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (bar, 3.0f, 1.0f);
    if (level > 0.0f)
    {
        auto fill = bar.reduced (1.0f);
        juce::ColourGradient grad (juce::Colour (0xff3fbf5f), fill.getX(), 0.0f, juce::Colour (0xffe35a3a), fill.getRight(), 0.0f, false);
        grad.addColour (0.62, juce::Colour (0xff3fbf5f));
        grad.addColour (0.80, juce::Colour (0xffe8d24a));
        g.setGradientFill (grad);
        g.fillRoundedRectangle (fill.withWidth (fill.getWidth() * level), 2.0f);
    }
    g.setColour (lit ? juce::Colour (0xffe35a3a) : juce::Colour (0xff3a1714));
    g.fillRoundedRectangle (light, 4.0f);
    g.setColour (lit ? juce::Colour (0xffff8a6a) : juce::Colour (0xff5a2a22));
    g.drawRoundedRectangle (light, 4.0f, 1.0f);
    g.setColour (lit ? juce::Colours::white : juce::Colour (0xffa5503f));
    g.setFont (wide (10.0f, 0.2f));
    g.drawText ("127", light, juce::Justification::centred, false);
}

//==============================================================================
MainPanel::MainPanel (StrummerProcessor& p)
    : proc (p), meter (p), notes (p),
      dirAttachment (*p.apvts.getParameter ("direction"), [this] (float) { updateDirection(); }, &p.undoManager),
      speed (p.apvts, "speed", "SPEED", {}),
      syncSpeed (p.apvts, "syncDiv", "SPEED", {}),
      curve (p.apvts, "curve", "CURVE", u8 ("frena  ←  →  acelera")),
      velocity (p.apvts, "velocity", "VELOCITY", u8 ("− últimas suaves · + últimas fuertes")),
      humanize (p.apvts, "humanize", "HUMANIZE", u8 ("como una mano real")),
      syncAttachment (*p.apvts.getParameter ("sync"), [this] (float) { updateSyncView(); }, &p.undoManager)
{
    logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    help.setContent (strummerHelp(), amber);
    addAndMakeVisible (help);

    undoButton.setTooltip (u8 ("Deshacer el último cambio."));
    redoButton.setTooltip (u8 ("Rehacer lo que deshiciste."));
    undoButton.onClick = [this] { proc.undoManager.undo(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);

    activeSwitch.setTooltip (u8 ("Apagado: las notas pasan tal cual, sin rasgueo."));
    chordsOnlySwitch.setTooltip (u8 ("Prendido: una nota sola (una melodía) pasa igual, sin rasgueo ni cambios."));
    addAndMakeVisible (activeSwitch);
    addAndMakeVisible (chordsOnlySwitch);
    activeAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "active", activeSwitch);
    chordsOnlyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "chordsOnly", chordsOnlySwitch);

    addAndMakeVisible (meter);
    addAndMakeVisible (notes);

    const char* names[] { "UP", "DOWN", "ALTERNATE", "GROOVE", "RANDOM" };
    const char* hints[] { u8"grave → agudo", u8"agudo → grave", "uno y uno", u8"↑ tiempo · ↓ contratiempo", "cada acorde distinto" };
    for (int i = 0; i < 5; ++i)
    {
        dirButtons[(size_t) i] = std::make_unique<DirButton> (names[i], u8 (hints[i]), i);
        dirButtons[(size_t) i]->onClick = [this, i] { dirAttachment.setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (*dirButtons[(size_t) i]);
    }
    dirAttachment.sendInitialUpdate();

    speed.valueText = [this] { return speed.slider.getTextFromValue (speed.slider.getValue()); };
    syncSpeed.valueText = [this] { return StrummerProcessor::syncNames()[juce::roundToInt (syncSpeed.slider.getValue())]; };
    for (auto* k : { &speed, &syncSpeed, &curve, &velocity, &humanize }) addAndMakeVisible (k);
    speed.slider.setTooltip (u8 ("Cuánto dura el rasgueo, de la primera a la última nota."));
    syncSpeed.slider.setTooltip (u8 ("Cuánto dura el rasgueo, en figuras al tempo de tu DAW."));

    for (auto* b : { &msButton, &syncButton }) addAndMakeVisible (b);
    msButton.onClick = [this] { syncAttachment.setValueAsCompleteGesture (0.0f); };
    syncButton.onClick = [this] { syncAttachment.setValueAsCompleteGesture (1.0f); };
    syncAttachment.sendInitialUpdate();

    addMouseListener (this, true);   // each mouse gesture = one step of undo
    timerCallback();
    startTimerHz (30);
}

MainPanel::~MainPanel() { stopTimer(); }

void MainPanel::mouseDown (const juce::MouseEvent& e)
{
    if (e.eventComponent != &undoButton && e.eventComponent != &redoButton)
        proc.undoManager.beginNewTransaction();
}

void MainPanel::updateDirection()
{
    const int d = (int) proc.apvts.getRawParameterValue ("direction")->load();
    for (int i = 0; i < 5; ++i) dirButtons[(size_t) i]->setToggleState (i == d, juce::dontSendNotification);
    shownDirection = d;
}

void MainPanel::updateSyncView()
{
    const bool s = proc.apvts.getRawParameterValue ("sync")->load() > 0.5f;
    speed.setVisible (! s);
    syncSpeed.setVisible (s);
    msButton.setToggleState (! s, juce::dontSendNotification);
    syncButton.setToggleState (s, juce::dontSendNotification);
    shownSync = s;
}

void MainPanel::timerCallback()
{
    meter.refresh();
    notes.refresh();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
}

void MainPanel::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (bgTop, 0.0f, 0.0f, bgBottom, 0.0f, (float) getHeight(), false));
    g.fillAll();

    auto head = getLocalBounds().toFloat().removeFromTop (74.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2620), 0.0f, 0.0f, juce::Colour (0xff221d19), 0.0f, 74.0f, false));
    g.fillRect (head);
    g.setColour (edge);
    g.fillRect (0.0f, 74.0f, (float) getWidth(), 1.0f);

    float x = 22.0f;
    if (logo.isValid())
    {
        const float h = 40.0f, w = h * logo.getWidth() / (float) logo.getHeight();
        g.drawImage (logo, juce::Rectangle<float> (x, 17.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
    }
    g.setColour (amber);
    g.setFont (wide (25.0f, 0.38f, true));
    g.drawText ("STRUMMER", juce::Rectangle<float> (x, 18.0f, 260.0f, 38.0f), juce::Justification::centredLeft, false);

    drawPanel (g, { 20.0f, 90.0f, 614.0f, 282.0f }, "NOTAS");
    drawPanel (g, { 650.0f, 90.0f, 330.0f, 282.0f }, "DIRECTION");
    drawPanel (g, { 20.0f, 388.0f, 960.0f, 192.0f }, "FEEL");

    g.setColour (textLow.brighter (0.1f));
    g.setFont (font (10.5f));
    g.drawFittedText ("notas sueltas pasan igual", juce::Rectangle<int> (866, 298, 112, 30), juce::Justification::centredLeft, 2);

    g.setColour (edge);
    g.fillRect (0.0f, 592.0f, (float) getWidth(), 1.0f);
    g.setColour (juce::Colour (0xff7d7264));
    g.setFont (wide (11.0f, 0.08f));
    g.drawText (u8 ("Toca o pon un acorde en la pista: LACH Strummer lo rasguea y lo manda a tu instrumento."),
                juce::Rectangle<float> (20.0f, 593.0f, 900.0f, 27.0f), juce::Justification::centredLeft, false);
    // Resize grip (the editor's own corner sits on top of it).
    g.setColour (juce::Colour (0xff6a5d4f));
    for (int i = 0; i < 3; ++i)
        g.drawLine ((float) getWidth() - 4.0f - i * 4.0f, (float) getHeight() - 3.0f, (float) getWidth() - 3.0f, (float) getHeight() - 4.0f - i * 4.0f, 1.0f);
}

void MainPanel::resized()
{
    float x = 22.0f;
    if (logo.isValid()) x += 40.0f * logo.getWidth() / (float) logo.getHeight() + 16.0f;
    const float tw = lach::textWidth (wide (25.0f, 0.38f, true), "STRUMMER");
    help.setBounds (juce::Rectangle<float> (x - 5.0f, 17.0f, tw + 32.0f, 40.0f).toNearestInt());
    help.setBadgeSize (18.0f);

    undoButton.setBounds (422, 19, 40, 36);
    redoButton.setBounds (470, 19, 40, 36);
    activeSwitch.setBounds (532, 26, 140, 22);
    meter.setBounds (690, 18, 290, 38);

    notes.setBounds (36, 128, 582, 228);

    const int bx = 666, bw = 145, bh = 46, gap = 8;
    dirButtons[0]->setBounds (bx, 128, bw, bh);
    dirButtons[1]->setBounds (bx + bw + gap, 128, bw, bh);
    dirButtons[2]->setBounds (bx, 128 + bh + gap, bw, bh);
    dirButtons[3]->setBounds (bx + bw + gap, 128 + bh + gap, bw, bh);
    dirButtons[4]->setBounds (bx, 128 + 2 * (bh + gap), 2 * bw + gap, bh);
    chordsOnlySwitch.setBounds (bx, 300, 196, 26);

    const float colW = 960.0f / 4.0f;
    Knob* knobs[] { &speed, &curve, &velocity, &humanize };
    for (int i = 0; i < 4; ++i)
        knobs[i]->setBounds (juce::roundToInt (20.0f + colW * (i + 0.5f) - 110.0f), 414, 220, 148);
    syncSpeed.setBounds (speed.getBounds());
    const int sx = speed.getBounds().getCentreX();
    msButton.setBounds (sx - 40, 540, 40, 20);
    syncButton.setBounds (sx, 540, 44, 20);
}

//==============================================================================
StrummerEditor::StrummerEditor (StrummerProcessor& p) : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    panel.setLookAndFeel (&look);
    addAndMakeVisible (panel);
    // Resizable by dragging the corner; the whole interface is scaled with a transform.
    const int saved = juce::jlimit (baseWidth / 2, baseWidth * 2, (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (saved, juce::roundToInt (saved * (double) baseHeight / baseWidth));
}

StrummerEditor::~StrummerEditor()
{
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void StrummerEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
