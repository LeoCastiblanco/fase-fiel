#include "PluginEditor.h"
#include "BinaryData.h"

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

    const juce::String fromUtf8 (const char* s) { return juce::String::fromUTF8 (s); }

    juce::Colour phaseColour (float v)
    {
        // -1 red, 0 amber, +1 green.
        v = juce::jlimit (-1.0f, 1.0f, v);
        if (v < 0.0f) return Sun::bad.interpolatedWith (Sun::amber, v + 1.0f);
        return Sun::amber.interpolatedWith (Sun::good, v);
    }

    constexpr float matchTolerance = 0.15f;
}

//==============================================================================
void Segmented::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 7.0f);
    g.setColour (juce::Colour (0xff1d0a03));
    g.fillRoundedRectangle (r, 7.0f);
    const float w = r.getWidth() / (float) juce::jmax (1, items.size());
    for (int i = 0; i < items.size(); ++i)
    {
        auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight());
        const bool on = i == selected;
        if (on)
        {
            juce::Path p;
            p.addRoundedRectangle (cell.getX(), cell.getY(), cell.getWidth(), cell.getHeight(), 7.0f, 7.0f,
                                   i == 0, i == items.size() - 1, i == 0, i == items.size() - 1);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffd27a), cell.getX(), cell.getY(),
                                                     juce::Colour (0xffe38a26), cell.getX(), cell.getBottom(), false));
            g.fillPath (p);
        }
        g.setFont (Sun::wide (juce::jmin (14.0f, r.getHeight() * 0.45f), 0.22f));
        g.setColour (on ? juce::Colour (0xff2a0d03) : juce::Colour (0xffa98457));
        g.drawText (items[i], cell, juce::Justification::centred);
        if (i > 0)
        {
            g.setColour (Sun::cream.withAlpha (0.35f));
            g.drawVerticalLine ((int) cell.getX(), cell.getY() + 4.0f, cell.getBottom() - 4.0f);
        }
    }
    g.setColour (Sun::cream);
    g.drawRoundedRectangle (r, 7.0f, 1.6f);
}

void Segmented::mouseDown (const juce::MouseEvent& e)
{
    const int i = juce::jlimit (0, items.size() - 1, (int) ((float) e.x / (float) getWidth() * (float) items.size()));
    setSelected (i);
    if (onChange) onChange (i);
}

//==============================================================================
void AlignButton::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (8.0f);
    const float rad = 16.0f;
    if (down) r = r.translated (0.0f, 2.0f);

    // Glow.
    for (int i = 4; i >= 1; --i)
    {
        g.setColour (Sun::amber.withAlpha ((hover ? 0.10f : 0.06f) * (float) (5 - i)));
        g.fillRoundedRectangle (r.expanded ((float) i * 2.5f), rad + (float) i * 2.5f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0.0f, 5.0f), rad);
    g.setColour (juce::Colour (0xff2a0d03));
    g.fillRoundedRectangle (r.expanded (4.0f), rad + 4.0f);
    g.setColour (Sun::cream);
    g.drawRoundedRectangle (r.expanded (4.0f), rad + 4.0f, 2.0f);

    juce::ColourGradient body (juce::Colour (0xfffff1c4), r.getCentreX(), r.getY() + r.getHeight() * 0.3f,
                               juce::Colour (0xffa8360f), r.getRight() + r.getWidth() * 0.05f, r.getY() + r.getHeight() * 0.3f, true);
    body.addColour (0.25, juce::Colour (0xffffc552));
    body.addColour (0.6, juce::Colour (0xffef8a2a));
    g.setGradientFill (body);
    g.fillRoundedRectangle (r, rad);
    if (down)
    {
        g.setColour (juce::Colours::black.withAlpha (0.15f));
        g.fillRoundedRectangle (r, rad);
    }

    if (busy)
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path clip;
        clip.addRoundedRectangle (r, rad);
        g.reduceClipRegion (clip);
        g.setColour (juce::Colour (0x553a1606));
        g.fillRect (r.withTrimmedLeft (r.getWidth() * (float) juce::jlimit (0.0, 1.0, progress)));
    }

    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawRoundedRectangle (r.reduced (1.5f), rad - 1.5f, 1.2f);

    const auto text = busy ? fromUtf8 ("ALINEANDO") : juce::String ("ALINEAR");
    g.setFont (Sun::wide (busy ? 30.0f : 42.0f, busy ? 0.35f : 0.45f));
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawText (text, r.translated (0.0f, 1.5f), juce::Justification::centred);
    g.setColour (juce::Colour (0xff2a0d03));
    g.drawText (text, r, juce::Justification::centred);
}

void AlignButton::mouseUp (const juce::MouseEvent& e)
{
    down = false;
    repaint();
    if (getLocalBounds().contains (e.getPosition()) && onClick) onClick();
}

//==============================================================================
TrackList::TrackList (DrumsProcessor& p) : owner (p), group (DrumGroup::get())
{
    addChildComponent (rename);
    rename.setFont (Sun::font (14.0f, true));
    rename.setJustification (juce::Justification::centredLeft);
    rename.onReturnKey = [this]
    {
        if (renaming != nullptr) renaming->setCustomName (rename.getText());
        renaming = nullptr;
        rename.setVisible (false);
    };
    rename.onEscapeKey = [this] { renaming = nullptr; rename.setVisible (false); };
    rename.onFocusLost = rename.onReturnKey;
    setTooltip (fromUtf8 ("Arrastra una flechita para mover ese golpe a mano (todas las pistas lo siguen; Cmd = sin pegar a la grilla). Doble clic en la flechita: vuelve a automático.\n"
                          "Clic en GUÍA/SIGUE para cambiar el modo de esa pista. Doble clic en el nombre para renombrarla.\n"
                          "Rueda del mouse sobre la onda (o Cmd + rueda): zoom donde está el cursor. Shift + rueda: moverte a los lados. Rueda sobre los nombres (o Alt + rueda): subir/bajar las pistas.\n"
                          "Arrastra la onda para moverte. Doble clic en un espacio vacío de la onda: zoom; otro doble clic: vuelve a ver 2 compases siguiendo la canción. Al darle PLAY vuelve a seguir la canción."));
}

juce::Rectangle<float> TrackList::leftScreen() const
{
    return { 8.0f, 8.0f, 650.0f, (float) getHeight() - 16.0f };
}

juce::Rectangle<float> TrackList::rightScreen() const
{
    const float x = 8.0f + 650.0f + 16.0f + gap * 0.5f;
    return { x, 8.0f, (float) getWidth() - 8.0f - x, (float) getHeight() - 16.0f };
}

void TrackList::resized()
{
    wood = Sun::makeWood (getWidth(), getHeight(), juce::Colour (0xff5a2e14), 21u);
}

double TrackList::viewLength() const
{
    const auto g = map != nullptr ? map->grid : group.currentGrid();
    if (group.tempoKnown() || map != nullptr)
        return barsShown * 4.0 * g.samplesPerQuarter();
    return barsShown * 2.0 * juce::jmax (1.0, owner.getRate() > 0.0 ? owner.getRate() : 44100.0);
}

void TrackList::computeWave (Row& row, int width, double start, double length)
{
    row.origMin.assign ((size_t) width, 0.0f); row.origMax.assign ((size_t) width, 0.0f);
    row.outMin.assign ((size_t) width, 0.0f);  row.outMax.assign ((size_t) width, 0.0f);
    if (row.track == nullptr || width <= 0) return;
    const auto& cap = row.track->getCapture();
    const DrumEngine::Reader read = [&cap] (juce::int64 i) { return cap.getMono (i); };
    const bool useMap = row.hasMap && map != nullptr && map->isValid();
    static const std::vector<float> noShapes;

    const double perPx = length / width;
    const int stride = juce::jmax (1, (int) (perPx / 64.0));
    for (int px = 0; px < width; ++px)
    {
        const auto a = (juce::int64) std::floor (start + perPx * px);
        const auto b = juce::jmax (a + 1, (juce::int64) std::floor (start + perPx * (px + 1)));
        float omin = 0.0f, omax = 0.0f, nmin = 0.0f, nmax = 0.0f;
        size_t seg = useMap ? map->segmentAt (a) : 0;
        for (auto t = a; t < b; t += stride)
        {
            const float o = read (t);
            omin = juce::jmin (omin, o); omax = juce::jmax (omax, o);
            float v = o;
            if (useMap && t >= map->regionStart && t < map->regionEnd)
            {
                while (seg + 1 < map->segments.size() && t >= map->segments[seg + 1].start) ++seg;
                v = DrumEngine::renderSample (*map, noShapes, seg, t, read);
            }
            nmin = juce::jmin (nmin, v); nmax = juce::jmax (nmax, v);
        }
        row.origMin[(size_t) px] = omin; row.origMax[(size_t) px] = omax;
        row.outMin[(size_t) px] = nmin;  row.outMax[(size_t) px] = nmax;
    }
}

void TrackList::update()
{
    map = group.getMap();
    auto members = group.getMembers();
    auto* ref = group.referenceTrack();
    playPos = ref != nullptr ? ref->getPlayPosition() : owner.getPlayPosition();
    const bool wasPlaying = playingNow;
    playingNow = ref != nullptr ? ref->isPlaying() : owner.isPlaying();
    if (playingNow && ! wasPlaying) follow = true;   // PLAY: the view follows the song again

    const double len = viewLength();
    if (follow)
    {
        const double target = (double) playPos - 0.25 * len;
        viewStart = playingNow ? target : (std::abs (viewStart - target) > len ? target : viewStart);
    }

    rows.resize (members.size());
    const auto ls = leftScreen();
    const int waveW = juce::jmax (1, (int) (ls.getWidth() - 128.0f));
    const float listTop = ls.getY() + headerH;
    const float visibleH = ls.getBottom() - listTop;
    const float maxScroll = juce::jmax (0.0f, (float) members.size() * rowH - visibleH);
    scroll = juce::jlimit (0.0f, maxScroll, scroll);

    for (size_t i = 0; i < members.size(); ++i)
    {
        auto& row = rows[i];
        row.track = members[i];
        row.name = members[i]->getTrackName();
        row.guide = members[i]->isGuide();
        row.isRef = members[i] == ref;
        row.hasMap = members[i]->hasMap();

        const float y = listTop + (float) i * rowH - scroll;
        if (y + rowH >= listTop && y <= ls.getBottom())
            computeWave (row, waveW, viewStart, len);

        // Live phase against the reference track.
        if (ref != nullptr)
        {
            auto reading = row.isRef ? DrumGroup::PhaseReading { true, 1.0f, 1.0f }
                                     : group.measurePhase (*members[i], *ref);
            if (reading.valid)
            {
                auto& s = smoothed[members[i]];
                if (! row.phaseValid) s = { reading.out, reading.orig };
                s.first = 0.75f * s.first + 0.25f * reading.out;
                s.second = 0.75f * s.second + 0.25f * reading.orig;
                row.phaseOut = s.first;
                row.phaseOrig = s.second;
                row.phaseValid = true;
            }
        }
    }
    repaint();
}

void TrackList::paint (juce::Graphics& g)
{
    const auto ls = leftScreen(), rs = rightScreen();
    Sun::drawScreen (g, ls, wood);
    Sun::drawScreen (g, rs, wood);
    drawLeft (g, ls);
    drawRight (g, rs);
}

// Aligned audio: green, so it is obvious what the plugin changed.
static const juce::Colour alignedColour (0xff9be36a);

void TrackList::drawLeft (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Graphics::ScopedSaveState save (g);
    juce::Path clip;
    clip.addRoundedRectangle (area, 10.0f);
    g.reduceClipRegion (clip);

    const double len = viewLength();
    const float waveX = area.getX() + 118.0f, waveR = area.getRight() - 10.0f;
    const float waveW = waveR - waveX;
    auto xOf = [&] (double s) { return waveX + (float) ((s - viewStart) / len) * waveW; };
    const float listTop = area.getY() + headerH;

    // Grid.
    const bool haveGrid = map != nullptr || group.tempoKnown();
    if (haveGrid)
    {
        auto gr = map != nullptr ? map->grid : group.currentGrid();
        gr.division = group.getDivision();
        gr.feel = group.getFeel();
        const bool mapMatches = map != nullptr && map->grid.feel == gr.feel && map->grid.division == gr.division;
        const double W = gr.windowQuarters();
        const double p0 = gr.ppqAt (viewStart), p1 = gr.ppqAt (viewStart + len);
        const float beatPx = xOf (gr.sampleAtPpq (p0 + 1.0)) - xOf (gr.sampleAtPpq (p0));
        auto rulerLabel = [&] (float x, const juce::String& text, bool big)
        {
            g.setFont (Sun::mono (big ? 13.0f : 10.5f));
            const float w = g.getCurrentFont().getStringWidthFloat (text) + 8.0f;
            const juce::Rectangle<float> box (x + 2.0f, area.getBottom() - (big ? 19.0f : 16.0f), w, big ? 16.0f : 13.0f);
            g.setColour (juce::Colour (0xd0120804));
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour (big ? juce::Colour (0xffffd9a0) : juce::Colour (0xffb98a5a));
            g.drawText (text, box, juce::Justification::centred);
            return box.getRight();
        };
        for (double w0 = std::floor (p0 / W) * W; w0 <= p1; w0 += W)
        {
            // Straight or triplets in this beat (AUTO: what ALINEAR decided).
            bool triplet = gr.feel == 1;
            if (gr.feel == 2 && mapMatches)
                triplet = map->isTripletWindow ((juce::int64) std::llround (w0 / W));
            const double stepQ = gr.stepQuarters (triplet);
            const int steps = juce::roundToInt (W / stepQ);
            for (int k = 0; k < steps; ++k)
            {
                const double q = w0 + k * stepQ;
                const float x = xOf (gr.sampleAtPpq (q));
                if (x < waveX || x > waveR) continue;
                const bool bar = std::abs (std::fmod (q + 1.0e-6, 4.0)) < 1.0e-3;
                const bool beat = std::abs (q - std::round (q)) < 1.0e-6;
                const auto sub = triplet ? juce::Colour (0xff3a1c0c) : juce::Colour (0xff27110a);
                g.setColour (bar ? juce::Colour (0xff7a3a14) : beat ? juce::Colour (0xff4a210c) : sub);
                g.drawVerticalLine ((int) x, listTop - 4.0f, area.getBottom());
                // Ruler: every bar numbered; zoomed in, every beat too (bar.beat).
                const int barNo = (int) std::floor (q / 4.0 + 1.0e-6) + 1;
                if (bar)
                {
                    rulerLabel (x, juce::String (barNo), true);
                }
                else if (beat && beatPx > 44.0f)
                    rulerLabel (x, juce::String (barNo) + "." + juce::String ((int) std::floor (std::fmod (q + 1.0e-6, 4.0)) + 1), false);
            }
            if (triplet)
            {
                // A little "3" over the beats played as triplets.
                const float x = xOf (gr.sampleAtPpq (w0 + W * 0.5));
                if (x > waveX + 6.0f && x < waveR - 6.0f)
                {
                    g.setColour (Sun::amber.withAlpha (0.8f));
                    g.setFont (Sun::mono (10.0f));
                    g.drawText ("3", juce::Rectangle<float> (x - 8.0f, area.getY() + 22.0f, 16.0f, 11.0f), juce::Justification::centred);
                }
            }
        }
    }

    // Which bar you are looking at (always shown at the left edge) and where Ableton is.
    if (haveGrid)
    {
        auto gr = map != nullptr ? map->grid : group.currentGrid();
        const double pv = gr.ppqAt (viewStart);
        const double firstBar = std::ceil (pv / 4.0 - 1.0e-6) * 4.0;
        const float xb = xOf (gr.sampleAtPpq (firstBar));
        if (xb - waveX > 46.0f)
        {
            const auto text = juce::String ((int) std::floor (pv / 4.0 + 1.0e-6) + 1);
            g.setFont (Sun::mono (13.0f));
            const float w = g.getCurrentFont().getStringWidthFloat (text) + 8.0f;
            const juce::Rectangle<float> box (waveX + 2.0f, area.getBottom() - 19.0f, w, 16.0f);
            g.setColour (juce::Colour (0xd0120804));
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour (juce::Colour (0xffffd9a0).withAlpha (0.75f));
            g.drawText (text, box, juce::Justification::centred);
        }
        const double pp = gr.ppqAt ((double) playPos);
        const int bar = (int) std::floor (pp / 4.0 + 1.0e-6) + 1;
        const int beat = (int) std::floor (std::fmod (std::fmod (pp, 4.0) + 4.0, 4.0) + 1.0e-6) + 1;
        const auto text = fromUtf8 ("COMPÁS ") + juce::String (bar) + fromUtf8 (" · ") + juce::String (beat);
        const juce::Rectangle<float> box (area.getRight() - 150.0f, area.getY() + 3.0f, 140.0f, 17.0f);
        g.setColour (juce::Colour (0xff120804));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (juce::Colour (0xff8a5a2a));
        g.drawRoundedRectangle (box, 4.0f, 1.0f);
        g.setFont (Sun::mono (12.5f));
        g.setColour (playingNow ? juce::Colour (0xffffd9a0) : juce::Colour (0xffb98a5a));
        g.drawText (text, box, juce::Justification::centred);
    }

    // Header: legend.
    g.setFont (Sun::wide (11.0f, 0.18f));
    auto legend = juce::Rectangle<float> (area.getX() + 12.0f, area.getY() + 4.0f, 400.0f, 14.0f);
    auto dot = [&] (juce::Colour c, const juce::String& text, float w)
    {
        g.setColour (c);
        g.fillEllipse (legend.getX(), legend.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setColour (juce::Colour (0xffffcf86));
        g.drawText (text, legend.withTrimmedLeft (13.0f), juce::Justification::centredLeft);
        legend.removeFromLeft (w);
    };
    if (map != nullptr)
    {
        dot (Sun::amberDim, "ORIGINAL", 96.0f);
        dot (alignedColour, "ALINEADO", 98.0f);
        dot (juce::Colour (0xfffff1d0), "MISMO CORTE EN TODAS", 200.0f);
    }
    else
    {
        dot (Sun::amberHot, fromUtf8 ("GRABADO, SIN ALINEAR"), 200.0f);
    }

    // Rows.
    {
        juce::Graphics::ScopedSaveState s2 (g);
        g.reduceClipRegion (area.withTop (listTop).toNearestInt());
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            const float y = listTop + (float) i * rowH - scroll;
            if (y + rowH < listTop || y > area.getBottom()) continue;
            const float cy = y + rowH * 0.5f;

            if (i % 2 == 1)
            {
                g.setColour (juce::Colours::white.withAlpha (0.018f));
                g.fillRect (area.getX(), y, area.getWidth(), rowH);
            }
            g.setColour (juce::Colour (0xff3a1a0a));
            g.drawHorizontalLine ((int) (y + rowH), area.getX(), area.getRight());

            // Name + role pill.
            g.setColour (juce::Colour (0xffffcf86));
            g.setFont (Sun::wide (12.5f, 0.12f));
            g.drawText (row.name.toUpperCase(), juce::Rectangle<float> (area.getX() + 12.0f, y + 7.0f, 104.0f, 16.0f),
                        juce::Justification::centredLeft, true);
            auto pill = juce::Rectangle<float> (area.getX() + 12.0f, y + 27.0f, 62.0f, 16.0f);
            if (row.guide)
            {
                g.setColour (Sun::amber);
                g.fillRoundedRectangle (pill, 8.0f);
                g.setColour (juce::Colour (0xff2a0d03));
            }
            else
            {
                g.setColour (Sun::cream.withAlpha (0.6f));
                g.drawRoundedRectangle (pill.reduced (0.5f), 8.0f, 1.0f);
                g.setColour (Sun::labelDim);
            }
            g.setFont (Sun::wide (10.0f, 0.2f));
            g.drawText (row.guide ? fromUtf8 ("GUÍA") : juce::String ("SIGUE"), pill, juce::Justification::centred);

            // Waveform.
            if (! row.outMax.empty())
            {
                const float amp = rowH * 0.42f;
                const int n = (int) row.outMax.size();
                auto shape = [&] (const std::vector<float>& mx, const std::vector<float>& mn)
                {
                    juce::Path p;
                    p.startNewSubPath (waveX, cy);
                    for (int px = 0; px < n; ++px)
                        p.lineTo (waveX + (float) px * waveW / (float) n, cy - juce::jmin (1.0f, mx[(size_t) px]) * amp);
                    for (int px = n - 1; px >= 0; --px)
                        p.lineTo (waveX + (float) px * waveW / (float) n, cy - juce::jmax (-1.0f, mn[(size_t) px]) * amp);
                    p.closeSubPath();
                    return p;
                };
                g.setColour (juce::Colour (0xff5a2a10));
                g.drawHorizontalLine ((int) cy, waveX, waveR);
                if (map != nullptr && row.hasMap)
                {
                    g.setColour (Sun::amberDim.withAlpha (0.55f));
                    g.fillPath (shape (row.origMax, row.origMin));
                }
                auto out = shape (row.outMax, row.outMin);
                auto paintWave = [&] (juce::Colour glow, juce::Colour body)
                {
                    g.setColour (glow.withAlpha (0.22f));
                    g.strokePath (out, juce::PathStrokeType (3.0f));
                    g.setColour (body.withAlpha (0.88f));
                    g.fillPath (out);
                };
                if (map != nullptr && row.hasMap)
                {
                    // What ALINEAR touched is green; anything outside the recorded part stays as it was.
                    const float r0 = juce::jlimit (waveX, waveR, xOf ((double) map->regionStart));
                    const float r1 = juce::jlimit (waveX, waveR, xOf ((double) map->regionEnd));
                    {
                        juce::Graphics::ScopedSaveState s3 (g);
                        g.reduceClipRegion (juce::Rectangle<float> (r0, y, r1 - r0, rowH).getSmallestIntegerContainer());
                        paintWave (alignedColour, alignedColour);
                    }
                    for (auto side : { juce::Rectangle<float> (waveX, y, r0 - waveX, rowH), juce::Rectangle<float> (r1, y, waveR - r1, rowH) })
                        if (side.getWidth() > 0.5f)
                        {
                            juce::Graphics::ScopedSaveState s3 (g);
                            g.reduceClipRegion (side.getSmallestIntegerContainer());
                            paintWave (Sun::amber, Sun::amberHot);
                        }
                }
                else
                {
                    paintWave (Sun::amber, Sun::amberHot);
                }
            }
        }
    }

    // The cuts: the same for every track (dashed), and an arrow where each hit lands.
    // Drag an arrow to place that hit by hand; double-click it to go back to automatic.
    if (map != nullptr)
    {
        for (auto& h : map->hits)
        {
            if (! h.moved) continue;
            const float x = xOf ((double) (h.cut + h.shift));
            if (x < waveX - 1.0f || x > waveR + 1.0f) continue;
            juce::Path line;
            line.startNewSubPath (x, listTop);
            line.lineTo (x, area.getBottom());
            juce::Path dashed;
            const float dashes[] = { 4.0f, 3.0f };
            juce::PathStrokeType (1.2f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (juce::Colour (0x88fff1d0));
            g.fillPath (dashed);
        }
        for (size_t k = 0; k < map->hits.size(); ++k)
        {
            const auto& h = map->hits[k];
            if (! h.first) continue;
            const bool dragging = (int) k == draggingArrow;
            const double landed = dragging ? (double) dragTarget : (double) (h.anchor + h.shift);
            const float x = xOf (landed);
            if (x < waveX - 6.0f || x > waveR + 6.0f) continue;
            juce::Path tri;
            tri.addTriangle (x - 5.5f, listTop - 11.0f, x + 5.5f, listTop - 11.0f, x, listTop - 1.0f);
            g.setColour (dragging ? juce::Colours::white : h.manual ? alignedColour : juce::Colour (0xfffff1d0));
            g.fillPath (tri);
            if (dragging || h.manual)
            {
                g.setColour ((dragging ? juce::Colours::white : alignedColour).withAlpha (0.55f));
                g.drawVerticalLine ((int) x, listTop, area.getBottom());
            }
        }
    }

    // Playhead.
    const float px = xOf ((double) playPos);
    if (px >= waveX && px <= waveR)
    {
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.fillRect (px - 2.0f, listTop, 4.0f, area.getBottom() - listTop);
        g.setColour (juce::Colours::white);
        g.drawVerticalLine ((int) px, listTop, area.getBottom());
    }

    if (rows.empty())
    {
        g.setColour (Sun::labelDim);
        g.setFont (Sun::font (15.0f));
        g.drawText (fromUtf8 ("Pon LACH Drums en cada pista de batería"), area, juce::Justification::centred);
    }
}

void TrackList::drawRight (juce::Graphics& g, juce::Rectangle<float> area)
{
    juce::Graphics::ScopedSaveState save (g);
    juce::Path clip;
    clip.addRoundedRectangle (area, 10.0f);
    g.reduceClipRegion (clip);

    // Overall status.
    int valid = 0, off = 0;
    for (auto& r : rows)
        if (r.phaseValid && ! r.isRef)
        {
            ++valid;
            if (std::abs (r.phaseOut - r.phaseOrig) > matchTolerance) ++off;
        }

    g.setFont (Sun::wide (14.0f, 0.3f));
    g.setColour (juce::Colour (0xffffe2a8));
    g.drawText ("FASE EN VIVO", juce::Rectangle<float> (area.getX() + 14.0f, area.getY() + 6.0f, 200.0f, 22.0f),
                juce::Justification::centredLeft);
    juce::String status = "ESPERANDO AUDIO";
    juce::Colour sc = Sun::labelDim;
    if (valid > 0 && off == 0) { status = fromUtf8 ("● TODO EN FASE"); sc = Sun::good; }
    else if (off > 0) { status = fromUtf8 ("● REVISAR"); sc = Sun::bad; }
    g.setColour (sc);
    g.setFont (Sun::wide (13.0f, 0.2f));
    g.drawText (status, juce::Rectangle<float> (area.getRight() - 214.0f, area.getY() + 6.0f, 200.0f, 22.0f),
                juce::Justification::centredRight);

    const float listTop = area.getY() + headerH;
    const float barX = area.getX() + 118.0f, barR = area.getRight() - 44.0f, barW = barR - barX;
    const float mid = barX + barW * 0.5f;
    g.setFont (Sun::mono (10.0f));
    g.setColour (juce::Colour (0xffc98a4a));
    g.drawText ("-1", juce::Rectangle<float> (barX - 10.0f, listTop - 13.0f, 20.0f, 11.0f), juce::Justification::centred);
    g.drawText ("0", juce::Rectangle<float> (mid - 10.0f, listTop - 13.0f, 20.0f, 11.0f), juce::Justification::centred);
    g.drawText ("+1", juce::Rectangle<float> (barR - 10.0f, listTop - 13.0f, 20.0f, 11.0f), juce::Justification::centred);

    juce::Graphics::ScopedSaveState s2 (g);
    g.reduceClipRegion (area.withTop (listTop).toNearestInt());
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& row = rows[i];
        const float y = listTop + (float) i * rowH - scroll;
        if (y + rowH < listTop || y > area.getBottom()) continue;
        if (i % 2 == 1)
        {
            g.setColour (juce::Colours::white.withAlpha (0.018f));
            g.fillRect (area.getX(), y, area.getWidth(), rowH);
        }
        g.setColour (juce::Colour (0xff3a1a0a));
        g.drawHorizontalLine ((int) (y + rowH), area.getX(), area.getRight());

        g.setColour (juce::Colour (0xffffcf86));
        g.setFont (Sun::wide (12.0f, 0.12f));
        g.drawText (row.name.toUpperCase(), juce::Rectangle<float> (area.getX() + 14.0f, y, 100.0f, rowH),
                    juce::Justification::centredLeft, true);

        auto bar = juce::Rectangle<float> (barX, y + rowH * 0.5f - 8.0f, barW, 16.0f);
        g.setColour (juce::Colour (0xff1d0a03));
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (juce::Colour (0xff4a230d));
        g.drawRoundedRectangle (bar, 3.0f, 1.0f);
        for (int k = 1; k < 10; ++k)
        {
            g.setColour (k == 5 ? juce::Colour (0xff7a3a14) : juce::Colour (0xff2e1408));
            g.drawVerticalLine ((int) (barX + barW * (float) k / 10.0f), bar.getY() + 2.0f, bar.getBottom() - 2.0f);
        }

        auto label = juce::Rectangle<float> (barR + 2.0f, y, area.getRight() - barR - 4.0f, rowH);
        if (row.phaseValid)
        {
            const float xo = mid + row.phaseOut * barW * 0.5f;
            const float xi = mid + row.phaseOrig * barW * 0.5f;
            juce::ColourGradient grad (Sun::bad, barX, 0.0f, Sun::good, barR, 0.0f, false);
            grad.addColour (0.5, Sun::amber);
            g.setGradientFill (grad);
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (mid, xo), bar.getY() + 3.0f,
                                                                    juce::jmax (mid, xo), bar.getBottom() - 3.0f));
            // Original recording: hollow marker. What plays now: bright marker.
            g.setColour (juce::Colour (0xfffff1d0).withAlpha (0.8f));
            g.drawRoundedRectangle (juce::Rectangle<float> (xi - 4.0f, bar.getY() - 4.0f, 8.0f, bar.getHeight() + 8.0f), 2.0f, 1.2f);
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.fillRoundedRectangle (juce::Rectangle<float> (xo - 4.0f, bar.getY() - 5.0f, 8.0f, bar.getHeight() + 10.0f), 2.0f);
            g.setColour (juce::Colour (0xfffff1d0));
            g.fillRoundedRectangle (juce::Rectangle<float> (xo - 2.5f, bar.getY() - 3.0f, 5.0f, bar.getHeight() + 6.0f), 2.0f);

            g.setFont (Sun::wide (11.0f, 0.1f));
            if (row.isRef) { g.setColour (Sun::labelDim); g.drawText ("REF", label, juce::Justification::centred); }
            else if (std::abs (row.phaseOut - row.phaseOrig) <= matchTolerance)
            {
                g.setColour (Sun::good);
                g.drawText (fromUtf8 ("✓"), label, juce::Justification::centred);
            }
            else
            {
                g.setColour (Sun::bad);
                g.drawText ("!", label, juce::Justification::centred);
            }
            juce::ignoreUnused (phaseColour);
        }
        else
        {
            g.setColour (Sun::labelDim.withAlpha (0.6f));
            g.setFont (Sun::wide (10.0f, 0.1f));
            g.drawText (row.isRef ? "REF" : "--", label, juce::Justification::centred);
        }
    }

    g.setFont (Sun::font (10.5f));
    g.setColour (Sun::labelDim.withAlpha (0.8f));
    g.drawText (fromUtf8 ("Cada pista contra la REF · relleno = ahora · marco = grabación original"),
                juce::Rectangle<float> (area.getX() + 12.0f, area.getBottom() - 16.0f, area.getWidth() - 24.0f, 14.0f),
                juce::Justification::centredLeft);
}

int TrackList::rowAt (juce::Point<float> p) const
{
    const auto ls = leftScreen();
    const float listTop = ls.getY() + headerH;
    if (p.y < listTop) return -1;
    const int i = (int) ((p.y - listTop + scroll) / rowH);
    return i >= 0 && i < (int) rows.size() ? i : -1;
}

double TrackList::sampleAtX (float x) const
{
    const auto ls = leftScreen();
    const float waveX = ls.getX() + 118.0f, waveW = ls.getRight() - 10.0f - waveX;
    return viewStart + (double) ((x - waveX) / waveW) * viewLength();
}

int TrackList::arrowAt (juce::Point<float> p) const
{
    if (map == nullptr) return -1;
    const auto ls = leftScreen();
    const float listTop = ls.getY() + headerH;
    if (p.y < listTop - 16.0f || p.y > listTop + 4.0f) return -1;
    const float waveX = ls.getX() + 118.0f, waveW = ls.getRight() - 10.0f - waveX;
    int best = -1;
    float bestD = 8.0f;
    for (size_t k = 0; k < map->hits.size(); ++k)
    {
        const auto& h = map->hits[k];
        if (! h.first) continue;
        const float x = waveX + (float) (((double) (h.anchor + h.shift) - viewStart) / viewLength()) * waveW;
        if (std::abs (x - p.x) < bestD) { bestD = std::abs (x - p.x); best = (int) k; }
    }
    return best;
}

juce::int64 TrackList::snapTarget (double sample, bool free) const
{
    if (free || map == nullptr) return (juce::int64) std::llround (sample);
    // The nearest line of the straight or the triplet grid, whichever is closer.
    auto gr = map->grid;
    gr.division = group.getDivision();
    const auto s = (juce::int64) std::llround (sample);
    const auto a = gr.nearestOn (s, false), b = gr.nearestOn (s, true);
    return std::abs (a - s) <= std::abs (b - s) ? a : b;
}

void TrackList::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (arrowAt (e.position) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void TrackList::mouseUp (const juce::MouseEvent& e)
{
    if (draggingArrow >= 0 && map != nullptr && (size_t) draggingArrow < map->hits.size())
    {
        if (e.getDistanceFromDragStart() > 2)
            group.setManualTarget (map->hits[(size_t) draggingArrow].key, dragTarget);
        draggingArrow = -1;
        repaint();
    }
}

void TrackList::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;
    dragX = p.x;
    dragAnchor = viewStart;
    draggingArrow = arrowAt (p);
    if (draggingArrow >= 0)
    {
        const auto& h = map->hits[(size_t) draggingArrow];
        dragTarget = h.anchor + h.shift;
        return;
    }
    const auto ls = leftScreen();
    const int i = rowAt (p);
    if (i >= 0 && ls.contains (p))
    {
        const float y = ls.getY() + headerH + (float) i * rowH - scroll;
        auto pill = juce::Rectangle<float> (ls.getX() + 12.0f, y + 27.0f, 62.0f, 16.0f).expanded (4.0f);
        if (pill.contains (p) && rows[(size_t) i].track != nullptr)
        {
            rows[(size_t) i].track->setGuide (! rows[(size_t) i].track->isGuide());
            rows[(size_t) i].guide = ! rows[(size_t) i].guide;
            repaint();
        }
    }
}

void TrackList::mouseDrag (const juce::MouseEvent& e)
{
    if (draggingArrow >= 0)
    {
        // Cmd (Ctrl) while dragging = free, no snapping to the grid.
        dragTarget = snapTarget (sampleAtX (e.position.x), e.mods.isCommandDown());
        repaint();
        return;
    }
    const auto ls = leftScreen();
    if (! ls.contains (e.mouseDownPosition) || e.mouseDownPosition.x < ls.getX() + 118.0f) return;
    const float waveW = ls.getWidth() - 128.0f;
    follow = false;
    viewStart = dragAnchor - (double) (e.position.x - dragX) / waveW * viewLength();
    update();
}

void TrackList::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const int a = arrowAt (e.position); a >= 0)
    {
        group.clearManualTarget (map->hits[(size_t) a].key);
        return;
    }
    const auto ls = leftScreen();
    const int i = rowAt (e.position);
    if (i >= 0 && (e.position.x < ls.getX() + 118.0f || rightScreen().contains (e.position)) && e.position.y >= 0)
    {
        startRename (i);
        return;
    }
    if (! follow || std::abs (barsShown - 2.0) > 1.0e-6)
    {
        barsShown = 2.0;   // back to the normal view, following the song
        follow = true;
    }
    else zoomAt (e.position.x, 4.0);
    update();
}

void TrackList::startRename (int i)
{
    auto& row = rows[(size_t) i];
    if (row.track == nullptr) return;
    renaming = row.track;
    const auto ls = leftScreen();
    const float y = ls.getY() + headerH + (float) i * rowH - scroll;
    rename.setBounds (juce::Rectangle<float> (ls.getX() + 8.0f, y + 4.0f, 150.0f, 22.0f).toNearestInt());
    rename.setText (row.name, false);
    rename.setVisible (true);
    rename.grabKeyboardFocus();
    rename.selectAll();
}

void TrackList::zoomAt (float x, double factor)
{
    const double newBars = juce::jlimit (0.5, 16.0, barsShown / factor);
    if (juce::approximatelyEqual (newBars, barsShown)) return;
    if (follow && playingNow) { barsShown = newBars; return; }   // playing: the play line stays put
    const double oldLen = viewLength();
    const double anchor = sampleAtX (x);
    barsShown = newBars;
    viewStart = anchor - (anchor - viewStart) * viewLength() / oldLen;
    follow = false;
}

void TrackList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto ls = leftScreen();
    const bool overWaves = ls.contains (e.position) && e.position.x >= ls.getX() + 118.0f;
    const bool sideways = std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown();
    if (sideways && (overWaves || e.mods.isShiftDown()))
    {
        // Shift + wheel or trackpad swipe: move sideways
        follow = false;
        viewStart -= wheelPanAmount (w) * viewLength();
    }
    else if (e.mods.isCommandDown() || e.mods.isCtrlDown() || (overWaves && ! e.mods.isAltDown() && ! sideways))
    {
        // wheel over the waves (or Cmd + wheel anywhere): zoom where the mouse is
        zoomAt (overWaves ? e.position.x : ls.getX() + 118.0f + (ls.getWidth() - 128.0f) * 0.5f, wheelZoomFactor (w));
    }
    else
    {
        // wheel over the names / meters, or Alt + wheel: scroll the tracks up and down
        scroll -= (w.isSmooth ? w.deltaY * rowH * 3.0f : (w.deltaY > 0.0f ? rowH : -rowH));
    }
    update();
}

void TrackList::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    zoomAt (e.position.x, juce::jmax (0.2f, scale));
    update();
}

//==============================================================================
DrumsEditor::DrumsEditor (DrumsProcessor& p)
    : AudioProcessorEditor (&p), proc (p), group (DrumGroup::get()), tracks (p)
{
    setLookAndFeel (&lnf);
    logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    addAndMakeVisible (tracks);

    amount.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    amount.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    amount.setRange (0.0, 100.0, 1.0);
    amount.setValue (group.getAmount(), juce::dontSendNotification);
    amount.setDoubleClickReturnValue (true, 100.0);
    amount.setTooltip (fromUtf8 ("CUÁNTO: 100 % = pegado a la grilla. Menos = se acerca a la grilla pero conserva parte del groove."));
    amount.onDragStart = [this] { group.pushUndo(); };
    amount.onValueChange = [this] { group.setAmount ((float) amount.getValue()); repaint(); };
    addAndMakeVisible (amount);

    alignButton.onClick = [this] { group.align(); };
    alignButton.setTooltip (fromUtf8 ("Alinea TODAS las pistas a la vez, con los mismos cortes: la batería queda en fase."));
    addAndMakeVisible (alignButton);

    role.onChange = [this] (int i) { proc.setGuide (i == 0); };
    role.setTooltip (fromUtf8 ("GUÍA: esta pista dice dónde están los golpes (bombo, caja). SIGUE: se mueve igual que las GUÍA."));
    addAndMakeVisible (role);

    grid.onChange = [this] (int i) { group.setDivision (i == 0 ? 4 : i == 1 ? 8 : i == 2 ? 16 : 32); };
    grid.setTooltip (fromUtf8 ("A qué figura se pegan los golpes: negras, corcheas, semicorcheas o fusas."));
    addAndMakeVisible (grid);

    feel.onChange = [this] (int i) { group.setFeel (i); };
    feel.setTooltip (fromUtf8 ("RECTO: grilla normal. TRESILLO: 3 en el tiempo de 2 (tresillo de negra, corchea o semicorchea, según la figura). "
                               "AUTO: decide en cada tiempo si se tocó recto o en tresillo (para música que mezcla los dos)."));
    addAndMakeVisible (feel);

    undoButton.onClick = [this] { group.undo(); timerCallback(); };
    redoButton.onClick = [this] { group.redo(); timerCallback(); };
    undoButton.setTooltip (fromUtf8 ("Deshace el último cambio: ALINEAR, CUÁNTO, la grilla o un golpe movido a mano."));
    redoButton.setTooltip (fromUtf8 ("Vuelve a hacer lo que deshiciste."));
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);

    exportButton.onClick = [this] { group.exportWavs(); };
    exportButton.setTooltip (fromUtf8 ("Guarda cada pista ya alineada como WAV (empiezan en el compás 1) en Música/LACH Drums."));
    addAndMakeVisible (exportButton);
    help.setContent (drumsHelp(), juce::Colour (0xffffb347));
    addAndMakeVisible (help);

    // Drag the corner to make the whole window bigger or smaller (same proportions).
    // Everything is drawn scaled; nothing extra runs while you are not resizing.
    const float s0 = juce::jlimit (0.5f, 2.0f, proc.getEditorScale()); // before the limits touch the size
    setResizable (true, true);
    setResizeLimits (designW / 2, designH / 2, designW * 2, designH * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) designW / (double) designH);
    setSize (juce::roundToInt (designW * s0), juce::roundToInt (designH * s0));
    startTimerHz (20);
    timerCallback();
}

DrumsEditor::~DrumsEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void DrumsEditor::buildBackground()
{
    const int w = designW, h = designH;
    background = juce::Image (juce::Image::RGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
    juce::Graphics g (background);
    g.addTransform (juce::AffineTransform::scale (scale));

    g.drawImageAt (Sun::makeWood (w, h, juce::Colour (0xff4f2810), 3u), 0, 0);
    const auto body = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (22.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (body.translated (0.0f, 6.0f), 18.0f);
    {
        juce::Graphics::ScopedSaveState s (g);
        juce::Path p;
        p.addRoundedRectangle (body, 18.0f);
        g.reduceClipRegion (p);
        g.drawImageAt (Sun::makeSunburst ((int) body.getWidth(), (int) body.getHeight()), (int) body.getX(), (int) body.getY());
        // Gloss.
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.20f), body.getX(), body.getY(),
                                                 juce::Colours::transparentWhite, body.getX() + body.getWidth() * 0.35f,
                                                 body.getY() + body.getHeight() * 0.5f, false));
        g.fillPath (p);
    }
    Sun::drawBinding (g, body, 18.0f);
    for (auto c : { juce::Point<float> (36.0f, 36.0f), juce::Point<float> ((float) w - 36.0f, 36.0f),
                    juce::Point<float> (36.0f, (float) h - 36.0f), juce::Point<float> ((float) w - 36.0f, (float) h - 36.0f) })
        Sun::drawScrew (g, c, 6.0f);

    // Header.
    Sun::drawBadge (g, { 88.0f, 76.0f }, 34.0f);
    g.setFont (Sun::wide (40.0f, 0.2f));
    const juce::Rectangle<float> titleBox (142.0f, 40.0f, 640.0f, 46.0f);
    float textX = titleBox.getX();
    if (logo.isValid())
    {
        // The LACH logo is the brand, then the plugin's own name.
        const float lh = 40.0f, lw = lh * (float) logo.getWidth() / (float) logo.getHeight();
        g.drawImage (logo, juce::Rectangle<float> (textX, 42.0f, lw, lh), juce::RectanglePlacement::centred);
        textX += lw + 18.0f;
    }
    else
    {
        g.setColour (juce::Colour (0xfffff3da));
        g.drawText ("LACH", titleBox, juce::Justification::centredLeft);
        textX += Sun::wide (40.0f, 0.2f).getStringWidthFloat ("LACH ");
    }
    const auto nameBox = titleBox.withLeft (textX);
    g.setColour (juce::Colour (0xff5a1d07));
    g.drawText ("DRUMS", nameBox.translated (0.0f, 2.5f), juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xfffff3da));
    g.drawText ("DRUMS", nameBox, juce::Justification::centredLeft);
    g.setFont (Sun::wide (12.5f, 0.55f));
    g.setColour (juce::Colour (0xff2a0d03));
    g.drawText (fromUtf8 ("ALINEADOR DE BATERÍA MULTICANAL · SIEMPRE EN FASE"),
                juce::Rectangle<float> (144.0f, 88.0f, 700.0f, 18.0f), juce::Justification::centredLeft);
    g.setFont (Sun::wide (10.0f, 0.4f));
    g.setColour (juce::Colour (0xfffff3da));
    g.drawText ("SALIDA", juce::Rectangle<float> (meterArea().getX() - 6.0f, meterArea().getY() - 24.0f, 120.0f, 14.0f), juce::Justification::centredLeft);
    // Output meter frame (the bars are drawn live in paint()).
    {
        const auto m = meterArea();
        g.setColour (juce::Colour (0xcc120804));
        g.fillRoundedRectangle (m.expanded (6.0f, 5.0f), 7.0f);
        g.setColour (juce::Colour (0xff8a5a2a));
        g.drawRoundedRectangle (m.expanded (6.0f, 5.0f), 7.0f, 1.2f);
        g.setFont (Sun::wide (8.5f, 0.2f));
        g.setColour (juce::Colour (0xffd9b98a));
        g.drawText ("L", juce::Rectangle<float> (m.getX(), m.getY() + 2.0f, 10.0f, 10.0f), juce::Justification::centred);
        g.drawText ("R", juce::Rectangle<float> (m.getX(), m.getY() + 16.0f, 10.0f, 10.0f), juce::Justification::centred);
        const float x0 = m.getX() + 14.0f, x1 = m.getRight() - 46.0f;
        for (int db : { -48, -24, -12, -6, 0 })
        {
            const float x = x0 + (x1 - x0) * (1.0f + (float) db / 60.0f);
            g.drawText (juce::String (db), juce::Rectangle<float> (x - 12.0f, m.getY() + 28.0f, 24.0f, 10.0f), juce::Justification::centred);
        }
    }

    // Bottom panel.
    panelWood = Sun::makeWood (1080, 224, juce::Colour (0xff6b3818), 9u);
    Sun::drawPanel (g, { 50.0f, 528.0f, 1080.0f, 224.0f }, panelWood, fromUtf8 ("ALINEACIÓN"));
    Sun::drawLabel (g, { 70.0f, 566.0f, 140.0f, 18.0f }, fromUtf8 ("CUÁNTO"), 14.0f, juce::Justification::centred);
    Sun::drawLabel (g, { 806.0f, 560.0f, 300.0f, 18.0f }, "ESTA PISTA", 13.0f);
    Sun::drawLabel (g, { 806.0f, 622.0f, 300.0f, 18.0f }, "GRILLA", 13.0f);
}

void DrumsEditor::resized()
{
    scale = juce::jmax (0.25f, (float) getWidth() / (float) designW);
    proc.setEditorScale (scale);
    tracks.setBounds (50, 122, 1080, 389);
    amount.setBounds (70, 586, 140, 140);
    alignButton.setBounds (322, 572, 456, 108);
    role.setBounds (806, 582, 290, 34);
    grid.setBounds (806, 642, 290, 28);
    feel.setBounds (806, 674, 290, 28);
    exportButton.setBounds (806, 710, 290, 32);
    undoButton.setBounds (552, 44, 140, 28);
    redoButton.setBounds (700, 44, 140, 28);
    {
        // Help hotspot over "DRUMS" (drawn in paint, right after the LACH logo).
        float x = 142.0f;
        if (logo.isValid()) x += 40.0f * (float) logo.getWidth() / (float) logo.getHeight() + 18.0f;
        const float w = lach::textWidth (Sun::wide (40.0f, 0.2f), "DRUMS");
        help.setBounds (juce::Rectangle<float> (x - 6.0f, 40.0f, juce::jmin (w + 30.0f, 546.0f - x), 46.0f).toNearestInt());
    }
    const auto t = juce::AffineTransform::scale (scale);
    for (auto* c : std::initializer_list<juce::Component*> { &tracks, &amount, &alignButton, &role, &grid, &feel, &exportButton, &undoButton, &redoButton, &help })
        c->setTransform (t);
    buildBackground();
}

void DrumsEditor::paint (juce::Graphics& g)
{
    g.drawImageAt (background, 0, 0);
    g.addTransform (juce::AffineTransform::scale (scale));
    Sun::drawLcd (g, { 218.0f, 640.0f, 86.0f, 32.0f }, juce::String (juce::roundToInt (amount.getValue())) + " %", 18.0f);
    Sun::drawLcd (g, { 330.0f, 690.0f, 440.0f, 32.0f }, shownStatus, 13.5f);
    drawMeter (g);
}

void DrumsEditor::drawMeter (juce::Graphics& g)
{
    const auto m = meterArea();
    const float x0 = m.getX() + 14.0f, x1 = m.getRight() - 46.0f;
    auto xOf = [&] (float gain)
    {
        const float db = juce::jlimit (-60.0f, 0.0f, juce::Decibels::gainToDecibels (gain, -60.0f));
        return x0 + (x1 - x0) * (1.0f + db / 60.0f);
    };
    const float xYellow = xOf (juce::Decibels::decibelsToGain (-6.0f)), xRed = xOf (juce::Decibels::decibelsToGain (-1.0f));
    for (int ch = 0; ch < 2; ++ch)
    {
        const juce::Rectangle<float> bar (x0, m.getY() + 3.0f + (float) ch * 14.0f, x1 - x0, 9.0f);
        g.setColour (juce::Colour (0xff2a1608));
        g.fillRoundedRectangle (bar, 2.5f);
        const float x = xOf (level[ch]);
        auto seg = [&] (float a, float b, juce::Colour c)
        {
            const float r = juce::jmin (b, x);
            if (r > a) { g.setColour (c); g.fillRect (juce::Rectangle<float> (a, bar.getY(), r - a, bar.getHeight())); }
        };
        seg (x0, xYellow, juce::Colour (0xff8fd14f));
        seg (xYellow, xRed, juce::Colour (0xffffc23a));
        seg (xRed, x1, juce::Colour (0xffff4a2a));
        if (hold[ch] > 0.0f)
        {
            const float hx = xOf (hold[ch]);
            g.setColour (hx >= xRed ? juce::Colour (0xffff4a2a) : juce::Colour (0xfffff3da));
            g.fillRect (juce::Rectangle<float> (hx - 1.0f, bar.getY(), 2.0f, bar.getHeight()));
        }
    }
    // Clip light: red when something went over 0 dB (click it to clear).
    const juce::Rectangle<float> clip (m.getRight() - 38.0f, m.getY() + 3.0f, 38.0f, 23.0f);
    g.setColour (clipShown ? juce::Colour (0xffff3b1f) : juce::Colour (0xff3a1a0c));
    g.fillRoundedRectangle (clip, 4.0f);
    if (clipShown)
    {
        g.setColour (juce::Colour (0x66ff3b1f));
        g.drawRoundedRectangle (clip.expanded (2.0f), 5.0f, 2.0f);
    }
    g.setFont (Sun::wide (9.0f, 0.2f));
    g.setColour (clipShown ? juce::Colours::white : juce::Colour (0xff8a6a4a));
    g.drawText ("CLIP", clip, juce::Justification::centred);
}

void DrumsEditor::mouseDown (const juce::MouseEvent& e)
{
    if (meterArea().expanded (6.0f).contains (e.position / scale))
    {
        proc.resetClip();
        clipShown = false;
        for (auto& h : hold) h = 0.0f;
        repaint (getLocalBounds());
    }
}

juce::String DrumsEditor::statusText() const
{
    const int n = group.size();
    const auto pistas = juce::String (n) + (n == 1 ? " PISTA" : " PISTAS");
    if (group.isExporting()) return "EXPORTANDO WAVS...";
    if (juce::Time::getMillisecondCounter() < exportShownUntil) return fromUtf8 ("WAVS EN MÚSICA / LACH DRUMS");

    switch (group.getStage())
    {
        case DrumGroup::Stage::analysing:
            return "BUSCANDO GOLPES EN " + pistas + "...";
        case DrumGroup::Stage::failed:
            switch (group.getFail())
            {
                case DrumGroup::Fail::noGuide:         return fromUtf8 ("PON AL MENOS UNA PISTA EN GUÍA");
                case DrumGroup::Fail::nothingRecorded: return "DALE PLAY A LA PARTE Y LUEGO ALINEAR";
                case DrumGroup::Fail::noTempo:         return "NO LLEGA EL TEMPO: DALE PLAY EN ABLETON";
                case DrumGroup::Fail::noHits:          return fromUtf8 ("NO ENCONTRÉ GOLPES EN LAS GUÍA");
                case DrumGroup::Fail::none:            break;
            }
            break;
        case DrumGroup::Stage::ready:
        {
            auto m = group.getMap();
            int inPhase = 0;
            for (auto* t : const_cast<DrumGroup&> (group).getMembers())
                if (t->hasMap()) ++inPhase;
            const int hits = m != nullptr ? m->numMoved : 0;
            if (proc.isPlaying() && ! proc.hasMap()) return "GRABANDO ESTA PISTA...";
            return fromUtf8 ("ALINEADO · ") + juce::String (hits) + fromUtf8 (" GOLPES · ") + juce::String (inPhase) + " PISTAS EN FASE";
        }
        case DrumGroup::Stage::idle:
            break;
    }
    if (proc.isPlaying()) return fromUtf8 ("GRABANDO · ") + pistas;
    if (proc.getCapture().hasAudio()) return fromUtf8 ("LISTO PARA ALINEAR · ") + pistas;
    return fromUtf8 ("DALE PLAY Y LUEGO ALINEAR · ") + pistas;
}

void DrumsEditor::timerCallback()
{
    tracks.update();
    if (! amount.isMouseButtonDown() && ! juce::approximatelyEqual ((float) amount.getValue(), group.getAmount()))
        amount.setValue (group.getAmount(), juce::dontSendNotification);
    role.setSelected (proc.isGuide() ? 0 : 1);
    const int d = group.getDivision();
    grid.setSelected (d == 4 ? 0 : d == 8 ? 1 : d == 16 ? 2 : 3);
    feel.setSelected (group.getFeel());
    alignButton.setProgress (group.getProgress(), group.getStage() == DrumGroup::Stage::analysing);
    exportButton.setEnabled (group.getStage() == DrumGroup::Stage::ready && ! group.isExporting());
    undoButton.setEnabled (group.canUndo() && ! group.isBusy());
    redoButton.setEnabled (group.canRedo() && ! group.isBusy());

    const bool exportingNow = group.isExporting();
    if (wasExporting && ! exportingNow) exportShownUntil = juce::Time::getMillisecondCounter() + 6000;
    wasExporting = exportingNow;

    const auto s = statusText();
    if (s != shownStatus)
    {
        shownStatus = s;
        repaint (juce::Rectangle<float> (330.0f, 690.0f, 440.0f, 32.0f).transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer().expanded (1));
    }
    repaint (juce::Rectangle<float> (218.0f, 640.0f, 86.0f, 32.0f).transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer().expanded (1));

    // Output meter: fast up, smooth fall, 1.5 s peak hold.
    for (int ch = 0; ch < 2; ++ch)
    {
        const float p = proc.takePeak (ch);
        level[ch] = juce::jmax (p, level[ch] * 0.80f);
        if (level[ch] < 1.0e-4f) level[ch] = 0.0f;
        if (p >= hold[ch]) { hold[ch] = p; holdFrames[ch] = 30; }
        else if (--holdFrames[ch] <= 0) hold[ch] = level[ch];
    }
    clipShown = proc.hasClipped();
    repaint (meterArea().expanded (8.0f).transformedBy (juce::AffineTransform::scale (scale)).getSmallestIntegerContainer());
}
