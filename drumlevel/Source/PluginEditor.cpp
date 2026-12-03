#include "PluginEditor.h"
#include "BinaryData.h"

namespace
{
    juce::Font bold (float h, float kern = 0.0f)
    {
        return juce::Font (juce::FontOptions (h, juce::Font::bold)).withExtraKerningFactor (kern);
    }
    juce::Font plain (float h) { return juce::Font (juce::FontOptions (h)); }

    /** 0..1 position of a peak level on the meters' 60 dB scale. */
    float peakHeight (float lin)
    {
        if (lin <= 1.0e-6f) return 0.0f;
        return juce::jlimit (0.0f, 1.08f, (juce::Decibels::gainToDecibels (lin) + 60.0f) / 60.0f);
    }
}

//==============================================================================
ShellLook::ShellLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, dl::panel);
    setColour (juce::TooltipWindow::textColourId, dl::text);
    setColour (juce::TooltipWindow::outlineColourId, dl::red);
    setColour (juce::TextButton::textColourOffId, dl::text);
    setColour (juce::TextButton::textColourOnId, dl::text);
    setColour (juce::Slider::textBoxTextColourId, dl::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::black.withAlpha (0.35f));
}

void ShellLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                  float start, float end, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float size = juce::jmin (r.getWidth(), r.getHeight());
    r = r.withSizeKeepingCentre (size, size);
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);
    const float angle = start + pos * (end - start);
    const auto c = r.getCentre();

    // Track and value arc.
    juce::Path track, value;
    track.addCentredArc (c.x, c.y, size * 0.5f, size * 0.5f, 0.0f, start, end, true);
    value.addCentredArc (c.x, c.y, size * 0.5f, size * 0.5f, 0.0f, start, angle, true);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.strokePath (track, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (accent);
    g.strokePath (value, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Chrome cap, like a drum lug.
    auto knob = r.reduced (size * 0.14f);
    juce::ColourGradient grad (dl::chrome.brighter (0.4f), knob.getX(), knob.getY(),
                               dl::chrome.darker (1.4f), knob.getRight(), knob.getBottom(), false);
    g.setGradientFill (grad);
    g.fillEllipse (knob);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawEllipse (knob, 1.2f);
    auto inner = knob.reduced (knob.getWidth() * 0.16f);
    g.setColour (dl::panel);
    g.fillEllipse (inner);

    juce::Path tick;
    tick.addRoundedRectangle (-1.8f, -inner.getHeight() * 0.5f + 3.0f, 3.6f, inner.getHeight() * 0.32f, 1.5f);
    g.setColour (accent);
    g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void ShellLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto base = b.isEnabled() ? dl::panel.brighter (over ? 0.25f : 0.1f) : dl::panel;
    if (down) base = dl::redDark;
    g.setColour (base);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (b.isEnabled() ? dl::red.withAlpha (0.8f) : dl::textDim.withAlpha (0.3f));
    g.drawRoundedRectangle (r, 5.0f, 1.2f);
}

juce::Font ShellLook::getTextButtonFont (juce::TextButton&, int) { return bold (13.0f, 0.08f); }

void ShellLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? dl::orange.withAlpha (0.22f) : dl::panel.brighter (over ? 0.2f : 0.08f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (on ? dl::orange : dl::textDim.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, 1.3f);
    auto led = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.32f);
    g.setColour (on ? dl::orange : juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (led);
    g.setColour (on ? dl::orange : dl::text);
    g.setFont (bold (12.5f, 0.08f));
    g.drawText (b.getButtonText(), r, juce::Justification::centredLeft, false);
}

//==============================================================================
LabelledKnob::LabelledKnob (DrumLevelProcessor& p, const juce::String& paramId, const juce::String& t,
                            const juce::String& tooltip, juce::Colour a)
    : title (t), accent (a)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 96, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setTooltip (tooltip);
    slider.onDragStart = [&p] { p.undoManager.beginNewTransaction(); };
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramId, slider);
}

void LabelledKnob::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (20);
    slider.setBounds (r);
}

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (accent);
    g.setFont (bold (13.0f, 0.12f));
    g.drawText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
}

//==============================================================================
HitScreen::HitScreen (DrumLevelProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 (
        "Línea gris: la batería como entra. Rojo: como sale, con cada golpe al mismo nivel. "
        "Línea verde = NIVEL (adonde llegan los golpes). Línea naranja = UMBRAL (los golpes más suaves, "
        "como ghost notes, se dejan igual). Arrastra las líneas hacia arriba o abajo."));
}

juce::Rectangle<float> HitScreen::area() const
{
    return getLocalBounds().toFloat().reduced (12.0f, 0.0f).withTrimmedTop (26.0f).withTrimmedBottom (70.0f).withTrimmedRight (34.0f);
}

juce::Rectangle<float> HitScreen::gainLane() const
{
    const auto a = area();
    return { a.getX(), a.getBottom() + 14.0f, a.getWidth(), 44.0f };
}

float HitScreen::yOfDb (float db, bool top) const
{
    const auto a = area();
    const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    return top ? a.getCentreY() - frac * a.getHeight() * 0.5f : a.getCentreY() + frac * a.getHeight() * 0.5f;
}

float HitScreen::dbOfY (float y) const
{
    const auto a = area();
    const float frac = std::abs (y - a.getCentreY()) / (a.getHeight() * 0.5f);
    return juce::jlimit (-60.0f, 0.0f, frac * 60.0f - 60.0f);
}

juce::RangedAudioParameter* HitScreen::lineAt (float y) const
{
    juce::RangedAudioParameter* best = nullptr;
    float bestDist = 7.0f;
    for (auto id : { "nivel", "umbral" })
    {
        auto* prm = proc.apvts.getParameter (id);
        const float db = prm->convertFrom0to1 (prm->getValue());
        for (bool top : { true, false })
        {
            const float d = std::abs (y - yOfDb (db, top));
            if (d < bestDist) { bestDist = d; best = prm; }
        }
    }
    return best;
}

void HitScreen::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (lineAt (e.position.y) != nullptr ? juce::MouseCursor::UpDownResizeCursor
                                                     : juce::MouseCursor::NormalCursor);
}

void HitScreen::mouseDown (const juce::MouseEvent& e)
{
    dragging = lineAt (e.position.y);
    if (dragging != nullptr)
    {
        proc.undoManager.beginNewTransaction();
        dragging->beginChangeGesture();
    }
}

void HitScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == nullptr) return;
    dragging->setValueNotifyingHost (dragging->convertTo0to1 (dbOfY (e.position.y)));
    repaint();
}

void HitScreen::mouseUp (const juce::MouseEvent&)
{
    if (dragging != nullptr) dragging->endChangeGesture();
    dragging = nullptr;
}

bool HitScreen::update()
{
    const auto w = proc.getEngine().getDisplay().written.load (std::memory_order_acquire);
    if (w == shownWritten) return false;
    shownWritten = w;
    return true;
}

void HitScreen::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (full, 8.0f);
    g.setColour (dl::chrome.withAlpha (0.25f));
    g.drawRoundedRectangle (full.reduced (0.5f), 8.0f, 1.0f);

    const auto a = area();
    auto& d = proc.getEngine().getDisplay();
    const auto written = d.written.load (std::memory_order_acquire);
    const int entries = secondsShown * 1000;
    const int cols = (int) a.getWidth();
    const double perCol = (double) entries / cols;
    const std::int64_t first = written - entries;

    // dB grid.
    g.setFont (plain (10.0f));
    for (int db : { -48, -36, -24, -12, -6, 0 })
    {
        for (bool top : { true, false })
        {
            const float y = yOfDb ((float) db, top);
            g.setColour (dl::chrome.withAlpha (0.07f));
            g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
            if (top)
            {
                g.setColour (dl::textDim);
                g.drawText (juce::String (db), juce::Rectangle<float> (a.getRight() + 4.0f, y - 6.0f, 30.0f, 12.0f),
                            juce::Justification::centredLeft, false);
            }
        }
    }
    g.setColour (dl::chrome.withAlpha (0.15f));
    g.drawHorizontalLine ((int) a.getCentreY(), a.getX(), a.getRight());

    // Waveforms.
    juce::RectangleList<float> outBars;
    juce::Path inTop, inBottom;
    bool inStarted = false;
    struct Mark { float x; std::uint8_t kind; float gainDb; };
    std::vector<Mark> marks;
    juce::Path gainLine;
    bool gainStarted = false;
    for (int c = 0; c < cols; ++c)
    {
        const auto from = first + (std::int64_t) (c * perCol);
        const auto to   = first + (std::int64_t) ((c + 1) * perCol);
        float inPk = 0.0f, outPk = 0.0f, gDb = 0.0f;
        std::uint8_t hit = 0;
        bool any = false;
        for (auto n = from; n < to; ++n)
        {
            if (n < 0 || n >= written || n < written - DrumLevelEngine::displaySize + 64) continue;
            const int i = (int) (n & (DrumLevelEngine::displaySize - 1));
            inPk = juce::jmax (inPk, d.inPeak[i].load (std::memory_order_relaxed));
            outPk = juce::jmax (outPk, d.outPeak[i].load (std::memory_order_relaxed));
            gDb = d.gainDb[i].load (std::memory_order_relaxed);
            if (auto h = d.hit[i].load (std::memory_order_relaxed)) hit = h;
            any = true;
        }
        if (! any) continue;
        const float x = a.getX() + (float) c;
        auto bar = [&] (float lin)
        {
            const float db = juce::Decibels::gainToDecibels (lin, -100.0f);
            const float t = yOfDb (db, true), b = yOfDb (db, false);
            return juce::Rectangle<float> (x, t, 1.0f, juce::jmax (1.0f, b - t));
        };
        if (outPk > 1.0e-5f) outBars.add (bar (outPk));
        {
            const auto b = bar (inPk > 1.0e-5f ? inPk : 1.0e-5f);
            if (! inStarted) { inTop.startNewSubPath (x, b.getY()); inBottom.startNewSubPath (x, b.getBottom()); inStarted = true; }
            else { inTop.lineTo (x, b.getY()); inBottom.lineTo (x, b.getBottom()); }
        }
        if (hit != 0) marks.push_back ({ x, hit, gDb });

        // Volume curve in its own lane under the screen: up = louder, down = softer (±12 dB).
        const auto lane = gainLane();
        const float gy = lane.getCentreY() - juce::jlimit (-12.0f, 12.0f, gDb) / 12.0f * lane.getHeight() * 0.5f;
        if (! gainStarted) { gainLine.startNewSubPath (x, gy); gainStarted = true; }
        else gainLine.lineTo (x, gy);
    }
    g.setColour (dl::red.withAlpha (0.75f));
    g.fillRectList (outBars);
    g.setColour (dl::chrome.withAlpha (0.6f));
    g.strokePath (inTop, juce::PathStrokeType (1.0f));
    g.strokePath (inBottom, juce::PathStrokeType (1.0f));

    // Volume lane.
    {
        const auto lane = gainLane();
        g.setColour (juce::Colours::white.withAlpha (0.04f));
        g.fillRect (lane);
        g.setColour (dl::chrome.withAlpha (0.18f));
        g.drawHorizontalLine ((int) lane.getCentreY(), lane.getX(), lane.getRight());
        g.setFont (plain (9.5f));
        g.setColour (dl::textDim);
        g.drawText ("+12", juce::Rectangle<float> (lane.getRight() + 4.0f, lane.getY() - 5.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("0", juce::Rectangle<float> (lane.getRight() + 4.0f, lane.getCentreY() - 5.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("-12", juce::Rectangle<float> (lane.getRight() + 4.0f, lane.getBottom() - 5.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
        g.setFont (bold (10.0f, 0.12f));
        g.drawText ("VOLUMEN QUE RECIBE CADA GOLPE", juce::Rectangle<float> (lane.getX(), lane.getY() - 13.0f, 300.0f, 12.0f),
                    juce::Justification::centredLeft, false);
        if (gainStarted)
        {
            g.setColour (dl::text.withAlpha (0.85f));
            g.strokePath (gainLine, juce::PathStrokeType (1.5f));
        }
    }

    // Lines.
    auto line = [&] (const char* id, juce::Colour col, const juce::String& label, bool dashed)
    {
        auto* prm = proc.apvts.getParameter (id);
        const float db = prm->convertFrom0to1 (prm->getValue());
        for (bool top : { true, false })
        {
            const float y = yOfDb (db, top);
            g.setColour (col);
            if (dashed)
            {
                const float dashes[] = { 6.0f, 5.0f };
                g.drawDashedLine ({ a.getX(), y, a.getRight(), y }, dashes, 2, 1.5f);
            }
            else g.fillRect (a.getX(), y - 0.75f, a.getWidth(), 1.5f);
        }
        g.setFont (bold (11.0f, 0.1f));
        const float y = yOfDb (db, true);
        g.drawText (label + " " + juce::String (db, 1) + " dB",
                    juce::Rectangle<float> (a.getX() + 6.0f, y - 16.0f, 200.0f, 14.0f), juce::Justification::centredLeft, false);
    };
    line ("umbral", dl::orange, "UMBRAL", true);
    line ("nivel", dl::green, "NIVEL", false);

    // A mark on every hit: red triangle + the volume it got; grey = left alone.
    g.setFont (bold (10.0f));
    float lastTextX = -1000.0f;
    for (auto& m : marks)
    {
        const bool leveled = m.kind == (std::uint8_t) DrumLevelEngine::HitKind::leveled;
        juce::Path tri;
        const float ty = full.getY() + 6.0f;
        tri.addTriangle (m.x - 5.0f, ty, m.x + 5.0f, ty, m.x, ty + 8.0f);
        g.setColour (leveled ? dl::red : dl::textDim);
        g.fillPath (tri);
        if (leveled && m.x - lastTextX > 34.0f)
        {
            g.setColour (dl::text);
            g.drawText ((m.gainDb >= 0 ? "+" : "") + juce::String (m.gainDb, 1),
                        juce::Rectangle<float> (m.x + 5.0f, ty - 2.0f, 40.0f, 12.0f), juce::Justification::centredLeft, false);
            lastTextX = m.x;
        }
    }

    if (written == 0)
    {
        g.setColour (dl::textDim);
        g.setFont (bold (16.0f, 0.1f));
        g.drawText (juce::String::fromUTF8 ("DALE PLAY: CADA GOLPE QUEDA AL MISMO NIVEL"), a, juce::Justification::centred, false);
    }
}

//==============================================================================
OutputMeter::OutputMeter (DrumLevelProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Salida del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                        "La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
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
    const juce::Colour hot { 0xffff3b30 };
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX(), r.getY() + c * (barH + 4.0f), r.getWidth(), barH);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.fillRoundedRectangle (bar, 2.0f);
        const float x = r.getX() + r.getWidth() * juce::jmax (0.0f, shown[c]);
        auto lit = bar.withRight (x);
        auto seg = [&] (float from, float to, juce::Colour col)
        {
            auto part = lit.withLeft (juce::jmax (lit.getX(), from)).withRight (juce::jmin (lit.getRight(), to));
            if (part.getWidth() > 0.0f) { g.setColour (col); g.fillRect (part); }
        };
        seg (bar.getX(), yellowAt, dl::green);
        seg (yellowAt, redAt, juce::Colour (0xffffd23f));
        seg (redAt, bar.getRight(), hot);
        const float hx = r.getX() + r.getWidth() * hold[c];
        if (hold[c] > 0.01f)
        {
            g.setColour (hx >= redAt ? hot : dl::text.withAlpha (0.85f));
            g.fillRect (juce::jmin (hx, bar.getRight() - 2.0f), bar.getY(), 2.0f, bar.getHeight());
        }
        g.setFont (plain (9.0f));
        g.setColour (dl::textDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (plain (8.5f));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (dl::textDim.withAlpha (0.8f));
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY() + 2.0f, 28.0f, 10.0f), juce::Justification::centred, false);
    }

    g.setColour (shownClip ? hot : juce::Colours::black.withAlpha (0.7f));
    g.fillRoundedRectangle (clip, 4.0f);
    g.setColour (shownClip ? juce::Colours::white : dl::textDim);
    g.setFont (bold (10.0f, 0.1f));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
DrumLevelPanel::DrumLevelPanel (DrumLevelProcessor& p)
    : proc (p), screen (p), meter (p),
      level (p, "nivel", "NIVEL", juce::String::fromUTF8 ("Adónde llega cada golpe (pico). Todos los golpes quedan aquí."), dl::green),
      threshold (p, "umbral", "UMBRAL", juce::String::fromUTF8 ("Golpes más suaves que esto (ghost notes, sangrado) se dejan igual."), dl::orange),
      amount (p, "cuanto", juce::String::fromUTF8 ("CUÁNTO"), juce::String::fromUTF8 ("100 %: todos los golpes exactamente iguales. Menos: se emparejan solo un poco y queda algo de la dinámica."), dl::red),
      range (p, "rango", "RANGO", juce::String::fromUTF8 ("Lo máximo que se le sube o se le baja a un golpe."), dl::chrome)
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    undoButton.setTooltip (juce::String::fromUTF8 ("Deshace el último cambio. Cmd+Z"));
    redoButton.setTooltip (juce::String::fromUTF8 ("Rehace lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undoManager.undo(); timerCallback(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); timerCallback(); };

    compare.setTooltip (juce::String::fromUTF8 ("Escucha la batería sin nivelar (mismo retardo) para comparar."));
    compare.onClick = [this] { proc.undoManager.beginNewTransaction(); };
    compareAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "comparar", compare);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &meter, &undoButton, &redoButton, &compare, &level, &threshold, &amount, &range })
        addAndMakeVisible (c);

    setWantsKeyboardFocus (true);
    setSize (DrumLevelEditor::baseWidth, DrumLevelEditor::baseHeight);
    timerCallback();
    startTimerHz (30);
}

void DrumLevelPanel::resized()
{
    undoButton.setBounds (410, 22, 104, 30);
    redoButton.setBounds (522, 22, 104, 30);
    meter.setBounds (680, 12, 300, 46);
    screen.setBounds (20, 74, 960, 340);
    level.setBounds (40, 448, 120, 122);
    threshold.setBounds (190, 448, 120, 122);
    amount.setBounds (340, 448, 120, 122);
    range.setBounds (490, 448, 120, 122);
    compare.setBounds (700, 500, 260, 40);
}

void DrumLevelPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    juce::ColourGradient bgGrad (dl::panel, 0.0f, 0.0f, dl::bg, 0.0f, r.getHeight(), false);
    g.setGradientFill (bgGrad);
    g.fillAll();

    // Red sparkle strip, like a drum wrap, under the header.
    auto strip = juce::Rectangle<float> (0.0f, 64.0f, r.getWidth(), 3.0f);
    g.setGradientFill (juce::ColourGradient (dl::redDark, 0.0f, 0.0f, dl::red, r.getWidth() * 0.5f, 0.0f, false));
    g.fillRect (strip);

    // Logo (small, top left) + name.
    if (brandLogo.isValid())
        g.drawImageWithin (brandLogo, 20, 14, 84, 38, juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);
    g.setColour (dl::text);
    g.setFont (bold (24.0f, 0.18f));
    g.drawText ("DRUM LEVEL", juce::Rectangle<float> (114.0f, 12.0f, 260.0f, 30.0f), juce::Justification::centredLeft, false);
    g.setColour (dl::textDim);
    g.setFont (plain (11.0f));
    g.drawText (juce::String::fromUTF8 ("solo volumen, golpe por golpe"), juce::Rectangle<float> (115.0f, 40.0f, 260.0f, 16.0f),
                juce::Justification::centredLeft, false);

    // Readout of the last hit.
    g.setColour (dl::text);
    g.setFont (plain (13.0f));
    g.drawText (readout, juce::Rectangle<float> (24.0f, 418.0f, 950.0f, 22.0f), juce::Justification::centredLeft, false);

    // Section line for the knobs.
    g.setColour (dl::chrome.withAlpha (0.1f));
    g.fillRect (20.0f, 442.0f, 960.0f, 1.0f);
}

bool DrumLevelPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        timerCallback();
        return true;
    }
    return false;
}

void DrumLevelPanel::timerCallback()
{
    if (screen.update()) screen.repaint();
    if (meter.update()) meter.repaint();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());

    auto& e = proc.getEngine();
    juce::String t;
    const int leveled = e.hitsLeveled.load(), ignored = e.hitsIgnored.load();
    if (leveled + ignored == 0)
        t = juce::String::fromUTF8 ("Esperando golpes…");
    else
    {
        const float g = e.lastGainDb.load();
        t << juce::String::fromUTF8 ("Último golpe: ") << juce::String (e.lastHitDb.load(), 1) << " dB"
          << juce::String::fromUTF8 ("   →   volumen ") << (g >= 0 ? "+" : "") << juce::String (g, 1) << " dB"
          << "      Nivelados: " << leveled << "   Dejados igual: " << ignored;
    }
    if (proc.apvts.getRawParameterValue ("comparar")->load() > 0.5f)
        t << juce::String::fromUTF8 ("      (escuchando el ORIGINAL)");
    if (t != readout) { readout = t; repaint (20, 414, 960, 28); }
}

//==============================================================================
DrumLevelEditor::DrumLevelEditor (DrumLevelProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    panel.setLookAndFeel (&look);
    addAndMakeVisible (panel);

    // Resizable by dragging the corner (50-200 %). The interface is scaled with a transform,
    // so the layout never changes and there is no extra CPU cost while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

DrumLevelEditor::~DrumLevelEditor()
{
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void DrumLevelEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
