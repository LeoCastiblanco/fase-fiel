#include "PluginEditor.h"
#include "HelpText.h"
#include "BinaryData.h"

namespace
{
// Look of the plugin (LEO picked the modern, flat style with the running graph).
struct Theme
{
    juce::Colour bgTop, bgBottom, edge, faceText, faceDim, text, textDim, accent,
                 panelTop, panelBottom, bezelTop, bezelBottom, tubeCentre, tubeEdge, grid,
                 capLight, capDark, skirtLight, skirtDark, pointer, btnTop, btnBottom, btnText;
    juce::Colour bands[lph::numBands];
    bool screws = false, brushed = false, wood = false, flat = true;
};
Theme makeTheme()
{
    using C = juce::Colour;
    return { C (0xff18191b), C (0xff141517), C (0xff2a2b2f), C (0xffe9eaec), C (0xff7d7f86), C (0xffe9eaec), C (0xff7d7f86), C (0xff7cc4f0),
             C (0xff1c1d20), C (0xff1a1b1e), C (0xff1c1d20), C (0xff1c1d20), C (0xff101114), C (0xff0b0b0d), C (0xffaeb7c8),
             C (0xff2b2c2f), C (0xff1b1c1e), C (0xff2b2c2f), C (0xff1b1c1e), C (0xffe9eaec), C (0xff26272a), C (0xff1f2023), C (0xffe9eaec),
             { C (0xff4f8dff), C (0xff6fc3f5), C (0xff8be0b5), C (0xfff5d76f), C (0xffd0a6ff) } };
}
const Theme T = makeTheme();
const juce::Colour& bgTop = T.bgTop; const juce::Colour& bgBottom = T.bgBottom; const juce::Colour& edge = T.edge;
const juce::Colour& text = T.text; const juce::Colour& textDim = T.textDim; const juce::Colour& accent = T.accent;
const juce::Colour green (0xff3ddc6a), yellow (0xffffd23f), red (0xffff4d4d);

juce::Colour bandColour (int b)
{
    return b >= 0 && b < lph::numBands ? T.bands[b] : accent;
}
juce::Colour zoneColour (int z) { return z == 0 ? green : z == 1 ? yellow : red; }

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::Font wide (float h, float kern = 0.08f, bool bold = true)
{
    juce::Font f (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    f.setExtraKerningFactor (kern);
    return f;
}
juce::Font plain (float h) { return juce::Font (juce::FontOptions (h)); }

using lph::bandTitle;

juce::String hzText (float f)
{
    if (f >= 1000.0f) return juce::String (f / 1000.0f, 1).replaceCharacter ('.', ',').replace (",0", "") + " kHz";
    return juce::String (juce::roundToInt (f)) + " Hz";
}
juce::String signedText (float v, int decimals)
{
    auto s = juce::String (std::abs (v), decimals).replaceCharacter ('.', ',');
    return (v < 0.0f ? u8 ("\xe2\x88\x92") : juce::String ("+")) + s; // real minus sign
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float r)
{
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r, c.y - r + 1.0f, r * 2.0f, r * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9bec6), c.x - r, c.y - r, juce::Colour (0xff4b5058), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xff2a2d32));
    juce::Path slot;
    slot.addRectangle (-r * 0.75f, -0.8f, r * 1.5f, 1.6f);
    g.fillPath (slot, juce::AffineTransform::rotation (0.6f).translated (c));
}

/** Correlation meter: a -1 ... +1 scale tinted by zone (red / yellow / green for that band),
    a bar from the centre to the value, a bright needle and a small mark at the lowest recent value. */
void drawCorrMeter (juce::Graphics& g, juce::Rectangle<float> r, int band, float value, float minHold, bool active, juce::Colour scaleCol = text)
{
    auto scale = r.removeFromBottom (12.0f);
    auto bar = r;
    auto xOf = [&] (float v) { return bar.getX() + bar.getWidth() * (juce::jlimit (-1.0f, 1.0f, v) + 1.0f) * 0.5f; };

    // Well: dark recess with an inner shadow.
    g.setColour (juce::Colour (0xff07080a));
    g.fillRoundedRectangle (bar, 3.0f);
    const float redX = xOf (lph::redBelow (band)), yelX = xOf (lph::yellowBelow (band));
    auto zoneRect = bar.reduced (2.0f);
    auto tint = [&] (float x0, float x1, juce::Colour c)
    {
        auto z = zoneRect.withLeft (juce::jmax (zoneRect.getX(), x0)).withRight (juce::jmin (zoneRect.getRight(), x1));
        g.setColour (c.withAlpha (0.13f));
        g.fillRect (z);
    };
    tint (zoneRect.getX(), redX, red);
    tint (redX, yelX, yellow);
    tint (yelX, zoneRect.getRight(), green);

    if (active)
    {
        const float x = xOf (value), cx = xOf (0.0f);
        const auto col = zoneColour (lph::zoneOf (band, value));
        auto fill = zoneRect.withLeft (juce::jmin (x, cx)).withRight (juce::jmax (x, cx)).reduced (0.0f, 3.0f);
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.85f), 0, fill.getY(), col.withAlpha (0.45f), 0, fill.getBottom(), false));
        g.fillRect (fill);
        // Lowest recent value.
        if (minHold < value - 0.02f)
        {
            const float mx = xOf (minHold);
            g.setColour (zoneColour (lph::zoneOf (band, minHold)).withAlpha (0.9f));
            g.fillRect (mx - 1.0f, zoneRect.getY(), 2.0f, zoneRect.getHeight());
        }
        // Needle with glow.
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (col.withAlpha (0.12f));
            g.fillRoundedRectangle (x - 1.0f - (float) i * 2.0f, bar.getY() - 1.0f, 2.0f + (float) i * 4.0f, bar.getHeight() + 2.0f, 2.0f);
        }
        g.setColour (juce::Colours::white);
        g.fillRoundedRectangle (x - 1.25f, bar.getY() - 1.0f, 2.5f, bar.getHeight() + 2.0f, 1.0f);
    }
    // Glass top edge and inner shadow.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), 0, bar.getY(), juce::Colours::transparentWhite, 0, bar.getCentreY(), false));
    g.fillRoundedRectangle (bar, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (bar, 3.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (bar.expanded (1.0f), 4.0f, 1.0f);

    // Scale.
    g.setFont (plain (9.0f));
    for (float v : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
    {
        const float x = xOf (v);
        g.setColour (scaleCol.withAlpha (0.55f));
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        juce::String t = v == 0.0f ? "0" : (v < 0 ? u8 ("\xe2\x88\x92") : juce::String ("+")) + juce::String (std::abs (v), v == 1.0f || v == -1.0f ? 0 : 1).replaceCharacter ('.', ',');
        auto tr = juce::Rectangle<float> (x - 16.0f, scale.getY() + 2.0f, 32.0f, 10.0f);
        if (v == -1.0f) tr = tr.withX (x - 1.0f);
        if (v == 1.0f)  tr = tr.withRightX (x + 1.0f);
        g.drawText (t, tr, v == -1.0f ? juce::Justification::centredLeft : v == 1.0f ? juce::Justification::centredRight : juce::Justification::centred, false);
    }
}

void drawHistory (juce::Graphics& g, juce::Rectangle<float> r, int band, const float* hist, int size, int pos, int count)
{
    g.setColour (juce::Colour (0xff0b0c0f));
    g.fillRoundedRectangle (r, 3.0f);
    auto yOf = [&] (float v) { return r.getBottom() - 2.0f - (r.getHeight() - 4.0f) * (juce::jlimit (-1.0f, 1.0f, v) + 1.0f) * 0.5f; };
    // Zone lines.
    g.setColour (yellow.withAlpha (0.18f));
    g.drawHorizontalLine ((int) yOf (lph::yellowBelow (band)), r.getX() + 2.0f, r.getRight() - 2.0f);
    g.setColour (red.withAlpha (0.25f));
    g.drawHorizontalLine ((int) yOf (lph::redBelow (band)), r.getX() + 2.0f, r.getRight() - 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawHorizontalLine ((int) yOf (0.0f), r.getX() + 2.0f, r.getRight() - 2.0f);
    if (count >= 2)
    {
        juce::Path line, area;
        const float dx = (r.getWidth() - 4.0f) / (float) (size - 1);
        for (int i = 0; i < count; ++i)
        {
            const float v = hist[(pos - count + i + size * 2) % size];
            const float x = r.getRight() - 2.0f - dx * (float) (count - 1 - i), y = yOf (v);
            if (i == 0) { line.startNewSubPath (x, y); area.startNewSubPath (x, yOf (-1.0f)); }
            else line.lineTo (x, y);
            area.lineTo (x, y);
        }
        area.lineTo (r.getRight() - 2.0f, yOf (-1.0f));
        area.closeSubPath();
        const auto col = bandColour (band);
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.22f), 0, r.getY(), col.withAlpha (0.02f), 0, r.getBottom(), false));
        g.fillPath (area);
        g.setColour (col.withAlpha (0.9f));
        g.strokePath (line, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}
} // namespace

//==============================================================================
PhaseLook::PhaseLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf0101215));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, edge);
}

void PhaseLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float a0, float a1, juce::Slider&)
{
    const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float rad = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = a0 + pos * (a1 - a0);
    if (T.flat)
    {
        // Modern: a soft dark disc and a thin white arc around it.
        for (int i = 6; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.06f));
            g.fillEllipse (c.x - rad - (float) i, c.y - rad - (float) i + 3.0f, (rad + (float) i) * 2.0f, (rad + (float) i) * 2.0f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2f3034), c.x, c.y - rad, juce::Colour (0xff222326), c.x, c.y + rad, false));
        g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, rad - 5.0f, rad - 5.0f, 0.0f, a0, angle, true);
        g.setColour (juce::Colours::white.withAlpha (0.92f));
        g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    // Value arc in a dark groove.
    juce::Path groove, arc;
    groove.addCentredArc (c.x, c.y, rad - 2.0f, rad - 2.0f, 0.0f, a0, a1, true);
    g.setColour (juce::Colour (0xff0a0b0d));
    g.strokePath (groove, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    arc.addCentredArc (c.x, c.y, rad - 2.0f, rad - 2.0f, 0.0f, a0, angle, true);
    g.setColour (accent.withAlpha (0.25f));
    g.strokePath (arc, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Knurled metal cap with shadow.
    const float kr = rad - 9.0f;
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - kr, c.y - kr + 3.0f, kr * 2.0f, kr * 2.0f);
    g.setGradientFill (juce::ColourGradient (T.skirtLight, c.x, c.y - kr, T.skirtDark, c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (juce::Colours::black.withAlpha (T.flat ? 0.0f : 0.35f));
    for (int i = 0; i < (T.flat ? 0 : 48); ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * (float) i / 48.0f;
        g.drawLine (c.x + std::sin (a) * (kr - 3.0f), c.y - std::cos (a) * (kr - 3.0f),
                    c.x + std::sin (a) * kr, c.y - std::cos (a) * kr, 1.0f);
    }
    const float tr = kr * 0.72f;
    g.setGradientFill (juce::ColourGradient (T.capLight, c.x - tr * 0.6f, c.y - tr, T.capDark, c.x + tr * 0.5f, c.y + tr, true));
    g.fillEllipse (c.x - tr, c.y - tr, tr * 2.0f, tr * 2.0f);
    // Brushed rings.
    for (float k = 0.25f; k < 1.0f; k += 0.18f)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawEllipse (c.x - tr * k, c.y - tr * k, tr * 2.0f * k, tr * 2.0f * k, 0.7f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawEllipse (c.x - tr, c.y - tr, tr * 2.0f, tr * 2.0f, 1.0f);
    // Pointer.
    juce::Path p;
    p.addRoundedRectangle (-1.6f, -kr + 3.0f, 3.2f, kr * 0.55f, 1.5f);
    g.setColour (T.pointer);
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c));
}

void PhaseLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                  juce::Slider::SliderStyle, juce::Slider& sl)
{
    const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float cy = r.getCentreY();
    g.setColour (juce::Colour (0xff0e0f11));
    g.fillRoundedRectangle (r.getX(), cy - 2.0f, r.getWidth(), 4.0f, 2.0f);
    // 100 % mark, and the fill from it to the value.
    const float x100 = r.getX() + r.getWidth() * (float) sl.valueToProportionOfLength (1.0);
    const auto col = sl.findColour (juce::Slider::thumbColourId);
    g.setColour (col.withAlpha (0.7f));
    g.fillRect (juce::jmin (x100, pos), cy - 2.0f, std::abs (pos - x100), 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillRect (x100 - 0.5f, cy - 5.0f, 1.0f, 10.0f);
    g.setColour (juce::Colours::white);
    g.fillEllipse (pos - 6.0f, cy - 6.0f, 12.0f, 12.0f);
}

void PhaseLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setGradientFill (juce::ColourGradient (down ? T.btnBottom.darker (0.3f) : T.btnTop, 0, r.getY(),
                                             down ? T.btnBottom : T.btnBottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    if (b.getToggleState())
    {
        const auto on = b.findColour (juce::TextButton::buttonOnColourId);
        g.setColour (on.withAlpha (0.9f));
        g.fillRoundedRectangle (r, 4.0f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (over && b.isEnabled() ? 0.18f : 0.08f));
    g.drawLine (r.getX() + 4.0f, r.getY() + 1.0f, r.getRight() - 4.0f, r.getY() + 1.0f, 1.0f);
}

void PhaseLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (wide (11.0f, 0.12f));
    g.setColour (b.getToggleState() ? juce::Colour (0xff111214) : b.isEnabled() ? T.btnText : T.btnText.withAlpha (0.35f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
LabelledKnob::LabelledKnob (PhaseProcessor& p, const juce::String& id, const juce::String& t, const juce::String& tip)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setTooltip (tip);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.onDragStart = [&p] { p.undoManager.beginNewTransaction(); };
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
    if (auto* param = p.apvts.getParameter (id))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

void LabelledKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (T.flat ? 0 : 16).withTrimmedBottom (16));
}

void LabelledKnob::paintOverChildren (juce::Graphics& g)
{
    if (! T.flat) return;
    auto r = slider.getBounds().toFloat();
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.setColour (T.faceText);
    juce::StringArray words;
    words.addTokens (title, " ", "");
    const float lh = 13.0f, y0 = r.getCentreY() - lh * (float) words.size() * 0.5f;
    for (int i = 0; i < words.size(); ++i)
        g.drawText (words[i].substring (0, 1) + words[i].substring (1).toLowerCase(),
                    juce::Rectangle<float> (r.getX(), y0 + lh * (float) i, r.getWidth(), lh), juce::Justification::centred, false);
}

void LabelledKnob::paint (juce::Graphics& g)
{
    if (! T.flat)
    {
    g.setFont (wide (10.5f, 0.14f));
    g.setColour (T.faceDim);
    g.drawText (title, getLocalBounds().removeFromTop (16), juce::Justification::centred, false);
    }
    g.setFont (wide (12.0f, 0.04f));
    g.setColour (T.faceText);
    auto v = slider.getTextFromValue (slider.getValue()).replaceCharacter ('.', ',').replace (",0 kHz", " kHz");
    g.drawText (v, getLocalBounds().removeFromBottom (16), juce::Justification::centred, false);
}

//==============================================================================
StereoScope::StereoScope (PhaseProcessor& p) : proc (p)
{
    setTooltip (u8 ("Imagen estéreo. Arriba = centro (mono). Hacia la L o la R = cargado a ese lado. "
                    "Hacia los costados = fuera de fase (zona rojiza); lo que se pinta de rojo es lo que se cancela en mono. Ámbar: graves, verde: medios, azul: agudos. "
                    "Una línea vertical delgada es lo ideal para los graves."));
    for (size_t i = 0; i < lut.size(); ++i)
        lut[i] = (juce::uint8) juce::jlimit (0, 255, (int) std::round (255.0 * (1.0 - std::exp (-(double) i / 256.0 * 1.6))));
    frames.resize (8192);
}

juce::Rectangle<float> StereoScope::screen() const
{
    return getLocalBounds().toFloat().reduced (24.0f);
}

void StereoScope::resized()
{
    const auto s = screen();
    bw = juce::roundToInt (s.getWidth() * 1.5f);
    bh = juce::roundToInt (s.getHeight() * 1.5f);
    accum.assign ((size_t) (bw * bh * 3), 0.0f);
    phosphor = juce::Image (juce::Image::RGB, juce::jmax (1, bw), juce::jmax (1, bh), true);
}

void StereoScope::update()
{
    if (bw <= 0) return;
    auto& an = proc.analyzer;
    const auto end = an.getWritePosition();
    if (readPos < 0 || end < readPos || end - readPos > (juce::int64) frames.size()) readPos = juce::jmax ((juce::int64) 0, end - (juce::int64) frames.size());
    const int n = an.copyFrames (readPos, (int) (end - readPos), frames.data());
    readPos = end;

    // Old light fades away, like real phosphor.
    for (auto& v : accum) v *= 0.78f;

    if (n > 0)
    {
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
            for (int b = 0; b < lph::numBands; ++b)
                if (solo < 0 || solo == b)
                    pk = juce::jmax (pk, std::abs (frames[(size_t) i].l[b]), std::abs (frames[(size_t) i].r[b]));
        peak = juce::jmax (pk, peak * 0.94f, 1.0e-4f);
        const float cx = (float) bw * 0.5f, cy = (float) bh * 0.5f, radius = (float) bw * 0.44f;
        const float gain = radius * 0.92f / (peak * 1.41421356f);
        const float energy = 0.55f * juce::jmin (1.0f, std::sqrt (900.0f / (float) n));
        for (int b = 0; b < lph::numBands; ++b)
        {
            if (solo >= 0 && solo != b) continue;
            const auto col = bandColour (b);
            const float cr = col.getFloatRed() * energy, cg = col.getFloatGreen() * energy, cb = col.getFloatBlue() * energy;
            // Out of phase in red: points in the side wedges (left and right go opposite ways)
            // turn red, as much as this band is in trouble (nothing red while the band is green).
            const auto st = proc.analyzer.get (b);
            const float badness = st.active ? juce::jlimit (0.0f, 1.0f, (lph::yellowBelow (b) - st.corr)
                                                                         / (lph::yellowBelow (b) - lph::redBelow (b))) : 0.0f;
            const float rr = red.getFloatRed() * energy * 1.3f, rg = red.getFloatGreen() * energy * 1.3f, rb = red.getFloatBlue() * energy * 1.3f;
            for (int i = 0; i < n; ++i)
            {
                const float l = frames[(size_t) i].l[b], r = frames[(size_t) i].r[b];
                float pr = cr, pg = cg, pb = cb;
                if (badness > 0.0f)
                {
                    const float m = std::abs (l + r), sd = std::abs (l - r);
                    const float t = badness * juce::jlimit (0.0f, 1.0f, 2.0f * (sd - m) / (sd + m + 1.0e-9f));
                    pr += (rr - cr) * t; pg += (rg - cg) * t; pb += (rb - cb) * t;
                }
                const float px = cx + (r - l) * 0.70710678f * gain;
                const float py = cy - (l + r) * 0.70710678f * gain;
                const int x0 = (int) std::floor (px), y0 = (int) std::floor (py);
                if (x0 < 0 || y0 < 0 || x0 >= bw - 1 || y0 >= bh - 1) continue;
                const float fx = px - (float) x0, fy = py - (float) y0;
                const float w[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
                const int idx[4] = { y0 * bw + x0, y0 * bw + x0 + 1, (y0 + 1) * bw + x0, (y0 + 1) * bw + x0 + 1 };
                for (int k = 0; k < 4; ++k)
                {
                    float* d = accum.data() + idx[k] * 3;
                    d[0] += pr * w[k]; d[1] += pg * w[k]; d[2] += pb * w[k];
                }
            }
        }
    }

    // Light to pixels (soft glow: each pixel also takes a little from its neighbours).
    juce::Image::BitmapData bd (phosphor, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < bh; ++y)
    {
        auto* row = bd.getLinePointer (y);
        const float* a = accum.data() + y * bw * 3;
        const float* up = accum.data() + juce::jmax (0, y - 1) * bw * 3;
        const float* dn = accum.data() + juce::jmin (bh - 1, y + 1) * bw * 3;
        for (int x = 0; x < bw; ++x)
        {
            const int xl = juce::jmax (0, x - 1) * 3, xr = juce::jmin (bw - 1, x + 1) * 3, xc = x * 3;
            auto* px = row + x * bd.pixelStride;
            for (int c = 0; c < 3; ++c)
            {
                const float v = a[xc + c] + 0.18f * (a[xl + c] + a[xr + c] + up[xc + c] + dn[xc + c]);
                const int li = juce::jmin ((int) lut.size() - 1, (int) (v * 256.0f));
                // Image::RGB stores B, G, R.
                px[2 - c] = lut[(size_t) li];
            }
        }
    }
    repaint();
}

void StereoScope::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    // Bezel: dark machined metal with screws.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (b.translated (0.0f, 3.0f), 18.0f);
    g.setGradientFill (juce::ColourGradient (T.bezelTop, 0, b.getY(), T.bezelBottom, 0, b.getBottom(), false));
    g.fillRoundedRectangle (b, 18.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (b.reduced (1.0f), 17.0f, 1.0f);
    for (auto c : { juce::Point<float> (b.getX() + 12, b.getY() + 12), juce::Point<float> (b.getRight() - 12, b.getY() + 12),
                    juce::Point<float> (b.getX() + 12, b.getBottom() - 12), juce::Point<float> (b.getRight() - 12, b.getBottom() - 12) })
        if (T.screws) drawScrew (g, c, 4.5f);

    // Tube.
    const auto s = screen();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (s.expanded (3.0f), 14.0f);
    juce::Path tube;
    tube.addRoundedRectangle (s, 12.0f);
    g.saveState();
    g.reduceClipRegion (tube);
    g.setGradientFill (juce::ColourGradient (T.tubeCentre, s.getCentreX(), s.getCentreY(), T.tubeEdge, s.getX(), s.getY(), true));
    g.fillRect (s);

    // Graticule.
    const auto c = s.getCentre();
    const float R = s.getWidth() * 0.44f;
    const auto grid = T.grid;
    g.setColour (grid.withAlpha (0.16f));
    g.drawEllipse (c.x - R, c.y - R, R * 2.0f, R * 2.0f, 1.0f);
    g.setColour (grid.withAlpha (0.07f));
    g.drawEllipse (c.x - R * 0.5f, c.y - R * 0.5f, R, R, 1.0f);
    g.setColour (grid.withAlpha (0.14f));
    g.drawLine (c.x, c.y - R, c.x, c.y + R, 1.0f);                  // mono
    g.drawLine (c.x - R, c.y, c.x + R, c.y, 1.0f);                  // out of phase
    const float d = R * 0.70710678f;
    // The two "out of phase" zones (between the L and R diagonals, left and right), faintly red.
    {
        juce::Path zones;
        for (float side : { -1.0f, 1.0f })
        {
            zones.startNewSubPath (c);
            zones.addCentredArc (c.x, c.y, R, R, 0.0f, side * juce::MathConstants<float>::pi * 0.25f,
                                 side * juce::MathConstants<float>::pi * 0.75f, false);
            zones.closeSubPath();
        }
        g.setColour (red.withAlpha (0.09f));
        g.fillPath (zones);
    }
    g.setColour (grid.withAlpha (0.09f));
    g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d, 1.0f);          // left only
    g.drawLine (c.x + d, c.y - d, c.x - d, c.y + d, 1.0f);          // right only
    for (int i = -8; i <= 8; ++i)
    {
        const float t = R * (float) i / 8.0f;
        g.setColour (grid.withAlpha (0.13f));
        g.drawLine (c.x + t, c.y - 2.5f, c.x + t, c.y + 2.5f, 1.0f);
        g.drawLine (c.x - 2.5f, c.y + t, c.x + 2.5f, c.y + t, 1.0f);
    }

    // The glowing trace, added over the dark glass.
    g.setOpacity (1.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.drawImage (phosphor, s, juce::RectanglePlacement::stretchToFit);
    }

    // Labels.
    g.setFont (wide (11.0f, 0.15f));
    g.setColour (grid.withAlpha (0.55f));
    g.drawText ("MONO", juce::Rectangle<float> (c.x - 40, c.y - R - 18, 80, 14), juce::Justification::centred, false);
    g.drawText ("L", juce::Rectangle<float> (c.x - d - 22, c.y - d - 20, 20, 16), juce::Justification::centred, false);
    g.drawText ("R", juce::Rectangle<float> (c.x + d + 2, c.y - d - 20, 20, 16), juce::Justification::centred, false);
    g.setFont (wide (8.5f, 0.12f));
    g.setColour (red.withAlpha (0.55f));
    g.drawText ("FUERA", juce::Rectangle<float> (s.getX() + 4, c.y - 22, 46, 10), juce::Justification::centredLeft, false);
    g.drawText ("DE FASE", juce::Rectangle<float> (s.getX() + 4, c.y - 12, 46, 10), juce::Justification::centredLeft, false);
    g.drawText ("FUERA", juce::Rectangle<float> (s.getRight() - 50, c.y - 22, 46, 10), juce::Justification::centredRight, false);
    g.drawText ("DE FASE", juce::Rectangle<float> (s.getRight() - 50, c.y - 12, 46, 10), juce::Justification::centredRight, false);

    // Legend / solo.
    auto legend = juce::Rectangle<float> (s.getX() + 12, s.getBottom() - 22, s.getWidth() - 24, 14);
    g.setFont (wide (8.5f, 0.08f));
    if (solo < 0)
    {
        float x = legend.getX();
        for (int bnd = 0; bnd < lph::numBands; ++bnd)
        {
            g.setColour (bandColour (bnd));
            g.fillEllipse (x, legend.getCentreY() - 3.5f, 7.0f, 7.0f);
            g.setColour (bandColour (bnd).withAlpha (0.8f));
            const char* shortNames[] = { "SUBS", "M.BAJOS", "MEDIOS", "M.ALTOS", "AGUDOS" };
            g.drawText (shortNames[bnd], juce::Rectangle<float> (x + 10, legend.getY(), 62, legend.getHeight()), juce::Justification::centredLeft, false);
            x += 72.0f;
        }
    }
    else
    {
        g.setColour (bandColour (solo));
        g.drawText ("SOLO " + bandTitle (solo) + u8 ("  ·  clic otra vez para ver todo"), legend, juce::Justification::centredLeft, false);
    }

    // Glass: a soft reflection on the top and a darker rim.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), s.getX(), s.getY(),
                                             juce::Colours::transparentWhite, s.getX() + s.getWidth() * 0.45f, s.getY() + s.getHeight() * 0.45f, false));
    g.fillRect (s);
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentBlack, c.x, c.y, juce::Colours::black.withAlpha (0.55f), s.getX(), s.getY(), true));
    g.fillRect (s);
    g.restoreState();
    g.setColour (juce::Colours::black.withAlpha (0.9f));
    g.drawRoundedRectangle (s, 12.0f, 1.5f);
}

//==============================================================================
BandStrip::BandStrip (PhaseProcessor& p, int b) : band (b)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip (u8 ("Correlación de fase de ") + lph::bandInSentence (b)
                + u8 (". +1: igual en los dos lados (perfecto en mono). 0: muy ancho. Negativo: se cancela en mono. "
                      "Clic: ver solo esta banda en la imagen y en la gráfica."));
    const auto id = juce::String (b + 1);
    monoButton.setClickingTogglesState (true);
    monoButton.setTooltip (u8 ("Pone esta banda en mono (lo mismo a la izquierda y a la derecha). Ideal para subs y medios bajos."));
    monoButton.onClick = [&p] { p.undoManager.beginNewTransaction(); };
    monoButton.setColour (juce::TextButton::buttonOnColourId, bandColour (b));
    addAndMakeVisible (monoButton);
    monoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "mono" + id, monoButton);
    soloButton.setClickingTogglesState (true);
    soloButton.setTooltip (u8 ("Escucha solo esta banda (puedes prender varias). Apágalo antes de exportar la canción."));
    soloButton.onClick = [&p] { p.undoManager.beginNewTransaction(); };
    soloButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xfff5e663));
    addAndMakeVisible (soloButton);
    soloAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "solo" + id, soloButton);
    widthSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    widthSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    widthSlider.setTooltip (u8 ("ANCHO de esta banda. 100 %: como viene. Menos: más al centro (0 % = mono). Más: más abierta. Doble clic: 100 %."));
    widthSlider.setColour (juce::Slider::thumbColourId, bandColour (b));
    widthSlider.onDragStart = [&p] { p.undoManager.beginNewTransaction(); };
    widthSlider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (widthSlider);
    widthAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "w" + id, widthSlider);
    widthSlider.setDoubleClickReturnValue (true, 1.0);
}

void BandStrip::resized()
{
    auto r = getLocalBounds().reduced (10, 10);
    auto buttons = r.removeFromBottom (24);
    monoButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2 - 2));
    soloButton.setBounds (buttons.removeFromRight (buttons.getWidth() - 4));
    r.removeFromBottom (6);
    widthSlider.setBounds (r.removeFromBottom (16));
}

void BandStrip::setStats (const lph::BandStats& s)
{
    st = s;
    repaint();
}

void BandStrip::setRange (float a, float b)
{
    if (a != lo || b != hi) { lo = a; hi = b; repaint(); }
}

void BandStrip::mouseUp (const juce::MouseEvent& e)
{
    if (e.mouseWasClicked() && onClick) onClick (band);
}

void BandStrip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto col = bandColour (band);
    g.setColour (selected ? T.panelTop.brighter (0.12f) : T.panelTop);
    g.fillRoundedRectangle (r, 10.0f);
    if (selected) { g.setColour (col.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.2f); }
    r.reduce (10.0f, 9.0f);

    // Name and range.
    auto top = r.removeFromTop (16.0f);
    const auto zc = st.active ? zoneColour (lph::zoneOf (band, st.corr)) : textDim.withAlpha (0.4f);
    g.setColour (zc);
    g.fillEllipse (top.getX(), top.getCentreY() - 3.5f, 7.0f, 7.0f);
    g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)));
    g.setColour (col);
    const auto t = bandTitle (band);
    g.drawText (t.substring (0, 1) + t.substring (1).toLowerCase(), top.withTrimmedLeft (12.0f), juce::Justification::centredLeft, false);
    g.setFont (juce::Font (juce::FontOptions (10.5f)));
    g.setColour (textDim);
    juce::String range = band == 0 ? u8 ("hasta ") + hzText (hi)
                       : band == lph::numBands - 1 ? u8 ("desde ") + hzText (lo)
                       : hzText (lo) + u8 (" – ") + hzText (hi);
    g.drawText (range, r.removeFromTop (14.0f), juce::Justification::centredLeft, false);

    // Big number and a thin meter (centre = 0).
    g.setFont (juce::Font (juce::FontOptions (27.0f)));
    g.setColour (zc);
    g.drawText (st.active ? signedText (st.corr, 2) : u8 ("—"), r.removeFromTop (34.0f), juce::Justification::centredLeft, false);
    auto bar = r.removeFromTop (5.0f);
    g.setColour (juce::Colour (0xff0e0f11));
    g.fillRoundedRectangle (bar, 2.5f);
    if (st.active)
    {
        const float x0 = bar.getCentreX(), x1 = bar.getX() + bar.getWidth() * (st.corr + 1.0f) * 0.5f;
        g.setColour (zc);
        g.fillRoundedRectangle (juce::Rectangle<float> (juce::jmin (x0, x1), bar.getY(), std::abs (x1 - x0) + 1.0f, bar.getHeight()), 2.5f);
    }
    g.setColour (juce::Colours::white.withAlpha (0.25f));
    g.fillRect (bar.getCentreX() - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);
    r.removeFromTop (8.0f);

    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    auto row = [&] (const juce::String& k, const juce::String& v)
    {
        auto rr = r.removeFromTop (15.0f);
        g.setColour (textDim);
        g.drawText (k, rr, juce::Justification::centredLeft, false);
        g.setColour (text);
        g.drawText (v, rr, juce::Justification::centredRight, false);
    };
    row ("En mono", st.active ? signedText (st.monoLossDb, 1) + " dB" : u8 ("—"));
    row ("Ancho", st.active ? juce::String (juce::roundToInt (st.width * 100.0f)) + " %" : u8 ("—"));
    row ("L / R", st.active ? signedText (st.balanceDb, 1) + " dB" : u8 ("—"));

    // Fix area: a hairline, then the ANCHO value over its slider.
    auto fixTop = (float) widthSlider.getY() - 22.0f;
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRect (r.getX(), fixTop - 4.0f, r.getWidth(), 1.0f);
    g.setFont (juce::Font (juce::FontOptions (9.5f, juce::Font::bold)));
    g.setColour (textDim);
    auto lab = juce::Rectangle<float> (r.getX(), fixTop, r.getWidth(), 14.0f);
    g.drawText ("ARREGLO ANCHO", lab, juce::Justification::centredLeft, false);
    const float w = (float) widthSlider.getValue();
    g.setColour (std::abs (w - 1.0f) > 0.005f ? col : textDim);
    g.drawText (juce::String (juce::roundToInt (w * 100.0f)) + " %", lab, juce::Justification::centredRight, false);
}

//==============================================================================
TimeGraph::TimeGraph()
{
    setTooltip (u8 ("Correlación de fase de los últimos 15 segundos. Arriba (+1): en fase. Abajo (−1): se cancela. "
                    "Las puntas rojas que cuelgan de arriba marcan los momentos con problemas de fase."));
}

void TimeGraph::push (const lph::BandStats st[lph::numBands])
{
    for (int b = 0; b < lph::numBands; ++b)
    {
        hist[(size_t) b][(size_t) pos] = st[b].active ? st[b].corr : 1.0f;
        on[(size_t) b][(size_t) pos] = st[b].active;
    }
    pos = (pos + 1) % size;
    count = juce::jmin (count + 1, size);
    repaint();
}

void TimeGraph::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (T.panelTop);
    g.fillRoundedRectangle (r, 10.0f);
    auto scale = r.removeFromRight (40.0f);
    auto plot = r.reduced (10.0f, 12.0f);
    auto yOf = [&] (float v) { return plot.getY() + plot.getHeight() * (1.0f - (juce::jlimit (-1.0f, 1.0f, v) + 1.0f) * 0.5f); };
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    for (float v : { 1.0f, 0.5f, 0.0f, -0.5f, -1.0f })
    {
        const float y = yOf (v);
        g.setColour (juce::Colours::white.withAlpha (v == 0.0f ? 0.07f : 0.035f));
        g.fillRect (plot.getX(), y, plot.getWidth(), 1.0f);
        g.setColour (textDim);
        juce::String t = v == 0.0f ? "0" : (v < 0 ? u8 ("\xe2\x88\x92") : juce::String ("+")) + juce::String (std::abs (v), v == 1.0f || v == -1.0f ? 0 : 1).replaceCharacter ('.', ',');
        g.drawText (t, juce::Rectangle<float> (scale.getX(), y - 7.0f, scale.getWidth() - 6.0f, 14.0f), juce::Justification::centredRight, false);
    }
    if (count < 2) return;
    const float dx = plot.getWidth() / (float) (size - 1);
    auto xAt = [&] (int i) { return plot.getRight() - dx * (float) (count - 1 - i); };
    auto at = [&] (int b, int i) { return hist[(size_t) b][(size_t) ((pos - count + i + size * 2) % size)]; };
    auto active = [&] (int b, int i) { return on[(size_t) b][(size_t) ((pos - count + i + size * 2) % size)]; };

    // Red spikes from the top: how deep into trouble the shown bands are at each moment.
    {
        juce::Path spikes;
        spikes.startNewSubPath (xAt (0), plot.getY());
        for (int i = 0; i < count; ++i)
        {
            float worst = 0.0f;
            for (int b = 0; b < lph::numBands; ++b)
                if ((solo < 0 || solo == b) && active (b, i))
                    worst = juce::jmax (worst, (lph::yellowBelow (b) - at (b, i)) / (lph::yellowBelow (b) + 1.0f));
            spikes.lineTo (xAt (i), plot.getY() + plot.getHeight() * 0.42f * juce::jlimit (0.0f, 1.0f, worst));
        }
        spikes.lineTo (xAt (count - 1), plot.getY());
        spikes.closeSubPath();
        g.setGradientFill (juce::ColourGradient (red.withAlpha (0.25f), 0, plot.getY(), red.withAlpha (0.9f), 0, plot.getY() + plot.getHeight() * 0.42f, false));
        g.fillPath (spikes);
    }

    for (int b = lph::numBands - 1; b >= 0; --b)
    {
        if (solo >= 0 && solo != b) continue;
        juce::Path line, area;
        for (int i = 0; i < count; ++i)
        {
            const float x = xAt (i), y = yOf (at (b, i));
            if (i == 0) { line.startNewSubPath (x, y); area.startNewSubPath (x, plot.getBottom()); }
            else line.lineTo (x, y);
            area.lineTo (x, y);
        }
        area.lineTo (xAt (count - 1), plot.getBottom());
        area.closeSubPath();
        const auto col = bandColour (b);
        const float fillA = solo >= 0 ? 0.32f : 0.08f;
        g.setGradientFill (juce::ColourGradient (col.withAlpha (fillA), 0, plot.getY(), col.withAlpha (0.0f), 0, plot.getBottom(), false));
        g.fillPath (area);
        g.setColour (col);
        g.strokePath (line, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
PillSelector::PillSelector() { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void PillSelector::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0f1012));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    const float w = r.getWidth() / 6.0f;
    const char* names[] = { "Todas", "Subs", "M. bajos", "Medios", "M. altos", "Agudos" };
    for (int i = 0; i < 6; ++i)
    {
        auto seg = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (3.0f);
        const bool sel = (i - 1) == selected;
        if (sel)
        {
            g.setColour (juce::Colour (0xff2a2b2f));
            g.fillRoundedRectangle (seg, seg.getHeight() * 0.5f);
        }
        g.setFont (juce::Font (juce::FontOptions (13.0f)));
        g.setColour (sel ? (i == 0 ? juce::Colour (0xfff5e663) : bandColour (i - 1)) : textDim);
        g.drawText (names[i], seg, juce::Justification::centred, false);
    }
}

void PillSelector::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    const int i = juce::jlimit (0, 5, (int) (e.position.x / ((float) getWidth() / 6.0f)));
    if (onChange) onChange (i - 1);
}

//==============================================================================
TotalMeter::TotalMeter()
{
    setTooltip (u8 ("Correlación de toda la mezcla. +1: mono. Cerca de 0: muy ancha. Negativo: se cancela en mono."));
}

void TotalMeter::setStats (const lph::BandStats& s)
{
    st = s;
    const float v = s.levelDb > -70.0f ? s.corr : 1.0f;
    if (v <= minHold || --minHoldTicks <= 0) { minHold = v; minHoldTicks = 90; }
    repaint();
}

void TotalMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool active = st.levelDb > -70.0f;
    auto head = r.removeFromTop (16.0f);
    g.setFont (wide (10.5f, 0.14f));
    g.setColour (T.faceDim);
    g.drawText (u8 ("CORRELACIÓN TOTAL"), head, juce::Justification::centredLeft, false);
    g.setFont (wide (14.0f, 0.02f));
    g.setColour (active ? zoneColour (lph::zoneOf (lph::full, st.corr)).darker (T.wood ? 0.5f : 0.0f) : T.faceDim);
    g.drawText (active ? signedText (st.corr, 2) : u8 ("—"), head, juce::Justification::centredRight, false);
    r.removeFromTop (3.0f);
    drawCorrMeter (g, r, lph::full, st.corr, minHold, active, T.faceText);
}

//==============================================================================
void AdvicePanel::setAdvice (std::vector<lph::Advice> a)
{
    bool same = a.size() == items.size();
    for (size_t i = 0; same && i < a.size(); ++i)
        same = a[i].title == items[i].title && a[i].text == items[i].text && a[i].level == items[i].level;
    if (same) return;
    items = std::move (a);
    repaint();
}

void AdvicePanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    // Paper-like card set into the panel.
    g.setGradientFill (juce::ColourGradient (T.panelTop, 0, r.getY(), T.panelBottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    r.reduce (16.0f, 10.0f);
    auto head = r.removeFromTop (20.0f);
    g.setFont (wide (12.0f, 0.2f));
    g.setColour (accent);
    g.drawText ("CONSEJOS", head, juce::Justification::centredLeft, false);
    if (fixing)
    {
        auto badge = head.removeFromRight (soloing ? 190.0f : 150.0f).reduced (0.0f, 1.0f);
        g.setColour (juce::Colour (0xfff5e663).withAlpha (0.15f));
        g.fillRoundedRectangle (badge, badge.getHeight() * 0.5f);
        g.setColour (juce::Colour (0xfff5e663));
        g.fillEllipse (badge.getX() + 9.0f, badge.getCentreY() - 3.0f, 6.0f, 6.0f);
        g.setFont (wide (9.5f, 0.12f));
        g.drawText (soloing ? u8 ("SOLO ACTIVO: NO EXPORTES") : u8 ("ARREGLOS ACTIVOS"), badge.withTrimmedLeft (20.0f), juce::Justification::centredLeft, false);
    }
    else
    {
        g.setFont (plain (10.5f));
        g.setColour (textDim);
        g.drawText (u8 ("el plugin no está tocando el sonido"), head, juce::Justification::centredRight, false);
    }
    r.removeFromTop (6.0f);

    for (const auto& a : items)
    {
        if (r.getHeight() < 24.0f) break;
        const auto c = a.level == lph::Advice::bad ? red : a.level == lph::Advice::warn ? yellow
                     : a.level == lph::Advice::good ? green : accent;
        juce::AttributedString as;
        as.setWordWrap (juce::AttributedString::byWord);
        as.append (a.title + "\n", wide (13.0f, 0.02f), c);
        as.append (a.text, plain (12.0f), text.withAlpha (0.88f));
        juce::TextLayout tl;
        tl.createLayout (as, r.getWidth() - 22.0f);
        const float h = juce::jmin (tl.getHeight(), r.getHeight());
        auto row = r.removeFromTop (h);
        g.setColour (c.withAlpha (0.25f));
        g.fillEllipse (row.getX() - 2.0f, row.getY() + 1.0f, 12.0f, 12.0f);
        g.setColour (c);
        g.fillEllipse (row.getX() + 1.0f, row.getY() + 4.0f, 6.0f, 6.0f);
        tl.draw (g, row.withTrimmedLeft (22.0f));
        r.removeFromTop (9.0f);
    }
}

//==============================================================================
OutputMeter::OutputMeter (PhaseProcessor& p) : proc (p)
{
    setTooltip (u8 ("Salida del plugin (es la misma que entra: LACH Phase no cambia el sonido). Verde: bien. "
                    "Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
}

static float peakHeight (float lin)
{
    const float db = juce::Decibels::gainToDecibels (lin, -100.0f);
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
}

bool OutputMeter::update()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float v = std::round (peakHeight (proc.getOutputLevel (c)) * 200.0f) / 200.0f;
        if (v >= hold[c]) { hold[c] = v; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (v, hold[c] - 0.02f);
        if (! juce::approximatelyEqual (v, shown[c]) || holdTicks[c] <= 0) { shown[c] = v; changed = true; }
    }
    if (proc.hasClipped() != shownClip) { shownClip = proc.hasClipped(); changed = true; }
    return changed;
}

void OutputMeter::mouseDown (const juce::MouseEvent&)
{
    proc.resetClip();
    update();
    repaint();
}

void OutputMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto clip = r.removeFromRight (40.0f).reduced (4.0f, 6.0f);
    r.removeFromRight (6.0f);
    auto label = r.removeFromLeft (14.0f);
    auto scale = r.removeFromBottom (12.0f);
    const float barH = (r.getHeight() - 4.0f) / 2.0f;
    auto xOf = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float yellowAt = xOf (-6.0f), redAt = xOf (0.0f);
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX(), r.getY() + (float) c * (barH + 4.0f), r.getWidth(), barH);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (bar, 2.0f);
        const float x = r.getX() + r.getWidth() * juce::jmax (0.0f, shown[c]);
        auto lit = bar.withRight (x);
        auto seg = [&] (float from, float to, juce::Colour col)
        {
            auto part = lit.withLeft (juce::jmax (lit.getX(), from)).withRight (juce::jmin (lit.getRight(), to));
            if (part.getWidth() > 0.0f) { g.setColour (col); g.fillRect (part); }
        };
        seg (bar.getX(), yellowAt, green);
        seg (yellowAt, redAt, yellow);
        seg (redAt, bar.getRight(), red);
        const float hx = r.getX() + r.getWidth() * hold[c];
        if (hold[c] > 0.01f)
        {
            g.setColour (hx >= redAt ? red : text.withAlpha (0.85f));
            g.fillRect (juce::jmin (hx, bar.getRight() - 2.0f), bar.getY(), 2.0f, bar.getHeight());
        }
        g.setFont (plain (9.0f));
        g.setColour (T.faceDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (plain (8.5f));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (T.faceDim);
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY() + 2.0f, 28.0f, 10.0f), juce::Justification::centred, false);
    }
    g.setColour (shownClip ? red : juce::Colour (0xff2a1514));
    g.fillRoundedRectangle (clip, 3.0f);
    if (shownClip)
    {
        g.setColour (red.withAlpha (0.35f));
        g.drawRoundedRectangle (clip.expanded (2.0f), 4.0f, 2.0f);
    }
    g.setFont (wide (9.0f, 0.1f));
    g.setColour (shownClip ? juce::Colours::white : textDim.withAlpha (0.6f));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
PhasePanel::PhasePanel (PhaseProcessor& p)
    : proc (p), meter (p), scope (p),
      respKnob (p, "resp", "Respuesta",
                u8 ("Qué tan rápido se mueven los medidores. Corto: ves cada golpe. Largo: ves el promedio de la canción, más tranquilo. Doble clic: 0,8 s."))
{
    setWantsKeyboardFocus (true);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    help.setContent (phaseHelp(), accent);
    addAndMakeVisible (help);
    addAndMakeVisible (meter);
    undoButton.setButtonText ("DESHACER");
    redoButton.setButtonText ("REHACER");
    undoButton.setTooltip (u8 ("Deshace el último cambio (perillas, MONO, ANCHO, polaridad). Cmd+Z"));
    redoButton.setTooltip (u8 ("Rehace lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undoManager.undo(); refreshNow (false); };
    redoButton.onClick = [this] { proc.undoManager.redo(); refreshNow (false); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    for (auto* f : { &flipL, &flipR })
    {
        f->setClickingTogglesState (true);
        f->setColour (juce::TextButton::buttonOnColourId, red);
        f->onClick = [this] { proc.undoManager.beginNewTransaction(); };
        addAndMakeVisible (*f);
    }
    flipL.setTooltip (u8 ("Invierte la polaridad del lado izquierdo. Úsalo solo si los consejos dicen que un lado está al revés."));
    flipR.setTooltip (u8 ("Invierte la polaridad del lado derecho. Úsalo solo si los consejos dicen que un lado está al revés."));
    flipLAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "flipl", flipL);
    flipRAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "flipr", flipR);
    linearButton.setClickingTogglesState (true);
    linearButton.setColour (juce::TextButton::buttonOnColourId, accent);
    linearButton.setTooltip (u8 ("Hace los arreglos (ANCHO, MONO, SOLO) con filtros de fase lineal: no mueven la fase en ninguna frecuencia. "
                                 "Agrega unos 85 ms de retraso, que Ableton compensa solo. Apagado: filtros normales, sin retraso."));
    linearButton.onClick = [this] { proc.undoManager.beginNewTransaction(); };
    addAndMakeVisible (linearButton);
    linearAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "linear", linearButton);
    addAndMakeVisible (scope);
    addAndMakeVisible (total);
    for (int b = 0; b < lph::numBands; ++b)
    {
        strips[(size_t) b] = std::make_unique<BandStrip> (p, b);
        strips[(size_t) b]->onClick = [this] (int band) { setSolo (solo == band ? -1 : band); };
        addAndMakeVisible (*strips[(size_t) b]);
    }
    addAndMakeVisible (advice);
    graph.setSolo (-1);
    pills.onChange = [this] (int band) { setSolo (band); };
    addAndMakeVisible (graph);
    addAndMakeVisible (pills);
    const char* splitTitles[] = { "Fin Subs", "Fin M.Bajos", "Fin Medios", "Fin M.Altos" };
    for (int k = 0; k < lph::numSplits; ++k)
    {
        splitKnobs[(size_t) k] = std::make_unique<LabelledKnob> (p, "x" + juce::String (k + 1), splitTitles[k],
            u8 ("Dónde terminan ") + lph::bandInSentence (k) + u8 (" y empiezan ")
            + lph::bandInSentence (k + 1) + u8 (". Doble clic: vuelve al valor de fábrica."));
        addAndMakeVisible (*splitKnobs[(size_t) k]);
    }
    addAndMakeVisible (respKnob);
    setSize (PhaseEditor::baseWidth, PhaseEditor::baseHeight);
    refreshNow();
    startTimerHz (30);
}

PhasePanel::~PhasePanel() { stopTimer(); }

void PhasePanel::setSolo (int band)
{
    solo = band;
    scope.setSolo (band);
    graph.setSolo (band);
    pills.setSelected (band);
    for (int b = 0; b < lph::numBands; ++b) strips[(size_t) b]->setSelected (b == band);
}

void PhasePanel::resized()
{
    flipL.setBounds (556, 28, 52, 28);
    flipR.setBounds (612, 28, 52, 28);
    undoButton.setBounds (680, 28, 90, 28);
    redoButton.setBounds (776, 28, 90, 28);
    meter.setBounds (880, 20, 190, 44);
    // Left: the stereo image, the total, the knobs.
    scope.setBounds (30, 86, 400, 400);
    total.setBounds (34, 498, 392, 46);
    for (int k = 0; k < lph::numSplits; ++k) splitKnobs[(size_t) k]->setBounds (30 + k * 80, 556, 80, 128);
    respKnob.setBounds (30 + 4 * 80, 556, 80, 128);
    // Right: the running graph, the band switch, five cards, the advice.
    graph.setBounds (460, 86, 610, 170);
    pills.setBounds (460, 264, 486, 30);
    linearButton.setBounds (954, 265, 116, 28);
    for (int b = 0; b < lph::numBands; ++b)
        strips[(size_t) b]->setBounds (460 + juce::roundToInt ((float) b * 123.75f), 302, 115, 216);
    advice.setBounds (460, 528, 610, 152);
    {
        float x = 30.0f;
        if (brandLogo.isValid())
            x += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 16.0f;
        const float w = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH PHASE PRISM");
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 20.0f, w + 24.0f, 36.0f).toNearestInt());
        help.setBadgeSize (14.0f);
    }
}

void PhasePanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();

    // Header: LACH logo, the plugin's name (click it for help), a small subtitle.
    float x = 30.0f;
    if (brandLogo.isValid())
    {
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.setColour (T.faceText);
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 25.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
        g.setColour (T.faceDim.withAlpha (0.5f));
        g.fillRect (x - 8.0f, 24.0f, 1.0f, 28.0f);
    }
    g.setFont (wide (24.0f, 0.12f));
    g.setColour (T.faceText);
    g.drawText ("LACH", juce::Rectangle<float> (x, 22.0f, 200.0f, 32.0f), juce::Justification::centredLeft, false);
    const float lw = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH ");
    g.setColour (accent);
    g.drawText ("PHASE PRISM", juce::Rectangle<float> (x + lw, 22.0f, 260.0f, 32.0f), juce::Justification::centredLeft, false);

    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRect (24.0f, 72.0f, b.getWidth() - 48.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.fillRect (24.0f, 73.0f, b.getWidth() - 48.0f, 1.0f);
}

bool PhasePanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        refreshNow (false);
        return true;
    }
    return false;
}

void PhasePanel::refreshNow (bool withAdvice)
{
    lph::BandStats st[lph::numBands + 1];
    for (int b = 0; b <= lph::numBands; ++b) st[b] = proc.analyzer.get (b);
    float hz[lph::numSplits];
    for (int k = 0; k < lph::numSplits; ++k)
    {
        hz[k] = proc.apvts.getRawParameterValue ("x" + juce::String (k + 1))->load();
        if (k > 0) hz[k] = juce::jmax (hz[k], hz[k - 1] * 1.25f);
    }
    for (int b = 0; b < lph::numBands; ++b)
    {
        strips[(size_t) b]->setStats (st[b]);
        strips[(size_t) b]->setRange (b > 0 ? hz[b - 1] : 0.0f, b < lph::numSplits ? hz[b] : 0.0f);
    }
    total.setStats (st[lph::full]);
    graph.push (st);
    scope.update();
    if (meter.update()) meter.repaint();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    advice.setFixing (proc.isFixing(), proc.isSoloing());

    if (withAdvice)
    {
        // One side arriving late: only looked for from the mids up (bass notes repeat so fast
        // that any shift looks like a delay), and only when a band isn't already in phase.
        const double sr = proc.analyzer.getSampleRate();
        for (int b = 0; b < lph::numBands; ++b)
            lagMs[b] = (b >= lph::mids && st[b].active && st[b].corr < 0.9f) ? (float) (proc.analyzer.estimateLag (b) * 1000.0 / sr) : 0.0f;
        advice.setAdvice (lph::makeAdvice (st, lagMs, hz));
    }
}

void PhasePanel::timerCallback()
{
    ++ticks;
    refreshNow (ticks % 30 == 0); // advice once a second, so it reads calmly
}

//==============================================================================
PhaseEditor::PhaseEditor (PhaseProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    // Resizable by dragging the corner. The whole interface is scaled with a transform,
    // so the layout never changes and it costs nothing extra while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

PhaseEditor::~PhaseEditor() { setLookAndFeel (nullptr); }

void PhaseEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
