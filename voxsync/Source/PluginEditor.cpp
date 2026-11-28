#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Theme;

namespace
{
    const juce::Colour pink { 0xffff7fc8 };
    const juce::Colour red  { 0xffff4f6a };

    using Stage = VoxSyncProcessor::Stage;

    /** Screen level in dB: 0 at -60 dB, 1 at 0 dB. */
    float levelOf (float v) noexcept
    {
        const float db = juce::Decibels::gainToDecibels (std::abs (v), -60.0f);
        return (db + 60.0f) / 60.0f;
    }

    void drawColourLed (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour colour, float glow)
    {
        const auto c = r.getCentre();
        const float rad = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
        if (glow > 0.01f)
        {
            g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.55f * glow), c.x, c.y,
                                                     colour.withAlpha (0.0f), c.x + rad * 2.4f, c.y, true));
            g.fillEllipse (r.expanded (rad * 1.3f));
        }
        g.setColour (juce::Colour (0xff050608));
        g.fillEllipse (r);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff20242b).interpolatedWith (colour.brighter (0.6f), glow), c.x, c.y - rad * 0.3f,
                                                 juce::Colour (0xff15181d).interpolatedWith (colour, glow), c.x, c.y + rad, true));
        g.fillEllipse (r.reduced (rad * 0.28f));
    }

    juce::String timeString (double seconds)
    {
        const int s = juce::jmax (0, (int) seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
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
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::white.withAlpha (0.08f));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::black.withAlpha (0.5f));
    slider.setColour (juce::Slider::textBoxTextColourId, text);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    slider.setDoubleClickReturnValue (true, state.getParameterRange (paramId).convertFrom0to1 (
                                                state.getParameter (paramId)->getDefaultValue()));
}

void LabelledKnob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (18)); }

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (textDim);
    g.setFont (sans (11.5f, true));
    g.drawText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
}

//==============================================================================
void VoxScreen::update()
{
    const auto st = proc.getStage();
    const auto len = proc.getCaptureLength();
    const auto pos = proc.getPlayPosition();
    const auto gen = proc.getRenderGeneration();
    const bool b = (juce::Time::getMillisecondCounter() / 400) % 2 == 0;

    if (gen != generation || len != shownLength || st == Stage::capturing)
    {
        proc.copyPeaks (guide, dub, aligned);
        generation = gen;
    }
    if (gen != generation || len != shownLength || pos != shownPos || st != shownStage || b != blink)
    {
        shownLength = len; shownPos = pos; shownStage = st; blink = b;
        repaint();
    }
}

void VoxScreen::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 2.0f), 6.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23272d), 0, bounds.getY(),
                                             juce::Colour (0xff0e1013), 0, bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto screen = bounds.reduced (7.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff12131a), 0, screen.getY(),
                                             juce::Colour (0xff07080b), 0, screen.getBottom(), false));
    g.fillRoundedRectangle (screen, 4.0f);

    const double sr = juce::jmax (1.0, proc.getSampleRateUsed());
    const auto len = proc.getCaptureLength();
    const int numPeaks = (int) guide.size();

    auto inner = screen.reduced (10.0f, 8.0f);
    auto ruler = inner.removeFromBottom (14.0f);
    auto topLane = inner.removeFromTop (inner.getHeight() * 0.5f).reduced (0.0f, 3.0f);
    auto bottomLane = inner.reduced (0.0f, 3.0f);

    // Lane backgrounds and labels.
    for (auto lane : { topLane, bottomLane })
    {
        g.setColour (juce::Colours::white.withAlpha (0.025f));
        g.fillRoundedRectangle (lane, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawHorizontalLine ((int) lane.getCentreY(), lane.getX(), lane.getRight());
    }

    if (numPeaks == 0 || len <= 0)
    {
        g.setColour (textDim);
        g.setFont (sans (15.0f, true));
        auto t = screen.reduced (40.0f, 30.0f);
        g.drawFittedText (juce::String::fromUTF8 (
                              "1.  En \"Sidechain\" de este plugin elige la pista de la VOZ GUÍA\n"
                              "2.  Pulsa CAPTURAR\n"
                              "3.  Dale PLAY a la sección que quieres alinear y luego STOP"),
                          t.toNearestInt(), juce::Justification::centred, 4, 1.0f);
        if (proc.getStage() == Stage::armed && blink)
        {
            g.setColour (red);
            g.setFont (sans (13.0f, true));
            g.drawText ("ESPERANDO PLAY...", screen.withTrimmedTop (screen.getHeight() - 36.0f),
                        juce::Justification::centred, false);
        }
        return;
    }

    const float width = topLane.getWidth();
    auto peakRange = [&] (const std::vector<float>& src, int x) -> float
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
        g.setColour (c);
        for (int x = 0; x < (int) width; ++x)
        {
            const float h = peakRange (src, x) * half;
            if (h > 0.3f) g.fillRect (lane.getX() + (float) x, mid - h, 1.0f, h * 2.0f);
        }
    };

    auto drawOutline = [&] (const std::vector<float>& src, juce::Rectangle<float> lane, juce::Colour c, float thickness)
    {
        if (src.empty()) return;
        const float mid = lane.getCentreY(), half = lane.getHeight() * 0.48f;
        juce::Path top, bottom;
        for (int x = 0; x < (int) width; ++x)
        {
            const float h = peakRange (src, x) * half;
            const float px = lane.getX() + (float) x + 0.5f;
            if (x == 0) { top.startNewSubPath (px, mid - h); bottom.startNewSubPath (px, mid + h); }
            else        { top.lineTo (px, mid - h);          bottom.lineTo (px, mid + h); }
        }
        g.setColour (c);
        g.strokePath (top, juce::PathStrokeType (thickness));
        g.strokePath (bottom, juce::PathStrokeType (thickness));
    };

    g.saveState();
    g.reduceClipRegion (screen.toNearestInt());

    // Top: guide + aligned dub (they should match). Bottom: the dub as it was sung.
    drawFilled (guide, topLane, green.withAlpha (0.45f));
    drawOutline (aligned, topLane, pink, 1.4f);
    drawFilled (dub, bottomLane, purple.withAlpha (0.75f));
    drawOutline (guide, bottomLane, green.withAlpha (0.45f), 1.0f);

    // Seconds along the bottom.
    const double seconds = (double) len / sr;
    const double step = seconds > 120 ? 20.0 : seconds > 40 ? 10.0 : seconds > 12 ? 2.0 : 1.0;
    g.setFont (sans (9.5f));
    for (double s = 0.0; s <= seconds - step * 0.4; s += step)
    {
        const float x = ruler.getX() + (float) (s / seconds) * width;
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawVerticalLine ((int) x, ruler.getY(), ruler.getY() + 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.4f));
        g.drawText (timeString (s), juce::Rectangle<float> (x + 2.0f, ruler.getY(), 40.0f, ruler.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    // Song position.
    const auto rel = proc.getPlayPosition() - proc.getCaptureOrigin();
    if (rel >= 0 && rel <= len)
    {
        const float x = topLane.getX() + (float) ((double) rel / (double) len) * width;
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (x - 0.75f, topLane.getY(), 1.5f, bottomLane.getBottom() - topLane.getY());
    }
    g.restoreState();

    // Lane names.
    auto tag = [&g] (juce::Rectangle<float> lane, std::initializer_list<std::pair<juce::String, juce::Colour>> items)
    {
        auto r = juce::Rectangle<float> (lane.getX() + 6.0f, lane.getY() + 4.0f, 400.0f, 14.0f);
        g.setFont (sans (10.5f, true));
        float w = 12.0f;
        for (auto& it : items) w += juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), it.first) + 26.0f;
        g.setColour (juce::Colour (0xff0b0c0d).withAlpha (0.8f));
        g.fillRoundedRectangle (r.withWidth (w).expanded (2.0f, 2.0f), 3.0f);
        for (auto& it : items)
        {
            g.setColour (it.second);
            g.fillRect (r.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 3.0f));
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), it.first) + 16.0f;
            g.drawText ("  " + it.first, r.removeFromLeft (tw), juce::Justification::centredLeft, false);
        }
    };
    tag (topLane, { { juce::String::fromUTF8 ("GUÍA"), green }, { "VOZ ALINEADA", pink } });
    tag (bottomLane, { { "VOZ ORIGINAL", purple }, { juce::String::fromUTF8 ("GUÍA"), green.withAlpha (0.6f) } });

    if (proc.getStage() == Stage::capturing)
    {
        g.setColour (red.withAlpha (blink ? 1.0f : 0.4f));
        g.fillEllipse (screen.getRight() - 96.0f, screen.getY() + 12.0f, 9.0f, 9.0f);
        g.setFont (sans (11.0f, true));
        g.drawText ("GRABANDO", juce::Rectangle<float> (screen.getRight() - 82.0f, screen.getY() + 9.0f, 70.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }
    else if (proc.getStage() == Stage::analysing)
    {
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (screen, 4.0f);
        g.setColour (pink);
        g.setFont (sans (18.0f, true));
        g.drawText ("ALINEANDO...", screen, juce::Justification::centred, false);
    }

    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.05f), 0, screen.getY(),
                                             juce::Colours::transparentWhite, 0, screen.getCentreY(), false));
    g.fillRoundedRectangle (screen, 4.0f);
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
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 6.0f);
    const auto c = ready ? pink : textDim.withAlpha (0.4f);
    g.setColour (c.withAlpha (ready ? 0.14f : 0.05f));
    g.fillRoundedRectangle (r.reduced (2.0f), 5.0f);
    g.setColour (c);
    const float dashes[] = { 5.0f, 4.0f };
    juce::Path outline;
    outline.addRoundedRectangle (r.reduced (2.0f), 5.0f);
    juce::Path dashed;
    juce::PathStrokeType (1.4f).createDashedStroke (dashed, outline, dashes, 2);
    g.fillPath (dashed);

    // Little waveform icon.
    auto icon = r.removeFromLeft (44.0f).withSizeKeepingCentre (26.0f, 22.0f);
    for (int i = 0; i < 7; ++i)
    {
        const float h = icon.getHeight() * (0.3f + 0.7f * std::abs (std::sin ((float) i * 1.3f)));
        g.fillRoundedRectangle (icon.getX() + (float) i * 4.0f, icon.getCentreY() - h * 0.5f, 2.4f, h, 1.0f);
    }
    g.setFont (sans (12.0f, true));
    g.drawText (ready ? "ARRASTRA LA VOZ" : "VOZ ALINEADA", r.removeFromTop (r.getHeight() * 0.55f).withTrimmedRight (6.0f),
                juce::Justification::bottomLeft, false);
    g.setFont (sans (10.5f));
    g.setColour (c.withAlpha (0.8f));
    g.drawText (ready ? "a tu proyecto (WAV)" : "aparece al alinear", r.withTrimmedRight (6.0f),
                juce::Justification::topLeft, false);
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
                pink),
      flex (p.apvts, "flex", "FLEXIBILIDAD",
            juce::String::fromUTF8 ("Alto: sigue cada detalle de la guía (sílabas, consonantes). Bajo: solo mueve las palabras enteras, suena más natural."),
            purple),
      output (p.apvts, "output", "VOLUMEN", "Volumen final del plugin.", green)
{
    setLookAndFeel (&lnf);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    captureButton.setTooltip (juce::String::fromUTF8 ("Prepara la grabación: al darle PLAY el plugin graba la guía y tu voz. Al darle STOP las alinea."));
    alignButton.setTooltip (juce::String::fromUTF8 ("Vuelve a analizar lo que ya está grabado."));
    clearButton.setTooltip (juce::String::fromUTF8 ("Borra la captura. La pista vuelve a sonar como siempre."));
    listen.setTooltip (juce::String::fromUTF8 ("Encendido: escuchas la voz alineada. Apagado: escuchas tu voz original para comparar."));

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
    switch (proc.getStage())
    {
        case Stage::empty:     return juce::String::fromUTF8 ("PULSA CAPTURAR PARA EMPEZAR");
        case Stage::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY A LA SECCIÓN");
        case Stage::capturing: return proc.guideWasMissingDuringCapture()
                                      ? juce::String::fromUTF8 ("NO LLEGA LA GUÍA · REVISA SIDECHAIN")
                                      : "GRABANDO " + timeString (secs) + " · STOP AL TERMINAR";
        case Stage::analysing: return "ALINEANDO " + timeString (secs) + "...";
        case Stage::ready:     return "ALINEADA " + timeString (secs) + " · DALE PLAY";
        case Stage::failed:    return juce::String::fromUTF8 ("NO SE PUDO ALINEAR · CAPTURA OTRA VEZ");
    }
    return {};
}

void VoxSyncEditor::timerCallback()
{
    screen.update();
    dragTile.update();

    const auto st = proc.getStage();
    captureButton.setButtonText ((st == Stage::armed || st == Stage::capturing) ? "DETENER" : "CAPTURAR");
    alignButton.setEnabled (st == Stage::ready || st == Stage::failed);
    clearButton.setEnabled (st != Stage::empty);

    ++ticks;
    const float g = juce::jlimit (0.0f, 1.0f, levelOf (proc.getGuideLevel()) * 1.4f);
    const float d = juce::jlimit (0.0f, 1.0f, levelOf (proc.getDubLevel()) * 1.4f);
    const auto status = statusText();
    if (std::abs (g - guideLed) > 0.02f || std::abs (d - dubLed) > 0.02f || status != shownStatus
        || st != shownStage || (st == Stage::armed || st == Stage::capturing))
    {
        guideLed = g; dubLed = d; shownStatus = status; shownStage = st;
        repaint (36, 400, 330, 210);
    }
}

void VoxSyncEditor::resized()
{
    screen.setBounds (36, 112, 868, 270);

    // CAPTURA plate.
    captureButton.setBounds (56, 498, 108, 34);
    alignButton.setBounds (170, 498, 90, 34);
    clearButton.setBounds (266, 498, 80, 34);

    // ALINEACION plate.
    strength.setBounds (398, 452, 120, 118);
    flex.setBounds (538, 452, 120, 118);
    listen.setBounds (440, 574, 190, 22);

    // SALIDA plate.
    output.setBounds (712, 452, 90, 92);
    dragTile.setBounds (708, 550, 182, 46);
}

void VoxSyncEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Rack metal with a fine brushed texture.
    g.setGradientFill (juce::ColourGradient (metalLight, 0, 0, metalDark, 0, b.getBottom(), false));
    g.fillAll();
    juce::Random rng (7);
    for (int i = 0; i < 400; ++i)
    {
        const float yy = rng.nextFloat() * b.getHeight();
        g.setColour (juce::Colours::white.withAlpha (0.01f + 0.02f * rng.nextFloat()));
        g.drawHorizontalLine ((int) yy, 0.0f, b.getRight());
    }

    const float seams[] = { 96.0f, 396.0f };
    for (float sy : seams)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (0.0f, sy, b.getWidth(), 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.fillRect (0.0f, sy + 2.0f, b.getWidth(), 1.0f);
    }
    for (auto unit : { std::pair<float, float> { 0.0f, 96.0f }, { 98.0f, 396.0f }, { 398.0f, b.getBottom() } })
        for (float sx : { 14.0f, b.getRight() - 14.0f })
        {
            RackLookAndFeel::drawScrew (g, { sx, unit.first + 18.0f }, 5.0f);
            RackLookAndFeel::drawScrew (g, { sx, unit.second - 18.0f }, 5.0f);
        }

    // Header: icon (two waves becoming one), name, LACH music logo.
    auto logo = juce::Rectangle<float> (40, 26, 44, 44);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (logo.translated (0, 1.5f));
    g.setColour (juce::Colour (0xff1b1e23));
    g.fillEllipse (logo);
    for (int w = 0; w < 2; ++w)
    {
        juce::Path wave;
        for (int i = 0; i <= 40; ++i)
        {
            const float t = (float) i / 40.0f;
            const float shift = (w == 0 ? 1.0f : -1.0f) * 0.25f * (1.0f - t);
            const float px = logo.getX() + 8.0f + t * (logo.getWidth() - 16.0f);
            const float py = logo.getCentreY() - std::sin ((t + shift) * juce::MathConstants<float>::twoPi * 1.5f) * 9.0f;
            if (i == 0) wave.startNewSubPath (px, py); else wave.lineTo (px, py);
        }
        g.setColour (w == 0 ? green : pink);
        g.strokePath (wave, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour (text);
    g.setFont (sans (30.0f, true));
    g.drawText ("VOXSYNC", juce::Rectangle<float> (98, 20, 300, 36), juce::Justification::centredLeft, false);
    g.setColour (text.withAlpha (0.75f));
    g.setFont (sans (11.5f));
    g.drawText (juce::String::fromUTF8 ("ALINEADOR DE VOCES  \xc2\xb7  tu doble sigue a la guía  \xc2\xb7  guía por SIDECHAIN"),
                juce::Rectangle<float> (100, 54, 520, 18), juce::Justification::centredLeft, false);

    if (brandLogo.isValid())
    {
        auto brand = juce::Rectangle<float> (b.getRight() - 226, 26, 160, 50);
        g.setOpacity (0.95f);
        g.drawImage (brandLogo, brand, juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
        g.setOpacity (1.0f);
    }

    // Faceplates.
    auto plateTitle = [&g] (juce::Rectangle<float> plate, const juce::String& t, juce::Colour accent)
    {
        RackLookAndFeel::drawFaceplate (g, plate);
        auto header = plate.reduced (20.0f, 12.0f).removeFromTop (26.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (header.removeFromLeft (4.0f).reduced (0.0f, 5.0f), 2.0f);
        header.removeFromLeft (8.0f);
        g.setColour (text);
        g.setFont (sans (15.0f, true));
        g.drawText (t, header, juce::Justification::centredLeft, false);
    };

    const auto capturePlate = juce::Rectangle<float> (36, 410, 330, 196);
    plateTitle (capturePlate, "CAPTURA", red);
    plateTitle ({ 378, 410, 300, 196 }, juce::String::fromUTF8 ("ALINEACIÓN"), pink);
    plateTitle ({ 690, 410, 214, 196 }, "SALIDA", green);

    // Input lights: is the guide arriving on the sidechain? Is the vocal arriving?
    {
        auto row = juce::Rectangle<float> (56, 452, 290, 30);
        auto led = [&] (juce::Rectangle<float> r, juce::Colour c, float glow, const juce::String& name, const juce::String& sub)
        {
            drawColourLed (g, r.removeFromLeft (18.0f).withSizeKeepingCentre (14.0f, 14.0f), c, glow);
            r.removeFromLeft (6.0f);
            g.setColour (text);
            g.setFont (sans (11.5f, true));
            g.drawText (name, r.removeFromTop (15.0f), juce::Justification::centredLeft, false);
            g.setColour (textDim);
            g.setFont (sans (9.5f));
            g.drawText (sub, r, juce::Justification::centredLeft, false);
        };
        led (row.removeFromLeft (150.0f), green, guideLed, juce::String::fromUTF8 ("GUÍA"), "entra por Sidechain");
        led (row, purple, dubLed, "TU VOZ", "entra por la pista");

        // Recording light next to the title.
        const auto st = proc.getStage();
        const bool blinkOn = (juce::Time::getMillisecondCounter() / 400) % 2 == 0;
        const float rec = st == Stage::capturing ? 1.0f : (st == Stage::armed ? (blinkOn ? 0.8f : 0.15f) : 0.0f);
        drawColourLed (g, { capturePlate.getRight() - 40.0f, capturePlate.getY() + 18.0f, 14.0f, 14.0f }, red, rec);
    }

    // Amber status display.
    {
        auto lcd = juce::Rectangle<float> (56, 544, 290, 44);
        g.setColour (juce::Colour (0xff0a0806));
        g.fillRoundedRectangle (lcd, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (lcd, 4.0f, 1.0f);
        g.setColour (lcdAmber.withAlpha (0.55f));
        g.setFont (sans (9.0f, true));
        g.drawText ("ESTADO", lcd.reduced (8.0f, 4.0f), juce::Justification::topLeft, false);
        const bool warn = proc.getStage() == Stage::failed
                          || (proc.getStage() == Stage::capturing && proc.guideWasMissingDuringCapture());
        g.setColour (warn ? red : lcdAmber);
        g.setFont (mono (13.0f));
        g.drawFittedText (shownStatus, lcd.reduced (8.0f, 2.0f).withTrimmedTop (12.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.6f);
    }
}
