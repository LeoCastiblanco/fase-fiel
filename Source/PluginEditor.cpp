#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Theme;

//==============================================================================
LabelledKnob::LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                            const juce::String& t, const juce::String& tooltip)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTooltip (tooltip);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::white.withAlpha (0.08f));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::black.withAlpha (0.5f));
    slider.setColour (juce::Slider::textBoxTextColourId, text);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    slider.setDoubleClickReturnValue (true, state.getParameterRange (paramId).convertFrom0to1 (
                                                state.getParameter (paramId)->getDefaultValue()));
}

void LabelledKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (18));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (textDim);
    g.setFont (sans (11.5f, true));
    g.drawText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
}

//==============================================================================
SlotPanel::SlotPanel (FaseFielProcessor& p, int s)
    : proc (p), slot (s),
      threshold (p.apvts, FaseFielProcessor::slotPrefix (s) + "threshold", "UMBRAL",
                 "Nivel a partir del cual se detecta un golpe. Gira a la izquierda para detectar golpes mas suaves."),
      hold      (p.apvts, FaseFielProcessor::slotPrefix (s) + "hold", "RETRIGGER",
                 "Tiempo minimo entre dos golpes. Subelo si salen golpes dobles."),
      lowCut    (p.apvts, FaseFielProcessor::slotPrefix (s) + "lowcut", "LOW CUT",
                 "El detector ignora lo que esta por debajo de esta frecuencia (retumbe, bajo, tom de piso). "
                 "En 20 Hz esta apagado. No cambia como suena el sample."),
      focus     (p.apvts, FaseFielProcessor::slotPrefix (s) + "focus", "HIGH CUT",
                 "El detector ignora lo que esta por encima de esta frecuencia (caja, platos). "
                 "No cambia como suena el sample."),
      dynamics  (p.apvts, FaseFielProcessor::slotPrefix (s) + "dynamics", juce::String::fromUTF8 ("DIN\xc3\x81MICA"),
                 "100 %: cada golpe del sample suena tan fuerte como tu golpe original (los suaves suaves, los crescendos se notan). 0 %: todos los golpes suenan igual."),
      level     (p.apvts, FaseFielProcessor::slotPrefix (s) + "level", "NIVEL", "Volumen del sample."),
      offset    (p.apvts, FaseFielProcessor::slotPrefix (s) + "offset", "OFFSET",
                 "Ajuste fino a mano despues de la alineacion automatica. Dejalo en 0 para fase perfecta.")
{
    const auto prefix = FaseFielProcessor::slotPrefix (s);
    powerAtt    = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, prefix + "enabled", power);
    polarityAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, prefix + "polarity", polarity);
    polarity.setTooltip ("Si el sample esta al reves (polaridad invertida) respecto al original, lo da vuelta solo.");

    loadButton.setTooltip ("Carga tu propio sample (WAV, AIFF, FLAC...). Tambien puedes arrastrarlo aqui.");
    builtInButton.setTooltip ("Vuelve al sonido interno.");
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Elige un sample", juce::File(),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) loadFile (f);
                              });
    };
    builtInButton.onClick = [this] { proc.useBuiltInSample (slot); errorText = {}; refresh(); };

    // The sample side uses green, like the sample on the waveform screen.
    for (auto* k : { &dynamics, &level, &offset })
        k->slider.setColour (juce::Slider::rotarySliderFillColourId, green);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &power, &polarity, &loadButton, &builtInButton,
             &threshold, &hold, &lowCut, &focus, &dynamics, &level, &offset })
        addAndMakeVisible (c);

    refresh();
}

void SlotPanel::loadFile (const juce::File& f)
{
    errorText = proc.loadSample (slot, f) ? juce::String() : "No se pudo abrir: " + f.getFileName();
    refresh();
}

void SlotPanel::refresh()
{
    bool changed = false;

    const auto name = proc.getSampleName (slot);
    if (name != sampleName) { sampleName = name; changed = true; }

    if (proc.consumeHit (slot)) { lampGlow = 1.0f; changed = true; }
    else if (lampGlow > 0.0f)   { lampGlow = juce::jmax (0.0f, lampGlow - 0.12f); changed = true; }

    if (changed) repaint();
}

// The panel shows two faceplates side by side: KICK ORIGINAL (what the detector
// listens to) and KICK SAMPLE (the sound that gets added).
namespace
{
    juce::Rectangle<int> originalPlate (juce::Rectangle<int> b) { return b.withWidth (356); }
    juce::Rectangle<int> samplePlate (juce::Rectangle<int> b)   { return b.withTrimmedLeft (368); }
}

void SlotPanel::resized()
{
    // KICK ORIGINAL: title, hit LED and ON; then the three detection knobs.
    {
        auto r = originalPlate (getLocalBounds()).reduced (20, 12);
        auto header = r.removeFromTop (34);
        power.setBounds (header.removeFromRight (54).reduced (0, 6));
        header.removeFromRight (6);
        lampArea = header.removeFromRight (24).withSizeKeepingCentre (18, 18);
        r.removeFromTop (54);
        const int colW = r.getWidth() / 4;
        for (auto* k : { &threshold, &hold, &lowCut, &focus })
            k->setBounds (r.removeFromLeft (colW));
    }

    // KICK SAMPLE: title with CARGAR / INTERNO; the sample name and FASE AUTO; then three knobs.
    {
        auto r = samplePlate (getLocalBounds()).reduced (20, 12);
        auto header = r.removeFromTop (34);
        builtInButton.setBounds (header.removeFromRight (80).reduced (2, 5));
        loadButton.setBounds (header.removeFromRight (80).reduced (2, 5));
        r.removeFromTop (8);
        auto row = r.removeFromTop (40);
        polarity.setBounds (row.removeFromRight (108).reduced (0, 9));
        tapeArea = row.withTrimmedRight (10);
        r.removeFromTop (6);
        const int colW = r.getWidth() / 3;
        for (auto* k : { &dynamics, &level, &offset })
            k->setBounds (r.removeFromLeft (colW));
    }
}

void SlotPanel::paint (juce::Graphics& g)
{
    const auto orig = originalPlate (getLocalBounds()).toFloat();
    const auto smp  = samplePlate (getLocalBounds()).toFloat();
    RackLookAndFeel::drawFaceplate (g, orig);
    RackLookAndFeel::drawFaceplate (g, smp);

    auto title = [&g] (juce::Rectangle<float> plate, const juce::String& t, const juce::String& sub, juce::Colour accent)
    {
        auto r = plate.reduced (20.0f, 12.0f);
        auto header = r.removeFromTop (34.0f);
        g.setColour (accent);
        g.fillRoundedRectangle (header.removeFromLeft (4.0f).reduced (0.0f, 8.0f), 2.0f);
        header.removeFromLeft (8.0f);
        g.setColour (text);
        g.setFont (sans (17.0f, true));
        g.drawText (t, header, juce::Justification::centredLeft, false);
        g.setColour (textDim);
        g.setFont (sans (11.0f));
        g.drawText (sub, r.removeFromTop (22.0f).withTrimmedLeft (12.0f), juce::Justification::centredLeft, false);
    };
    title (orig, "KICK ORIGINAL", juce::String::fromUTF8 ("Así se detectan los golpes de tu bombo"), purple);
    title (smp, "KICK SAMPLE", {}, green);

    RackLookAndFeel::drawLed (g, lampArea.toFloat(), lampGlow);

    // Amber display with the sample name.
    auto lcd = tapeArea.toFloat();
    g.setColour (juce::Colour (0xff0a0806));
    g.fillRoundedRectangle (lcd, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (lcd, 4.0f, 1.0f);
    g.setColour (lcdAmber.withAlpha (0.55f));
    g.setFont (sans (9.0f, true));
    g.drawText ("SAMPLE", lcd.reduced (8.0f, 4.0f), juce::Justification::topLeft, false);
    g.setColour (lcdAmber.withAlpha (0.4f));
    g.setFont (sans (9.0f));
    g.drawText (juce::String::fromUTF8 ("arrastra aquí tu archivo"), lcd.reduced (8.0f, 4.0f), juce::Justification::topRight, false);
    g.setColour (errorText.isNotEmpty() ? juce::Colour (0xffff5a4a) : lcdAmber);
    g.setFont (mono (14.0f));
    g.drawFittedText ((errorText.isNotEmpty() ? errorText : sampleName).toUpperCase(),
                      lcd.reduced (8.0f, 2.0f).withTrimmedTop (11.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.7f);
}

void SlotPanel::paintOverChildren (juce::Graphics& g)
{
    if (! dragOver)
        return;

    // Drop zone over the whole KICK SAMPLE plate.
    const auto zone = samplePlate (getLocalBounds()).toFloat().reduced (4.0f);
    g.setColour (juce::Colour (0xff0b0c0d).withAlpha (0.82f));
    g.fillRoundedRectangle (zone, 7.0f);
    juce::Path border, dashed;
    border.addRoundedRectangle (zone.reduced (6.0f), 8.0f);
    const float dashes[] = { 10.0f, 6.0f };
    juce::PathStrokeType (2.5f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (green);
    g.fillPath (dashed);
    g.setFont (sans (22.0f, true));
    g.drawText (juce::String::fromUTF8 ("SUELTA TU SAMPLE AQUÍ"), zone.withTrimmedBottom (30.0f), juce::Justification::centred, false);
    g.setColour (text.withAlpha (0.8f));
    g.setFont (sans (12.0f));
    g.drawText (juce::String::fromUTF8 ("WAV  \xc2\xb7  AIFF  \xc2\xb7  FLAC  \xc2\xb7  MP3"), zone.withTrimmedTop (34.0f), juce::Justification::centred, false);
}

namespace
{
    // Mouse wheel: each click of the wheel is one fixed zoom step (macOS sends tiny numbers for a
    // normal mouse, so using them directly made the zoom crawl). Trackpad / smooth wheels: continuous.
    double wheelZoomFactor (const juce::MouseWheelDetails& d)   // > 1 = zoom in
    {
        if (d.isSmooth) return std::exp ((double) d.deltaY * 2.0);
        return d.deltaY > 0.0f ? 1.3 : (d.deltaY < 0.0f ? 1.0 / 1.3 : 1.0);
    }

    // Sideways move, as a fraction of what is on screen (Shift + wheel or trackpad swipe).
    double wheelPanAmount (const juce::MouseWheelDetails& d)
    {
        const float v = std::abs (d.deltaX) > std::abs (d.deltaY) ? d.deltaX : d.deltaY;
        if (d.isSmooth) return (double) v * 0.5;
        return v > 0.0f ? 0.15 : (v < 0.0f ? -0.15 : 0.0);
    }
}

//==============================================================================
WaveformDisplay::WaveformDisplay (FaseFielProcessor& p)
    : proc (p),
      history ((size_t) FaseFielProcessor::displayColumns),
      incoming (8192)
{
    setOpaque (false);
    thresholdParam = proc.apvts.getParameter (FaseFielProcessor::slotPrefix (0) + "threshold");
    setTooltip (juce::String::fromUTF8 ("UMBRAL: arrastra la línea naranja hacia arriba o abajo. Solo los golpes cuya línea blanca "
                "pasa por encima de ella disparan el sample. Bájala para que agarre las ghost notes, "
                "súbela para ignorarlas. Doble clic: valor inicial.\n"
                "Zoom: rueda del mouse (o Cmd + rueda) donde está el cursor, o pellizca el trackpad. Shift + rueda: mirar hacia atrás / adelante."));
}

float WaveformDisplay::levelOf (float v) noexcept
{
    const float db = juce::Decibels::gainToDecibels (std::abs (v), floorDb);
    const float l = (db - floorDb) / -floorDb;
    return v < 0.0f ? -l : l;
}

juce::Rectangle<float> WaveformDisplay::screenArea() const { return getLocalBounds().toFloat().reduced (7.0f); }

float WaveformDisplay::thresholdDb() const
{
    return thresholdParam != nullptr ? thresholdParam->convertFrom0to1 (thresholdParam->getValue()) : -24.0f;
}

float WaveformDisplay::dbAtY (float y) const
{
    const auto screen = screenArea();
    const float halfH = screen.getHeight() * 0.46f;
    const float l = juce::jlimit (0.0f, 1.0f, std::abs (screen.getCentreY() - y) / halfH);
    return floorDb + l * -floorDb;
}

void WaveformDisplay::setThresholdFromY (float y)
{
    if (thresholdParam != nullptr)
        thresholdParam->setValueNotifyingHost (thresholdParam->convertTo0to1 (dbAtY (y)));
    repaint();
}

void WaveformDisplay::mouseMove (const juce::MouseEvent&)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void WaveformDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (thresholdParam == nullptr) return;
    dragging = true;
    thresholdParam->beginChangeGesture();
    setThresholdFromY (e.position.y);
}

void WaveformDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging) setThresholdFromY (e.position.y);
}

void WaveformDisplay::mouseUp (const juce::MouseEvent&)
{
    if (dragging && thresholdParam != nullptr) thresholdParam->endChangeGesture();
    dragging = false;
}

void WaveformDisplay::mouseDoubleClick (const juce::MouseEvent&)
{
    if (thresholdParam == nullptr) return;
    thresholdParam->beginChangeGesture();
    thresholdParam->setValueNotifyingHost (thresholdParam->getDefaultValue());
    thresholdParam->endChangeGesture();
    repaint();
}

void WaveformDisplay::clampView()
{
    const int numCols = (int) history.size();
    visibleCols = juce::jlimit (juce::jmin (numCols, 60), numCols, visibleCols);
    colsBack = juce::jlimit (0, numCols - visibleCols, colsBack);
}

void WaveformDisplay::zoomAt (float x, double factor)
{
    const int numCols = (int) history.size();
    const auto screen = screenArea();
    const int start = numCols - colsBack - visibleCols;
    const double anchor = start + (double) (x - screen.getX()) / juce::jmax (1.0f, screen.getWidth()) * visibleCols;
    const int newVis = juce::jlimit (juce::jmin (numCols, 60), numCols, (int) std::lround (visibleCols / factor));
    const double newStart = anchor - (anchor - start) * (double) newVis / visibleCols;
    visibleCols = newVis;
    colsBack = (int) std::lround (numCols - newStart - newVis);
    clampView();
    repaint();
}

void WaveformDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
    {
        // Shift + wheel or trackpad swipe: look back (or forward again)
        colsBack += (int) std::lround (wheelPanAmount (w) * visibleCols);
        clampView();
        repaint();
        return;
    }
    zoomAt (e.position.x, wheelZoomFactor (w));   // plain wheel or Cmd + wheel
}

void WaveformDisplay::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    zoomAt (e.position.x, juce::jmax (0.2f, scale));
}

void WaveformDisplay::update()
{
    if (const float thr = thresholdDb(); ! juce::exactlyEqual (thr, shownThreshold))
    {
        shownThreshold = thr;
        repaint(); // the knob moved: move the line even when no audio is playing
    }

    const int n = proc.popDisplayColumns (incoming.data(), (int) incoming.size());
    if (n == 0)
        return;

    for (int i = 0; i < n; ++i)
    {
        history[(size_t) writePos] = incoming[(size_t) i];
        writePos = (writePos + 1) % (int) history.size();
    }
    if (colsBack > 0) { colsBack += n; clampView(); }   // looking back: keep the same moment on screen
    repaint();
}

void WaveformDisplay::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // Bezel and screen.
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (bounds.translated (0.0f, 2.0f), 6.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff23272d), 0, bounds.getY(),
                                             juce::Colour (0xff0e1013), 0, bounds.getBottom(), false));
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto screen = bounds.reduced (7.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff12131a), 0, screen.getY(),
                                             juce::Colour (0xff07080b), 0, screen.getBottom(), false));
    g.fillRoundedRectangle (screen, 4.0f);

    const float midY = screen.getCentreY();
    const float halfH = screen.getHeight() * 0.46f;
    auto yOf = [&] (float v)
    {
        return midY - juce::jlimit (-1.0f, 1.0f, levelOf (v)) * halfH;
    };
    auto yOfDb = [&] (float db, float side)
    {
        return midY - side * juce::jlimit (0.0f, 1.0f, (db - floorDb) / -floorDb) * halfH;
    };

    // Guide lines every 20 dB.
    g.setFont (sans (9.5f));
    for (float db : { -40.0f, -20.0f })
        for (float side : { 1.0f, -1.0f })
        {
            const float y = yOfDb (db, side);
            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.drawHorizontalLine ((int) y, screen.getX(), screen.getRight());
            if (side > 0.0f)
            {
                g.setColour (juce::Colours::white.withAlpha (0.35f));
                g.drawText (juce::String ((int) db) + " dB", juce::Rectangle<float> (screen.getRight() - 46.0f, y - 12.0f, 42.0f, 11.0f),
                            juce::Justification::centredRight, false);
            }
        }

    const auto waveColour = purple;
    const auto green     = juce::Colour (0xff3ee07a);
    const auto markerPink = juce::Colour (0xffff7fc8); // pink

    const int numCols = (int) history.size();
    const int visCols = juce::jlimit (1, numCols, visibleCols);
    const int startCol = juce::jlimit (0, numCols - visCols, numCols - colsBack - visCols);
    const float colW = screen.getWidth() / (float) visCols;

    g.saveState();
    g.reduceClipRegion (screen.toNearestInt());

    // Waveforms: oldest on the left, newest on the right.
    for (int i = 0; i < visCols; ++i)
    {
        const auto& c = history[(size_t) ((writePos + startCol + i) % numCols)];
        const float x = screen.getX() + (float) i * colW;

        g.setColour (waveColour);
        g.fillRect (x, yOf (c.dryMax), juce::jmax (1.0f, colW), juce::jmax (1.0f, yOf (c.dryMin) - yOf (c.dryMax)));

        if (c.wetMax - c.wetMin > 1.0e-4f)
        {
            g.setColour (green.withAlpha (0.28f));
            g.fillRect (x, yOf (c.wetMax), juce::jmax (1.0f, colW), juce::jmax (1.0f, yOf (c.wetMin) - yOf (c.wetMax)));
        }
    }

    // Threshold: hits whose detector line stays inside the shaded band are ignored.
    const float thrDb = thresholdDb();
    const float thrTop = yOfDb (thrDb, 1.0f), thrBottom = yOfDb (thrDb, -1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (screen.getX(), thrTop, screen.getWidth(), thrBottom - thrTop);

    // What the detector hears (after FOCO), drawn as a thin white outline.
    {
        juce::Path top, bottom;
        for (int i = 0; i < visCols; ++i)
        {
            const auto& c = history[(size_t) ((writePos + startCol + i) % numCols)];
            const float x = screen.getX() + ((float) i + 0.5f) * colW;
            const float db = juce::Decibels::gainToDecibels (c.detector, floorDb);
            if (i == 0) { top.startNewSubPath (x, yOfDb (db, 1.0f)); bottom.startNewSubPath (x, yOfDb (db, -1.0f)); }
            else        { top.lineTo (x, yOfDb (db, 1.0f));          bottom.lineTo (x, yOfDb (db, -1.0f)); }
        }
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        g.strokePath (top, juce::PathStrokeType (1.2f));
        g.strokePath (bottom, juce::PathStrokeType (1.2f));
    }

    const auto thrColour = juce::Colour (0xffff9a3c);
    for (float y : { thrTop, thrBottom })
    {
        g.setColour (thrColour.withAlpha (dragging ? 1.0f : 0.85f));
        g.fillRect (screen.getX(), y - (dragging ? 1.0f : 0.75f), screen.getWidth(), dragging ? 2.0f : 1.5f);
    }

    // Hit markers.
    for (int i = 0; i < visCols; ++i)
    {
        const auto& c = history[(size_t) ((writePos + startCol + i) % numCols)];
        if (c.hits == 0)
            continue;

        const float x = screen.getX() + ((float) i + 0.5f) * colW;
        g.setColour (green.withAlpha (0.25f));
        g.fillRect (x - 2.5f, screen.getY(), 5.0f, screen.getHeight());
        g.setColour (green);
        g.fillRect (x - 1.0f, screen.getY(), 2.0f, screen.getHeight());

        // Pink arrows at the top and bottom, like a tape-edit mark.
        juce::Path tri;
        tri.addTriangle (x, screen.getY() + 10.0f, x - 6.0f, screen.getY() + 2.0f, x + 6.0f, screen.getY() + 2.0f);
        tri.addTriangle (x, screen.getBottom() - 10.0f, x - 6.0f, screen.getBottom() - 2.0f, x + 6.0f, screen.getBottom() - 2.0f);
        g.setColour (markerPink);
        g.fillPath (tri);

    }
    g.restoreState();

    // Threshold handle with its value, on the left of the upper line.
    {
        auto tag = juce::Rectangle<float> (screen.getX() + 8.0f, thrTop - 9.0f, 112.0f, 18.0f);
        g.setColour (thrColour);
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (juce::Colour (0xff1a1205));
        g.setFont (sans (11.0f, true));
        g.drawText ("UMBRAL " + juce::String (thrDb, 1) + " dB", tag,
                    juce::Justification::centred, false);
    }

    if (visCols < numCols || colsBack > 0)
    {
        g.setFont (sans (11.0f, true));
        g.setColour (juce::Colours::white.withAlpha (0.6f));
        juce::String z = "ZOOM x" + juce::String ((double) numCols / visCols, 1);
        if (colsBack > 0) z << juce::String::fromUTF8 ("  ·  ATRÁS");
        g.drawText (z, juce::Rectangle<float> (screen.getCentreX() - 90.0f, screen.getY() + 4.0f, 180.0f, 14.0f),
                    juce::Justification::centred, false);
    }

    // Legend.
    auto legend = screen.reduced (10.0f, 6.0f).removeFromBottom (14.0f).removeFromRight (340.0f);
    g.setColour (juce::Colour (0xff0b0c0d).withAlpha (0.85f));
    g.fillRoundedRectangle (legend.expanded (6.0f, 3.0f), 3.0f);
    g.setFont (sans (11.0f));
    g.setColour (waveColour);
    g.fillRect (legend.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 3.0f));
    g.drawText ("  KICK ORIGINAL", legend.removeFromLeft (110.0f), juce::Justification::centredLeft, false);
    g.setColour (green);
    g.fillRect (legend.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 3.0f));
    g.drawText ("  KICK SAMPLE", legend.removeFromLeft (100.0f), juce::Justification::centredLeft, false);
    g.setColour (juce::Colours::white.withAlpha (0.8f));
    g.fillRect (legend.removeFromLeft (10.0f).withSizeKeepingCentre (10.0f, 2.0f));
    g.drawText ("  DETECTOR", legend, juce::Justification::centredLeft, false);

    // Glass reflection.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), 0, screen.getY(),
                                             juce::Colours::transparentWhite, 0, screen.getCentreY(), false));
    g.fillRoundedRectangle (screen, 4.0f);
}

//==============================================================================
RackView::RackView (FaseFielProcessor& p)
    : proc (p), display (p), kick (p, 0),
      mix    (p.apvts, "mix", "WET / DRY",
              "0 %: solo la pista original. 100 %: solo los samples. En medio: mezcla de los dos, siempre en fase."),
      output (p.apvts, "output", "SALIDA", "Volumen final del plugin.")
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    undoButton.setTooltip ("Deshacer el ultimo cambio");
    redoButton.setTooltip ("Rehacer lo que deshiciste");
    undoButton.onClick = [this] { proc.undoManager.undo(); refreshNow(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); refreshNow(); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);

    addAndMakeVisible (display);
    addAndMakeVisible (kick);
    addAndMakeVisible (mix);
    addAndMakeVisible (output);
    help.setContent (soundReplacementHelp(), purple.brighter (0.4f));
    addAndMakeVisible (help);
    setSize (designWidth, designHeight);
    startTimerHz (30);
}

//==============================================================================
FaseFielEditor::FaseFielEditor (FaseFielProcessor& p)
    : AudioProcessorEditor (p), proc (p), rack (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (rack);
    proc.addListener (this);

    // Drag the bottom-right corner to make the plugin bigger or smaller (50 % to 200 %).
    // The shape stays the same, and the size is saved with your session.
    constexpr double w = RackView::designWidth, h = RackView::designHeight;
    const double scale = juce::jlimit (0.5, 2.0, (double) proc.uiScale.load()); // read before any resize stores a new one
    setResizable (true, true);
    setResizeLimits ((int) (w * 0.5), (int) (h * 0.5), (int) (w * 2.0), (int) (h * 2.0));
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (w / h);

    setSize (juce::roundToInt (w * scale), juce::roundToInt (h * scale));
}

juce::File FaseFielEditor::findAudioFile (const juce::StringArray& items)
{
    for (auto item : items)
    {
        item = item.trim().unquoted();
        if (item.isEmpty())
            continue;

        juce::File f;
        if (item.startsWithIgnoreCase ("file:"))
            f = juce::URL (item).getLocalFile();
        else if (juce::File::isAbsolutePath (item))
            f = juce::File (item);

        if (f.existsAsFile() && f.hasFileExtension ("wav;wave;aif;aiff;aifc;flac;mp3;ogg"))
            return f;
    }
    return {};
}

void FaseFielEditor::dropItems (const juce::StringArray& items)
{
    rack.getKick().setDragHighlight (false);
    if (const auto f = findAudioFile (items); f != juce::File())
        rack.getKick().loadFile (f);
}

FaseFielEditor::~FaseFielEditor()
{
    proc.removeListener (this);
    setLookAndFeel (nullptr);
}

//==============================================================================
void HistoryButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    auto b = getLocalBounds().toFloat();
    auto circle = b.withTrimmedBottom (14.0f).withSizeKeepingCentre (34.0f, 34.0f);
    const float alpha = isEnabled() ? 1.0f : 0.35f;

    g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
    g.fillEllipse (circle.translated (0.0f, 1.5f));
    g.setColour (juce::Colour (down ? 0xff111316 : (highlighted && isEnabled() ? 0xff262a31 : 0xff1b1e23)));
    g.fillEllipse (circle);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawEllipse (circle, 1.0f);

    // Curved arrow.
    const auto c = circle.getCentre();
    const float r = 8.0f;
    juce::Path arc;
    const float a0 = redo ? -2.4f : 2.4f, a1 = redo ? 0.9f : -0.9f;
    arc.addCentredArc (c.x, c.y + 1.0f, r, r, 0.0f, a0, a1, true);
    g.setColour (purple.brighter (0.4f).withAlpha (alpha));
    g.strokePath (arc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const auto tip = arc.getCurrentPosition();
    const float dir = redo ? 1.0f : -1.0f;
    juce::Path head;
    head.addTriangle (tip.x + dir * 4.5f, tip.y + 1.5f, tip.x - dir * 2.5f, tip.y - 4.5f, tip.x - dir * 1.5f, tip.y + 5.0f);
    g.fillPath (head);

    g.setColour (Theme::text.withAlpha (0.8f * alpha));
    g.setFont (sans (8.5f, true));
    g.drawText (getButtonText(), b.removeFromBottom (12.0f), juce::Justification::centred, false);
}

void FaseFielEditor::resized()
{
    const float scale = (float) getWidth() / (float) RackView::designWidth;
    rack.setTransform (juce::AffineTransform::scale (scale));
    proc.uiScale.store (scale);
}

void RackView::timerCallback()
{
    display.update();
    kick.refresh();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());

    // Output meter: fast up, falls about 24 dB per second, peak marker held 1.5 s.
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float db = juce::Decibels::gainToDecibels (proc.outPeak[c].exchange (0.0f), -100.0f);
        const float shown = juce::jmax (db, meterDb[c] - 0.8f);
        if (std::abs (shown - meterDb[c]) > 0.05f) { meterDb[c] = shown; changed = true; }
        if (db >= holdDb[c] || --holdFrames[c] <= 0)
        {
            const float h = db >= holdDb[c] ? db : meterDb[c];
            if (std::abs (h - holdDb[c]) > 0.05f) changed = true;
            holdDb[c] = h;
            holdFrames[c] = 45;
        }
    }
    if (proc.outClipped.exchange (false)) { clipFrames = 75; changed = true; } // red light for 2.5 s
    else if (clipFrames > 0 && --clipFrames == 0) changed = true;

    if (changed)
        repaint (meterArea().expanded (2.0f).toNearestInt());
}

void RackView::mouseDown (const juce::MouseEvent& e)
{
    if (meterArea().contains (e.position)) // click the meter to clear the CLIP light
    {
        clipFrames = 0;
        holdDb[0] = holdDb[1] = -100.0f;
        repaint (meterArea().expanded (2.0f).toNearestInt());
    }
}

void RackView::drawMeter (juce::Graphics& g) const
{
    const auto area = meterArea();
    constexpr float minDb = -48.0f;
    const auto green = juce::Colour (0xff3ee07a), yellow = juce::Colour (0xffffd84a), red = juce::Colour (0xffff4a4a);

    g.setColour (juce::Colour (0xff0b0c0e).withAlpha (0.85f));
    g.fillRoundedRectangle (area, 6.0f);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (area, 6.0f, 1.0f);

    auto r = area.reduced (10.0f, 7.0f);
    auto top = r.removeFromTop (12.0f);
    g.setColour (text.withAlpha (0.75f));
    g.setFont (sans (9.5f, true));
    g.drawText ("SALIDA", top, juce::Justification::centredLeft, false);

    // CLIP light.
    auto clip = juce::Rectangle<float> (r.getRight() - 34.0f, r.getY() + 1.0f, 34.0f, 18.0f);
    const bool clipOn = clipFrames > 0;
    g.setColour (clipOn ? red : juce::Colour (0xff3a1d1d));
    g.fillRoundedRectangle (clip, 3.0f);
    if (clipOn)
    {
        g.setColour (red.withAlpha (0.35f));
        g.fillRoundedRectangle (clip.expanded (3.0f), 5.0f);
    }
    g.setColour (clipOn ? juce::Colours::white : juce::Colours::white.withAlpha (0.35f));
    g.setFont (sans (9.5f, true));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);

    auto bars = r.withTrimmedRight (42.0f);
    auto xOf = [&] (float db) { return bars.getX() + bars.getWidth() * juce::jlimit (0.0f, 1.0f, (db - minDb) / -minDb); };

    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (bars.getX(), bars.getY() + 1.0f + (float) c * 10.0f, bars.getWidth(), 7.0f);
        g.setColour (juce::Colour (0xff1c1f24));
        g.fillRoundedRectangle (bar, 2.0f);

        const float level = xOf (meterDb[c]);
        const float x6 = xOf (-6.0f), x1 = xOf (-1.0f);
        g.setColour (green);
        g.fillRect (bar.withRight (juce::jmin (level, x6)));
        if (level > x6) { g.setColour (yellow); g.fillRect (bar.withLeft (x6).withRight (juce::jmin (level, x1))); }
        if (level > x1) { g.setColour (red);    g.fillRect (bar.withLeft (x1).withRight (level)); }

        if (holdDb[c] > minDb)
        {
            const float hx = xOf (holdDb[c]);
            g.setColour (holdDb[c] > -1.0f ? red : (holdDb[c] > -6.0f ? yellow : green));
            g.fillRect (hx - 1.0f, bar.getY(), 2.0f, bar.getHeight());
        }
    }

    // Scale.
    g.setFont (sans (8.5f));
    g.setColour (text.withAlpha (0.5f));
    for (float db : { -36.0f, -24.0f, -12.0f, -6.0f, 0.0f })
        g.drawText (db == 0.0f ? "0" : juce::String ((int) db), juce::Rectangle<float> (xOf (db) - 12.0f, bars.getY() + 20.0f, 24.0f, 10.0f),
                    juce::Justification::centred, false);
}

void RackView::resized()
{
    undoButton.setBounds (622, 28, 52, 52);
    redoButton.setBounds (680, 28, 52, 52);
    kick.setBounds   (36, 110, 700, 280);
    mix.setBounds    (756, 160, 108, 150);
    output.setBounds (868, 178, 86, 120);
    display.setBounds (36, 414, 928, 212);

    // The help hotspot sits over "SOUND REPLACEMENT" (drawn in paint), with a small "?" after it.
    float titleX = 40.0f;
    if (brandLogo.isValid())
        titleX = 40.0f + 48.0f * (float) brandLogo.getWidth() / (float) brandLogo.getHeight() + 16.0f;
    const float titleW = juce::GlyphArrangement::getStringWidth (sans (31.0f, true), "SOUND REPLACEMENT");
    help.setBounds (juce::Rectangle<float> (titleX - 6.0f, 20.0f, titleW + 36.0f, 36.0f).toNearestInt());
}

void RackView::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Rack metal with a fine brushed texture.
    g.setGradientFill (juce::ColourGradient (metalLight, 0, 0, metalDark, 0, b.getBottom(), false));
    g.fillAll();
    juce::Random rng (42);
    for (int i = 0; i < 400; ++i)
    {
        const float yy = rng.nextFloat() * b.getHeight();
        g.setColour (juce::Colours::white.withAlpha (0.01f + 0.02f * rng.nextFloat()));
        g.drawHorizontalLine ((int) yy, 0.0f, b.getRight());
    }

    // Three rack units separated by seams, with rack ears and screws.
    const float seams[] = { 96.0f, 400.0f };
    for (float sy : seams)
    {
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (0.0f, sy, b.getWidth(), 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.fillRect (0.0f, sy + 2.0f, b.getWidth(), 1.0f);
    }
    for (float unitTop : { 0.0f, 98.0f, 402.0f })
    {
        const float unitBottom = unitTop == 0.0f ? 96.0f : (unitTop == 98.0f ? 400.0f : b.getBottom());
        for (float sx : { 14.0f, b.getRight() - 14.0f })
        {
            RackLookAndFeel::drawScrew (g, { sx, unitTop + 18.0f }, 5.0f);
            RackLookAndFeel::drawScrew (g, { sx, unitBottom - 18.0f }, 5.0f);
        }
    }

    // Header: LEO's LACH logo and the plugin's name on the left, the output meter on the right.
    auto titleX = 40.0f;
    if (brandLogo.isValid())
    {
        auto brand = juce::Rectangle<float> (40, 24, 136, 48);
        g.drawImage (brandLogo, brand, juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid
                                           | juce::RectanglePlacement::onlyReduceInSize);
        titleX = 40.0f + 48.0f * (float) brandLogo.getWidth() / (float) brandLogo.getHeight() + 16.0f;
    }

    g.setColour (purple.brighter (0.4f));
    g.setFont (sans (31.0f, true));
    g.drawText ("SOUND REPLACEMENT", juce::Rectangle<float> (titleX, 20, 420, 36), juce::Justification::centredLeft, false);
    g.setColour (text.withAlpha (0.75f));
    g.setFont (sans (11.5f));
    g.drawText (juce::String::fromUTF8 ("DRUM REPLACER  \xc2\xb7  SIEMPRE EN FASE  \xc2\xb7  arrastra tu sample sobre KICK SAMPLE"),
                juce::Rectangle<float> (titleX + 2.0f, 56, 520, 18), juce::Justification::centredLeft, false);

    drawMeter (g);

    // Master faceplate.
    auto master = juce::Rectangle<float> (746, 110, 218, 280);
    RackLookAndFeel::drawFaceplate (g, master);
    g.setColour (text);
    g.setFont (sans (18.0f, true));
    g.drawText ("MEZCLA", master.withHeight (50.0f), juce::Justification::centred, false);
    g.setColour (textDim);
    g.setFont (sans (10.0f, true));
    g.drawText ("DRY", juce::Rectangle<float> (750, 270, 40, 14), juce::Justification::centredLeft, false);
    g.drawText ("WET", juce::Rectangle<float> (830, 270, 40, 14), juce::Justification::centredRight, false);
}
