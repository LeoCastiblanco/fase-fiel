#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Chrome;
using Stage = MirrorProcessor::Stage;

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

}

//==============================================================================
LabelledKnob::LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                            const juce::String& t, const juce::String& tip, juce::Colour accent)
    : title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setTooltip (tip);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.22f, juce::MathConstants<float>::pi * 2.78f, true);
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void LabelledKnob::resized()
{
    slider.setBounds (getLocalBounds().withTrimmedBottom (38));
}

void LabelledKnob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().removeFromBottom (38);
    g.setFont (wide (11.5f, 0.15f));
    g.setColour (ink);
    g.drawFittedText (title, r.removeFromTop (19), juce::Justification::centred, 1, 0.7f);
    g.setFont (font (12.0f));
    g.setColour (inkDim);
    g.drawText (slider.getTextFromValue (slider.getValue()), r, juce::Justification::centred, false);
}

//==============================================================================
MirrorScreen::MirrorScreen (MirrorProcessor& p) : proc (p)
{
    // No help box over the wave: it hid what LEO was editing (the help is in the README).

}

juce::Rectangle<float> MirrorScreen::wave() const
{
    return getLocalBounds().toFloat().reduced (4.0f, 0.0f).withTrimmedTop (4.0f).withTrimmedBottom (16.0f);
}

int MirrorScreen::totalFrames() const
{
    const auto st = proc.getStage();
    if (st == Stage::capturing || st == Stage::armed) return (int) live.size();
    return (int) disp.peak.size();
}

void MirrorScreen::clampView()
{
    const int n = totalFrames();
    const double minLen = n > 0 ? juce::jmin (1.0, 200.0 / n) : 1.0; // about one second at most zoom
    viewLen = juce::jlimit (minLen, 1.0, viewLen);
    viewStart = juce::jlimit (0.0, 1.0 - viewLen, viewStart);
}

int MirrorScreen::frameAt (float x) const
{
    const auto w = wave();
    const double frac = viewStart + viewLen * (double) (x - w.getX()) / (double) w.getWidth();
    return (int) std::floor (frac * totalFrames());
}

float MirrorScreen::xOfFrame (double f) const
{
    const auto w = wave();
    const int n = juce::jmax (1, totalFrames());
    return w.getX() + (float) (((f / n) - viewStart) / viewLen) * w.getWidth();
}

int MirrorScreen::segmentAt (float x, bool breathsOnly) const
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

void MirrorScreen::update()
{
    const auto st = proc.getStage();
    bool changed = st != shownStage;
    if (st == Stage::capturing || st == Stage::armed)
    {
        const auto before = live.size();
        proc.copyLivePeaks (live);
        changed = changed || live.size() != before;
        viewStart = 0.0; viewLen = 1.0;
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
            if (viewLen < 0.999 && disp.hop > 0)
            {
                const double frac = (double) (pos - disp.origin) / disp.hop / juce::jmax (1, totalFrames());
                if (frac > viewStart + viewLen * 0.92 || frac < viewStart)
                {
                    viewStart = frac - viewLen * 0.1;
                    clampView();
                }
            }
        }
    }
    else if (shownPos != -1)
    {
        shownPos = -1;
        changed = true;
    }
    shownStage = st;
    if (changed) repaint();
}

void MirrorScreen::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (screen);
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (screenEdge);
    g.drawRoundedRectangle (b.reduced (1.5f), 10.0f, 3.0f);

    const auto w = wave();
    const float laneH = w.getHeight() / 3.0f;
    const auto st = proc.getStage();
    const bool recording = st == Stage::capturing || st == Stage::armed;
    const int n = totalFrames();

    // Lanes and grid.
    g.setColour (grid);
    for (int i = 1; i < 3; ++i) g.drawHorizontalLine ((int) (w.getY() + laneH * i), w.getX(), w.getRight());
    for (int i = 1; i < 8; ++i) g.drawVerticalLine ((int) (w.getX() + w.getWidth() * i / 8.0f), w.getY(), w.getBottom());

    auto laneLabel = [&] (int lane, const juce::String& text, juce::Colour c)
    {
        g.setFont (wide (11.0f, 0.2f));
        g.setColour (c);
        g.drawText (text, juce::Rectangle<float> (w.getX() + 12.0f, w.getY() + laneH * lane + 6.0f, 260.0f, 16.0f), juce::Justification::centredLeft, false);
    };

    if (n == 0 || st == Stage::empty || st == Stage::loading || st == Stage::failed)
    {
        laneLabel (0, "VOZ ORIGINAL", white);
        laneLabel (1, juce::String::fromUTF8 ("DOBLE IZQ · L"), cyan);
        laneLabel (2, juce::String::fromUTF8 ("DOBLE DER · R"), green);
        g.setFont (wide (15.0f, 0.2f));
        g.setColour (white.withAlpha (0.9f));
        const auto title = st == Stage::armed   ? juce::String::fromUTF8 ("LISTO · DALE PLAY A LA CANCIÓN")
                         : st == Stage::loading ? juce::String::fromUTF8 ("CARGANDO LA TOMA...")
                                                : juce::String::fromUTF8 ("ARRASTRA AQUÍ LA VOZ O LA GUITARRA   ·   O CAPTURA CON PLAY");
        g.drawText (title, w.withTrimmedBottom (40.0f), juce::Justification::centred, false);
        g.setFont (font (13.0f));
        g.setColour (textDim);
        g.drawText (juce::String::fromUTF8 ("Pon LACH Mirror en una copia de la pista. Consolida el clip (Cmd+J) y arrástralo aquí, o CAPTURAR + PLAY + STOP."),
                    w.withTrimmedTop (16.0f), juce::Justification::centred, false);
        return;
    }

    // Gains of the doubles (breaths, "s", pieces by hand) at the spot each side sings.
    std::vector<float> lin;
    if (! recording && ! disp.curveDb.empty())
    {
        lin.resize (disp.curveDb.size());
        for (size_t i = 0; i < lin.size(); ++i) lin[i] = disp.curveDb[i] <= -79.9f ? 0.0f : std::pow (10.0f, disp.curveDb[i] / 20.0f);
    }
    auto gainAtSrc = [&] (const std::vector<float>& src, int f)
    {
        if (lin.empty() || src.empty()) return 1.0f;
        const int s = juce::jlimit (0, (int) lin.size() - 1, (int) std::lround (src[(size_t) juce::jlimit (0, (int) src.size() - 1, f)]));
        return lin[(size_t) s];
    };

    g.saveState();
    g.reduceClipRegion (w.toNearestInt());
    // Breaths shaded (all lanes).
    if (! recording)
        for (int i = 0; i < (int) disp.segments.size(); ++i)
        {
            const auto& s = disp.segments[(size_t) i];
            if (! s.breath) continue;
            const float x0 = xOfFrame (s.start), x1 = xOfFrame (s.end);
            if (x1 < w.getX() || x0 > w.getRight()) continue;
            g.setColour (air.withAlpha (i == selected ? 0.24f : (i == hovered ? 0.16f : 0.08f)));
            g.fillRect (juce::Rectangle<float> (x0, w.getY(), juce::jmax (1.0f, x1 - x0), w.getHeight()));
        }
    // Pieces chosen by hand.
    if (! recording)
        for (int i = 0; i < (int) disp.segments.size(); ++i)
        {
            const auto& s = disp.segments[(size_t) i];
            if (! s.user) continue;
            const float x0 = xOfFrame (s.start), x1 = xOfFrame (s.end);
            if (x1 < w.getX() || x0 > w.getRight()) continue;
            if (std::abs (s.offsetDb) > 0.01f || i == selected)
            {
                g.setColour (white.withAlpha (i == selected ? 0.10f : 0.05f));
                g.fillRect (juce::Rectangle<float> (x0, w.getY(), juce::jmax (1.0f, x1 - x0), w.getHeight()));
            }
            g.setColour (white.withAlpha (0.5f));
            g.drawVerticalLine ((int) x0, w.getY(), w.getBottom());
            g.drawVerticalLine ((int) x1, w.getY(), w.getBottom());
        }
    if (selecting && selB > selA)
    {
        const float x0 = xOfFrame (selA), x1 = xOfFrame (selB);
        g.setColour (white.withAlpha (0.14f));
        g.fillRect (juce::Rectangle<float> (x0, w.getY(), juce::jmax (1.0f, x1 - x0), w.getHeight()));
        g.setColour (white.withAlpha (0.8f));
        g.drawVerticalLine ((int) x0, w.getY(), w.getBottom());
        g.drawVerticalLine ((int) x1, w.getY(), w.getBottom());
    }

    // Waves, column by column.
    const int cols = (int) w.getWidth();
    const bool haveDubs = ! recording && ! disp.peakL.empty();
    const float halfLane = laneH * 0.5f - 4.0f;
    const juce::Colour glowC = cyan.withAlpha (0.18f), glowG = green.withAlpha (0.18f);
    for (int c = 0; c < cols; ++c)
    {
        const int f0 = (int) std::floor ((viewStart + viewLen * c / cols) * n);
        const int f1 = juce::jmax (f0 + 1, (int) std::floor ((viewStart + viewLen * (c + 1) / cols) * n));
        float po = 0.0f, pl = 0.0f, pr = 0.0f;
        for (int f = juce::jmax (0, f0); f < juce::jmin (n, f1); ++f)
        {
            po = juce::jmax (po, LevelEngine::decodePeak (recording ? live[(size_t) f] : disp.peak[(size_t) f]));
            if (haveDubs && f < (int) disp.peakL.size())
            {
                pl = juce::jmax (pl, LevelEngine::decodePeak (disp.peakL[(size_t) f]) * gainAtSrc (disp.srcL, f));
                pr = juce::jmax (pr, LevelEngine::decodePeak (disp.peakR[(size_t) f]) * gainAtSrc (disp.srcR, f));
            }
        }
        const float x = w.getX() + (float) c + 0.5f;
        auto bar = [&] (int lane, float pk, juce::Colour col, juce::Colour glow)
        {
            const float mid = w.getY() + laneH * (lane + 0.5f) + 6.0f;
            const float hgt = peakHeight (pk) * halfLane * 0.92f;
            if (hgt <= 0.3f) { g.setColour (col.withAlpha (0.35f)); g.drawVerticalLine ((int) x, mid - 0.5f, mid + 0.5f); return; }
            if (glow.getAlpha() > 0) { g.setColour (glow); g.drawVerticalLine ((int) x, mid - hgt - 2.0f, mid + hgt + 2.0f); }
            g.setColour (col);
            g.drawVerticalLine ((int) x, mid - hgt, mid + hgt);
        };
        // A lane whose channel is muted (or not soloed) in the mixer is drawn faint.
        auto dim = [&] (int ch, juce::Colour col) { return (! recording && proc.channelGain (ch) <= 0.0f) ? col.withMultipliedAlpha (0.3f) : col; };
        bar (0, po, recording ? rec : dim (0, white.withAlpha (0.85f)), juce::Colours::transparentBlack);
        if (haveDubs)
        {
            bar (1, pl, dim (1, cyan), dim (1, glowC));
            bar (2, pr, dim (2, green), dim (2, glowG));
        }
    }

    // Selected piece / breath: its own volume in the doubles.
    if (! recording && juce::isPositiveAndBelow (selected, (int) disp.segments.size()))
    {
        const auto& s = disp.segments[(size_t) selected];
        const float x0 = xOfFrame (s.start), x1 = xOfFrame (s.end);
        const auto edgeCol = s.user ? white : air;
        g.setColour (edgeCol);
        g.drawRect (juce::Rectangle<float> (x0, w.getY() + 1.0f, juce::jmax (2.0f, x1 - x0), w.getHeight() - 2.0f), 1.2f);
        const auto dbText = s.offsetDb <= -59.9f ? juce::String ("QUITADA") : juce::String (s.offsetDb > 0.05f ? "+" : "") + juce::String (s.offsetDb, 1) + " dB";
        const auto label = s.breath ? juce::String::fromUTF8 ("RESPIRACIÓN ") + dbText
                                    : (s.user ? juce::String ("PEDAZO ") + dbText : juce::String ("PEDAZO"));
        g.setFont (mono (11.0f));
        const auto lr = juce::Rectangle<float> (juce::jlimit (w.getX(), w.getRight() - 180.0f, (x0 + x1) * 0.5f - 90.0f), w.getY() + laneH + 4.0f, 180.0f, 18.0f);
        g.setColour (juce::Colour (0xe0121821));
        g.fillRoundedRectangle (lr, 4.0f);
        g.setColour (edgeCol);
        g.drawText (label, lr, juce::Justification::centred, false);
    }

    // Preview playhead (Cmd + click) and song playhead.
    if (st == Stage::ready && proc.getPreviewPosition() >= 0 && disp.hop > 0)
    {
        const float x = xOfFrame ((double) proc.getPreviewPosition() / disp.hop);
        g.setColour (cyan);
        g.fillRect (x - 1.0f, w.getY(), 2.0f, w.getHeight());
    }
    if (st == Stage::ready && proc.isHostPlaying() && disp.hop > 0)
    {
        const float x = xOfFrame ((double) (proc.getPlayPosition() - disp.origin) / disp.hop);
        g.setColour (rec);
        g.fillRect (x - 1.0f, w.getY(), 2.0f, w.getHeight());
    }
    g.restoreState();

    laneLabel (0, "VOZ ORIGINAL", white);
    laneLabel (1, juce::String::fromUTF8 ("DOBLE IZQ · L"), cyan);
    laneLabel (2, juce::String::fromUTF8 ("DOBLE DER · R"), green);

    // Messages over the screen.
    auto pill = [&] (const juce::String& text, juce::Colour c, float progress)
    {
        g.setFont (wide (12.0f, 0.15f));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 44.0f;
        const auto r = juce::Rectangle<float> (w.getCentreX() - tw * 0.5f, w.getY() + laneH * 1.5f - 16.0f, tw, 32.0f);
        g.setColour (juce::Colour (0xee121821));
        g.fillRoundedRectangle (r, 7.0f);
        g.setColour (c);
        g.drawRoundedRectangle (r, 7.0f, 1.0f);
        if (progress >= 0.0f)
        {
            g.setColour (c.withAlpha (0.25f));
            g.fillRoundedRectangle (r.reduced (2.0f).withWidth ((r.getWidth() - 4.0f) * juce::jlimit (0.0f, 1.0f, progress)), 6.0f);
            g.setColour (c);
        }
        g.drawText (text, r, juce::Justification::centred, false);
    };
    if (st == Stage::locating)
    {
        const auto secs = proc.getLocateSeconds();
        pill (secs < 0.5 ? juce::String::fromUTF8 ("TOMA CARGADA · DALE PLAY EN CUALQUIER PARTE DE LA CANCIÓN")
                         : juce::String::fromUTF8 ("ESCUCHANDO DÓNDE VA... ") + juce::String ((int) secs) + " s", cyan, -1.0f);
    }
    else if (st == Stage::analysing)
        pill ("ANALIZANDO LA TOMA...", cyan, -1.0f);
    else if (st == Stage::ready && proc.isRendering())
    {
        const auto pct = juce::roundToInt (proc.getRenderProgress() * 100.0);
        pill ((proc.getRenderPhase() == 1 ? juce::String::fromUTF8 ("ESTUDIANDO LA VOZ... ") : juce::String ("HACIENDO LOS DOBLES... "))
                  + juce::String (pct) + " %", cyan, (float) proc.getRenderProgress());
    }

    // Bottom: time / zoom.
    g.setFont (mono (10.0f));
    g.setColour (textDim);
    const double sr = juce::jmax (1.0, recording ? proc.getCaptureRate() : disp.sampleRate);
    const double hop = recording ? sr * LevelEngine::hopSeconds : (double) juce::jmax (1, disp.hop);
    const double t0 = viewStart * n * hop / sr, t1 = (viewStart + viewLen) * n * hop / sr;
    g.drawText (timeString (t0), juce::Rectangle<float> (w.getX() + 8.0f, w.getBottom(), 80.0f, 14.0f), juce::Justification::centredLeft, false);
    g.drawText (timeString (t1), juce::Rectangle<float> (w.getRight() - 88.0f, w.getBottom(), 80.0f, 14.0f), juce::Justification::centredRight, false);
    if (viewLen < 0.999)
        g.drawText ("ZOOM x" + juce::String (1.0 / viewLen, 1), juce::Rectangle<float> (w.getCentreX() - 60.0f, w.getBottom(), 120.0f, 14.0f),
                    juce::Justification::centred, false);
}

void MirrorScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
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
    repaint();
}

void MirrorScreen::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    const auto w = wave();
    const double frac = viewStart + viewLen * (double) (e.position.x - w.getX()) / w.getWidth();
    const double newLen = viewLen / juce::jmax (0.1f, scale);
    viewStart = frac - (frac - viewStart) * (newLen / viewLen);
    viewLen = newLen;
    clampView();
    repaint();
}

int MirrorScreen::voicePieceAtX (float x) const
{
    const int f = frameAt (x);
    for (int i = 0; i < (int) disp.segments.size(); ++i)
    {
        const auto& sg = disp.segments[(size_t) i];
        if (sg.user && f >= sg.start && f < sg.end) return i;
    }
    return -1;
}

void MirrorScreen::mouseDown (const juce::MouseEvent& e)
{
    draggingBreath = false;
    voicePending = false;
    panAnchor = -1.0;
    if (proc.getStage() != Stage::ready) return;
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
        // Listen from here inside the plugin (Ableton stopped), without moving Ableton.
        if (proc.isPreviewing()) proc.stopPreview();
        else if (! proc.isHostPlaying()) proc.startPreview (frameAt (e.position.x));
        repaint();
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

void MirrorScreen::mouseDrag (const juce::MouseEvent& e)
{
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
    if (panAnchor >= 0.0 && viewLen < 0.999) // Shift + drag moves the view
    {
        viewStart = panAnchor - viewLen * e.getDistanceFromDragStartX() / wave().getWidth();
        clampView();
        repaint();
    }
}

void MirrorScreen::mouseUp (const juce::MouseEvent&)
{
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

void MirrorScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (proc.getStage() == Stage::ready)
    {
        int s = segmentAt (e.position.x, true);
        if (s < 0) s = voicePieceAtX (e.position.x);
        if (s >= 0) { proc.resetBreath (s); selected = s; update(); return; }
    }
    if (viewLen < 0.999) { viewStart = 0.0; viewLen = 1.0; }
    else
    {
        const auto w = wave();
        const double frac = viewStart + viewLen * (double) (e.position.x - w.getX()) / w.getWidth();
        viewLen = 0.15;
        viewStart = frac - viewLen * 0.5;
    }
    clampView();
    repaint();
}

void MirrorScreen::mouseMove (const juce::MouseEvent& e)
{
    const int s = proc.getStage() == Stage::ready ? segmentAt (e.position.x, true) : -1;
    if (s != hovered)
    {
        hovered = s;
        setMouseCursor (s >= 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void MirrorScreen::mouseExit (const juce::MouseEvent&)
{
    if (hovered != -1) { hovered = -1; repaint(); }
}

//==============================================================================
DragTile::DragTile (MirrorProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Arrastra esto a una pista de audio de Ableton y suéltalo en el compás 1: "
                                        "son los dobles en un WAV estéreo (izquierda y derecha, 32 bits). Clic: lo muestra en Finder."));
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
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 6.0f);
    juce::ColourGradient cg (juce::Colour (0xfffafbfc), 0, r.getY(), juce::Colour (0xffc3cad3), 0, r.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (ready ? cyan.darker (0.3f) : juce::Colour (0xff7d8794));
    g.drawRoundedRectangle (r, 6.0f, ready ? 1.6f : 1.0f);
    auto icon = r.removeFromLeft (30.0f).withSizeKeepingCentre (14.0f, 16.0f);
    juce::Path arrow;
    arrow.startNewSubPath (icon.getCentreX(), icon.getY());
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 5.0f);
    arrow.startNewSubPath (icon.getCentreX() - 5.0f, icon.getBottom() - 10.0f);
    arrow.lineTo (icon.getCentreX(), icon.getBottom() - 5.0f);
    arrow.lineTo (icon.getCentreX() + 5.0f, icon.getBottom() - 10.0f);
    arrow.startNewSubPath (icon.getX(), icon.getBottom());
    arrow.lineTo (icon.getRight(), icon.getBottom());
    const auto c = ready ? ink : ink.withAlpha (0.4f);
    g.setColour (c);
    g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setFont (wide (11.0f, 0.1f));
    g.drawText (ready ? "ARRASTRA WAV" : "EXPORTAR WAV", r.removeFromTop (r.getHeight() * 0.58f), juce::Justification::bottomLeft, false);
    g.setFont (font (10.0f));
    g.setColour (c.withAlpha (0.75f));
    g.drawText (ready ? "los dobles a Ableton" : juce::String::fromUTF8 ("listo tras los dobles"), r, juce::Justification::topLeft, false);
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
OutputMeter::OutputMeter (MirrorProcessor& p) : proc (p)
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
        g.setColour (dark);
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
            g.setColour (hx >= redAt ? rec : white.withAlpha (0.85f));
            g.fillRect (juce::jmin (hx, bar.getRight() - 2.0f), bar.getY(), 2.0f, bar.getHeight());
        }
        g.setFont (mono (9.0f));
        g.setColour (ink);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (mono (8.5f));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (inkDim);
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
    g.setColour (shownClip ? juce::Colours::white : juce::Colour (0xffb08080));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
MirrorPanel::MirrorPanel (MirrorProcessor& p)
    : proc (p), screen (p), dragTile (p), meter (p),
      timing (p.apvts, "timing", "TIMING",
              juce::String::fromUTF8 ("Qué tan lejos cae cada sílaba de la original (unos ms antes o después, distinto en cada sílaba). 15-25 ms suena a otra toma real."), cyan),
      pitch (p.apvts, "pitch", juce::String::fromUTF8 ("AFINACIÓN"),
             juce::String::fromUTF8 ("Diferencia de afinación en cada nota, como cuando cantas otra vez. 5-12 cents es natural."), cyan),
      vibrato (p.apvts, "vibrato", "VIBRATO",
               juce::String::fromUTF8 ("Cuánto cambia el vibrato de cada nota en los dobles."), cyan),
      vari (p.apvts, "vari", "NIVEL",
            juce::String::fromUTF8 ("Cambio de volumen por sílaba (igual en los dos lados, para que ninguno se adelante)."), green),
      formant (p.apvts, "formant", "FORMANTE",
               juce::String::fromUTF8 ("Cambia un poquito el color de la voz en cada doble (uno arriba, otro abajo)."), green),
      ess (p.apvts, "ess", "S / AIRE",
           juce::String::fromUTF8 ("Baja las eses y sonidos de aire (s, z, ch, sh) en los dobles. 0 dB: como en la toma."), green),
      breath (p.apvts, "breath", "RESPIRACIONES",
              juce::String::fromUTF8 ("Respiraciones en los dobles. Todo a la izquierda: se quitan. Todo a la derecha: como en la toma. "
                                      "Cada una también se puede escoger en la pantalla y subir o bajar."), green),
      width (p.apvts, "width", "ANCHO",
             juce::String::fromUTF8 ("100 %: un doble solo a la izquierda y el otro solo a la derecha, nada en el centro. Menos: se acercan al centro."), green)
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    captureButton.getProperties().set ("dark", true);
    captureButton.setColour (juce::TextButton::textColourOnId, rec);
    captureButton.setTooltip (juce::String::fromUTF8 ("Prepara la grabación: dale PLAY a la canción y STOP al final. Mientras graba, la pista suena igual."));
    captureButton.onClick = [this]
    {
        const auto st = proc.getStage();
        if (st == Stage::armed || st == Stage::capturing) proc.stopCapture();
        else proc.startCapture();
        timerCallback();
    };
    newTakeButton.setTooltip (juce::String::fromUTF8 ("Otra interpretación distinta de los dobles (si no te gusta cómo quedó alguna parte)."));
    newTakeButton.onClick = [this] { proc.newTake(); timerCallback(); };
    loadButton.setTooltip (juce::String::fromUTF8 ("Elige el archivo de la toma (consolídala antes con Cmd+J). Luego dale PLAY y el plugin encuentra solo dónde va. También puedes arrastrarlo a la pantalla."));
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige la toma"),
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto f = fc.getResult();
                                  if (f.existsAsFile()) { proc.loadFile (f); timerCallback(); }
                              });
    };
    clearButton.setTooltip (juce::String::fromUTF8 ("Borra la toma y los dobles."));
    clearButton.onClick = [this] { proc.clearAll(); timerCallback(); };
    undoButton.setTooltip (juce::String::fromUTF8 ("Deshace el último cambio (perillas y pedazos). Cmd+Z"));
    redoButton.setTooltip (juce::String::fromUTF8 ("Vuelve a hacer lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undo(); timerCallback(); };
    redoButton.onClick = [this] { proc.redo(); timerCallback(); };
    setWantsKeyboardFocus (true);

    for (auto* b : { &voz, &guitarra, &v1, &v2, &v4 })
        b->getProperties().set ("segment", true);
    voz.onClick = [this] { setChoice ("source", 0); };
    guitarra.onClick = [this] { setChoice ("source", 1); };
    v1.onClick = [this] { setChoice ("voices", 0); };
    v2.onClick = [this] { setChoice ("voices", 1); };
    v4.onClick = [this] { setChoice ("voices", 2); };
    voz.setTooltip (juce::String::fromUTF8 ("Para voces: cambia afinación, vibrato y formantes, y hace el aire nuevo."));
    guitarra.setTooltip (juce::String::fromUTF8 ("Para guitarras y acordes: mueve el tiempo nota por nota con una afinación muy lenta, como cinta."));
    v1.setTooltip (juce::String::fromUTF8 ("Un doble (igual en los dos lados)."));
    v2.setTooltip (juce::String::fromUTF8 ("Dos dobles: uno a la izquierda y otro a la derecha."));
    v4.setTooltip (juce::String::fromUTF8 ("Cuatro dobles: dos por lado, más grueso."));

    {
        const char* const ids[3] = { "orig", "dubl", "dubr" };
        const juce::Colour cols[3] = { white.darker (0.35f), cyan, green };
        const char* const names[3] = { "la voz original (centro)", "el doble izquierdo (L)", "el doble derecho (R)" };
        for (int c = 0; c < 3; ++c)
        {
            const juce::String id (ids[c]);
            for (auto* b : { &muteB[c], &soloB[c] })
            {
                b->getProperties().set ("segment", true);
                b->setClickingTogglesState (true);
                addAndMakeVisible (b);
            }
            muteB[c].setButtonText ("M");
            soloB[c].setButtonText ("S");
            muteB[c].setColour (juce::TextButton::textColourOnId, rec);
            soloB[c].setColour (juce::TextButton::textColourOnId, juce::Colour (0xffe8c547));
            muteB[c].setTooltip (juce::String::fromUTF8 ("Mute: silencia ") + juce::String::fromUTF8 (names[c]) + ".");
            soloB[c].setTooltip (juce::String::fromUTF8 ("Solo: escuchas solo ") + juce::String::fromUTF8 (names[c])
                                 + juce::String::fromUTF8 (" (puedes prender varios solos a la vez)."));
            muteB[c].onStateChange = [this] { screen.repaint(); };
            soloB[c].onStateChange = [this] { screen.repaint(); };
            muteAtt[c] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id + "mute", muteB[c]);
            soloAtt[c] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id + "solo", soloB[c]);
            auto& v = chanVol[c];
            v.setSliderStyle (juce::Slider::LinearHorizontal);
            v.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            v.setColour (juce::Slider::rotarySliderFillColourId, cols[c]);
            v.setPopupDisplayEnabled (true, true, this);
            v.setTooltip (juce::String::fromUTF8 ("Volumen de ") + juce::String::fromUTF8 (names[c]) + juce::String::fromUTF8 (". Doble clic: 0 dB."));
            volAtt[c] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id + "vol", v);
            v.setDoubleClickReturnValue (true, 0.0);
            v.onValueChange = [this] { repaint (22, 486, 190, 100); screen.repaint(); };
            addAndMakeVisible (v);
        }
    }

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &meter, &captureButton, &newTakeButton, &loadButton, &clearButton, &undoButton, &redoButton,
             &voz, &guitarra, &v1, &v2, &v4,
             &timing, &pitch, &vibrato, &vari, &formant, &ess, &breath, &width })
        addAndMakeVisible (c);
    help.setContent (mirrorHelp(), juce::Colour (0xff2cc6dc));
    addAndMakeVisible (help);
    setSize (MirrorEditor::baseWidth, MirrorEditor::baseHeight);
    startTimerHz (30);
}

MirrorPanel::~MirrorPanel() = default;

void MirrorPanel::setChoice (const juce::String& id, int index)
{
    if (auto* prm = proc.apvts.getParameter (id))
    {
        const float v = prm->convertTo0to1 ((float) index);
        if (std::abs (prm->getValue() - v) > 1.0e-6f)
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (v);
            prm->endChangeGesture();
        }
    }
    timerCallback();
}

juce::String MirrorPanel::statusText() const
{
    const double sr = juce::jmax (1.0, proc.getCaptureRate());
    const auto secs = (double) proc.getCaptureLength() / sr;
    switch (proc.getStage())
    {
        case Stage::empty:     return juce::String::fromUTF8 ("CAPTURA O ARRASTRA LA TOMA");
        case Stage::loading:   return juce::String::fromUTF8 ("CARGANDO LA TOMA...");
        case Stage::locating:  return juce::String::fromUTF8 ("TOMA CARGADA · DALE PLAY");
        case Stage::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY");
        case Stage::capturing: return "GRABANDO " + timeString (secs) + " · STOP AL FINAL";
        case Stage::analysing: return "ANALIZANDO " + timeString (secs) + "...";
        case Stage::ready:     return proc.isRendering() ? juce::String ("HACIENDO LOS DOBLES...")
                                    : (proc.hasDubs() ? "DOBLES LISTOS " + timeString (secs) + juce::String::fromUTF8 (" · DALE PLAY") : juce::String ("PREPARANDO..."));
        case Stage::failed:    return proc.getLoadError() == 1 ? juce::String::fromUTF8 ("NO PUDE LEER ESE ARCHIVO")
                                                               : juce::String::fromUTF8 ("NO SE ESCUCHÓ NADA · INTENTA DE NUEVO");
    }
    return {};
}

void MirrorPanel::timerCallback()
{
    screen.update();
    dragTile.update();
    if (meter.update()) meter.repaint();
    const auto st = proc.getStage();
    const bool recording = st == Stage::armed || st == Stage::capturing;
    captureButton.setButtonText (recording ? juce::String::fromUTF8 ("■ DETENER") : juce::String::fromUTF8 ("● CAPTURAR"));
    clearButton.setEnabled (st != Stage::empty);
    newTakeButton.setEnabled (st == Stage::ready);
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());
    const int src = juce::roundToInt (proc.apvts.getRawParameterValue ("source")->load());
    const int vo = juce::roundToInt (proc.apvts.getRawParameterValue ("voices")->load());
    voz.setToggleState (src == 0, juce::dontSendNotification);
    guitarra.setToggleState (src == 1, juce::dontSendNotification);
    v1.setToggleState (vo == 0, juce::dontSendNotification);
    v2.setToggleState (vo == 1, juce::dontSendNotification);
    v4.setToggleState (vo == 2, juce::dontSendNotification);

    const auto status = statusText();
    const bool rendering = proc.isRendering();
    const int prog = rendering ? juce::roundToInt (proc.getRenderProgress() * 100.0) : -1;
    if (status != shownStatus || st != shownStage || rendering != shownRendering || prog != shownProgress)
    {
        shownStatus = status; shownStage = st; shownRendering = rendering; shownProgress = prog;
        repaint (214, 560, 730, 28);
        screen.repaint();
    }
}

void MirrorPanel::resized()
{
    undoButton.setBounds (470, 24, 112, 30);
    redoButton.setBounds (590, 24, 112, 30);
    meter.setBounds (800, 18, 278, 44);
    screen.setBounds (22, 74, 1056, 300);

    voz.setBounds (24, 406, 78, 28);
    guitarra.setBounds (102, 406, 104, 28);
    v1.setBounds (24, 456, 60, 28);
    v2.setBounds (84, 456, 60, 28);
    v4.setBounds (144, 456, 62, 28);
    for (int c = 0; c < 3; ++c)
    {
        const int y = 506 + c * 27;
        muteB[c].setBounds (78, y, 26, 24);
        soloB[c].setBounds (106, y, 26, 24);
        chanVol[c].setBounds (136, y, 72, 24);
    }

    LabelledKnob* knobs[] = { &timing, &pitch, &vibrato, &vari, &formant, &ess, &breath, &width };
    for (int i = 0; i < 8; ++i) knobs[i]->setBounds (218 + i * 90, 390, 90, 150);

    captureButton.setBounds (950, 396, 128, 40);
    newTakeButton.setBounds (950, 444, 128, 34);
    loadButton.setBounds (950, 486, 62, 28);
    clearButton.setBounds (1016, 486, 62, 28);
    dragTile.setBounds (950, 522, 128, 46);

    // Help hotspot over "MIRROR" (drawn in paint, right after the LACH logo).
    float x = 24.0f;
    if (brandLogo.isValid())
        x += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 26.0f;
    const float w = juce::GlyphArrangement::getStringWidth (font (28.0f).withExtraKerningFactor (0.35f), "MIRROR");
    help.setBounds (juce::Rectangle<float> (x - 4.0f, 20.0f, w + 24.0f, 36.0f).toNearestInt());
    help.setBadgeSize (14.0f);
}

void MirrorPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    drawPlate (g, b);

    // Header: LACH logo, then the name with its R mirrored.
    float x = 28.0f;
    if (brandLogo.isValid())
    {
        // The logo is white: it sits on a small dark badge so it reads on the chrome.
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        const auto badge = juce::Rectangle<float> (x - 8.0f, 19.0f, w + 16.0f, h + 12.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillRoundedRectangle (badge.translated (0.0f, 1.5f), 7.0f);
        g.setColour (dark);
        g.fillRoundedRectangle (badge, 7.0f);
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 25.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 26.0f;
    }
    {
        g.setFont (font (28.0f).withExtraKerningFactor (0.35f));
        const auto f = g.getCurrentFont();
        const juce::String a = "MIR", r = "R", o = "OR";
        const float wa = juce::GlyphArrangement::getStringWidth (f, a);
        const float wr = juce::GlyphArrangement::getStringWidth (f, r);
        g.setColour (juce::Colour (0xff2a3442));
        g.drawText (a, juce::Rectangle<float> (x, 18.0f, wa + 4.0f, 40.0f), juce::Justification::centredLeft, false);
        {
            juce::Graphics::ScopedSaveState ss (g);
            const float cx = x + wa + wr * 0.5f;
            g.addTransform (juce::AffineTransform::scale (-1.0f, 1.0f, cx, 38.0f));
            g.setColour (juce::Colour (0xff5a6b80));
            g.drawText (r, juce::Rectangle<float> (x + wa, 18.0f, wr + 4.0f, 40.0f), juce::Justification::centredLeft, false);
        }
        g.setColour (juce::Colour (0xff2a3442));
        g.drawText (o, juce::Rectangle<float> (x + wa + wr, 18.0f, 120.0f, 40.0f), juce::Justification::centredLeft, false);
    }

    auto caption = [&] (const juce::String& t, float cx, float cy)
    {
        g.setFont (wide (10.5f, 0.2f));
        g.setColour (ink);
        g.drawText (t, juce::Rectangle<float> (cx, cy, 190.0f, 14.0f), juce::Justification::centredLeft, false);
    };
    caption ("FUENTE", 26.0f, 390.0f);
    caption ("DOBLES", 26.0f, 440.0f);
    caption ("MEZCLA", 26.0f, 490.0f);
    {
        const char* const names[3] = { "ORIGINAL", "DOBLE L", "DOBLE R" };
        const juce::Colour cols[3] = { ink, cyan.darker (0.45f), green.darker (0.45f) };
        for (int c = 0; c < 3; ++c)
        {
            g.setFont (wide (10.0f, 0.06f));
            g.setColour (cols[c]);
            g.drawText (names[c], juce::Rectangle<float> (24.0f, 506.0f + c * 27.0f, 54.0f, 24.0f), juce::Justification::centredLeft, false);
        }
    }

    // Status line under the knobs.
    {
        const auto st = proc.getStage();
        g.setFont (wide (11.0f, 0.15f));
        g.setColour (st == Stage::capturing ? rec : (st == Stage::ready && proc.hasDubs() && ! proc.isRendering() ? juce::Colour (0xff1f8a6a) : ink));
        g.drawText (shownStatus, juce::Rectangle<float> (218.0f, 562.0f, 720.0f, 20.0f), juce::Justification::centred, false);
    }

    // Resize grip hint (bottom right).
    g.setColour (juce::Colour (0xff5d6774));
    for (int i = 0; i < 3; ++i)
        g.drawLine (b.getRight() - 6.0f - i * 5.0f, b.getBottom() - 4.0f, b.getRight() - 4.0f, b.getBottom() - 6.0f - i * 5.0f, 1.0f);
}

bool MirrorPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getKeyCode() == 'Z' && k.getModifiers().isCommandDown())
    {
        if (k.getModifiers().isShiftDown()) proc.redo(); else proc.undo();
        timerCallback();
        return true;
    }
    return false;
}

bool MirrorPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (MirrorProcessor::isAudioFile (f)) return true;
    return false;
}

void MirrorPanel::fileDragEnter (const juce::StringArray&, int, int) { dragHover = true; repaint(); }
void MirrorPanel::fileDragExit (const juce::StringArray&) { dragHover = false; repaint(); }

void MirrorPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files)
        if (MirrorProcessor::isAudioFile (f)) { proc.loadFile (juce::File (f)); break; }
    timerCallback();
    repaint();
}

void MirrorPanel::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover) return;
    const auto r = screen.getBounds().toFloat().reduced (6.0f);
    g.setColour (juce::Colour (0xd0121821));
    g.fillRoundedRectangle (r, 8.0f);
    juce::Path outline, dashed;
    outline.addRoundedRectangle (r.reduced (8.0f), 8.0f);
    const float dashes[] = { 8.0f, 6.0f };
    juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
    g.setColour (cyan);
    g.fillPath (dashed);
    g.setFont (wide (18.0f, 0.2f));
    g.drawText (juce::String::fromUTF8 ("SUELTA LA TOMA AQUÍ"), r, juce::Justification::centred, false);
}

//==============================================================================
MirrorEditor::MirrorEditor (MirrorProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);

    // Resizable by dragging the corner. The whole interface is scaled with a transform,
    // so the layout never changes and there is no extra CPU cost while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

MirrorEditor::~MirrorEditor() { setLookAndFeel (nullptr); }

void MirrorEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
