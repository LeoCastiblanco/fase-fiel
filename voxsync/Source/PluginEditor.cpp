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
    const juce::Colour offColour     { 0xffff5fa2 }; // the original take when it is out of time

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

    /** "COMPÁS 12 · 3": where Ableton is now. */
    void drawBarCounter (juce::Graphics& g, VoxSyncProcessor& proc, juce::Rectangle<float> r)
    {
        const auto mus = proc.getMusical();
        const double barQ = mus.num * 4.0 / mus.den, beatQ = 4.0 / mus.den;
        const int bar = (int) std::floor (mus.ppq / barQ + 1.0e-9);
        const int beat = (int) std::floor ((mus.ppq - bar * barQ) / beatQ + 1.0e-9) + 1;
        g.setColour (juce::Colour (0xff030a18).withAlpha (0.9f));
        g.fillPath (chamfered (r, 5.0f));
        g.setColour (proc.isHostPlaying() ? cyan : line.brighter (0.3f));
        g.strokePath (chamfered (r, 5.0f), juce::PathStrokeType (1.0f));
        g.setColour (textDim);
        g.setFont (wide (8.5f, 0.25f));
        g.drawText (juce::String::fromUTF8 ("COMPÁS"), r.withTrimmedLeft (8.0f), juce::Justification::centredLeft, false);
        g.setColour (proc.isHostPlaying() ? ice : text);
        g.setFont (mono (13.0f));
        g.drawText (juce::String (bar + 1) + juce::String::fromUTF8 (" · ") + juce::String (beat), r.withTrimmedRight (8.0f),
                    juce::Justification::centredRight, false);
    }
}

//==============================================================================
void VoxScreen::update()
{
    const auto st = proc.getStage();
    const auto len = proc.getCaptureLength();
    const auto pos = proc.getPlayPosition();
    const auto gen = proc.getRenderGeneration();
    const bool b = blinkPhase();

    // Growing waveforms (guide recording, capturing) are redrawn 6 times a second, not 30.
    ++ticks;
    const bool growing = st == Stage::capturing || (proc.isGuideRole() && len != shownLength);
    const bool growTick = ticks - lastFullTick >= 5;
    bool full = gen != generation || proc.isGuideRole() != shownGuideRole;
    if (full || (len != shownLength && ! growing) || (growing && growTick))
    {
        proc.copyPeaks (guide, dub, aligned);
        generation = gen;
        full = true;
    }
    const float target = proc.apvts.getRawParameterValue ("listen")->load() > 0.5f ? 1.0f : 0.0f;
    bool animating = false;
    if (std::abs (listenBlend - target) > 0.001f)
    {
        listenBlend += (target - listenBlend) * 0.35f;
        if (std::abs (listenBlend - target) < 0.02f) listenBlend = target;
        animating = true;
    }

    // While playing zoomed in, turn the page when the song position leaves the view.
    if (proc.isHostPlaying() && viewLen < 0.999 && len > 0)
    {
        const double rel = (double) (pos - proc.getCaptureOrigin()) / (double) len;
        if (rel > viewStart + viewLen || (rel >= 0.0 && rel < viewStart))
        {
            viewStart = rel - viewLen * 0.1;
            clampView();
            animating = true;
        }
    }

    const bool busyAnim = (st == Stage::analysing || st == Stage::locating) && growTick;   // spinner, seconds heard
    const bool blinkChanged = b != blink && (st == Stage::armed || st == Stage::capturing);
    const bool beatTick = proc.isHostPlaying() && ticks - lastFullTick >= 15;             // ruler, other copies
    if (full || animating || st != shownStage || blinkChanged || busyAnim || beatTick)
    {
        shownLength = len; shownPos = pos; shownStage = st; blink = b; shownGuideRole = proc.isGuideRole();
        lastFullTick = ticks;
        redraw();
    }
    else if (pos != shownPos)
    {
        shownPos = pos;
        repaint();   // only the song position moved: the cached picture is reused
    }
}

void VoxScreen::clampView()
{
    viewLen = juce::jlimit (minViewLen(), 1.0, viewLen);
    viewStart = juce::jlimit (0.0, 1.0 - viewLen, viewStart);
}

double VoxScreen::minViewLen() const
{
    // Zoom in down to about half a second across the screen.
    const double secs = (double) juce::jmax ((juce::int64) 1, proc.getCaptureLength()) / juce::jmax (1.0, proc.getSampleRateUsed());
    return juce::jlimit (0.0005, 1.0, 0.5 / secs);
}

void VoxScreen::zoomAround (double frac, double factor)
{
    const double newLen = juce::jlimit (minViewLen(), 1.0, viewLen / factor);
    const double anchor = viewStart + frac * viewLen;
    viewStart = anchor - frac * newLen;
    viewLen = newLen;
    clampView();
    redraw();
}

double VoxScreen::fracAt (float x) const
{
    return lastLaneW > 0.0f ? juce::jlimit (0.0, 1.0, (double) ((x - lastLaneX) / lastLaneW)) : 0.5;
}

void VoxScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (proc.getCaptureLength() <= 0 || proc.isGuideRole()) return;
    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
    {
        // Sideways. Shift + mouse wheel goes the opposite way to before: LEO found it backwards.
        viewStart -= (e.mods.isShiftDown() ? -1.0 : 1.0) * wheelPanAmount (w) * viewLen;
        clampView();
        redraw();
        return;
    }
    // Plain wheel or Cmd + wheel, the same way as LACH Level: wheel forward zooms out.
    zoomAround (fracAt (e.position.x), 1.0 / wheelZoomFactor (w));
}

void VoxScreen::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    if (proc.getCaptureLength() <= 0 || proc.isGuideRole()) return;
    zoomAround (fracAt (e.position.x), scale);
}

bool VoxScreen::canEdit() const
{
    return ! proc.isGuideRole() && proc.getStage() == Stage::ready && ! aligned.empty() && proc.getCaptureLength() > 0;
}

double VoxScreen::secondsPerPixel() const
{
    const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
    return lastLaneW > 0.0f ? viewLen * secs / lastLaneW : 0.0;
}

bool VoxScreen::warpVisible() const
{
    const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
    return canEdit() && viewLen * secs <= warpMaxVisibleSeconds;
}

float VoxScreen::xOfSeconds (double s) const
{
    const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
    if (secs <= 0.0 || viewLen <= 0.0) return lastLaneX;
    return lastLaneX + (float) ((s / secs - viewStart) / viewLen) * lastLaneW;
}

double VoxScreen::secondsAtX (float x) const
{
    const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
    return (viewStart + fracAt (x) * viewLen) * secs;
}

int VoxScreen::markerAt (const std::vector<AlignEngine::WarpMarker>& m, float x, float px) const
{
    int best = -1;
    float bestD = px;
    for (int i = 0; i < (int) m.size(); ++i)
    {
        const float d = std::abs (xOfSeconds (m[(size_t) i].outSec) - x);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

void VoxScreen::testDragWarp (double dubSec, double outSec)
{
    const auto m = proc.getWarpMarkers();
    int best = -1;
    for (int i = 0; i < (int) m.size(); ++i)
        if (best < 0 || std::abs (m[(size_t) i].dubSec - dubSec) < std::abs (m[(size_t) best].dubSec - dubSec)) best = i;
    if (best < 0) return;
    proc.setWarpPin (m[(size_t) best].dubSec, outSec, juce::String::fromUTF8 ("Mover punto warp"));
}

void VoxScreen::testMovePiece (double a, double b, double shift)
{
    selA = a; selB = b;
    const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
    proc.addMove (a * secs, b * secs, shift);
    redraw();
}

void VoxScreen::mouseDown (const juce::MouseEvent& e)
{
    dragAnchor = -1.0;
    drag = Drag::none;
    previewShift = 0.0;
    if (zoomInArea.contains (e.position))  { zoomAround (0.5, 2.0); return; }
    if (zoomOutArea.contains (e.position)) { zoomAround (0.5, 0.5); return; }
    if (zoomAllArea.contains (e.position)) { viewStart = 0.0; viewLen = 1.0; redraw(); return; }

    const double f = viewStart + fracAt (e.position.x) * viewLen;
    if (warpVisible() && warpStrip().contains (e.position))
    {
        // Warp marker handles: drag one to stretch the audio on both sides of it,
        // right-click a moved one to give it back to the automatic alignment.
        grabKeyboardFocus();
        const auto m = proc.getWarpMarkers();
        const int i = markerAt (m, e.position.x, 7.0f);
        if (i < 0) return;
        if (e.mods.isPopupMenu())
        {
            if (m[(size_t) i].pinned) proc.removeWarpPin (m[(size_t) i].dubSec, 0.02);
            redraw();
            return;
        }
        drag = Drag::warp;
        warpDub = m[(size_t) i].dubSec;
        warpOld = warpNew = m[(size_t) i].outSec;
        const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
        warpLo = i > 0 ? m[(size_t) i - 1].outSec + 0.01 : 0.0;
        warpHi = i + 1 < (int) m.size() ? m[(size_t) i + 1].outSec - 0.01 : secs;
        redraw();
        return;
    }
    if (canEdit() && lastTopLane.contains (e.position))
    {
        grabKeyboardFocus();
        const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
        if (e.mods.isPopupMenu())
        {
            // Right-click: the piece under the mouse goes back to the automatic alignment.
            if (selA >= 0.0 && f >= selA && f <= selB) proc.removeMovesIn (selA * secs, selB * secs);
            else proc.removeMovesIn (f * secs - 0.01, f * secs + 0.01);
            redraw();
            return;
        }
        dragFrac = f;
        drag = (selA >= 0.0 && f >= selA && f <= selB) ? Drag::move : Drag::select;
        if (drag == Drag::select) { selA = selB = f; }
        redraw();
        return;
    }
    drag = Drag::pan;
    dragAnchor = viewStart;
}

void VoxScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::warp)
    {
        const double fine = e.mods.isCommandDown() ? 0.25 : 1.0;
        warpNew = juce::jlimit (warpLo, juce::jmax (warpLo, warpHi),
                                warpOld + (double) e.getDistanceFromDragStartX() * secondsPerPixel() * fine);
        redraw();
        return;
    }
    if (drag == Drag::select)
    {
        const double f = juce::jlimit (0.0, 1.0, viewStart + fracAt (e.position.x) * viewLen);
        selA = juce::jmin (dragFrac, f);
        selB = juce::jmax (dragFrac, f);
        redraw();
        return;
    }
    if (drag == Drag::move)
    {
        // Cmd: fine moves (a quarter of the mouse distance).
        const double fine = e.mods.isCommandDown() ? 0.25 : 1.0;
        previewShift = (double) e.getDistanceFromDragStartX() * secondsPerPixel() * fine;
        previewShift = juce::jlimit (-0.5, 0.5, previewShift);
        redraw();
        return;
    }
    if (dragAnchor < 0.0 || lastLaneW <= 0.0f) return;
    viewStart = dragAnchor - (double) e.getDistanceFromDragStartX() / lastLaneW * viewLen;
    clampView();
    redraw();
}

void VoxScreen::mouseUp (const juce::MouseEvent&)
{
    const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
    if (drag == Drag::select && (selB - selA) * secs < 0.02) { selA = selB = -1.0; }   // a click clears the selection
    if (drag == Drag::move && std::abs (previewShift) >= 0.0005)
        proc.addMove (selA * secs, selB * secs, previewShift);
    if (drag == Drag::warp && std::abs (warpNew - warpOld) >= 0.0005)
        proc.setWarpPin (warpDub, warpNew, juce::String::fromUTF8 ("Mover punto warp"));
    drag = Drag::none;
    previewShift = 0.0;
    redraw();
}

bool VoxScreen::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && selA >= 0.0) { selA = selB = -1.0; redraw(); return true; }
    if (selA >= 0.0 && canEdit() && (k == juce::KeyPress::leftKey || k == juce::KeyPress::rightKey))
    {
        // Arrow keys nudge the selected piece 1 ms (Shift: 10 ms).
        const double step = (k.getModifiers().isShiftDown() ? 0.010 : 0.001) * (k == juce::KeyPress::leftKey ? -1.0 : 1.0);
        const double secs = (double) proc.getCaptureLength() / juce::jmax (1.0, proc.getSampleRateUsed());
        proc.addMove (selA * secs, selB * secs, step);
        redraw();
        return true;
    }
    return false;
}

void VoxScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (zoomInArea.contains (e.position) || zoomOutArea.contains (e.position)) return;
    if (canEdit() && lastTopLane.contains (e.position))
    {
        // Double-click on the top lane: a warp marker (like Ableton). On a marker set by
        // hand it removes it; anywhere else it puts a new one there.
        if (! warpVisible()) return;
        const auto m = proc.getWarpMarkers();
        const int i = markerAt (m, e.position.x, 5.0f);
        if (i >= 0)
        {
            if (m[(size_t) i].pinned) proc.removeWarpPin (m[(size_t) i].dubSec, 0.02);
        }
        else
        {
            const double t = secondsAtX (e.position.x);
            proc.setWarpPin (proc.dubSecondsAt (t), t, juce::String::fromUTF8 ("Poner punto warp"));
        }
        redraw();
        return;
    }
    if (viewLen < 0.999) { viewStart = 0.0; viewLen = 1.0; }
    else zoomAround (fracAt (e.position.x), 4.0);
    redraw();
}

void VoxScreen::mouseMove (const juce::MouseEvent& e)
{
    const bool overButton = zoomInArea.contains (e.position) || zoomOutArea.contains (e.position) || zoomAllArea.contains (e.position);
    if (! overButton && warpVisible() && warpStrip().contains (e.position))
    {
        const bool onMarker = markerAt (proc.getWarpMarkers(), e.position.x, 7.0f) >= 0;
        setMouseCursor (onMarker ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        return;
    }
    if (! overButton && canEdit() && lastTopLane.contains (e.position))
    {
        const double f = viewStart + fracAt (e.position.x) * viewLen;
        setMouseCursor (selA >= 0.0 && f >= selA && f <= selB ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::IBeamCursor);
        return;
    }
    setMouseCursor (overButton ? juce::MouseCursor::PointingHandCursor
                               : viewLen < 0.999 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void VoxScreen::paint (juce::Graphics& g)
{
    paintCached (g, *this, layer, layerDirty, [this] (juce::Graphics& cg)
    {
        counterRect = {};
        playhead = {};
        paintContent (cg);
    });
    paintOverlay (g);
}

void VoxScreen::paintOverlay (juce::Graphics& g)
{
    if (! counterRect.isEmpty()) drawBarCounter (g, proc, counterRect);
    const auto len = proc.getCaptureLength();
    if (playhead.isEmpty() || len <= 0) return;
    const auto rel = proc.getPlayPosition() - proc.getCaptureOrigin();
    const double relFrac = (double) rel / (double) len;
    if (rel >= 0 && rel <= len && relFrac >= viewStart && relFrac <= viewStart + viewLen)
    {
        const float x = playhead.getX() + (float) ((relFrac - viewStart) / viewLen) * playhead.getWidth();
        g.setGradientFill (juce::ColourGradient (ice.withAlpha (0.0f), x - 18.0f, 0, ice.withAlpha (0.12f), x, 0, false));
        g.fillRect (x - 18.0f, playhead.getY(), 18.0f, playhead.getHeight());
        g.setColour (ice);
        g.fillRect (x - 0.75f, playhead.getY(), 1.5f, playhead.getHeight());
    }
}

void VoxScreen::paintContent (juce::Graphics& g)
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
        g.drawText (juce::String::fromUTF8 ("Las pistas con LACH Background en modo DOBLE la usan solas. No hace falta Sidechain."),
                    bottomLane.withTrimmedTop (bottomLane.getHeight() * 0.25f + 26.0f).removeFromTop (22.0f),
                    juce::Justification::centred, false);
        g.setColour (cyan);
        g.setFont (wide (10.0f, 0.22f));
        g.drawText (proc.isGuideFileLocated() ? juce::String::fromUTF8 ("GUÍA CARGADA Y UBICADA: ") + proc.getLoadedFileName().toUpperCase()
                                              : juce::String::fromUTF8 ("GRABA LA GUÍA AL DARLE PLAY · O ARRASTRA AQUÍ LA GUÍA CONSOLIDADA (CMD+J)"),
                    bottomLane.withTrimmedTop (bottomLane.getHeight() * 0.25f + 52.0f).removeFromTop (18.0f),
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
        counterRect = juce::Rectangle<float> { bounds.getRight() - 356.0f, bounds.getY() + 12.0f, 140.0f, 20.0f };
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
        g.setColour (cyan);
        g.setFont (wide (10.5f, 0.25f));
        g.drawText (juce::String::fromUTF8 ("O ARRASTRA AQUÍ LA VOZ YA CONSOLIDADA (CMD+J) · NO HACE FALTA GRABAR"),
                    card.translated (0.0f, card.getHeight() + 8.0f).withHeight (18.0f), juce::Justification::centred, false);
        if (stage == Stage::armed && blink)
        {
            g.setColour (alert);
            g.setFont (wide (12.0f, 0.3f));
            g.drawText ("ESPERANDO PLAY", bounds.withTrimmedTop (bounds.getHeight() - 40.0f),
                        juce::Justification::centred, false);
        }
        counterRect = juce::Rectangle<float> { bounds.getRight() - 356.0f, bounds.getY() + 12.0f, 140.0f, 20.0f };
        return;
    }

    const float width = topLane.getWidth();
    clampView();
    lastLaneX = topLane.getX();
    lastLaneW = width;
    lastTopLane = topLane;

    // Zoom: which part of the capture is visible (peaks index range).
    const double firstPeak = viewStart * numPeaks;
    const double peaksPerPx = viewLen * numPeaks / width;

    auto levelAt = [&] (const std::vector<float>& src, int x) -> float
    {
        if (src.empty()) return 0.0f;
        const double a = firstPeak + x * peaksPerPx;
        if (peaksPerPx < 1.0)
        {
            // Zoomed in further than the stored detail: glide between neighbouring points.
            const int i = (int) a;
            const float mu = (float) (a - i);
            auto at = [&] (int k) { return (k >= 0 && k < (int) src.size()) ? levelOf (src[(size_t) k]) : 0.0f; };
            return at (i) + mu * (at (i + 1) - at (i));
        }
        const int i0 = (int) a, i1 = juce::jmax (i0 + 1, (int) (a + peaksPerPx));
        float p = 0.0f;
        for (int i = i0; i < i1 && i < (int) src.size(); ++i) if (i >= 0) p = juce::jmax (p, src[(size_t) i]);
        return levelOf (p);
    };

    std::vector<float> gl ((size_t) width), al ((size_t) width), ol ((size_t) width);
    for (int x = 0; x < (int) width; ++x)
    {
        gl[(size_t) x] = levelAt (guide, x);
        al[(size_t) x] = levelAt (aligned, x);
        ol[(size_t) x] = levelAt (dub, x);
    }
    if (drag == Drag::move && std::abs (previewShift) > 0.0 && selA >= 0.0)
    {
        // While dragging a piece: show it where it will land.
        const double secs = (double) len / sr;
        const float dx = (float) (previewShift / secs / viewLen * width);
        std::vector<float> moved = al;
        for (int x = 0; x < (int) width; ++x)
        {
            const double f = viewStart + (double) x / width * viewLen;
            if (f < selA || f > selB) continue;
            const int src = (int) std::lround ((float) x - dx);
            moved[(size_t) x] = src >= 0 && src < (int) width ? al[(size_t) src] : 0.0f;
        }
        al = std::move (moved);
    }
    if (drag == Drag::warp && std::abs (warpNew - warpOld) > 0.0)
    {
        // While dragging a warp marker: the audio between its neighbours stretches to follow.
        const float xl = xOfSeconds (juce::jmax (0.0, warpLo - 0.01)), xr = xOfSeconds (warpHi + 0.01);
        const float xo = xOfSeconds (warpOld), xn = xOfSeconds (warpNew);
        std::vector<float> moved = al;
        for (int x = 0; x < (int) width; ++x)
        {
            const float px = topLane.getX() + (float) x;
            if (px <= xl || px >= xr) continue;
            const float src = px < xn ? xl + (px - xl) / juce::jmax (0.001f, xn - xl) * (xo - xl)
                                      : xo + (px - xn) / juce::jmax (0.001f, xr - xn) * (xr - xo);
            const int si = (int) std::lround (src - topLane.getX());
            moved[(size_t) x] = si >= 0 && si < (int) width ? al[(size_t) si] : 0.0f;
        }
        al = std::move (moved);
    }

    auto drawFilled = [&] (const std::vector<float>& lv, juce::Rectangle<float> lane, juce::Colour c, float alpha)
    {
        const float mid = lane.getCentreY(), half = lane.getHeight() * 0.46f;
        juce::Path shape;
        shape.startNewSubPath (lane.getX(), mid);
        for (int x = 0; x < (int) width; ++x) shape.lineTo (lane.getX() + (float) x, mid - lv[(size_t) x] * half);
        for (int x = (int) width - 1; x >= 0; --x) shape.lineTo (lane.getX() + (float) x, mid + lv[(size_t) x] * half);
        shape.closeSubPath();
        g.setGradientFill (juce::ColourGradient (c.withAlpha (alpha), 0, mid - half, c.withAlpha (alpha * 0.35f), 0, mid, true));
        g.fillPath (shape);
    };

    auto drawLine = [&] (const std::vector<float>& lv, juce::Rectangle<float> lane, juce::Colour c, float t, bool glow)
    {
        const float mid = lane.getCentreY(), half = lane.getHeight() * 0.46f;
        juce::Path top, bottom;
        for (int x = 0; x < (int) width; ++x)
        {
            const float h = lv[(size_t) x] * half;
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

    // TOP: the guide (solid blue) against what you are hearing now. With ESCUCHAR ALINEADA on
    // that is the aligned voice (cyan, sits right on the guide); off, it is your original take
    // (pink, visibly early or late). The two cross-fade when you switch.
    const bool hasAligned = ! aligned.empty();
    const float t = hasAligned ? listenBlend : 0.0f;
    std::vector<float> heard ((size_t) width);
    for (size_t x = 0; x < heard.size(); ++x) heard[x] = ol[x] + t * (al[x] - ol[x]);

    // A dragged-in voice not yet placed in the song: nothing to compare yet.
    const bool fileWaiting = stage == Stage::locating || stage == Stage::waitingGuide;
    if (! fileWaiting)
    {
        // Your voice is the solid shape (what you edit here); the guide is only an outline.
        const auto heardColour = offColour.interpolatedWith (alignedColour, t);
        drawFilled (heard, topLane, heardColour, 0.8f);
        drawLine (heard, topLane, heardColour, 1.0f, true);
        drawLine (gl, topLane, guideColour.brighter (0.6f).withAlpha (0.85f), 1.1f, false);
    }

    // Sync bar under the top lane: cyan where the voice starts and stops with the guide,
    // red where one sings and the other doesn't (out of time).
    if (! fileWaiting)
    {
        auto bar = juce::Rectangle<float> (topLane.getX(), topLane.getBottom() + 1.0f, width, 4.0f);
        g.setColour (line.withAlpha (0.4f));
        g.fillRect (bar);
        for (int x = 0; x < (int) width; ++x)
        {
            const float gv = gl[(size_t) x], hv = heard[(size_t) x];
            if (juce::jmax (gv, hv) < 0.45f) continue;     // both silent
            const bool off = std::abs (gv - hv) > 0.28f;
            g.setColour (off ? alert : cyan.withAlpha (0.8f));
            g.fillRect (bar.getX() + (float) x, bar.getY(), 1.0f, bar.getHeight());
        }
    }

    // BOTTOM: your original take with the guide's outline, for reference.
    drawFilled (ol, bottomLane, dubColour, 0.6f);
    drawLine (gl, bottomLane, guideColour.withAlpha (0.8f), 1.0f, false);

    // Ableton's bars along the bottom (like LACH Drums): a number on every bar line,
    // bar.beat when zoomed in, and the bar at the left edge always visible.
    {
        const auto mus = proc.getMusical();
        const double qPerSample = mus.bpm / 60.0 / sr;
        const double barQ = mus.num * 4.0 / mus.den, beatQ = 4.0 / mus.den;
        const double pos0 = (double) proc.getPlayPosition();
        const double originS = (double) proc.getCaptureOrigin();
        const double visStartS = originS + viewStart * (double) len, visLenS = viewLen * (double) len;
        const double q0 = mus.ppq + (visStartS - pos0) * qPerSample;
        const double q1 = q0 + visLenS * qPerSample;
        const double visBars = (q1 - q0) / barQ;
        auto xAtQ = [&] (double q) { return ruler.getX() + (float) ((q - q0) / (q1 - q0)) * width; };
        int barStep = 1;
        for (int st : { 1, 2, 4, 8, 16, 32, 64, 128 }) { barStep = st; if (visBars / st <= 12.0) break; }
        const bool showBeats = visBars <= 4.0;
        const float top = topLane.getY(), bottom = bottomLane.getBottom();
        auto chip = juce::Rectangle<float> (ruler.getX() - 2.0f, ruler.getY(), 34.0f, ruler.getHeight());
        g.setFont (mono (10.0f));
        if (showBeats)
            for (double q = std::ceil (q0 / beatQ - 1.0e-9) * beatQ; q <= q1; q += beatQ)
            {
                const int bar = (int) std::floor (q / barQ + 1.0e-9);
                const int beat = (int) std::lround ((q - bar * barQ) / beatQ) + 1;
                if (beat == 1) continue;
                const float x = xAtQ (q);
                g.setColour (cyan.withAlpha (0.05f));
                g.drawVerticalLine ((int) x, top, bottom);
                g.setColour (cyan.withAlpha (0.25f));
                g.drawVerticalLine ((int) x, ruler.getY(), ruler.getY() + 3.0f);
                g.setColour (textDim.withAlpha (0.6f));
                if (x > chip.getRight() + 2.0f)
                    g.drawText (juce::String (bar + 1) + "." + juce::String (beat),
                            juce::Rectangle<float> (x + 3.0f, ruler.getY(), 48.0f, ruler.getHeight()), juce::Justification::centredLeft, false);
            }
        for (int bar = (int) std::ceil (q0 / barQ - 1.0e-9); bar * barQ <= q1; ++bar)
        {
            if (((bar % barStep) + barStep) % barStep != 0) continue;
            const float x = xAtQ (bar * barQ);
            g.setColour (cyan.withAlpha (0.13f));
            g.drawVerticalLine ((int) x, top, bottom);
            g.setColour (cyan.withAlpha (0.5f));
            g.drawVerticalLine ((int) x, ruler.getY(), ruler.getY() + 6.0f);
            g.setColour (text);
            if (x > chip.getRight() + 2.0f)
                g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 3.0f, ruler.getY(), 48.0f, ruler.getHeight()),
                            juce::Justification::centredLeft, false);
        }
        // The bar at the left edge, always shown.
        const int leftBar = (int) std::floor (q0 / barQ) + 1;
        g.setColour (juce::Colour (0xff030a18));
        g.fillRect (chip);
        g.setColour (cyan.withAlpha (0.6f));
        g.drawRect (chip, 1.0f);
        g.setColour (cyan);
        g.drawText (juce::String (leftBar), chip, juce::Justification::centred, false);
    }

    // Pieces moved by hand (amber) and the selected piece (white frame).
    {
        const double secs = (double) len / sr;
        auto xOf = [&] (double frac) { return topLane.getX() + (float) ((frac - viewStart) / viewLen) * width; };
        const auto amber = juce::Colour (0xffffb347);
        g.setFont (mono (10.0f));
        for (const auto& mv : proc.getMoves())
        {
            const float x0 = juce::jmax (topLane.getX(), xOf (mv.start / secs)), x1 = juce::jmin (topLane.getRight(), xOf (mv.end / secs));
            if (x1 <= x0) continue;
            g.setColour (amber.withAlpha (0.10f));
            g.fillRect (x0, topLane.getY(), x1 - x0, topLane.getHeight());
            g.setColour (amber.withAlpha (0.8f));
            g.fillRect (x0, topLane.getY(), x1 - x0, 2.0f);
            const int ms = (int) std::lround (mv.shift * 1000.0);
            g.drawText ((ms > 0 ? "+" : "") + juce::String (ms) + " ms", juce::Rectangle<float> (x0 + 3.0f, topLane.getY() + 3.0f, 70.0f, 12.0f),
                        juce::Justification::centredLeft, false);
        }
        if (selA >= 0.0 && selB > selA)
        {
            const float x0 = juce::jmax (topLane.getX(), xOf (selA)), x1 = juce::jmin (topLane.getRight(), xOf (selB));
            if (x1 > x0)
            {
                g.setColour (juce::Colours::white.withAlpha (0.07f));
                g.fillRect (x0, topLane.getY(), x1 - x0, topLane.getHeight());
                g.setColour (juce::Colours::white.withAlpha (0.75f));
                g.drawRect (juce::Rectangle<float> (x0, topLane.getY(), x1 - x0, topLane.getHeight()), 1.0f);
                if (drag == Drag::move && std::abs (previewShift) > 0.0)
                {
                    const int ms = (int) std::lround (previewShift * 1000.0);
                    g.setColour (juce::Colours::white);
                    g.drawText ((ms > 0 ? "+" : "") + juce::String (ms) + " ms", juce::Rectangle<float> (x0 + 3.0f, topLane.getBottom() - 15.0f, 80.0f, 12.0f),
                                juce::Justification::centredLeft, false);
                }
            }
        }
    }

    // Warp markers (when zoomed in): a line on each syllable start of your voice with a
    // handle in the strip at the top. Amber = moved by hand.
    if (warpVisible() && ! fileWaiting)
    {
        const auto amber = juce::Colour (0xffffb347);
        auto strip = topLane.withHeight (warpStripH);
        g.setColour (juce::Colour (0xff030a18).withAlpha (0.7f));
        g.fillRect (strip);
        g.setColour (line.withAlpha (0.6f));
        g.drawHorizontalLine ((int) strip.getBottom(), strip.getX(), strip.getRight());
        auto drawMarker = [&] (double outSec, bool pinned, bool active)
        {
            const float x = xOfSeconds (outSec);
            if (x < topLane.getX() - 6.0f || x > topLane.getRight() + 6.0f) return;
            const auto c = active ? juce::Colours::white : pinned ? amber : ice.withAlpha (0.55f);
            g.setColour (c.withAlpha (active || pinned ? 0.7f : 0.25f));
            g.drawVerticalLine ((int) x, strip.getBottom(), topLane.getBottom());
            juce::Path tri;
            tri.addTriangle (x - 5.0f, strip.getY() + 3.0f, x + 5.0f, strip.getY() + 3.0f, x, strip.getBottom() - 2.0f);
            g.setColour (c);
            if (pinned || active) g.fillPath (tri);
            else g.strokePath (tri, juce::PathStrokeType (1.0f));
        };
        for (const auto& m : proc.getWarpMarkers())
        {
            const bool active = drag == Drag::warp && std::abs (m.dubSec - warpDub) < 1.0e-6;
            drawMarker (active ? warpNew : m.outSec, m.pinned, active);
        }
        if (drag == Drag::warp)
        {
            const int ms = (int) std::lround ((warpNew - warpOld) * 1000.0);
            g.setColour (juce::Colours::white);
            g.setFont (mono (10.0f));
            g.drawText ((ms > 0 ? "+" : "") + juce::String (ms) + " ms",
                        juce::Rectangle<float> (xOfSeconds (warpNew) + 7.0f, strip.getY() + 3.0f, 70.0f, 12.0f), juce::Justification::centredLeft, false);
        }
    }
    else if (canEdit() && ! fileWaiting)
    {
        g.setColour (textDim.withAlpha (0.8f));
        g.setFont (wide (9.0f, 0.2f));
        g.drawText (juce::String::fromUTF8 ("ACERCA EL ZOOM PARA VER LOS PUNTOS WARP"),
                    topLane.withHeight (warpStripH).withTrimmedLeft (8.0f), juce::Justification::centredLeft, false);
    }

    // Song position: a bright scan line.
    // (drawn over the cached picture by paintOverlay, so playing only redraws this line)
    playhead = { topLane.getX(), topLane.getY(), width, bottomLane.getBottom() - topLane.getY() };

    // Overview strip when zoomed: where the visible window is in the whole take.
    if (viewLen < 0.999)
    {
        auto ov = juce::Rectangle<float> (bottomLane.getX(), bottomLane.getBottom() + 3.0f, width, 3.0f);
        g.setColour (line.withAlpha (0.5f));
        g.fillRect (ov);
        g.setColour (cyan);
        g.fillRect (ov.getX() + (float) viewStart * width, ov.getY(), juce::jmax (4.0f, (float) viewLen * width), ov.getHeight());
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
    if (fileWaiting)
        ;
    else if (! aligned.empty() && listenBlend > 0.5f)
        tag (topLane.withTrimmedTop (canEdit() ? warpStripH : 0.0f),
             { { juce::String::fromUTF8 ("TU VOZ ALINEADA (SE EDITA AQUÍ)"), alignedColour }, { juce::String::fromUTF8 ("LÍNEA: GUÍA"), guideColour } });
    else
        tag (topLane.withTrimmedTop (canEdit() ? warpStripH : 0.0f),
             { { "TU VOZ ORIGINAL", offColour }, { juce::String::fromUTF8 ("LÍNEA: GUÍA"), guideColour } });
    if (fileWaiting)
        tag (bottomLane, { { "VOZ CARGADA", dubColour } });
    else
        tag (bottomLane, { { "VOZ ORIGINAL", dubColour }, { juce::String::fromUTF8 ("GUÍA"), guideColour } });

    // Zoom buttons (top right).
    {
        auto drawBtn = [&g] (juce::Rectangle<float> r, const juce::String& txt)
        {
            g.setColour (juce::Colour (0xff030a18).withAlpha (0.9f));
            g.fillPath (chamfered (r, 5.0f));
            g.setColour (cyan.withAlpha (0.7f));
            g.strokePath (chamfered (r, 5.0f), juce::PathStrokeType (1.0f));
            g.setColour (ice);
            g.setFont (wide (txt.length() > 1 ? 9.5f : 14.0f, 0.15f));
            g.drawText (txt, r, juce::Justification::centred, false);
        };
        zoomOutArea = { bounds.getRight() - 150.0f, bounds.getY() + 12.0f, 26.0f, 20.0f };
        zoomInArea  = zoomOutArea.translated (30.0f, 0.0f);
        zoomAllArea = zoomInArea.translated (30.0f, 0.0f).withWidth (60.0f);
        drawBtn (zoomOutArea, juce::String::fromUTF8 ("−"));
        drawBtn (zoomInArea, "+");
        drawBtn (zoomAllArea, "TODO");
        counterRect = juce::Rectangle<float> { zoomOutArea.getX() - 206.0f, zoomOutArea.getY(), 140.0f, 20.0f };
        if (viewLen < 0.999)
        {
            g.setColour (textDim);
            g.setFont (mono (10.0f));
            g.drawText ("x" + juce::String (1.0 / viewLen, viewLen > 0.1 ? 1 : 0),
                        zoomOutArea.translated (-52.0f, 0.0f).withWidth (44.0f), juce::Justification::centredRight, false);
        }
    }

    if (stage == Stage::locating || stage == Stage::waitingGuide)
    {
        // A dragged-in voice waits to be found in the song (or for the guide).
        auto banner = bounds.withSizeKeepingCentre (600.0f, 64.0f).translated (0.0f, -bounds.getHeight() * 0.22f);
        g.setColour (juce::Colour (0xff030a18).withAlpha (0.9f));
        g.fillPath (chamfered (banner, 10.0f));
        g.setColour (stage == Stage::waitingGuide ? alert : cyan);
        g.strokePath (chamfered (banner, 10.0f), juce::PathStrokeType (1.2f));
        juce::String title, sub;
        if (stage == Stage::locating)
        {
            const double heard = proc.getLocateHeardSeconds();
            title = heard > 0.5 ? juce::String::fromUTF8 ("ESCUCHANDO DÓNDE VA LA VOZ... ") + juce::String ((int) heard) + " s"
                                : juce::String::fromUTF8 ("VOZ CARGADA · DALE PLAY EN CUALQUIER PARTE DE LA CANCIÓN");
            sub = juce::String::fromUTF8 ("Archivo: ") + proc.getLoadedFileName();
        }
        else
        {
            title = juce::String::fromUTF8 ("VOZ UBICADA · FALTA LA GUÍA COMPLETA");
            sub = juce::String::fromUTF8 ("Arrastra la guía consolidada al plugin en modo GUÍA, o dale PLAY a toda la canción.");
        }
        g.setColour (text);
        g.setFont (wide (12.0f, 0.2f));
        g.drawText (title, banner.withTrimmedBottom (26.0f).withTrimmedTop (8.0f), juce::Justification::centred, false);
        g.setColour (textDim);
        g.setFont (font (13.5f));
        g.drawText (sub, banner.withTrimmedTop (34.0f).withTrimmedBottom (8.0f), juce::Justification::centred, true);
    }

    if (stage == Stage::capturing)
    {
        auto rec = juce::Rectangle<float> (bounds.getRight() - 290.0f, bounds.getY() + 14.0f, 96.0f, 18.0f);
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
//==============================================================================
TrackList::TrackList (VoxSyncProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    captureAll.setTooltip (juce::String::fromUTF8 ("Prepara TODAS las pistas DOBLE a la vez. Dale PLAY a la canción y STOP al final: "
                                                   "se graban y se alinean todas solas. La pista GUÍA graba siempre, no hay que tocarla."));
    alignAll.setTooltip (juce::String::fromUTF8 ("Vuelve a alinear todas las pistas DOBLE que ya tienen captura."));
    close.setTooltip (juce::String::fromUTF8 ("Cierra la vista de todas las pistas y vuelve a los controles de esta pista."));
    zoomAll.setTooltip (juce::String::fromUTF8 ("Ver toda la canción."));
    captureAll.setColour (juce::TextButton::buttonOnColourId, cyan);
    alignAll.setColour (juce::TextButton::buttonOnColourId, blue);
    close.setColour (juce::TextButton::buttonOnColourId, indigo);
    captureAll.onClick = [this] { VoxSyncProcessor::captureAll(); update(); };
    alignAll.onClick = [this] { VoxSyncProcessor::alignAll(); update(); };
    close.onClick = [this] { if (onClose) onClose(); };
    zoomIn.onClick = [this] { zoomAround (wavesArea().getCentreX(), 2.0); };
    zoomOut.onClick = [this] { zoomAround (wavesArea().getCentreX(), 0.5); };
    zoomAll.onClick = [this] { viewLen = 0.0; redraw(); };
    for (auto* b : { &zoomOut, &zoomIn, &zoomAll }) b->setColour (juce::TextButton::buttonOnColourId, cyan);
    for (auto* b : { &captureAll, &alignAll, &close, &zoomOut, &zoomIn, &zoomAll }) addAndMakeVisible (b);
}

void TrackList::resized()
{
    close.setBounds (getWidth() - 196, 10, 178, 26);
    zoomAll.setBounds (getWidth() - 270, 10, 64, 26);
    zoomIn.setBounds (getWidth() - 306, 10, 32, 26);
    zoomOut.setBounds (getWidth() - 342, 10, 32, 26);
    captureAll.setBounds (20, getHeight() - 40, 170, 30);
    alignAll.setBounds (198, getHeight() - 40, 160, 30);
}

juce::Rectangle<float> TrackList::wavesArea() const
{
    return { (float) nameW + 18.0f, (float) (headerH + rulerH), (float) getWidth() - nameW - 34.0f,
             (float) (getHeight() - headerH - rulerH - footerH) };
}

int TrackList::laneHeight (int count) const
{
    const int avail = (int) wavesArea().getHeight();
    return juce::jlimit (58, 120, avail / juce::jmax (1, count));
}

int TrackList::visibleRows (int count) const
{
    return juce::jmax (1, (int) wavesArea().getHeight() / laneHeight (count));
}

juce::String TrackList::shortStatus (VoxSyncProcessor& p)
{
    const double sr = juce::jmax (1.0, p.getSampleRateUsed());
    const auto secs = (double) p.getCaptureLength() / sr;
    if (p.isGuideRole())
    {
        if (p.isLocatingFile()) return juce::String::fromUTF8 ("GUÍA CARGADA · BUSCANDO SU LUGAR");
        if (p.isGuideFileLocated()) return juce::String::fromUTF8 ("GUÍA LISTA");
        return p.getGuideRecordedSeconds() > 0.0 ? juce::String::fromUTF8 ("GRABA SOLA · ") + timeString (p.getGuideRecordedSeconds())
                                                 : juce::String ("GRABA SOLA AL DAR PLAY");
    }
    switch (p.getStage())
    {
        case Stage::empty:        return "SIN CAPTURA";
        case Stage::armed:        return juce::String::fromUTF8 ("LISTA · ESPERANDO PLAY");
        case Stage::capturing:    return "GRABANDO " + timeString (secs);
        case Stage::locating:     return juce::String::fromUTF8 ("BUSCANDO SU LUGAR");
        case Stage::waitingGuide: return juce::String::fromUTF8 ("ESPERANDO LA GUÍA");
        case Stage::analysing:    return "ALINEANDO " + juce::String (juce::roundToInt (p.getProgress() * 100.0)) + " %";
        case Stage::ready:        return "ALINEADA " + timeString (secs);
        case Stage::failed:       return p.getFailReason() == 1 ? juce::String::fromUTF8 ("NO SONÓ LA GUÍA") : juce::String ("NO SE PUDO ALINEAR");
    }
    return {};
}

void TrackList::computeSong()
{
    double a = 1.0e18, b = -1.0e18;
    for (auto* p : VoxSyncProcessor::allCopies())
    {
        const auto len = (double) p->getCaptureLength();
        if (len <= 0.0) continue;
        const double origin = p->isGuideRole() ? 0.0 : (double) p->getCaptureOrigin();
        if (p->isGuideRole())
        {
            // The guide records the whole song from 0:00; start where it actually has sound.
            std::vector<float> g, d, al;
            const int n = p->copyPeaks (g, d, al);
            int first = 0;
            while (first < n && g[(size_t) first] < 0.003f) ++first;
            if (first < n) a = juce::jmin (a, (double) first * VoxSyncProcessor::peakResolution);
            b = juce::jmax (b, len);
            continue;
        }
        a = juce::jmin (a, origin);
        b = juce::jmax (b, origin + len);
    }
    if (b <= a) { a = 0.0; b = juce::jmax (1.0, proc.getSampleRateUsed()) * 30.0; }
    const double pad = (b - a) * 0.02;
    songStart = juce::jmax (0.0, a - pad);
    songEnd = b + pad;
}

void TrackList::clampView()
{
    const double total = songEnd - songStart;
    if (viewLen <= 0.0 || viewLen >= total) { viewLen = 0.0; return; }
    const double minLen = juce::jmax (1.0, proc.getSampleRateUsed()) * 0.5;
    viewLen = juce::jmax (viewLen, minLen);
    viewStart = juce::jlimit (songStart, songEnd - viewLen, viewStart);
}

void TrackList::zoomAround (float x, double factor)
{
    computeSong();
    const auto w = wavesArea();
    const double len = viewLen > 0.0 ? viewLen : songEnd - songStart;
    const double start = viewLen > 0.0 ? viewStart : songStart;
    const double at = start + len * juce::jlimit (0.0, 1.0, (double) (x - w.getX()) / w.getWidth());
    const double newLen = len / factor;
    viewStart = at - (at - start) * (newLen / len);
    viewLen = newLen;
    clampView();
    redraw();
}

void TrackList::update()
{
    const auto copies = VoxSyncProcessor::allCopies();
    bool anyDub = false, anyTake = false;
    juce::String key;
    for (auto* p : copies)
    {
        key << p->getTrackLabel() << (int) p->isGuideRole() << shortStatus (*p) << p->getRenderGeneration() << "|";
        if (! p->isGuideRole())
        {
            anyDub = true;
            if (p->getStage() == Stage::ready || p->getStage() == Stage::failed) anyTake = true;
        }
    }
    const bool recording = VoxSyncProcessor::anyCapturing();
    captureAll.setButtonText (recording ? "DETENER TODAS" : "CAPTURAR TODAS");
    captureAll.setColour (juce::TextButton::buttonOnColourId, recording ? alert : cyan);
    captureAll.setToggleState (recording, juce::dontSendNotification);
    captureAll.setEnabled (anyDub);
    alignAll.setEnabled (anyTake);
    scroll = juce::jlimit (0, juce::jmax (0, (int) copies.size() - visibleRows ((int) copies.size())), scroll);
    // Redraw everything when something changed (twice a second at most while the song plays or
    // records); otherwise only the position line moves over the cached picture.
    ++ticks;
    const bool playing = proc.isHostPlaying() || recording;
    if ((key != shownKey && (! playing || ticks - lastFullTick >= 8)) || (playing && ticks - lastFullTick >= 15))
    {
        shownKey = key;
        lastFullTick = ticks;
        redraw();
    }
    else if (playing)
        repaint();
}

void TrackList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto area = wavesArea();
    if (e.position.x < area.getX())
    {
        // Over the names: scroll the list of tracks.
        const int total = (int) VoxSyncProcessor::allCopies().size();
        scroll = juce::jlimit (0, juce::jmax (0, total - visibleRows (total)), scroll + (w.deltaY < 0 ? 1 : (w.deltaY > 0 ? -1 : 0)));
        redraw();
        return;
    }
    computeSong();
    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
    {
        const double len = viewLen > 0.0 ? viewLen : songEnd - songStart;
        if (viewLen <= 0.0) { viewStart = songStart; viewLen = len; }
        viewStart -= (e.mods.isShiftDown() ? -1.0 : 1.0) * wheelPanAmount (w) * len;   // same way as the main screen
        clampView();
        redraw();
        return;
    }
    zoomAround (e.position.x, 1.0 / wheelZoomFactor (w));   // wheel forward zooms out, like LACH Level
}

void TrackList::mouseMagnify (const juce::MouseEvent& e, float scale) { zoomAround (e.position.x, scale); }

bool TrackList::alive (const VoxSyncProcessor* p)
{
    if (p == nullptr) return false;
    for (auto* c : VoxSyncProcessor::allCopies()) if (c == p) return true;
    return false;
}

bool TrackList::editable (const VoxSyncProcessor& p)
{
    return ! p.isGuideRole() && p.getStage() == Stage::ready && p.getCaptureLength() > 0 && p.getSampleRateUsed() > 0.0;
}

const TrackList::LaneHit* TrackList::laneAt (juce::Point<float> pos) const
{
    for (const auto& l : lanes)
        if (l.lane.contains (pos) && alive (l.p)) return &l;
    return nullptr;
}

bool TrackList::warpVisible() const
{
    return visibleLength() / juce::jmax (1.0, proc.getSampleRateUsed()) <= 30.0;
}

double TrackList::takeSecAt (const VoxSyncProcessor& p, float x) const
{
    const auto w = wavesArea();
    const double song = visibleStart() + visibleLength() * (double) (x - w.getX()) / w.getWidth();
    return (song - (double) p.getCaptureOrigin()) / p.getSampleRateUsed();
}

float TrackList::xAtTakeSec (const VoxSyncProcessor& p, double t) const
{
    const auto w = wavesArea();
    const double song = (double) p.getCaptureOrigin() + t * p.getSampleRateUsed();
    return w.getX() + (float) ((song - visibleStart()) / visibleLength()) * w.getWidth();
}

double TrackList::secondsPerPixel() const
{
    return visibleLength() / juce::jmax (1.0, proc.getSampleRateUsed()) / juce::jmax (1.0f, wavesArea().getWidth());
}

VoxSyncProcessor& TrackList::undoTarget() const
{
    return alive (lastEdited) ? *lastEdited : proc;
}

void TrackList::testMovePiece (VoxSyncProcessor& p, double a, double b, double shift)
{
    editP = lastEdited = &p;
    selA = a; selB = b;
    p.addMove (a, b, shift);
    redraw();
}

void TrackList::testShowSeconds (double songSecStart, double seconds)
{
    computeSong();
    const double sr = juce::jmax (1.0, proc.getSampleRateUsed());
    viewStart = songSecStart * sr;
    viewLen = seconds * sr;
    clampView();
    redraw();
}

void TrackList::mouseDown (const juce::MouseEvent& e)
{
    dragAnchor = -1.0;
    drag = Drag::none;
    previewShift = 0.0;
    computeSong();
    if (auto* hit = laneAt (e.position); hit != nullptr && editable (*hit->p))
    {
        auto& p = *hit->p;
        grabKeyboardFocus();
        const double t = takeSecAt (p, e.position.x);
        // Warp marker handles along the top of the double.
        if (warpVisible() && e.position.y < hit->lane.getY() + warpStripH)
        {
            const auto m = p.getWarpMarkers();
            int best = -1;
            float bestD = 7.0f;
            for (int i = 0; i < (int) m.size(); ++i)
            {
                const float d = std::abs (xAtTakeSec (p, m[(size_t) i].outSec) - e.position.x);
                if (d <= bestD) { bestD = d; best = i; }
            }
            if (best < 0) return;
            if (e.mods.isPopupMenu())
            {
                if (m[(size_t) best].pinned) { p.removeWarpPin (m[(size_t) best].dubSec, 0.02); lastEdited = &p; }
                redraw();
                return;
            }
            editP = &p;
            drag = Drag::warp;
            warpDub = m[(size_t) best].dubSec;
            warpOld = warpNew = m[(size_t) best].outSec;
            const double secs = (double) p.getCaptureLength() / p.getSampleRateUsed();
            warpLo = best > 0 ? m[(size_t) best - 1].outSec + 0.01 : 0.0;
            warpHi = best + 1 < (int) m.size() ? m[(size_t) best + 1].outSec - 0.01 : secs;
            redraw();
            return;
        }
        const bool inSel = editP == &p && selA >= 0.0 && t >= selA && t <= selB;
        if (e.mods.isPopupMenu())
        {
            // Right-click: the piece goes back to the automatic alignment.
            if (inSel) p.removeMovesIn (selA, selB); else p.removeMovesIn (t - 0.01, t + 0.01);
            lastEdited = &p;
            redraw();
            return;
        }
        if (editP != &p) { selA = selB = -1.0; }
        editP = &p;
        dragT0 = t;
        drag = inSel ? Drag::move : Drag::select;
        if (drag == Drag::select) selA = selB = t;
        redraw();
        return;
    }
    // Anywhere else (the guide, the ruler): drag moves along the song.
    if (wavesArea().contains (e.position) && viewLen > 0.0) { drag = Drag::pan; dragAnchor = viewStart; }
}

void TrackList::mouseDrag (const juce::MouseEvent& e)
{
    if (drag == Drag::warp && alive (editP))
    {
        const double fine = e.mods.isCommandDown() ? 0.25 : 1.0;
        warpNew = juce::jlimit (warpLo, juce::jmax (warpLo, warpHi), warpOld + (double) e.getDistanceFromDragStartX() * secondsPerPixel() * fine);
        redraw();
        return;
    }
    if (drag == Drag::select && alive (editP))
    {
        const double secs = (double) editP->getCaptureLength() / editP->getSampleRateUsed();
        const double t = juce::jlimit (0.0, secs, takeSecAt (*editP, e.position.x));
        selA = juce::jmin (dragT0, t);
        selB = juce::jmax (dragT0, t);
        redraw();
        return;
    }
    if (drag == Drag::move)
    {
        const double fine = e.mods.isCommandDown() ? 0.25 : 1.0;
        previewShift = juce::jlimit (-0.5, 0.5, (double) e.getDistanceFromDragStartX() * secondsPerPixel() * fine);
        redraw();
        return;
    }
    if (dragAnchor < 0.0) return;
    viewStart = dragAnchor - (double) e.getDistanceFromDragStartX() / wavesArea().getWidth() * viewLen;
    clampView();
    redraw();
}

void TrackList::mouseUp (const juce::MouseEvent&)
{
    if (alive (editP))
    {
        if (drag == Drag::select && selB - selA < 0.02) selA = selB = -1.0;   // a click clears the selection
        if (drag == Drag::move && std::abs (previewShift) >= 0.0005) { editP->addMove (selA, selB, previewShift); lastEdited = editP; }
        if (drag == Drag::warp && std::abs (warpNew - warpOld) >= 0.0005)
        {
            editP->setWarpPin (warpDub, warpNew, juce::String::fromUTF8 ("Mover punto warp"));
            lastEdited = editP;
        }
    }
    drag = Drag::none;
    previewShift = 0.0;
    redraw();
}

void TrackList::mouseMove (const juce::MouseEvent& e)
{
    if (auto* hit = laneAt (e.position); hit != nullptr && editable (*hit->p))
    {
        if (warpVisible() && e.position.y < hit->lane.getY() + warpStripH)
        {
            bool on = false;
            for (const auto& m : hit->p->getWarpMarkers())
                if (std::abs (xAtTakeSec (*hit->p, m.outSec) - e.position.x) <= 7.0f) { on = true; break; }
            setMouseCursor (on ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
            return;
        }
        const double t = takeSecAt (*hit->p, e.position.x);
        const bool inSel = editP == hit->p && selA >= 0.0 && t >= selA && t <= selB;
        setMouseCursor (inSel ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::IBeamCursor);
        return;
    }
    setMouseCursor (viewLen > 0.0 && wavesArea().contains (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

bool TrackList::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && selA >= 0.0) { selA = selB = -1.0; redraw(); return true; }
    if (selA >= 0.0 && alive (editP) && editable (*editP) && (k == juce::KeyPress::leftKey || k == juce::KeyPress::rightKey))
    {
        // Arrow keys nudge the selected piece 1 ms (Shift: 10 ms).
        const double step = (k.getModifiers().isShiftDown() ? 0.010 : 0.001) * (k == juce::KeyPress::leftKey ? -1.0 : 1.0);
        editP->addMove (selA, selB, step);
        lastEdited = editP;
        redraw();
        return true;
    }
    return false;
}

void TrackList::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! wavesArea().contains (e.position)) return;
    if (auto* hit = laneAt (e.position); hit != nullptr && editable (*hit->p) && warpVisible())
    {
        // On a double, zoomed in: a warp marker (like Ableton). On one moved by hand it
        // removes it; anywhere else it puts a new one there.
        auto& p = *hit->p;
        for (const auto& m : p.getWarpMarkers())
            if (std::abs (xAtTakeSec (p, m.outSec) - e.position.x) <= 5.0f)
            {
                if (m.pinned) { p.removeWarpPin (m.dubSec, 0.02); lastEdited = &p; }
                redraw();
                return;
            }
        const double t = takeSecAt (p, e.position.x);
        p.setWarpPin (p.dubSecondsAt (t), t, juce::String::fromUTF8 ("Poner punto warp"));
        lastEdited = &p;
        redraw();
        return;
    }
    if (viewLen > 0.0) { viewLen = 0.0; redraw(); }
    else zoomAround (e.position.x, 4.0);
}

void TrackList::paint (juce::Graphics& g)
{
    paintCached (g, *this, layer, layerDirty, [this] (juce::Graphics& cg) { playhead = {}; paintContent (cg); });
    drawBarCounter (g, proc, { 330.0f, 13.0f, 140.0f, 20.0f });
    if (playhead.isEmpty() || phLen <= 0.0) return;
    const double pos = (double) proc.getPlayPosition();
    if (pos >= phStart && pos <= phStart + phLen)
    {
        const float x = playhead.getX() + (float) ((pos - phStart) / phLen) * playhead.getWidth();
        g.setColour (ice);
        g.fillRect (x - 0.75f, playhead.getY(), 1.5f, playhead.getHeight());
    }
}

void TrackList::paintContent (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff06142c), 0, b.getY(), juce::Colour (0xff020610), 0, b.getBottom(), false));
    g.fillPath (chamfered (b.reduced (1.0f), 18.0f));
    drawGrid (g, b.reduced (10.0f), 24.0f, 0.04f);
    g.setColour (cyan.withAlpha (0.6f));
    g.strokePath (chamfered (b.reduced (1.0f), 18.0f), juce::PathStrokeType (1.2f));

    const auto copies = VoxSyncProcessor::allCopies();
    const int count = (int) copies.size();
    g.setColour (cyan);
    g.fillRect (20.0f, 22.0f, 5.0f, 2.0f);
    g.setFont (wide (12.5f, 0.25f));
    g.setColour (text);
    g.drawText ("TODAS LAS PISTAS", juce::Rectangle<float> (32, 12, 300, 22), juce::Justification::centredLeft, false);
    const float titleW = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "TODAS LAS PISTAS");
    g.setColour (cyan);
    g.drawText (juce::String::fromUTF8 ("· ") + juce::String (count), juce::Rectangle<float> (32 + titleW + 8, 12, 60, 22),
                juce::Justification::centredLeft, false);

    computeSong();
    clampView();
    const double vStart = viewLen > 0.0 ? viewStart : songStart;
    const double vLen = viewLen > 0.0 ? viewLen : songEnd - songStart;
    const auto area = wavesArea();
    const float W = area.getWidth();
    const double sr = juce::jmax (1.0, proc.getSampleRateUsed());

    // The guide's envelope, drawn faintly behind every double so you see if they match.
    std::vector<float> guidePk;
    for (auto* p : copies)
        if (p->isGuideRole()) { std::vector<float> d, a; p->copyPeaks (guidePk, d, a); break; }

    auto levelAt = [&] (const std::vector<float>& pk, double origin, int x) -> float
    {
        if (pk.empty()) return 0.0f;
        const double s0 = vStart + (double) x / W * vLen - origin, s1 = vStart + (double) (x + 1) / W * vLen - origin;
        int i0 = (int) std::floor (s0 / VoxSyncProcessor::peakResolution), i1 = (int) std::ceil (s1 / VoxSyncProcessor::peakResolution);
        i1 = juce::jmax (i1, i0 + 1);
        float p = 0.0f;
        for (int i = juce::jmax (0, i0); i < i1 && i < (int) pk.size(); ++i) p = juce::jmax (p, pk[(size_t) i]);
        return levelOf (p);
    };

    // Bars of Ableton along the top of the lanes.
    const auto mus = proc.getMusical();
    const double qPerSample = mus.bpm / 60.0 / sr;
    const double barQ = mus.num * 4.0 / mus.den;
    const double pos0 = (double) proc.getPlayPosition();
    const double q0 = mus.ppq + (vStart - pos0) * qPerSample, q1 = q0 + vLen * qPerSample;
    auto xAtQ = [&] (double q) { return area.getX() + (float) ((q - q0) / (q1 - q0)) * W; };
    const int laneH = laneHeight (count);
    const int rows = visibleRows (count);
    const float lanesBottom = area.getY() + (float) (juce::jmax (1, juce::jmin (rows, count - scroll)) * laneH);
    {
        const auto ruler = juce::Rectangle<float> (area.getX(), (float) headerH, W, (float) rulerH);
        int barStep = 1;
        for (int st : { 1, 2, 4, 8, 16, 32, 64, 128 }) { barStep = st; if ((q1 - q0) / barQ / st <= 14.0) break; }
        g.setFont (mono (10.5f));
        for (int bar = (int) std::ceil (q0 / barQ - 1.0e-9); bar * barQ <= q1; ++bar)
        {
            if (((bar % barStep) + barStep) % barStep != 0) continue;
            const float x = xAtQ (bar * barQ);
            g.setColour (cyan.withAlpha (0.12f));
            g.drawVerticalLine ((int) x, area.getY(), lanesBottom);
            g.setColour (cyan.withAlpha (0.5f));
            g.drawVerticalLine ((int) x, ruler.getBottom() - 7.0f, ruler.getBottom());
            g.setColour (text);
            g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 3.0f, ruler.getY(), 44.0f, ruler.getHeight() - 4.0f),
                        juce::Justification::centredLeft, false);
        }
        g.setColour (textDim);
        g.setFont (wide (8.5f, 0.3f));
        g.drawText (juce::String::fromUTF8 ("COMPÁS"), juce::Rectangle<float> (20.0f, ruler.getY(), (float) nameW - 10.0f, ruler.getHeight() - 4.0f),
                    juce::Justification::centredRight, false);
    }

    lanes.clear();
    for (int row = 0; row < rows; ++row)
    {
        const int i = row + scroll;
        if (i >= count) break;
        auto* p = copies[(size_t) i];
        const bool mine = p == &proc;
        const float y = area.getY() + (float) (row * laneH);
        const auto laneBox = juce::Rectangle<float> (16.0f, y + 3.0f, b.getWidth() - 32.0f, (float) laneH - 6.0f);
        g.setColour (mine ? cyan.withAlpha (0.10f) : glass.withAlpha (0.45f));
        g.fillPath (chamfered (laneBox, 7.0f));
        g.setColour (mine ? cyan.withAlpha (0.75f) : line.withAlpha (0.6f));
        g.strokePath (chamfered (laneBox, 7.0f), juce::PathStrokeType (mine ? 1.4f : 1.0f));

        // Name column.
        const auto tc = p->getTrackColour();
        g.setColour (tc.getAlpha() > 0 ? tc.withAlpha (1.0f) : (p->isGuideRole() ? blue : cyan));
        g.fillRect (laneBox.getX() + 8.0f, laneBox.getY() + 8.0f, 4.0f, laneBox.getHeight() - 16.0f);
        g.setColour (text);
        g.setFont (font (14.0f, true));
        g.drawFittedText (p->getTrackLabel(), juce::Rectangle<float> (laneBox.getX() + 20.0f, laneBox.getY() + 5.0f, (float) nameW - 30.0f, 20.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.7f);
        const auto chip = juce::Rectangle<float> (laneBox.getX() + 20.0f, laneBox.getY() + 28.0f, 60.0f, 18.0f);
        const auto rc = p->isGuideRole() ? blue : cyan;
        g.setColour (rc.withAlpha (0.18f));
        g.fillPath (chamfered (chip, 4.0f));
        g.setColour (rc);
        g.strokePath (chamfered (chip, 4.0f), juce::PathStrokeType (1.0f));
        g.setFont (wide (8.5f, 0.2f));
        g.drawText (p->isGuideRole() ? juce::String::fromUTF8 ("GUÍA") : juce::String ("DOBLE"), chip, juce::Justification::centred, false);
        if (mine)
        {
            g.setColour (cyan);
            g.drawText ("ESTA", chip.translated (66.0f, 0.0f).withWidth (40.0f), juce::Justification::centredLeft, false);
        }
        const auto st = p->getStage();
        const bool rec = ! p->isGuideRole() && (st == Stage::armed || st == Stage::capturing);
        const bool bad = ! p->isGuideRole() && st == Stage::failed;
        const bool ok = p->isGuideRole() ? p->getGuideRecordedSeconds() > 0.0 || p->isGuideFileLocated() : st == Stage::ready;
        if (laneBox.getHeight() > 56.0f)
        {
            g.setColour (rec || bad ? alert.interpolatedWith (ice, 0.3f) : (ok ? cyan : textDim));
            g.setFont (mono (11.0f));
            g.drawFittedText (shortStatus (*p), juce::Rectangle<float> (laneBox.getX() + 20.0f, chip.getBottom() + 3.0f, (float) nameW - 30.0f, 16.0f).toNearestInt(),
                              juce::Justification::centredLeft, 1, 0.7f);
        }

        // The lane: this track's voice on the song timeline.
        const auto lane = juce::Rectangle<float> (area.getX(), laneBox.getY() + 4.0f, W, laneBox.getHeight() - 8.0f);
        lanes.push_back ({ lane, p });
        g.saveState();
        g.reduceClipRegion (lane.toNearestInt());
        const float mid = lane.getCentreY(), half = lane.getHeight() * 0.46f;
        g.setColour (cyan.withAlpha (0.10f));
        g.drawHorizontalLine ((int) mid, lane.getX(), lane.getRight());

        std::vector<float> gp, dp, ap;
        p->copyPeaks (gp, dp, ap);
        const double origin = p->isGuideRole() ? 0.0 : (double) p->getCaptureOrigin();
        const bool aligned = ! p->isGuideRole() && st == Stage::ready && ! ap.empty();
        const auto& main = p->isGuideRole() ? gp : (aligned ? ap : dp);
        const auto colour = p->isGuideRole() ? guideColour : (aligned ? alignedColour : dubColour);

        std::vector<float> lv ((size_t) W), gl ((size_t) W);
        for (int x = 0; x < (int) W; ++x)
        {
            lv[(size_t) x] = levelAt (main, origin, x) * half;
            gl[(size_t) x] = p->isGuideRole() ? 0.0f : levelAt (guidePk, 0.0, x) * half;
        }
        const bool editing = p == editP && editable (*p);
        if (editing && drag == Drag::move && std::abs (previewShift) > 0.0 && selA >= 0.0)
        {
            // While dragging a piece: show it where it will land.
            const float x0 = xAtTakeSec (*p, selA) - area.getX(), x1 = xAtTakeSec (*p, selB) - area.getX();
            const float dx = (float) (previewShift / secondsPerPixel());
            auto moved = lv;
            for (int x = juce::jmax (0, (int) x0); x <= juce::jmin ((int) W - 1, (int) x1); ++x)
            {
                const int src = (int) std::lround ((float) x - dx);
                moved[(size_t) x] = src >= 0 && src < (int) W ? lv[(size_t) src] : 0.0f;
            }
            lv = std::move (moved);
        }
        if (editing && drag == Drag::warp && std::abs (warpNew - warpOld) > 0.0)
        {
            // While dragging a warp marker: the audio between its neighbours stretches to follow.
            const float xl = xAtTakeSec (*p, juce::jmax (0.0, warpLo - 0.01)) - area.getX(), xr = xAtTakeSec (*p, warpHi + 0.01) - area.getX();
            const float xo = xAtTakeSec (*p, warpOld) - area.getX(), xn = xAtTakeSec (*p, warpNew) - area.getX();
            auto moved = lv;
            for (int x = 0; x < (int) W; ++x)
            {
                const float px = (float) x;
                if (px <= xl || px >= xr) continue;
                const float src = px < xn ? xl + (px - xl) / juce::jmax (0.001f, xn - xl) * (xo - xl)
                                          : xo + (px - xn) / juce::jmax (0.001f, xr - xn) * (xr - xo);
                const int si = (int) std::lround (src);
                moved[(size_t) x] = si >= 0 && si < (int) W ? lv[(size_t) si] : 0.0f;
            }
            lv = std::move (moved);
        }
        juce::Path shape, top, guideLine;
        shape.startNewSubPath (lane.getX(), mid);
        for (int x = 0; x < (int) W; ++x)
        {
            const float px = lane.getX() + (float) x;
            shape.lineTo (px, mid - lv[(size_t) x]);
            if (x == 0) top.startNewSubPath (px, mid - lv[0]); else top.lineTo (px, mid - lv[(size_t) x]);
            if (x == 0) guideLine.startNewSubPath (px, mid - gl[0]); else guideLine.lineTo (px, mid - gl[(size_t) x]);
        }
        for (int x = (int) W - 1; x >= 0; --x) shape.lineTo (lane.getX() + (float) x, mid + lv[(size_t) x]);
        shape.closeSubPath();
        g.setColour (colour.withAlpha (0.32f));
        g.fillPath (shape);
        drawGlowPath (g, top, colour.interpolatedWith (ice, 0.25f), 1.0f);
        {
            juce::Path bottomEdge;
            for (int x = 0; x < (int) W; ++x)
                if (x == 0) bottomEdge.startNewSubPath (lane.getX(), mid + lv[0]); else bottomEdge.lineTo (lane.getX() + (float) x, mid + lv[(size_t) x]);
            g.setColour (colour.interpolatedWith (ice, 0.25f).withAlpha (0.6f));
            g.strokePath (bottomEdge, juce::PathStrokeType (1.0f));
        }
        if (! p->isGuideRole() && ! guidePk.empty())
        {
            g.setColour (guideColour.withAlpha (0.75f));
            g.strokePath (guideLine, juce::PathStrokeType (1.0f));
        }
        if (editable (*p))
        {
            const auto amber = juce::Colour (0xffffb347);
            g.setFont (mono (9.5f));
            // Pieces moved by hand (amber, with their ms).
            for (const auto& mv : p->getMoves())
            {
                const float x0 = juce::jmax (lane.getX(), xAtTakeSec (*p, mv.start)), x1 = juce::jmin (lane.getRight(), xAtTakeSec (*p, mv.end));
                if (x1 <= x0) continue;
                g.setColour (amber.withAlpha (0.10f));
                g.fillRect (x0, lane.getY(), x1 - x0, lane.getHeight());
                g.setColour (amber.withAlpha (0.8f));
                g.fillRect (x0, lane.getBottom() - 2.0f, x1 - x0, 2.0f);
                const int ms = (int) std::lround (mv.shift * 1000.0);
                g.drawText ((ms > 0 ? "+" : "") + juce::String (ms) + " ms", juce::Rectangle<float> (x0 + 3.0f, lane.getBottom() - 14.0f, 70.0f, 11.0f),
                            juce::Justification::centredLeft, false);
            }
            // The selected piece (white frame).
            if (editing && selA >= 0.0 && selB > selA)
            {
                const float x0 = juce::jmax (lane.getX(), xAtTakeSec (*p, selA)), x1 = juce::jmin (lane.getRight(), xAtTakeSec (*p, selB));
                if (x1 > x0)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.07f));
                    g.fillRect (x0, lane.getY(), x1 - x0, lane.getHeight());
                    g.setColour (juce::Colours::white.withAlpha (0.75f));
                    g.drawRect (juce::Rectangle<float> (x0, lane.getY(), x1 - x0, lane.getHeight()), 1.0f);
                    if (drag == Drag::move && std::abs (previewShift) > 0.0)
                    {
                        const int ms = (int) std::lround (previewShift * 1000.0);
                        g.setColour (juce::Colours::white);
                        g.drawText ((ms > 0 ? "+" : "") + juce::String (ms) + " ms", juce::Rectangle<float> (x0 + 3.0f, lane.getY() + warpStripH + 2.0f, 80.0f, 12.0f),
                                    juce::Justification::centredLeft, false);
                    }
                }
            }
            // Warp markers (zoomed in): a handle on each syllable start along the top.
            if (warpVisible())
            {
                const auto strip = lane.withHeight (warpStripH);
                g.setColour (juce::Colour (0xff030a18).withAlpha (0.6f));
                g.fillRect (strip);
                for (const auto& m : p->getWarpMarkers())
                {
                    const bool active = editing && drag == Drag::warp && std::abs (m.dubSec - warpDub) < 1.0e-6;
                    const float x = xAtTakeSec (*p, active ? warpNew : m.outSec);
                    if (x < lane.getX() - 6.0f || x > lane.getRight() + 6.0f) continue;
                    const auto c = active ? juce::Colours::white : m.pinned ? amber : ice.withAlpha (0.55f);
                    g.setColour (c.withAlpha (active || m.pinned ? 0.7f : 0.22f));
                    g.drawVerticalLine ((int) x, strip.getBottom(), lane.getBottom());
                    juce::Path tri;
                    tri.addTriangle (x - 4.5f, strip.getY() + 2.0f, x + 4.5f, strip.getY() + 2.0f, x, strip.getBottom() - 1.0f);
                    g.setColour (c);
                    if (m.pinned || active) g.fillPath (tri); else g.strokePath (tri, juce::PathStrokeType (1.0f));
                }
                if (editing && drag == Drag::warp)
                {
                    const int ms = (int) std::lround ((warpNew - warpOld) * 1000.0);
                    g.setColour (juce::Colours::white);
                    g.drawText ((ms > 0 ? "+" : "") + juce::String (ms) + " ms",
                                juce::Rectangle<float> (xAtTakeSec (*p, warpNew) + 7.0f, strip.getY() + 1.0f, 70.0f, 12.0f), juce::Justification::centredLeft, false);
                }
            }
        }
        if (main.empty() || p->getCaptureLength() <= 0)
        {
            g.setColour (textDim.withAlpha (0.7f));
            g.setFont (font (12.0f));
            g.drawText (p->isGuideRole() ? juce::String::fromUTF8 ("La guía aparece aquí al darle PLAY")
                                         : juce::String::fromUTF8 ("Sin captura: CAPTURAR TODAS y PLAY"),
                        lane, juce::Justification::centred, false);
        }
        g.restoreState();
    }

    // Song position across all lanes: drawn by paint() over the cached picture.
    phStart = vStart; phLen = vLen;
    playhead = { area.getX(), (float) headerH, W, lanesBottom - (float) headerH };

    if (count > rows)
    {
        g.setColour (textDim);
        g.setFont (font (10.0f));
        g.drawText (juce::String::fromUTF8 ("rueda sobre los nombres para ver más · ") + juce::String (scroll + 1) + "-"
                        + juce::String (juce::jmin (count, scroll + rows)) + " de " + juce::String (count),
                    juce::Rectangle<float> (20.0f, area.getBottom() + 2.0f, (float) nameW + 160.0f, 12.0f),
                    juce::Justification::centredLeft, false);
    }

    g.setColour (textDim);
    g.setFont (font (11.0f));
    g.drawFittedText (juce::String::fromUTF8 ("Línea azul: la guía. Arrastra sobre un coro para elegir un pedazo y arrástralo para correrlo (clic derecho: automático). "
                                              "Con zoom salen los puntos WARP arriba de cada coro: arrástralos; doble clic pone o quita uno. Rueda: zoom · Shift + rueda: a los lados."),
                      juce::Rectangle<int> (374, getHeight() - 44, getWidth() - 390, 38), juce::Justification::centredLeft, 2, 0.8f);
}

VoxSyncEditor::VoxSyncEditor (VoxSyncProcessor& p)
    : AudioProcessorEditor (p), proc (p), screen (p), dragTile (p), trackList (p),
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
    loadButton.setTooltip (juce::String::fromUTF8 ("En vez de capturar: elige el audio de esta pista ya consolidado (Cmd+J en Ableton). "
                                                   "También puedes arrastrarlo encima del plugin. Al darle PLAY el plugin encuentra solo dónde va."));
    loadButton.setColour (juce::TextButton::buttonOnColourId, cyan);
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige el audio consolidado de esta pista"),
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().existsAsFile()) loadFile (fc.getResult());
                              });
    };
    listen.setTooltip (juce::String::fromUTF8 ("Encendido: escuchas la voz alineada. Apagado: escuchas tu voz original para comparar."));

    captureButton.setColour (juce::TextButton::buttonOnColourId, cyan);
    alignButton.setColour (juce::TextButton::buttonOnColourId, blue);
    clearButton.setColour (juce::TextButton::buttonOnColourId, indigo);

    captureButton.onClick = [this]
    {
        if (proc.isGuideRole()) { proc.restartGuide(); timerCallback(); return; }   // the guide: start it again
        const auto st = proc.getStage();
        if (st == Stage::armed || st == Stage::capturing) proc.stopCapture();
        else proc.startCapture();
        timerCallback();
    };
    alignButton.onClick = [this] { proc.realign(); timerCallback(); };
    clearButton.onClick = [this] { proc.clearAllUndoable(); timerCallback(); };

    undoButton.setTooltip (juce::String::fromUTF8 ("Deshacer (Cmd+Z): vuelve atrás el último cambio de perillas, ESCUCHAR, rol o BORRAR."));
    redoButton.setTooltip (juce::String::fromUTF8 ("Rehacer (Cmd+Shift+Z)."));
    // In TODAS LAS PISTAS the buttons undo the last track edited there (each track keeps its own history).
    undoButton.onClick = [this] { auto& t = undoProc(); t.undoManager.undo(); t.runBackgroundNow(); timerCallback(); repaint(); trackList.redraw(); };
    redoButton.onClick = [this] { auto& t = undoProc(); t.undoManager.redo(); t.runBackgroundNow(); timerCallback(); repaint(); trackList.redraw(); };
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    addMouseListener (this, true);
    setWantsKeyboardFocus (true);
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

    // ESTIRADO: how the double is made longer or shorter.
    modeVoice.setTooltip (juce::String::fromUTF8 ("Estirado VOZ: consonantes más definidas y exactas. Recomendado para la mayoría de coros."));
    modeSoft.setTooltip (juce::String::fromUTF8 ("Estirado SUAVE: estira como el modo Complex Pro de Ableton, más suave en notas largas. "
                                                 "Las consonantes quedan un poquito menos definidas."));
    // LEO: no ESTIRADO choice any more, the smooth stretch is always used. (The buttons stay
    // hidden; the old parameter is kept only so older songs still load.)
    for (auto* b : { &modeVoice, &modeSoft })
        b->setColour (juce::TextButton::buttonOnColourId, cyan);
    auto setMode = [this] (float v)
    {
        if (auto* prm = proc.apvts.getParameter ("stretchMode"))
        {
            proc.undoManager.beginNewTransaction (juce::String::fromUTF8 ("Estirado"));
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (v);
            prm->endChangeGesture();
        }
        proc.runBackgroundNow();
        timerCallback();
    };
    modeVoice.onClick = [setMode] { setMode (0.0f); };
    modeSoft.onClick = [setMode] { setMode (1.0f); };

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &captureButton, &alignButton, &clearButton, &loadButton, &listen, &strength, &flex, &output })
        addAndMakeVisible (c);
    help.setContent (backgroundHelp(), cyan);
    addAndMakeVisible (help);

    // Playlist of every track with LACH Background (over the screen).
    tracksButton.setTooltip (juce::String::fromUTF8 ("Lista de todas las pistas que tienen LACH Background: captúralas y alinéalas todas de una."));
    tracksButton.setColour (juce::TextButton::buttonOnColourId, cyan);
    tracksButton.onClick = [this] { showTrackList (! trackList.isVisible()); };
    trackList.onClose = [this] { showTrackList (false); };
    addAndMakeVisible (tracksButton);
    addChildComponent (trackList);

    // Resizable by dragging the corner. The whole interface is scaled with a transform,
    // so the layout never changes and there is no extra CPU cost while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
    startTimerHz (30);
}

VoxSyncEditor::~VoxSyncEditor() { setLookAndFeel (nullptr); }

juce::String VoxSyncEditor::statusText() const
{
    const double sr = juce::jmax (1.0, proc.getSampleRateUsed());
    const auto secs = (double) proc.getCaptureLength() / sr;
    if (loadErrorTicks > 0) return loadError;
    if (proc.isGuideRole() && proc.isLocatingFile())
        return proc.getLocateHeardSeconds() > 0.5
                   ? juce::String::fromUTF8 ("BUSCANDO DÓNDE VA LA GUÍA... ") + juce::String ((int) proc.getLocateHeardSeconds()) + " s"
                   : juce::String::fromUTF8 ("GUÍA PUESTA AL INICIO · PLAY LA UBICA");
    if (proc.isGuideRole() && proc.isGuideFileLocated())
        return juce::String::fromUTF8 ("GUÍA UBICADA · LISTA PARA LOS DOBLES");
    if (proc.isGuideRole())
        return juce::String::fromUTF8 ("MODO GUÍA · ") + (proc.getGuideRecordedSeconds() > 0.0
                   ? timeString (proc.getGuideRecordedSeconds()) + (proc.isGuideSaved() ? " GUARDADOS" : " GRABADOS")
                   : juce::String ("GRABA AL DAR PLAY"));

    switch (proc.getStage())
    {
        case Stage::empty:     return juce::String::fromUTF8 ("PULSA CAPTURAR PARA EMPEZAR");
        case Stage::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY A LA SECCIÓN");
        case Stage::capturing: return proc.guideWasMissingDuringCapture()
                                      ? juce::String::fromUTF8 ("NO HAY GUÍA · PON UNA PISTA EN MODO GUÍA")
                                      : "GRABANDO " + timeString (secs) + juce::String::fromUTF8 (" · STOP AL TERMINAR");
        case Stage::locating:  return proc.getLocateHeardSeconds() > 0.5
                                      ? juce::String::fromUTF8 ("BUSCANDO DÓNDE VA LA VOZ... ") + juce::String ((int) proc.getLocateHeardSeconds()) + " s"
                                      : juce::String::fromUTF8 ("VOZ CARGADA · DALE PLAY");
        case Stage::waitingGuide: return juce::String::fromUTF8 ("FALTA LA GUÍA · CÁRGALA EN LA PISTA GUÍA");
        case Stage::analysing: return "ALINEANDO " + timeString (secs) + "...";
        case Stage::ready:     return "ALINEADA " + timeString (secs) + juce::String::fromUTF8 (" · DALE PLAY");
        case Stage::failed:    return proc.getFailReason() == 1
                                      ? juce::String::fromUTF8 ("NO SONÓ LA GUÍA · ¿HAY UNA PISTA EN MODO GUÍA?")
                                      : juce::String::fromUTF8 ("NO SE PUDO ALINEAR · CAPTURA OTRA VEZ");
    }
    return {};
}

void VoxSyncEditor::showTrackList (bool show)
{
    trackList.setVisible (show);
    tracksButton.setToggleState (show, juce::dontSendNotification);
    if (show) { trackList.redraw(); trackList.update(); }
}

void VoxSyncEditor::timerCallback()
{
    if (trackList.isVisible()) screenWasHidden = true;   // hidden under TODAS LAS PISTAS: nothing to draw
    else
    {
        if (screenWasHidden) { screenWasHidden = false; screen.redraw(); }
        screen.update();
    }
    {
        const int n = (int) VoxSyncProcessor::allCopies().size();
        const auto label = n > 1 ? juce::String::fromUTF8 ("PISTAS · ") + juce::String (n) : juce::String ("PISTAS");
        if (tracksButton.getButtonText() != label) tracksButton.setButtonText (label);
        if (trackList.isVisible() && ticks % 2 == 0) trackList.update();
    }
    dragTile.update();

    const auto st = proc.getStage();
    const bool recording = st == Stage::armed || st == Stage::capturing;
    captureButton.setButtonText (recording ? "DETENER" : "CAPTURAR");
    captureButton.setColour (juce::TextButton::buttonOnColourId, recording ? alert : cyan);
    captureButton.setToggleState (recording, juce::dontSendNotification);
    const bool guideRole = proc.isGuideRole();
    alignButton.setEnabled (! guideRole && (st == Stage::ready || st == Stage::failed));
    clearButton.setEnabled (! guideRole && st != Stage::empty);
    captureButton.setEnabled (true);   // on the GUIA: start the guide again from the next PLAY
    if (guideRole != tooltipGuideRole)
    {
        tooltipGuideRole = guideRole;
        captureButton.setTooltip (guideRole
            ? juce::String::fromUTF8 ("Empieza la guía de cero: borra la guía de esta pista y la graba otra vez al darle PLAY. "
                                      "(La guía se graba sola cada vez que suena y se guarda con la canción.)")
            : juce::String::fromUTF8 ("Prepara la grabación: al darle PLAY el plugin graba la guía y tu voz. Al darle STOP las alinea."));
    }
    loadButton.setEnabled (true);
    undoButton.setEnabled (undoProc().undoManager.canUndo());
    redoButton.setEnabled (undoProc().undoManager.canRedo());
    if (loadErrorTicks > 0) --loadErrorTicks;
    roleGuide.setColour (juce::TextButton::buttonOnColourId, guideRole ? cyan : textDim);
    roleDub.setColour (juce::TextButton::buttonOnColourId, guideRole ? textDim : cyan);
    for (auto* c : std::initializer_list<juce::Component*> { &strength, &flex, &listen, &dragTile })
    {
        c->setEnabled (! guideRole);
        c->setAlpha (guideRole ? 0.3f : 1.0f);
    }
    roleGuide.setToggleState (guideRole, juce::dontSendNotification);
    roleDub.setToggleState (! guideRole, juce::dontSendNotification);
    {
        const bool soft = proc.apvts.getRawParameterValue ("stretchMode")->load() > 0.5f;
        modeSoft.setToggleState (soft, juce::dontSendNotification);
        modeVoice.setToggleState (! soft, juce::dontSendNotification);
        for (auto* b : { &modeVoice, &modeSoft }) { b->setEnabled (! guideRole); b->setAlpha (guideRole ? 0.3f : 1.0f); }
    }
    if (guideRole != shownGuideRole) { shownGuideRole = guideRole; repaint(); }

    // Output meter (top-right).
    {
        const float l = proc.getOutputLevel (0), r = proc.getOutputLevel (1);
        const bool clipped = proc.takeOutputClip();
        const int hold = clipped ? 60 : juce::jmax (0, clipHold - 1);
        const bool holdChanged = (hold > 0) != (clipHold > 0);
        clipHold = hold;
        if (std::abs (l - meterL) > 0.003f || std::abs (r - meterR) > 0.003f || holdChanged || clipped)
        {
            meterL = l; meterR = r;
            repaintMeter();
        }
    }

    ++ticks;
    const float g = juce::jlimit (0.0f, 1.0f, levelOf (guideRole ? proc.getDubLevel()
                                                     : juce::jmax (proc.getGuideLevel(), VoxSyncProcessor::sharedGuideLevel())) * 1.3f);
    const float d = juce::jlimit (0.0f, 1.0f, levelOf (proc.getDubLevel()) * 1.3f);
    const auto status = statusText();
    if (std::abs (g - guideLed) > 0.02f || std::abs (d - dubLed) > 0.02f || status != shownStatus
        || st != shownStage || recording)
    {
        guideLed = g; dubLed = d; shownStatus = status; shownStage = st;
        repaint (juce::Rectangle<int> (24, 396, 330, 214).transformedBy (juce::AffineTransform::scale (uiScale()))
                     .expanded (2));
    }
}

juce::Colour VoxSyncEditor::meterColour (float db)
{
    if (db >= -1.0f) return alert;                       // red: about to clip
    if (db >= -6.0f) return juce::Colour (0xffffd23f);  // yellow: hot
    return juce::Colour (0xff39e07a);                   // green: fine
}

void VoxSyncEditor::drawOutputMeter (juce::Graphics& g)
{
    const auto box = meterArea.toFloat();
    g.setColour (glass.withAlpha (0.75f));
    g.fillPath (chamfered (box, 7.0f));
    g.setColour ((clipHold > 0 ? alert : line).withAlpha (0.9f));
    g.strokePath (chamfered (box, 7.0f), juce::PathStrokeType (1.0f));

    g.setColour (textDim);
    g.setFont (wide (8.5f, 0.3f));
    g.drawText ("NIVEL DE SALIDA", box.getX() + 12, box.getY() + 7, 110, 12, juce::Justification::centredLeft, false);
    const float peakDb = juce::Decibels::gainToDecibels (juce::jmax (meterL, meterR), -60.0f);
    g.setColour (meterColour (peakDb));
    g.setFont (mono (11.0f));
    g.drawText (peakDb <= -59.9f ? juce::String ("-inf") : (peakDb > 0.0f ? "+" : "") + juce::String (peakDb, 1),
                box.getRight() - 64, box.getY() + 6, 52, 14, juce::Justification::centredRight, false);

    // Two segmented bars, -48 dB to 0 dB.
    constexpr int segments = 24;
    const float barX = box.getX() + 26, barW = box.getWidth() - 26 - 50;
    const float segW = barW / (float) segments;
    for (int ch = 0; ch < 2; ++ch)
    {
        const float y = box.getY() + 26 + (float) ch * 13;
        g.setColour (textDim);
        g.setFont (mono (9.5f));
        g.drawText (ch == 0 ? "L" : "R", box.getX() + 10, y - 1.5f, 12, 11, juce::Justification::centred, false);
        const float db = juce::Decibels::gainToDecibels (ch == 0 ? meterL : meterR, -60.0f);
        for (int i = 0; i < segments; ++i)
        {
            const float segDb = -48.0f + 48.0f * (float) (i + 1) / (float) segments;
            const bool lit = db >= segDb - 48.0f / (float) segments;
            g.setColour (meterColour (segDb).withAlpha (lit ? 1.0f : 0.13f));
            g.fillRect (barX + (float) i * segW, y, segW - 1.5f, 9.0f);
        }
    }

    // Clip light: stays red for 2 seconds after the output goes over 0 dB (click to clear).
    const auto led = juce::Rectangle<float> (box.getRight() - 42, box.getY() + 25, 32, 22);
    g.setColour (clipHold > 0 ? alert : alert.withAlpha (0.12f));
    g.fillRoundedRectangle (led, 3.0f);
    if (clipHold > 0)
    {
        g.setColour (alert.withAlpha (0.35f));
        g.drawRoundedRectangle (led.expanded (2.0f), 4.0f, 2.0f);
    }
    g.setColour (clipHold > 0 ? juce::Colours::white : alert.withAlpha (0.6f));
    g.setFont (wide (8.5f, 0.15f));
    g.drawText ("CLIP", led, juce::Justification::centred, false);
}

void VoxSyncEditor::mouseDown (const juce::MouseEvent& event)
{
    // Every click on a knob, switch or button starts a new undo step.
    if (event.eventComponent != &undoButton && event.eventComponent != &redoButton)
        proc.undoManager.beginNewTransaction();

    const auto e = event.getEventRelativeTo (this);
    const auto p = e.position / uiScale();
    if (meterArea.toFloat().contains (p) && clipHold > 0) { clipHold = 0; repaintMeter(); }
}

void VoxSyncEditor::repaintMeter()
{
    repaint (meterArea.transformedBy (juce::AffineTransform::scale (uiScale())).expanded (3));
}

float VoxSyncEditor::uiScale() const
{
    return juce::jmax (0.1f, (float) getWidth() / (float) baseWidth);
}

void VoxSyncEditor::resized()
{
    const float s = uiScale();
    if (getWidth() > 0)
        proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    screen.setBounds (24, 96, 892, 288);

    // CAPTURA panel.
    roleDub.setBounds (560, 34, 80, 30);
    modeVoice.setBounds (522, 405, 54, 24);
    modeSoft.setBounds (580, 405, 62, 24);
    undoButton.setBounds (436, 22, 40, 28);
    redoButton.setBounds (480, 22, 40, 28);
    roleGuide.setBounds (642, 34, 80, 30);
    captureButton.setBounds (44, 504, 84, 34);
    alignButton.setBounds (132, 504, 68, 34);
    clearButton.setBounds (204, 504, 62, 34);
    loadButton.setBounds (270, 504, 64, 34);
    tracksButton.setBounds (238, 405, 100, 24);
    trackList.setBounds (24, 96, 892, 510);

    // ALINEACION panel.
    strength.setBounds (380, 434, 120, 126);
    flex.setBounds (516, 434, 120, 126);
    listen.setBounds (418, 568, 200, 24);

    // SALIDA panel.
    output.setBounds (676, 434, 96, 108);
    dragTile.setBounds (684, 548, 218, 46);

    // Help hotspot over "BACKGROUND" (drawn in paint), with a small "?" after it.
    // It stops just before DESHACER (x 436).
    help.setBounds (186, 18, juce::jmin (juce::roundToInt (lach::textWidth (wide (28.0f, 0.16f), "BACKGROUND")) + 20, 248), 36);
    help.setBadgeSize (14.0f);

    // Lay out at the original size, then scale everything together.
    const auto t = juce::AffineTransform::scale (s);
    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &captureButton, &alignButton, &clearButton, &loadButton, &listen,
             &strength, &flex, &output, &roleDub, &roleGuide, &undoButton, &redoButton, &help, &tracksButton, &trackList, &modeVoice, &modeSoft })
        c->setTransform (t);
}

bool VoxSyncEditor::keyPressed (const juce::KeyPress& k)
{
    if (k.getKeyCode() == 'Z' && k.getModifiers().isCommandDown())
    {
        if (k.getModifiers().isShiftDown()) redoButton.triggerClick(); else undoButton.triggerClick();
        return true;
    }
    return false;
}

void UndoButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = isEnabled();
    g.setColour (glass.withAlpha (down ? 0.95f : 0.7f));
    g.fillPath (chamfered (b, 6.0f));
    g.setColour ((on ? (highlighted ? cyan : line.brighter (0.4f)) : line).withAlpha (on ? 1.0f : 0.5f));
    g.strokePath (chamfered (b, 6.0f), juce::PathStrokeType (1.0f));

    // Curved arrow.
    const auto c = b.getCentre().translated (0.0f, 2.0f);
    const float r = 7.0f;
    juce::Path arc;
    const float a0 = redo ? -2.4f : 2.4f, a1 = redo ? 0.9f : -0.9f;
    arc.addCentredArc (c.x, c.y, r, r, 0.0f, a0, a1, true);
    const auto tip = arc.getCurrentPosition();
    const auto col = on ? cyan.interpolatedWith (ice, highlighted ? 0.5f : 0.2f) : textDim.withAlpha (0.4f);
    g.setColour (col);
    g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path head;
    const float dir = redo ? 1.0f : -1.0f;
    head.addTriangle (tip.x + dir * 4.5f, tip.y + 1.5f, tip.x - dir * 2.0f, tip.y - 3.5f, tip.x - dir * 1.0f, tip.y + 4.5f);
    g.fillPath (head);
}

bool VoxSyncEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (VoxSyncProcessor::isAudioFileName (f) && juce::File (f) != proc.getExportFile()) return true;
    return false;
}

void VoxSyncEditor::fileDragEnter (const juce::StringArray&, int, int) { dragHover = true; repaint(); }
void VoxSyncEditor::fileDragExit (const juce::StringArray&) { dragHover = false; repaint(); }

void VoxSyncEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    repaint();
    for (auto& f : files)
        if (VoxSyncProcessor::isAudioFileName (f) && juce::File (f) != proc.getExportFile())
        {
            loadFile (juce::File (f));
            return;
        }
}

void VoxSyncEditor::loadFile (const juce::File& f)
{
    const auto err = proc.loadAudioFile (f);
    loadError = err;
    loadErrorTicks = err.isEmpty() ? 0 : 120;   // show the problem for 4 seconds
    timerCallback();
    repaint();
}

void VoxSyncEditor::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover) return;
    g.addTransform (juce::AffineTransform::scale (uiScale()));
    const auto area = juce::Rectangle<float> (12.0f, 12.0f, (float) baseWidth - 24.0f, (float) baseHeight - 24.0f);
    g.setColour (juce::Colour (0xff020814).withAlpha (0.82f));
    g.fillRect (area);
    juce::Path border;
    border.addRoundedRectangle (area.reduced (6.0f), 14.0f);
    juce::Path dashed;
    const float dashes[] = { 14.0f, 9.0f };
    juce::PathStrokeType (2.0f).createDashedStroke (dashed, border, dashes, 2);
    g.setColour (cyan);
    g.fillPath (dashed);
    g.setFont (wide (26.0f, 0.3f));
    g.drawText (proc.isGuideRole() ? juce::String::fromUTF8 ("SUELTA LA GUÍA AQUÍ") : juce::String::fromUTF8 ("SUELTA LA VOZ AQUÍ"),
                area.withTrimmedBottom (40.0f), juce::Justification::centred, false);
    g.setColour (textDim);
    g.setFont (font (15.0f));
    g.drawText (juce::String::fromUTF8 ("Audio consolidado de esta pista (Cmd+J). Al darle PLAY el plugin encuentra solo dónde va."),
                area.withTrimmedTop (60.0f), juce::Justification::centred, false);
}

void VoxSyncEditor::paint (juce::Graphics& g)
{
    g.addTransform (juce::AffineTransform::scale (uiScale()));
    const auto b = juce::Rectangle<float> (0.0f, 0.0f, (float) baseWidth, (float) baseHeight);

    // Deep navy background with a soft blue glow and a fine grid.
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (blue.withAlpha (0.16f), b.getCentreX(), 230.0f,
                                             blue.withAlpha (0.0f), b.getCentreX() + 520.0f, 230.0f, true));
    g.fillRect (b);
    drawGrid (g, b, 20.0f, 0.025f);

    // Header: the LACH brand at the top-left, then the plugin's name.
    g.setOpacity (1.0f);   // images are drawn with the current colour's alpha
    if (brandLogo.isValid())
        g.drawImage (brandLogo, juce::Rectangle<float> (24, 15, 136, 48),
                     juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize);
    g.setColour (line);
    g.fillRect (174.0f, 20.0f, 1.0f, 44.0f);
    g.setColour (text);
    g.setFont (wide (28.0f, 0.16f));
    g.drawText ("BACKGROUND", juce::Rectangle<float> (190, 18, 360, 36), juce::Justification::centredLeft, false);
    g.setColour (cyan);
    g.setFont (wide (10.5f, 0.35f));
    g.drawText (juce::String::fromUTF8 ("ALINEADOR DE VOCES AUTOMÁTICO"), juce::Rectangle<float> (192, 54, 360, 16),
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

    drawOutputMeter (g);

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
