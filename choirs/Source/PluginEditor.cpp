#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Console;
using Stage = LevelProcessor::Stage;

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
    juce::String timeString (double seconds)
    {
        const int s = juce::jmax (0, (int) seconds);
        return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
    }

    float peakHeight (float linear) // 0..1 on a 60 dB scale
    {
        if (linear <= 1.0e-6f) return 0.0f;
        return juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (linear) + 60.0f) / 60.0f);
    }

    constexpr float curveRangeDb = 24.0f;
    // The name on the header (white + amber).
    const char* const productFirst = "LEVEL";
    const char* const productSecond = "CHOIRS";
}

namespace { const juce::Colour essPink (0xffe9a0a0); } // the "s" sounds ESES is moving

/** Each coro's colour: its track colour in Ableton, or one of these (no blues or pinks, so the
    breaths and the de-esser still stand out). */
static juce::Colour choirColour (LevelProcessor& p, int index)
{
    const auto tc = p.getTrackColour();
    if (tc.getAlpha() > 0) return tc.getBrightness() < 0.45f ? tc.withBrightness (0.7f) : tc;
    static const juce::uint32 palette[] = { 0xffffb341, 0xff7ed957, 0xffb48cff, 0xffff7a3d,
                                            0xfff2e05a, 0xff3fd0a8, 0xffc5e86c, 0xffe0a070 };
    return juce::Colour (palette[(size_t) juce::jmax (0, index) % 8]);
}

/** Breaths are light blue, unless the coro itself is blue: then they go white. */
static juce::Colour breathColourFor (juce::Colour wave)
{
    const float dh = std::abs (wave.getHue() - Console::air.getHue());
    const bool blueish = juce::jmin (dh, 1.0f - dh) < 0.09f && wave.getSaturation() > 0.25f;
    return blueish ? Console::cream : Console::air;
}

//==============================================================================
LabelledKnob::LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                            const juce::String& t, const juce::String& tip, juce::Colour accent)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::black.withAlpha (0.35f));
    slider.setColour (juce::Slider::textBoxTextColourId, Console::cream);
    slider.setTooltip (tip);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void LabelledKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedTop (20));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setFont (wide (11.5f, 0.2f));
    g.setColour (cream);
    g.drawFittedText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, 1, 0.7f);
}

//==============================================================================
LevelScreen::LevelScreen (LevelProcessor& p) : proc (p)
{
    // No help box over the wave: it hid what LEO was editing (the help is in the README).

}

juce::Rectangle<float> LevelScreen::wave() const
{
    return getLocalBounds().toFloat().reduced (14.0f, 0.0f).withTrimmedTop (compact ? 4.0f : 30.0f)
                                                            .withTrimmedBottom (compact ? 4.0f : 14.0f).withTrimmedRight (34.0f);
}

bool LevelScreen::laneSamples (double& origin, double& h, int& n) const
{
    const auto st = proc.getStage();
    const bool recording = st == Stage::capturing || st == Stage::armed;
    n = totalFrames();
    if (recording) { origin = (double) proc.getCaptureOrigin(); h = proc.getCaptureRate() * LevelEngine::hopSeconds; }
    else           { origin = (double) disp.origin; h = (double) disp.hop; }
    return n > 0 && h > 0.0;
}

void LevelScreen::pullView()
{
    double origin, h; int n;
    if (song == nullptr || song->end <= song->start || ! laneSamples (origin, h, n)) return;
    viewStart = (song->start - origin) / h / n;
    viewLen = (song->end - song->start) / h / n;
    songChanges = song->changes;
}

void LevelScreen::pushView()
{
    double origin, h; int n;
    if (song == nullptr || ! laneSamples (origin, h, n)) return;
    const double ext = juce::jmax (1.0, song->extentEnd - song->extentStart);
    double len = juce::jlimit (juce::jmin (ext, 200.0 * h), ext, viewLen * n * h);
    double start = juce::jlimit (song->extentStart, song->extentEnd - len, origin + viewStart * n * h);
    song->start = start; song->end = start + len;
    song->whole = len >= ext * 0.999;
    ++song->changes;
    pullView();
}

int LevelScreen::totalFrames() const
{
    const auto st = proc.getStage();
    if (st == Stage::capturing || st == Stage::armed) return (int) live.size();
    return (int) disp.peak.size();
}

void LevelScreen::clampView()
{
    if (song != nullptr) return; // lanes: pushView() keeps the song's view in range
    const int n = totalFrames();
    const double minLen = n > 0 ? juce::jmin (1.0, 200.0 / n) : 1.0; // about one second at most zoom
    viewLen = juce::jlimit (minLen, 1.0, viewLen);
    viewStart = juce::jlimit (0.0, 1.0 - viewLen, viewStart);
}

int LevelScreen::frameAt (float x) const
{
    const auto w = wave();
    const double frac = viewStart + viewLen * (double) (x - w.getX()) / (double) w.getWidth();
    return (int) std::floor (frac * totalFrames());
}

float LevelScreen::xOfFrame (double f) const
{
    const auto w = wave();
    const int n = juce::jmax (1, totalFrames());
    return w.getX() + (float) (((f / n) - viewStart) / viewLen) * w.getWidth();
}

int LevelScreen::segmentAt (float x, bool breathsOnly) const
{
    if (disp.segments.empty() || disp.peak.empty()) return -1;
    const auto w = wave();
    const double framesPerPixel = viewLen * (double) totalFrames() / (double) w.getWidth();
    const int f = frameAt (x);
    const int tol = juce::jmax (1, (int) std::ceil (5.0 * framesPerPixel));
    int best = -1, bestDist = tol + 1;
    for (int i = 0; i < (int) disp.segments.size(); ++i)
    {
        const auto& s = disp.segments[(size_t) i];
        if (s.user || (breathsOnly && ! s.breath)) continue;
        const int d = f < s.start ? s.start - f : (f >= s.end ? f - s.end + 1 : 0);
        if (d < bestDist) { bestDist = d; best = i; }
    }
    return best;
}

void LevelScreen::update()
{
    const auto st = proc.getStage();
    bool changed = st != shownStage;
    if (st == Stage::capturing || st == Stage::armed)
    {
        const auto before = live.size();
        proc.copyLivePeaks (live);
        changed = changed || live.size() != before;
        if (song == nullptr) { viewStart = 0.0; viewLen = 1.0; }
    }
    if (proc.getDisplay (disp, generation))
    {
        changed = true;
        if (selected >= (int) disp.segments.size()) selected = -1;
        clampView();
    }
    if (st == Stage::locating && proc.isHostPlaying())
    {
        const auto pos = proc.getPlayPosition();
        if (pos != shownPos) { shownPos = pos; changed = true; }
    }
    else if (st == Stage::ready && proc.getPreviewPosition() >= 0)
    {
        const auto pos = proc.getPreviewPosition();
        if (pos != shownPos) { shownPos = pos; changed = true; }
    }
    else if (st == Stage::ready && proc.isHostPlaying())
    {
        const auto pos = proc.getPlayPosition();
        if (pos != shownPos)
        {
            shownPos = pos;
            changed = true;
            // Zoomed in: follow the song.
            if ((song != nullptr ? ! song->whole : viewLen < 0.999) && disp.hop > 0)
            {
                const double frac = (double) (pos - disp.origin) / disp.hop / juce::jmax (1, totalFrames());
                if (frac > viewStart + viewLen * 0.92 || frac < viewStart)
                {
                    viewStart = frac - viewLen * 0.1;
                    clampView();
                    pushView();
                }
            }
        }
    }
    else if (shownPos != -1)
    {
        shownPos = -1;
        changed = true;
    }
    if (st != shownStage) changed = true;
    if (song != nullptr && song->changes != songChanges) changed = true;
    pullView();
    if (st == Stage::locating || st == Stage::analysing)
    {
        const int phase = (int) ((juce::Time::getMillisecondCounter() / 450) % 2);
        if (phase != blinkPhase) { blinkPhase = phase; changed = true; } // the "UBICANDO" light blinks
    }
    if (! juce::approximatelyEqual (proc.getHostBpm(), shownBpm) || proc.getBeatsPerBar() != shownPerBar)
    {
        shownBpm = proc.getHostBpm(); shownPerBar = proc.getBeatsPerBar(); changed = true;
    }
    shownStage = st;
    if (changed) repaint();
}

void LevelScreen::paint (juce::Graphics& g)
{
    pullView();
    const auto b = getLocalBounds().toFloat();
    g.setColour (screen);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (b.reduced (0.5f), 8.0f, 1.0f);

    const auto w = wave();
    const float mid = w.getCentreY(), half = w.getHeight() * 0.5f;

    // Grid: 0 dB line of the volume curve and +-12 dB.
    const bool emptyScreen = proc.getStage() == Stage::empty;
    for (int db : { -12, 0, 12 })
    {
        if (emptyScreen) break;
        const float y = mid - (float) db / curveRangeDb * half;
        g.setColour (db == 0 ? edge.brighter (0.2f) : edge.withAlpha (0.6f));
        if (db == 0) g.drawHorizontalLine ((int) y, w.getX(), w.getRight());
        else
        {
            const float dash[] = { 3.0f, 5.0f };
            g.drawDashedLine (juce::Line<float> (w.getX(), y, w.getRight(), y), dash, 2, 0.8f);
        }
        if (compact && db != 0) continue;
        g.setFont (mono (10.0f));
        g.setColour (textDim);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (w.getRight() + 4.0f, y - 7.0f, 30.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }

    // Legend.
    if (! compact)
    {
        auto top = b.withHeight (28.0f).reduced (16.0f, 0.0f);
        g.setFont (wide (10.5f, 0.18f));
        auto item = [&] (juce::Colour c, const juce::String& text, bool line)
        {
            auto r = top.removeFromLeft (14.0f).withSizeKeepingCentre (12.0f, line ? 2.0f : 8.0f);
            g.setColour (c);
            g.fillRoundedRectangle (r, 1.0f);
            g.setColour (textDim);
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 8.0f;
            g.drawText (text, top.removeFromLeft (tw), juce::Justification::centredLeft, false);
            top.removeFromLeft (12.0f);
        };
        item (original, "ORIGINAL", true);
        item (amber, "NIVELADA", false);
        item (air, "RESPIRACIONES", false);
        item (cream, "VOLUMEN", true);
        if (! disp.ess.empty()) item (essPink, "DE-ESSER", false);
    }

    const auto st = proc.getStage();
    const bool recording = st == Stage::capturing || st == Stage::armed;
    const int n = totalFrames();

    if ((n == 0 || st == Stage::empty || st == Stage::loading) && compact)
    {
        g.setFont (wide (11.0f, 0.15f));
        g.setColour (textDim);
        const auto title = st == Stage::armed   ? juce::String::fromUTF8 ("LISTO · DALE PLAY A LA CANCIÓN")
                         : st == Stage::loading ? (juce::String::fromUTF8 ("CARGANDO LA VOZ... ") + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %")
                                                : juce::String::fromUTF8 ("ARRASTRA AQUÍ LA VOZ DE ESTE CORO   ·   O CAPTURA CON PLAY");
        g.drawText (title, w, juce::Justification::centred, false);
        return;
    }
    if (n == 0 || st == Stage::empty || st == Stage::loading)
    {
        g.setFont (wide (15.0f, 0.2f));
        g.setColour (cream.withAlpha (0.85f));
        const auto title = st == Stage::armed   ? juce::String::fromUTF8 ("LISTO · DALE PLAY A LA CANCIÓN")
                         : st == Stage::loading ? (juce::String::fromUTF8 ("CARGANDO LA VOZ... ") + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %")
                                                : juce::String::fromUTF8 ("ARRASTRA AQUÍ LA VOZ   ·   O CAPTURA CON PLAY");
        g.drawText (title, w.withTrimmedBottom (40.0f), juce::Justification::centred, false);
        if (st == Stage::empty || st == Stage::failed)
        {
            g.setFont (font (13.0f));
            g.setColour (textDim);
            g.drawText (juce::String::fromUTF8 ("Rápido: consolida el clip de la voz (Cmd+J) y arrástralo aquí, o usa CARGAR VOZ. Se analiza al instante."),
                        w.withTrimmedTop (10.0f), juce::Justification::centred, false);
            g.drawText (juce::String::fromUTF8 ("También: CAPTURAR, PLAY a la canción y STOP (o congela la pista con Freeze)."),
                        w.withTrimmedTop (50.0f), juce::Justification::centred, false);
        }
        return;
    }

    // Column by column: the leveled voice (filled), breaths in blue, the original as a grey outline.
    std::vector<float> lin;
    if (! recording && ! disp.curveDb.empty())
    {
        lin.resize (disp.curveDb.size());
        for (size_t i = 0; i < lin.size(); ++i) lin[i] = disp.curveDb[i] <= -79.9f ? 0.0f : std::pow (10.0f, disp.curveDb[i] / 20.0f);
    }
    std::vector<std::uint8_t> isBreath;
    if (! recording)
    {
        isBreath.assign ((size_t) n, 0);
        for (const auto& s : disp.segments)
            if (s.breath) for (int f = juce::jmax (0, s.start); f < juce::jmin (n, s.end); ++f) isBreath[(size_t) f] = 1;
    }

    g.saveState();
    g.reduceClipRegion (w.toNearestInt());
    // Breath regions shaded.
    if (! recording)
        for (int i = 0; i < (int) disp.segments.size(); ++i)
        {
            const auto& s = disp.segments[(size_t) i];
            if (! s.breath) continue;
            const float x0 = xOfFrame (s.start), x1 = xOfFrame (s.end);
            if (x1 < w.getX() || x0 > w.getRight()) continue;
            g.setColour (air.withAlpha (i == selected ? 0.22f : (i == hovered ? 0.15f : 0.08f)));
            g.fillRect (juce::Rectangle<float> (x0, w.getY(), juce::jmax (1.0f, x1 - x0), w.getHeight()));
        }

    // Pieces of the voice cut by hand: a thin line at each cut, a light wash if moved.
    if (! recording)
        for (int i = 0; i < (int) disp.segments.size(); ++i)
        {
            const auto& s = disp.segments[(size_t) i];
            if (! s.user) continue;
            const float x0 = xOfFrame (s.start), x1 = xOfFrame (s.end);
            if (x1 < w.getX() || x0 > w.getRight()) continue;
            if (std::abs (s.offsetDb) > 0.01f || i == selected)
            {
                g.setColour (cream.withAlpha (i == selected ? 0.12f : 0.06f));
                g.fillRect (juce::Rectangle<float> (x0, w.getY(), juce::jmax (1.0f, x1 - x0), w.getHeight()));
            }
            g.setColour (cream.withAlpha (0.55f));
            g.drawVerticalLine ((int) x0, w.getY(), w.getBottom());
            g.drawVerticalLine ((int) x1, w.getY(), w.getBottom());
        }

    // The piece being chosen right now (drag sideways).
    if (selecting && selB > selA)
    {
        const float x0 = xOfFrame (selA), x1 = xOfFrame (selB);
        g.setColour (cream.withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float> (x0, w.getY(), juce::jmax (1.0f, x1 - x0), w.getHeight()));
        g.setColour (cream.withAlpha (0.8f));
        g.drawVerticalLine ((int) x0, w.getY(), w.getBottom());
        g.drawVerticalLine ((int) x1, w.getY(), w.getBottom());
    }

    const int cols = (int) w.getWidth();
    juce::Path origTop, origBottom;
    juce::Path edgeTop, edgeBottom; // the leveled wave's outline, lit like neon
    bool edgeOpen = false;
    juce::ColourGradient neon (waveColour.withAlpha (0.85f), 0.0f, mid - half, waveColour.withAlpha (0.85f), 0.0f, mid + half, false);
    neon.addColour (0.5, juce::Colour (0xffffc95a));   // warm gold in the middle
    neon.addColour (0.3, juce::Colour (0xffffb83d));
    neon.addColour (0.7, juce::Colour (0xffffb83d));
    for (int c = 0; c < cols; ++c)
    {
        const int f0 = (int) std::floor ((viewStart + viewLen * c / cols) * n);
        const int f1 = juce::jmax (f0 + 1, (int) std::floor ((viewStart + viewLen * (c + 1) / cols) * n));
        float po = 0.0f, pl = 0.0f;
        bool br = false, es = false;
        for (int f = juce::jmax (0, f0); f < juce::jmin (n, f1); ++f)
        {
            const float pk = LevelEngine::decodePeak (recording ? live[(size_t) f] : disp.peak[(size_t) f]);
            po = juce::jmax (po, pk);
            const float gain = lin.empty() ? 1.0f : lin[(size_t) juce::jmin (f, (int) lin.size() - 1)];
            pl = juce::jmax (pl, pk * gain);
            if (! isBreath.empty() && isBreath[(size_t) f]) br = true;
            if (! recording && (size_t) f < disp.ess.size() && disp.ess[(size_t) f]) es = true;
        }
        const float x = w.getX() + (float) c + 0.5f;
        const float hl = peakHeight (pl) * half * 0.96f;
        if (recording)   g.setColour (rec.withAlpha (0.85f));
        else if (br)     g.setColour (breathColourFor (waveColour).withAlpha (0.85f));
        else if (es)     g.setColour (essPink.withAlpha (0.9f));
        else             g.setGradientFill (neon); // warm gold, deeper amber at the edges
        if (hl > 0.3f) g.drawVerticalLine ((int) x, mid - hl, mid + hl);
        if (! recording && ! br && ! es && hl > 0.3f)
        {
            if (! edgeOpen) { edgeTop.startNewSubPath (x, mid - hl); edgeBottom.startNewSubPath (x, mid + hl); edgeOpen = true; }
            else { edgeTop.lineTo (x, mid - hl); edgeBottom.lineTo (x, mid + hl); }
        }
        else edgeOpen = false;
        const float ho = peakHeight (po) * half * 0.96f;
        if (c == 0) { origTop.startNewSubPath (x, mid - ho); origBottom.startNewSubPath (x, mid + ho); }
        else { origTop.lineTo (x, mid - ho); origBottom.lineTo (x, mid + ho); }
    }
    if (! recording)
    {
        // Neon edge: a soft glow plus a thin bright line on the leveled wave.
        g.setColour (juce::Colour (0xffff9d1e).withAlpha (0.16f));
        g.strokePath (edgeTop, juce::PathStrokeType (4.0f));
        g.strokePath (edgeBottom, juce::PathStrokeType (4.0f));
        g.setColour (juce::Colour (0xffffd88a).withAlpha (0.75f));
        g.strokePath (edgeTop, juce::PathStrokeType (1.0f));
        g.strokePath (edgeBottom, juce::PathStrokeType (1.0f));
        g.setColour (juce::Colour (0xffb9b0a3).withAlpha (0.55f));
        g.strokePath (origTop, juce::PathStrokeType (1.0f));
        g.strokePath (origBottom, juce::PathStrokeType (1.0f));
    }

    // The volume curve.
    if (! recording && ! disp.curveDb.empty())
    {
        juce::Path curve;
        bool started = false;
        for (int c = 0; c < cols; c += 1)
        {
            const int fr = (int) std::floor ((viewStart + viewLen * (c + 0.5) / cols) * n);
            if (fr < 0 || fr >= (int) disp.curveDb.size()) { if (started && fr >= 0) break; continue; }
            const int f = fr;
            const float y = mid - juce::jlimit (-curveRangeDb, curveRangeDb, disp.curveDb[(size_t) f]) / curveRangeDb * half;
            const float x = w.getX() + (float) c;
            if (! started) { curve.startNewSubPath (x, y); started = true; } else curve.lineTo (x, y);
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.strokePath (curve, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved));
        g.setColour (cream);
        g.strokePath (curve, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
    }

    // Selected breath: its own volume.
    if (! recording && juce::isPositiveAndBelow (selected, (int) disp.segments.size()))
    {
        const auto& s = disp.segments[(size_t) selected];
        const float x0 = xOfFrame (s.start), x1 = xOfFrame (s.end);
        const auto edgeCol = s.user ? cream : air;
        g.setColour (edgeCol);
        g.drawRect (juce::Rectangle<float> (x0, w.getY() + 1.0f, juce::jmax (2.0f, x1 - x0), w.getHeight() - 2.0f), 1.2f);
        const auto dbText = juce::String (s.offsetDb > 0.05f ? "+" : "") + juce::String (s.offsetDb, 1) + " dB";
        const auto label = s.breath ? juce::String::fromUTF8 ("RESPIRACIÓN ") + dbText
                                    : (s.user ? juce::String ("VOZ ") + dbText : juce::String ("VOZ"));
        g.setFont (mono (11.0f));
        const auto lr = juce::Rectangle<float> (juce::jlimit (w.getX(), w.getRight() - 170.0f, (x0 + x1) * 0.5f - 85.0f), w.getY() + 6.0f, 170.0f, 18.0f);
        g.setColour (juce::Colour (0xe0141312));
        g.fillRoundedRectangle (lr, 4.0f);
        g.setColour (edgeCol);
        g.drawText (label, lr, juce::Justification::centred, false);
    }

    // While drawing the white line: how many dB right under the mouse.
    if (drawingHand)
    {
        const auto txt = juce::String (drawCursorDb > 0.05f ? "+" : "") + juce::String (drawCursorDb, 1) + " dB";
        g.setFont (mono (11.0f));
        const auto lr = juce::Rectangle<float> (juce::jlimit (w.getX(), w.getRight() - 80.0f, drawCursorX - 40.0f), w.getY() + 6.0f, 80.0f, 18.0f);
        g.setColour (juce::Colour (0xe0141312));
        g.fillRoundedRectangle (lr, 4.0f);
        g.setColour (cream);
        g.drawText (txt, lr, juce::Justification::centred, false);
    }
    // Preview playhead (Cmd + click).
    if (st == Stage::ready && proc.getPreviewPosition() >= 0 && disp.hop > 0)
    {
        const float x = xOfFrame ((double) proc.getPreviewPosition() / disp.hop);
        if (x >= w.getX() && x <= w.getRight())
        {
            g.setColour (amber);
            g.drawVerticalLine ((int) x, w.getY(), w.getBottom());
            g.drawVerticalLine ((int) x + 1, w.getY(), w.getBottom());
        }
    }
    // Playhead.
    if (st == Stage::ready && proc.isHostPlaying() && disp.hop > 0)
    {
        const double f = (double) (proc.getPlayPosition() - disp.origin) / disp.hop;
        const float x = xOfFrame (f);
        if (x >= w.getX() && x <= w.getRight())
        {
            g.setColour (cream.withAlpha (0.9f));
            g.drawVerticalLine ((int) x, w.getY(), w.getBottom());
        }
    }
    g.restoreState();

    // A loaded voice waiting to find its place in the song.
    if (st == Stage::locating)
    {
        const auto secs = proc.getLocateSeconds();
        const auto text = secs < 0.5 ? juce::String::fromUTF8 ("VOZ CARGADA · DALE PLAY EN CUALQUIER PARTE DE LA CANCIÓN")
                                     : juce::String::fromUTF8 ("ESCUCHANDO DÓNDE VA LA VOZ... ") + juce::String ((int) secs) + " s";
        g.setFont (wide (12.0f, 0.15f));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 40.0f;
        const auto r = juce::Rectangle<float> (w.getCentreX() - tw * 0.5f, w.getY() + 8.0f, tw, 28.0f);
        g.setColour (juce::Colour (0xe8141312));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (amber);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.drawText (text, r, juce::Justification::centred, false);
    }

    // Ableton's bars (like the other LACH plugins): a faint line at every bar, its number below.
    if (! emptyScreen && n > 0 && proc.getHostBpm() > 1.0 && (st == Stage::ready || recording))
    {
        const double rate = recording ? proc.getCaptureRate() : disp.sampleRate;
        const double h = recording ? rate * LevelEngine::hopSeconds : (double) juce::jmax (1, disp.hop);
        const double origin = (double) (recording ? proc.getCaptureOrigin() : disp.origin);
        const double beat = 60.0 / proc.getHostBpm() * 4.0 / juce::jmax (1, proc.getBeatUnit()) * rate;
        const int perBar = juce::jmax (1, proc.getBeatsPerBar());
        const double barLen = beat * perBar;
        if (rate > 0.0 && barLen > 1.0)
        {
            const double s0 = origin + viewStart * n * h, s1 = origin + (viewStart + viewLen) * n * h;
            const float barPx = (float) (barLen / ((s1 - s0) / w.getWidth()));
            const float beatPx = barPx / (float) perBar;
            const int every = barPx >= 34.0f ? 1 : (barPx >= 17.0f ? 2 : (barPx >= 8.0f ? 4 : (barPx >= 4.0f ? 8 : 16)));
            g.saveState();
            g.reduceClipRegion (w.toNearestInt());
            g.setFont (mono (10.0f));
            const auto firstBeat = (juce::int64) std::floor (s0 / beat);
            const auto lastBeat = (juce::int64) std::ceil (s1 / beat);
            for (auto k = juce::jmax ((juce::int64) 0, firstBeat); k <= lastBeat; ++k)
            {
                const bool isBar = k % perBar == 0;
                if (! isBar && beatPx < 22.0f) continue;
                const auto barNo = k / perBar + 1;
                if (isBar && (barNo - 1) % every != 0) continue;
                const float x = xOfFrame (((double) k * beat - origin) / h);
                g.setColour (isBar ? cream.withAlpha (0.13f) : cream.withAlpha (0.05f));
                g.drawVerticalLine ((int) x, w.getY(), w.getBottom());
                if (! isBar || ! showBars) continue;
                const auto label = juce::String (barNo);
                const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 8.0f;
                const auto box = juce::Rectangle<float> (x + 2.0f, w.getBottom() - 16.0f, tw, 13.0f);
                g.setColour (juce::Colour (0xd0141312));
                g.fillRoundedRectangle (box, 3.0f);
                g.setColour (cream.withAlpha (0.8f));
                g.drawText (label, box, juce::Justification::centred, false);
            }
            g.restoreState();
        }
    }

    // Is it ready to edit? A clear light at the top right of the screen.
    if (! emptyScreen && ! recording && st != Stage::failed && getHeight() >= 80)
    {
        const bool ready = st == Stage::ready;
        const auto text = ready ? juce::String::fromUTF8 ("LISTO PARA EDITAR")
                                : (st == Stage::locating ? juce::String::fromUTF8 ("UBICANDO LA VOZ...") : juce::String::fromUTF8 ("ANALIZANDO... ") + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %");
        const auto col = ready ? juce::Colour (0xff3ddc6a) : amber;
        // Small (LEO: the big pill covered the wave).
        g.setFont (wide (7.5f, 0.12f));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 20.0f;
        const auto r = juce::Rectangle<float> (b.getRight() - 10.0f - tw, 5.0f, tw, 12.0f);
        g.setColour (juce::Colour (0xd0141312));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (col.withAlpha (ready ? 0.5f : 0.8f));
        g.drawRoundedRectangle (r, 6.0f, 0.8f);
        const bool on = ready || (juce::Time::getMillisecondCounter() / 450) % 2 == 0;
        g.setColour (on ? col : col.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (r.getX() + 5.0f, r.getCentreY() - 2.5f, 5.0f, 5.0f));
        g.setColour (col);
        g.drawText (text, r.withTrimmedLeft (13.0f).withTrimmedRight (4.0f), juce::Justification::centredLeft, false);
    }

    // Bottom: time / zoom.
    if (compact) return;
    g.setFont (mono (10.0f));
    g.setColour (textDim);
    const double sr = juce::jmax (1.0, recording ? proc.getCaptureRate() : disp.sampleRate);
    const double hop = recording ? sr * LevelEngine::hopSeconds : (double) juce::jmax (1, disp.hop);
    const double t0 = viewStart * n * hop / sr, t1 = (viewStart + viewLen) * n * hop / sr;
    g.drawText (timeString (t0), juce::Rectangle<float> (w.getX(), w.getBottom(), 80.0f, 14.0f), juce::Justification::centredLeft, false);
    g.drawText (timeString (t1), juce::Rectangle<float> (w.getRight() - 80.0f, w.getBottom(), 80.0f, 14.0f), juce::Justification::centredRight, false);
    if (viewLen < 0.999)
        g.drawText ("ZOOM x" + juce::String (1.0 / viewLen, 1), juce::Rectangle<float> (w.getCentreX() - 60.0f, w.getBottom(), 120.0f, 14.0f),
                    juce::Justification::centred, false);
}

void LevelScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    pullView();
    if (totalFrames() == 0) return;
    if (std::abs (d.deltaX) > std::abs (d.deltaY) || e.mods.isShiftDown())
    {
        // sideways: trackpad swipe, or Shift + mouse wheel
        viewStart -= wheelPanAmount (d) * viewLen;
    }
    else
    {
        // plain wheel (or Cmd + wheel): zoom where the mouse is
        const auto w = wave();
        const double frac = viewStart + viewLen * (double) (e.position.x - w.getX()) / w.getWidth();
        const double newLen = viewLen * wheelZoomFactor (d); // reversed for LEO: wheel forward zooms out
        viewStart = frac - (frac - viewStart) * (newLen / viewLen);
        viewLen = newLen;
    }
    clampView();
    pushView();
    repaint();
}

void LevelScreen::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    const auto w = wave();
    const double frac = viewStart + viewLen * (double) (e.position.x - w.getX()) / w.getWidth();
    const double newLen = viewLen / juce::jmax (0.1f, scale);
    viewStart = frac - (frac - viewStart) * (newLen / viewLen);
    viewLen = newLen;
    clampView();
    pushView();
    repaint();
}

int LevelScreen::voicePieceAtX (float x) const
{
    const int f = frameAt (x);
    for (int i = 0; i < (int) disp.segments.size(); ++i)
    {
        const auto& sg = disp.segments[(size_t) i];
        if (sg.user && f >= sg.start && f < sg.end) return i;
    }
    return -1;
}

void LevelScreen::mouseDown (const juce::MouseEvent& e)
{
    pullView();
    draggingBreath = false;
    voicePending = false;
    panAnchor = -1.0;
    cmdPending = drawingHand = false;
    if (proc.getStage() != Stage::ready) return;
    if (e.mods.isCommandDown() && e.mods.isPopupMenu())
    {
        // Cmd + right-click: rub out what was drawn on the white line, in what is on screen.
        const int n = totalFrames();
        proc.clearHand ((int) std::floor (viewStart * n), (int) std::ceil ((viewStart + viewLen) * n));
        update();
        repaint();
        return;
    }
    if (e.mods.isPopupMenu())
    {
        const int s = segmentAt (e.position.x, false);
        if (s >= 0) { proc.toggleBreath (s); selected = s; update(); repaint(); return; }
        // right-click on a piece of the voice cut by hand: it goes away (back to normal)
        const int v = voicePieceAtX (e.position.x);
        if (v >= 0) { proc.removeSegment (v); selected = -1; update(); repaint(); }
        return;
    }
    if (e.mods.isCommandDown())
    {
        // Cmd + drag draws the white line; Cmd + click (no movement) listens from here.
        // With Option too, the line drawn is totally flat (the height where the click started).
        cmdPending = true;
        flatDraw = e.mods.isAltDown();
        pressFrame = frameAt (e.position.x);
        return;
    }
    if (e.mods.isAltDown())
    {
        // Scissors: cut right here. On a blue breath it cuts the breath; on the yellow voice
        // it cuts the voice, so only one part of a phrase (or one "s") can be moved.
        const int f = frameAt (e.position.x);
        for (int i = 0; i < (int) disp.segments.size(); ++i)
        {
            const auto& sg = disp.segments[(size_t) i];
            if (! sg.user && sg.breath && f > sg.start && f < sg.end)
            {
                if (proc.splitSegment (i, f)) { selected = i + 1; update(); repaint(); }
                return;
            }
        }
        if (proc.cutVoice (f)) { update(); selected = voicePieceAtX (e.position.x); repaint(); }
        return;
    }
    // Press on the wave: dragging sideways chooses the exact piece (from here to there);
    // dragging up/down changes the volume of the piece under the mouse (a piece already
    // chosen, or a blue breath). Nothing is chosen for you.
    if (e.mods.isShiftDown()) { panAnchor = viewStart; voicePending = false; candidate = -1; return; }
    candidate = voicePieceAtX (e.position.x);
    if (candidate < 0) candidate = segmentAt (e.position.x, true);
    pressFrame = frameAt (e.position.x);
    voicePending = true;
    selecting = false;
    selA = selB = -1;
    repaint();
}

float LevelScreen::dbAtY (float y) const
{
    const auto w = wave();
    const float mid = w.getCentreY(), half = w.getHeight() * 0.5f;
    const float db = (mid - y) / half * curveRangeDb;
    return juce::jlimit (-curveRangeDb, curveRangeDb, std::round (db * 10.0f) / 10.0f);
}

void LevelScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (cmdPending && e.getDistanceFromDragStart() > 2)
    {
        cmdPending = false;
        drawingHand = true;
        proc.beginHandStroke();
        lastDrawFrame = frameAt (e.mouseDownPosition.x);
        lastDrawDb = dbAtY (e.mouseDownPosition.y);
    }
    if (drawingHand)
    {
        const int f = juce::jlimit (0, juce::jmax (0, totalFrames() - 1), frameAt (e.position.x));
        const float db = flatDraw ? lastDrawDb : dbAtY (e.position.y);
        if (flatDraw)
            proc.drawHand (juce::jlimit (0, juce::jmax (0, totalFrames() - 1), frameAt (e.mouseDownPosition.x)), db, f, db);
        else
            proc.drawHand (lastDrawFrame, lastDrawDb, f, db);
        lastDrawFrame = f;
        lastDrawDb = db;
        drawCursorDb = db;
        drawCursorX = e.position.x;
        update();
        repaint();
        return;
    }
    if (voicePending)
    {
        const int dx = std::abs (e.getDistanceFromDragStartX()), dy = std::abs (e.getDistanceFromDragStartY());
        if (dy > 4 && dy > dx && candidate >= 0)
        {
            voicePending = false;
            selected = candidate;
            draggingBreath = true;
            dragStartDb = disp.segments[(size_t) candidate].offsetDb + (float) e.getDistanceFromDragStartY() / 4.0f;
        }
        else if (dx > 3 && dx >= dy)
        {
            voicePending = false;
            selecting = true;
        }
    }
    if (selecting)
    {
        const int f = juce::jlimit (0, juce::jmax (0, totalFrames()), frameAt (e.position.x));
        selA = juce::jmin (pressFrame, f);
        selB = juce::jmax (pressFrame, f);
        repaint();
        return;
    }
    if (draggingBreath && juce::isPositiveAndBelow (selected, (int) disp.segments.size()))
    {
        const float db = std::round ((dragStartDb - (float) e.getDistanceFromDragStartY() / 4.0f) * 2.0f) / 2.0f;
        if (! juce::approximatelyEqual (db, disp.segments[(size_t) selected].offsetDb))
        {
            proc.setBreathOffset (selected, db);
            update();
        }
        return;
    }
    if (panAnchor >= 0.0 && (song != nullptr ? ! song->whole : viewLen < 0.999)) // Shift + drag moves the view
    {
        viewStart = panAnchor - viewLen * e.getDistanceFromDragStartX() / wave().getWidth();
        clampView();
        pushView();
        repaint();
    }
}

void LevelScreen::mouseUp (const juce::MouseEvent& e)
{
    if (cmdPending)
    {
        // Listen from here inside the plugin (Ableton stopped), without moving Ableton.
        if (proc.isPreviewing()) proc.stopPreview();
        else if (! proc.isHostPlaying()) proc.startPreview (frameAt (e.mouseDownPosition.x));
    }
    if (drawingHand) proc.endHandStroke();
    cmdPending = drawingHand = false;
    if (selecting && selB - selA >= 2)
    {
        const int idx = proc.addVoicePiece (selA, selB);
        update();
        selected = idx;
    }
    else if (voicePending)
        selected = candidate; // a plain click picks (or un-picks) the piece under the mouse
    selecting = false;
    selA = selB = -1;
    draggingBreath = false;
    voicePending = false;
    panAnchor = -1.0;
    repaint();
}

void LevelScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (proc.getStage() == Stage::ready)
    {
        int s = segmentAt (e.position.x, true);
        if (s < 0) s = voicePieceAtX (e.position.x);
        if (s >= 0) { proc.resetBreath (s); selected = s; update(); return; }
    }
    const bool zoomed = song != nullptr ? ! song->whole : viewLen < 0.999;
    if (zoomed && song != nullptr)
    {
        song->start = song->extentStart; song->end = song->extentEnd; song->whole = true; ++song->changes;
        pullView();
    }
    else if (zoomed) { viewStart = 0.0; viewLen = 1.0; }
    else
    {
        const auto w = wave();
        const double frac = viewStart + viewLen * (double) (e.position.x - w.getX()) / w.getWidth();
        const double newLen = song != nullptr ? viewLen * 0.15 : 0.15;
        viewStart = frac - newLen * 0.5;
        viewLen = newLen;
    }
    clampView();
    pushView();
    repaint();
}

void LevelScreen::mouseMove (const juce::MouseEvent& e)
{
    const int s = proc.getStage() == Stage::ready ? segmentAt (e.position.x, true) : -1;
    if (s != hovered)
    {
        hovered = s;
        setMouseCursor (s >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void LevelScreen::mouseExit (const juce::MouseEvent&)
{
    if (hovered != -1) { hovered = -1; repaint(); }
}

//==============================================================================
DragTile::DragTile (LevelProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Arrastra esto a una pista de audio de Ableton y suéltalo en el compás 1: "
                                        "es tu voz ya nivelada en un WAV (calidad completa, 32 bits). Clic: la muestra en Finder."));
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
    const auto c = ready ? amber : textDim.withAlpha (0.5f);
    g.setColour (c.withAlpha (ready ? 0.12f : 0.03f));
    g.fillRoundedRectangle (r, 7.0f);
    if (ready)
    {
        g.setColour (c);
        g.drawRoundedRectangle (r, 7.0f, 1.2f);
    }
    else
    {
        juce::Path outline, dashed;
        outline.addRoundedRectangle (r, 7.0f);
        const float dashes[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (c);
        g.fillPath (dashed);
    }
    auto icon = r.removeFromLeft (44.0f).withSizeKeepingCentre (20.0f, 20.0f);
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
    g.setFont (wide (11.0f, 0.18f));
    g.drawText (ready ? "ARRASTRA LA VOZ" : "VOZ NIVELADA", r.removeFromTop (r.getHeight() * 0.55f), juce::Justification::bottomLeft, false);
    g.setFont (font (10.5f));
    g.setColour (c.withAlpha (0.75f));
    g.drawText (ready ? "a tu proyecto (WAV)" : juce::String::fromUTF8 ("aparece después de nivelar"), r, juce::Justification::topLeft, false);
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
OutputMeter::OutputMeter (LevelProcessor& p) : proc (p)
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

    // Scale: -48 ... 0 dB on the 60 dB peak scale used everywhere in the plugin.
    auto xOf = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float yellowAt = xOf (-6.0f), redAt = xOf (0.0f);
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
        seg (bar.getX(), yellowAt, juce::Colour (0xff3ddc6a));
        seg (yellowAt, redAt, juce::Colour (0xffffd23f));
        seg (redAt, bar.getRight(), rec);
        // Peak hold.
        const float hx = r.getX() + r.getWidth() * hold[c];
        if (hold[c] > 0.01f)
        {
            g.setColour (hx >= redAt ? rec : cream.withAlpha (0.85f));
            g.fillRect (juce::jmin (hx, bar.getRight() - 2.0f), bar.getY(), 2.0f, bar.getHeight());
        }
        g.setFont (mono (9.0f));
        g.setColour (textDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (mono (8.5f));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (textDim.withAlpha (0.8f));
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY() + 2.0f, 28.0f, 10.0f), juce::Justification::centred, false);
    }
    // CLIP light.
    g.setColour (shownClip ? rec : juce::Colour (0xff2a1514));
    g.fillRoundedRectangle (clip, 3.0f);
    if (shownClip)
    {
        g.setColour (rec.withAlpha (0.35f));
        g.drawRoundedRectangle (clip.expanded (2.0f), 4.0f, 2.0f);
    }
    g.setFont (wide (9.0f, 0.1f));
    g.setColour (shownClip ? juce::Colours::white : textDim.withAlpha (0.6f));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
ChoirList::ChoirList (LevelProcessor& o, LevelProcessor& s, std::function<void (LevelProcessor*)> pick)
    : own (o), shown (s), onPick (std::move (pick))
{
    setTooltip (juce::String::fromUTF8 ("Tus coros: cada pista que tiene LACH Level Choirs. Clic en uno para verlo y editarlo aquí. "
                                        "Arrastra un archivo encima de un coro para cargarlo en esa pista."));
    update();
}

int ChoirList::rowAt (int y) const
{
    const int r = (y + scroll) / rowHeight;
    return juce::isPositiveAndBelow (r, rows.size()) ? r : -1;
}

void ChoirList::update()
{
    // Repaint only when something on the list changed (names, states, which one is shown).
    rows = own.getLink().getMembers();
    juce::String sig;
    bool anyBlink = false;
    for (auto* p : rows)
    {
        const auto st = p->getStage();
        anyBlink = anyBlink || st == LevelProcessor::Stage::capturing || st == LevelProcessor::Stage::locating
                            || st == LevelProcessor::Stage::armed || st == LevelProcessor::Stage::analysing
                            || st == LevelProcessor::Stage::loading;
        sig << p->getTrackName() << '|' << (int) st << '|' << (p->isTogether() ? 1 : 0) << '|'
            << (int) p->getTrackColour().getARGB() << ';';
    }
    if (anyBlink) blink = (blink + 1) % 30;
    sig << (anyBlink ? blink / 15 : 0);
    const int maxScroll = juce::jmax (0, rows.size() * rowHeight - getHeight());
    scroll = juce::jlimit (0, maxScroll, scroll);
    if (sig != signature) { signature = sig; repaint(); }
}

void ChoirList::paint (juce::Graphics& g)
{
    g.saveState();
    g.reduceClipRegion (getLocalBounds());
    for (int i = 0; i < rows.size(); ++i)
    {
        auto* p = rows.getUnchecked (i);
        auto r = juce::Rectangle<float> (0.0f, (float) (i * rowHeight - scroll), (float) getWidth(), (float) rowHeight).reduced (0.0f, 2.0f);
        const bool isShown = p == &shown;
        if (isShown || i == hover || i == dropRow)
        {
            g.setColour (isShown ? amber.withAlpha (0.18f) : juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (r, 5.0f);
            if (isShown || i == dropRow)
            {
                g.setColour (i == dropRow ? amber : amber.withAlpha (0.7f));
                g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
            }
        }
        // The track's own colour from Ableton (when Ableton tells us), as a thin strip.
        const auto tc = choirColour (*p, i);
        {
            g.setColour (tc);
            g.fillRoundedRectangle (r.getX() + 3.0f, r.getY() + 5.0f, 3.0f, r.getHeight() - 10.0f, 1.5f);
        }
        // State light: green = ready, amber = working / waiting for PLAY, red = recording, grey = empty.
        const auto st = p->getStage();
        juce::Colour light (0xff3a3631);
        bool blinking = false;
        switch (st)
        {
            case LevelProcessor::Stage::ready:     light = juce::Colour (0xff5fd35a); break;
            case LevelProcessor::Stage::capturing: light = rec; blinking = true; break;
            case LevelProcessor::Stage::armed:     light = rec; break;
            case LevelProcessor::Stage::failed:    light = rec.darker (0.3f); break;
            case LevelProcessor::Stage::empty:     break;
            default:                               light = amber; blinking = true; break;
        }
        if (blinking && blink >= 15) light = light.withAlpha (0.35f);
        const auto dot = juce::Rectangle<float> (r.getX() + 12.0f, r.getCentreY() - 4.5f, 9.0f, 9.0f);
        g.setColour (light);
        g.fillEllipse (dot);
        if (st == LevelProcessor::Stage::ready)
        {
            g.setColour (light.withAlpha (0.25f));
            g.drawEllipse (dot.expanded (2.0f), 2.0f);
        }

        auto text = r.withTrimmedLeft (30.0f).withTrimmedRight (6.0f);
        if (p == &own)
        {
            g.setFont (wide (8.0f, 0.1f));
            g.setColour (textDim);
            g.drawText (juce::String::fromUTF8 ("AQUÍ"), text.removeFromRight (30.0f), juce::Justification::centredRight, false);
        }
        if (! p->isTogether())
        {
            g.setFont (wide (8.0f, 0.1f));
            g.setColour (air);
            g.drawText ("PROPIO", text.removeFromRight (40.0f), juce::Justification::centredRight, false);
        }
        g.setFont (wide (11.5f, 0.06f));
        g.setColour (isShown ? cream : cream.withAlpha (0.75f));
        g.drawFittedText (p->getTrackName(), text.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }
    if (rows.size() <= 1)
    {
        g.setFont (font (10.5f));
        g.setColour (textDim);
        g.drawFittedText (juce::String::fromUTF8 ("Pon LACH Level Choirs en cada pista de coro: aparecen aquí solos."),
                          getLocalBounds().withTrimmedTop (rowHeight + 10).reduced (6, 0).withHeight (44),
                          juce::Justification::centredLeft, 3);
    }
    g.restoreState();
}

void ChoirList::mouseDown (const juce::MouseEvent& e)
{
    const int r = rowAt (e.y);
    if (r >= 0 && rows.getUnchecked (r) != &shown && onPick) onPick (rows.getUnchecked (r));
}

void ChoirList::mouseMove (const juce::MouseEvent& e)
{
    const int r = rowAt (e.y);
    if (r != hover) { hover = r; repaint(); }
}

void ChoirList::mouseExit (const juce::MouseEvent&) { hover = -1; repaint(); }

bool ChoirList::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (LevelProcessor::isAudioFile (f)) return true;
    return false;
}

void ChoirList::fileDragMove (const juce::StringArray&, int, int y)
{
    const int r = rowAt (y);
    if (r != dropRow) { dropRow = r; repaint(); }
}

void ChoirList::fileDragExit (const juce::StringArray&) { dropRow = -1; repaint(); }

void ChoirList::filesDropped (const juce::StringArray& files, int, int y)
{
    dropRow = -1;
    const int r = rowAt (y);
    if (r >= 0)
        for (auto& f : files)
            if (LevelProcessor::isAudioFile (f)) { rows.getUnchecked (r)->loadFile (juce::File (f)); break; }
    repaint();
}

//==============================================================================
LevelPanel::LevelPanel (LevelProcessor& p, LevelProcessor& own, SongView& sv,
                        std::function<void (LevelProcessor*)> onPick, std::function<void()> membersChanged)
    : proc (p), choirs (own, p, std::move (onPick)), song (sv), onMembersChanged (std::move (membersChanged)), dragTile (p), meter (p),
      amount (p.apvts, "amount", juce::String::fromUTF8 ("CUÁNTO"),
              juce::String::fromUTF8 ("Qué tan parejo queda. 100 %: todo al mismo volumen. 60-80 %: más parejo pero conserva algo de tu dinámica. 0 %: sin cambios."),
              amber),
      level (p.apvts, "level", "NIVEL",
             juce::String::fromUTF8 ("A qué volumen queda la voz. 0 dB: el volumen típico de tu toma. Súbelo o bájalo para que siente en la mezcla."),
             amber),
      breath (p.apvts, "breath", "RESPIRACIONES",
              juce::String::fromUTF8 ("Cambia solo las respiraciones. 0 dB: quedan como las grabaste. Todo a la izquierda: se silencian."),
              air),
      speed (p.apvts, "speed", "VELOCIDAD",
             juce::String::fromUTF8 ("Qué tan rápido mueve el volumen. LENTO: por frase, más suave. AUTO: deja quieta cada nota y mueve entre sílabas, como a mano. RÁPIDO: palabra por palabra."),
             amber),
      ess (p.apvts, "ess", "DE-ESSER",
           juce::String::fromUTF8 ("Baja (o sube) solo las eses y sonidos parecidos (s, z, ch, sh). 0 dB: siguen a su palabra, sin cambio."),
           essPink)
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    captureButton.setClickingTogglesState (false);
    captureButton.setTooltip (juce::String::fromUTF8 ("Prepara la grabación: dale PLAY a la canción y STOP al final. Mientras graba, la voz suena igual."));
    captureButton.onClick = [this]
    {
        const auto st = proc.getStage();
        if (st == Stage::armed || st == Stage::capturing) proc.stopCapture();
        else proc.startCapture();
        timerCallback();
    };
    loadButton.setTooltip (juce::String::fromUTF8 ("Elige el archivo de la voz (consolídala antes con Cmd+J). Se analiza al instante; luego dale PLAY y el plugin encuentra solo dónde va. También puedes arrastrar el archivo a la pantalla."));
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige la voz"),
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) { proc.loadFile (f); timerCallback(); }
                              });
    };
    clearButton.setTooltip (juce::String::fromUTF8 ("Borra la nivelación: la pista vuelve a sonar exactamente como la grabaste."));
    clearButton.onClick = [this] { proc.clearAll(); timerCallback(); };
    undoButton.setTooltip (juce::String::fromUTF8 ("Deshace el último cambio (perillas y respiraciones). Cmd+Z"));
    redoButton.setTooltip (juce::String::fromUTF8 ("Vuelve a hacer lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undo(); timerCallback(); };
    redoButton.onClick = [this] { proc.redo(); timerCallback(); };
    setWantsKeyboardFocus (true);
    listen.setTooltip (juce::String::fromUTF8 ("Apágalo para escuchar tu voz original y comparar."));
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "listen", listen);
    together.setTooltip (juce::String::fromUTF8 ("Encendido: las perillas mueven todos los coros a la vez. Apágalo y este coro queda con su propio ajuste."));
    togetherAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "together", together);
    captureAllButton.setTooltip (juce::String::fromUTF8 ("Prepara la grabación de TODOS los coros a la vez: dale PLAY a la canción y STOP al final."));
    captureAllButton.onClick = [this] { proc.getLink().captureAll(); timerCallback(); };
    // One lane per coro, all lined up with the song.
    laneOwners = p.getLink().getMembers();
    if (! laneOwners.contains (&p)) laneOwners.add (&p);
    for (auto* m : laneOwners)
    {
        auto* lane = lanes.add (new LevelScreen (*m));
        if (m == &p) screen = lane;
        addAndMakeVisible (lane);
    }
    updateSongExtent();
    for (int i = 0; i < lanes.size(); ++i)
    {
        lanes[i]->update();
    }
    addAndMakeVisible (choirs);
    addAndMakeVisible (captureAllButton);
    addAndMakeVisible (together);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &dragTile, &meter, &captureButton, &loadButton, &clearButton, &listen, &amount, &level, &breath, &speed, &ess, &undoButton, &redoButton })
        addAndMakeVisible (c);
    help.setContent (levelHelp(), amber);
    addAndMakeVisible (help);
    setSize (LevelEditor::baseWidth, LevelEditor::baseHeight);
    startTimerHz (30);
}

juce::String LevelPanel::statusText() const
{
    const double sr = juce::jmax (1.0, proc.getCaptureRate());
    const auto secs = (double) proc.getCaptureLength() / sr;
    switch (proc.getStage())
    {
        case Stage::empty:     return juce::String::fromUTF8 ("CAPTURA O ARRASTRA LA VOZ");
        case Stage::loading:   return (juce::String::fromUTF8 ("CARGANDO LA VOZ... ") + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %");
        case Stage::locating:  return juce::String::fromUTF8 ("VOZ CARGADA · DALE PLAY");
        case Stage::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY");
        case Stage::capturing: return "GRABANDO " + timeString (secs) + " · STOP AL FINAL";
        case Stage::analysing: return "ANALIZANDO " + timeString (secs) + "...";
        case Stage::ready:     return "NIVELADA " + timeString (secs) + " · DALE PLAY";
        case Stage::failed:    return proc.getLoadError() == 1 ? juce::String::fromUTF8 ("NO PUDE LEER ESE ARCHIVO")
                                                               : juce::String::fromUTF8 ("NO SE ESCUCHÓ VOZ · INTENTA DE NUEVO");
    }
    return {};
}

void LevelPanel::timerCallback()
{
    for (int i = 0; i < lanes.size(); ++i)
    {
        lanes[i]->update();
    }
    updateSongExtent();
    choirs.update();
    {
        auto now = proc.getLink().getMembers();
        if (! now.contains (&proc)) now.add (&proc);
        if (now != laneOwners && ! rebuildAsked && onMembersChanged) { rebuildAsked = true; onMembersChanged(); }
    }
    {
        const bool rec = proc.getLink().anyRecording();
        captureAllButton.setButtonText (rec ? "DETENER TODOS" : "CAPTURAR TODOS");
        captureAllButton.setColour (juce::TextButton::buttonOnColourId, rec ? Console::rec : amber);
        captureAllButton.setToggleState (true, juce::dontSendNotification);
    }
    dragTile.update();
    if (meter.update()) meter.repaint();
    const auto st = proc.getStage();
    const bool recording = st == Stage::armed || st == Stage::capturing;
    captureButton.setButtonText (recording ? "DETENER" : "CAPTURAR");
    captureButton.setColour (juce::TextButton::buttonOnColourId, recording ? rec : amber);
    captureButton.setToggleState (true, juce::dontSendNotification);
    clearButton.setEnabled (st != Stage::empty);
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());

    const auto status = statusText();
    const float in = std::round (proc.getInputLevel() * 40.0f) / 40.0f;
    const float gain = std::round (proc.getCurrentGainDb() * 4.0f) / 4.0f;
    if (status != shownStatus || st != shownStage)
    {
        shownStatus = status; shownStage = st;
        repaint (24, 394 + bottomShift, 236, 184);
    }
    if (! juce::approximatelyEqual (in, shownIn)) { shownIn = in; repaint (24, 394 + bottomShift, 236, 184); }
    if (! juce::approximatelyEqual (gain, shownGain)) { shownGain = gain; repaint (848, 394 + bottomShift, 208, 110); }
}

void LevelPanel::resized()
{
    // The lanes: as tall as they fit (one coro = one big screen), names lined up on the left.
    {
        const int count = juce::jmax (1, lanes.size());
        const int laneH = juce::jmin (lanesHeight, lanesHeight / count);
        for (int i = 0; i < lanes.size(); ++i)
        {
            lanes[i]->setBounds (226, lanesTop + i * laneH, 830, laneH - (count > 1 ? 4 : 0));
            lanes[i]->setLane (&song, true, i == lanes.size() - 1 || laneH >= 120);
        }
        choirs.setBounds (24, lanesTop, 190, laneH * count);
        choirs.setRowHeight (laneH);
    }
    captureAllButton.setBounds (24, 70, 190, 28);
    meter.setBounds (766, 20, 290, 44);
    undoButton.setBounds (548, 28, 98, 28);
    redoButton.setBounds (652, 28, 98, 28);
    captureButton.setBounds (42, 430 + bottomShift, 200, 46);
    loadButton.setBounds (42, 484 + bottomShift, 118, 30);
    clearButton.setBounds (166, 484 + bottomShift, 76, 30);
    // Five knobs in a row: how much, where, how fast, then the breaths and the "s" sounds.
    LabelledKnob* knobs[] = { &amount, &level, &speed, &breath, &ess };
    for (int i = 0; i < 5; ++i) knobs[i]->setBounds (286 + i * 108, 424 + bottomShift, 104, 120);
    listen.setBounds (300, 548 + bottomShift, 220, 24);
    together.setBounds (560, 548 + bottomShift, 200, 24);
    dragTile.setBounds (864, 514 + bottomShift, 176, 50);
    {
        // Help hotspot over the plugin's name (drawn in paint, right after the LACH logo).
        float x = 30.0f;
        if (brandLogo.isValid())
            x += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 16.0f;
        const auto f = wide (24.0f, 0.12f);
        const juce::String first = productFirst, second = productSecond;
        const float w = (first.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (f, first + " "))
                        + juce::GlyphArrangement::getStringWidth (f, second);
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 20.0f, w + 21.0f, 36.0f).toNearestInt());
        help.setBadgeSize (14.0f);
    }
}

void LevelPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    // Fine brushed texture.
    for (int y = 0; y < getHeight(); y += 3)
    {
        g.setColour (juce::Colours::white.withAlpha ((y / 3) % 2 == 0 ? 0.012f : 0.0f));
        g.drawHorizontalLine (y, 0.0f, b.getRight());
    }
    drawScrews (g, b);

    // Header: the LACH logo on the left with the plugin's name; the output meter sits on the right.
    float x = 30.0f;
    if (brandLogo.isValid())
    {
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 25.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
        g.setColour (edge.brighter (0.2f));
        g.fillRect (x - 8.0f, 24.0f, 1.0f, 28.0f);
    }
    {
        g.setFont (wide (24.0f, 0.12f));
        const auto f = g.getCurrentFont();
        const juce::String first = productFirst, second = productSecond;
        const float w1 = first.isEmpty() ? 0.0f : juce::GlyphArrangement::getStringWidth (f, first + " ");
        const float w2 = juce::GlyphArrangement::getStringWidth (f, second);
        g.setColour (cream);
        g.drawText (first, juce::Rectangle<float> (x, 18.0f, w1 + 4.0f, 40.0f), juce::Justification::centredLeft, false);
        g.setColour (amber);
        g.drawText (second, juce::Rectangle<float> (x + w1, 18.0f, w2 + 8.0f, 40.0f), juce::Justification::centredLeft, false);
        g.setFont (font (12.0f));
        g.setColour (textDim);
        g.drawText ("nivelador de coros", juce::Rectangle<float> (x + w1 + w2 + 18.0f, 22.0f, 200.0f, 34.0f), juce::Justification::centredLeft, false);
    }

    // Above the lanes: what the colours mean.
    {
        auto top = juce::Rectangle<float> (240.0f, 72.0f, 600.0f, 26.0f);
        g.setFont (wide (10.5f, 0.18f));
        auto item = [&] (juce::Colour c, const juce::String& text, bool line)
        {
            auto r = top.removeFromLeft (14.0f).withSizeKeepingCentre (12.0f, line ? 2.0f : 8.0f);
            g.setColour (c);
            g.fillRoundedRectangle (r, 1.0f);
            g.setColour (textDim);
            const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 8.0f;
            g.drawText (text, top.removeFromLeft (tw), juce::Justification::centredLeft, false);
            top.removeFromLeft (12.0f);
        };
        item (original, "ORIGINAL", true);
        item (amber, "NIVELADA", false);
        item (air, "RESPIRACIONES", false);
        item (cream, "VOLUMEN", true);
        item (juce::Colour (0xffe9a0a0), "DE-ESSER", false);
        // Song time on screen, at the right.
        if (song.end > song.start)
        {
            const double sr = juce::jmax (1.0, proc.getCaptureRate() > 0.0 ? proc.getCaptureRate() : 48000.0);
            g.setFont (mono (10.0f));
            g.drawText (timeString (song.start / sr) + " - " + timeString (song.end / sr)
                            + (song.whole ? juce::String() : "   ZOOM x" + juce::String ((song.extentEnd - song.extentStart) / (song.end - song.start), 1)),
                        juce::Rectangle<float> (840.0f, 72.0f, 216.0f, 26.0f), juce::Justification::centredRight, false);
        }
    }
    g.saveState();
    g.setOrigin (0, bottomShift);

    // Panels.
    drawPanel (g, { 24.0f, 394.0f, 236.0f, 184.0f }, "CAPTURA");
    drawPanel (g, { 274.0f, 394.0f, 560.0f, 184.0f }, juce::String::fromUTF8 ("NIVELACIÓN"));
    drawPanel (g, { 848.0f, 394.0f, 208.0f, 184.0f }, "SALIDA");

    // Status + input meter.
    {
        const auto st = proc.getStage();
        const bool recording = st == Stage::capturing;
        g.setFont (wide (10.5f, 0.12f));
        g.setColour (recording ? rec : (st == Stage::ready ? amber : cream.withAlpha (0.8f)));
        g.drawFittedText (shownStatus, juce::Rectangle<int> (42, 520, 200, 26), juce::Justification::centredLeft, 2);
        auto meter = juce::Rectangle<float> (42.0f, 552.0f, 200.0f, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (meter, 3.0f);
        const float lvl = peakHeight (shownIn);
        g.setColour (recording ? rec : amber.withAlpha (0.8f));
        g.fillRoundedRectangle (meter.withWidth (meter.getWidth() * lvl), 3.0f);
        g.setFont (font (9.5f));
        g.setColour (textDim);
        g.drawText ("ENTRADA", juce::Rectangle<float> (42.0f, 558.0f, 100.0f, 14.0f), juce::Justification::centredLeft, false);
    }

    // What the plugin is doing right now: a centre-zero meter.
    {
        auto r = juce::Rectangle<float> (864.0f, 430.0f, 176.0f, 66.0f);
        g.setFont (font (10.0f));
        g.setColour (textDim);
        g.drawText ("VOLUMEN AHORA", r.removeFromTop (16.0f), juce::Justification::centredLeft, false);
        auto bar = r.removeFromTop (12.0f).reduced (0.0f, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (bar, 3.0f);
        const float v = juce::jlimit (-18.0f, 18.0f, shownGain > -99.0f ? shownGain : 0.0f) / 18.0f;
        const float cx = bar.getCentreX();
        g.setColour (v < 0.0f ? air : amber);
        if (std::abs (v) > 0.001f)
            g.fillRect (juce::Rectangle<float> (juce::jmin (cx, cx + v * bar.getWidth() * 0.5f), bar.getY(), std::abs (v) * bar.getWidth() * 0.5f, bar.getHeight()));
        g.setColour (cream);
        g.fillRect (cx - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);
        g.setFont (mono (18.0f));
        g.setColour (cream);
        const float shown = shownGain > -99.0f ? shownGain : 0.0f;
        g.drawText ((shown > 0.05f ? "+" : "") + juce::String (shown, 1) + " dB", r, juce::Justification::centredLeft, false);
    }
    g.restoreState();
}

bool LevelPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getKeyCode() == 'Z' && k.getModifiers().isCommandDown())
    {
        if (k.getModifiers().isShiftDown()) proc.redo(); else proc.undo();
        timerCallback();
        return true;
    }
    return false;
}

bool LevelPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (LevelProcessor::isAudioFile (f)) return true;
    return false;
}

void LevelPanel::fileDragEnter (const juce::StringArray&, int, int) { dragHover = true; repaint(); }
void LevelPanel::fileDragExit (const juce::StringArray&) { dragHover = false; repaint(); }

LevelScreen* LevelPanel::laneAt (juce::Point<int> pos) const
{
    for (auto* lane : lanes)
        if (lane->getBounds().contains (pos)) return lane;
    return nullptr;
}

void LevelPanel::updateSongExtent()
{
    // From the earliest coro to the end of the last one (song samples).
    double a = 0.0, b = 0.0;
    bool any = false;
    for (auto* m : laneOwners)
    {
        LevelProcessor::Display d;
        int gen = -1;
        const auto st = m->getStage();
        double o = 0.0, e = 0.0;
        if (st == LevelProcessor::Stage::capturing || st == LevelProcessor::Stage::armed)
        {
            o = (double) m->getCaptureOrigin();
            e = o + (double) m->getCaptureLength();
        }
        else if (st != LevelProcessor::Stage::empty && st != LevelProcessor::Stage::loading && m->getDisplay (d, gen) && d.length > 0)
        {
            o = (double) d.origin; e = o + (double) d.length;
        }
        else continue;
        if (e <= o) continue;
        a = any ? juce::jmin (a, o) : o;
        b = any ? juce::jmax (b, e) : e;
        any = true;
    }
    if (! any) return;
    if (! juce::approximatelyEqual (a, song.extentStart) || ! juce::approximatelyEqual (b, song.extentEnd))
    {
        song.extentStart = a; song.extentEnd = b;
        if (song.whole || song.end <= song.start) { song.start = a; song.end = b; song.whole = true; }
        ++song.changes;
        repaint (840, 70, 216, 30);
    }
}

void LevelPanel::filesDropped (const juce::StringArray& files, int x, int y)
{
    dragHover = false;
    auto* lane = laneAt ({ x, y });
    for (auto& f : files)
        if (LevelProcessor::isAudioFile (f)) { (lane != nullptr ? lane->getProcessor() : proc).loadFile (juce::File (f)); break; }
    timerCallback();
    repaint();
}

void LevelPanel::paintOverChildren (juce::Graphics& g)
{
    // The coro the knobs belong to: amber frame around its lane.
    if (screen != nullptr && lanes.size() > 1)
    {
        g.setColour (amber.withAlpha (0.8f));
        g.drawRoundedRectangle (screen->getBounds().toFloat().expanded (1.5f), 9.0f, 1.5f);
    }
    if (! dragHover) return;
    const auto r = juce::Rectangle<float> (226.0f, (float) lanesTop, 830.0f, (float) lanesHeight).reduced (6.0f);
    g.setColour (juce::Colour (0xd0141312));
    g.fillRoundedRectangle (r, 8.0f);
    juce::Path outline, dashed;
    outline.addRoundedRectangle (r.reduced (8.0f), 8.0f);
    const float dashes[] = { 8.0f, 6.0f };
    juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
    g.setColour (amber);
    g.fillPath (dashed);
    g.setFont (wide (18.0f, 0.2f));
    g.drawText (juce::String::fromUTF8 ("SUELTA LA VOZ AQUÍ"), r, juce::Justification::centred, false);
}

//==============================================================================
LevelEditor::LevelEditor (LevelProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&look);
    makePanel (p);
    proc.getLink().addListener (this);

    // Resizable by dragging the corner. The whole interface is scaled with a transform,
    // so the layout never changes and there is no extra CPU cost while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

LevelEditor::~LevelEditor()
{
    proc.getLink().removeListener (this);
    panel.reset();
    setLookAndFeel (nullptr);
}

void LevelEditor::makePanel (LevelProcessor& p)
{
    shown = &p;
    panel.reset(); // the old panel goes first: it points at the coro we are leaving
    juce::Component::SafePointer<LevelEditor> safe (this);
    panel = std::make_unique<LevelPanel> (p, proc, song, [safe] (LevelProcessor* other)
    {
        // Rebuilding the panel from inside its own click is not safe: do it right after.
        juce::MessageManager::callAsync ([safe, other] { if (safe != nullptr) safe->showChoir (other); });
    },
    [safe]
    {
        // A coro was added to (or taken out of) the song: rebuild the lanes.
        juce::MessageManager::callAsync ([safe] { if (safe != nullptr && safe->shown != nullptr) safe->makePanel (*safe->shown); });
    });
    addAndMakeVisible (*panel);
    resized();
}

void LevelEditor::showChoir (LevelProcessor* p)
{
    if (p == nullptr || p == shown || ! proc.getLink().contains (p)) return;
    makePanel (*p);
}

void LevelEditor::choirLeaving (LevelProcessor* p)
{
    // Its lane must go right now (the coro is being deleted).
    if (p == &proc) return;
    makePanel (p == shown ? proc : *shown);
}

void LevelEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    if (panel == nullptr) return;
    panel->setBounds (0, 0, baseWidth, baseHeight);
    panel->setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
