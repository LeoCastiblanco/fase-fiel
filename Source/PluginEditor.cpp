#include "PluginEditor.h"

using namespace Vintage;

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
    slider.setColour (juce::Slider::textBoxOutlineColourId, brass.withAlpha (0.3f));
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::black.withAlpha (0.35f));
    slider.setColour (juce::Slider::textBoxTextColourId, ivory);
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
    g.setColour (ivory);
    g.setFont (serif (13.0f, true));
    g.drawText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, false);
}

//==============================================================================
SlotPanel::SlotPanel (FaseFielProcessor& p, int s)
    : proc (p), slot (s),
      threshold (p.apvts, FaseFielProcessor::slotPrefix (s) + "threshold", "UMBRAL",
                 "Nivel a partir del cual se detecta un golpe. Gira a la izquierda para detectar golpes mas suaves."),
      hold      (p.apvts, FaseFielProcessor::slotPrefix (s) + "hold", "RETRIGGER",
                 "Tiempo minimo entre dos golpes. Subelo si salen golpes dobles."),
      focus     (p.apvts, FaseFielProcessor::slotPrefix (s) + "focus", "FOCO",
                 s == 0 ? "Frecuencia que escucha el detector (graves del bombo). Ayuda a ignorar la caja y los platos."
                        : "Frecuencia que escucha el detector (cuerpo de la caja). Ayuda a ignorar el bombo y los platos."),
      dynamics  (p.apvts, FaseFielProcessor::slotPrefix (s) + "dynamics", juce::String::fromUTF8 ("DIN\xc3\x81MICA"),
                 "0 %: todos los golpes suenan igual. 100 %: el sample sigue la fuerza del baterista."),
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

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &power, &polarity, &loadButton, &builtInButton,
             &threshold, &hold, &focus, &dynamics, &level, &offset })
        addAndMakeVisible (c);

    refresh();
}

void SlotPanel::loadFile (const juce::File& f)
{
    errorText = proc.loadSample (slot, f) ? juce::String() : "No se pudo abrir: " + f.getFileName();
    refresh();
}

bool SlotPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
            return true;
    return false;
}

void SlotPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragOver = false;
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg"))
        {
            loadFile (juce::File (f));
            break;
        }
    repaint();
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

void SlotPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto header = r.removeFromTop (34);
    power.setBounds (header.removeFromRight (62).reduced (0, 6));
    header.removeFromRight (8);
    lampArea = header.removeFromRight (26).withSizeKeepingCentre (22, 22);

    r.removeFromTop (8);
    tapeArea = r.removeFromTop (38);
    r.removeFromTop (8);
    auto buttons = r.removeFromTop (26);
    loadButton.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (4, 0));
    builtInButton.setBounds (buttons.reduced (4, 0));

    r.removeFromTop (10);
    auto bottom = r.removeFromBottom (24);
    polarity.setBounds (bottom.withSizeKeepingCentre (130, 22));

    const int rowH = (r.getHeight() - 10) / 2;
    auto row1 = r.removeFromTop (rowH);
    r.removeFromTop (10);
    auto row2 = r;
    const int colW = row1.getWidth() / 3;
    threshold.setBounds (row1.removeFromLeft (colW));
    hold.setBounds      (row1.removeFromLeft (colW));
    focus.setBounds     (row1);
    dynamics.setBounds  (row2.removeFromLeft (colW));
    level.setBounds     (row2.removeFromLeft (colW));
    offset.setBounds    (row2);
}

void SlotPanel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();

    // Recessed module plate.
    g.setGradientFill (juce::ColourGradient (panelLight, 0, 0, panel.darker (0.25f), 0, b.getHeight(), false));
    g.fillRoundedRectangle (b, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
    g.setColour (brass.withAlpha (0.35f));
    g.drawRoundedRectangle (b.reduced (3.5f), 4.0f, 1.0f);

    if (dragOver)
    {
        g.setColour (amber.withAlpha (0.18f));
        g.fillRoundedRectangle (b.reduced (4.0f), 4.0f);
        g.setColour (amber);
        g.drawRoundedRectangle (b.reduced (4.0f), 4.0f, 2.0f);
    }

    // Title.
    auto header = getLocalBounds().reduced (14, 10).removeFromTop (34);
    g.setColour (brass);
    g.setFont (serif (24.0f, true));
    g.drawText (slot == 0 ? "KICK" : "SNARE", header, juce::Justification::centredLeft, false);
    g.setColour (ivoryDark.withAlpha (0.7f));
    g.setFont (serif (12.0f));
    g.drawText (slot == 0 ? "bombo" : "caja", header.withTrimmedLeft (slot == 0 ? 66 : 88),
                juce::Justification::centredLeft, false);

    VintageLookAndFeel::drawLamp (g, lampArea.toFloat(), lampGlow);

    // Ivory "masking tape" label with the sample name.
    auto tape = tapeArea.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRect (tape.translated (1.5f, 2.0f));
    g.setGradientFill (juce::ColourGradient (ivory, tape.getX(), tape.getY(), ivoryDark, tape.getRight(), tape.getBottom(), false));
    g.fillRect (tape);
    g.setColour (ink.withAlpha (0.45f));
    g.setFont (serif (10.0f));
    g.drawText ("SAMPLE", tape.reduced (6.0f, 3.0f), juce::Justification::topLeft, false);
    g.setColour (errorText.isNotEmpty() ? juce::Colour (0xff9a2a1a) : ink);
    g.setFont (serif (16.0f, true));
    g.drawFittedText (errorText.isNotEmpty() ? errorText : sampleName,
                      tape.reduced (8.0f, 2.0f).withTrimmedTop (10.0f).toNearestInt(),
                      juce::Justification::centredLeft, 1, 0.8f);
}

//==============================================================================
FaseFielEditor::FaseFielEditor (FaseFielProcessor& p)
    : AudioProcessorEditor (p), proc (p), kick (p, 0), snare (p, 1),
      mix    (p.apvts, "mix", "WET / DRY",
              "0 %: solo la pista original. 100 %: solo los samples. En medio: mezcla de los dos, siempre en fase."),
      output (p.apvts, "output", "SALIDA", "Volumen final del plugin.")
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (kick);
    addAndMakeVisible (snare);
    addAndMakeVisible (mix);
    addAndMakeVisible (output);
    setSize (920, 570);
    startTimerHz (30);
}

FaseFielEditor::~FaseFielEditor()
{
    setLookAndFeel (nullptr);
}

void FaseFielEditor::timerCallback()
{
    kick.refresh();
    snare.refresh();
}

void FaseFielEditor::resized()
{
    kick.setBounds  (36, 96, 330, 440);
    snare.setBounds (378, 96, 330, 440);
    mix.setBounds    (724, 150, 156, 170);
    output.setBounds (744, 360, 116, 125);
}

void FaseFielEditor::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Walnut side cheeks.
    auto drawWood = [&g] (juce::Rectangle<float> r)
    {
        g.setGradientFill (juce::ColourGradient (woodLight, r.getX(), 0, woodDark, r.getRight(), 0, false));
        g.fillRect (r);
        juce::Random rng (7);
        for (int i = 0; i < 40; ++i)
        {
            const float x = r.getX() + rng.nextFloat() * r.getWidth();
            g.setColour (juce::Colours::black.withAlpha (0.08f + 0.1f * rng.nextFloat()));
            juce::Path grain;
            grain.startNewSubPath (x, 0);
            for (float y = 0; y < r.getBottom(); y += 40.0f)
                grain.lineTo (x + 2.0f * std::sin (y * 0.02f + (float) i), y);
            g.strokePath (grain, juce::PathStrokeType (0.8f + rng.nextFloat()));
        }
    };
    drawWood (b.withWidth (18.0f));
    drawWood (b.withLeft (b.getRight() - 18.0f));

    // Main faceplate.
    const auto face = b.reduced (18.0f, 0.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a2f29), face.getX(), face.getY(),
                                             juce::Colour (0xff1c1714), face.getX(), face.getBottom(), false));
    g.fillRect (face);

    // Subtle brushed texture.
    juce::Random rng (42);
    for (int i = 0; i < 260; ++i)
    {
        const float y = face.getY() + rng.nextFloat() * face.getHeight();
        g.setColour (juce::Colours::white.withAlpha (0.012f + 0.015f * rng.nextFloat()));
        g.drawHorizontalLine ((int) y, face.getX(), face.getRight());
    }

    // Screws.
    for (auto pt : { juce::Point<float> (32, 16), { b.getRight() - 32, 16 },
                     { 32, b.getBottom() - 16 }, { b.getRight() - 32, b.getBottom() - 16 } })
        VintageLookAndFeel::drawScrew (g, pt, 6.0f, pt.x * 0.7f);

    // Header: name plate.
    g.setColour (brass);
    g.setFont (serif (40.0f, true));
    g.drawText ("Fase Fiel", juce::Rectangle<float> (48, 18, 400, 50), juce::Justification::centredLeft, false);
    g.setColour (ivoryDark);
    g.setFont (serif (13.0f));
    g.drawText (juce::String::fromUTF8 ("DRUM REPLACER  \xc2\xb7  SIEMPRE EN FASE"), juce::Rectangle<float> (240, 32, 400, 30),
                juce::Justification::centredLeft, false);

    auto badge = juce::Rectangle<float> (b.getRight() - 196, 26, 140, 34);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillRoundedRectangle (badge.translated (1, 2), 3.0f);
    g.setGradientFill (juce::ColourGradient (brass.brighter (0.3f), badge.getX(), badge.getY(),
                                             brassDark, badge.getX(), badge.getBottom(), false));
    g.fillRoundedRectangle (badge, 3.0f);
    g.setColour (ink);
    g.setFont (serif (14.0f, true));
    g.drawText ("MODELO 74", badge, juce::Justification::centred, false);

    g.setColour (brass.withAlpha (0.5f));
    g.drawHorizontalLine (84, 36.0f, b.getRight() - 36.0f);

    // Master section.
    auto master = juce::Rectangle<float> (720, 96, 164, 440);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (master, 6.0f);
    g.setColour (brass.withAlpha (0.35f));
    g.drawRoundedRectangle (master.reduced (3.5f), 4.0f, 1.0f);
    g.setColour (brass);
    g.setFont (serif (20.0f, true));
    g.drawText ("MEZCLA", master.withHeight (50.0f), juce::Justification::centred, false);

    // DRY / WET marks at the ends of the big knob's scale.
    g.setColour (ivoryDark);
    g.setFont (serif (11.0f, true));
    g.drawText ("DRY", juce::Rectangle<float> (728, 284, 40, 14), juce::Justification::centredLeft, false);
    g.drawText ("WET", juce::Rectangle<float> (836, 284, 40, 14), juce::Justification::centredRight, false);

    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0;
    g.setColour (ivoryDark.withAlpha (0.7f));
    g.setFont (serif (11.0f));
    g.drawFittedText ("Latencia " + juce::String (proc.getLatencySamples() * 1000.0 / sr, 1)
                          + " ms\n(tu DAW la compensa)",
                      juce::Rectangle<int> (724, 494, 156, 34), juce::Justification::centred, 2);

    // Footer hint.
    g.setColour (ivoryDark.withAlpha (0.6f));
    g.setFont (serif (12.0f));
    g.drawText (juce::String::fromUTF8 ("Arrastra tu sample (WAV / AIFF) sobre KICK o SNARE  \xc2\xb7  doble clic en un mando = valor inicial"),
                juce::Rectangle<float> (36, 540, 848, 24), juce::Justification::centred, false);
}
