#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Look;
static juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

/** Upper case that also handles Spanish accents (á -> Á, ñ -> Ñ ...). */
static juce::String upper (const juce::String& in)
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

/** Short, readable value for a knob: units, no long decimals, 0..1 amounts as %. */
static juce::String formatValue (const juce::RangedAudioParameter* p, double v)
{
    if (p == nullptr) return juce::String (v, 2);
    const auto r = p->getNormalisableRange();
    const auto label = p->getLabel();
    if (label.isEmpty() && r.start >= -1.0f && r.end <= 1.0f)
        return juce::String (juce::roundToInt (v * 100.0)) + " %";
    if (label == "Hz" && v >= 1000.0) return juce::String (v / 1000.0, v >= 10000.0 ? 1 : 2) + " kHz";
    if (label == "s" && v < 1.0)      return juce::String (juce::roundToInt (v * 1000.0)) + " ms";
    const double span = r.end - r.start;
    const int decimals = span >= 30.0 && label != "s" ? (std::abs (v) < 10.0 && label == "Hz" ? 1 : 0) : (std::abs (v) < 10.0 ? 2 : 1);
    auto t = juce::String (v, decimals);
    if (decimals > 0 && t.containsChar ('.')) t = t.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return label.isEmpty() ? t : t + " " + label;
}

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& t, const juce::String& tip)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 14);
    slider.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
    auto* param = s.getParameter (id);
    if (param != nullptr)
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    addAndMakeVisible (slider);
    att = std::make_unique<SliderAttachment> (s, id, slider);
    slider.textFromValueFunction = [param] (double v) { return formatValue (param, v); };
    slider.updateText();
    slider.setTooltip (tip.isNotEmpty() ? tip : t + u8 (". Doble clic para volver al valor inicial."));
}

void Knob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (14)); }

void Knob::paint (juce::Graphics& g)
{
    g.setFont (wide (9.5f, 0.18f, true));
    g.setColour (text.withAlpha (0.8f));
    g.drawText (upper (title), getLocalBounds().removeFromTop (14), juce::Justification::centred, false);
}

Choice::Choice (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& t, const juce::String& tip)
    : title (t)
{
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (s.getParameter (id)))
        box.addItemList (c->choices, 1);
    addAndMakeVisible (box);
    att = std::make_unique<ComboAttachment> (s, id, box);
    if (tip.isNotEmpty()) box.setTooltip (tip);
}

void Choice::resized() { box.setBounds (getLocalBounds().withTrimmedTop (title.isEmpty() ? 0 : 15)); }

void Choice::paint (juce::Graphics& g)
{
    if (title.isEmpty()) return;
    g.setFont (wide (9.5f, 0.18f, true));
    g.setColour (textDim);
    g.drawText (upper (title), getLocalBounds().removeFromTop (14), juce::Justification::centredLeft, false);
}

//==============================================================================
static bool anythingSounding (const ChordsProcessor& p)
{
    if (p.getBassNote() >= 0) return true;
    for (int n = 0; n < 128; ++n) if (p.isChordNoteOn (n)) return true;
    return false;
}

PadRow::PadRow (ChordsProcessor& p) : proc (p) {}

int PadRow::padAt (juce::Point<float> pt) const
{
    const float w = (getWidth() - 6 * 8.0f) / 7.0f;
    for (int d = 0; d < 7; ++d)
        if (juce::Rectangle<float> (d * (w + 8.0f), 0.0f, w, (float) getHeight()).contains (pt)) return d;
    return -1;
}

bool PadRow::refresh()
{
    const bool sounding = anythingSounding (proc);
    const int deg = proc.getLastDegree();
    const int mode = juce::roundToInt (proc.apvts.getRawParameterValue ("kbMode")->load());
    if (deg == shownDegree && sounding == shownSounding && proc.getKey() == shownKey && proc.getScale() == shownScale
        && proc.getColours() == shownColours && proc.getTypeOverride() == shownType && mode == shownMode) return false;
    shownDegree = deg; shownSounding = sounding; shownKey = proc.getKey(); shownScale = proc.getScale();
    shownColours = proc.getColours(); shownType = proc.getTypeOverride(); shownMode = mode;
    repaint();
    return true;
}

void PadRow::paint (juce::Graphics& g)
{
    const float w = (getWidth() - 6 * 8.0f) / 7.0f;
    const auto sugg = shownDegree >= 0 ? Theory::suggestions (shownScale, shownDegree) : std::vector<int>();
    static const char* white[] = { "C", "D", "E", "F", "G", "A", "B" };
    for (int d = 0; d < 7; ++d)
    {
        auto r = juce::Rectangle<float> (d * (w + 8.0f), 0.0f, w, (float) getHeight()).reduced (0.5f);
        const auto chord = Theory::diatonic (shownKey, shownScale, d, shownColours, shownType);
        const bool lit = pressed == d || (shownSounding && shownDegree == d);
        if (lit)
            g.setGradientFill (juce::ColourGradient (amberHi, 0.0f, r.getY(), juce::Colour (0xffe08f22), 0.0f, r.getBottom(), false));
        else
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff34302b), 0.0f, r.getY(), juce::Colour (0xff24211d), 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (lit ? amberHi : juce::Colour (0xff4a453e));
        g.drawRoundedRectangle (r, 6.0f, 1.0f);

        const bool suggested = std::find (sugg.begin(), sugg.end(), d) != sugg.end() && ! lit;
        if (suggested)
        {
            g.setColour (pink);
            g.fillEllipse (r.getRight() - 16.0f, r.getY() + 8.0f, 8.0f, 8.0f);
            g.setColour (pink.withAlpha (0.35f));
            g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 1.5f);
        }

        if (chord.dropped != 0)
        {
            juce::StringArray left;
            if (chord.dropped & (Theory::c9 | Theory::add9)) left.add ("9");
            if (chord.dropped & Theory::c11) left.add ("11");
            if (chord.dropped & Theory::six) left.add ("6");
            if (chord.dropped & Theory::c10) left.add ("10");
            g.setFont (font (10.0f));
            g.setColour ((lit ? juce::Colour (0xff2a1a05) : textDim).withAlpha (0.8f));
            g.drawText ("sin " + left.joinIntoString ("/"), r.reduced (10.0f, 8.0f).removeFromTop (14.0f), juce::Justification::topLeft, false);
        }
        auto t = r.reduced (10.0f, 8.0f);
        const auto dark = juce::Colour (0xff2a1a05);
        g.setColour (lit ? dark : text);
        g.setFont (font (juce::jmin (22.0f, w * 0.2f), true));
        g.drawText (Theory::chordName (chord, shownKey, shownScale), t.removeFromBottom (44.0f).removeFromTop (26.0f),
                    juce::Justification::bottomLeft, true);
        g.setFont (wide (9.5f, 0.2f, false));
        g.setColour (lit ? dark.withAlpha (0.7f) : textDim);
        const juce::String keyLabel = shownMode == 0 ? juce::String ("TECLA ") + white[d] : u8 ("NOTA ") + Theory::noteName (chord.root, shownKey, shownScale);
        g.drawText (Theory::roman (chord) + u8 ("  ·  ") + keyLabel, r.reduced (10.0f, 8.0f).removeFromBottom (14.0f),
                    juce::Justification::bottomLeft, false);
    }
}

void PadRow::mouseDown (const juce::MouseEvent& e)
{
    pressed = padAt (e.position);
    if (pressed >= 0) proc.uiPress (ChordsProcessor::Source::pad, pressed, 0.85f);
    repaint();
}

void PadRow::mouseUp (const juce::MouseEvent&)
{
    if (pressed >= 0) proc.uiRelease (ChordsProcessor::Source::pad, pressed);
    pressed = -1;
    repaint();
}

//==============================================================================
CardStrip::CardStrip (ChordsProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Clic: escuchar el acorde. Clic derecho: cambiarlo por otro (de la tonalidad, dominantes secundarias, prestados, disminuidos...)."));
}

bool CardStrip::refresh()
{
    const int step = anythingSounding (proc) ? proc.getPlayingStep() : -1;
    const int prog = proc.currentProgressionIndex();
    juce::String edits;
    for (int i = 0; i < 8; ++i) edits << proc.getCardEdit (i) << ",";
    if (step == shownStep && prog == shownProg && proc.getKey() == shownKey && proc.getScale() == shownScale
        && proc.getColours() == shownColours && proc.getTypeOverride() == shownType && edits == shownEdits) return false;
    shownEdits = edits;
    shownStep = step; shownProg = prog; shownKey = proc.getKey(); shownScale = proc.getScale();
    shownColours = proc.getColours(); shownType = proc.getTypeOverride();
    repaint();
    return true;
}

void CardStrip::paint (juce::Graphics& g)
{
    const auto& prog = proc.currentProgression();
    const int n = (int) prog.steps.size();
    const float gap = n > 4 ? 6.0f : 10.0f;
    const float w = (getWidth() - gap * (n - 1)) / (float) n;
    for (int i = 0; i < n; ++i)
    {
        auto r = juce::Rectangle<float> (i * (w + gap), 0.0f, w, (float) getHeight()).reduced (0.5f);
        const bool now = shownStep == i || pressed == i;
        g.setColour (screen);
        g.fillRoundedRectangle (r, 6.0f);
        if (now)
        {
            g.setColour (amber.withAlpha (0.18f));
            g.fillRoundedRectangle (r.expanded (2.0f), 8.0f);
        }
        g.setColour (now ? amber : edge);
        g.drawRoundedRectangle (r, 6.0f, now ? 1.6f : 1.0f);
        const auto chord = proc.chordForStep (i);
        g.setColour (now ? amber : text);
        g.setFont (font (n > 4 ? 22.0f : 28.0f, true));
        g.drawText (Theory::chordName (chord, shownKey, shownScale), r.withTrimmedBottom (r.getHeight() * 0.3f), juce::Justification::centred, true);
        g.setFont (wide (10.0f, 0.3f, false));
        g.setColour (textDim);
        g.drawText (Theory::roman (chord), r.withTrimmedTop (r.getHeight() * 0.6f).withTrimmedBottom (6.0f), juce::Justification::centred, false);
        if (proc.getCardEdit (i) != 0)
        {
            // pink dot: this chord was changed by you (right click to change it again)
            g.setColour (pink);
            g.fillEllipse (r.getRight() - 14.0f, r.getY() + 7.0f, 7.0f, 7.0f);
        }
    }
}

int CardStrip::cardAt (float x) const
{
    const int n = (int) proc.currentProgression().steps.size();
    return juce::jlimit (0, n - 1, (int) (x / (float) getWidth() * n));
}

void CardStrip::showReplaceMenu (int step)
{
    const int key = proc.getKey(), scale = proc.getScale();
    const int table = Theory::alternativeTable (scale);
    const int current = proc.getCardEdit (step);
    juce::PopupMenu menu;
    menu.addSectionHeader (juce::String::fromUTF8 ("CAMBIAR ACORDE ") + juce::String (step + 1));
    menu.addItem (1, juce::String::fromUTF8 ("Volver al original"), current != 0);
    menu.addSectionHeader ("De la tonalidad");
    for (int d = 0; d < 7; ++d)
    {
        const auto c = Theory::diatonic (key, scale, d, proc.getColours(), proc.getTypeOverride());
        menu.addItem (100 + d, Theory::chordName (c, key, scale) + "   " + Theory::roman (c), true, current == 1000 + d);
    }
    const auto& alts = Theory::alternatives (table);
    juce::String group;
    for (int i = 0; i < (int) alts.size(); ++i)
    {
        if (group != alts[(size_t) i].group) { group = alts[(size_t) i].group; menu.addSectionHeader (juce::String::fromUTF8 (alts[(size_t) i].group)); }
        const auto c = Theory::customChord (key, scale, alts[(size_t) i]);
        const int code = 2000 + table * 100 + i;
        menu.addItem (200 + i, Theory::chordName (c, key, scale) + "   " + juce::String::fromUTF8 (alts[(size_t) i].roman), true, current == code);
    }
    juce::Component::SafePointer<CardStrip> safe (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(),
        [safe, step, table] (int r)
        {
            if (safe == nullptr || r == 0) return;
            int code = 0;
            if (r >= 200) code = 2000 + table * 100 + (r - 200);
            else if (r >= 100) code = 1000 + (r - 100);
            safe->proc.setCardEdit (step, code);
            safe->refresh();
            safe->repaint();
        });
}

void CardStrip::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showReplaceMenu (cardAt (e.position.x)); return; }
    pressed = cardAt (e.position.x);
    proc.uiPress (ChordsProcessor::Source::card, pressed, 0.85f);
    repaint();
}

void CardStrip::mouseUp (const juce::MouseEvent&)
{
    if (pressed >= 0) proc.uiRelease (ChordsProcessor::Source::card, pressed);
    pressed = -1;
    repaint();
}

//==============================================================================
Piano::Piano (ChordsProcessor& p) : proc (p) {}

int Piano::getStartNote() const
{
    const int reg = juce::roundToInt (proc.apvts.getRawParameterValue ("register")->load());
    const int shift = (int) proc.apvts.state.getProperty ("pianoShift", 0);
    return juce::jlimit (0, 96, ((reg - 12) / 12) * 12 + shift * 12);
}

void Piano::shiftOctave (int delta)
{
    const int shift = juce::jlimit (-3, 3, (int) proc.apvts.state.getProperty ("pianoShift", 0) + delta);
    proc.apvts.state.setProperty ("pianoShift", shift, nullptr);
    refresh();
}

static bool isBlack (int note) { const int pc = note % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

juce::Rectangle<float> Piano::keyRect (int note, bool& black) const
{
    const int start = getStartNote();
    const float ww = getWidth() / 14.0f;
    int whiteIndex = 0;
    for (int n = start; n < note; ++n) if (! isBlack (n)) ++whiteIndex;
    black = isBlack (note);
    if (! black) return { whiteIndex * ww, 0.0f, ww - 2.0f, (float) getHeight() };
    return { whiteIndex * ww - ww * 0.32f, 0.0f, ww * 0.62f, getHeight() * 0.62f };
}

int Piano::noteAt (juce::Point<float> pt) const
{
    const int start = getStartNote();
    bool black = false;
    for (int n = start; n < start + 24; ++n)
        if (isBlack (n) && keyRect (n, black).contains (pt)) return n;
    for (int n = start; n < start + 24; ++n)
        if (! isBlack (n) && keyRect (n, black).contains (pt)) return n;
    return -1;
}

bool Piano::refresh()
{
    bool changed = getStartNote() != shownStart || proc.getBassNote() != shownBass;
    for (int n = 0; n < 128; ++n)
    {
        const bool on = proc.isChordNoteOn (n);
        if (on != shown[(size_t) n]) { shown[(size_t) n] = on; changed = true; }
    }
    if (changed) { shownStart = getStartNote(); shownBass = proc.getBassNote(); repaint(); }
    return changed;
}

void Piano::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0xff0a0908));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    const int start = shownStart >= 0 ? shownStart : getStartNote();
    int bassShown = -1;
    if (shownBass >= 0)
    {
        bassShown = shownBass;
        while (bassShown < start) bassShown += 12;
        while (bassShown >= start + 24) bassShown -= 12;
    }
    auto fillKey = [&] (int n, juce::Rectangle<float> r, bool black)
    {
        const bool chordOn = shown[(size_t) n] || pressed == n;
        const bool bassOn = n == bassShown;
        juce::ColourGradient grad;
        if (chordOn)      grad = juce::ColourGradient (juce::Colour (0xffffd08a), 0, r.getY(), amber, 0, r.getBottom(), false);
        else if (bassOn)  grad = juce::ColourGradient (juce::Colour (0xffa6dcf5), 0, r.getY(), bass, 0, r.getBottom(), false);
        else if (black)   grad = juce::ColourGradient (juce::Colour (0xff2b2825), 0, r.getY(), juce::Colour (0xff0b0a09), 0, r.getBottom(), false);
        else              grad = juce::ColourGradient (juce::Colour (0xfff4f1ea), 0, r.getY(), juce::Colour (0xffd9d4ca), 0, r.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (r, 3.0f);
        if (bassOn && chordOn)
        {
            g.setColour (bass);
            g.fillRoundedRectangle (r.withTop (r.getBottom() - (black ? 10.0f : 22.0f)).reduced (2.0f, 2.0f), 2.0f);
        }
    };
    bool black = false;
    for (int n = start; n < start + 24; ++n)
    {
        if (isBlack (n)) continue;
        auto r = keyRect (n, black);
        fillKey (n, r, false);
        if (n % 12 == 0)
        {
            g.setFont (font (10.0f));
            g.setColour (juce::Colour (0xff6b645b));
            g.drawText ("C" + juce::String (n / 12 - 2), r.removeFromBottom (16.0f), juce::Justification::centred, false);
        }
    }
    for (int n = start; n < start + 24; ++n)
        if (isBlack (n)) fillKey (n, keyRect (n, black), true);
}

void Piano::mouseDown (const juce::MouseEvent& e)
{
    pressed = noteAt (e.position);
    if (pressed >= 0) proc.uiPress (ChordsProcessor::Source::pianoKey, pressed, 0.85f);
    repaint();
}

void Piano::mouseUp (const juce::MouseEvent&)
{
    if (pressed >= 0) proc.uiRelease (ChordsProcessor::Source::pianoKey, pressed);
    pressed = -1;
    repaint();
}

//==============================================================================
DragTile::DragTile (ChordsProcessor& p, bool bassOnly) : proc (p), bass (bassOnly)
{
    setTooltip (bass ? u8 ("Arrastra el bajo de la progresión a una pista MIDI de tu DAW.")
                     : u8 ("Arrastra los acordes de la progresión a una pista MIDI de tu DAW. Clic: ver el archivo."));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (amber.withAlpha (isMouseOver() ? 0.14f : 0.06f));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (bass ? Look::bass : amber);
    g.drawRoundedRectangle (r, 6.0f, 1.6f);
    auto t = r.reduced (10.0f, 4.0f);
    g.setFont (wide (11.0f, 0.25f, true));
    g.drawText (bass ? u8 ("⤓ BAJO") : u8 ("⤓ ACORDES"), t.removeFromTop (t.getHeight() * 0.55f), juce::Justification::bottomLeft, false);
    g.setFont (font (10.5f));
    g.setColour (textDim);
    g.drawText ("arrastra a tu DAW", t, juce::Justification::topLeft, false);
}

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    const auto f = proc.writeProgressionMidi (bass);
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                [safe = juce::Component::SafePointer<DragTile> (this)] { if (safe) safe->dragging = false; });
}

void DragTile::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() < 6) proc.writeProgressionMidi (bass).revealToUser();
    dragging = false;
}

//==============================================================================
OutputMeter::OutputMeter (ChordsProcessor& p) : proc (p)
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
    auto r = getLocalBounds().toFloat();
    auto clip = r.removeFromRight (38.0f).reduced (3.0f, 5.0f);
    r.removeFromRight (6.0f);
    auto label = r.removeFromLeft (12.0f);
    auto scale = r.removeFromBottom (11.0f);
    const float barH = (r.getHeight() - 4.0f) / 2.0f;
    auto xOf = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float yellowAt = xOf (-6.0f), redAt = xOf (0.0f);
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX(), r.getY() + c * (barH + 4.0f), r.getWidth(), barH);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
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
        g.setFont (mono (9.0f));
        g.setColour (textDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (mono (8.0f));
    for (int db : { -48, -24, -12, 0 })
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
ChordsPage::ChordsPage (ChordsProcessor& p)
    : proc (p), s (p.apvts),
      key (s, "key", ""), scale (s, "scale", ""),
      chordLen (s, "chordLen", ""),
      cards (p), pads (p), piano (p),
      chordType (s, "chordType", "Tipo", u8 ("Auto: el acorde que corresponde a la tonalidad. O fuerza Mayor, Menor, Disminuido o Aumentado.")),
      registerKnob (s, "register", "Registro", u8 ("Qué tan agudos o graves suenan los acordes.")),
      strum (s, "strum", "Rasgueo", u8 ("Separa las notas del acorde como un rasgueo de guitarra (milisegundos).")),
      humanize (s, "humanize", "Humano", u8 ("Pequeñas variaciones de tiempo y fuerza, como un músico real.")),
      spread (s, "spread", "Apertura", u8 ("Cerrado: notas juntas. Abierto y Amplio: más separadas, suenan más grandes.")),
      bassMode (s, "bassMode", "Bajo"), bassOct (s, "bassOct", "Octava"),
      bassLevel (s, "bassLevel", "Nivel"),
      dragChords (p, false), dragBass (p, true),
      kbMode (s, "kbMode", "Teclado MIDI", u8 ("Teclas blancas = grados: C D E F G A B tocan los 7 acordes de la tonalidad (las negras añaden la 7ª). "
                                               "Nota real: cada nota toca el acorde de la tonalidad más cercano.")),
      arpMode (s, "arpMode", "Modo", u8 ("Orden de las notas. Acorde rítmico: el acorde entero repetido a tempo.")),
      arpRate (s, "arpRate", "Velocidad", u8 ("Cada cuánto suena una nota, siguiendo el tempo del DAW.")),
      arpOct (s, "arpOct", "Octavas", u8 ("Cuántas octavas recorre el arpegio.")),
      arpGate (s, "arpGate", u8 ("Duración"), u8 ("Notas cortas (staccato) o largas (ligadas).")),
      arpSwing (s, "arpSwing", "Swing", u8 ("Retrasa las notas de contratiempo para darle groove.")),
      rhyRate (s, "rhyRate", "Figura", u8 ("Cada cuánto se repite el acorde entero: redonda, blanca, negra, corchea, tresillo de corchea o semicorchea. Sigue el tempo del DAW."))
{
    for (auto* c : { &key, &scale }) addAndMakeVisible (c);
    key.box.setTooltip ("Tonalidad");
    scale.box.setTooltip (u8 ("Escala. Frigia y Menor armónica suenan muy bien en reggaetón y trap."));

    const auto names = Theory::genreNames();
    for (int g = 0; g < names.size(); ++g)
    {
        auto* b = genres.add (new juce::TextButton (names[g]));
        b->setRadioGroupId (101);
        b->onClick = [this, g] { proc.selectProgression (g, 0); };
        addAndMakeVisible (b);
    }
    prevProg.onClick = [this] { proc.selectProgression (juce::roundToInt (s.getRawParameterValue ("genre")->load()), juce::roundToInt (s.getRawParameterValue ("progIndex")->load()) - 1); };
    nextProg.onClick = [this] { proc.selectProgression (juce::roundToInt (s.getRawParameterValue ("genre")->load()), juce::roundToInt (s.getRawParameterValue ("progIndex")->load()) + 1); };
    randomProg.onClick = [this]
    {
        const int g = juce::Random::getSystemRandom().nextInt (Theory::numGenres);
        proc.selectProgression (g, juce::Random::getSystemRandom().nextInt (16));
    };
    randomProg.setTooltip (u8 ("Una progresión al azar de cualquier género."));
    for (auto* b : { &prevProg, &nextProg, &randomProg }) addAndMakeVisible (b);
    progName.setJustificationType (juce::Justification::centred);
    progName.setFont (wide (12.0f, 0.15f, true));
    progName.setColour (juce::Label::textColourId, amber);
    addAndMakeVisible (progName);
    autoAtt = std::make_unique<ButtonAttachment> (s, "autoPlay", autoPlay);
    autoPlay.setTooltip (u8 ("Cuando le das play al DAW, el plugin toca la progresión sola, a tempo."));
    addAndMakeVisible (autoPlay);
    chordLen.box.setTooltip (u8 ("Cuánto dura cada acorde cuando toca la progresión."));
    addAndMakeVisible (chordLen);

    addAndMakeVisible (cards);
    addAndMakeVisible (pads);
    addAndMakeVisible (piano);
    octDown.onClick = [this] { piano.shiftOctave (-1); };
    octUp.onClick   = [this] { piano.shiftOctave (1); };
    addAndMakeVisible (octDown);
    addAndMakeVisible (octUp);

    addAndMakeVisible (chordType);
    const char* ids[] = { "col7", "col9", "col11", "colSus2", "colSus4", "colAdd9", "col6", "col10" };
    const char* labels[] = { "7", "9", "11", "sus2", "sus4", "add9", "6", "10" };
    for (int i = 0; i < 8; ++i)
    {
        auto* b = colours.add (new juce::TextButton (labels[i]));
        b->setClickingTogglesState (true);
        b->setTooltip ((i == 7 ? u8 ("10: repite la 3ª del acorde (mayor o menor según la tonalidad) una octava arriba, como nota más aguda. Click: uno a la vez. Shift + click: combina varios.")
                             : u8 ("Color del acorde: añade notas (7ª, 9ª, 11ª, 6ª) o cambia la 3ª por la 2ª/4ª (sus). Click: uno a la vez. Shift + click: combina varios.")));
        colourAtts.add (new ButtonAttachment (s, ids[i], *b));
        b->onClick = [this, i, b]
        {
            // Normal click keeps only one colour on; shift + click combines several.
            if (! b->getToggleState() || juce::ModifierKeys::currentModifiers.isShiftDown()) return;
            static const char* allIds[] = { "col7", "col9", "col11", "colSus2", "colSus4", "colAdd9", "col6", "col10" };
            for (int j = 0; j < 8; ++j)
                if (j != i)
                    if (auto* prm = s.getParameter (allIds[j]); prm != nullptr && prm->getValue() > 0.5f)
                        prm->setValueNotifyingHost (0.0f);
        };
        addAndMakeVisible (b);
    }
    for (auto* c : { &registerKnob, &strum, &humanize }) addAndMakeVisible (c);
    addAndMakeVisible (spread);
    voiceAtt = std::make_unique<ButtonAttachment> (s, "voiceLead", voiceLead);
    voiceLead.setTooltip (u8 ("Conducción de voces: cada acorde elige la inversión más cercana al anterior, como un pianista."));
    addAndMakeVisible (voiceLead);
    for (auto* c : { &bassMode, &bassOct }) addAndMakeVisible (c);
    bassOnAtt = std::make_unique<ButtonAttachment> (s, "bassOn", bassOnButton);
    bassOnButton.setTooltip (u8 ("Prende o apaga el bajo sin perder cómo lo tienes configurado."));
    addAndMakeVisible (bassOnButton);
    addAndMakeVisible (bassLevel);
    addAndMakeVisible (dragChords);
    addAndMakeVisible (dragBass);
    addAndMakeVisible (kbMode);
    arpAtt = std::make_unique<ButtonAttachment> (s, "arpOn", arpOn);
    arpOn.setTooltip (u8 ("Arpegiador: toca las notas del acorde una por una, a tempo con el DAW. Con el DAW parado usa su último tempo. El bajo sigue sonando largo."));
    addAndMakeVisible (arpOn);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &arpMode, &arpRate, &arpOct, &arpGate, &arpSwing }) addAndMakeVisible (c);
    rhyAtt = std::make_unique<ButtonAttachment> (s, "rhyOn", rhyOn);
    rhyOn.setTooltip (u8 ("Ritmo: repite el acorde entero en la figura elegida, a tempo con el DAW. Si está prendido manda sobre el arpegiador."));
    addAndMakeVisible (rhyOn);
    addAndMakeVisible (rhyRate);
    updateProgressionUi();
}

void ChordsPage::updateProgressionUi()
{
    const int g = juce::roundToInt (s.getRawParameterValue ("genre")->load());
    const int pi = juce::roundToInt (s.getRawParameterValue ("progIndex")->load());
    for (int i = 0; i < genres.size(); ++i) genres[i]->setToggleState (i == g, juce::dontSendNotification);
    const auto list = Theory::progressionsForGenre (g);
    const int pos = list.empty() ? 0 : pi % (int) list.size();
    progName.setText (u8 ("Nº ") + juce::String (pos + 1) + u8 (" · ") + upper (juce::String::fromUTF8 (proc.currentProgression().name))
                      + (Theory::isHit (proc.currentProgression()) ? u8 ("  ★ HIT") : juce::String()),
                      juce::dontSendNotification);
    shownGenre = g; shownProg = pi;
}

void ChordsPage::refresh()
{
    const int g = juce::roundToInt (s.getRawParameterValue ("genre")->load());
    const int pi = juce::roundToInt (s.getRawParameterValue ("progIndex")->load());
    if (g != shownGenre || pi != shownProg) updateProgressionUi();
    cards.refresh();
    pads.refresh();
    piano.refresh();
}

void ChordsPage::paint (juce::Graphics& g)
{
    drawPanel (g, { 24, 8, 222, 100 }, "TONALIDAD");
    drawPanel (g, { 258, 8, 360, 100 }, "ESTILO");
    drawPanel (g, { 630, 8, 346, 100 }, u8 ("PROGRESIÓN"));
    drawPanel (g, { 24, 384, 676, 94 }, "ARPEGGIATOR");
    drawPanel (g, { 712, 384, 264, 94 }, "RITMO");
    drawPanel (g, { 24, 488, 262, 222 }, "COLOR");
    drawPanel (g, { 298, 488, 330, 222 }, "FORMA");
    drawPanel (g, { 640, 488, 156, 222 }, "BAJO");
    drawPanel (g, { 808, 488, 168, 222 }, "MIDI");

    const float ly = 272.0f;
    g.setFont (wide (9.5f, 0.25f, false));
    g.setColour (textDim);
    g.drawText (u8 ("TECLADO · 2 OCTAVAS"), juce::Rectangle<float> (24, ly, 300, 14), juce::Justification::centredLeft, false);
    g.setColour (amber);
    g.drawText (u8 ("■ ACORDE"), juce::Rectangle<float> (200, ly, 100, 14), juce::Justification::centredLeft, false);
    g.setColour (bass);
    g.drawText (u8 ("■ BAJO"), juce::Rectangle<float> (290, ly, 100, 14), juce::Justification::centredLeft, false);
    g.setColour (pink);
    g.drawText (u8 ("● SIGUIENTE SUGERIDO"), juce::Rectangle<float> (370, ly, 200, 14), juce::Justification::centredLeft, false);
    g.setColour (textDim);
    g.drawText ("OCTAVA", juce::Rectangle<float> (836, ly, 60, 14), juce::Justification::centredRight, false);
}

void ChordsPage::resized()
{
    key.setBounds (40, 44, 80, 30);
    scale.setBounds (126, 44, 106, 30);

    for (int i = 0; i < genres.size(); ++i)
        genres[i]->setBounds (272 + (i % 5) * 67, 40 + (i / 5) * 32, 64, 28);

    prevProg.setBounds (646, 40, 28, 28);
    progName.setBounds (676, 40, 196, 28);
    nextProg.setBounds (874, 40, 28, 28);
    randomProg.setBounds (906, 40, 56, 28);
    autoPlay.setBounds (646, 74, 190, 26);
    chordLen.setBounds (842, 74, 120, 26);

    cards.setBounds (24, 116, 952, 64);
    pads.setBounds (24, 188, 952, 78);
    octDown.setBounds (902, 270, 24, 18);
    octUp.setBounds (930, 270, 24, 18);
    piano.setBounds (24, 292, 952, 84);

    arpOn.setBounds (40, 428, 100, 30);
    arpMode.setBounds (150, 412, 150, 46);
    arpRate.setBounds (310, 412, 122, 46);
    arpOct.setBounds (442, 412, 84, 46);
    arpGate.setBounds (534, 388, 76, 86);
    arpSwing.setBounds (614, 388, 76, 86);
    rhyOn.setBounds (728, 428, 100, 30);
    rhyRate.setBounds (838, 412, 126, 46);

    const int y = 64;   // bottom row offset
    chordType.setBounds (40, 456 + y, 230, 44);
    for (int i = 0; i < colours.size(); ++i)
        colours[i]->setBounds (40 + (i % 4) * 58, 512 + y + (i / 4) * 40, 52, 32);

    registerKnob.setBounds (310, 452 + y, 76, 92);
    strum.setBounds (392, 452 + y, 76, 92);
    humanize.setBounds (474, 452 + y, 76, 92);
    spread.setBounds (314, 560 + y, 150, 44);
    voiceLead.setBounds (476, 574 + y, 140, 30);

    bassOnButton.setBounds (738, 428 + y, 50, 22);
    bassMode.setBounds (654, 456 + y, 128, 44);
    bassOct.setBounds (654, 506 + y, 128, 44);
    bassLevel.setBounds (676, 552 + y, 84, 88);

    dragChords.setBounds (822, 452 + y, 140, 52);
    dragBass.setBounds (822, 512 + y, 140, 52);
    kbMode.setBounds (822, 576 + y, 140, 44);
}

//==============================================================================
SoundPage::SoundPage (ChordsProcessor& p)
    : proc (p), s (p.apvts),
      engine (s, "engine", "", u8 ("Analógico: ondas y filtro. FM: campanas y pianos digitales. Piano eléctrico: tipo Rhodes/Wurli.")),
      wave1 (s, "wave1", "Wave 1"), wave2 (s, "wave2", "Wave 2"), osc2Oct (s, "osc2Oct", "Octave 2"), fmRatio (s, "fmRatio", "Ratio"),
      detune (s, "detune", "Detune"), oscMix (s, "oscMix", "Osc Mix"), sub (s, "sub", "Sub"), noise (s, "noise", "Noise"),
      fmIndex (s, "fmIndex", "Index", u8 ("Cuánto brillo/metal tiene el sonido FM.")), fmDecay (s, "fmDecay", "Decay"),
      fmFeedback (s, "fmFeedback", "Feedback"),
      epHard (s, "epHard", "Dureza", u8 ("Qué tan fuerte golpea el martillo: más dureza = más ataque y brillo.")),
      epBell (s, "epBell", "Campana", u8 ("El 'ding' metálico del ataque del piano eléctrico.")),
      cutoff (s, "cutoff", "Cutoff"), reso (s, "reso", "Reso"), filterEnv (s, "filterEnv", "Env Amt"),
      filA (s, "filA", "Attack"), filD (s, "filD", "Decay"), filS (s, "filS", "Sustain"), filR (s, "filR", "Release"),
      ampA (s, "ampA", "Attack"), ampD (s, "ampD", "Decay"), ampS (s, "ampS", "Sustain"), ampR (s, "ampR", "Release"),
      lfoRate (s, "lfoRate", "LFO Rate"), vibrato (s, "vibrato", "Vibrato"), lfoFilter (s, "lfoFilter", "LFO Filter"),
      tremolo (s, "tremolo", "Tremolo"), analog (s, "analog", "Analog", u8 ("Imperfección: cada nota se desafina un poco distinto, como un sinte viejo.")),
      velSens (s, "velSens", "Velocity", u8 ("Cuánto cambia el sonido según la fuerza con que tocas.")), width (s, "width", "Width"),
      chorusMix (s, "chorusMix", "Chorus"), chorusRate (s, "chorusRate", "Rate"), chorusDepth (s, "chorusDepth", "Depth"),
      tapeDrive (s, "tapeDrive", "Drive", u8 ("Saturación cálida de cinta.")), tapeWow (s, "tapeWow", "Wow", u8 ("El 'wow' de una cinta vieja: la afinación ondula suave.")),
      tone (s, "tone", "Tone"), delayMix (s, "delayMix", "Delay"), delayFb (s, "delayFb", "Feedback"),
      reverbMix (s, "reverbMix", "Reverb"), reverbSize (s, "reverbSize", "Size"),
      delayDiv (s, "delayDiv", "Time"), bassType (s, "bassType", "Sonido del bajo"),
      bassLevel (s, "bassLevel", "Nivel bajo"), volume (s, "volume", "Volume")
{
    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &engine, &wave1, &wave2, &osc2Oct, &fmRatio, &detune, &oscMix, &sub, &noise, &fmIndex, &fmDecay, &fmFeedback, &epHard, &epBell,
             &cutoff, &reso, &filterEnv, &filA, &filD, &filS, &filR, &ampA, &ampD, &ampS, &ampR,
             &lfoRate, &vibrato, &lfoFilter, &tremolo, &analog, &velSens, &width,
             &chorusMix, &chorusRate, &chorusDepth, &tapeDrive, &tapeWow, &tone, &delayMix, &delayFb, &reverbMix, &reverbSize,
             &delayDiv, &bassType, &bassLevel, &volume })
        addAndMakeVisible (c);
    refresh();
}

void SoundPage::refresh()
{
    const int e = juce::roundToInt (s.getRawParameterValue ("engine")->load());
    if (e == shownEngine) return;
    shownEngine = e;
    const bool va = e == Sound::analog, fm = e == Sound::fm, ep = e == Sound::epiano;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &wave1, &wave2, &osc2Oct, &sub, &noise }) c->setVisible (va);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &fmRatio, &fmIndex, &fmDecay, &fmFeedback }) c->setVisible (fm);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &epHard, &epBell }) c->setVisible (ep);
    detune.setVisible (! ep);
    oscMix.setVisible (! ep);
    resized();
    repaint();
}

void SoundPage::paint (juce::Graphics& g)
{
    drawPanel (g, { 24, 8, 392, 250 }, "ENGINE");
    drawPanel (g, { 428, 8, 330, 250 }, "FILTER");
    drawPanel (g, { 770, 8, 206, 250 }, "AMP");
    drawPanel (g, { 24, 270, 560, 150 }, "MODULATION");
    drawPanel (g, { 596, 270, 380, 150 }, "BAJO Y SALIDA");
    drawPanel (g, { 24, 432, 952, 282 }, "EFFECTS");

    g.setFont (wide (9.5f, 0.25f, false));
    g.setColour (textDim);
    g.drawText ("CHORUS", juce::Rectangle<float> (40, 500, 240, 14), juce::Justification::centred, false);
    g.drawText ("TAPE", juce::Rectangle<float> (290, 500, 240, 14), juce::Justification::centred, false);
    g.drawText ("DELAY", juce::Rectangle<float> (540, 500, 240, 14), juce::Justification::centred, false);
    g.drawText ("REVERB", juce::Rectangle<float> (790, 500, 170, 14), juce::Justification::centred, false);
    g.setColour (edge);
    for (float x : { 285.0f, 535.0f, 785.0f }) g.fillRect (x, 500.0f, 1.0f, 180.0f);

    g.setFont (font (10.5f));
    g.setColour (textDim);
    g.drawFittedText (u8 ("Ajusta las perillas y presiona GUARDAR (arriba) para crear tu propio sonido."),
                      juce::Rectangle<int> (612, 364, 146, 48), juce::Justification::topLeft, 3);
    g.drawText (u8 ("FILTER ENVELOPE"), juce::Rectangle<float> (444, 148, 300, 14), juce::Justification::centredLeft, false);
}

void SoundPage::resized()
{
    const int kw = 72, kh = 88;
    engine.setBounds (40, 48, 200, 32);
    // Engine-specific row(s)
    const int e = shownEngine;
    if (e == Sound::analog)
    {
        wave1.setBounds (40, 94, 110, 44); wave2.setBounds (156, 94, 110, 44); osc2Oct.setBounds (272, 94, 80, 44);
        detune.setBounds (40, 156, kw, kh); oscMix.setBounds (40 + kw, 156, kw, kh);
        sub.setBounds (40 + 2 * kw, 156, kw, kh); noise.setBounds (40 + 3 * kw, 156, kw, kh);
    }
    else if (e == Sound::fm)
    {
        fmRatio.setBounds (250, 40, 100, 44);
        fmIndex.setBounds (40, 96, kw, kh); fmDecay.setBounds (40 + kw, 96, kw, kh); fmFeedback.setBounds (40 + 2 * kw, 96, kw, kh);
        detune.setBounds (40 + 3 * kw, 96, kw, kh); oscMix.setBounds (40 + 4 * kw, 96, kw, kh);
    }
    else
    {
        epHard.setBounds (40, 96, kw, kh); epBell.setBounds (40 + kw, 96, kw, kh);
    }

    cutoff.setBounds (444, 40, kw, kh); reso.setBounds (444 + kw, 40, kw, kh); filterEnv.setBounds (444 + 2 * kw, 40, kw, kh);
    filA.setBounds (444, 164, kw, kh); filD.setBounds (444 + kw, 164, kw, kh); filS.setBounds (444 + 2 * kw, 164, kw, kh); filR.setBounds (444 + 3 * kw, 164, kw, kh);

    ampA.setBounds (790, 40, kw, kh); ampD.setBounds (790 + 90, 40, kw, kh);
    ampS.setBounds (790, 150, kw, kh); ampR.setBounds (790 + 90, 150, kw, kh);

    int x = 40;
    for (auto* k : { &lfoRate, &vibrato, &lfoFilter, &tremolo, &analog, &velSens, &width }) { k->setBounds (x, 304, kw, kh); x += 76; }

    bassType.setBounds (612, 316, 130, 44);
    bassLevel.setBounds (764, 304, kw, kh);
    volume.setBounds (848, 304, kw, kh);

    chorusMix.setBounds (46, 540, kw, kh); chorusRate.setBounds (46 + 78, 540, kw, kh); chorusDepth.setBounds (46 + 156, 540, kw, kh);
    tapeDrive.setBounds (296, 540, kw, kh); tapeWow.setBounds (296 + 78, 540, kw, kh); tone.setBounds (296 + 156, 540, kw, kh);
    delayMix.setBounds (546, 540, kw, kh); delayFb.setBounds (546 + 78, 540, kw, kh); delayDiv.setBounds (546 + 156, 560, 76, 44);
    reverbMix.setBounds (800, 540, kw, kh); reverbSize.setBounds (800 + 80, 540, kw, kh);
}

//==============================================================================
void ArrowButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    juce::TextButton::paintButton (g, over, down);
    const bool redo = ! this->redo;   // the arc below is drawn mirrored
    auto r = getLocalBounds().toFloat().reduced (7.0f);
    const float cx = r.getCentreX(), cy = r.getCentreY() + 1.5f, rad = r.getWidth() * 0.42f;
    juce::Path arc;
    // Curved arrow: an arc opening upwards, with the head on the left (undo) or right (redo).
    arc.addCentredArc (cx, cy, rad, rad, 0.0f, redo ? -2.2f : 2.2f, redo ? 0.9f : -0.9f, true);
    const auto col = isEnabled() ? (over ? amberHi : amber) : textDim.withAlpha (0.4f);
    g.setColour (col);
    g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const auto tip = arc.getPointAlongPath (0.0f);
    const float dir = redo ? 1.0f : -1.0f;
    juce::Path head;
    head.addTriangle (tip.x - dir * 4.5f, tip.y - 1.0f, tip.x + dir * 2.5f, tip.y - 4.5f, tip.x + dir * 1.5f, tip.y + 3.5f);
    g.fillPath (head);
}

MainPanel::MainPanel (ChordsProcessor& p)
    : proc (p), masterVolume (p.apvts, "volume", "Volumen", u8 ("Volumen general del plugin (se guarda con cada sonido). Doble clic: 0 dB.")),
      meter (p), chordsPage (p), soundPage (p)
{
    masterVolume.slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    masterVolume.slider.setPopupDisplayEnabled (true, true, this);
    addAndMakeVisible (masterVolume);
    logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    for (auto* b : { &tabChords, &tabSound })
    {
        b->setRadioGroupId (202);
        addAndMakeVisible (b);
    }
    tabChords.onClick = [this] { showPage (false); };
    tabSound.onClick  = [this] { showPage (true); };

    presetBox.setTooltip (u8 ("Sonidos: 50 de fábrica y los que tú guardes."));
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0) proc.loadPreset (id - 1);
        shownPreset = proc.getPresetName();
    };
    prevPreset.onClick = [this] { const int n = proc.presetNames().size(); proc.loadPreset ((juce::jmax (0, proc.getPresetIndex()) - 1 + n) % n); };
    nextPreset.onClick = [this] { const int n = proc.presetNames().size(); proc.loadPreset ((proc.getPresetIndex() + 1) % n); };
    savePresetButton.setTooltip (u8 ("Guarda el sonido actual con tu propio nombre (en Música/LACH Chords/Presets)."));
    savePresetButton.onClick = [this] { savePreset(); };
    undoButton.setTooltip (u8 ("Deshacer el último cambio."));
    redoButton.setTooltip (u8 ("Rehacer lo que deshiciste."));
    undoButton.onClick = [this] { proc.apvts.copyState(); proc.undoManager.undo(); proc.undoManager.beginNewTransaction(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); proc.undoManager.beginNewTransaction(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBox, &prevPreset, &nextPreset, &savePresetButton, &undoButton, &redoButton, &meter })
        addAndMakeVisible (c);
    addAndMakeVisible (chordsPage);
    addChildComponent (soundPage);
    help.setContent (chordsHelp(), amber);
    addAndMakeVisible (help);
    refreshPresetMenu();
    showPage (false);
    startTimerHz (30);
}

MainPanel::~MainPanel() { stopTimer(); }

void MainPanel::showPage (bool sound)
{
    tabChords.setToggleState (! sound, juce::dontSendNotification);
    tabSound.setToggleState (sound, juce::dontSendNotification);
    chordsPage.setVisible (! sound);
    soundPage.setVisible (sound);
}

void MainPanel::refreshPresetMenu()
{
    presetBox.clear (juce::dontSendNotification);
    const auto& fac = Presets::factory();
    juce::String cat;
    for (int i = 0; i < (int) fac.size(); ++i)
    {
        if (fac[(size_t) i].category != cat) { cat = fac[(size_t) i].category; presetBox.addSectionHeading (upper (cat)); }
        presetBox.addItem (fac[(size_t) i].name, i + 1);
    }
    const auto names = proc.presetNames();
    if (names.size() > (int) fac.size())
    {
        presetBox.addSectionHeading ("MIS SONIDOS");
        for (int i = (int) fac.size(); i < names.size(); ++i) presetBox.addItem (names[i], i + 1);
    }
    presetBox.setSelectedId (proc.getPresetIndex() + 1, juce::dontSendNotification);
    shownPreset = proc.getPresetName();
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
        if (result == 1 && safe != nullptr)
        {
            safe->proc.saveUserPreset (w->getTextEditorContents ("name"));
            safe->refreshPresetMenu();
        }
    }), true);
}

void MainPanel::timerCallback()
{
    meter.refresh();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    if (chordsPage.isVisible()) chordsPage.refresh();
    soundPage.refresh();
    if (proc.getPresetName() != shownPreset)
    {
        if (proc.getPresetIndex() < 0) refreshPresetMenu();
        presetBox.setSelectedId (proc.getPresetIndex() + 1, juce::dontSendNotification);
        shownPreset = proc.getPresetName();
    }
}

void MainPanel::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (bgTop, 300.0f, 0.0f, bgBottom, 500.0f, (float) getHeight(), true));
    g.fillAll();
    if (logo.isValid())
    {
        const float h = 34.0f, w = h * logo.getWidth() / (float) logo.getHeight();
        g.drawImage (logo, juce::Rectangle<float> (24.0f, 18.0f, w, h), juce::RectanglePlacement::centred);
        g.setColour (edge);
        g.fillRect (24.0f + w + 12.0f, 18.0f, 1.0f, 34.0f);
        g.setFont (wide (24.0f, 0.3f, true));
        g.setGradientFill (juce::ColourGradient (amber, 24.0f + w + 24.0f, 0.0f, pink, 24.0f + w + 190.0f, 0.0f, false));
        g.drawText ("CHORDS", juce::Rectangle<float> (24.0f + w + 24.0f, 16.0f, 170.0f, 38.0f), juce::Justification::centredLeft, false);
    }
}

void MainPanel::resized()
{
    tabChords.setBounds (300, 22, 84, 28);
    tabSound.setBounds (388, 22, 84, 28);
    undoButton.setBounds (480, 22, 28, 28);
    redoButton.setBounds (510, 22, 28, 28);
    prevPreset.setBounds (546, 22, 22, 28);
    presetBox.setBounds (570, 22, 132, 28);
    nextPreset.setBounds (704, 22, 22, 28);
    savePresetButton.setBounds (730, 22, 60, 28);
    masterVolume.setBounds (794, 4, 58, 60);
    meter.setBounds (856, 16, 120, 42);
    chordsPage.setBounds (0, 66, getWidth(), getHeight() - 66);
    if (logo.isValid())
    {
        // Help hotspot over "CHORDS" (drawn in paint), stopping before the ACORDES tab (x 300).
        const float x = 24.0f + 34.0f * logo.getWidth() / (float) logo.getHeight() + 24.0f;
        const float w = lach::textWidth (wide (24.0f, 0.3f, true), "CHORDS");
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 17.0f, juce::jmin (w + 16.0f, 298.0f - x), 36.0f).toNearestInt());
        help.setBadgeSize (13.0f);
    }
    soundPage.setBounds (0, 66, getWidth(), getHeight() - 66);
}

//==============================================================================
ChordsEditor::ChordsEditor (ChordsProcessor& p) : AudioProcessorEditor (p), proc (p), panel (p)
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

ChordsEditor::~ChordsEditor()
{
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void ChordsEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
