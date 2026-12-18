#include "PluginEditor.h"
#include "HelpText.h"
#include "BinaryData.h"

namespace
{
using C = juce::Colour;
const C bgCentre (0xff0d2140), bgEdge (0xff040a16), grid (0xff0e2440), panelFill (0xb30b1a2e), panelEdge (0xff1f3f66),
        text (0xffe8f6ff), dim (0xff9fc4e4), dimmer (0xff6f97bd), cyan (0xff3fd4ff), violet (0xff8b7bff), blue (0xff4d8dff),
        orange (0xffffae2b), red (0xffff4d6d), inFill (0xff1b3b66), inEdge (0xff3a5f8f), boxFill (0xff020a14), btnFill (0xff061626);
const C mGreen (0xff2bd96b), mYellow (0xffffd23f), mRed (0xffff4d4d);

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
juce::Font font (float h, float kern = 0.0f, bool bold = false)
{
    juce::Font f (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    f.setExtraKerningFactor (kern);
    return f;
}
float textW (const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth (f, s); }

/** A line with a soft glow around it. */
void glowStroke (juce::Graphics& g, const juce::Path& p, C col, float w)
{
    g.setColour (col.withAlpha (0.10f));
    g.strokePath (p, juce::PathStrokeType (w + 6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (col.withAlpha (0.22f));
    g.strokePath (p, juce::PathStrokeType (w + 2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (col);
    g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

/** Chamfered HUD panel with glowing corner brackets and a spaced title. */
void hudPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, C col)
{
    const float cut = 12.0f;
    juce::Path body;
    body.startNewSubPath (r.getX() + cut, r.getY());
    body.lineTo (r.getRight(), r.getY());
    body.lineTo (r.getRight(), r.getBottom() - cut);
    body.lineTo (r.getRight() - cut, r.getBottom());
    body.lineTo (r.getX(), r.getBottom());
    body.lineTo (r.getX(), r.getY() + cut);
    body.closeSubPath();
    g.setColour (panelFill);
    g.fillPath (body);
    g.setColour (panelEdge);
    g.strokePath (body, juce::PathStrokeType (1.0f));
    juce::Path a, b;
    a.startNewSubPath (r.getX(), r.getY() + 36.0f); a.lineTo (r.getX(), r.getY() + cut); a.lineTo (r.getX() + cut, r.getY()); a.lineTo (r.getX() + 54.0f, r.getY());
    b.startNewSubPath (r.getRight(), r.getBottom() - 36.0f); b.lineTo (r.getRight(), r.getBottom() - cut); b.lineTo (r.getRight() - cut, r.getBottom()); b.lineTo (r.getRight() - 54.0f, r.getBottom());
    glowStroke (g, a, col, 2.2f);
    glowStroke (g, b, col, 2.2f);
    if (title.isNotEmpty())
    {
        auto f = font (14.0f, 0.3f, true);
        g.setColour (col);
        g.fillRect (r.getX() + 12.0f, r.getY() + 21.0f, 5.0f, 2.0f);
        g.setFont (f);
        g.setColour (text);
        g.drawText (title, juce::Rectangle<float> (r.getX() + 21.0f, r.getY() + 12.0f, 600.0f, 20.0f), juce::Justification::centredLeft, false);
        const float x0 = r.getX() + 21.0f + textW (f, title) + 14.0f;
        g.setColour (panelEdge);
        g.fillRect (x0, r.getY() + 22.0f, juce::jmax (0.0f, r.getRight() - 18.0f - x0), 1.0f);
    }
}

/** Chamfered button shape (cut on the top-right corner). */
juce::Path chamfer (juce::Rectangle<float> r, float cut = 5.0f)
{
    juce::Path p;
    p.startNewSubPath (r.getX(), r.getY());
    p.lineTo (r.getRight() - cut, r.getY());
    p.lineTo (r.getRight(), r.getY() + cut);
    p.lineTo (r.getRight(), r.getBottom());
    p.lineTo (r.getX(), r.getBottom());
    p.closeSubPath();
    return p;
}

void headphones (juce::Graphics& g, juce::Point<float> c, float s, C col)
{
    juce::Path band;
    band.addCentredArc (c.x, c.y + s * 0.15f, s * 0.42f, s * 0.42f, 0.0f, -juce::MathConstants<float>::halfPi * 1.15f,
                        juce::MathConstants<float>::halfPi * 1.15f, true);
    g.setColour (col);
    g.strokePath (band, juce::PathStrokeType (s * 0.11f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.fillRoundedRectangle (c.x - s * 0.50f, c.y + s * 0.05f, s * 0.24f, s * 0.42f, s * 0.07f);
    g.fillRoundedRectangle (c.x + s * 0.26f, c.y + s * 0.05f, s * 0.24f, s * 0.42f, s * 0.07f);
}

/** The key ("thr", "attack"...) of each listen value. */
const char* listenKey (int v)
{
    static const char* keys[] = { "", "todo", "thr", "ratio", "attack", "release", "knee", "look", "mix", "out", "schpf" };
    return (v > 0 && v < lcomp::numListen) ? keys[v] : "";
}

void padlock (juce::Graphics& g, juce::Point<float> c, float h, juce::Colour col)
{
    const float w = h * 0.8f;
    auto body = juce::Rectangle<float> (c.x - w * 0.5f, c.y - h * 0.05f, w, h * 0.55f);
    g.setColour (col);
    g.fillRoundedRectangle (body, 1.5f);
    juce::Path shackle;
    shackle.addCentredArc (c.x, body.getY(), w * 0.32f, h * 0.38f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.strokePath (shackle, juce::PathStrokeType (1.4f));
}

juce::String niceValue (juce::String s) { return s.replaceCharacter ('.', ',').replace ("-", u8 ("\xe2\x88\x92")); }
} // namespace

//==============================================================================
CompLook::CompLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, C (0xf0061224));
    setColour (juce::TooltipWindow::textColourId, text);
}

void CompLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto area = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const auto c = area.getCentre();
    const float ring = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 2.0f;
    const float r = ring - 12.0f;
    const C col = C ((juce::uint32) (juce::int64) s.getProperties().getWithDefault ("col", (juce::int64) cyan.getARGB()));
    const float angle = a0 + pos * (a1 - a0);
    // Tick ring.
    for (int i = 0; i <= 40; ++i)
    {
        const float t = (float) i / 40.0f, an = a0 + t * (a1 - a0);
        const float r1 = ring - (i % 5 == 0 ? 6.0f : 4.0f), r2 = ring;
        const auto dir = juce::Point<float> (std::sin (an), -std::cos (an));
        g.setColour (t <= pos + 0.001f ? col.withAlpha (0.95f) : C (0xff1d3550));
        g.drawLine ({ c + dir * r1, c + dir * r2 }, 1.3f);
    }
    // Glowing value arc.
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, r + 3.5f, r + 3.5f, 0.0f, a0, angle, true);
    glowStroke (g, arc, col, 3.2f);
    // Body.
    g.setColour (C (0xff0a1626));
    g.fillEllipse (c.x - r - 1.5f, c.y - r - 1.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
    g.setGradientFill (juce::ColourGradient (C (0xff1c3150), c.x - r * 0.3f, c.y - r * 0.45f, C (0xff050d1a), c.x + r * 0.6f, c.y + r, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    // Dot.
    const auto dot = c + juce::Point<float> (std::sin (angle), -std::cos (angle)) * (r - 6.0f);
    g.setColour (col.withAlpha (0.35f));
    g.fillEllipse (dot.x - 4.0f, dot.y - 4.0f, 8.0f, 8.0f);
    g.setColour (C (0xffdffbff));
    g.fillEllipse (dot.x - 2.3f, dot.y - 2.3f, 4.6f, 4.6f);
}

void CompLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    auto p = chamfer (r, juce::jmin (6.0f, r.getHeight() * 0.3f));
    g.setColour (on ? C (0xff0c3a52) : down ? C (0xff0a2034) : over ? C (0xff0a1e33) : btnFill);
    g.fillPath (p);
    if (on) glowStroke (g, p, cyan, 1.0f);
    else { g.setColour (b.isEnabled() ? C (0xff2a6f9a) : panelEdge); g.strokePath (p, juce::PathStrokeType (1.0f)); }
}

void CompLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const float h = (float) b.getHeight();
    g.setFont (font (juce::jmin (11.0f, h * 0.55f), 0.18f));
    g.setColour (b.getToggleState() ? text : b.isEnabled() ? dim : dimmer.withAlpha (0.4f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
ListenButton::ListenButton (CompProcessor& p, int v, juce::String t) : proc (p), value (v), text (std::move (t))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    getProperties().set ("help", listenKey (v));
    proc.apvts.addParameterListener ("listen", this);
}
ListenButton::~ListenButton() { proc.apvts.removeParameterListener ("listen", this); }
void ListenButton::parameterChanged (const juce::String&, float)
{
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<ListenButton> (this)] { if (sp) sp->repaint(); });
}
bool ListenButton::isOn() const { return (int) proc.apvts.getRawParameterValue ("listen")->load() == value; }

void ListenButton::paint (juce::Graphics& g)
{
    const bool on = isOn(), over = isMouseOver();
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    auto p = chamfer (r, 5.0f);
    g.setColour (on ? C (0xff3a2608) : over ? C (0xff0a2034) : btnFill);
    g.fillPath (p);
    const C col = on ? orange : over ? cyan : C (0xff2a6f9a);
    if (on) glowStroke (g, p, orange, 1.2f);
    else { g.setColour (col); g.strokePath (p, juce::PathStrokeType (1.0f)); }
    if (text.isEmpty())
        headphones (g, r.getCentre().translated (0.0f, -1.5f), r.getHeight() * 0.62f, on ? orange : over ? cyan : dim);
    else
    {
        headphones (g, { r.getX() + 18.0f, r.getCentreY() - 1.5f }, r.getHeight() * 0.55f, on ? orange : dim);
        g.setFont (font (11.0f, 0.18f, true));
        g.setColour (on ? orange : dim);
        g.drawText (text, r.withTrimmedLeft (32.0f), juce::Justification::centred, false);
    }
}

void ListenButton::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    if (auto* prm = proc.apvts.getParameter ("listen"))
    {
        proc.undoManager.beginNewTransaction();
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (isOn() ? 0 : value)));
        prm->endChangeGesture();
    }
    repaint();
}

//==============================================================================
TeachKnob::TeachKnob (CompProcessor& p, const juce::String& id, const juce::String& t, int listenValue, juce::Colour c, const juce::String& autoId)
    : title (t), colour (c), listen (p, listenValue)
{
    getProperties().set ("help", id);
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.getProperties().set ("col", (juce::int64) c.getARGB());
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.onDragStart = [&p] { p.undoManager.beginNewTransaction(); };
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
    addAndMakeVisible (listen);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
    if (auto* prm = p.apvts.getParameter (id))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    if (autoId.isNotEmpty())
    {
        autoButton.setClickingTogglesState (true);
        autoButton.onClick = [&p] { p.undoManager.beginNewTransaction(); };
        autoButton.onStateChange = [this] { repaint(); };
        addAndMakeVisible (autoButton);
        autoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, autoId, autoButton);
    }
}

void TeachKnob::setLocked (bool shouldLock, const juce::String& fixedValue)
{
    locked = shouldLock;
    fixedText = fixedValue;
    for (juce::Component* c : { (juce::Component*) &slider, (juce::Component*) &listen, (juce::Component*) &autoButton })
    {
        c->setInterceptsMouseClicks (! locked, ! locked);
        c->setAlpha (locked ? 0.28f : 1.0f);
    }
    if (autoAttachment != nullptr) autoButton.setVisible (! locked); // the padlock takes its place
    setMouseCursor (locked ? juce::MouseCursor::NormalCursor : juce::MouseCursor::ParentCursor);
    repaint();
}

void TeachKnob::resized()
{
    const int w = getWidth();
    slider.setBounds ((w - 80) / 2, 20, 80, 80);
    listen.setBounds ((w - 40) / 2, 134, 40, 20);
    autoButton.setBounds (w - 30, 26, 30, 14);
}

void TeachKnob::paint (juce::Graphics& g)
{
    const float w = (float) getWidth();
    g.setFont (font (11.0f, 0.3f));
    g.setColour (locked ? dimmer : dim);
    g.drawText (title, juce::Rectangle<float> (0.0f, 0.0f, w, 14.0f), juce::Justification::centred, false);
    if (locked) padlock (g, { w - 10.0f, 30.0f }, 12.0f, orange.withAlpha (0.85f));
    auto box = juce::Rectangle<float> ((w - 64.0f) * 0.5f, 106.0f, 64.0f, 20.0f);
    g.setColour (boxFill);
    g.fillRect (box);
    g.setColour (C (0xff1d3a5c));
    g.drawRect (box, 1.0f);
    juce::String v = slider.getTextFromValue (slider.getValue());
    if (autoButton.isVisible() && autoButton.getToggleState() && title == "RELEASE") v = "AUTO";
    if (locked) v = fixedText;
    g.setFont (font (12.0f));
    g.setColour (locked ? orange.withAlpha (0.85f) : text);
    g.drawText (niceValue (v), box, juce::Justification::centred, false);
}

//==============================================================================
PillChoice::PillChoice (CompProcessor& p, const juce::String& paramId, juce::StringArray l, juce::Colour c)
    : proc (p), id (paramId), labels (std::move (l)), colour (c)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    getProperties().set ("help", paramId);
    proc.apvts.addParameterListener (id, this);
}
PillChoice::~PillChoice() { proc.apvts.removeParameterListener (id, this); }
void PillChoice::parameterChanged (const juce::String&, float)
{
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PillChoice> (this)] { if (sp) sp->repaint(); });
}

void PillChoice::paint (juce::Graphics& g)
{
    const int sel = locked ? fixed : (int) proc.apvts.getRawParameterValue (id)->load();
    auto r = getLocalBounds().toFloat();
    const float w = r.getWidth() / (float) labels.size();
    for (int i = 0; i < labels.size(); ++i)
    {
        auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (1.5f, 1.0f);
        auto p = chamfer (cell, 4.0f);
        const bool on = i == sel;
        g.setColour (on ? C (0xff0c3a52) : btnFill);
        g.fillPath (p);
        if (on) glowStroke (g, p, colour, 1.0f);
        else { g.setColour (panelEdge); g.strokePath (p, juce::PathStrokeType (1.0f)); }
        g.setFont (font (juce::jmin (10.0f, r.getHeight() * 0.5f), 0.1f, on));
        g.setColour (on ? text : dimmer);
        g.drawText (labels[i], cell, juce::Justification::centred, false);
    }
}

void PillChoice::setLocked (bool shouldLock, int fixedIndex)
{
    locked = shouldLock;
    fixed = fixedIndex;
    setAlpha (locked ? 0.35f : 1.0f);
    setMouseCursor (locked ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    repaint();
}

void PillChoice::mouseUp (const juce::MouseEvent& e)
{
    if (locked) return;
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
CompDisplay::CompDisplay (CompProcessor& p) : proc (p) { getProperties().set ("help", "display"); }

void CompDisplay::update()
{
    auto& m = proc.engine.meters;
    const int w = m.histWrite.load (std::memory_order_acquire);
    if (readPos < 0) readPos = w;
    int guard = 0;
    bool any = false;
    while (readPos != w && guard++ < lcomp::Meters::historySize)
    {
        in[(size_t) head] = m.histIn[(size_t) readPos].load();
        out[(size_t) head] = m.histOut[(size_t) readPos].load();
        gr[(size_t) head] = m.histGr[(size_t) readPos].load();
        head = (head + 1) % points;
        readPos = (readPos + 1) % lcomp::Meters::historySize;
        any = true;
    }
    // Bar: falls fast with the compressor, comes back a bit slower so the eye can follow; peak hold 1.5 s.
    const float now = juce::jmin (0.0f, proc.engine.meters.grDb.load());
    meterGr = now < meterGr ? now : meterGr + 0.35f * (now - meterGr);
    if (meterGr <= holdGr) { holdGr = meterGr; holdTicks = 45; }
    else if (--holdTicks <= 0) holdGr = meterGr;
    if (any || std::abs (meterGr - shownGr) > 0.05f || holdTicks == 0) { shownGr = meterGr; repaint(); }
}

void CompDisplay::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    hudPanel (g, r, u8 ("LO QUE HACE EL COMPRESOR"), cyan);
    // Legend.
    {
        float lx = r.getRight() - 300.0f;
        g.setFont (font (9.5f, 0.25f));
        for (auto [name, col] : { std::pair<const char*, C> { "ENTRADA", inEdge }, { "SALIDA", cyan }, { "CU\xc3\x81NTO BAJA", red } })
        {
            g.setColour (col);
            g.fillEllipse (lx, 19.0f, 6.0f, 6.0f);
            g.setColour (col == inEdge ? dimmer : col);
            const auto s = u8 (name);
            g.drawText (s, juce::Rectangle<float> (lx + 9.0f, 14.0f, 140.0f, 16.0f), juce::Justification::centredLeft, false);
            lx += 26.0f + textW (font (9.5f, 0.25f), s);
        }
    }
    auto plot = r.reduced (30.0f, 0.0f).withTrimmedTop (36.0f).withTrimmedBottom (30.0f);
    auto grStrip = plot.removeFromRight (48.0f);
    const float mid = plot.getCentreY(), half = plot.getHeight() * 0.5f;
    auto amp = [&] (float lin) { return half * juce::jlimit (0.0f, 1.0f, (lcomp::gainToDb (lin, -100.0f) + 48.0f) / 48.0f); };
    auto yGr = [&] (float db) { return plot.getY() + plot.getHeight() * 0.42f * juce::jlimit (0.0f, 1.0f, -db / 24.0f); };
    const float dx = plot.getWidth() / (float) (points - 1);
    auto mirror = [&] (const std::array<float, points>& v)
    {
        juce::Path p;
        for (int i = 0; i < points; ++i)
        {
            const float x = plot.getX() + dx * (float) i, y = mid - amp (v[(size_t) ((head + i) % points)]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        for (int i = points - 1; i >= 0; --i)
            p.lineTo (plot.getX() + dx * (float) i, mid + amp (v[(size_t) ((head + i) % points)]));
        p.closeSubPath();
        return p;
    };
    g.saveState();
    g.reduceClipRegion (plot.expanded (0.0f, 2.0f).toNearestInt());
    // In.
    auto inPath = mirror (in);
    g.setColour (inFill.withAlpha (0.55f));
    g.fillPath (inPath);
    g.setColour (inEdge);
    g.strokePath (inPath, juce::PathStrokeType (1.0f));
    // Out.
    auto outPath = mirror (out);
    g.setGradientFill (juce::ColourGradient (cyan.withAlpha (0.38f), 0, mid - half, cyan.withAlpha (0.06f), 0, mid, false));
    g.fillPath (outPath);
    glowStroke (g, outPath, cyan, 1.3f);
    // Threshold lines.
    const float thr = proc.apvts.getRawParameterValue ("thr")->load();
    const float ty = amp (lcomp::dbToGain (thr));
    const float dashes[] = { 7.0f, 5.0f };
    for (float yy : { mid - ty, mid + ty })
    {
        juce::Path line, dashed;
        line.startNewSubPath (plot.getX(), yy);
        line.lineTo (plot.getRight(), yy);
        juce::PathStrokeType (1.3f).createDashedStroke (dashed, line, dashes, 2);
        g.setColour (orange.withAlpha (yy < mid ? 0.95f : 0.45f));
        g.fillPath (dashed);
    }
    // Gain reduction from the top.
    juce::Path grLine, grArea;
    for (int i = 0; i < points; ++i)
    {
        const float x = plot.getX() + dx * (float) i, y = yGr (gr[(size_t) ((head + i) % points)]);
        if (i == 0) { grLine.startNewSubPath (x, y); grArea.startNewSubPath (x, plot.getY()); }
        else grLine.lineTo (x, y);
        grArea.lineTo (x, y);
    }
    grArea.lineTo (plot.getRight(), plot.getY());
    grArea.closeSubPath();
    g.setGradientFill (juce::ColourGradient (red.withAlpha (0.5f), 0, plot.getY(), red.withAlpha (0.0f), 0, yGr (-24.0f), false));
    g.fillPath (grArea);
    glowStroke (g, grLine, red, 1.6f);
    g.restoreState();
    // Threshold tag and current GR number.
    auto tag = juce::Rectangle<float> (plot.getRight() - 120.0f, mid - ty - 17.0f, 118.0f, 15.0f);
    g.setColour (C (0xe02a1a04));
    g.fillRect (tag);
    g.setColour (orange);
    g.drawRect (tag, 1.0f);
    g.setFont (font (9.5f, 0.15f));
    g.drawText ("THRESHOLD " + niceValue (juce::String (thr, 1)), tag, juce::Justification::centred, false);
    const float grNow = proc.engine.meters.grDb.load();
    {
        // Vertical gain-reduction meter (like the needle/LEDs of a hardware compressor): 0 dB on top, -24 dB at the bottom.
        auto bar = juce::Rectangle<float> (grStrip.getX() + 10.0f, grStrip.getY() + 14.0f, 12.0f, grStrip.getHeight() - 14.0f);
        auto yOf = [&] (float db) { return bar.getY() + bar.getHeight() * juce::jlimit (0.0f, 1.0f, -db / 24.0f); };
        g.setFont (font (9.0f, 0.2f, true));
        g.setColour (red);
        g.drawText ("GR", juce::Rectangle<float> (bar.getX() - 6.0f, grStrip.getY(), 24.0f, 12.0f), juce::Justification::centred, false);
        g.setColour (C (0xff0a1626));
        g.fillRect (bar);
        g.setColour (C (0xff1d3a5c));
        g.drawRect (bar, 1.0f);
        const float yNow = yOf (meterGr);
        g.setGradientFill (juce::ColourGradient (red.withAlpha (0.95f), 0, bar.getY(), red.withAlpha (0.55f), 0, bar.getBottom(), false));
        g.fillRect (bar.withBottom (yNow).reduced (1.5f, 0.0f).withTrimmedTop (1.0f));
        if (holdGr < -0.1f)
        {
            g.setColour (C (0xfff2e6d0));
            g.fillRect (bar.getX() + 1.0f, yOf (holdGr) - 1.0f, bar.getWidth() - 2.0f, 2.0f);
        }
        g.setFont (font (8.5f));
        for (int db : { 0, 3, 6, 10, 15, 20, 24 })
        {
            const float y = yOf ((float) -db);
            g.setColour (C (0xff2a4a70));
            g.fillRect (bar.getRight() + 1.0f, y - 0.5f, 3.0f, 1.0f);
            g.setColour (dimmer);
            g.drawText (juce::String (db), juce::Rectangle<float> (bar.getRight() + 5.0f, y - 6.0f, 20.0f, 12.0f), juce::Justification::centredLeft, false);
        }
    }
    {
        auto pill = juce::Rectangle<float> (plot.getX() + 6.0f, plot.getBottom() - 24.0f, 116.0f, 18.0f);
        g.setColour (C (0xe0061224));
        g.fillRect (pill);
        g.setColour (red.withAlpha (0.7f));
        g.drawRect (pill, 1.0f);
        g.setFont (font (11.0f, 0.08f, true));
        g.setColour (red);
        g.drawText (u8 ("BAJA ") + niceValue (juce::String (grNow, 1)) + " dB", pill, juce::Justification::centred, false);
    }
    // Time scale.
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain)));
    g.setColour (dimmer);
    for (int s = 0; s <= 8; s += 2)
    {
        const float x = plot.getX() + plot.getWidth() * (float) s / 8.0f;
        const auto label = s == 8 ? juce::String ("AHORA") : u8 ("\xe2\x88\x92") + juce::String (8 - s) + " s";
        g.drawText (label, juce::Rectangle<float> (s == 0 ? x : s == 8 ? x - 60.0f : x - 30.0f, plot.getBottom() + 8.0f, 60.0f, 14.0f),
                    s == 0 ? juce::Justification::centredLeft : s == 8 ? juce::Justification::centredRight : juce::Justification::centred, false);
    }
}

//==============================================================================
CurveView::CurveView (CompProcessor& p) : proc (p) { getProperties().set ("help", "curve"); }

void CurveView::update()
{
    const float l = proc.engine.meters.levelDb.load(), gnow = proc.engine.meters.grDb.load();
    level = l > level ? l : level + 0.25f * (l - level);
    grNow = gnow;
    repaint();
}

void CurveView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    hudPanel (g, r, "CURVA", violet);
    const float side = juce::jmin (r.getWidth() - 56.0f, r.getHeight() - 80.0f);
    auto gr = juce::Rectangle<float> (r.getCentreX() - side * 0.5f, r.getY() + 40.0f, side, side);
    g.setColour (C (0xff030914));
    g.fillRect (gr);
    g.setColour (panelEdge);
    g.drawRect (gr, 1.0f);
    for (int i = 1; i < 6; ++i)
    {
        g.setColour (C (0xff0f2440));
        g.fillRect (gr.getX() + gr.getWidth() * (float) i / 6.0f, gr.getY(), 1.0f, gr.getHeight());
        g.fillRect (gr.getX(), gr.getY() + gr.getHeight() * (float) i / 6.0f, gr.getWidth(), 1.0f);
    }
    const float lo = -60.0f;
    auto px = [&] (float db) { return gr.getX() + gr.getWidth() * juce::jlimit (0.0f, 1.0f, (db - lo) / -lo); };
    auto py = [&] (float db) { return gr.getBottom() - gr.getHeight() * juce::jlimit (0.0f, 1.0f, (db - lo) / -lo); };
    {
        juce::Path diag, dashed;
        diag.startNewSubPath (px (lo), py (lo));
        diag.lineTo (px (0), py (0));
        const float d[] = { 5.0f, 5.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, diag, d, 2);
        g.setColour (C (0xff2a4a70));
        g.fillPath (dashed);
    }
    auto p = proc.readParams();
    const float knee = p.kneeDb;
    juce::Path curve;
    for (int i = 0; i <= 120; ++i)
    {
        const float x = lo + (-lo) * (float) i / 120.0f, y = x + lcomp::staticGr (x, p.thresholdDb, p.ratio, knee);
        if (i == 0) curve.startNewSubPath (px (x), py (y)); else curve.lineTo (px (x), py (y));
    }
    g.saveState();
    g.reduceClipRegion (gr.toNearestInt());
    glowStroke (g, curve, violet, 2.4f);
    // Threshold marker.
    g.setColour (orange.withAlpha (0.4f));
    g.fillRect (px (p.thresholdDb), gr.getY(), 1.0f, gr.getHeight());
    // Ball.
    if (level > lo)
    {
        const float bx = px (level), by = py (level + grNow), byIn = py (level);
        if (grNow < -0.2f)
        {
            juce::Path drop, dd;
            drop.startNewSubPath (bx, byIn);
            drop.lineTo (bx, by);
            const float d[] = { 3.0f, 3.0f };
            juce::PathStrokeType (1.3f).createDashedStroke (dd, drop, d, 2);
            g.setColour (red);
            g.fillPath (dd);
        }
        g.setColour (orange.withAlpha (0.25f));
        g.fillEllipse (bx - 9.0f, by - 9.0f, 18.0f, 18.0f);
        g.setColour (orange);
        g.fillEllipse (bx - 5.5f, by - 5.5f, 11.0f, 11.0f);
    }
    g.restoreState();
    auto info = juce::Rectangle<float> (gr.getRight() - 150.0f, gr.getBottom() - 24.0f, 144.0f, 18.0f);
    g.setColour (C (0xff0b1a2e));
    g.fillRect (info);
    g.setColour (panelEdge);
    g.drawRect (info, 1.0f);
    g.setFont (font (9.5f, 0.12f));
    g.setColour (dim);
    g.drawText ("RATIO " + niceValue (juce::String (p.ratio, p.ratio < 10.0f ? 1 : 0)) + ":1  " + u8 ("\xc2\xb7") + "  KNEE " + niceValue (juce::String (knee, 1)) + " dB",
                info, juce::Justification::centred, false);
    g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain)));
    g.setColour (dimmer);
    g.drawText (u8 ("ENTRADA \xe2\x86\x92"), juce::Rectangle<float> (gr.getX(), gr.getBottom() + 6.0f, 120.0f, 14.0f), juce::Justification::centredLeft, false);
    g.drawText (u8 ("\xe2\x86\x91 SALIDA"), juce::Rectangle<float> (gr.getRight() - 120.0f, gr.getBottom() + 6.0f, 120.0f, 14.0f), juce::Justification::centredRight, false);
}

//==============================================================================
OutputMeter::OutputMeter (CompProcessor& p) : proc (p) { getProperties().set ("help", "meter"); }

bool OutputMeter::update()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float pk = proc.engine.meters.outPeak[c].exchange (0.0f);
        const float v = juce::jlimit (0.0f, 1.0f, (lcomp::gainToDb (pk, -100.0f) + 60.0f) / 60.0f);
        const float nv = v > shown[c] ? v : juce::jmax (v, shown[c] - 0.025f);
        if (nv >= hold[c]) { hold[c] = nv; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (nv, hold[c] - 0.02f);
        if (! juce::approximatelyEqual (nv, shown[c]) || holdTicks[c] <= 0) changed = true;
        shown[c] = nv;
    }
    const bool clip = proc.engine.meters.clipped.load();
    if (clip != shownClip) { shownClip = clip; changed = true; }
    return changed;
}

void OutputMeter::mouseDown (const juce::MouseEvent&) { proc.engine.meters.clipped = false; update(); repaint(); }

void OutputMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::Path frame;
    frame.startNewSubPath (r.getX(), r.getY());
    frame.lineTo (r.getRight(), r.getY());
    frame.lineTo (r.getRight(), r.getBottom() - 10.0f);
    frame.lineTo (r.getRight() - 10.0f, r.getBottom());
    frame.lineTo (r.getX(), r.getBottom());
    frame.closeSubPath();
    g.setColour (C (0xff061224));
    g.fillPath (frame);
    g.setColour (panelEdge);
    g.strokePath (frame, juce::PathStrokeType (1.0f));
    g.setFont (font (9.0f, 0.3f));
    g.setColour (dimmer);
    g.drawText ("NIVEL DE SALIDA", juce::Rectangle<float> (r.getX() + 12.0f, r.getY() + 8.0f, 150.0f, 12.0f), juce::Justification::centredLeft, false);
    const float maxDb = lcomp::gainToDb (juce::jmax (proc.engine.meters.outPeak[0].load(), proc.engine.meters.outPeak[1].load(), 1.0e-6f), -100.0f);
    juce::ignoreUnused (maxDb);
    auto clip = juce::Rectangle<float> (r.getRight() - 50.0f, r.getY() + 25.0f, 38.0f, 26.0f);
    g.setColour (shownClip ? mRed : C (0xff2a0a12));
    g.fillRoundedRectangle (clip, 3.0f);
    g.setColour (shownClip ? mRed.brighter (0.4f) : C (0xff5a1a26));
    g.drawRoundedRectangle (clip, 3.0f, 1.0f);
    g.setFont (font (9.0f, 0.2f, true));
    g.setColour (shownClip ? juce::Colours::white : C (0xffff5d73));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
    const int segs = 30;
    const float x0 = r.getX() + 26.0f, segW = (clip.getX() - 8.0f - x0) / (float) segs;
    for (int c = 0; c < 2; ++c)
    {
        const float y = r.getY() + 27.0f + (float) c * 14.0f;
        g.setFont (font (9.0f));
        g.setColour (dimmer);
        g.drawText (c == 0 ? "L" : "R", juce::Rectangle<float> (r.getX() + 12.0f, y, 10.0f, 10.0f), juce::Justification::centredLeft, false);
        const int lit = juce::roundToInt (shown[c] * (float) segs), holdSeg = juce::roundToInt (hold[c] * (float) segs) - 1;
        for (int i = 0; i < segs; ++i)
        {
            const float db = -60.0f + 60.0f * ((float) i + 0.5f) / (float) segs;
            const C col = db < -12.0f ? mGreen : db < -3.0f ? mYellow : mRed;
            const bool on = i < lit || i == holdSeg;
            g.setColour (on ? col : col.withAlpha (0.13f));
            g.fillRect (x0 + segW * (float) i, y, segW - 1.5f, 10.0f);
        }
    }
}

//==============================================================================
CompPanel::CompPanel (CompProcessor& p)
    : proc (p), meter (p),
      style (p, "style", { "LIMPIO", u8 ("ÓPTICO"), "VINTAGE", "PUMP" }, cyan),
      detect (p, "detect", { "PICO", "RMS" }, violet),
      scSource (p, "scext", { "INTERNO", "EXTERNO" }, violet),
      display (p), curve (p),
      todo (p, lcomp::Todo, u8 ("TODO \xc2\xb7 LO QUE QUITA")),
      thr (p, "thr", "THRESHOLD", lcomp::Thr, cyan),
      ratio (p, "ratio", "RATIO", lcomp::Ratio, cyan),
      attack (p, "attack", "ATTACK", lcomp::Attack, cyan),
      release (p, "release", "RELEASE", lcomp::Release, cyan, "autorel"),
      knee (p, "knee", "KNEE", lcomp::Knee, violet),
      look (p, "look", "LOOKAHEAD", lcomp::Look, violet),
      mix (p, "mix", "MIX", lcomp::Mix, blue),
      out (p, "out", "OUTPUT", lcomp::Output, blue, "autogain"),
      schpf (p, "schpf", "SC FILTRO", lcomp::Sc, violet)
{
    setWantsKeyboardFocus (true);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    help.setContent (compHelp(), cyan);
    help.getProperties().set ("help", "help");
    addAndMakeVisible (help);
    addAndMakeVisible (meter);
    undoButton.setButtonText ("DESHACER");
    redoButton.setButtonText ("REHACER");
    for (auto* b : { &undoButton, &redoButton }) { b->getProperties().set ("help", "undo"); addAndMakeVisible (*b); }
    undoButton.onClick = [this] { proc.undoManager.undo(); refreshNow(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); refreshNow(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &style, &detect, &scSource, &display, &curve, &todo,
                                                                         &thr, &ratio, &attack, &release, &knee, &look, &mix, &out, &schpf })
        addAndMakeVisible (*c);
    addMouseListener (this, true);
    setSize (CompEditor::baseWidth, CompEditor::baseHeight);
    refreshNow();
    startTimerHz (30);
}

CompPanel::~CompPanel() { stopTimer(); removeMouseListener (this); }

void CompPanel::resized()
{
    const auto titleFont = font (30.0f, 0.24f);
    const float tw = textW (titleFont, "COMP");
    help.setBounds (juce::Rectangle<float> (218.0f, 22.0f, tw + 40.0f, 38.0f).toNearestInt());
    help.setBadgeSize (16.0f);
    undoButton.setBounds (430, 28, 92, 22);
    redoButton.setBounds (528, 28, 86, 22);
    style.setBounds (626, 33, 230, 20);
    meter.setBounds (866, 14, 206, 68);
    display.setBounds (28, 111, 690, 328);
    curve.setBounds (732, 111, 340, 328);
    detect.setBounds (330, 465, 112, 20);
    scSource.setBounds (556, 465, 140, 20);
    todo.setBounds (832, 462, 228, 26);
    int x = 34;
    for (auto* k : { &thr, &ratio, &attack, &release, &knee, &look, &mix, &out, &schpf })
    {
        k->setBounds (x, 494, 112, 158);
        x += 115;
    }
}

void CompPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bgCentre, b.getCentreX(), b.getHeight() * 0.3f, bgEdge, 0.0f, b.getBottom(), true));
    g.fillAll();
    g.setColour (grid.withAlpha (0.5f));
    for (float x = 0.0f; x < b.getWidth(); x += 24.0f) g.fillRect (x, 0.0f, 1.0f, b.getHeight());
    for (float y = 0.0f; y < b.getHeight(); y += 24.0f) g.fillRect (0.0f, y, b.getWidth(), 1.0f);

    // Header: logo (soft grey, LEO 2026-12-17), name, subtitle.
    if (brandLogo.isValid())
    {
        const float h = 56.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.setOpacity (0.62f);
        g.drawImage (brandLogo, juce::Rectangle<float> (28.0f, 18.0f, w, h), juce::RectanglePlacement::centred);
        g.setOpacity (1.0f);
    }
    g.setColour (panelEdge);
    g.fillRect (204.0f, 24.0f, 1.0f, 52.0f);
    g.setFont (font (30.0f, 0.24f));
    g.setColour (text);
    g.drawText ("COMP", juce::Rectangle<float> (222.0f, 22.0f, 220.0f, 38.0f), juce::Justification::centredLeft, false);
    g.setFont (font (11.0f, 0.42f));
    g.setColour (cyan);
    g.drawText (u8 ("COMPRESOR \xc2\xb7 APRENDE A ESCUCHAR"), juce::Rectangle<float> (224.0f, 66.0f, 420.0f, 14.0f), juce::Justification::centredLeft, false);
    g.setFont (font (9.0f, 0.3f));
    g.setColour (dimmer);
    g.drawText ("ESTILO", juce::Rectangle<float> (628.0f, 18.0f, 100.0f, 12.0f), juce::Justification::centredLeft, false);
    g.setColour (panelEdge);
    g.fillRect (28.0f, 95.0f, 420.0f, 1.0f);
    {
        juce::Path deco;
        deco.startNewSubPath (448.0f, 95.0f); deco.lineTo (460.0f, 88.0f); deco.lineTo (750.0f, 88.0f); deco.lineTo (762.0f, 95.0f); deco.lineTo (1072.0f, 95.0f);
        g.strokePath (deco, juce::PathStrokeType (1.0f));
    }

    // Controls panel.
    hudPanel (g, juce::Rectangle<float> (28.0f, 455.0f, 1044.0f, 193.0f), "CONTROLES", cyan);
    g.setFont (font (9.0f, 0.3f));
    g.setColour (dimmer);
    g.drawText (u8 ("DETECCIÓN"), juce::Rectangle<float> (250.0f, 465.0f, 80.0f, 20.0f), juce::Justification::centredLeft, false);
    g.drawText ("SIDECHAIN", juce::Rectangle<float> (472.0f, 465.0f, 84.0f, 20.0f), juce::Justification::centredLeft, false);

    // Teaching bar.
    const int lis = (int) proc.apvts.getRawParameterValue ("listen")->load();
    const auto key = barKey();
    const bool listening = lis != 0 && key == listenKey (lis);
    auto bar = barArea.toFloat();
    juce::Path bp;
    bp.startNewSubPath (bar.getX(), bar.getY());
    bp.lineTo (bar.getRight() - 12.0f, bar.getY());
    bp.lineTo (bar.getRight(), bar.getY() + 12.0f);
    bp.lineTo (bar.getRight(), bar.getBottom());
    bp.lineTo (bar.getX() + 12.0f, bar.getBottom());
    bp.lineTo (bar.getX(), bar.getBottom() - 12.0f);
    bp.closeSubPath();
    const C accentBar = listening ? orange : cyan;
    g.setColour (listening ? C (0xe61f1406) : C (0xe6081a2a));
    g.fillPath (bp);
    g.setColour (accentBar.withAlpha (0.8f));
    g.strokePath (bp, juce::PathStrokeType (1.0f));
    auto inner = bar.reduced (18.0f, 6.0f);
    juce::String name, line1, line2;
    const int curStyle = (int) proc.apvts.getRawParameterValue ("style")->load();
    const auto* lockWhy = lcomp::isLocked (curStyle, key.toRawUTF8()) ? lcomp::lockReason (curStyle, key) : nullptr;
    if (lockWhy != nullptr)
    {
        auto* t = lcomp::findTeach (key);
        const bool vin = curStyle == lcomp::Vintage;
        name = u8 (t != nullptr ? t->name : "") + (vin ? u8 ("\nFIJO EN VINTAGE") : u8 ("\nFIJO EN \xc3\x93PTICO"));
        line1 = u8 (lockWhy);
        line2 = vin ? u8 ("En VINTAGE mandas THRESHOLD, RATIO, ATTACK, RELEASE, MIX y OUTPUT. Tu ajuste se guarda y vuelve al cambiar a LIMPIO o PUMP.")
                    : u8 ("En \xc3\x93PTICO solo mandas THRESHOLD (cu\xc3\xa1nto comprime), OUTPUT y MIX. Tu ajuste se guarda y vuelve al cambiar a LIMPIO, VINTAGE o PUMP.");
    }
    else if (auto* t = lcomp::findTeach (key))
    {
        name = u8 (t->name);
        line1 = listening ? u8 (t->listen) : u8 (t->what);
        if (! listening && juce::String (t->listen).isNotEmpty() && key != "todo")
            line2 = u8 ("Toca sus audífonos para escuchar solo lo que hace.");
        if (listening && key != "todo") line2 = u8 (t->what);
        if (listening && key != "out") line2 = u8 ("Volumen igualado solo (auto-gain de estos aud\xc3\xad" "fonos). ") + line2;
    }
    else
    {
        name = "APRENDE";
        line1 = u8 ("Pasa el mouse por encima de cualquier control y aquí te digo qué hace.");
        line2 = u8 ("Toca los audífonos de una perilla para escuchar SOLO lo que esa perilla le hace al sonido.");
    }
    auto left = inner.removeFromLeft (150.0f);
    if (listening) headphones (g, { left.getX() + 8.0f, left.getCentreY() - 2.0f }, 15.0f, orange);
    g.setFont (font (12.5f, 0.3f, true));
    g.setColour (accentBar);
    g.drawFittedText (name, left.withTrimmedLeft (listening ? 22.0f : 0.0f).toNearestInt(), juce::Justification::centredLeft, 2);
    juce::AttributedString as;
    as.append (line1 + (line2.isNotEmpty() ? "\n" : ""), font (12.5f), listening ? C (0xfff2e6d0) : text);
    if (line2.isNotEmpty()) as.append (line2, font (11.5f), listening ? C (0xffc9b48e) : dim);
    as.setJustification (juce::Justification::centredLeft);
    juce::TextLayout tl;
    tl.createLayout (as, inner.getWidth());
    tl.draw (g, inner.withSizeKeepingCentre (inner.getWidth(), juce::jmin (inner.getHeight() + 6.0f, tl.getHeight())));
}

juce::String CompPanel::barKey() const
{
    if (hoverKey.isNotEmpty()) return hoverKey;
    return listenKey ((int) proc.apvts.getRawParameterValue ("listen")->load());
}

void CompPanel::mouseMove (const juce::MouseEvent& e)
{
    juce::String k;
    for (auto* c = e.eventComponent; c != nullptr && c != this; c = c->getParentComponent())
        if (c->getProperties().contains ("help")) { k = c->getProperties()["help"].toString(); break; }
    if (k != hoverKey) { hoverKey = k; repaint (barArea); }
}

void CompPanel::mouseExit (const juce::MouseEvent&)
{
    if (hoverKey.isNotEmpty()) { hoverKey.clear(); repaint (barArea); }
}

bool CompPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        refreshNow();
        return true;
    }
    return false;
}

void CompPanel::refreshNow()
{
    display.update();
    curve.update();
    if (meter.update()) meter.repaint();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    const int st = (int) proc.apvts.getRawParameterValue ("style")->load();
    if (st != lastStyle) { lastStyle = st; applyStyleLocks (st); }
    int lis = (int) proc.apvts.getRawParameterValue ("listen")->load();
    if (lcomp::isListenLocked (st, lis))
        if (auto* prm = proc.apvts.getParameter ("listen"))
        {
            // Its audífonos make no sense in ÓPTICO: back to the normal sound (joins the style change in undo).
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (0.0f));
            prm->endChangeGesture();
            lis = 0;
        }
    if (lis != lastListen) { lastListen = lis; repaint (barArea); }
}

void CompPanel::applyStyleLocks (int st)
{
    const bool o = st == lcomp::Optico, v = st == lcomp::Vintage;
    ratio.setLocked (o, juce::String ((int) lcomp::optico::ratio) + ":1");
    attack.setLocked (o, juce::String ((int) lcomp::optico::attackMs) + " ms");
    release.setLocked (o, u8 ("C\xc3\x89LULA"));
    knee.setLocked (o || v, juce::String ((int) (o ? lcomp::optico::kneeDb : lcomp::vintage::kneeDb)) + " dB");
    look.setLocked (o || v, "0 ms");
    schpf.setLocked (o || v, "OFF");
    detect.setLocked (o || v, o ? 1 : 0);
    scSource.setLocked (o || v, 0);
    repaint (barArea);
}

//==============================================================================
CompEditor::CompEditor (CompProcessor& p)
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

CompEditor::~CompEditor() { setLookAndFeel (nullptr); }

void CompEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
