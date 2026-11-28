#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Neon;

namespace
{
    using Stage = VoxSyncProcessor::Stage;

    // Colours of the three voices on the screen.
    const juce::Colour guideColour   = blue;
    const juce::Colour alignedColour = cyan;
    const juce::Colour dubColour     = indigo;

    /** Screen level in dB: 0 at -60 dB, 1 at 0 dB. */
    float levelOf (float v) noexcept
    {
        const float db = juce::Decibels::gainToDecibels (std::abs (v), -60.0f);
        return (db + 60.0f) / 60.0f;
    }

    juce::String timeString (double seconds)
    {
        const int s = juce::jmax (0, (int) seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }

    bool blinkPhase() { return (juce::Time::getMillisecondCounter() / 400) % 2 == 0; }

    /** Segmented level meter. */
    void drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float level, juce::Colour c)
    {
        const int segs = 18;
        const float gap = 2.0f, w = (r.getWidth() - gap * (segs - 1)) / segs;
        for (int i = 0; i < segs; ++i)
        {
            const bool lit = (float) i / segs < level;
            auto s = juce::Rectangle<float> (r.getX() + (float) i * (w + gap), r.getY(), w, r.getHeight());
            g.setColour (lit ? c : line.withAlpha (0.35f));
            g.fillRect (s);
            if (lit)
            {
                g.setColour (c.withAlpha (0.25f));
                g.fillRect (s.expanded (1.0f, 2.0f));
            }
        }
    }
}

//==============================================================================
LabelledKnob::LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                            const juce::String& t, const juce::String& tooltip, juce::Colour accent)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTooltip (tooltip);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setColour (juce::Slider::textBoxTextColourId, accent.interpolatedWith (ice, 0.5f));
    slider.setColour (juce::Slider::textBoxOutlineColourId, line.withAlpha (0.7f));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff020812));
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    slider.setDoubleClickReturnValue (true, state.getParameterRange (paramId).convertFrom0to1 (
                                                state.getParameter (paramId)->getDefaultValue()));
}

void LabelledKnob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (18)); }

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (textDim);
    g.setFont (wide (10.5f, 0.22f));
    g.drawText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
}

//==============================================================================
void VoxScreen::update()
{
    const auto st = proc.getStage();
    const auto len = proc.getCaptureLength();
    const auto pos = proc.getPlayPosition();
    const auto gen = proc.getRenderGeneration();
    const bool b = blinkPhase();

    if (gen != generation || len != shownLength || st == Stage::capturing)
    {
        proc.copyPeaks (guide, dub, aligned);
        generation = gen;
    }
    if (len != shownLength || pos != shownPos || st != shownStage || b != blink || st == Stage::capturing)
    {
        shownLength = len; shownPos = pos; shownStage = st; blink = b;
        repaint();
    }
}

void VoxScreen::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    auto frame = chamfered (bounds.reduced (1.0f), 20.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff06142c), 0, bounds.getY(),
                                             juce::Colour (0xff020610), 0, bounds.getBottom(), false));
    g.fillPath (frame);

    g.saveState();
    g.reduceClipRegion (frame);
    drawGrid (g, bounds, 24.0f, 0.045f);
    // Faint scanlines.
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    for (float y = bounds.getY(); y < bounds.getBottom(); y += 3.0f)
        g.drawHorizontalLine ((int) y, bounds.getX(), bounds.getRight());
    g.restoreState();

    g.setColour (line);
    g.strokePath (frame, juce::PathStrokeType (1.0f));
    {
        juce::Path corners;
        const auto r = bounds.reduced (1.0f);
        corners.startNewSubPath (r.getX(), r.getY() + 60.0f);
        corners.lineTo (r.getX(), r.getY() + 20.0f);
        corners.lineTo (r.getX() + 20.0f, r.getY());
        corners.lineTo (r.getX() + 90.0f, r.getY());
        corners.startNewSubPath (r.getRight(), r.getBottom() - 60.0f);
        corners.lineTo (r.getRight(), r.getBottom() - 20.0f);
        corners.lineTo (r.getRight() - 20.0f, r.getBottom());
        corners.lineTo (r.getRight() - 90.0f, r.getBottom());
        drawGlowPath (g, corners, cyan, 1.5f);
    }

    const double sr = juce::jmax (1.0, proc.getSampleRateUsed());
    const auto len = proc.getCaptureLength();
    const int numPeaks = (int) guide.size();
    const auto stage = proc.getStage();

    auto inner = bounds.reduced (22.0f, 14.0f);
    auto ruler = inner.removeFromBottom (16.0f);
    auto topLane = inner.removeFromTop (inner.getHeight() * 0.5f).reduced (0.0f, 5.0f);
    auto bottomLane = inner.reduced (0.0f, 5.0f);

    for (auto lane : { topLane, bottomLane })
    {
        g.setColour (cyan.withAlpha (0.12f));
        g.drawHorizontalLine ((int) lane.getCentreY(), lane.getX(), lane.getRight());
    }

    if (proc.isGuideRole())
    {
        // GUIA mode: show what has been recorded of the guide so far.
        g.setColour (text);
        g.setFont (wide (13.0f, 0.3f));
        g.drawText (juce::String::fromUTF8 ("ESTA PISTA ES LA GUÍA"), bottomLane.withTrimmedTop (bottomLane.getHeight() * 0.25f).removeFromTop (22.0f),
                    juce::Justification::centred, false);
        g.setColour (textDim);
        g.setFont (font (14.0f));
        g.drawText (juce::String::fromUTF8 ("Las pistas con Pimp My Background en modo DOBLE la usan solas. No hace falta Sidechain."),
                    bottomLane.withTrimmedTop (bottomLane.getHeight() * 0.25f + 26.0f).removeFromTop (22.0f),
                    juce::Justification::centred, false);
        if (numPeaks > 0 && len > 0)
        {
            const float mid = topLane.getCentreY(), half = topLane.getHeight() * 0.48f, width = topLane.getWidth();
            juce::Path top;
            juce::Path shape;
            shape.startNewSubPath (topLane.getX(), mid);
            std::vector<float> lv ((size_t) width);
            for (int x = 0; x < (int) width; ++x)
            {
                const int a = (int) ((double) x / width * numPeaks);
                const int b2 = juce::jmax (a + 1, (int) ((double) (x + 1) / width * numPeaks));
                float p = 0.0f;
                for (int i = a; i < b2 && i < numPeaks; ++i) p = juce::jmax (p, guide[(size_t) i]);
                lv[(size_t) x] = levelOf (p) * half;
                shape.lineTo (topLane.getX() + (float) x, mid - lv[(size_t) x]);
                if (x == 0) top.startNewSubPath (topLane.getX(), mid - lv[0]); else top.lineTo (topLane.getX() + (float) x, mid - lv[(size_t) x]);
            }
            for (int x = (int) width - 1; x >= 0; --x) shape.lineTo (topLane.getX() + (float) x, mid + lv[(size_t) x]);
            shape.closeSubPath();
            g.setGradientFill (juce::ColourGradient (guideColour.withAlpha (0.6f), 0, mid - half, guideColour.withAlpha (0.15f), 0, mid, true));
            g.fillPath (shape);
            drawGlowPath (g, top, cyan, 1.0f);
        }
        g.setColour (cyan);
        g.setFont (wide (10.0f, 0.2f));
        g.drawText (juce::String::fromUTF8 ("GUÍA GRABADA  ") + timeString (proc.getGuideRecordedSeconds()),
                    topLane.withHeight (16.0f).translated (6.0f, 2.0f), juce::Justification::centredLeft, false);
        return;
    }

    if (numPeaks == 0 || len <= 0)
    {
        // Instructions, as a HUD card.
        auto card = bounds.withSizeKeepingCentre (560.0f, 128.0f);
        g.setColour (juce::Colour (0xff030a18).withAlpha (0.85f));
        g.fillPath (chamfered (card, 12.0f));
        g.setColour (line);
        g.strokePath (chamfered (card, 12.0f), juce::PathStrokeType (1.0f));

        const juce::String steps[] = {
            juce::String::fromUTF8 ("En la pista de la VOZ GUÍA pon este plugin en modo GUÍA"),
            juce::String::fromUTF8 ("En esta pista (el doble) deja DOBLE y pulsa CAPTURAR"),
            juce::String::fromUTF8 ("Dale PLAY a toda la canción y al final STOP") };
        auto rows = card.reduced (28.0f, 18.0f);
        const float rowH = rows.getHeight() / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            auto row = rows.removeFromTop (rowH);
            auto num = row.removeFromLeft (30.0f).withSizeKeepingCentre (22.0f, 22.0f);
            g.setColour (cyan.withAlpha (0.12f));
            g.fillPath (chamfered (num, 5.0f));
            g.setColour (cyan);
            g.strokePath (chamfered (num, 5.0f), juce::PathStrokeType (1.0f));
            g.setFont (mono (12.0f));
            g.drawText (juce::String (i + 1), num, juce::Justification::centred, false);
            g.setColour (text);
            g.setFont (font (15.0f));
            g.drawText (steps[i], row.withTrimmedLeft (10.0f), juce::Justification::centredLeft, false);
        }
        if (stage == Stage::armed && blink)
        {
            g.setColour (alert);
            g.setFont (wide (12.0f, 0.3f));
            g.drawText ("ESPERANDO PLAY", bounds.withTrimmedTop (bounds.getHeight() - 40.0f),
                        juce::Justification::centred, false);
        }
        return;
    }

    const float width = topLane.getWidth();
    auto levelAt = [&] (const std::vector<float>& src, int x) -> float
    {
        const int a = (int) ((double) x / width * numPeaks);
        const int b = juce::jmax (a + 1, (int) ((double) (x + 1) / width * numPeaks));
        float p = 0.0f;
        for (int i = a; i < b && i < (int) src.size(); ++i) p = juce::jmax (p, src[(size_t) i]);
        return levelOf (p);
    };

    auto drawFilled = [&] (const std::vector<float>& src, juce::Rectangle<float> lane, juce::Colour c)
    {
        const float mid = lane.getCentreY(), half = lane.getHeight() * 0.48f;
        juce::Path shape;
        shape.startNewSubPath (lane.getX(), mid);
        for (int x = 0; x < (int) width; ++x) shape.lineTo (lane.getX() + (float) x, mid - levelAt (src, x) * half);
        for (int x = (int) width - 1; x >= 0; --x) shape.lineTo (lane.getX() + (float) x, mid + levelAt (src, x) * half);
        shape.closeSubPath();
        g.setGradientFill (juce::ColourGradient (c.withAlpha (0.55f), 0, mid - half, c.withAlpha (0.15f), 0, mid, true));
        g.fillPath (shape);
    };

    auto drawLine = [&] (const std::vector<float>& src, juce::Rectangle<float> lane, juce::Colour c, float t, bool glow)
    {
        if (src.empty()) return;
        const float mid = lane.getCentreY(), half = lane.getHeight() * 0.48f;
        juce::Path top, bottom;
        for (int x = 0; x < (int) width; ++x)
        {
            const float h = levelAt (src, x) * half;
            const float px = lane.getX() + (float) x + 0.5f;
            if (x == 0) { top.startNewSubPath (px, mid - h); bottom.startNewSubPath (px, mid + h); }
            else        { top.lineTo (px, mid - h);          bottom.lineTo (px, mid + h); }
        }
        if (glow) { drawGlowPath (g, top, c, t); drawGlowPath (g, bottom, c, t); }
        else
        {
            g.setColour (c);
            g.strokePath (top, juce::PathStrokeType (t));
            g.strokePath (bottom, juce::PathStrokeType (t));
        }
    };

    g.saveState();
    g.reduceClipRegion (frame);

    // Top: guide (blue) with the aligned voice (glowing cyan) on top. Bottom: the voice as sung.
    drawFilled (guide, topLane, guideColour);
    drawLine (aligned, topLane, alignedColour, 1.3f, true);
    drawFilled (dub, bottomLane, dubColour);
    drawLine (guide, bottomLane, guideColour.withAlpha (0.7f), 1.0f, false);

    // Time ruler.
    const double seconds = (double) len / sr;
    const double step = seconds > 120 ? 20.0 : seconds > 40 ? 10.0 : seconds > 12 ? 2.0 : 1.0;
    g.setFont (mono (10.0f));
    for (double s = 0.0; s <= seconds - step * 0.4; s += step)
    {
        const float x = ruler.getX() + (float) (s / seconds) * width;
        g.setColour (cyan.withAlpha (0.35f));
        g.drawVerticalLine ((int) x, ruler.getY(), ruler.getY() + 5.0f);
        g.setColour (textDim);
        g.drawText (timeString (s), juce::Rectangle<float> (x + 3.0f, ruler.getY(), 44.0f, ruler.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    // Song position: a bright scan line.
    const auto rel = proc.getPlayPosition() - proc.getCaptureOrigin();
    if (rel >= 0 && rel <= len)
    {
        const float x = topLane.getX() + (float) ((double) rel / (double) len) * width;
        g.setGradientFill (juce::ColourGradient (ice.withAlpha (0.0f), x - 18.0f, 0, ice.withAlpha (0.12f), x, 0, false));
        g.fillRect (x - 18.0f, topLane.getY(), 18.0f, bottomLane.getBottom() - topLane.getY());
        g.setColour (ice);
        g.fillRect (x - 0.75f, topLane.getY(), 1.5f, bottomLane.getBottom() - topLane.getY());
    }
    g.restoreState();

    // Lane tags.
    auto tag = [&g] (juce::Rectangle<float> lane, std::initializer_list<std::pair<juce::String, juce::Colour>> items)
    {
        auto r = juce::Rectangle<float> (lane.getX() + 4.0f, lane.getY() + 2.0f, 420.0f, 16.0f);
        g.setFont (wide (10.0f, 0.18f));
        float w = 14.0f;
        for (auto& it : items) w += juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), it.first) + 28.0f;
        auto box = r.withWidth (w);
        g.setColour (juce::Colour (0xff030a18).withAlpha (0.85f));
        g.fillPath (chamfered (box, 5.0f));
        g.setColour (line);
        g.strokePath (chamfered (box, 5.0f), juce::PathStrokeType (1.0f));
        r.removeFromLeft (8.0f);
        for (auto& it : items)
        {
            g.setColour (it.second);
            g.fillEllipse (r.removeFromLeft (8.0f).withSizeKeepingCentre (6.0f, 6.0f));
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), it.first) + 20.0f;
            g.drawText (" " + it.first, r.removeFromLeft (tw), juce::Justification::centredLeft, false);
        }
    };
    tag (topLane, { { juce::String::fromUTF8 ("GUÍA"), guideColour }, { "VOZ ALINEADA", alignedColour } });
    tag (bottomLane, { { "VOZ ORIGINAL", dubColour }, { juce::String::fromUTF8 ("GUÍA"), guideColour } });

    if (stage == Stage::capturing)
    {
        auto rec = juce::Rectangle<float> (bounds.getRight() - 120.0f, bounds.getY() + 14.0f, 96.0f, 18.0f);
        g.setColour (alert.withAlpha (blink ? 1.0f : 0.35f));
        g.fillEllipse (rec.removeFromLeft (10.0f).withSizeKeepingCentre (8.0f, 8.0f));
        g.setFont (wide (10.5f, 0.25f));
        g.drawText (" GRABANDO", rec, juce::Justification::centredLeft, false);
    }
    else if (stage == Stage::analysing)
    {
        g.setColour (juce::Colour (0xff020610).withAlpha (0.6f));
        g.fillPath (frame);
        // Spinning arc.
        const auto c = bounds.getCentre().translated (0.0f, -14.0f);
        const float ang = (float) (juce::Time::getMillisecondCounter() % 1200) / 1200.0f * juce::MathConstants<float>::twoPi;
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, 20.0f, 20.0f, 0.0f, ang, ang + 4.2f, true);
        drawGlowPath (g, arc, cyan, 2.0f);
        g.setColour (cyan);
        g.setFont (wide (14.0f, 0.4f));
        g.drawText ("ALINEANDO", bounds.withTrimmedTop (bounds.getHeight() * 0.5f + 16.0f).removeFromTop (24.0f),
                    juce::Justification::centred, false);
    }
}

//==============================================================================
DragTile::DragTile (VoxSyncProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Arrastra esto a una pista de audio de Ableton y suéltalo en el compás 1: "
                                        "es la voz alineada ya grabada en un WAV. Clic: la muestra en Finder."));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragTile::update()
{
    const bool r = proc.isExportReady() && proc.getStage() == Stage::ready;
    if (r != ready) { ready = r; repaint(); }
}

void DragTile::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    auto shape = chamfered (r, 10.0f);
    const auto c = ready ? cyan : textDim.withAlpha (0.45f);
    g.setColour (c.withAlpha (ready ? 0.10f : 0.03f));
    g.fillPath (shape);
    if (ready) drawGlowPath (g, shape, cyan, 1.0f);
    else
    {
        juce::Path dashed;
        const float dashes[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, shape, dashes, 2);
        g.setColour (c);
        g.fillPath (dashed);
    }

    // Arrow-out icon.
    auto icon = r.removeFromLeft (46.0f).withSizeKeepingCentre (22.0f, 22.0f);
    juce::Path arrow;
    arrow.startNewSubPath (icon.getCentreX(), icon.getY());
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 6.0f);
    arrow.startNewSubPath (icon.getCentreX() - 6.0f, icon.getBottom() - 12.0f);
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 6.0f);
    arrow.lineTo (icon.getCentreX() + 6.0f, icon.getBottom() - 12.0f);
    arrow.startNewSubPath (icon.getX(), icon.getBottom());
    arrow.lineTo (icon.getRight(), icon.getBottom());
    g.setColour (c);
    g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setFont (wide (11.0f, 0.2f));
    g.drawText (ready ? "ARRASTRA LA VOZ" : "VOZ ALINEADA", r.removeFromTop (r.getHeight() * 0.55f),
                juce::Justification::bottomLeft, false);
    g.setFont (font (10.5f));
    g.setColour (c.withAlpha (0.75f));
    g.drawText (ready ? "a tu proyecto (WAV)" : "aparece al alinear", r, juce::Justification::topLeft, false);
}

void DragTile::mouseDown (const juce::MouseEvent&) { dragged = false; }

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! ready || dragged || e.getDistanceFromDragStart() < 6) return;
    dragged = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ proc.getExportFile().getFullPathName() }, false, this);
}

void DragTile::mouseUp (const juce::MouseEvent&)
{
    if (ready && ! dragged) proc.getExportFile().revealToUser();
}

//==============================================================================
VoxSyncEditor::VoxSyncEditor (VoxSyncProcessor& p)
    : AudioProcessorEditor (p), proc (p), screen (p), dragTile (p),
      strength (p.apvts, "strength", "FUERZA",
                juce::String::fromUTF8 ("Cuánto se acerca la voz a la guía. 100 %: igualita. 70-90 %: más natural, conserva un poco de tu interpretación."),
                cyan),
      flex (p.apvts, "flex", "FLEXIBILIDAD",
            juce::String::fromUTF8 ("Alto: sigue cada detalle de la guía (sílabas, consonantes). Bajo: solo mueve las palabras enteras, suena más natural."),
            indigo),
      output (p.apvts, "output", "VOLUMEN", "Volumen final del plugin.", blue)
{
    setLookAndFeel (&lnf);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    captureButton.setTooltip (juce::String::fromUTF8 ("Prepara la grabación: al darle PLAY el plugin graba la guía y tu voz. Al darle STOP las alinea."));
    alignButton.setTooltip (juce::String::fromUTF8 ("Vuelve a analizar lo que ya está grabado."));
    clearButton.setTooltip (juce::String::fromUTF8 ("Borra la captura. La pista vuelve a sonar como siempre."));
    listen.setTooltip (juce::String::fromUTF8 ("Encendido: escuchas la voz alineada. Apagado: escuchas tu voz original para comparar."));

    captureButton.setColour (juce::TextButton::buttonOnColourId, cyan);
    alignButton.setColour (juce::TextButton::buttonOnColourId, blue);
    clearButton.setColour (juce::TextButton::buttonOnColourId, indigo);

    captureButton.onClick = [this]
    {
        const auto st = proc.getStage();
        if (st == Stage::armed || st == Stage::capturing) proc.stopCapture();
        else proc.startCapture();
        timerCallback();
    };
    alignButton.onClick = [this] { proc.realign(); timerCallback(); };
    clearButton.onClick = [this] { proc.clearAll(); timerCallback(); };
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "listen", listen);

    roleParameter = p.apvts.getParameter ("role");
    roleDub.setColour (juce::TextButton::buttonOnColourId, cyan);
    roleGuide.setColour (juce::TextButton::buttonOnColourId, cyan);
    roleDub.setTooltip (juce::String::fromUTF8 ("DOBLE: esta pista se alinea con la guía."));
    roleGuide.setTooltip (juce::String::fromUTF8 ("GUÍA: esta es la voz principal. Las pistas en modo DOBLE la siguen, sin Sidechain."));
    auto setRole = [this] (float v)
    {
        if (roleParameter == nullptr) return;
        roleParameter->beginChangeGesture();
        roleParameter->setValueNotifyingHost (v);
        roleParameter->endChangeGesture();
        proc.runBackgroundNow();
        timerCallback();
        repaint();
    };
    roleDub.onClick = [setRole] { setRole (0.0f); };
    roleGuide.onClick = [setRole] { setRole (1.0f); };
    addAndMakeVisible (roleDub);
    addAndMakeVisible (roleGuide);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &captureButton, &alignButton, &clearButton, &listen, &strength, &flex, &output })
        addAndMakeVisible (c);

    setSize (940, 620);
    startTimerHz (30);
}

VoxSyncEditor::~VoxSyncEditor() { setLookAndFeel (nullptr); }

juce::String VoxSyncEditor::statusText() const
{
    const double sr = juce::jmax (1.0, proc.getSampleRateUsed());
    const auto secs = (double) proc.getCaptureLength() / sr;
    if (proc.isGuideRole())
        return juce::String::fromUTF8 ("MODO GUÍA · ") + (proc.getGuideRecordedSeconds() > 0.0
                   ? timeString (proc.getGuideRecordedSeconds()) + " GRABADOS" : juce::String ("GRABA AL DAR PLAY"));

    switch (proc.getStage())
    {
        case Stage::empty:     return juce::String::fromUTF8 ("PULSA CAPTURAR PARA EMPEZAR");
        case Stage::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY A LA SECCIÓN");
        case Stage::capturing: return proc.guideWasMissingDuringCapture()
                                      ? juce::String::fromUTF8 ("NO HAY GUÍA · PON UNA PISTA EN MODO GUÍA")
                                      : "GRABANDO " + timeString (secs) + " · STOP AL TERMINAR";
        case Stage::analysing: return "ALINEANDO " + timeString (secs) + "...";
        case Stage::ready:     return "ALINEADA " + timeString (secs) + " · DALE PLAY";
        case Stage::failed:    return proc.getFailReason() == 1
                                      ? juce::String::fromUTF8 ("NO SONÓ LA GUÍA · ¿HAY UNA PISTA EN MODO GUÍA?")
                                      : juce::String::fromUTF8 ("NO SE PUDO ALINEAR · CAPTURA OTRA VEZ");
    }
    return {};
}

void VoxSyncEditor::timerCallback()
{
    screen.update();
    dragTile.update();

    const auto st = proc.getStage();
    const bool recording = st == Stage::armed || st == Stage::capturing;
    captureButton.setButtonText (recording ? "DETENER" : "CAPTURAR");
    captureButton.setColour (juce::TextButton::buttonOnColourId, recording ? alert : cyan);
    captureButton.setToggleState (recording, juce::dontSendNotification);
    const bool guideRole = proc.isGuideRole();
    alignButton.setEnabled (! guideRole && (st == Stage::ready || st == Stage::failed));
    clearButton.setEnabled (! guideRole && st != Stage::empty);
    captureButton.setEnabled (! guideRole);
    roleGuide.setColour (juce::TextButton::buttonOnColourId, guideRole ? cyan : textDim);
    roleDub.setColour (juce::TextButton::buttonOnColourId, guideRole ? textDim : cyan);
    for (auto* c : std::initializer_list<juce::Component*> { &strength, &flex, &listen, &dragTile })
    {
        c->setEnabled (! guideRole);
        c->setAlpha (guideRole ? 0.3f : 1.0f);
    }
    roleGuide.setToggleState (guideRole, juce::dontSendNotification);
    roleDub.setToggleState (! guideRole, juce::dontSendNotification);
    if (guideRole != shownGuideRole) { shownGuideRole = guideRole; repaint(); }

    ++ticks;
    const float g = juce::jlimit (0.0f, 1.0f, levelOf (guideRole ? proc.getDubLevel()
                                                     : juce::jmax (proc.getGuideLevel(), VoxSyncProcessor::sharedGuideLevel())) * 1.3f);
    const float d = juce::jlimit (0.0f, 1.0f, levelOf (proc.getDubLevel()) * 1.3f);
    const auto status = statusText();
    if (std::abs (g - guideLed) > 0.02f || std::abs (d - dubLed) > 0.02f || status != shownStatus
        || st != shownStage || recording)
    {
        guideLed = g; dubLed = d; shownStatus = status; shownStage = st;
        repaint (24, 396, 330, 214);
    }
}

void VoxSyncEditor::resized()
{
    screen.setBounds (24, 96, 892, 288);

    // CAPTURA panel.
    roleDub.setBounds (560, 34, 80, 30);
    roleGuide.setBounds (642, 34, 80, 30);
    captureButton.setBounds (44, 504, 104, 34);
    alignButton.setBounds (154, 504, 88, 34);
    clearButton.setBounds (248, 504, 86, 34);

    // ALINEACION panel.
    strength.setBounds (380, 434, 120, 126);
    flex.setBounds (516, 434, 120, 126);
    listen.setBounds (418, 568, 200, 24);

    // SALIDA panel.
    output.setBounds (676, 434, 96, 108);
    dragTile.setBounds (684, 548, 218, 46);
}

void VoxSyncEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Deep navy background with a soft blue glow and a fine grid.
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (blue.withAlpha (0.16f), b.getCentreX(), 230.0f,
                                             blue.withAlpha (0.0f), b.getCentreX() + 520.0f, 230.0f, true));
    g.fillRect (b);
    drawGrid (g, b, 20.0f, 0.025f);

    // Header: hexagon emblem with two waves merging into one.
    {
        const auto c = juce::Point<float> (52.0f, 46.0f);
        juce::Path hex;
        for (int i = 0; i < 6; ++i)
        {
            const float a = juce::MathConstants<float>::pi / 3.0f * (float) i + juce::MathConstants<float>::pi / 6.0f;
            const auto p = juce::Point<float> (c.x + 26.0f * std::cos (a), c.y + 26.0f * std::sin (a));
            if (i == 0) hex.startNewSubPath (p); else hex.lineTo (p);
        }
        hex.closeSubPath();
        g.setColour (juce::Colour (0xff061430));
        g.fillPath (hex);
        drawGlowPath (g, hex, cyan, 1.4f);
        for (int w = 0; w < 2; ++w)
        {
            juce::Path wave;
            for (int i = 0; i <= 40; ++i)
            {
                const float t = (float) i / 40.0f;
                const float shift = (w == 0 ? 1.0f : -1.0f) * 0.22f * (1.0f - t);
                const float px = c.x - 16.0f + t * 32.0f;
                const float py = c.y - std::sin ((t + shift) * juce::MathConstants<float>::twoPi * 1.5f) * 8.0f;
                if (i == 0) wave.startNewSubPath (px, py); else wave.lineTo (px, py);
            }
            g.setColour (w == 0 ? blue : cyan);
            g.strokePath (wave, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    g.setColour (text);
    g.setFont (wide (28.0f, 0.16f));
    g.drawText ("PIMP MY BACKGROUND", juce::Rectangle<float> (92, 18, 620, 36), juce::Justification::centredLeft, false);
    g.setColour (cyan);
    g.setFont (wide (10.5f, 0.35f));
    g.drawText (juce::String::fromUTF8 ("ALINEADOR DE VOCES AUTOMÁTICO"), juce::Rectangle<float> (94, 54, 360, 16),
                juce::Justification::centredLeft, false);

    g.setColour (textDim);
    g.setFont (wide (8.5f, 0.3f));
    g.drawText ("ROL DE ESTA PISTA", juce::Rectangle<float> (560, 18, 162, 14), juce::Justification::centred, false);

    // HUD line under the header.
    {
        juce::Path hud;
        hud.startNewSubPath (24.0f, 82.0f);
        hud.lineTo (380.0f, 82.0f);
        hud.lineTo (392.0f, 76.0f);
        hud.lineTo (b.getRight() - 300.0f, 76.0f);
        hud.lineTo (b.getRight() - 288.0f, 82.0f);
        hud.lineTo (b.getRight() - 24.0f, 82.0f);
        g.setColour (line);
        g.strokePath (hud, juce::PathStrokeType (1.0f));
        for (int i = 0; i < 12; ++i)
        {
            g.setColour (cyan.withAlpha (i % 4 == 0 ? 0.8f : 0.3f));
            g.fillRect (404.0f + (float) i * 8.0f, 72.0f, 4.0f, 2.0f);
        }
    }

    if (brandLogo.isValid())
    {
        auto brand = juce::Rectangle<float> (b.getRight() - 196, 14, 150, 52);
        g.setOpacity (0.95f);
        g.drawImage (brandLogo, brand, juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
        g.setOpacity (1.0f);
    }

    // Panels.
    const auto st = proc.getStage();
    drawPanel (g, { 24, 398, 330, 208 }, "CAPTURA", st == Stage::capturing || st == Stage::armed ? alert : cyan);
    drawPanel (g, { 366, 398, 290, 208 }, juce::String::fromUTF8 ("ALINEACIÓN"), cyan);
    drawPanel (g, { 668, 398, 248, 208 }, "SALIDA", blue);

    // Input meters: does the guide arrive on the sidechain? Does the vocal arrive?
    {
        auto meterRow = [&] (float y, const juce::String& name, const juce::String& sub, float level, juce::Colour c)
        {
            g.setColour (text);
            g.setFont (wide (10.5f, 0.2f));
            g.drawText (name, juce::Rectangle<float> (44, y, 80, 14), juce::Justification::centredLeft, false);
            g.setColour (textDim);
            g.setFont (font (9.5f));
            g.drawText (sub, juce::Rectangle<float> (44, y + 13, 120, 12), juce::Justification::centredLeft, false);
            drawMeter (g, { 168, y + 4, 166, 12 }, level, c);
        };
        if (proc.isGuideRole())
        {
            meterRow (436.0f, juce::String::fromUTF8 ("GUÍA"), "esta pista", guideLed, blue);
        }
        else
        {
            const bool linked = VoxSyncProcessor::sharedGuideAvailable();
            meterRow (436.0f, juce::String::fromUTF8 ("GUÍA"), linked ? juce::String::fromUTF8 ("conectada sola") : juce::String::fromUTF8 ("falta pista GUÍA"),
                      guideLed, linked ? blue : alert);
            meterRow (468.0f, "TU VOZ", "entra por la pista", dubLed, indigo);
        }
    }

    // Digital status readout.
    {
        auto lcd = juce::Rectangle<float> (44, 548, 290, 44);
        g.setColour (juce::Colour (0xff020812));
        g.fillPath (chamfered (lcd, 8.0f));
        g.setColour (line);
        g.strokePath (chamfered (lcd, 8.0f), juce::PathStrokeType (1.0f));
        g.setColour (textDim);
        g.setFont (wide (8.5f, 0.3f));
        g.drawText ("ESTADO", lcd.reduced (10.0f, 5.0f), juce::Justification::topLeft, false);
        const bool warn = st == Stage::failed || (st == Stage::capturing && proc.guideWasMissingDuringCapture());
        const auto colour = warn ? alert : (st == Stage::capturing ? alert.interpolatedWith (ice, 0.3f) : cyan);
        g.setColour (colour);
        g.setFont (mono (13.0f));
        g.drawFittedText (shownStatus, lcd.reduced (10.0f, 2.0f).withTrimmedTop (13.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.6f);
    }
}
