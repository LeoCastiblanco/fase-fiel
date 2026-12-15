#include "PluginEditor.h"
#include "HelpText.h"
#include "BinaryData.h"

namespace
{
// Look of the plugin. Three styles were drawn for LEO to choose from (LACH_PHASE_THEME in the tests).
struct Theme
{
    juce::Colour bgTop, bgBottom, edge, faceText, faceDim, text, textDim, accent,
                 panelTop, panelBottom, bezelTop, bezelBottom, tubeCentre, tubeEdge, grid,
                 capLight, capDark, skirtLight, skirtDark, pointer, btnTop, btnBottom, btnText;
    juce::Colour bands[3];
    bool screws = true, brushed = true, wood = false, flat = false;
};
Theme makeTheme (int i)
{
    using C = juce::Colour;
    if (i == 1) // Vintage: cream faceplate, walnut sides, green tube, bakelite knobs
        return { C (0xffeee5cf), C (0xffd8cbac), C (0xffb3a487), C (0xff2b231c), C (0xff7d6c56), C (0xffefe6d2), C (0xff9a9080), C (0xffd0612e),
                 C (0xff221d19), C (0xff16130f), C (0xffd9c9a3), C (0xff8a7752), C (0xff0f1d12), C (0xff040805), C (0xffa8f0b0),
                 C (0xff3a332d), C (0xff0d0b09), C (0xff2a241f), C (0xff0a0807), C (0xfff1e6cc), C (0xfff4ecd9), C (0xffd2c4a2), C (0xff3a2f24),
                 { C (0xffffb347), C (0xffc4f08a), C (0xff7fe0d0) }, true, false, true, false };
    if (i == 2) // Modern: flat charcoal, light-blue line, white arcs (LEO's reference picture)
        return { C (0xff18191b), C (0xff141517), C (0xff2a2b2f), C (0xffe9eaec), C (0xff7d7f86), C (0xffe9eaec), C (0xff7d7f86), C (0xff7cc4f0),
                 C (0xff1c1d20), C (0xff1a1b1e), C (0xff1c1d20), C (0xff1c1d20), C (0xff101114), C (0xff0b0b0d), C (0xffaeb7c8),
                 C (0xff2b2c2f), C (0xff1b1c1e), C (0xff2b2c2f), C (0xff1b1c1e), C (0xffe9eaec), C (0xff26272a), C (0xff1f2023), C (0xffe9eaec),
                 { C (0xff6fc3f5), C (0xff8be0b5), C (0xffd0a6ff) }, false, false, false, true };
    // Studio hardware (first design): dark brushed metal, teal
    return { C (0xff262a30), C (0xff15171b), C (0xff3a3f47), C (0xffece7dc), C (0xff8f949c), C (0xffece7dc), C (0xff8f949c), C (0xff3fd0c0),
             C (0xff1c1f24), C (0xff131518), C (0xff4b5058), C (0xff1b1e22), C (0xff0c1714), C (0xff030505), C (0xff9fe8d8),
             C (0xffd3d7dd), C (0xff5a6068), C (0xff5c626b), C (0xff1c1f23), C (0xff111316), C (0xff3a3f47), C (0xff22262b), C (0xffece7dc),
             { C (0xffffa040), C (0xff9be564), C (0xff5ec8ff) }, true, true, false, false };
}
int themeIndex()
{
    return juce::jlimit (0, 2, juce::SystemStats::getEnvironmentVariable ("LACH_PHASE_THEME", "0").getIntValue());
}
const Theme T = makeTheme (themeIndex());
const juce::Colour& bgTop = T.bgTop; const juce::Colour& bgBottom = T.bgBottom; const juce::Colour& edge = T.edge;
const juce::Colour& text = T.text; const juce::Colour& textDim = T.textDim; const juce::Colour& accent = T.accent;
const juce::Colour green (0xff3ddc6a), yellow (0xffffd23f), red (0xffff4d4d);

juce::Colour bandColour (int b)
{
    return b >= 0 && b < 3 ? T.bands[b] : accent;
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

juce::String bandTitle (int b)
{
    switch (b)
    {
        case lph::lows:  return "GRAVES";
        case lph::mids:  return "MEDIOS";
        case lph::highs: return "AGUDOS";
        default:         return "TOTAL";
    }
}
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

void PhaseLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    g.setGradientFill (juce::ColourGradient (down ? T.btnBottom.darker (0.3f) : T.btnTop, 0, r.getY(),
                                             down ? T.btnBottom : T.btnBottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (juce::Colours::white.withAlpha (over && b.isEnabled() ? 0.18f : 0.08f));
    g.drawLine (r.getX() + 4.0f, r.getY() + 1.0f, r.getRight() - 4.0f, r.getY() + 1.0f, 1.0f);
}

void PhaseLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (wide (11.0f, 0.12f));
    g.setColour (b.isEnabled() ? T.btnText : T.btnText.withAlpha (0.35f));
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
    g.setFont (juce::Font (juce::FontOptions (13.5f)));
    g.setColour (T.faceText);
    juce::StringArray words;
    words.addTokens (title, " ", "");
    const float lh = 15.0f, y0 = r.getCentreY() - lh * (float) words.size() * 0.5f;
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
                    "Hacia los costados = fuera de fase. Ámbar: graves, verde: medios, azul: agudos. "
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
            for (int i = 0; i < n; ++i)
            {
                const float l = frames[(size_t) i].l[b], r = frames[(size_t) i].r[b];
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
                    d[0] += cr * w[k]; d[1] += cg * w[k]; d[2] += cb * w[k];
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
    g.setFont (wide (9.5f, 0.12f));
    if (solo < 0)
    {
        float x = legend.getX();
        for (int bnd = 0; bnd < lph::numBands; ++bnd)
        {
            g.setColour (bandColour (bnd));
            g.fillEllipse (x, legend.getCentreY() - 3.5f, 7.0f, 7.0f);
            g.setColour (bandColour (bnd).withAlpha (0.8f));
            g.drawText (bandTitle (bnd), juce::Rectangle<float> (x + 11, legend.getY(), 70, legend.getHeight()), juce::Justification::centredLeft, false);
            x += 80.0f;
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
BandStrip::BandStrip (int b) : band (b)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTooltip (u8 ("Correlación de fase de los ") + bandTitle (b).toLowerCase()
                + u8 (". +1: igual en los dos lados (perfecto en mono). 0: muy ancho. Negativo: se cancela en mono. "
                      "Clic: ver solo esta banda en la imagen estéreo."));
}

void BandStrip::setStats (const lph::BandStats& s)
{
    st = s;
    const float v = s.active ? s.corr : 1.0f;
    if (v <= minHold || --minHoldTicks <= 0) { minHold = v; minHoldTicks = 90; }
    history[(size_t) histPos] = v;
    histPos = (histPos + 1) % (int) history.size();
    histCount = juce::jmin (histCount + 1, (int) history.size());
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
    if (T.flat)
    {
        // Modern card: name, big number, a thin meter and two numbers.
        g.setColour (selected ? T.panelTop.brighter (0.12f) : T.panelTop);
        g.fillRoundedRectangle (r, 10.0f);
        if (selected) { g.setColour (col.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.2f); }
        r.reduce (14.0f, 10.0f);
        auto top = r.removeFromTop (18.0f);
        const auto zc = st.active ? zoneColour (lph::zoneOf (band, st.corr)) : textDim.withAlpha (0.4f);
        g.setColour (zc);
        g.fillEllipse (top.getX(), top.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setFont (juce::Font (juce::FontOptions (14.0f, juce::Font::bold)));
        g.setColour (col);
        g.drawText (bandTitle (band).substring (0, 1) + bandTitle (band).substring (1).toLowerCase(), top.withTrimmedLeft (14.0f), juce::Justification::centredLeft, false);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.setColour (textDim);
        juce::String range = band == lph::lows ? u8 ("< ") + hzText (lo) : band == lph::highs ? u8 ("> ") + hzText (hi) : hzText (lo) + u8 ("–") + hzText (hi);
        g.drawText (range, top, juce::Justification::centredRight, false);
        g.setFont (juce::Font (juce::FontOptions (30.0f)));
        g.setColour (zc);
        g.drawText (st.active ? signedText (st.corr, 2) : u8 ("—"), r.removeFromTop (38.0f), juce::Justification::centredLeft, false);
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
        g.setFont (juce::Font (juce::FontOptions (11.5f)));
        auto row = [&] (const juce::String& k, const juce::String& v)
        {
            auto rr = r.removeFromTop (16.0f);
            g.setColour (textDim);
            g.drawText (k, rr, juce::Justification::centredLeft, false);
            g.setColour (text);
            g.drawText (v, rr, juce::Justification::centredRight, false);
        };
        row ("En mono", st.active ? signedText (st.monoLossDb, 1) + " dB" : u8 ("—"));
        row ("Ancho", st.active ? juce::String (juce::roundToInt (st.width * 100.0f)) + " %" : u8 ("—"));
        return;
    }
    // Panel inset.
    g.setGradientFill (juce::ColourGradient (T.panelTop, 0, r.getY(), T.panelBottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (selected ? col.withAlpha (0.8f) : juce::Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, selected ? 1.6f : 1.0f);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawLine (r.getX() + 8, r.getY() + 1.5f, r.getRight() - 8, r.getY() + 1.5f, 1.0f);

    r.reduce (14.0f, 10.0f);
    // Name, LED and range.
    auto left = r.removeFromLeft (112.0f);
    {
        auto led = juce::Rectangle<float> (left.getX(), left.getY() + 4.0f, 10.0f, 10.0f);
        const auto zc = st.active ? zoneColour (lph::zoneOf (band, st.corr)) : textDim.withAlpha (0.3f);
        g.setColour (zc.withAlpha (0.3f));
        g.fillEllipse (led.expanded (3.0f));
        g.setGradientFill (juce::ColourGradient (zc.brighter (0.6f), led.getX(), led.getY(), zc.darker (0.4f), led.getRight(), led.getBottom(), true));
        g.fillEllipse (led);
        g.setFont (wide (16.0f, 0.14f));
        g.setColour (col);
        g.drawText (bandTitle (band), juce::Rectangle<float> (left.getX() + 18, left.getY(), 100, 18), juce::Justification::centredLeft, false);
        g.setFont (plain (11.0f));
        g.setColour (textDim);
        juce::String range = band == lph::lows ? u8 ("hasta ") + hzText (lo)
                           : band == lph::highs ? u8 ("desde ") + hzText (hi)
                           : hzText (lo) + u8 (" – ") + hzText (hi);
        g.drawText (range, juce::Rectangle<float> (left.getX(), left.getY() + 24, 110, 14), juce::Justification::centredLeft, false);
        g.setFont (wide (9.0f, 0.1f));
        g.setColour (selected ? col.withAlpha (0.9f) : textDim.withAlpha (0.55f));
        g.drawText (selected ? u8 ("EN PANTALLA") : u8 ("CLIC: VER SOLO"), juce::Rectangle<float> (left.getX(), left.getBottom() - 14, 112, 12),
                    juce::Justification::centredLeft, false);
    }
    // Numbers on the right.
    auto right = r.removeFromRight (128.0f);
    {
        const auto zc = st.active ? zoneColour (lph::zoneOf (band, st.corr)) : textDim;
        g.setFont (wide (28.0f, 0.02f));
        g.setColour (zc);
        g.drawText (st.active ? signedText (st.corr, 2) : u8 ("—"), right.removeFromTop (32.0f), juce::Justification::centredRight, false);
        g.setFont (plain (11.0f));
        auto line = [&] (const juce::String& k, const juce::String& v)
        {
            auto row = right.removeFromTop (16.0f);
            g.setColour (textDim);
            g.drawText (k, row, juce::Justification::centredLeft, false);
            g.setColour (text.withAlpha (0.9f));
            g.drawText (v, row, juce::Justification::centredRight, false);
        };
        line ("EN MONO", st.active ? signedText (st.monoLossDb, 1) + " dB" : u8 ("—"));
        line ("ANCHO", st.active ? juce::String (juce::roundToInt (st.width * 100.0f)) + " %" : u8 ("—"));
        line ("L / R", st.active ? signedText (st.balanceDb, 1) + " dB" : u8 ("—"));
    }
    r.removeFromRight (16.0f);
    drawCorrMeter (g, r.removeFromTop (36.0f), band, st.corr, minHold, st.active);
    r.removeFromTop (6.0f);
    drawHistory (g, r, band, history.data(), (int) history.size(), histPos, histCount);
}

//==============================================================================
TimeGraph::TimeGraph()
{
    setTooltip (u8 ("Correlación de fase de los últimos 15 segundos. Arriba (+1): en fase. Abajo (−1): se cancela. "
                    "Las puntas rojas que cuelgan de arriba marcan los momentos con problemas de fase."));
}

void TimeGraph::push (const lph::BandStats st[3])
{
    for (int b = 0; b < 3; ++b)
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
            for (int b = 0; b < 3; ++b)
                if ((solo < 0 || solo == b) && active (b, i))
                    worst = juce::jmax (worst, (lph::yellowBelow (b) - at (b, i)) / (lph::yellowBelow (b) + 1.0f));
            spikes.lineTo (xAt (i), plot.getY() + plot.getHeight() * 0.42f * juce::jlimit (0.0f, 1.0f, worst));
        }
        spikes.lineTo (xAt (count - 1), plot.getY());
        spikes.closeSubPath();
        g.setGradientFill (juce::ColourGradient (red.withAlpha (0.25f), 0, plot.getY(), red.withAlpha (0.9f), 0, plot.getY() + plot.getHeight() * 0.42f, false));
        g.fillPath (spikes);
    }

    for (int b = 2; b >= 0; --b)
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
        const float fillA = solo >= 0 ? 0.32f : 0.13f;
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
    const float w = r.getWidth() / 4.0f;
    const char* names[] = { "Todas", "Graves", "Medios", "Agudos" };
    for (int i = 0; i < 4; ++i)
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
    const int i = juce::jlimit (0, 3, (int) (e.position.x / ((float) getWidth() / 4.0f)));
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
    g.setFont (plain (10.5f));
    g.setColour (textDim);
    g.drawText (u8 ("se actualizan solos mientras suena"), head, juce::Justification::centredRight, false);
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
      lowKnob (p, "lowx", "CORTE GRAVES",
               u8 ("Dónde terminan los graves y empiezan los medios. 150 Hz va bien para casi todo; súbelo a 200-250 Hz si quieres incluir el cuerpo del bajo. Doble clic: vuelve a 150 Hz.")),
      highKnob (p, "highx", "CORTE AGUDOS",
                u8 ("Dónde terminan los medios y empiezan los agudos. 4 kHz va bien para casi todo. Doble clic: vuelve a 4 kHz.")),
      respKnob (p, "resp", "RESPUESTA",
                u8 ("Qué tan rápido se mueven los medidores. Corto: ves cada golpe. Largo: ves el promedio de la canción, más tranquilo. Doble clic: 0,8 s."))
{
    setWantsKeyboardFocus (true);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    help.setContent (phaseHelp(), accent);
    addAndMakeVisible (help);
    addAndMakeVisible (meter);
    undoButton.setButtonText ("DESHACER");
    redoButton.setButtonText ("REHACER");
    undoButton.setTooltip (u8 ("Deshace el último cambio de perillas. Cmd+Z"));
    redoButton.setTooltip (u8 ("Rehace lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undoManager.undo(); refreshNow (false); };
    redoButton.onClick = [this] { proc.undoManager.redo(); refreshNow (false); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    addAndMakeVisible (scope);
    addAndMakeVisible (total);
    for (int b = 0; b < lph::numBands; ++b)
    {
        strips[(size_t) b] = std::make_unique<BandStrip> (b);
        strips[(size_t) b]->onClick = [this] (int band) { setSolo (solo == band ? -1 : band); };
        addAndMakeVisible (*strips[(size_t) b]);
    }
    addAndMakeVisible (advice);
    if (T.flat)
    {
        graph.setSolo (-1);
        pills.onChange = [this] (int band) { setSolo (band); };
        addAndMakeVisible (graph);
        addAndMakeVisible (pills);
    }
    addAndMakeVisible (lowKnob);
    addAndMakeVisible (highKnob);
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
    meter.setBounds (800, 20, 270, 44);
    undoButton.setBounds (580, 28, 96, 28);
    redoButton.setBounds (684, 28, 96, 28);
    scope.setBounds (30, 86, 420, 420);
    total.setBounds (34, 520, 412, 46);
    lowKnob.setBounds (40, 578, 120, 104);
    highKnob.setBounds (180, 578, 120, 104);
    respKnob.setBounds (320, 578, 120, 104);
    if (T.flat)
    {
        // Modern: the big running graph on top, the band switch, three cards, then the advice.
        graph.setBounds (460, 86, 610, 236);
        pills.setBounds (585, 332, 360, 32);
        for (int b = 0; b < lph::numBands; ++b)
            strips[(size_t) b]->setBounds (460 + b * 207, 376, 196, 134);
        advice.setBounds (460, 520, 610, 158);
        lowKnob.setBounds (30, 572, 130, 112);
        highKnob.setBounds (165, 572, 130, 112);
        respKnob.setBounds (300, 572, 130, 112);
    }
    else
    {
        for (int b = 0; b < lph::numBands; ++b)
            strips[(size_t) b]->setBounds (474, 86 + b * 120, 596, 112);
        advice.setBounds (474, 446, 596, 230);
    }
    {
        float x = 30.0f;
        if (brandLogo.isValid())
            x += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 16.0f;
        const float w = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH PHASE");
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 20.0f, w + 24.0f, 36.0f).toNearestInt());
        help.setBadgeSize (14.0f);
    }
}

void PhasePanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    if (T.brushed)
        for (int y = 0; y < getHeight(); y += 3)
        {
            g.setColour (juce::Colours::white.withAlpha ((y / 3) % 2 == 0 ? 0.012f : 0.0f));
            g.drawHorizontalLine (y, 0.0f, b.getRight());
        }
    if (T.wood)
    {
        // Walnut side cheeks with a little grain.
        for (auto side : { b.withWidth (14.0f), b.withLeft (b.getRight() - 14.0f) })
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6b3f22), side.getX(), 0, juce::Colour (0xff3a2012), side.getRight(), 0, false));
            g.fillRect (side);
            juce::Random grain (11);
            for (int i = 0; i < 40; ++i)
            {
                g.setColour (juce::Colour (0xff2a160b).withAlpha (0.25f + 0.3f * grain.nextFloat()));
                const float x = side.getX() + grain.nextFloat() * side.getWidth();
                g.drawLine (x, 0.0f, x + grain.nextFloat() * 4.0f - 2.0f, b.getBottom(), 0.6f);
            }
        }
    }
    if (T.screws)
     for (auto c : { juce::Point<float> (12, 12), juce::Point<float> (b.getRight() - 12, 12),
                    juce::Point<float> (12, b.getBottom() - 12), juce::Point<float> (b.getRight() - 12, b.getBottom() - 12) })
        drawScrew (g, c + juce::Point<float> (T.wood ? (c.x < 100 ? 12.0f : -12.0f) : 0.0f, 0.0f), 5.0f);

    // Header: LACH logo, the plugin's name (click it for help), a small subtitle.
    float x = 30.0f;
    if (brandLogo.isValid())
    {
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.setColour (T.faceText);
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 25.0f, w, h), juce::RectanglePlacement::centred, T.wood); // dark logo on cream
        x += w + 16.0f;
        g.setColour (T.faceDim.withAlpha (0.5f));
        g.fillRect (x - 8.0f, 24.0f, 1.0f, 28.0f);
    }
    g.setFont (wide (24.0f, 0.12f));
    g.setColour (T.faceText);
    g.drawText ("LACH", juce::Rectangle<float> (x, 22.0f, 200.0f, 32.0f), juce::Justification::centredLeft, false);
    const float lw = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH ");
    g.setColour (accent);
    g.drawText ("PHASE", juce::Rectangle<float> (x + lw, 22.0f, 200.0f, 32.0f), juce::Justification::centredLeft, false);
    const float nw = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH PHASE");
    g.setFont (wide (10.0f, 0.18f, false));
    g.setColour (T.faceDim);
    g.drawText (u8 ("FASE POR BANDAS"), juce::Rectangle<float> (x + nw + 30.0f, 30.0f, 200.0f, 18.0f), juce::Justification::centredLeft, false);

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
    lph::BandStats st[4];
    for (int b = 0; b < 4; ++b) st[b] = proc.analyzer.get (b);
    const float lo = proc.apvts.getRawParameterValue ("lowx")->load();
    const float hi = proc.apvts.getRawParameterValue ("highx")->load();
    for (int b = 0; b < lph::numBands; ++b)
    {
        strips[(size_t) b]->setStats (st[b]);
        strips[(size_t) b]->setRange (lo, hi);
    }
    total.setStats (st[lph::full]);
    if (T.flat) graph.push (st);
    scope.update();
    if (meter.update()) meter.repaint();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());

    if (withAdvice)
    {
        // One side arriving late: only worth looking for when a band isn't already in phase.
        const double sr = proc.analyzer.getSampleRate();
        // Lows are left out: bass notes repeat so fast that any shift looks like a delay.
        lagMs[lph::lows] = 0.0f;
        for (int b = lph::mids; b < lph::numBands; ++b)
            lagMs[b] = (st[b].active && st[b].corr < 0.9f) ? (float) (proc.analyzer.estimateLag (b) * 1000.0 / sr) : 0.0f;
        advice.setAdvice (lph::makeAdvice (st, lagMs, lo, hi));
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
