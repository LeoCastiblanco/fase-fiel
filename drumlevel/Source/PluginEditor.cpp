#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Gold;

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

    juce::Font bold (float h, float kern = 0.0f) { return Gold::wide (h, kern, true); }
    juce::Font plain (float h) { return Gold::font (h); }

    juce::Colour meterColour (float db)
    {
        if (db >= -0.1f) return alert;
        if (db >= -6.0f) return juce::Colour (0xffffd23f);
        return green;
    }
}

//==============================================================================
LabelledKnob::LabelledKnob (DrumLevelProcessor& p, const juce::String& paramId, const juce::String& t,
                            const juce::String& tooltip, juce::Colour a)
    : title (t), accent (a)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setTooltip (tooltip);
    slider.onDragStart = [&p] { p.undoManager.beginNewTransaction(); };
    addAndMakeVisible (slider);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramId, slider);
}

void LabelledKnob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (18)); }

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setColour (textDim);
    g.setFont (wide (10.5f, 0.3f));
    g.drawText (title, getLocalBounds().removeFromTop (16), juce::Justification::centred, false);
}

//==============================================================================
HitScreen::HitScreen (DrumLevelProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 (
        "Línea blanca: la batería como entra. Azul: como sale, con cada golpe al mismo nivel. "
        "Línea verde = NIVEL (adonde llegan los golpes). Línea rosada = UMBRAL (los golpes más suaves, "
        "como ghost notes, se dejan igual). Arrastra las líneas hacia arriba o abajo.\n"
        "Zoom: rueda del mouse (o Cmd + rueda) donde está el cursor, o pellizca el trackpad. Shift + rueda o arrastrar a los lados: moverte por la canción. "
        "Doble clic: zoom; otro doble clic: vista normal siguiendo la canción. Al darle PLAY vuelve a seguir la canción."));
}

juce::Rectangle<float> HitScreen::area() const
{
    return getLocalBounds().toFloat().reduced (12.0f, 0.0f).withTrimmedTop (26.0f).withTrimmedBottom (84.0f).withTrimmedRight (34.0f);
}

juce::Rectangle<float> HitScreen::gainLane() const
{
    const auto a = area();
    return { a.getX(), a.getBottom() + 14.0f, a.getWidth(), 42.0f };
}

float HitScreen::yOfDb (float db, bool top) const
{
    const auto a = area();
    const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
    return top ? a.getCentreY() - frac * a.getHeight() * 0.5f : a.getCentreY() + frac * a.getHeight() * 0.5f;
}

float HitScreen::dbOfY (float y) const
{
    const auto a = area();
    const float frac = std::abs (y - a.getCentreY()) / (a.getHeight() * 0.5f);
    return juce::jlimit (-60.0f, 0.0f, frac * 60.0f - 60.0f);
}

juce::RangedAudioParameter* HitScreen::lineAt (float y) const
{
    juce::RangedAudioParameter* best = nullptr;
    float bestDist = 7.0f;
    const bool isAuto = proc.apvts.getRawParameterValue ("auto")->load() > 0.5f;
    for (auto id : { "nivel", "umbral" })
    {
        if (isAuto && juce::String (id) == "nivel") continue;   // in AUTO the green line moves by itself
        auto* prm = proc.apvts.getParameter (id);
        const float db = prm->convertFrom0to1 (prm->getValue());
        for (bool top : { true, false })
        {
            const float d = std::abs (y - yOfDb (db, top));
            if (d < bestDist) { bestDist = d; best = prm; }
        }
    }
    return best;
}

void HitScreen::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (lineAt (e.position.y) != nullptr ? juce::MouseCursor::UpDownResizeCursor
                                                     : juce::MouseCursor::NormalCursor);
}

void HitScreen::mouseDown (const juce::MouseEvent& e)
{
    dragging = lineAt (e.position.y);
    panning = false;
    if (dragging != nullptr)
    {
        proc.undoManager.beginNewTransaction();
        dragging->beginChangeGesture();
    }
    else
    {
        panning = true;   // drag sideways on the screen: move through the song
        panAnchor = shownFirst;
    }
}

void HitScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (panning)
    {
        const float dx = (float) e.getDistanceFromDragStartX();
        if (follow && std::abs (dx) < 4.0f) return;
        follow = false;
        viewFirst = panAnchor - (double) dx / juce::jmax (1.0f, area().getWidth()) * entriesShown;
        clampView();
        repaint();
        return;
    }
    if (dragging == nullptr) return;
    dragging->setValueNotifyingHost (dragging->convertTo0to1 (dbOfY (e.position.y)));
    repaint();
}

void HitScreen::mouseUp (const juce::MouseEvent&)
{
    if (dragging != nullptr) dragging->endChangeGesture();
    dragging = nullptr;
    panning = false;
}

void HitScreen::clampView()
{
    entriesShown = juce::jlimit (minEntries, maxEntries, entriesShown);
    viewFirst = juce::jlimit (-0.75 * entriesShown, (double) (DrumLevelEngine::Timeline::maxBlocks - entriesShown), viewFirst);
}

void HitScreen::zoomAt (float x, double factor)
{
    const int newEntries = juce::jlimit (minEntries, maxEntries, (int) std::lround (entriesShown / factor));
    if (newEntries == entriesShown) return;
    if (! (follow && proc.isHostPlaying()))
    {
        // stopped (or scrolled away): zoom around the mouse and stay there
        const auto a = area();
        const double anchor = shownFirst + (double) (x - a.getX()) / juce::jmax (1.0f, a.getWidth()) * entriesShown;
        viewFirst = anchor - (anchor - shownFirst) * (double) newEntries / entriesShown;
        follow = false;
    }
    entriesShown = newEntries;   // playing and following: the play line stays where it is
    clampView();
    repaint();
}

void HitScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown())
    {
        // Shift + wheel or trackpad swipe: move through the song
        follow = false;
        viewFirst = shownFirst - wheelPanAmount (w) * entriesShown;
        clampView();
        repaint();
        return;
    }
    zoomAt (e.position.x, wheelZoomFactor (w));   // plain wheel or Cmd + wheel
}

void HitScreen::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    zoomAt (e.position.x, juce::jmax (0.2f, scale));
}

void HitScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (lineAt (e.position.y) != nullptr) return;   // on the NIVEL/UMBRAL lines: nothing
    if (! follow || entriesShown != secondsShown * 1000)
    {
        entriesShown = secondsShown * 1000;   // back to the normal view, following the song
        follow = true;
        repaint();
    }
    else zoomAt (e.position.x, 4.0);
}

bool HitScreen::update()
{
    const auto v = (std::int64_t) proc.getEngine().getTimeline().version.load (std::memory_order_acquire);

    // Smooth play position: between Ableton's updates, glide at the song's speed so the screen
    // moves continuously instead of in little jumps.
    const bool playingNow = proc.isHostPlaying();
    if (playingNow && ! wasPlaying) follow = true;   // PLAY: the view follows the song again
    wasPlaying = playingNow;
    const auto hostPos = proc.getPlayPosition();
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (hostPos != lastHostPos) { lastHostPos = hostPos; lastHostMs = now; }
    double target = (double) hostPos;
    if (proc.isHostPlaying())
        target += juce::jmin (0.25, (now - lastHostMs) / 1000.0) * proc.getSampleRateNow();
    smoothPos = target;
    const auto pos = (juce::int64) std::llround (smoothPos);
    const float t = proc.getEngine().targetNowDb.load();
    if (v == shownWritten && t == shownTarget && pos == shownPos) return false;
    shownWritten = v;
    shownTarget = t;
    shownPos = pos;
    return true;
}

void HitScreen::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();

    const auto a = area();
    auto& d = proc.getEngine().getTimeline();
    // The view follows Ableton's position (the play line sits at 3/4 of the screen); going back in
    // the song shows what was already played there.
    const int blockLen = juce::jmax (1, proc.getEngine().getBlockSamples());
    const double playBlkExact = smoothPos / blockLen;
    const std::int64_t playBlk = (std::int64_t) std::floor (playBlkExact);
    const int entries = entriesShown;
    const int cols = juce::jmax (1, (int) a.getWidth());
    const double perCol = (double) entries / cols;
    const double firstExact = follow ? playBlkExact - entries * 0.75 : viewFirst;
    shownFirst = firstExact;
    const std::int64_t first = (std::int64_t) std::floor (firstExact);
    auto xOfBlock = [&] (double blk) { return a.getX() + (float) ((blk - firstExact) / perCol); };
    bool anyData = false;

    // dB grid.
    g.setFont (plain (10.0f));
    for (int db : { -48, -36, -24, -12, -6, 0 })
    {
        for (bool top : { true, false })
        {
            const float y = yOfDb ((float) db, top);
            if (top)
            {
                g.setColour (Gold::textDim);
                g.drawText (juce::String (db), juce::Rectangle<float> (a.getRight() + 4.0f, y - 6.0f, 30.0f, 12.0f),
                            juce::Justification::centredLeft, false);
            }
        }
    }

    // Dark screen with the same fine grid as LACH Background, part of the background.
    {
        const auto screenArea = full.reduced (2.0f, 0.0f).withTrimmedTop (18.0f);
        g.setColour (juce::Colours::black);   // plain black screen (LEO)
        g.fillRect (screenArea);
    }

    // Bars and beats of the song (like LACH Drums): bar lines brighter, every bar numbered below.
    if (proc.hasSongPosition())
    {
        const double beatQ = proc.getBeatLengthPpq(), barQ = beatQ * proc.getBeatsPerBar();
        const auto t0 = first * blockLen, t1 = (first + entries) * blockLen;
        const double q0 = proc.ppqAt (t0), q1 = proc.ppqAt (t1);
        const auto lane = gainLane();
        g.setFont (mono (11.0f));
        // Zoomed out: fewer numbers so they don't pile up (beats first, then every 2/4/8... bars).
        const double pxPerBeat = (double) (proc.timeAtPpq (q0 + beatQ) - proc.timeAtPpq (q0)) / blockLen / perCol;
        const bool showBeats = pxPerBeat >= 34.0;
        int barStep = 1;
        while (pxPerBeat * proc.getBeatsPerBar() * barStep < 34.0 && barStep < 256) barStep *= 2;
        for (double q = std::floor (q0 / beatQ) * beatQ; q <= q1; q += beatQ)
        {
            if (q < -1.0e-6) continue;
            const float x = xOfBlock ((double) proc.timeAtPpq (q) / blockLen);
            if (x < a.getX() || x > a.getRight()) continue;
            const bool isBar = std::abs (std::remainder (q, barQ)) < 1.0e-4;
            if (isBar)   // only a faint line at each bar, so you can see where it starts
            {
                g.setColour (Gold::cyan.withAlpha (0.22f));
                g.drawVerticalLine ((int) x, a.getY(), lane.getBottom());
            }
            const int barNo = (int) std::floor (q / barQ + 1.0e-6) + 1;
            if (! isBar && ! showBeats) continue;
            if (isBar && (barNo - 1) % barStep != 0) continue;
            const int beatNo = (int) std::floor (std::fmod (q + 1.0e-6, barQ) / beatQ) + 1;
            const auto label = isBar ? juce::String (barNo) : juce::String (barNo) + "." + juce::String (beatNo);
            g.setColour (isBar ? Gold::text : Gold::textDim.withAlpha (0.7f));
            g.setFont (isBar ? mono (12.0f) : mono (9.5f));
            g.drawText (label, juce::Rectangle<float> (x + 3.0f, lane.getBottom() + 4.0f, 50.0f, 14.0f), juce::Justification::centredLeft, false);
        }
    }

    // Waveforms: columns are fixed to the song (not to the screen), so nothing flickers while it
    // scrolls; drawn as smooth shapes, a see-through neon-blue body with a bright edge.
    struct Mark { float x; std::uint8_t kind; float gainDb; };
    std::vector<Mark> marks;
    juce::Path gainLine, outShape, outEdge, inEdge;
    bool gainStarted = false, anyGain = false;
    std::vector<juce::Point<float>> segOut, segIn;
    auto closeSegment = [&]
    {
        if (segOut.size() >= 2)
        {
            juce::Path shape;
            shape.startNewSubPath (segOut.front());
            for (size_t i = 1; i < segOut.size(); ++i) shape.lineTo (segOut[i]);
            for (size_t i = segOut.size(); i-- > 0;) shape.lineTo (segOut[i].x, 2.0f * a.getCentreY() - segOut[i].y);
            shape.closeSubPath();
            outShape.addPath (shape);
            for (int side = 0; side < 2; ++side)
            {
                auto my = [&] (float y) { return side == 0 ? y : 2.0f * a.getCentreY() - y; };
                outEdge.startNewSubPath (segOut.front().x, my (segOut.front().y));
                for (size_t i = 1; i < segOut.size(); ++i) outEdge.lineTo (segOut[i].x, my (segOut[i].y));
                inEdge.startNewSubPath (segIn.front().x, my (segIn.front().y));
                for (size_t i = 1; i < segIn.size(); ++i) inEdge.lineTo (segIn[i].x, my (segIn[i].y));
            }
        }
        segOut.clear();
        segIn.clear();
    };
    const auto kFirst = (std::int64_t) std::floor (firstExact / perCol) - 1;
    const auto kLast = (std::int64_t) std::ceil ((firstExact + entries) / perCol) + 1;
    for (auto k = kFirst; k <= kLast; ++k)
    {
        const auto from = (std::int64_t) std::llround ((double) k * perCol);
        const auto to   = (std::int64_t) std::llround ((double) (k + 1) * perCol);
        float inPk = 0.0f, outPk = 0.0f, gDb = 0.0f;
        std::uint8_t hit = 0;
        bool any = false;
        for (auto n = from; n < to; ++n)
        {
            if (n < 0 || n >= DrumLevelEngine::Timeline::maxBlocks) continue;
            const auto i = (size_t) n;
            const auto ci = d.in[i].load (std::memory_order_relaxed);
            if (ci == 0) continue;   // nothing played here yet
            inPk = juce::jmax (inPk, DrumLevelEngine::Timeline::decode (ci));
            outPk = juce::jmax (outPk, DrumLevelEngine::Timeline::decode (d.out[i].load (std::memory_order_relaxed)));
            gDb = d.gainCentiDb[i].load (std::memory_order_relaxed) / 100.0f;
            if (auto h = d.hit[i].load (std::memory_order_relaxed)) hit = h;
            any = true;
        }
        const float x = juce::jlimit (a.getX(), a.getRight(), a.getX() + (float) (((double) k * perCol - firstExact) / perCol) + 0.5f);
        if (! any) { closeSegment(); gainStarted = false; continue; }   // gap: break the lines
        anyData = true;
        auto topOf = [&] (float lin) { return yOfDb (juce::Decibels::gainToDecibels (juce::jmax (lin, 1.0e-5f), -100.0f), true); };
        segOut.push_back ({ x, topOf (outPk) });
        segIn.push_back ({ x, topOf (inPk) });
        if (hit != 0) marks.push_back ({ x, hit, gDb });

        // Volume curve in its own lane under the screen: up = louder, down = softer (±24 dB).
        const auto lane = gainLane();
        const float gy = lane.getCentreY() - juce::jlimit (-24.0f, 24.0f, gDb) / 24.0f * lane.getHeight() * 0.5f;
        if (! gainStarted) { gainLine.startNewSubPath (x, gy); gainStarted = true; anyGain = true; }
        else gainLine.lineTo (x, gy);
    }
    closeSegment();

    {
        g.saveState();
        g.reduceClipRegion (a.toNearestInt().expanded (0, 4));
        // See-through body: faint in the middle, brighter towards the edges (where the peaks are).
        juce::ColourGradient body (Gold::wave.withAlpha (0.55f), 0.0f, a.getY(), Gold::wave.withAlpha (0.55f), 0.0f, a.getBottom(), false);
        body.addColour (0.5, Gold::wave.withAlpha (0.10f));
        body.addColour (0.3, Gold::wave.withAlpha (0.28f));
        body.addColour (0.7, Gold::wave.withAlpha (0.28f));
        g.setGradientFill (body);
        g.fillPath (outShape);
        Gold::drawGlowPath (g, outEdge, Gold::wave, 1.3f);
        g.setColour (Gold::ice.withAlpha (0.45f));
        g.strokePath (inEdge, juce::PathStrokeType (0.9f));
        g.restoreState();
    }

    // Volume lane.
    {
        const auto lane = gainLane();
        g.setColour (Gold::ice.withAlpha (0.12f));
        g.drawHorizontalLine ((int) lane.getCentreY(), lane.getX(), lane.getRight());
        g.setFont (plain (9.5f));
        g.setColour (Gold::textDim);
        g.drawText ("+24", juce::Rectangle<float> (lane.getRight() + 4.0f, lane.getY() - 5.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("0", juce::Rectangle<float> (lane.getRight() + 4.0f, lane.getCentreY() - 5.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
        g.drawText ("-24", juce::Rectangle<float> (lane.getRight() + 4.0f, lane.getBottom() - 5.0f, 30.0f, 10.0f), juce::Justification::centredLeft, false);
        g.setFont (bold (10.0f, 0.12f));
        g.drawText ("VOLUMEN QUE RECIBE CADA GOLPE", juce::Rectangle<float> (lane.getX(), lane.getY() - 13.0f, 300.0f, 12.0f),
                    juce::Justification::centredLeft, false);
        if (anyGain)
        {
            g.setColour (Gold::text.withAlpha (0.85f));
            g.strokePath (gainLine, juce::PathStrokeType (1.5f));
        }
    }

    // Lines.
    const bool isAuto = proc.apvts.getRawParameterValue ("auto")->load() > 0.5f;
    auto line = [&] (const char* id, juce::Colour col, const juce::String& label, bool dashed)
    {
        auto* prm = proc.apvts.getParameter (id);
        float db = prm->convertFrom0to1 (prm->getValue());
        if (isAuto && juce::String (id) == "nivel") db = proc.getEngine().targetNowDb.load();
        for (bool top : { true, false })
        {
            const float y = yOfDb (db, top);
            g.setColour (col);
            if (dashed)
            {
                const float dashes[] = { 6.0f, 5.0f };
                g.drawDashedLine ({ a.getX(), y, a.getRight(), y }, dashes, 2, 1.5f);
            }
            else g.fillRect (a.getX(), y - 0.75f, a.getWidth(), 1.5f);
        }
        g.setFont (bold (11.0f, 0.1f));
        const float y = yOfDb (db, true);
        g.drawText (label + " " + juce::String (db, 1) + " dB",
                    juce::Rectangle<float> (a.getX() + 6.0f, y - 16.0f, 200.0f, 14.0f), juce::Justification::centredLeft, false);
    };
    line ("umbral", Gold::pink, "UMBRAL", true);
    line ("nivel", Gold::green, isAuto ? "NIVEL AUTO" : "NIVEL", false);

    // A mark on every hit: yellow triangle + the volume it got; grey = left alone.
    g.setFont (bold (10.0f));
    float lastTextX = -1000.0f;
    for (auto& m : marks)
    {
        const bool leveled = m.kind == (std::uint8_t) DrumLevelEngine::HitKind::leveled;
        juce::Path tri;
        const float ty = full.getY() + 6.0f;
        tri.addTriangle (m.x - 5.0f, ty, m.x + 5.0f, ty, m.x, ty + 8.0f);
        g.setColour (leveled ? Gold::cyan : Gold::textDim);
        g.fillPath (tri);
        if (leveled && m.x - lastTextX > 34.0f)
        {
            g.setColour (Gold::text);
            g.drawText ((m.gainDb >= 0 ? "+" : "") + juce::String (m.gainDb, 1),
                        juce::Rectangle<float> (m.x + 5.0f, ty - 2.0f, 40.0f, 12.0f), juce::Justification::centredLeft, false);
            lastTextX = m.x;
        }
    }

    // Play line: where Ableton is.
    {
        const float px = xOfBlock (playBlkExact);
        const auto lane = gainLane();
        if (px >= a.getX() - 3.0f && px <= a.getRight() + 3.0f)
        {
        g.setColour (Gold::cyan.withAlpha (0.25f));
        g.fillRect (px - 2.5f, a.getY(), 5.0f, lane.getBottom() - a.getY());
        g.setColour (Gold::ice);
        g.fillRect (px - 0.75f, a.getY(), 1.5f, lane.getBottom() - a.getY());
        }
    }

    if (! anyData)
    {
        g.setColour (Gold::textDim);
        g.setFont (bold (16.0f, 0.1f));
        g.drawText (juce::String::fromUTF8 ("DALE PLAY: AQUÍ VES CADA GOLPE NIVELADO"), a, juce::Justification::centred, false);
    }
}

//==============================================================================
DragTile::DragTile (DrumLevelProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Arrastra esto a una pista de audio de Ableton y suéltalo en el compás 1: "
                                        "es la batería nivelada ya grabada en un WAV. Clic: la muestra en Finder."));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragTile::update()
{
    const bool r = proc.getStage() == DrumLevelProcessor::Stage::ready && proc.getExportFile().existsAsFile();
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
    g.drawText (ready ? juce::String::fromUTF8 ("ARRASTRA LA BATERÍA") : juce::String::fromUTF8 ("BATERÍA NIVELADA"),
                r.removeFromTop (r.getHeight() * 0.55f), juce::Justification::bottomLeft, false);
    g.setFont (font (10.5f));
    g.setColour (c.withAlpha (0.75f));
    g.drawText (ready ? "a tu proyecto (WAV)" : "aparece al capturar", r, juce::Justification::topLeft, false);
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
void IconButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto b = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = isEnabled();
    g.setColour (glass.withAlpha (down ? 0.95f : 0.7f));
    g.fillPath (chamfered (b, 6.0f));
    g.setColour ((on ? (highlighted ? cyan : line.brighter (0.4f)) : line).withAlpha (on ? 1.0f : 0.5f));
    g.strokePath (chamfered (b, 6.0f), juce::PathStrokeType (1.0f));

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

//==============================================================================
DrumLevelPanel::DrumLevelPanel (DrumLevelProcessor& p)
    : proc (p), screen (p), dragTile (p),
      level (p, "nivel", "NIVEL", juce::String::fromUTF8 ("Solo con NIVEL AUTO apagado: adónde llega cada golpe (pico)."), green),
      threshold (p, "umbral", "UMBRAL", juce::String::fromUTF8 ("Los golpes más suaves que esta línea (ghost notes, sangrado de otros tambores) no se tocan. Súbelo si quieres que las ghost notes se queden suaves."), pink),
      amount (p, "cuanto", juce::String::fromUTF8 ("CUÁNTO"), juce::String::fromUTF8 ("100 %: todos los golpes exactamente iguales. Menos: se emparejan solo un poco y queda algo de la dinámica."), cyan),
      range (p, "rango", "RANGO", juce::String::fromUTF8 ("Lo máximo que se le sube o se le baja a un golpe."), blue)
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    undoButton.setTooltip (juce::String::fromUTF8 ("Deshacer el último cambio (Cmd+Z)"));
    redoButton.setTooltip (juce::String::fromUTF8 ("Rehacer (Cmd+Shift+Z)"));
    undoButton.onClick = [this] { proc.undoManager.undo(); timerCallback(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); timerCallback(); };

    captureButton.setColour (juce::TextButton::buttonOnColourId, cyan);
    clearButton.setColour (juce::TextButton::buttonOnColourId, blue);
    captureButton.setTooltip (juce::String::fromUTF8 ("Pulsa CAPTURAR y dale PLAY: graba la batería nivelada. "
                                                      "Al dar STOP queda lista para arrastrarla a tu proyecto. También funciona con Freeze."));
    clearButton.setTooltip (juce::String::fromUTF8 ("Borra la captura para empezar de nuevo."));
    captureButton.onClick = [this]
    {
        const auto st = proc.getStage();
        if (st == DrumLevelProcessor::Stage::armed || st == DrumLevelProcessor::Stage::capturing) proc.stopCapture();
        else proc.startCapture();
        timerCallback();
    };
    clearButton.onClick = [this] { proc.clearCapture(); timerCallback(); };

    autoToggle.setTooltip (juce::String::fromUTF8 ("Encendido: los golpes suaves suben hasta el nivel de los golpes fuertes, "
                                                   "y los fuertes casi no se tocan. Apagado: todos los golpes van a la perilla NIVEL."));
    autoToggle.onClick = [this] { proc.undoManager.beginNewTransaction(); };
    autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "auto", autoToggle);
    compare.setTooltip (juce::String::fromUTF8 ("Escucha la batería sin nivelar (mismo retardo) para comparar."));
    compare.onClick = [this] { proc.undoManager.beginNewTransaction(); };
    compareAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "comparar", compare);

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &undoButton, &redoButton, &captureButton, &clearButton, &compare, &autoToggle,
             &level, &threshold, &amount, &range })
        addAndMakeVisible (c);

    help.setContent (drumLevelHelp(), cyan);
    addAndMakeVisible (help);
    setWantsKeyboardFocus (true);
    setSize (DrumLevelEditor::baseWidth, DrumLevelEditor::baseHeight);
    timerCallback();
    startTimerHz (60);
}

void DrumLevelPanel::resized()
{
    undoButton.setBounds (604, 30, 42, 34);
    redoButton.setBounds (652, 30, 42, 34);
    screen.setBounds (36, 128, 928, 304);

    captureButton.setBounds (44, 498, 128, 40);
    clearButton.setBounds (180, 498, 128, 40);

    level.setBounds (350, 486, 94, 140);
    threshold.setBounds (446, 486, 94, 140);
    amount.setBounds (542, 486, 94, 140);
    range.setBounds (638, 486, 94, 140);

    autoToggle.setBounds (766, 488, 196, 26);
    compare.setBounds (766, 520, 196, 26);
    dragTile.setBounds (764, 560, 196, 62);
    // Help hotspot over "DRUM LEVEL" (drawn in paint), stopping before DESHACER (x 604).
    help.setBounds (186, 18, juce::jmin (juce::roundToInt (lach::textWidth (wide (28.0f, 0.16f), "DRUM LEVEL")) + 22, 414), 36);
    help.setBadgeSize (14.0f);
}

juce::String DrumLevelPanel::statusText() const
{
    using S = DrumLevelProcessor::Stage;
    if (proc.getLastError().isNotEmpty()) return proc.getLastError();
    switch (proc.getStage())
    {
        case S::idle:      return juce::String::fromUTF8 ("PULSA CAPTURAR Y DALE PLAY");
        case S::armed:     return juce::String::fromUTF8 ("LISTO: DALE PLAY EN ABLETON");
        case S::capturing: return juce::String::fromUTF8 ("GRABANDO… ") + juce::String (proc.getCapturedSeconds(), 1) + " s  (STOP para terminar)";
        case S::finishing: return juce::String::fromUTF8 ("GUARDANDO EL WAV…");
        case S::ready:     return juce::String::fromUTF8 ("LISTO: ARRASTRA LA BATERÍA →");
    }
    return {};
}

void DrumLevelPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();

    // Dark mustard background with a soft yellow glow and a fine grid (LACH Background's look, in yellow).
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (cyan.withAlpha (0.13f), b.getCentreX(), 260.0f,
                                             cyan.withAlpha (0.0f), b.getCentreX() + 540.0f, 260.0f, true));
    g.fillRect (b);
    drawGrid (g, b, 20.0f, 0.025f);

    // Header: LACH logo top-left, then the plugin's name.
    g.setOpacity (1.0f);
    if (brandLogo.isValid())
        g.drawImage (brandLogo, juce::Rectangle<float> (24, 15, 136, 48),
                     juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize);
    g.setColour (line);
    g.fillRect (174.0f, 20.0f, 1.0f, 44.0f);
    g.setColour (text);
    g.setFont (wide (28.0f, 0.16f));
    g.drawText ("DRUM LEVEL", juce::Rectangle<float> (190, 18, 380, 36), juce::Justification::centredLeft, false);
    g.setColour (cyan);
    g.setFont (wide (10.5f, 0.35f));
    g.drawText (juce::String::fromUTF8 ("NIVELADOR DE BATERÍA GOLPE A GOLPE"), juce::Rectangle<float> (192, 54, 400, 16),
                juce::Justification::centredLeft, false);

    // HUD line under the header.
    {
        juce::Path hud;
        hud.startNewSubPath (24.0f, 88.0f);
        hud.lineTo (380.0f, 88.0f);
        hud.lineTo (392.0f, 82.0f);
        hud.lineTo (b.getRight() - 300.0f, 82.0f);
        hud.lineTo (b.getRight() - 288.0f, 88.0f);
        hud.lineTo (b.getRight() - 24.0f, 88.0f);
        g.setColour (line);
        g.strokePath (hud, juce::PathStrokeType (1.0f));
        for (int i = 0; i < 12; ++i)
        {
            g.setColour (cyan.withAlpha (i % 4 == 0 ? 0.8f : 0.3f));
            g.fillRect (404.0f + (float) i * 8.0f, 78.0f, 4.0f, 2.0f);
        }
    }

    drawOutputMeter (g);

    // Panels.
    const auto st = proc.getStage();
    drawPanel (g, { 24, 100, 952, 346 }, "GOLPES", cyan);
    g.setColour (text);
    g.setFont (font (12.5f));
    g.drawText (readout, juce::Rectangle<float> (250, 108, 506, 20), juce::Justification::centredRight, false);

    // Song position (bar · beat), like LACH Background.
    {
        const juce::Rectangle<float> box (770, 100, 192, 32);
        g.setColour (bgBottom.withAlpha (0.8f));
        g.fillPath (chamfered (box, 6.0f));
        g.setColour (proc.isHostPlaying() ? cyan.withAlpha (0.8f) : line);
        g.strokePath (chamfered (box, 6.0f), juce::PathStrokeType (1.0f));
        g.setColour (textDim);
        g.setFont (wide (8.5f, 0.3f));
        g.drawText (juce::String::fromUTF8 ("COMPÁS"), box.withTrimmedLeft (10.0f), juce::Justification::centredLeft, false);
        g.setColour (text);
        g.setFont (mono (19.0f));
        g.drawText (barText, box.withTrimmedRight (12.0f), juce::Justification::centredRight, false);
    }

    const bool rec = st == DrumLevelProcessor::Stage::capturing || st == DrumLevelProcessor::Stage::armed;
    drawPanel (g, { 24, 458, 300, 184 }, "CAPTURA", rec ? alert : cyan);
    drawPanel (g, { 336, 458, 404, 184 }, "NIVELADO", cyan);
    drawPanel (g, { 752, 458, 224, 184 }, "SALIDA", blue);

    // Status box.
    const juce::Rectangle<float> box (44, 552, 264, 66);
    g.setColour (bgBottom.withAlpha (0.8f));
    g.fillPath (chamfered (box, 8.0f));
    g.setColour (line);
    g.strokePath (chamfered (box, 8.0f), juce::PathStrokeType (1.0f));
    g.setColour (textDim);
    g.setFont (wide (8.5f, 0.35f));
    g.drawText ("ESTADO", box.getX() + 14, box.getY() + 8, 100, 12, juce::Justification::centredLeft, false);
    g.setColour (rec ? alert.interpolatedWith (ice, 0.2f) : cyan);
    g.setFont (mono (12.0f));
    g.drawFittedText (status, juce::Rectangle<int> ((int) box.getX() + 14, (int) box.getY() + 24, (int) box.getWidth() - 24, 36),
                      juce::Justification::centredLeft, 2);
}

void DrumLevelPanel::drawOutputMeter (juce::Graphics& g)
{
    const auto box = meterArea.toFloat();
    g.setColour (glass.withAlpha (0.75f));
    g.fillPath (chamfered (box, 7.0f));
    g.setColour ((shownClip ? alert : line).withAlpha (0.9f));
    g.strokePath (chamfered (box, 7.0f), juce::PathStrokeType (1.0f));

    g.setColour (textDim);
    g.setFont (wide (8.5f, 0.3f));
    g.drawText ("NIVEL DE SALIDA", box.getX() + 12, box.getY() + 7, 110, 12, juce::Justification::centredLeft, false);
    const float peakDb = juce::Decibels::gainToDecibels (juce::jmax (meterL, meterR), -60.0f);
    g.setColour (meterColour (peakDb));
    g.setFont (mono (11.0f));
    g.drawText (peakDb <= -59.9f ? juce::String ("-inf") : (peakDb > 0.0f ? "+" : "") + juce::String (peakDb, 1),
                box.getRight() - 104, box.getY() + 6, 52, 14, juce::Justification::centredRight, false);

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

    // CLIP light: stays on after the output goes over 0 dB, until you click it.
    const auto led = juce::Rectangle<float> (box.getRight() - 42, box.getY() + 25, 32, 22);
    g.setColour (shownClip ? alert : alert.withAlpha (0.12f));
    g.fillRoundedRectangle (led, 3.0f);
    if (shownClip)
    {
        g.setColour (alert.withAlpha (0.35f));
        g.drawRoundedRectangle (led.expanded (2.0f), 4.0f, 2.0f);
    }
    g.setColour (shownClip ? juce::Colours::white : alert.withAlpha (0.6f));
    g.setFont (wide (8.5f, 0.15f));
    g.drawText ("CLIP", led, juce::Justification::centred, false);
}

void DrumLevelPanel::mouseDown (const juce::MouseEvent& e)
{
    if (meterArea.contains (e.getPosition()))
    {
        proc.resetClip();
        timerCallback();
    }
}

bool DrumLevelPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        timerCallback();
        return true;
    }
    return false;
}

void DrumLevelPanel::timerCallback()
{
    if (screen.update()) screen.repaint();
    dragTile.update();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());

    // Meter: instant rise, smooth fall.
    const float l = proc.getOutputLevel (0), r = proc.getOutputLevel (1);
    const float nl = l >= meterL ? l : meterL * 0.82f, nr = r >= meterR ? r : meterR * 0.82f;
    if (std::abs (nl - meterL) > 1.0e-4f || std::abs (nr - meterR) > 1.0e-4f || proc.hasClipped() != shownClip)
    {
        meterL = nl; meterR = nr; shownClip = proc.hasClipped();
        repaint (meterArea);
    }

    using S = DrumLevelProcessor::Stage;
    const auto st = proc.getStage();
    captureButton.setButtonText (st == S::armed || st == S::capturing ? "PARAR" : "CAPTURAR");
    captureButton.setEnabled (st != S::finishing);
    clearButton.setEnabled (st == S::ready || st == S::idle);
    const auto s = statusText();
    if (s != status || st != shownStage) { status = s; shownStage = st; repaint (24, 458, 300, 184); }

    auto& e = proc.getEngine();
    juce::String t;
    const int leveled = e.hitsLeveled.load(), ignored = e.hitsIgnored.load();
    if (leveled + ignored == 0)
        t = juce::String::fromUTF8 ("Esperando golpes…");
    else
    {
        const float g = e.lastGainDb.load();
        t << juce::String::fromUTF8 ("Último golpe ") << juce::String (e.lastHitDb.load(), 1) << " dB"
          << juce::String::fromUTF8 ("  →  ") << (g >= 0 ? "+" : "") << juce::String (g, 1) << " dB"
          << "     Nivelados " << leveled << "   Dejados igual " << ignored;
    }
    if (proc.apvts.getRawParameterValue ("comparar")->load() > 0.5f)
        t << juce::String::fromUTF8 ("     (ORIGINAL)");
    if (t != readout) { readout = t; repaint (240, 104, 560, 26); }

    int bar = 0, beat = 0;
    juce::String bt = proc.getBarBeat (bar, beat) ? juce::String (bar) + juce::String::fromUTF8 (" · ") + juce::String (beat)
                                                   : juce::String ("--");
    if (bt != barText || proc.isHostPlaying() != shownPlaying)
    {
        barText = bt; shownPlaying = proc.isHostPlaying();
        repaint (764, 96, 204, 40);
    }

    const bool isAuto = proc.apvts.getRawParameterValue ("auto")->load() > 0.5f;
    level.setEnabled (! isAuto);
    level.setAlpha (isAuto ? 0.35f : 1.0f);
}

//==============================================================================
DrumLevelEditor::DrumLevelEditor (DrumLevelProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    panel.setLookAndFeel (&look);
    addAndMakeVisible (panel);

    // Resizable by dragging the corner (50-200 %). The interface is scaled with a transform,
    // so the layout never changes and there is no extra CPU cost while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

DrumLevelEditor::~DrumLevelEditor()
{
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void DrumLevelEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
