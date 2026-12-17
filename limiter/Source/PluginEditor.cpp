#include "PluginEditor.h"
#include "HelpText.h"
#include "BinaryData.h"

namespace
{
using C = juce::Colour;
const C bgTop (0xff1d2025), bgBottom (0xff101215), edge (0xff2a2b2f), text (0xffe9eaec), textDim (0xff9a7fd1),
        accent (0xff4aa3ff), card (0xff1c1d20), screenBg (0xff101114), btnTop (0xff26272a), btnBottom (0xff1f2023);
const C green (0xff3ddc6a), yellow (0xffffd23f), red (0xffff4d4d), inGrey (0xff5b3f8f);
// Everything that was grey is purple (LEO 2026-12-17): input waveform, ceiling line, small knobs, dim labels.
const C purple (0xffb36bff);
// Gain reduction is drawn in green (LEO 2026-12-15: red lines -> green, orange -> blue).
const C grCol (0xff3ddc6a);

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
juce::Font wide (float h, float kern = 0.08f, bool bold = true)
{
    juce::Font f (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    f.setExtraKerningFactor (kern);
    return f;
}
juce::Font plain (float h) { return juce::Font (juce::FontOptions (h)); }
juce::String dbNum (float db, int decimals = 1)
{
    if (db <= -100.0f) return u8 ("\xe2\x88\x92\xe2\x88\x9e"); // −∞
    const float scale = std::pow (10.0f, (float) decimals);
    const float r = std::round (db * scale) / scale;            // so -0,04 shows as 0,0, never "−0,0"
    auto s = juce::String (std::abs (r), decimals).replaceCharacter ('.', ',');
    return (r < 0.0f ? u8 ("\xe2\x88\x92") : juce::String()) + s;
}
void cardFill (juce::Graphics& g, juce::Rectangle<float> r);

//==============================================================================
// 3D look (same family as LACH Vista): raised panels/buttons (soft drop shadow, light from
// above, bevelled edge) and sunken screens (inner shadow on top, a thin light lip at the bottom).
// Buttons and pills use a lower depth: LEO asked for less relief on buttons.
void drawRaised (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour top, juce::Colour bottom, float depth = 1.0f)
{
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.07f * depth));
        g.fillRoundedRectangle (r.translated (0.0f, (float) i * 0.9f * depth).expanded ((float) i * 0.55f * depth), rad + (float) i * 0.5f);
    }
    g.setGradientFill (juce::ColourGradient (top, 0, r.getY(), bottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    const float bevel = juce::jmin (1.0f, 0.35f + 0.65f * depth);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f * bevel), 0, r.getY(),
                                             juce::Colours::white.withAlpha (0.0f), 0, r.getY() + juce::jmin (r.getHeight() * 0.5f, 28.0f), false));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.0f), 0, r.getBottom() - juce::jmin (r.getHeight() * 0.5f, 24.0f),
                                             juce::Colours::black.withAlpha (0.55f * bevel), 0, r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.2f);
}

void drawRecessed (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour fill)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, rad);
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path p;
    p.addRoundedRectangle (r, rad);
    g.reduceClipRegion (p);
    const float d = juce::jmin (12.0f, r.getHeight() * 0.45f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.65f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + d, false));
    g.fillRect (r.withHeight (d));
    const float sd = juce::jmin (6.0f, r.getWidth() * 0.2f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), r.getX(), 0, juce::Colours::transparentBlack, r.getX() + sd, 0, false));
    g.fillRect (r.withWidth (sd));
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), r.getRight(), 0, juce::Colours::transparentBlack, r.getRight() - sd, 0, false));
    g.fillRect (r.withLeft (r.getRight() - sd));
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
}

/** The light lip under a sunken screen (drawn outside it). */
void drawLip (juce::Graphics& g, juce::Rectangle<float> r, float rad)
{
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, 0, r.getCentreY(), juce::Colours::white.withAlpha (0.09f), 0, r.getBottom() + 1.0f, false));
    g.drawRoundedRectangle (r.expanded (1.0f), rad + 1.0f, 1.0f);
}

/** Text with a soft shadow under it, so it sits on the panel. */
void drawText3D (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour c)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText (t, r.translated (0.0f, 1.5f), j, false);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

constexpr float buttonDepth = 0.45f; // softer than panels

void cardFill (juce::Graphics& g, juce::Rectangle<float> r)
{
    drawRaised (g, r, 12.0f, C (0xff252930), C (0xff1a1d22));
}
} // namespace

//==============================================================================
WallLook::WallLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, C (0xf0101215));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, edge);
}

void WallLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float rad = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
    const auto c = area.getCentre();
    const float angle = a0 + pos * (a1 - a0);
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.06f));
        g.fillEllipse (c.x - rad - (float) i, c.y - rad - (float) i + 3.0f, (rad + (float) i) * 2.0f, (rad + (float) i) * 2.0f);
    }
    g.setGradientFill (juce::ColourGradient (C (0xff2f3034), c.x, c.y - rad, C (0xff222326), c.x, c.y + rad, false));
    g.fillEllipse (c.x - rad, c.y - rad, rad * 2.0f, rad * 2.0f);
    juce::Path groove, arc;
    groove.addCentredArc (c.x, c.y, rad - 5.0f, rad - 5.0f, 0.0f, a0, a1, true);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.strokePath (groove, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    arc.addCentredArc (c.x, c.y, rad - 5.0f, rad - 5.0f, 0.0f, a0, angle, true);
    const bool big = s.getProperties().getWithDefault ("big", false);
    g.setColour (big ? accent : purple);
    g.strokePath (arc, juce::PathStrokeType (big ? 4.0f : 3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void WallLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f, 2.5f);
    if (down) { drawRecessed (g, r, 6.0f, C (0xff181a1e)); return; }
    if (b.getToggleState())
    {
        const auto on = b.findColour (juce::TextButton::buttonOnColourId);
        drawRaised (g, r, 6.0f, on.brighter (0.2f), on.darker (0.2f), buttonDepth);
        return;
    }
    const float lift = over && b.isEnabled() ? 0.06f : 0.0f;
    drawRaised (g, r, 6.0f, C (0xff30353d).brighter (lift), C (0xff1d2025).brighter (lift), b.isEnabled() ? buttonDepth : buttonDepth * 0.5f);
}

void WallLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (wide (11.0f, 0.12f));
    g.setColour (b.getToggleState() ? C (0xff111214) : b.isEnabled() ? text : text.withAlpha (0.35f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
LabelledKnob::LabelledKnob (WallProcessor& p, const juce::String& id, const juce::String& t, const juce::String& tip, bool isBig)
    : title (t), big (isBig)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setTooltip (tip);
    slider.getProperties().set ("big", big);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.onDragStart = [&p] { p.undoManager.beginNewTransaction(); };
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
    if (auto* param = p.apvts.getParameter (id))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
}

void LabelledKnob::resized() { slider.setBounds (getLocalBounds().withTrimmedBottom (big ? 22 : 16)); }

void LabelledKnob::paintOverChildren (juce::Graphics& g)
{
    auto r = slider.getBounds().toFloat();
    g.setFont (big ? wide (13.0f, 0.1f) : juce::Font (juce::FontOptions (11.5f)));
    g.setColour (text);
    juce::StringArray words;
    words.addTokens (title, " ", "");
    const float lh = big ? 15.0f : 13.0f, y0 = r.getCentreY() - lh * (float) words.size() * 0.5f;
    for (int i = 0; i < words.size(); ++i)
        g.drawText (big ? words[i].toUpperCase() : words[i], juce::Rectangle<float> (r.getX(), y0 + lh * (float) i, r.getWidth(), lh),
                    juce::Justification::centred, false);
}

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setFont (wide (big ? 15.0f : 12.0f, 0.04f));
    g.setColour (big ? accent : text);
    auto v = slider.getTextFromValue (slider.getValue()).replaceCharacter ('.', ',').replace ("-", u8 ("\xe2\x88\x92"));
    g.drawText (v, getLocalBounds().removeFromBottom (big ? 22 : 16), juce::Justification::centred, false);
}

//==============================================================================
PillChoice::PillChoice (WallProcessor& p, const juce::String& paramId, juce::StringArray l)
    : proc (p), id (paramId), labels (std::move (l))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    proc.apvts.addParameterListener (id, this);
}
PillChoice::~PillChoice() { proc.apvts.removeParameterListener (id, this); }

void PillChoice::paint (juce::Graphics& g)
{
    const int sel = (int) proc.apvts.getRawParameterValue (id)->load();
    auto r = getLocalBounds().toFloat();
    drawRecessed (g, r, r.getHeight() * 0.5f, C (0xff15171b));
    drawLip (g, r, r.getHeight() * 0.5f);
    const float w = r.getWidth() / (float) labels.size();
    for (int i = 0; i < labels.size(); ++i)
    {
        auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (3.0f);
        if (i == sel)
            drawRaised (g, cell.reduced (0.5f, 1.0f), cell.getHeight() * 0.5f, accent.brighter (0.2f), accent.darker (0.2f), buttonDepth);
        g.setFont (wide (11.0f, 0.08f));
        g.setColour (i == sel ? C (0xff111214) : textDim);
        g.drawText (labels[i], cell, juce::Justification::centred, false);
    }
}

void PillChoice::mouseUp (const juce::MouseEvent& e)
{
    const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / ((float) getWidth() / (float) labels.size())));
    if (auto* prm = proc.apvts.getParameter (id))
    {
        proc.undoManager.beginNewTransaction();
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
        prm->endChangeGesture();
    }
    repaint();
}

//==============================================================================
WallDisplay::WallDisplay (WallProcessor& p) : proc (p)
{
    setTooltip (u8 ("Los últimos 8 segundos. Gris: lo que entra (ya con GANANCIA). Azul: lo que sale. "
                    "Línea punteada: el TECHO. Curva verde desde arriba: cuántos dB está bajando el muro."));
}

void WallDisplay::update()
{
    auto& m = proc.engine.meters;
    const int w = m.histWrite.load (std::memory_order_acquire);
    if (readPos < 0) readPos = w;
    int guard = 0;
    while (readPos != w && guard++ < lwall::Meters::historySize)
    {
        in[(size_t) head] = m.histIn[(size_t) readPos].load();
        out[(size_t) head] = m.histOut[(size_t) readPos].load();
        gr[(size_t) head] = m.histGr[(size_t) readPos].load();
        head = (head + 1) % points;
        readPos = (readPos + 1) % lwall::Meters::historySize;
    }
    repaint();
}

void WallDisplay::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    cardFill (g, r);
    auto plot = r.reduced (16.0f, 14.0f).withTrimmedRight (34.0f);
    drawRecessed (g, plot, 8.0f, C (0xff111316));
    drawLip (g, plot, 8.0f);

    // Level scale: -36 ... +6 dBFS from the bottom up. GR scale: 0 ... -18 dB from the top down.
    auto yLevel = [&] (float lin) { const float db = lwall::gainToDb (lin, -60.0f); return plot.getBottom() - plot.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 30.0f) / 36.0f); };
    auto yGr = [&] (float db) { return plot.getY() + plot.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 18.0f); };

    g.setFont (plain (9.5f));
    for (int db : { -24, -18, -12, -6, 0, 6 })
    {
        const float yy = yLevel (lwall::dbToGain ((float) db));
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (plot.getX(), yy, plot.getWidth(), 1.0f);
        g.setColour (textDim);
        g.drawText (juce::String (db), juce::Rectangle<float> (plot.getRight() + 4.0f, yy - 6.0f, 30.0f, 12.0f), juce::Justification::centredLeft, false);
    }

    const float dx = plot.getWidth() / (float) (points - 1);
    auto area = [&] (const std::array<float, points>& v, bool isGr)
    {
        juce::Path p;
        for (int i = 0; i < points; ++i)
        {
            const float val = v[(size_t) ((head + i) % points)];
            const float x = plot.getX() + dx * (float) i, yy = isGr ? yGr (val) : yLevel (val);
            if (i == 0) p.startNewSubPath (x, isGr ? plot.getY() : plot.getBottom());
            p.lineTo (x, yy);
        }
        p.lineTo (plot.getRight(), isGr ? plot.getY() : plot.getBottom());
        p.closeSubPath();
        return p;
    };
    g.saveState();
    g.reduceClipRegion (plot.toNearestInt());
    g.setColour (inGrey.withAlpha (0.75f));
    g.fillPath (area (in, false));
    auto outPath = area (out, false);
    const float y0 = yLevel (1.0f);
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.75f), 0, y0, accent.withAlpha (0.06f), 0, plot.getBottom(), false));
    g.fillPath (outPath);
    {
        // Bright top edge of what goes out.
        juce::Path edgeLine;
        for (int i = 0; i < points; ++i)
        {
            const float x = plot.getX() + dx * (float) i, yy = yLevel (out[(size_t) ((head + i) % points)]);
            if (i == 0) edgeLine.startNewSubPath (x, yy); else edgeLine.lineTo (x, yy);
        }
        g.setColour (accent);
        g.strokePath (edgeLine, juce::PathStrokeType (1.4f));
    }
    auto grPath = area (gr, true);
    g.setColour (grCol.withAlpha (0.16f));
    g.fillPath (grPath);
    // GR outline.
    juce::Path grLine;
    for (int i = 0; i < points; ++i)
    {
        const float x = plot.getX() + dx * (float) i, yy = yGr (gr[(size_t) ((head + i) % points)]);
        if (i == 0) grLine.startNewSubPath (x, yy); else grLine.lineTo (x, yy);
    }
    g.setColour (grCol);
    g.strokePath (grLine, juce::PathStrokeType (1.6f));
    // How many dB each reduction peak took, written under the dip. Only drawing: it reads the
    // history the screen already has, so it costs nothing to the audio and almost no CPU.
    {
        constexpr int win = 14;   // a peak must be the deepest point within +-14 points (~0,25 s)
        float lastX = -1.0e9f;
        g.setFont (wide (10.5f, 0.02f));
        for (int i = 0; i < points; ++i)
        {
            const float v = gr[(size_t) ((head + i) % points)];
            if (v > -0.5f) continue;
            bool deepest = true;
            for (int k = juce::jmax (0, i - win); k <= juce::jmin (points - 1, i + win) && deepest; ++k)
            {
                const float w = gr[(size_t) ((head + k) % points)];
                if (w < v || (w == v && k < i)) deepest = false;
            }
            if (! deepest) continue;
            const float x = plot.getX() + dx * (float) i;
            if (x - lastX < 48.0f) continue;
            lastX = x;
            const auto label = dbNum (v);
            const float tw = juce::GlyphArrangement::getStringWidth (wide (10.5f, 0.02f), label) + 10.0f;
            auto pill = juce::Rectangle<float> (x - tw * 0.5f, yGr (v) + 5.0f, tw, 16.0f);
            pill = pill.withX (juce::jlimit (plot.getX() + 2.0f, plot.getRight() - tw - 2.0f, pill.getX()))
                       .withY (juce::jmin (pill.getY(), plot.getBottom() - 40.0f));
            g.setColour (C (0xe0101114));
            g.fillRoundedRectangle (pill, 4.0f);
            g.setColour (grCol.withAlpha (0.7f));
            g.drawRoundedRectangle (pill.reduced (0.5f), 4.0f, 1.0f);
            g.setColour (text);
            g.drawText (label, pill, juce::Justification::centred, false);
        }
    }
    // Ceiling.
    const float ceil = proc.apvts.getRawParameterValue ("ceiling")->load();
    const float yc = yLevel (lwall::dbToGain (ceil));
    juce::Path dash;
    dash.startNewSubPath (plot.getX(), yc);
    dash.lineTo (plot.getRight(), yc);
    juce::Path dashed;
    const float pattern[] = { 6.0f, 4.0f };
    juce::PathStrokeType (1.2f).createDashedStroke (dashed, dash, pattern, 2);
    g.setColour (purple);
    g.fillPath (dashed);
    g.restoreState();

    g.setFont (wide (10.0f, 0.1f));
    g.setColour (text.withAlpha (0.85f));
    g.drawText ("TECHO " + dbNum (ceil) + " dBTP", juce::Rectangle<float> (plot.getX() + 10.0f, yc - 16.0f, 200.0f, 14.0f), juce::Justification::centredLeft, false);
    // Legend.
    float lx = plot.getX() + 10.0f;
    const float ly = plot.getBottom() - 20.0f;
    for (auto [name, col] : { std::pair<const char*, juce::Colour> { "ENTRA", inGrey.brighter (0.6f) }, { "SALE", accent }, { "REDUCCI\xc3\x93N", grCol } })
    {
        juce::String label = juce::String::fromUTF8 (name);
        g.setColour (col);
        g.fillRoundedRectangle (lx, ly + 3.0f, 10.0f, 8.0f, 2.0f);
        g.setColour (text.withAlpha (0.8f));
        g.drawText (label, juce::Rectangle<float> (lx + 15.0f, ly, 120.0f, 14.0f), juce::Justification::centredLeft, false);
        lx += 24.0f + juce::GlyphArrangement::getStringWidth (wide (10.0f, 0.1f), label);
    }
}

//==============================================================================
NumbersPanel::NumbersPanel (WallProcessor& p) : proc (p)
{
    resetButton.setTooltip (u8 ("Pone en cero el LUFS integrado, los máximos de true peak y la reducción máxima. Úsalo antes de reproducir la canción completa."));
    resetButton.onClick = [this] { proc.engine.resetMeters(); update(); };
    addAndMakeVisible (resetButton);
}

void NumbersPanel::resized() { resetButton.setBounds (getWidth() - 104, getHeight() - 40, 90, 26); }

void NumbersPanel::update()
{
    auto& mt = proc.engine.meters;
    gr = mt.grDb.load(); grMax = mt.grMaxDb.load();
    grShown = gr < grShown ? gr : grShown + 0.35f * (gr - grShown);
    m = mt.momentary.load(); s = mt.shortTerm.load(); i = mt.integrated.load();
    tp = lwall::gainToDb (mt.outTp.load()); tpMax = lwall::gainToDb (mt.outTpMax.load()); inTp = lwall::gainToDb (mt.inTpMax.load());
    match = mt.matchDb.load(); body = mt.bodyDb.load();
    repaint();
}

void NumbersPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    cardFill (g, r);
    auto inner = r.reduced (14.0f, 12.0f);

    // Gain reduction bar (vertical, 0 ... -18 dB from the top).
    auto bar = inner.removeFromLeft (46.0f);
    g.setFont (wide (9.5f, 0.12f));
    g.setColour (textDim);
    g.drawText ("GR", bar.removeFromTop (14.0f), juce::Justification::centred, false);
    auto numBox = bar.removeFromBottom (36.0f);
    bar = bar.reduced (10.0f, 4.0f);
    drawRecessed (g, bar.expanded (1.5f), 4.0f, C (0xff111316));
    drawLip (g, bar.expanded (1.5f), 4.0f);
    const float frac = juce::jlimit (0.0f, 1.0f, -grShown / 18.0f), fracMax = juce::jlimit (0.0f, 1.0f, -grMax / 18.0f);
    g.setGradientFill (juce::ColourGradient (grCol.brighter (0.35f), bar.getX(), 0, grCol.darker (0.35f), bar.getRight(), 0, false));
    g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * frac), 3.0f);
    g.setColour (text);
    g.fillRect (bar.getX(), bar.getY() + bar.getHeight() * fracMax - 1.0f, bar.getWidth(), 2.0f);
    g.setFont (plain (8.5f));
    g.setColour (textDim);
    for (int db : { 0, 3, 6, 9, 12, 18 })
        g.drawText (juce::String (db), juce::Rectangle<float> (bar.getRight() + 1.0f, bar.getY() + bar.getHeight() * (float) db / 18.0f - 5.0f, 14.0f, 10.0f),
                    juce::Justification::centredLeft, false);
    g.setFont (wide (14.0f, 0.02f));
    drawText3D (g, dbNum (grShown), numBox.removeFromTop (18.0f), juce::Justification::centred, grCol);
    g.setFont (plain (9.5f));
    g.setColour (textDim);
    g.drawText (u8 ("máx ") + dbNum (grMax), numBox, juce::Justification::centred, false);

    // Numbers.
    inner.removeFromLeft (14.0f);
    auto row = [&] (const juce::String& name, const juce::String& value, const juce::String& unit, juce::Colour col, bool bigRow)
    {
        auto line = inner.removeFromTop (bigRow ? 46.0f : 30.0f);
        g.setFont (wide (9.5f, 0.12f));
        g.setColour (textDim);
        g.drawText (name, line.removeFromTop (12.0f), juce::Justification::centredLeft, false);
        g.setFont (wide (bigRow ? 26.0f : 16.0f, 0.02f));
        const float vw = juce::GlyphArrangement::getStringWidth (wide (bigRow ? 26.0f : 16.0f, 0.02f), value);
        drawText3D (g, value, line, juce::Justification::centredLeft, col);
        g.setFont (plain (10.0f));
        g.setColour (textDim);
        g.drawText (unit, line.withTrimmedLeft (vw + 6.0f), juce::Justification::centredLeft, false);
    };
    auto lufsText = [] (float v) { return v <= -70.0f ? u8 ("\xe2\x80\x94") : dbNum (v); };
    row ("LUFS CORTO (3 s)", lufsText (s), "LUFS", text, true);
    row (u8 ("LUFS INTEGRADO"), lufsText (i), "LUFS", accent, true);
    row (u8 ("LUFS MOMENTÁNEO"), lufsText (m), "LUFS", text, false);
    row ("TRUE PEAK SALIDA", dbNum (tpMax), u8 ("dBTP máx"), tpMax > proc.apvts.getRawParameterValue ("ceiling")->load() + 0.05f ? red : green, false);
    row ("TRUE PEAK ENTRADA", dbNum (inTp), u8 ("dBTP máx"), inTp > 0.0f ? red : text, false);
    row ("GAIN MATCH", dbNum (match), "dB", text, false);
    row ("CUERPO", "+" + dbNum (body).trimCharactersAtStart (u8 ("\xe2\x88\x92")), "dB", text, false);
}

//==============================================================================
OutputMeter::OutputMeter (WallProcessor& p) : proc (p)
{
    setTooltip (u8 ("Lo que sale del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                    "La luz CLIP queda encendida si se pasó; haz clic para apagarla. Con LACH Wall nunca debería prenderse."));
}

static float peakHeight (float lin) { return juce::jlimit (0.0f, 1.0f, (lwall::gainToDb (lin, -100.0f) + 60.0f) / 60.0f); }

bool OutputMeter::update()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float v = std::round (peakHeight (proc.engine.meters.outPeak[c].load()) * 200.0f) / 200.0f;
        if (v >= hold[c]) { hold[c] = v; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (v, hold[c] - 0.02f);
        if (! juce::approximatelyEqual (v, shown[c]) || holdTicks[c] <= 0) { shown[c] = v; changed = true; }
    }
    const bool clip = proc.engine.meters.clipped.load();
    if (clip != shownClip) { shownClip = clip; changed = true; }
    return changed;
}

void OutputMeter::mouseDown (const juce::MouseEvent&) { proc.engine.meters.clipped = false; update(); repaint(); }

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
        drawRecessed (g, bar.expanded (1.0f), 3.0f, C (0xff121417));
        drawLip (g, bar.expanded (1.0f), 3.0f);
        auto lit = bar.withRight (r.getX() + r.getWidth() * juce::jmax (0.0f, shown[c]));
        auto seg = [&] (float from, float to, juce::Colour col)
        {
            auto part = lit.withLeft (juce::jmax (lit.getX(), from)).withRight (juce::jmin (lit.getRight(), to));
            if (part.getWidth() > 0.0f)
            {
                g.setGradientFill (juce::ColourGradient (col.brighter (0.35f), 0, part.getY(), col.darker (0.35f), 0, part.getBottom(), false));
                g.fillRect (part);
            }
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
        g.setColour (textDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (plain (8.5f));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (textDim);
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY() + 2.0f, 28.0f, 10.0f), juce::Justification::centred, false);
    }
    drawRaised (g, clip, 4.0f, shownClip ? red.brighter (0.3f) : C (0xff4a2020), shownClip ? red.darker (0.3f) : C (0xff2a1212), buttonDepth);
    g.setFont (wide (9.0f, 0.1f));
    g.setColour (shownClip ? juce::Colours::white : textDim.withAlpha (0.6f));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
WallPanel::WallPanel (WallProcessor& p)
    : proc (p), meter (p), display (p), numbers (p),
      modes (p, "mode", { "LIMPIO", "GOLPE", "FUERTE", "SUAVE" }),
      oversampling (p, "os", { "1x", "2x", "4x", "8x" }),
      drive (p, "drive", "Ganancia", u8 ("Cuánto empujas la mezcla contra el muro. Más ganancia = más volumen y más reducción. Doble clic: 0 dB."), true),
      ceiling (p, "ceiling", "Techo", u8 ("El máximo absoluto que sale (true peak, incluye los picos entre muestras). −1 dBTP es lo seguro para Spotify, Apple y YouTube. Doble clic: −1 dB."), true),
      release (p, "release", "Release", u8 ("Qué tan rápido suelta el muro después de un pico. Corto: más volumen pero puede bombear o distorsionar graves. "
                                             "Largo: más limpio y estable. Ya es adaptativo: suelta rápido tras golpes sueltos y lento cuando la mezcla está siempre arriba.")),
      look (p, "look", "Lookahead", u8 ("Cuánto mira hacia adelante para bajar el volumen antes del golpe. Largo: más suave y limpio. Corto: deja pasar más ataque (más punch). "
                                         "No cambia la latencia.")),
      clip (p, "clip", "Clip", u8 ("Cuánto del trabajo hace un clipper suave antes del limitador. 0 %: apagado (lo más limpio). Más: recorta las puntas de los golpes "
                                     "para que el limitador trabaje menos y no aplaste el punch. Se hace con oversampling para no ensuciar los agudos.")),
      body (p, "body", "Cuerpo", u8 ("Compresión hacia arriba: sube hasta 6 dB las partes suaves (colas, versos, reverbs) sin tocar los golpes. Da cuerpo sin aplastar. 0 %: apagado.")),
      lowProt (p, "lowprot", "Graves", u8 ("Protección de graves: el muro no se mueve dentro de una onda del bajo (eso es lo que suena a distorsión). Siempre hay una base de protección; más: graves todavía más firmes y limpios, a cambio de un poco menos de volumen.")),
      lowFreq (p, "lowfreq", "Frec. Graves", u8 ("Hasta dónde son \"graves\" para la protección. 100 Hz va bien casi siempre; súbelo si el bajo es muy grave y grande.")),
      link (p, "link", "Link", u8 ("100 %: la izquierda y la derecha bajan juntas (la imagen no se mueve). Menos: cada lado se limita aparte, pero lo que está al centro "
                                     "(voz, bombo, bajo) siempre se mantiene unido para no mover el centro."))
{
    setWantsKeyboardFocus (true);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    help.setContent (wallHelp(), accent);
    addAndMakeVisible (help);
    addAndMakeVisible (meter);
    undoButton.setButtonText ("DESHACER");
    redoButton.setButtonText ("REHACER");
    undoButton.setTooltip (u8 ("Deshace el último cambio. Cmd+Z"));
    redoButton.setTooltip (u8 ("Rehace lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undoManager.undo(); refreshNow(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); refreshNow(); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    addAndMakeVisible (display);
    addAndMakeVisible (numbers);
    modes.setTooltip (u8 ("LIMPIO: natural, para casi todo. GOLPE: deja respirar el ataque del bombo y la caja. "
                          "FUERTE: lo más fuerte, para música moderna densa. SUAVE: lo más suave y sin artefactos, para acústico, jazz o clásica."));
    oversampling.setTooltip (u8 ("Calidad del clipper. 4x es el punto ideal. 8x: lo más limpio, más CPU. 1x: sin oversampling (más rápido, puede ensuciar agudos si usas CLIP)."));
    addAndMakeVisible (modes);
    addAndMakeVisible (oversampling);
    matchButton.setTooltip (u8 ("Baja la salida al mismo volumen que entra, para comparar con el bypass sin que el volumen te engañe. Solo para escuchar: apágalo antes de exportar."));
    deltaButton.setTooltip (u8 ("Escuchas solo lo que el muro le está quitando a la mezcla. Si oyes música clara (bombo, voz), te estás pasando. Apágalo antes de exportar."));
    lowLatButton.setTooltip (u8 ("Para grabar o tocar en vivo: lookahead máximo de 1 ms (casi sin retraso). Suena un poco menos limpio."));
    for (auto* b : { &matchButton, &deltaButton, &lowLatButton })
    {
        b->setClickingTogglesState (true);
        b->setColour (juce::TextButton::buttonOnColourId, b == &deltaButton ? red : accent);
        b->onClick = [this] { proc.undoManager.beginNewTransaction(); };
        addAndMakeVisible (*b);
    }
    matchAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "match", matchButton);
    deltaAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "delta", deltaButton);
    lowLatAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "lowlat", lowLatButton);
    for (auto* k : { &drive, &ceiling, &release, &look, &body, &lowProt, &lowFreq, &link }) addAndMakeVisible (*k);
    // CLIP was removed from the panel (LEO uses a separate clipper); its parameter stays for old sessions but does nothing.
    setSize (WallEditor::baseWidth, WallEditor::baseHeight);
    refreshNow();
    startTimerHz (30);
}

WallPanel::~WallPanel() { stopTimer(); }

void WallPanel::resized()
{
    undoButton.setBounds (680, 28, 90, 28);
    redoButton.setBounds (776, 28, 90, 28);
    meter.setBounds (880, 20, 190, 44);
    display.setBounds (30, 86, 720, 330);
    numbers.setBounds (764, 86, 306, 330);
    modes.setBounds (30, 430, 420, 32);
    oversampling.setBounds (462, 430, 170, 32);
    matchButton.setBounds (650, 432, 128, 28);
    deltaButton.setBounds (786, 432, 90, 28);
    lowLatButton.setBounds (884, 432, 186, 28);
    drive.setBounds (34, 484, 170, 196);
    ceiling.setBounds (214, 484, 170, 196);
    int x = 404 + 47;
    for (auto* k : { &release, &look, &body, &lowProt, &lowFreq, &link })
    {
        k->setBounds (x, 516, 94, 132);
        x += 95;
    }
    float hx = 30.0f;
    if (brandLogo.isValid()) hx += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 16.0f;
    const float w = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH WALL");
    help.setBounds (juce::Rectangle<float> (hx - 4.0f, 20.0f, w + 24.0f, 36.0f).toNearestInt());
    help.setBadgeSize (14.0f);
}

void WallPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    // Header plate, slightly raised.
    drawRaised (g, juce::Rectangle<float> (8.0f, 8.0f, b.getWidth() - 16.0f, 64.0f), 10.0f, C (0xff272b31), C (0xff1a1d21), 0.8f);
    float x = 30.0f;
    if (brandLogo.isValid())
    {
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.setColour (text);
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 25.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
        g.setColour (textDim.withAlpha (0.5f));
        g.fillRect (x - 8.0f, 24.0f, 1.0f, 28.0f);
    }
    g.setFont (wide (24.0f, 0.12f));
    drawText3D (g, "LACH", juce::Rectangle<float> (x, 22.0f, 200.0f, 32.0f), juce::Justification::centredLeft, text);
    const float lw = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "LACH ");
    drawText3D (g, "WALL", juce::Rectangle<float> (x + lw, 22.0f, 200.0f, 32.0f), juce::Justification::centredLeft, accent);
    g.setFont (plain (11.0f));
    g.setColour (textDim);
    g.drawText ("MASTERING LIMITER", juce::Rectangle<float> (x + lw + 112.0f, 30.0f, 200.0f, 18.0f), juce::Justification::centredLeft, false);

    // Card behind the knobs.
    cardFill (g, juce::Rectangle<float> (30.0f, 476.0f, 1040.0f, 204.0f));
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (394.0f, 492.0f, 1.0f, 172.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRect (395.0f, 492.0f, 1.0f, 172.0f);
    g.setFont (wide (9.5f, 0.14f));
    g.setColour (textDim);
    g.drawText (u8 ("CARÁCTER"), juce::Rectangle<float> (408.0f, 490.0f, 300.0f, 14.0f), juce::Justification::centredLeft, false);
}

bool WallPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        refreshNow();
        return true;
    }
    return false;
}

void WallPanel::refreshNow()
{
    display.update();
    numbers.update();
    if (meter.update()) meter.repaint();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
}

//==============================================================================
WallEditor::WallEditor (WallProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    // Resizable by dragging the corner: the whole interface is scaled with a transform.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2, (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

WallEditor::~WallEditor() { setLookAndFeel (nullptr); }

void WallEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
