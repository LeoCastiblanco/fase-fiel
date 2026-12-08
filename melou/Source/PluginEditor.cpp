#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Look;
static juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

/** Short, readable value for a knob: choice names, units, no long decimals, 0..1 amounts as %. */
static juce::String formatValue (const juce::RangedAudioParameter* p, double v)
{
    if (p == nullptr) return juce::String (v, 2);
    if (dynamic_cast<const juce::AudioParameterChoice*> (p) != nullptr)
        return p->getText (p->convertTo0to1 ((float) v), 32);
    const auto r = p->getNormalisableRange();
    const auto label = p->getLabel();
    if (label.isEmpty() && r.start >= -1.0f && r.end <= 1.0f)
        return juce::String (juce::roundToInt (v * 100.0)) + " %";
    if (label == "Hz" && v >= 1000.0) return juce::String (v / 1000.0, v >= 10000.0 ? 1 : 2) + " kHz";
    if (label == "s" && v < 1.0)      return juce::String (juce::roundToInt (v * 1000.0)) + " ms";
    const double span = r.end - r.start;
    const int decimals = span >= 30.0 && label != "s" ? 0 : (std::abs (v) < 10.0 ? 2 : 1);
    auto t = juce::String (v, decimals);
    if (decimals > 0 && t.containsChar ('.')) t = t.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return label.isEmpty() ? t : t + " " + label;
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& l, const juce::String& tip)
    : label (l)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    slider.setMouseDragSensitivity (180);
    auto* param = s.getParameter (id);
    jassert (param != nullptr);
    if (param != nullptr)
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    addAndMakeVisible (slider);
    att = std::make_unique<SliderAttachment> (s, id, slider);
    slider.textFromValueFunction = [param] (double v) { return formatValue (param, v); };
    slider.setTooltip (tip.isNotEmpty() ? tip : (param != nullptr ? param->getName (64) : l) + u8 (". Doble clic: valor inicial."));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (13);
    const int sz = juce::jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (sz, sz));
}

void Knob::paint (juce::Graphics& g)
{
    g.setFont (wide (8.6f, 0.08f, true));
    g.setColour (ink);
    g.drawText (upper (label), getLocalBounds().removeFromBottom (12).expanded (6, 0), juce::Justification::centred, false);
}

//==============================================================================
LedButton::LedButton (const juce::String& t) : juce::Button (t) {}

void LedButton::bindToggle (juce::AudioProcessorValueTreeState& s, const juce::String& id)
{
    setClickingTogglesState (true);
    att = std::make_unique<ButtonAttachment> (s, id, *this);
    if (auto* p = s.getParameter (id)) setTooltip (p->getName (64));
}

void LedButton::bindChoice (juce::AudioProcessorValueTreeState& s, const juce::String& id, int index)
{
    param = s.getParameter (id);
    choiceIndex = index;
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (param)) setTooltip (c->getName (64) + ": " + c->choices[index]);
}

bool LedButton::refresh()
{
    bool on = lit;
    if (param != nullptr && choiceIndex >= 0) on = juce::roundToInt (param->convertFrom0to1 (param->getValue())) == choiceIndex;
    else if (att != nullptr) on = getToggleState();
    if (on == lit) return false;
    lit = on;
    repaint();
    return true;
}

void LedButton::clicked()
{
    if (param != nullptr && choiceIndex >= 0)
    {
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 ((float) choiceIndex));
        param->endChangeGesture();
        refresh();
    }
    else if (att != nullptr) refresh();
}

void LedButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat();
    if (showLed)
    {
        auto led = r.removeFromTop (11.0f).withSizeKeepingCentre (7.0f, 7.0f);
        if (lit)
        {
            g.setColour (ledOn.withAlpha (0.35f));
            g.fillEllipse (led.expanded (3.0f));
        }
        g.setColour (juce::Colours::black);
        g.fillEllipse (led.expanded (1.0f));
        g.setColour (lit ? ledOn : ledOff);
        g.fillEllipse (led);
        r.removeFromTop (2.0f);
    }
    auto cap = r.reduced (0.5f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setGradientFill (juce::ColourGradient (down ? capLow : capTop, 0.0f, cap.getY(), capLow, 0.0f, cap.getBottom(), false));
    g.fillRoundedRectangle (cap.reduced (1.2f), 2.5f);
    g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.14f : 0.07f));
    g.fillRect (cap.reduced (2.5f).withHeight (1.0f));
    g.setColour (ink);
    g.setFont (wide (getButtonText().length() > 3 ? 9.4f : 11.0f, 0.06f, true));
    g.drawText (getButtonText(), cap.translated (0.0f, down ? 1.0f : 0.0f), juce::Justification::centred, false);
}

//==============================================================================
FigureButton::FigureButton (juce::AudioProcessorValueTreeState& s, Figure f) : juce::Button ({}), param (s.getParameter ("arpRate")), figure (f)
{
    static const char* tips[] = { "Blanca (1/2)", "Negra (1/4)", "Corchea (1/8)", "Semicorchea (1/16)",
                                  "Tresillo: convierte la figura elegida en tresillo (3 en el espacio de 2)" };
    setTooltip (juce::String::fromUTF8 (tips[(int) f]) + juce::String::fromUTF8 (". Se puede automatizar en Ableton (Velocidad arpegio)."));
}

static int rateIndex (juce::RangedAudioParameter* p) { return p != nullptr ? juce::roundToInt (p->convertFrom0to1 (p->getValue())) : 6; }

bool FigureButton::refresh()
{
    const int r = rateIndex (param);
    const bool on = figure == triplet ? (r < 8 && (r & 1) != 0) : (r < 8 && r / 2 == (int) figure);
    if (on == lit) return false;
    lit = on;
    repaint();
    return true;
}

void FigureButton::clicked()
{
    if (param == nullptr) return;
    const int r = rateIndex (param);
    int next;
    if (figure == triplet) next = r >= 8 ? 7 : (r ^ 1);
    else next = (int) figure * 2 + ((r < 8 && (r & 1) != 0) ? 1 : 0);
    param->beginChangeGesture();
    param->setValueNotifyingHost (param->convertTo0to1 ((float) next));
    param->endChangeGesture();
    refresh();
}

void FigureButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat();
    auto led = r.removeFromTop (11.0f).withSizeKeepingCentre (7.0f, 7.0f);
    if (lit) { g.setColour (ledOn.withAlpha (0.35f)); g.fillEllipse (led.expanded (3.0f)); }
    g.setColour (juce::Colours::black);
    g.fillEllipse (led.expanded (1.0f));
    g.setColour (lit ? ledOn : ledOff);
    g.fillEllipse (led);
    r.removeFromTop (2.0f);
    auto cap = r.reduced (0.5f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (cap, 3.0f);
    g.setGradientFill (juce::ColourGradient (down ? capLow : capTop, 0.0f, cap.getY(), capLow, 0.0f, cap.getBottom(), false));
    g.fillRoundedRectangle (cap.reduced (1.2f), 2.5f);
    g.setColour (juce::Colours::white.withAlpha (highlighted ? 0.14f : 0.07f));
    g.fillRect (cap.reduced (2.5f).withHeight (1.0f));

    g.setColour (ink);
    const auto c = cap.getCentre().translated (0.0f, down ? 1.0f : 0.0f);
    if (figure == triplet)
    {
        // A "3" under a small bracket, like in a score.
        juce::Path br;
        br.startNewSubPath (c.x - 8.0f, c.y - 2.0f);
        br.lineTo (c.x - 8.0f, c.y - 6.0f);
        br.lineTo (c.x + 8.0f, c.y - 6.0f);
        br.lineTo (c.x + 8.0f, c.y - 2.0f);
        g.strokePath (br, juce::PathStrokeType (1.2f));
        g.setFont (font (11.0f, true));
        g.drawText ("3", juce::Rectangle<float> (c.x - 6.0f, c.y - 6.0f, 12.0f, 13.0f), juce::Justification::centred, false);
        return;
    }
    // Note head (tilted oval), stem and flags.
    const float hw = 5.6f, hh = 4.0f;
    const auto head = juce::Point<float> (c.x - 2.5f, c.y + 4.0f);
    juce::Path oval;
    oval.addEllipse (-hw * 0.5f, -hh * 0.5f, hw, hh);
    const auto tr = juce::AffineTransform::rotation (-0.45f).translated (head.x, head.y);
    if (figure == half) g.strokePath (oval, juce::PathStrokeType (1.3f), tr);
    else g.fillPath (oval, tr);
    const float sx = head.x + hw * 0.45f, sy0 = head.y - 0.5f, sy1 = head.y - 12.5f;
    g.drawLine (sx, sy0, sx, sy1, 1.2f);
    for (int f = 0; f < (figure == eighth ? 1 : figure == sixteenth ? 2 : 0); ++f)
    {
        juce::Path flag;
        const float y = sy1 + f * 3.4f;
        flag.startNewSubPath (sx, y);
        flag.cubicTo (sx + 1.5f, y + 2.5f, sx + 5.5f, y + 3.0f, sx + 4.0f, y + 7.0f);
        g.strokePath (flag, juce::PathStrokeType (1.3f));
    }
}

//==============================================================================
CycleButton::CycleButton (juce::AudioProcessorValueTreeState& s, const juce::String& id) : param (s.getParameter (id))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    if (param != nullptr) setTooltip (param->getName (64) + u8 (". Clic para cambiar."));
}

bool CycleButton::refresh()
{
    const int v = param != nullptr ? juce::roundToInt (param->convertFrom0to1 (param->getValue())) : 0;
    if (v == shown) return false;
    shown = v;
    repaint();
    return true;
}

void CycleButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colour (0xff1a1a1e));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
    g.setColour (waveText);
    g.setFont (wide (8.8f, 0.05f, true));
    if (param != nullptr) g.drawText (param->getCurrentValueAsText(), r, juce::Justification::centred, false);
}

void CycleButton::mouseDown (const juce::MouseEvent& e)
{
    auto* c = dynamic_cast<juce::AudioParameterChoice*> (param);
    if (c == nullptr) return;
    const int n = c->choices.size();
    const int next = ((c->getIndex() + (e.mods.isRightButtonDown() || e.mods.isShiftDown() ? n - 1 : 1)) % n);
    c->beginChangeGesture();
    c->setValueNotifyingHost (c->convertTo0to1 ((float) next));
    c->endChangeGesture();
    refresh();
}

//==============================================================================
void LcdDisplay::paint (juce::Graphics& g)
{
    drawLcd (g, getLocalBounds().toFloat(), lines, textHeight, centred);
}

//==============================================================================
Keyboard::Keyboard (MelouProcessor& p) : proc (p) {}

static bool isBlack (int note) { const int pc = note % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

juce::Rectangle<float> Keyboard::keyRect (int note, bool& black) const
{
    static const int whiteIndex[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    const float ww = (float) getWidth() / (float) numWhite;
    const int rel = note - lowNote;
    const int w = (rel / 12) * 7 + whiteIndex[rel % 12];
    black = isBlack (note);
    if (! black) return { w * ww, 0.0f, ww - 1.0f, (float) getHeight() };
    const float bw = ww * 0.6f;
    return { (w + 1) * ww - bw * 0.5f - 0.5f, 0.0f, bw, getHeight() * 0.62f };
}

int Keyboard::noteAt (juce::Point<float> pt) const
{
    bool black = false;
    for (int n = lowNote; n < lowNote + 61; ++n)
        if (isBlack (n) && keyRect (n, black).contains (pt)) return n;
    for (int n = lowNote; n < lowNote + 61; ++n)
        if (! isBlack (n) && keyRect (n, black).contains (pt)) return n;
    return -1;
}

bool Keyboard::refresh()
{
    std::array<juce::uint8, 128> now {};
    const int root = proc.getArpRoot();
    const bool arp = proc.apvts.getRawParameterValue ("arpOn")->load() > 0.5f;
    if (arp && ! proc.chordActive() && root >= 0)
    {
        const auto c = proc.arpNotesFor (root);
        for (int i = 0; i < c.count; ++i) now[(size_t) c.notes[(size_t) i]] = 2;
    }
    for (int n = 0; n < 128; ++n) if (proc.isNoteOn (n)) now[(size_t) n] = 1;
    if (now == shown) return false;
    shown = now;
    repaint();
    return true;
}

void Keyboard::paint (juce::Graphics& g)
{
    bool black = false;
    for (int n = lowNote; n < lowNote + 61; ++n)
    {
        if (isBlack (n)) continue;
        auto r = keyRect (n, black);
        const auto st = shown[(size_t) n];
        const auto top = st == 1 ? keyRoot.brighter (0.3f) : st == 2 ? keyArp.brighter (0.5f) : juce::Colour (0xfff4f2f6);
        const auto low = st == 1 ? keyRoot : st == 2 ? keyArp : juce::Colour (0xffdcd8e2);
        g.setGradientFill (juce::ColourGradient (top, 0.0f, 0.0f, low, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 2.0f);
        g.setColour (juce::Colour (0xffb5b0bc));
        g.fillRect (r.removeFromBottom (4.0f));
        if (n % 12 == 0)
        {
            g.setColour (juce::Colour (0xff9a94a3));
            g.setFont (font (8.0f, true));
            g.drawText ("C" + juce::String (n / 12 - 1), keyRect (n, black).removeFromBottom (16.0f), juce::Justification::centred, false);
        }
    }
    for (int n = lowNote; n < lowNote + 61; ++n)
    {
        if (! isBlack (n)) continue;
        auto r = keyRect (n, black);
        const auto st = shown[(size_t) n];
        const auto top = st == 1 ? keyRoot : st == 2 ? keyArp.darker (0.2f) : juce::Colour (0xff2c2c30);
        g.setGradientFill (juce::ColourGradient (top, 0.0f, 0.0f, st != 0 ? top.darker (0.6f) : juce::Colour (0xff09090b), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRect (r.reduced (2.0f, 0.0f).removeFromBottom (5.0f).withHeight (1.0f));
    }
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.55f), 0.0f, 0.0f, juce::Colours::transparentBlack, 0.0f, 8.0f, false));
    g.fillRect (getLocalBounds().removeFromTop (8));
}

void Keyboard::mouseDown (const juce::MouseEvent& e)
{
    pressed = noteAt (e.position);
    if (pressed >= 0)
    {
        bool black = false;
        const auto r = keyRect (pressed, black);
        proc.uiNoteOn (pressed, juce::jlimit (0.3f, 1.0f, 0.4f + 0.6f * (e.position.y / r.getHeight())));
    }
}

void Keyboard::mouseDrag (const juce::MouseEvent& e)
{
    const int n = noteAt (e.position);
    if (n == pressed || n < 0) return;
    if (pressed >= 0) proc.uiNoteOff (pressed);
    pressed = n;
    proc.uiNoteOn (n, 0.75f);
}

void Keyboard::mouseUp (const juce::MouseEvent&)
{
    if (pressed >= 0) proc.uiNoteOff (pressed);
    pressed = -1;
}

//==============================================================================
Wheel::Wheel (MelouProcessor& p, bool pitch) : proc (p), isPitch (pitch)
{
    setTooltip (pitch ? u8 ("Rueda de pitch (±2 semitonos). Vuelve al centro al soltarla.")
                      : u8 ("Rueda de modulación: añade vibrato."));
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

bool Wheel::refresh()
{
    const float v = isPitch ? proc.getBend() : proc.getModWheel();
    if (! isMouseButtonDown()) value = v;
    if (std::abs (value - shown) < 0.002f) return false;
    shown = value;
    repaint();
    return true;
}

void Wheel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 5.0f);
    auto w = r.reduced (3.0f, 4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1d1d21), w.getX(), 0.0f, juce::Colour (0xff1d1d21), w.getRight(), 0.0f, false));
    g.fillRoundedRectangle (w, 4.0f);
    juce::ColourGradient cg (juce::Colour (0xff1a1a1e), w.getX(), 0.0f, juce::Colour (0xff1a1a1e), w.getRight(), 0.0f, false);
    cg.addColour (0.5, juce::Colour (0xff5a5a62));
    g.setGradientFill (cg);
    g.fillRoundedRectangle (w.reduced (1.0f), 3.0f);
    // ridges
    const float norm = isPitch ? 0.5f + 0.5f * value : value;
    const float off = (1.0f - norm) * 18.0f;
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    for (float y = w.getY() + std::fmod (off, 6.0f); y < w.getBottom(); y += 6.0f)
        g.fillRect (w.getX() + 2.0f, y, w.getWidth() - 4.0f, 1.0f);
    // position mark
    const float my = w.getBottom() - 8.0f - norm * (w.getHeight() - 16.0f);
    g.setColour (juce::Colours::white.withAlpha (0.85f));
    g.fillRoundedRectangle (w.getX() + 2.0f, my - 1.5f, w.getWidth() - 4.0f, 3.0f, 1.0f);
}

void Wheel::mouseDown (const juce::MouseEvent&) { startValue = value; }

void Wheel::mouseDrag (const juce::MouseEvent& e)
{
    const float range = (float) getHeight() - 16.0f;
    const float delta = -(float) e.getDistanceFromDragStartY() / range * (isPitch ? 2.0f : 1.0f);
    value = juce::jlimit (isPitch ? -1.0f : 0.0f, 1.0f, startValue + delta);
    if (isPitch) proc.uiPitchBend (value); else proc.uiModWheel (value);
    refresh();
}

void Wheel::mouseUp (const juce::MouseEvent&)
{
    if (isPitch) { value = 0.0f; proc.uiPitchBend (0.0f); }
    refresh();
}

//==============================================================================
DragMidi::DragMidi (MelouProcessor& p) : proc (p)
{
    setTooltip (u8 ("Arrastra 2 compases del arpegio a una pista MIDI de tu DAW. Clic: ver el archivo."));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragMidi::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 3.0f);
    g.setGradientFill (juce::ColourGradient (capTop, 0.0f, r.getY(), capLow, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle (r.reduced (1.2f), 2.5f);
    g.setColour (ink);
    g.setFont (wide (9.4f, 0.1f, true));
    g.drawText (u8 ("⤓ ARRASTRAR MIDI"), r, juce::Justification::centred, false);
}

void DragMidi::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    const auto f = proc.writeArpMidi();
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                [safe = juce::Component::SafePointer<DragMidi> (this)] { if (safe) safe->dragging = false; });
}

void DragMidi::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() < 6) proc.writeArpMidi().revealToUser();
    dragging = false;
}

//==============================================================================
OutputMeter::OutputMeter (MelouProcessor& p) : proc (p)
{
    setTooltip (u8 ("Salida del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                    "La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
}

static float meterPos (float lin) { return lin <= 0.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (lin) + 60.0f) / 60.0f); }

bool OutputMeter::refresh()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float v = std::round (meterPos (proc.getOutputLevel (c)) * 200.0f) / 200.0f;
        if (! juce::approximatelyEqual (v, shown[c])) { shown[c] = v; changed = true; }
    }
    if (proc.hasClipped() != shownClip) { shownClip = proc.hasClipped(); changed = true; }
    if (changed) repaint();
    return changed;
}

void OutputMeter::mouseDown (const juce::MouseEvent&) { proc.resetClip(); refresh(); }

void OutputMeter::paint (juce::Graphics& g)
{
    auto all = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xd9050408));
    g.fillRoundedRectangle (all, 6.0f);
    g.setColour (juce::Colour (0xff3d2e52));
    g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);
    auto r = all.reduced (8.0f, 6.0f);
    auto clip = r.removeFromRight (36.0f).reduced (2.0f, 3.0f);
    r.removeFromRight (6.0f);
    auto label = r.removeFromLeft (10.0f);
    auto scale = r.removeFromBottom (11.0f);
    const float barH = (r.getHeight() - 4.0f) / 2.0f;
    auto xOf = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float yellowAt = xOf (-6.0f), redAt = xOf (0.0f);
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX(), r.getY() + c * (barH + 4.0f), r.getWidth(), barH);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (bar, 2.0f);
        auto lit = bar.withRight (r.getX() + r.getWidth() * juce::jmax (0.0f, shown[c]));
        auto seg = [&] (float from, float to, juce::Colour col)
        {
            auto part = lit.withLeft (juce::jmax (lit.getX(), from)).withRight (juce::jmin (lit.getRight(), to));
            if (part.getWidth() > 0.0f) { g.setColour (col); g.fillRect (part); }
        };
        seg (bar.getX(), yellowAt, juce::Colour (0xff3ddc6a));
        seg (yellowAt, redAt, juce::Colour (0xffffd23f));
        seg (redAt, bar.getRight(), rec);
        g.setFont (mono (9.0f, false));
        g.setColour (textDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (mono (8.0f, false));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (textDim.withAlpha (0.8f));
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY(), 28.0f, 10.0f), juce::Justification::centred, false);
    }
    g.setColour (shownClip ? rec : juce::Colour (0xff2a1514));
    g.fillRoundedRectangle (clip, 3.0f);
    g.setFont (wide (8.5f, 0.15f, true));
    g.setColour (shownClip ? juce::Colours::white : juce::Colour (0xff7a3a3a));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
StereoImager::StereoImager (MelouProcessor& p) : proc (p)
{
    setTooltip (u8 ("Imagen estéreo (solo visual). Nube alta y delgada: sonido mono en el centro. "
                    "Nube ancha: estéreo. La barra de abajo va de -1 (fase invertida, cuidado) a +1 (mono)."));
}

void StereoImager::refresh()
{
    const int got = proc.readScope (tmpL.data(), tmpR.data(), (int) tmpL.size());
    // Keep the newest points only; scale with a soft auto gain so quiet sounds still show.
    float peak = 0.0f;
    for (int i = 0; i < got; ++i) peak = juce::jmax (peak, std::abs (tmpL[(size_t) i]), std::abs (tmpR[(size_t) i]));
    const float gain = 1.0f / juce::jmax (0.25f, peak);
    const int start = juce::jmax (0, got - numPoints / 2);
    for (int i = start; i < got; ++i)
    {
        const float l = tmpL[(size_t) i] * gain, r = tmpR[(size_t) i] * gain;
        xs[(size_t) writePos] = (r - l) * 0.7071f;      // side: left/right
        ys[(size_t) writePos] = (l + r) * 0.7071f;      // mid: up
        writePos = (writePos + 1) % numPoints;
    }
    if (got == 0)
        for (int i = 0; i < numPoints; ++i) { xs[(size_t) i] *= 0.85f; ys[(size_t) i] *= 0.85f; }
    corr += 0.25f * (proc.getCorrelation() - corr);
    repaint();
}

void StereoImager::paint (juce::Graphics& g)
{
    auto all = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xd9050408));
    g.fillRoundedRectangle (all, 6.0f);
    g.setColour (juce::Colour (0xff3d2e52));
    g.drawRoundedRectangle (all.reduced (0.5f), 6.0f, 1.0f);

    auto bar = all.removeFromBottom (14.0f).reduced (8.0f, 4.0f);
    auto area = all.reduced (6.0f, 5.0f);
    const auto c = juce::Point<float> (area.getCentreX(), area.getBottom() - 2.0f);
    const float rad = juce::jmin (area.getWidth() * 0.5f, area.getHeight() - 2.0f);

    // Guides: L and R diagonals, centre line, half circle.
    g.setColour (juce::Colour (0xff3d2e52));
    g.drawLine (c.x, c.y, c.x - rad * 0.7071f, c.y - rad * 0.7071f, 1.0f);
    g.drawLine (c.x, c.y, c.x + rad * 0.7071f, c.y - rad * 0.7071f, 1.0f);
    g.drawLine (c.x, c.y, c.x, c.y - rad, 1.0f);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, rad, rad, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
    g.strokePath (arc, juce::PathStrokeType (1.0f));
    g.setFont (mono (7.5f, true));
    g.setColour (textDim);
    g.drawText ("L", juce::Rectangle<float> (area.getX(), area.getY(), 10.0f, 9.0f), juce::Justification::centredLeft, false);
    g.drawText ("R", juce::Rectangle<float> (area.getRight() - 10.0f, area.getY(), 10.0f, 9.0f), juce::Justification::centredRight, false);

    // The cloud (folded to the top half, like a classic goniometer view).
    for (int i = 0; i < numPoints; ++i)
    {
        const int age = (writePos - 1 - i + numPoints) % numPoints;
        const float alpha = 0.9f * (1.0f - (float) age / numPoints);
        float x = xs[(size_t) i], y = ys[(size_t) i];
        if (y < 0.0f) { x = -x; y = -y; }
        const float px = c.x + juce::jlimit (-1.0f, 1.0f, x) * rad, py = c.y - juce::jlimit (0.0f, 1.0f, y) * rad;
        g.setColour (keyArp.brighter (0.4f).withAlpha (alpha));
        g.fillRect (px - 0.7f, py - 0.7f, 1.4f, 1.4f);
    }

    // Correlation bar
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (bar, 2.0f);
    const float mid = bar.getCentreX();
    const float x = mid + juce::jlimit (-1.0f, 1.0f, corr) * bar.getWidth() * 0.5f;
    g.setColour (corr < 0.0f ? rec : juce::Colour (0xff3ddc6a));
    g.fillRect (juce::Rectangle<float> (juce::jmin (mid, x), bar.getY(), std::abs (x - mid), bar.getHeight()));
    g.setColour (textDim);
    g.fillRect (mid - 0.5f, bar.getY() - 1.0f, 1.0f, bar.getHeight() + 2.0f);
}

//==============================================================================
StrumView::StrumView (MelouProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Así suena el rasgueo de un acorde de 6 notas: cada raya es una nota (de grave a aguda), "
                                        "su altura es la fuerza. Izquierda = primera nota."));
}

bool StrumView::refresh()
{
    auto& s = proc.apvts;
    juce::String key;
    for (auto id : { "strumOn", "voiceMode", "strumSpeed", "strumSync", "strumDiv", "strumDir", "strumCurve", "strumVel" })
        key << s.getRawParameterValue (id)->load() << ",";
    if (key == shown) return false;
    shown = key;
    repaint();
    return true;
}

void StrumView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (lcdBg);
    g.fillRoundedRectangle (r.reduced (2.0f), 3.0f);
    auto area = r.reduced (10.0f, 8.0f);

    const auto st = proc.strumSettings (120.0);
    const bool on = proc.apvts.getRawParameterValue ("strumOn")->load() > 0.5f;
    const bool poly = proc.apvts.getRawParameterValue ("voiceMode")->load() > 0.5f;
    const int n = 6;
    const double maxMs = juce::jmax (st.totalMs, 60.0);
    const bool down = st.direction == strum::Down;
    for (int k = 0; k < n; ++k)                                       // k = string, low to high
    {
        const int order = down ? n - 1 - k : k;
        const double t = on ? st.totalMs * strum::onsetFraction (order, n, st.curve) / maxMs : 0.0;
        const float vel = juce::jlimit (0.1f, 1.0f, 0.75f * (1.0f + st.velocity * (float) order / (float) (n - 1)));
        const float x = area.getX() + (float) t * area.getWidth() * 0.92f;
        const float h = area.getHeight() * vel;
        const float y = area.getBottom() - h;
        g.setColour (lcdText.withAlpha (on ? 0.35f + 0.1f * (float) k : 0.25f));
        g.fillRect (juce::Rectangle<float> (x + (float) k * 1.5f, y, 3.0f, h));
    }
    g.setColour (lcdText.withAlpha (0.9f));
    g.setFont (wide (8.0f, 0.1f, true));
    juce::String label = ! on ? juce::String ("APAGADO") : ! poly ? juce::String ("SOLO EN POLI")
                       : juce::String (juce::roundToInt (st.totalMs)) + " ms";
    g.drawText (label, r.reduced (8.0f, 4.0f), juce::Justification::topRight, false);
}

//==============================================================================
MainPanel::MainPanel (MelouProcessor& p)
    : proc (p), s (p.apvts), imager (p), meter (p),
      glide (s, "glide", "Glide"), volume (s, "volume", "Volume"),
      chordDisplay(),
      arpRate (s, "arpRate", "Rate"), arpOct (s, "arpOct", "Octaves"), arpGate (s, "arpGate", "Gate"), arpSwing (s, "arpSwing", "Swing"),
      dragMidi (p),
      strumSpeed (s, "strumSpeed", "Speed", juce::String::fromUTF8 ("Tiempo entre la primera y la última nota del acorde (en milisegundos).")),
      strumDiv (s, "strumDiv", "Speed", juce::String::fromUTF8 ("Tiempo del rasgueo siguiendo el tempo de tu canción (figura).")),
      strumCurve (s, "strumCurve", "Curve", juce::String::fromUTF8 ("Negativo: arranca rápido y se frena. Positivo: arranca lento y se acelera. 0: parejo.")),
      strumVel (s, "strumVel", "Velocity", juce::String::fromUTF8 ("Negativo: las últimas notas más suaves. Positivo: más fuertes.")),
      strumHuman (s, "strumHuman", "Humanize", juce::String::fromUTF8 ("Pequeñas variaciones de tiempo y fuerza para que suene a mano.")),
      strumView (p),
      subOct (s, "subOct"),
      subLevel (s, "subLevel", "Level"), noise (s, "noise", "Noise"), drift (s, "drift", "Drift"),
      fm (s, "fm", u8 ("FM 3→1"), u8 ("El oscilador 3 modula al 1 (FM): de brillo suave a campanas y metales.")),
      lfoRate (s, "lfoRate", "LFO"), vibrato (s, "vibrato", "Vibrato"), width (s, "width", "Width"), velSens (s, "velSens", "Velocity", u8 ("Cuánto cambian el volumen y el brillo según la fuerza con que tocas.")),
      cutoff (s, "cutoff", "Cutoff"), reso (s, "reso", "Reso"), filterEnv (s, "filterEnv", "Env Amt"), drive (s, "drive", "Drive"),
      keyTrack (s, "keyTrack", "Key Trk"), lfoFilter (s, "lfoFilter", u8 ("LFO→F")),
      ampA (s, "ampA", "Attack"), ampD (s, "ampD", "Decay"), ampS (s, "ampS", "Sustain"), ampR (s, "ampR", "Release"),
      filA (s, "filA", "Attack"), filD (s, "filD", "Decay"), filS (s, "filS", "Sustain"), filR (s, "filR", "Release"),
      chorus (s, "chorus", "Chorus"), delay (s, "delay", "Delay"), reverb (s, "reverb", "Reverb"), tape (s, "tape", "Tape"),
      pitchWheel (p, true), modWheel (p, false), keyboard (p)
{
    logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    sizeBox.addItemList ({ "50%", "75%", "100%", "125%", "150%" }, 1);
    sizeBox.setTooltip (u8 ("Tamaño de la ventana. También puedes arrastrar la esquina."));
    sizeBox.onChange = [this] { static const int pc[] = { 50, 75, 100, 125, 150 }; const int i = sizeBox.getSelectedItemIndex(); if (i >= 0 && onSizeChosen) onSizeChosen (pc[i]); };
    addAndMakeVisible (sizeBox);
    addAndMakeVisible (imager);
    addAndMakeVisible (meter);

    // --- PROGRAMA
    progNumber.textHeight = 24.0f; progNumber.centred = true;
    progName.textHeight = 11.5f;
    keyDisplay.textHeight = 13.5f; keyDisplay.centred = true;
    for (auto* d : { &progNumber, &progName }) { d->onClick = [this] { showPresetMenu(); }; d->setTooltip (u8 ("Clic: elegir sonido.")); d->setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    keyDisplay.onClick = [this] { showKeyMenu(); };
    keyDisplay.setTooltip (u8 ("Tonalidad de la canción. Clic para cambiarla. El arpegiador y el modo ESCALA la siguen."));
    keyDisplay.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    prevPreset.onClick = [this] { const int n = proc.presetNames().size(); proc.loadPreset ((juce::jmax (0, proc.getPresetIndex()) - 1 + n) % n); };
    nextPreset.onClick = [this] { const int n = proc.presetNames().size(); proc.loadPreset ((proc.getPresetIndex() + 1) % n); };
    savePresetButton.onClick = [this] { savePreset(); };
    savePresetButton.setTooltip (u8 ("Guarda el sonido actual con tu propio nombre (en Música/LACH Mellow/Presets)."));
    prevPreset.setTooltip (u8 ("Sonido anterior")); nextPreset.setTooltip (u8 ("Sonido siguiente"));
    scaleKeys.bindChoice (s, "keysMode", 1);
    scaleKeys.setTooltip (u8 ("Solo escala: cualquier tecla que toques cae en una nota de la tonalidad. Nunca desafinas."));
    freeKeys.bindChoice (s, "keysMode", 0);
    freeKeys.setTooltip (u8 ("Libre: las teclas suenan tal cual (como cualquier sinte)."));
    monoButton.bindChoice (s, "voiceMode", 0);
    monoButton.setTooltip (u8 ("Mono: una nota a la vez, como los sintes clásicos de bajo y lead."));
    polyButton.bindChoice (s, "voiceMode", 1);
    polyButton.setTooltip (u8 ("Poli: hasta 8 notas a la vez, para texturas y acordes."));
    legatoButton.bindToggle (s, "legato");
    legatoButton.setTooltip (u8 ("Legato: si tocas ligado, la nota no se vuelve a atacar y el glide se desliza entre notas."));
    for (auto* b : { &progNumber, &progName, &keyDisplay }) addAndMakeVisible (b);
    for (auto* b : { &prevPreset, &nextPreset, &savePresetButton }) { b->showLed = false; addAndMakeVisible (b); }

    // DESHACER / REHACER (top of the plugin, same in every LACH plugin)
    undoButton.onClick = [this] { proc.undo(); refreshUndo(); };
    redoButton.onClick = [this] { proc.redo(); refreshUndo(); };
    undoButton.setTooltip (u8 ("Deshacer: vuelve al paso anterior (perillas, botones, sonido elegido)."));
    redoButton.setTooltip (u8 ("Rehacer: vuelve a aplicar lo que deshiciste."));
    for (auto* b : { &undoButton, &redoButton }) { b->showLed = false; addAndMakeVisible (b); }
    addMouseListener (this, true);
    for (auto* b : { &scaleKeys, &freeKeys, &monoButton, &polyButton, &legatoButton }) { addAndMakeVisible (b); leds.add (b); }
    glide.slider.setTooltip (u8 ("Glide: la nota se desliza hasta la siguiente (portamento)."));
    addAndMakeVisible (glide);
    addAndMakeVisible (volume);

    // --- ARPEGIADOR
    arpOn.bindToggle (s, "arpOn");
    arpOn.setTooltip (u8 ("Enciende el arpegiador. En POLI: toca una nota y suena su acorde (de la tonalidad, con tensiones) nota por nota. En MONO: arpegia solo las notas que tú tocas."));
    LedButton* modes[] = { &arpUp, &arpUpDown, &arpDown, &arpRandom, &arpRhythm };
    for (int i = 0; i < 5; ++i) modes[i]->bindChoice (s, "arpMode", i);
    arpRhythm.setTooltip (u8 ("Ritmo: el acorde completo en cada paso (mejor en POLI). Elige la figura: blanca, negra, corchea, semicorchea y tresillo."));
    chordOn.bindToggle (s, "chordOn");
    chordOn.setTooltip (u8 ("Acorde: tocas una tecla y suena el acorde completo de la tonalidad (con las tensiones), sostenido y sin ritmo. "
                            "Funciona en POLI con el arpegiador apagado, y con el RASGUEO."));
    chordOn.onClick = [this]
    {
        if (! chordOn.getToggleState()) return;
        // ACORDE needs POLI and the arpeggiator off: switch them for you.
        if (auto* p = s.getParameter ("arpOn")) p->setValueNotifyingHost (0.0f);
        if (auto* p = s.getParameter ("voiceMode")) p->setValueNotifyingHost (1.0f);
    };
    arpOn.onClick = [this]
    {
        if (arpOn.getToggleState())
            if (auto* p = s.getParameter ("chordOn")) p->setValueNotifyingHost (0.0f);
    };
    t7.bindToggle (s, "t7"); t9.bindToggle (s, "t9"); t10.bindToggle (s, "t10"); t11.bindToggle (s, "t11"); t13.bindToggle (s, "t13");
    for (auto* t : { &t7, &t9, &t11, &t13 })
        t->setTooltip (u8 ("Agrega la ") + t->getButtonText() + u8 (" al acorde del arpegio. Sale mayor o menor según la tonalidad; "
                                                                   "si una tensión choca (nota de evitar), se omite sola."));
    t10.setTooltip (u8 ("Agrega la 10: la 3ra del acorde una octava arriba (mayor o menor según la tonalidad). Nunca choca."));
    chordDisplay.textHeight = 12.0f;
    chordDisplay.setTooltip (u8 ("El acorde que está arpegiando y sus notas."));
    for (auto* b : { &arpOn, &arpUp, &arpUpDown, &arpDown, &arpRandom, &arpRhythm, &chordOn, &t7, &t9, &t10, &t11, &t13 }) { addAndMakeVisible (b); leds.add (b); }
    addAndMakeVisible (chordDisplay);
    for (int f = 0; f <= (int) FigureButton::triplet; ++f)
        addChildComponent (figures.add (new FigureButton (s, (FigureButton::Figure) f)));
    for (auto* k : { &arpRate, &arpOct, &arpGate, &arpSwing }) addAndMakeVisible (k);
    addAndMakeVisible (dragMidi);

    // --- RASGUEO (STRUM)
    strumOn.bindToggle (s, "strumOn");
    strumOn.setTooltip (juce::String::fromUTF8 ("Rasgueo: las notas de un acorde suenan una tras otra, como una mano en la guitarra. "
                                                "Funciona en POLI, con los acordes que tocas y con RITMO del arpegiador."));
    LedButton* dirs[] = { &strumUp, &strumDown, &strumAlt, &strumGroove, &strumRandom };
    const char* dirTips[] = { "Up: de la nota grave a la aguda.", "Down: de la aguda a la grave.", "Alternate: una vez sube, otra baja.",
                              "Groove: en el tiempo sube, en el contratiempo baja (como la mano).", "Al azar: sube o baja sin patrón." };
    for (int i = 0; i < 5; ++i) { dirs[i]->bindChoice (s, "strumDir", i); dirs[i]->setTooltip (juce::String::fromUTF8 (dirTips[i])); }
    strumSync.bindToggle (s, "strumSync");
    strumSync.setTooltip (juce::String::fromUTF8 ("Sync: la velocidad del rasgueo sigue el tempo de la canción (en figuras)."));
    for (auto* b : { &strumOn, &strumUp, &strumDown, &strumAlt, &strumGroove, &strumRandom, &strumSync }) { addAndMakeVisible (b); leds.add (b); }
    for (auto* k : { &strumSpeed, &strumCurve, &strumVel, &strumHuman }) addAndMakeVisible (k);
    addChildComponent (strumDiv);
    addAndMakeVisible (strumView);

    // --- OSCILADORES
    const juce::String oscLabels[] = { "Oct", "Tune", "Shape", "Level", "Unison" };
    const juce::String oscIds[] = { "Oct", "Tune", "Shape", "Level", "Uni" };
    const juce::String oscTips[] = { {}, {},
        u8 ("Forma: cambia el color de la onda. Sierra: se vuelve hueca y llega a la octava. Cuadrada: ancho de pulso. "
            "Triángulo: se inclina hacia sierra. Seno: se pliega y gana brillo. (Sube NIVEL para oír este oscilador.)"),
        {},
        u8 ("Unísono de este oscilador: hasta 7 copias desafinadas y abiertas en estéreo, para sonidos anchos.") };
    for (int o = 0; o < 3; ++o)
    {
        const auto n = juce::String (o + 1);
        waves[(size_t) o] = std::make_unique<CycleButton> (s, "o" + n + "Wave");
        addAndMakeVisible (*waves[(size_t) o]);
        cycles.add (waves[(size_t) o].get());
        for (int k = 0; k < 5; ++k)
            addAndMakeVisible (oscKnobs.add (new Knob (s, "o" + n + oscIds[k], oscLabels[k], oscTips[k])));
    }
    addAndMakeVisible (subOct);
    cycles.add (&subOct);
    for (auto* k : { &subLevel, &noise, &drift, &fm, &lfoRate, &vibrato, &width, &velSens }) addAndMakeVisible (k);
    syncButton.bindToggle (s, "sync");
    syncButton.setTooltip (u8 ("Sync: el oscilador 2 se reinicia con el 1. Sube TUNE del oscilador 2 para el clásico lead que grita."));
    analogButton.bindChoice (s, "character", 0);
    analogButton.setTooltip (u8 ("Analógico: osciladores libres con deriva y filtro con saturación de transistores."));
    digitalButton.bindChoice (s, "character", 1);
    digitalButton.setTooltip (u8 ("Digital: todo exacto y limpio, sin deriva ni saturación. Ideal con FM."));
    for (auto* b : { &syncButton, &analogButton, &digitalButton }) { addAndMakeVisible (b); leds.add (b); }

    // --- FILTRO / ENVOLVENTES / EFECTOS
    cutoff.slider.setTooltip (u8 ("Corte del filtro escalera de 24 dB."));
    reso.slider.setTooltip (u8 ("Resonancia. Arriba del todo el filtro silba solo (auto-oscila), como en el hardware."));
    drive.slider.setTooltip (u8 ("Cuánto se empujan los transistores del filtro: de limpio a gordo y saturado."));
    for (auto* k : { &cutoff, &reso, &filterEnv, &drive, &keyTrack, &lfoFilter }) addAndMakeVisible (k);
    envAmp.setTooltip (u8 ("Las 4 perillas controlan la envolvente del volumen."));
    envFilter.setTooltip (u8 ("Las 4 perillas controlan la envolvente del filtro."));
    envAmp.onClick = [this] { showEnvelope (false); };
    envFilter.onClick = [this] { showEnvelope (true); };
    addAndMakeVisible (envAmp); addAndMakeVisible (envFilter);
    for (auto* k : { &ampA, &ampD, &ampS, &ampR }) addAndMakeVisible (k);
    for (auto* k : { &filA, &filD, &filS, &filR }) addChildComponent (k);
    for (auto* k : { &chorus, &delay, &reverb, &tape }) addAndMakeVisible (k);
    showEnvelope (false);

    addAndMakeVisible (pitchWheel);
    addAndMakeVisible (modWheel);
    addAndMakeVisible (keyboard);
    help.setContent (mwHelp(), juce::Colour (0xffc08cff));
    addAndMakeVisible (help);

    // Value bubbles while turning a knob.
    for (auto* c : getChildren())
        if (auto* k = dynamic_cast<Knob*> (c)) k->slider.setPopupDisplayEnabled (true, true, this, 900);

    startTimerHz (30);
    timerCallback();
}

MainPanel::~MainPanel() { stopTimer(); }

void MainPanel::setSizeShown (int percent)
{
    static const int pc[] = { 50, 75, 100, 125, 150 };
    int best = 2;
    for (int i = 0; i < 5; ++i) if (std::abs (pc[i] - percent) < std::abs (pc[best] - percent)) best = i;
    if (std::abs (pc[best] - percent) <= 3) sizeBox.setSelectedItemIndex (best, juce::dontSendNotification);
    else sizeBox.setText (juce::String (percent) + "%", juce::dontSendNotification);
}

void MainPanel::showEnvelope (bool filter)
{
    for (auto* k : { &ampA, &ampD, &ampS, &ampR }) k->setVisible (! filter);
    for (auto* k : { &filA, &filD, &filS, &filR }) k->setVisible (filter);
    envAmp.setLit (! filter);
    envFilter.setLit (filter);
}

void MainPanel::showPresetMenu()
{
    juce::PopupMenu m;
    const auto& fac = Presets::factory();
    juce::String cat;
    for (int i = 0; i < (int) fac.size(); ++i)
    {
        if (fac[(size_t) i].category != cat) { cat = fac[(size_t) i].category; m.addSectionHeader (upper (cat)); }
        m.addItem (i + 1, fac[(size_t) i].name, true, i == proc.getPresetIndex());
    }
    const auto names = proc.presetNames();
    if (names.size() > (int) fac.size())
    {
        m.addSectionHeader ("MIS SONIDOS");
        for (int i = (int) fac.size(); i < names.size(); ++i) m.addItem (i + 1, names[i], true, i == proc.getPresetIndex());
    }
    juce::Component::SafePointer<MainPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&progName).withMaximumNumColumns (3),
                     [safe] (int r) { if (safe != nullptr && r > 0) { safe->touched(); safe->proc.loadPreset (r - 1); } });
}

void MainPanel::showKeyMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("TONALIDAD");
    const auto keys = Theory::keyNames();
    for (int k = 0; k < 12; ++k) m.addItem (1 + k, keys[k], true, k == proc.getKey());
    m.addSectionHeader ("ESCALA");
    const auto scales = Theory::scaleNames();
    for (int i = 0; i < scales.size(); ++i) m.addItem (100 + i, scales[i], true, i == proc.getScale());
    juce::Component::SafePointer<MainPanel> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&keyDisplay).withMaximumNumColumns (2), [safe] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        safe->touched();
        auto* p = safe->s.getParameter (r >= 100 ? "scale" : "key");
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) (r >= 100 ? r - 100 : r - 1)));
        p->endChangeGesture();
    });
}

void MainPanel::savePreset()
{
    auto* w = new juce::AlertWindow (u8 ("Guardar sonido"), u8 ("Ponle nombre a tu sonido:"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.getPresetName());
    w->addButton ("GUARDAR", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("CANCELAR", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<MainPanel> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
    {
        if (result == 1 && safe != nullptr) safe->proc.saveUserPreset (w->getTextEditorContents ("name"));
    }), true);
}

void MainPanel::mouseDown (const juce::MouseEvent&) { touched(); }
void MainPanel::mouseDrag (const juce::MouseEvent&) { touched(); }
void MainPanel::mouseUp (const juce::MouseEvent&)   { touched(); }
void MainPanel::mouseDoubleClick (const juce::MouseEvent&) { touched(); }
void MainPanel::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) { touched(); }

void MainPanel::refreshUndo()
{
    undoButton.setEnabled (proc.canUndo() || proc.historyPending());
    redoButton.setEnabled (proc.canRedo());
    undoButton.setAlpha (undoButton.isEnabled() ? 1.0f : 0.4f);
    redoButton.setAlpha (redoButton.isEnabled() ? 1.0f : 0.4f);
}

void MainPanel::timerCallback()
{
    proc.historyTick (juce::Time::getMillisecondCounter() - lastTouchMs < 2000u);
    refreshUndo();
    meter.refresh();
    imager.refresh();
    keyboard.refresh();
    pitchWheel.refresh();
    modWheel.refresh();
    for (auto* b : leds) b->refresh();
    for (auto* c : cycles) c->refresh();

    // RITMO shows the note figures where the chord screen is.
    const bool rhythm = juce::roundToInt (s.getRawParameterValue ("arpMode")->load()) == 4 && ! proc.chordActive();
    chordDisplay.setVisible (! rhythm);
    for (auto* f : figures) { f->setVisible (rhythm); f->refresh(); }

    // Strum speed in ms, or as a note value with SYNC.
    const bool strumSynced = s.getRawParameterValue ("strumSync")->load() > 0.5f;
    strumSpeed.setVisible (! strumSynced);
    strumDiv.setVisible (strumSynced);
    strumView.refresh();

    // Program screens
    const int idx = proc.getPresetIndex();
    const auto& fac = Presets::factory();
    juce::String number = "U-01", cat = "MIS SONIDOS";
    if (idx >= 0 && idx < (int) fac.size())
    {
        const auto cats = Presets::categories();
        const int ci = juce::jmax (0, cats.indexOf (fac[(size_t) idx].category));
        int pos = 0;
        for (int i = 0; i < idx; ++i) if (fac[(size_t) i].category == fac[(size_t) idx].category) ++pos;
        number = juce::String::charToString ((juce::juce_wchar) ('A' + ci)) + juce::String::fromUTF8 ("·") + juce::String (pos + 1).paddedLeft ('0', 2);
        cat = upper (fac[(size_t) idx].category);
    }
    else if (idx >= 0) number = "U-" + juce::String (idx - (int) fac.size() + 1).paddedLeft ('0', 2);
    progNumber.setLines ({ number });
    progName.setLines ({ cat, upper (proc.getPresetName()) });
    keyDisplay.setLines ({ Theory::keyDisplayName (proc.getKey(), proc.getScale()) });

    // Chord screen
    const bool arp = s.getRawParameterValue ("arpOn")->load() > 0.5f;
    const int root = proc.getArpRoot() >= 0 ? proc.getArpRoot() : 60 + proc.getKey() - (proc.getKey() > 6 ? 12 : 0);
    const auto chord = proc.arpNotesFor (root);
    juce::String notes;
    for (int i = 0; i < chord.count; ++i) notes << Theory::noteName (chord.notes[(size_t) i], proc.getKey(), proc.getScale()) << " ";
    auto name = proc.arpBuildsChord() ? Theory::chordName (chord, proc.getKey(), proc.getScale()) : juce::String ("MONO: TUS NOTAS");
    const bool chordMode = proc.chordActive();
    juce::StringArray lines { name + (arp || chordMode ? "" : u8 (" · apagado")), notes.trim() };
    chordDisplay.textHeight = juce::jmax (lines[0].length(), lines[1].length()) > 22 ? 10.0f : 12.0f;
    chordDisplay.setLines (lines);
}

//==============================================================================
static constexpr float bodyX = 22.0f, bodyY = 118.0f, bodyW = 956.0f, bodyH = 684.0f;

void MainPanel::paintStudio (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff1c130e));
    g.fillRect (r);
    // Wooden wall: vertical slats with small gaps (fixed pattern, same on every open).
    juce::Random rnd (7);
    for (float x = -6.0f; x < r.getWidth(); x += 24.0f)
    {
        const float shade = 0.85f + 0.3f * rnd.nextFloat();
        const auto c1 = juce::Colour (0xff2c1e15).withMultipliedBrightness (shade);
        g.setGradientFill (juce::ColourGradient (c1.brighter (0.08f), 0.0f, 0.0f, c1.darker (0.35f), 0.0f, r.getHeight(), false));
        g.fillRect (x, 0.0f, 22.0f, r.getHeight());
        g.setColour (juce::Colours::black.withAlpha (0.08f));
        for (int k = 0; k < 3; ++k) g.fillRect (x + 3.0f + rnd.nextFloat() * 16.0f, 0.0f, 1.0f, r.getHeight());
    }
    // Warm lamp and purple LED light on the wall.
    juce::ColourGradient warm (juce::Colour (0x55ffb25a), 190.0f, 50.0f, juce::Colour (0x00ffb25a), 190.0f + 430.0f, 50.0f, true);
    g.setGradientFill (warm); g.fillRect (r);
    juce::ColourGradient violet (juce::Colour (0x40a06eff), 800.0f, 60.0f, juce::Colour (0x00a06eff), 800.0f + 420.0f, 60.0f, true);
    g.setGradientFill (violet); g.fillRect (r);
    // Floor / desk under the synth.
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff140d09), 0.0f, r.getHeight() - 90.0f, juce::Colour (0xff060403), 0.0f, r.getHeight(), false));
    g.fillRect (r.withTop (r.getHeight() - 90.0f));
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.fillRect (0.0f, r.getHeight() - 90.0f, r.getWidth(), 1.0f);
}

void MainPanel::paintSynthBody (juce::Graphics& g)
{
    const juce::Rectangle<float> body (bodyX, bodyY, bodyW, bodyH);
    juce::Path shape;
    shape.addRoundedRectangle (body, 14.0f);
    juce::DropShadow (juce::Colours::black.withAlpha (0.75f), 34, { 0, 22 }).drawForPath (g, shape);

    // End cheeks
    g.setColour (cheek);
    g.fillPath (shape);
    for (float cx : { body.getX(), body.getRight() - 26.0f })
    {
        juce::ColourGradient cg (cheek, cx, 0.0f, cheek, cx + 26.0f, 0.0f, false);
        cg.addColour (0.5, cheekHi);
        g.setGradientFill (cg);
        g.saveState();
        g.reduceClipRegion (shape);
        g.fillRect (juce::Rectangle<float> (cx, body.getY(), 26.0f, body.getHeight()));
        g.restoreState();
    }
    // Purple panel
    const auto panelR = body.reduced (26.0f, 0.0f);
    g.setGradientFill (juce::ColourGradient (purpleTop, 0.0f, panelR.getY(), purpleLow, 0.0f, panelR.getBottom(), false));
    g.fillRect (panelR);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillRect (panelR.withHeight (1.0f));
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRect (panelR.withTop (panelR.getBottom() - 2.0f));

    // Sections
    drawSectionTitle (g, { 62.0f, 130.0f, 162.0f, 22.0f }, "PROGRAMA");
    drawSectionTitle (g, { 236.0f, 130.0f, 172.0f, 22.0f }, "ARPEGGIATOR");
    drawSectionTitle (g, { 422.0f, 130.0f, 286.0f, 22.0f }, "OSCILLATORS");
    drawSectionTitle (g, { 722.0f, 130.0f, 216.0f, 22.0f }, "LADDER FILTER 24 dB");
    drawSectionTitle (g, { 62.0f, 300.0f, 162.0f, 22.0f }, u8 ("CANCIÓN"));
    drawSectionTitle (g, { 722.0f, 316.0f, 216.0f, 22.0f }, "ENVELOPES");
    drawSectionTitle (g, { 722.0f, 418.0f, 216.0f, 22.0f }, "EFFECTS");
    g.setColour (line);
    for (float x : { 229.0f, 415.0f, 715.0f }) g.fillRect (x, 134.0f, 1.0f, 384.0f);
    g.fillRect (60.0f, 528.0f, 880.0f, 1.0f);
    g.fillRect (60.0f, 612.0f, 880.0f, 1.0f);
    drawSectionTitle (g, { 62.0f, 532.0f, 876.0f, 22.0f }, "RASGUEO (STRUM)");
    g.setColour (ink.withAlpha (0.75f));
    g.setFont (wide (7.6f, 0.1f, true));
    g.drawText (juce::String::fromUTF8 ("EN POLI: ACORDES Y RITMO"), juce::Rectangle<float> (106.0f, 580.0f, 130.0f, 12.0f), juce::Justification::centredLeft, false);
    g.drawText (juce::String::fromUTF8 ("DIRECCIÓN"), juce::Rectangle<float> (240.0f, 558.0f, 120.0f, 10.0f), juce::Justification::centredLeft, false);

    // Printed labels
    g.setColour (ink.withAlpha (0.9f));
    g.setFont (wide (8.6f, 0.1f, true));
    g.drawText (u8 ("TENSIONES (DE LA TONALIDAD)"), juce::Rectangle<float> (236.0f, 238.0f, 172.0f, 12.0f), juce::Justification::centredLeft, false);
    g.drawText (u8 ("SINCRO CON EL DAW"), juce::Rectangle<float> (236.0f, 432.0f, 172.0f, 12.0f), juce::Justification::centredLeft, false);
    g.drawText (u8 ("MOVIMIENTO"), juce::Rectangle<float> (422.0f, 446.0f, 120.0f, 12.0f), juce::Justification::centredLeft, false);
    g.setFont (wide (10.5f, 0.12f, true));
    g.setColour (ink);
    const char* rows[] = { "OSC 1", "OSC 2", "OSC 3", "SUB" };
    for (int i = 0; i < 4; ++i)
        g.drawText (rows[i], juce::Rectangle<float> (422.0f, 160.0f + i * 58.0f, 50.0f, 18.0f), juce::Justification::centredLeft, false);
    // Ladder stages
    for (int i = 0; i < 4; ++i)
    {
        auto st = juce::Rectangle<float> (724.0f + i * 54.0f, 158.0f, 48.0f, 14.0f);
        g.setColour (ink.withAlpha (0.65f));
        g.drawRoundedRectangle (st, 2.0f, 1.0f);
        g.setFont (wide (7.5f, 0.1f, true));
        g.drawText ("STAGE " + juce::String (i + 1), st, juce::Justification::centred, false);
    }
    g.setColour (ink.withAlpha (0.9f));
    g.setFont (wide (12.0f, 0.5f, true));
    g.drawText ("LACH MELLOW", juce::Rectangle<float> (66.0f, 616.0f, 300.0f, 20.0f), juce::Justification::centredLeft, false);
    g.setFont (wide (8.0f, 0.2f, true));
    g.setColour (ink.withAlpha (0.6f));
    g.drawText ("PITCH   MOD", juce::Rectangle<float> (66.0f, 632.0f, 70.0f, 10.0f), juce::Justification::centredLeft, false);

    // Keyboard well
    auto well = juce::Rectangle<float> (60.0f, 644.0f, 880.0f, 144.0f);
    g.setColour (juce::Colour (0xff0e0e10));
    g.fillRoundedRectangle (well, 4.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.8f), 0.0f, well.getY(), juce::Colours::transparentBlack, 0.0f, well.getY() + 10.0f, false));
    g.fillRect (well.withHeight (10.0f));
}

void MainPanel::paint (juce::Graphics& g)
{
    paintStudio (g);
    if (logo.isValid())
    {
        const float h = 34.0f, w = h * logo.getWidth() / (float) logo.getHeight();
        g.setColour (juce::Colours::white);
        g.drawImage (logo, juce::Rectangle<float> (20.0f, 26.0f, w, h), juce::RectanglePlacement::centred, true);
        g.setFont (wide (14.0f, 0.55f, true));
        g.setColour (text.withAlpha (0.9f));
        g.drawText ("MELLOW", juce::Rectangle<float> (30.0f + w, 26.0f, 140.0f, h), juce::Justification::centredLeft, false);
    }
    paintSynthBody (g);
}

void MainPanel::resized()
{
    // Header (on the studio wall)
    undoButton.setBounds (440, 34, 82, 26);
    redoButton.setBounds (528, 34, 82, 26);
    sizeBox.setBounds (620, 34, 76, 26);
    imager.setBounds (706, 14, 84, 70);
    meter.setBounds (798, 26, 182, 46);
    if (logo.isValid())
    {
        // Help hotspot over "MELLOW" (drawn in paint, right after the LACH logo).
        const float x = 30.0f + 34.0f * logo.getWidth() / (float) logo.getHeight();
        const float w = lach::textWidth (wide (14.0f, 0.55f, true), "MELLOW");
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 26.0f, w + 22.0f, 34.0f).toNearestInt());
        help.setBadgeSize (14.0f);
    }

    // PROGRAMA / CANCIÓN
    progNumber.setBounds (66, 158, 154, 42);
    progName.setBounds (66, 206, 154, 40);
    prevPreset.setBounds (66, 254, 36, 26);
    nextPreset.setBounds (106, 254, 36, 26);
    savePresetButton.setBounds (146, 254, 74, 26);
    keyDisplay.setBounds (66, 328, 154, 30);
    scaleKeys.setBounds (66, 364, 74, 36);
    freeKeys.setBounds (146, 364, 74, 36);
    monoButton.setBounds (66, 404, 50, 36);
    polyButton.setBounds (118, 404, 46, 36);
    legatoButton.setBounds (166, 404, 56, 36);
    glide.setBounds (72, 446, 66, 70);
    volume.setBounds (150, 446, 66, 70);

    // ARPEGIADOR
    const int ax = 236;
    arpOn.setBounds (ax, 158, 40, 36);
    arpUp.setBounds (ax + 44, 158, 40, 36);
    arpUpDown.setBounds (ax + 88, 158, 40, 36);
    arpDown.setBounds (ax + 132, 158, 40, 36);
    arpRandom.setBounds (ax, 198, 54, 36);
    arpRhythm.setBounds (ax + 57, 198, 54, 36);
    chordOn.setBounds (ax + 114, 198, 58, 36);
    LedButton* ts[] = { &t7, &t9, &t10, &t11, &t13 };
    for (int i = 0; i < 5; ++i) ts[i]->setBounds (ax + i * 35, 252, 32, 36);
    chordDisplay.setBounds (ax, 294, 172, 40);
    for (int f = 0; f < figures.size(); ++f) figures[f]->setBounds (ax + f * 35, 296, 32, 38);
    arpRate.setBounds (ax - 2, 344, 44, 62);
    arpOct.setBounds (ax + 42, 344, 44, 62);
    arpGate.setBounds (ax + 86, 344, 44, 62);
    arpSwing.setBounds (ax + 130, 344, 44, 62);
    dragMidi.setBounds (ax, 448, 172, 30);

    // OSCILADORES
    for (int o = 0; o < 3; ++o)
    {
        const int y = 158 + o * 58;
        waves[(size_t) o]->setBounds (422, y + 24, 50, 18);
        for (int k = 0; k < 5; ++k) oscKnobs[o * 5 + k]->setBounds (474 + k * 47, y - 2, 47, 58);
    }
    const int sy = 158 + 3 * 58;
    subOct.setBounds (422, sy + 24, 50, 18);
    Knob* subRow[] = { &subLevel, &noise, &drift };
    for (int k = 0; k < 3; ++k) subRow[k]->setBounds (474 + k * 47, sy - 2, 47, 58);
    syncButton.setBounds (422, 398, 54, 36);
    analogButton.setBounds (480, 398, 64, 36);
    digitalButton.setBounds (548, 398, 64, 36);
    fm.setBounds (618, 390, 90, 56);
    Knob* mv[] = { &lfoRate, &vibrato, &width, &velSens };
    for (int k = 0; k < 4; ++k) mv[k]->setBounds (430 + k * 70, 460, 56, 60);

    // FILTRO
    cutoff.setBounds (720, 176, 58, 70);
    reso.setBounds (776, 176, 58, 70);
    filterEnv.setBounds (834, 182, 50, 62);
    drive.setBounds (886, 182, 50, 62);
    keyTrack.setBounds (726, 250, 50, 62);
    lfoFilter.setBounds (782, 250, 50, 62);
    envAmp.setBounds (842, 270, 44, 36);
    envFilter.setBounds (890, 270, 48, 36);
    Knob* amp[] = { &ampA, &ampD, &ampS, &ampR };
    Knob* fil[] = { &filA, &filD, &filS, &filR };
    for (int k = 0; k < 4; ++k) { amp[k]->setBounds (722 + k * 54, 346, 54, 64); fil[k]->setBounds (722 + k * 54, 346, 54, 64); }
    Knob* fx[] = { &chorus, &delay, &reverb, &tape };
    for (int k = 0; k < 4; ++k) fx[k]->setBounds (722 + k * 54, 448, 54, 64);

    // Wheels + keys
    pitchWheel.setBounds (68, 652, 26, 128);
    modWheel.setBounds (102, 652, 26, 128);
    keyboard.setBounds (140, 650, 792, 132);

    // RASGUEO (STRUM) strip
    strumOn.setBounds (62, 560, 40, 36);
    const int dy = 568;
    strumUp.setBounds (240, dy, 40, 36);
    strumDown.setBounds (284, dy, 40, 36);
    strumAlt.setBounds (328, dy, 40, 36);
    strumGroove.setBounds (372, dy, 66, 36);
    strumRandom.setBounds (442, dy, 54, 36);
    strumSync.setBounds (514, dy, 52, 36);
    strumSpeed.setBounds (578, 548, 56, 62);
    strumDiv.setBounds (578, 548, 56, 62);
    strumCurve.setBounds (638, 548, 56, 62);
    strumVel.setBounds (698, 548, 56, 62);
    strumHuman.setBounds (758, 548, 60, 62);
    strumView.setBounds (828, 558, 110, 48);
}

//==============================================================================
MelouEditor::MelouEditor (MelouProcessor& p) : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    panel.setLookAndFeel (&look);
    addAndMakeVisible (panel);
    panel.onSizeChosen = [this] (int pc) { setSize (baseWidth * pc / 100, baseHeight * pc / 100); };
    // Resizable by dragging the corner or with the size menu; the interface is scaled as a whole.
    const int saved = juce::jlimit (baseWidth / 2, baseWidth * 3 / 2, (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 3 / 2, baseHeight * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / baseHeight);
    setSize (saved, juce::roundToInt (saved * (double) baseHeight / baseWidth));
}

MelouEditor::~MelouEditor()
{
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void MelouEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
    panel.setSizeShown (juce::roundToInt (100.0 * getWidth() / baseWidth));
}
