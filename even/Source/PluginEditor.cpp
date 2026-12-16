#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Console;
using Stage = LevelProcessor::Stage;

namespace
{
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
    const char* const productFirst = "";
    const char* const productSecond = "EVEN";
}

namespace { const juce::Colour essPink (0xffe9a0a0); } // the "s" sounds ESES is moving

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
    // (no tooltip here: it covered the wave while working)
}

juce::Rectangle<float> LevelScreen::wave() const
{
    return getLocalBounds().toFloat().reduced (14.0f, 0.0f).withTrimmedTop (30.0f).withTrimmedBottom (14.0f).withTrimmedRight (34.0f);
}

int LevelScreen::totalFrames() const
{
    const auto st = proc.getStage();
    if (st == Stage::capturing || st == Stage::armed) return (int) live.size();
    return (int) disp.peak.size();
}

void LevelScreen::clampView()
{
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
        viewStart = 0.0; viewLen = 1.0;
    }
    if (proc.getDisplay (disp, generation))
    {
        changed = true;
        if (selected >= (int) disp.segments.size()) selected = -1;
        clampView();
    }
    if (st == Stage::loading || st == Stage::analysing)
    {
        const int pct = juce::roundToInt (proc.getProgress() * 100.0);
        if (pct != shownPct) { shownPct = pct; changed = true; } // the percentage moves while it loads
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

void LevelScreen::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (screen.brighter (0.25f), b.getCentreX(), b.getCentreY(), screen, b.getX(), b.getY(), true));
    g.fillRoundedRectangle (b, 12.0f);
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
        g.setFont (mono (10.0f));
        g.setColour (textDim);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (w.getRight() + 4.0f, y - 7.0f, 30.0f, 14.0f),
                    juce::Justification::centredLeft, false);
    }

    // Legend.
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
        item (cream, "VOLUMEN", true);
    }

    const auto st = proc.getStage();
    const bool recording = st == Stage::capturing || st == Stage::armed;
    const int n = totalFrames();

    if (n == 0 || st == Stage::empty || st == Stage::loading)
    {
        g.setFont (wide (15.0f, 0.2f));
        g.setColour (cream.withAlpha (0.85f));
        const auto title = st == Stage::armed   ? juce::String::fromUTF8 ("LISTO · DALE PLAY A LA CANCIÓN")
                         : st == Stage::loading ? juce::String::fromUTF8 ("CARGANDO EL AUDIO... ") + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %"
                                                : juce::String::fromUTF8 ("ARRASTRA AQUÍ EL INSTRUMENTO   ·   O CAPTURA CON PLAY");
        g.drawText (title, w.withTrimmedBottom (40.0f), juce::Justification::centred, false);
        if (st == Stage::empty || st == Stage::failed)
        {
            g.setFont (font (13.0f));
            g.setColour (textDim);
            g.drawText (juce::String::fromUTF8 ("Rápido: consolida el clip (Cmd+J) y arrástralo aquí, o usa CARGAR AUDIO. Se analiza al instante."),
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

    // Modern wave: one smooth filled shape with a soft gradient and a bright edge; the
    // original sits behind it as a faint ghost with a thin line.
    const int cols = (int) w.getWidth();
    std::vector<float> hO ((size_t) juce::jmax (1, cols), 0.0f), hL ((size_t) juce::jmax (1, cols), 0.0f);
    for (int c = 0; c < cols; ++c)
    {
        const int f0 = (int) std::floor ((viewStart + viewLen * c / cols) * n);
        const int f1 = juce::jmax (f0 + 1, (int) std::floor ((viewStart + viewLen * (c + 1) / cols) * n));
        float po = 0.0f, pl = 0.0f;
        for (int f = juce::jmax (0, f0); f < juce::jmin (n, f1); ++f)
        {
            const float pk = LevelEngine::decodePeak (recording ? live[(size_t) f] : disp.peak[(size_t) f]);
            po = juce::jmax (po, pk);
            const float gain = lin.empty() ? 1.0f : lin[(size_t) juce::jmin (f, (int) lin.size() - 1)];
            pl = juce::jmax (pl, pk * gain);
        }
        hO[(size_t) c] = peakHeight (po) * half * 0.96f;
        hL[(size_t) c] = peakHeight (pl) * half * 0.96f;
    }
    auto smooth = [cols] (std::vector<float>& v)
    {
        if (cols < 3) return;
        std::vector<float> o (v);
        for (int c = 1; c + 1 < cols; ++c) o[(size_t) c] = 0.25f * v[(size_t) c - 1] + 0.5f * v[(size_t) c] + 0.25f * v[(size_t) c + 1];
        v.swap (o);
    };
    smooth (hO); smooth (hL);
    auto shape = [&] (const std::vector<float>& h, bool closed)
    {
        juce::Path p;
        for (int c = 0; c < cols; ++c)
        {
            const float x = w.getX() + (float) c + 0.5f;
            if (c == 0) p.startNewSubPath (x, mid - h[(size_t) c]); else p.lineTo (x, mid - h[(size_t) c]);
        }
        if (! closed) return p;
        for (int c = cols - 1; c >= 0; --c) p.lineTo (w.getX() + (float) c + 0.5f, mid + h[(size_t) c]);
        p.closeSubPath();
        return p;
    };
    auto mirror = [&] (const std::vector<float>& h)
    {
        juce::Path p;
        for (int c = 0; c < cols; ++c)
        {
            const float x = w.getX() + (float) c + 0.5f;
            if (c == 0) p.startNewSubPath (x, mid + h[(size_t) c]); else p.lineTo (x, mid + h[(size_t) c]);
        }
        return p;
    };
    if (cols > 1)
    {
        const auto col = recording ? rec : amber;
        if (! recording)
        {
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillPath (shape (hO, true));
        }
        const auto body = shape (hL, true);
        g.setGradientFill (juce::ColourGradient (col.brighter (0.35f).withAlpha (0.95f), 0, mid - half, col.withAlpha (0.55f), 0, mid, false));
        g.reduceClipRegion (juce::Rectangle<float> (w.getX(), w.getY(), w.getWidth(), mid - w.getY()).toNearestInt());
        g.fillPath (body);
        g.restoreState();
        g.saveState();
        g.reduceClipRegion (w.toNearestInt());
        g.setGradientFill (juce::ColourGradient (col.withAlpha (0.55f), 0, mid, col.brighter (0.35f).withAlpha (0.95f), 0, mid + half, false));
        g.reduceClipRegion (juce::Rectangle<float> (w.getX(), mid, w.getWidth(), w.getBottom() - mid).toNearestInt());
        g.fillPath (body);
        g.restoreState();
        g.saveState();
        g.reduceClipRegion (w.toNearestInt());
        // bright edge with a soft glow
        const auto top = shape (hL, false), bottom = mirror (hL);
        g.setColour (col.brighter (0.6f).withAlpha (0.25f));
        g.strokePath (top, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (bottom, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col.brighter (0.8f));
        g.strokePath (top, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.strokePath (bottom, juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (! recording)
        {
            // the original: a thin, soft line (only noticeable where the volume went down)
            g.setColour (juce::Colours::white.withAlpha (0.38f));
            g.strokePath (shape (hO, false), juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.strokePath (mirror (hO), juce::PathStrokeType (1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // The volume curve.
    if (! recording && ! disp.curveDb.empty())
    {
        juce::Path curve;
        for (int c = 0; c < cols; c += 1)
        {
            const int f = juce::jlimit (0, (int) disp.curveDb.size() - 1, (int) std::floor ((viewStart + viewLen * (c + 0.5) / cols) * n));
            const float y = mid - juce::jlimit (-curveRangeDb, curveRangeDb, disp.curveDb[(size_t) f]) / curveRangeDb * half;
            const float x = w.getX() + (float) c;
            if (c == 0) curve.startNewSubPath (x, y); else curve.lineTo (x, y);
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
        const auto sr = juce::Rectangle<float> (x0, w.getY() + 1.0f, juce::jmax (2.0f, x1 - x0), w.getHeight() - 2.0f);
        g.setColour (edgeCol.withAlpha (0.08f));
        g.fillRoundedRectangle (sr, 6.0f);
        g.setColour (edgeCol.withAlpha (0.7f));
        g.drawRoundedRectangle (sr, 6.0f, 1.0f);
        const auto dbText = juce::String (s.offsetDb > 0.05f ? "+" : "") + juce::String (s.offsetDb, 1) + " dB";
        const auto label = s.user ? juce::String ("PEDAZO ") + dbText : juce::String ("FRASE ") + dbText;
        g.setFont (mono (11.0f));
        const auto lr = juce::Rectangle<float> (juce::jlimit (w.getX(), w.getRight() - 170.0f, (x0 + x1) * 0.5f - 85.0f), w.getY() + 6.0f, 170.0f, 18.0f);
        g.setColour (juce::Colour (0xe0141312));
        g.fillRoundedRectangle (lr, 4.0f);
        g.setColour (edgeCol);
        g.drawText (label, lr, juce::Justification::centred, false);
    }

    // Drag sideways: the piece being picked.
    if (altPending && std::abs (altCurX - altStartX) > 1.0f)
    {
        const auto r = juce::Rectangle<float> (juce::jmin (altStartX, altCurX), w.getY() + 1.0f, std::abs (altCurX - altStartX), w.getHeight() - 2.0f);
        g.setColour (cream.withAlpha (0.10f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (cream.withAlpha (0.85f));
        const float dash[] = { 4.0f, 3.0f };
        g.drawDashedLine ({ r.getX(), r.getY(), r.getX(), r.getBottom() }, dash, 2, 1.2f);
        g.drawDashedLine ({ r.getRight(), r.getY(), r.getRight(), r.getBottom() }, dash, 2, 1.2f);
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
        const auto text = secs < 0.5 ? juce::String::fromUTF8 ("LISTO PARA EDITAR · DALE PLAY PARA QUE SUENE NIVELADO")
                                     : juce::String::fromUTF8 ("LISTO PARA EDITAR · UBICÁNDOLO EN LA CANCIÓN... ") + juce::String ((int) secs) + " s";
        g.setFont (wide (12.0f, 0.15f));
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 40.0f;
        const auto r = juce::Rectangle<float> (w.getCentreX() - tw * 0.5f, w.getY() + 8.0f, tw, 28.0f);
        g.setColour (juce::Colour (0xe8141312));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (amber);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        g.drawText (text, r, juce::Justification::centred, false);
    }

    // Bottom: time / zoom.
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

void LevelScreen::paintOverChildren (juce::Graphics& g)
{
    // The screen is an old amber CRT behind glass, set in a black bezel.
    const auto b = getLocalBounds().toFloat();
    drawCrtGlass (g, b);
    g.setColour (juce::Colour (0xff0a0b0a));
    g.drawRoundedRectangle (b.reduced (1.5f), 12.0f, 3.0f);
    // inner shadow: the tube sits deep inside the panel
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.6f), 0, b.getY(), juce::Colours::transparentBlack, 0, b.getY() + 22.0f, false));
    g.fillRoundedRectangle (b.reduced (3.0f).withHeight (22.0f), 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.drawRoundedRectangle (b.reduced (0.5f), 13.0f, 1.0f);
}

void LevelScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    if (totalFrames() == 0) return;
    if (std::abs (d.deltaX) > std::abs (d.deltaY) || e.mods.isShiftDown())
    {
        // sideways: trackpad swipe, or Shift + mouse wheel
        const float dx = std::abs (d.deltaX) > std::abs (d.deltaY) ? d.deltaX : d.deltaY;
        viewStart -= dx * viewLen * 0.5;
    }
    else
    {
        const auto w = wave();
        const double frac = viewStart + viewLen * (double) (e.position.x - w.getX()) / w.getWidth();
        const double factor = std::exp (d.deltaY * 1.2); // LEO: wheel forward = zoom out (his wheel feels reversed otherwise)
        const double newLen = viewLen * factor;
        viewStart = frac - (frac - viewStart) * (newLen / viewLen);
        viewLen = newLen;
    }
    clampView();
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
    draggingBreath = false;
    voicePending = false;
    panAnchor = -1.0;
    cmdPending = drawingHand = false;
    if (! proc.canEdit()) return; // also while a dropped file looks for its place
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
    // On a piece you already picked: drag up/down changes its volume,
    // drag sideways picks a new exact piece (decided by the first movement).
    grabPiece = -1;
    if (! e.mods.isAltDown() && ! e.mods.isShiftDown())
        if (const int v = voicePieceAtX (e.position.x); v >= 0)
        {
            selected = v;
            grabPiece = v;
            dragStartDb = disp.segments[(size_t) v].offsetDb;
            altStartX = altCurX = e.position.x;
            repaint();
            return;
        }
    if (e.mods.isShiftDown())
    {
        panAnchor = viewStart; // Shift + drag: move the view sideways
        return;
    }
    // Drag sideways to pick exactly the piece you want (like selecting in Ableton).
    // Alt + click (no drag) still cuts at that point.
    altPending = true;
    altIsCut = e.mods.isAltDown();
    altStartX = altCurX = e.position.x;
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
    if (grabPiece >= 0)
    {
        const int dx = std::abs (e.getDistanceFromDragStartX()), dy = std::abs (e.getDistanceFromDragStartY());
        if (dy > 3 && dy >= dx) { draggingBreath = true; grabPiece = -1; }
        else if (dx > 4) { altPending = true; altIsCut = false; grabPiece = -1; }
        else return;
    }
    if (altPending)
    {
        const auto w = wave();
        altCurX = juce::jlimit (w.getX(), w.getRight(), e.position.x);
        repaint();
        return;
    }
    if (voicePending)
    {
        const int dx = std::abs (e.getDistanceFromDragStartX()), dy = std::abs (e.getDistanceFromDragStartY());
        if (dy > 4 && dy > dx)
        {
            voicePending = false;
            panAnchor = -1.0;
            const int v = proc.voicePieceAt (pressFrame, true);
            if (v >= 0)
            {
                update();
                selected = v;
                draggingBreath = true;
                dragStartDb = disp.segments[(size_t) v].offsetDb + (float) e.getDistanceFromDragStartY() / 4.0f;
            }
        }
        else if (dx > 4) voicePending = false;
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
    if (panAnchor >= 0.0 && viewLen < 0.999)
    {
        viewStart = panAnchor - viewLen * e.getDistanceFromDragStartX() / wave().getWidth();
        clampView();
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
    if (altPending)
    {
        altPending = false;
        if (std::abs (altCurX - altStartX) > 4.0f)
        {
            const int v = proc.cutRange (frameAt (juce::jmin (altStartX, altCurX)), frameAt (juce::jmax (altStartX, altCurX)));
            update();
            selected = v;
        }
        else if (altIsCut && proc.cutVoice (frameAt (e.position.x)))
        {
            update();
            selected = voicePieceAtX (e.position.x);
        }
        else if (! altIsCut)
            selected = -1; // a plain click on the wave: nothing picked
        repaint();
    }
    grabPiece = -1;
    draggingBreath = false;
    voicePending = false;
    panAnchor = -1.0;
}

void LevelScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (proc.canEdit())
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

void LevelScreen::mouseMove (const juce::MouseEvent& e)
{
    const int s = proc.canEdit() ? voicePieceAtX (e.position.x) : -1;
    setMouseCursor (s >= 0 ? juce::MouseCursor::UpDownResizeCursor
                           : (proc.canEdit() ? juce::MouseCursor::IBeamCursor : juce::MouseCursor::NormalCursor));
    if (s != hovered) { hovered = s; repaint(); }
}

void LevelScreen::mouseExit (const juce::MouseEvent&)
{
    if (hovered != -1) { hovered = -1; repaint(); }
}

//==============================================================================
DragTile::DragTile (LevelProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Arrastra esto a una pista de audio de Ableton y suéltalo en el compás 1: "
                                        "es tu instrumento ya nivelado en un WAV (calidad completa, 32 bits). Clic: la muestra en Finder."));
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
    g.drawText (ready ? "ARRASTRA" : "NIVELADO", r.removeFromTop (r.getHeight() * 0.55f), juce::Justification::bottomLeft, false);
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
LevelPanel::LevelPanel (LevelProcessor& p)
    : proc (p), screen (p), dragTile (p), meter (p),
      amount (p.apvts, "amount", juce::String::fromUTF8 ("CUÁNTO"),
              juce::String::fromUTF8 ("Qué tan parejo queda. 100 %: todo al mismo volumen. 60-80 %: más parejo pero conserva algo de tu dinámica. 0 %: sin cambios."),
              knobGreen),
      level (p.apvts, "level", "NIVEL",
             juce::String::fromUTF8 ("A qué volumen queda el instrumento. 0 dB: el volumen típico de tu toma. Súbelo o bájalo para que siente en la mezcla."),
             knobGreen),
      speed (p.apvts, "speed", "VELOCIDAD",
             juce::String::fromUTF8 ("Qué tan rápido mueve el volumen. LENTO: por frase, más suave. AUTO: cada nota queda pareja y conserva su caída natural. RÁPIDO: nota por nota, lo más parejo posible."),
             knobBlue),
      trans (p.apvts, "trans", "TRANSIENTES",
             juce::String::fromUTF8 ("El golpe del inicio de cada nota (la púa, el martillo del piano, el ataque de la trompeta). "
                                     "Derecha: más golpe, más presente. Izquierda: más suave, más redondo. 0 %: no lo toca. Solo cambia el volumen, en vivo."),
             knobGreen)
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    captureButton.setClickingTogglesState (false);
    captureButton.setTooltip (juce::String::fromUTF8 ("Prepara la grabación: dale PLAY a la canción y STOP al final. Mientras graba, el instrumento suena igual."));
    captureButton.onClick = [this]
    {
        const auto st = proc.getStage();
        if (st == Stage::armed || st == Stage::capturing) proc.stopCapture();
        else proc.startCapture();
        timerCallback();
    };
    loadButton.setTooltip (juce::String::fromUTF8 ("Elige el archivo del instrumento (consolídalo antes con Cmd+J). Se analiza al instante; luego dale PLAY y el plugin encuentra solo dónde va. También puedes arrastrar el archivo a la pantalla."));
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige el audio"),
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
    undoButton.setTooltip (juce::String::fromUTF8 ("Deshace el último cambio (perillas). Cmd+Z"));
    redoButton.setTooltip (juce::String::fromUTF8 ("Vuelve a hacer lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undo(); timerCallback(); };
    redoButton.onClick = [this] { proc.redo(); timerCallback(); };
    setWantsKeyboardFocus (true);
    listen.setTooltip (juce::String::fromUTF8 ("Apágalo para escuchar tu instrumento original y comparar."));
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "listen", listen);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &meter, &captureButton, &loadButton, &clearButton, &listen, &amount, &level, &speed, &trans, &undoButton, &redoButton })
        addAndMakeVisible (c);
    help.setContent (evenHelp(), amber);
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
        case Stage::empty:     return juce::String::fromUTF8 ("CAPTURA O ARRASTRA EL INSTRUMENTO");
        case Stage::loading:   return juce::String::fromUTF8 ("CARGANDO EL AUDIO... ") + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %";
        case Stage::locating:  return juce::String::fromUTF8 ("LISTO PARA EDITAR · DALE PLAY");
        case Stage::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY");
        case Stage::capturing: return "GRABANDO " + timeString (secs) + " · STOP AL FINAL";
        case Stage::analysing: return "ANALIZANDO " + timeString (secs) + "... " + juce::String (juce::roundToInt (proc.getProgress() * 100.0)) + " %";
        case Stage::ready:     return "NIVELADA " + timeString (secs) + " · DALE PLAY";
        case Stage::failed:    return proc.getLoadError() == 1 ? juce::String::fromUTF8 ("NO PUDE LEER ESE ARCHIVO")
                                                               : juce::String::fromUTF8 ("NO SE ESCUCHÓ NADA · INTENTA DE NUEVO");
    }
    return {};
}

void LevelPanel::timerCallback()
{
    screen.update();
    dragTile.update();
    if (meter.update()) meter.repaint();
    const auto st = proc.getStage();
    const bool recording = st == Stage::armed || st == Stage::capturing;
    captureButton.setButtonText (recording ? "DETENER" : "CAPTURAR");
    captureButton.setColour (juce::TextButton::buttonOnColourId, recording ? rec : knobRed);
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
        repaint (24, 394, 236, 184);
    }
    if (! juce::approximatelyEqual (in, shownIn)) { shownIn = in; repaint (24, 394, 236, 184); }
    if (! juce::approximatelyEqual (gain, shownGain)) { shownGain = gain; repaint (848, 394, 208, 110); }
}

void LevelPanel::resized()
{
    screen.setBounds (24, 78, 1032, 300);
    meter.setBounds (766, 20, 290, 44);
    undoButton.setBounds (548, 28, 98, 28);
    redoButton.setBounds (652, 28, 98, 28);
    captureButton.setBounds (42, 430, 200, 46);
    loadButton.setBounds (42, 484, 118, 30);
    clearButton.setBounds (166, 484, 76, 30);
    // Four knobs in a row: how much, where, how fast, and the attacks.
    LabelledKnob* knobs[] = { &amount, &level, &speed, &trans };
    for (int i = 0; i < 4; ++i) knobs[i]->setBounds (300 + i * 132, 424, 116, 120);
    listen.setBounds (300, 548, 220, 24);
    dragTile.setBounds (864, 514, 176, 50);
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
    // Hammertone enamel.
    g.drawImageAt (enamel (getWidth(), getHeight()), 0, 0);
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
        g.setColour (juce::Colours::white);
        g.drawText (second, juce::Rectangle<float> (x + w1, 18.0f, w2 + 8.0f, 40.0f), juce::Justification::centredLeft, false);
        g.setFont (font (12.0f));
        g.setColour (textDim);
        g.drawText ("nivelador natural de instrumentos", juce::Rectangle<float> (x + w1 + w2 + 18.0f, 22.0f, 240.0f, 34.0f), juce::Justification::centredLeft, false);
    }

    // Panels.
    {
        juce::Path sp;
        sp.addRoundedRectangle (screen.getBounds().toFloat(), 12.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 16, { 0, 7 }).drawForPath (g, sp);
    }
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

void LevelPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files)
        if (LevelProcessor::isAudioFile (f)) { proc.loadFile (juce::File (f)); break; }
    timerCallback();
    repaint();
}

void LevelPanel::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover) return;
    const auto r = screen.getBounds().toFloat().reduced (6.0f);
    g.setColour (juce::Colour (0xd0141312));
    g.fillRoundedRectangle (r, 8.0f);
    juce::Path outline, dashed;
    outline.addRoundedRectangle (r.reduced (8.0f), 8.0f);
    const float dashes[] = { 8.0f, 6.0f };
    juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
    g.setColour (amber);
    g.fillPath (dashed);
    g.setFont (wide (18.0f, 0.2f));
    g.drawText (juce::String::fromUTF8 ("SUELTA EL AUDIO AQUÍ"), r, juce::Justification::centred, false);
}

//==============================================================================
LevelEditor::LevelEditor (LevelProcessor& p)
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

LevelEditor::~LevelEditor() { setLookAndFeel (nullptr); }

void LevelEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
