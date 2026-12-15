#include "PluginEditor.h"
#include "BinaryData.h"

using namespace Console;

namespace
{
    juce::String timeString (double seconds, bool tenths = false)
    {
        const double s = juce::jmax (0.0, seconds);
        const int m = (int) (s / 60.0);
        const double rest = s - m * 60.0;
        if (tenths) return juce::String (m) + ":" + juce::String (rest, 1).paddedLeft ('0', 4);
        return juce::String (m) + ":" + juce::String ((int) rest).paddedLeft ('0', 2);
    }

    float peakHeight (float linear) // 0..1 on a 60 dB scale
    {
        if (linear <= 1.0e-6f) return 0.0f;
        return juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (linear) + 60.0f) / 60.0f);
    }

    const juce::Colour silentGrey (0xff5b6066);
    const juce::Colour bleedTint (0xffe0a24a);   // small marks only: why a part is silent
    const juce::Colour handTint (0xfff4f1e8);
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

void LabelledKnob::resized() { slider.setBounds (getLocalBounds().withTrimmedTop (20)); }

void LabelledKnob::paint (juce::Graphics& g)
{
    g.setFont (wide (11.5f, 0.2f));
    g.setColour (cream);
    g.drawFittedText (title, getLocalBounds().removeFromTop (18), juce::Justification::centred, 1, 0.7f);
}

//==============================================================================
CleanScreen::CleanScreen (CleanProcessor& p) : proc (p)
{
    // (no tooltip over the waves: it hides what you are looking at)
}

juce::Rectangle<float> CleanScreen::lanesArea() const
{
    return getLocalBounds().toFloat().reduced (8.0f, 0.0f).withTrimmedTop (rulerHeight + 4.0f).withTrimmedBottom (legendHeight);
}

float CleanScreen::laneHeight() const
{
    const int n = juce::jmax (1, proc.getNumTracks());
    return n == 1 ? lanesArea().getHeight() : juce::jlimit (46.0f, 130.0f, lanesArea().getHeight() / (float) n);
}

juce::Rectangle<float> CleanScreen::laneBounds (int track) const
{
    const auto a = lanesArea();
    return { a.getX(), a.getY() + track * laneHeight() - scrollY, a.getWidth(), laneHeight() };
}

int CleanScreen::trackAt (float y) const
{
    const auto a = lanesArea();
    if (y < a.getY() || y > a.getBottom()) return -1;
    const int t = (int) std::floor ((y - a.getY() + scrollY) / laneHeight());
    return t >= 0 && t < proc.getNumTracks() ? t : -1;
}

double CleanScreen::totalSeconds() const { return juce::jmax (1.0, proc.getLongestSeconds()); }

void CleanScreen::clampView()
{
    const double total = totalSeconds();
    viewLen = juce::jlimit (juce::jmin (total, 0.25), total, viewLen);
    viewStart = juce::jlimit (0.0, juce::jmax (0.0, total - viewLen), viewStart);
    const float maxScroll = juce::jmax (0.0f, laneHeight() * proc.getNumTracks() - lanesArea().getHeight());
    scrollY = juce::jlimit (0.0f, maxScroll, scrollY);
}

double CleanScreen::secondsAt (float x) const
{
    const auto a = lanesArea().withTrimmedLeft (namesWidth);
    return viewStart + viewLen * (double) (x - a.getX()) / (double) a.getWidth();
}

float CleanScreen::xOf (double seconds) const
{
    const auto a = lanesArea().withTrimmedLeft (namesWidth);
    return a.getX() + (float) ((seconds - viewStart) / viewLen) * a.getWidth();
}

bool CleanScreen::audibleAt (int track, double seconds) const
{
    if (track < 0 || track >= proc.getNumTracks()) return false;
    const auto& t = proc.getTrack (track);
    const auto& g = t.result.gain;
    if (g.empty()) return false;
    const int f = (int) std::floor (seconds / t.frameSeconds());
    return f >= 0 && f < (int) g.size() && g[(size_t) f] > 0.0f;
}

double CleanScreen::edgeNear (int track, float x, bool& leftAudible, bool& rightAudible) const
{
    if (track < 0 || track >= proc.getNumTracks()) return -1.0;
    const auto& t = proc.getTrack (track);
    const auto& g = t.result.gain;
    if (g.empty()) return -1.0;
    const double fs = t.frameSeconds();
    const int n = (int) g.size();
    const int f0 = juce::jmax (1, (int) std::floor (secondsAt (x - 6.0f) / fs));
    const int f1 = juce::jmin (n - 1, (int) std::ceil (secondsAt (x + 6.0f) / fs));
    double best = -1.0;
    float bestD = 7.0f;
    for (int f = f0; f <= f1; ++f)
    {
        const bool a = g[(size_t) f - 1] > 0.0f, b = g[(size_t) f] > 0.0f;
        if (a == b) continue;
        const float d = std::abs (xOf (f * fs) - x);
        if (d < bestD) { bestD = d; best = f * fs; leftAudible = a; rightAudible = b; }
    }
    return best;
}

void CleanScreen::tick()
{
    const int gen = proc.getGeneration();
    const double pv = proc.getPreviewSeconds();
    if (gen != shownGen)
    {
        // A new track (or its length just became known after the analysis): show all of it.
        const double longest = proc.getLongestSeconds();
        if (shownGen < 0 || longest != shownLongest || viewLen > totalSeconds() || viewStart + viewLen > totalSeconds() + 0.001)
        {
            viewStart = 0.0;
            viewLen = totalSeconds();
            shownLongest = longest;
        }
        shownGen = gen;
        clampView();
        repaint();
    }
    if (pv != shownPreview) { shownPreview = pv; repaint(); }
    const double ph = playheadSeconds();
    if (ph != shownPlayhead)
    {
        shownPlayhead = ph;
        // While the song plays, the screen follows the line (like the other LACH plugins).
        if (ph >= 0.0 && proc.getSongPosition().playing && drag == Drag::none
            && (ph > viewStart + viewLen * 0.92 || ph < viewStart))
        {
            viewStart = ph - viewLen * 0.08;
            clampView();
        }
        repaint();
    }
    if (proc.getCaptureState() != CleanProcessor::Capture::off) repaint();
}

juce::String CleanScreen::hint() const
{
    if (drag == Drag::edge) return juce::String::fromUTF8 ("MOVIENDO EL BORDE");
    if (drag == Drag::threshold || hoverThreshold)
        return juce::String::fromUTF8 ("UMBRAL: lo que pase por encima de la línea amarilla suena  ·  arrástrala arriba (limpia más) o abajo");
    if (drag == Drag::piece && pieceDecided) return pieceKeep ? "SUENA" : "SILENCIO";
    if (hasSelection())
        return juce::String::fromUTF8 ("SECCIÓN ") + juce::String (selEnd - selStart, 2) + juce::String::fromUTF8 (" s  ·  arrástrala ARRIBA: suena  ·  ABAJO: silencio");
    if (hoverEdge >= 0.0) return juce::String::fromUTF8 ("arrastra el borde para moverlo");
    return {};
}

void CleanScreen::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (screen);
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.0f);

    const int n = proc.getNumTracks();
    const auto cap = proc.getCaptureState();
    if (cap != CleanProcessor::Capture::off)
    {
        paintCapture (g, b);
        return;
    }
    if (n == 0)
    {
        g.setFont (wide (17.0f, 0.18f));
        g.setColour (amber);
        g.drawText (juce::String::fromUTF8 ("ARRASTRA AQUÍ LA PISTA   ·   O CAPTÚRALA CON PLAY"), b.withTrimmedBottom (70.0f), juce::Justification::centred, false);
        g.setFont (font (13.0f));
        g.setColour (textDim);
        g.drawText (juce::String::fromUTF8 ("Arrastrar: consolida la pista desde el compás 1 (Cmd+J), suelta el clip aquí y dale PLAY: suena limpia."),
                    b.withTrimmedTop (0.0f), juce::Justification::centred, false);
        g.drawText (juce::String::fromUTF8 ("Capturar (sirve en cualquier programa): pulsa CAPTURAR, pon el cursor al inicio, dale PLAY y STOP al final."),
                    b.withTrimmedTop (44.0f), juce::Justification::centred, false);
        g.drawText (juce::String::fromUTF8 ("La línea amarilla es el UMBRAL: lo que pase por encima suena. Arrástrala o usa la perilla."),
                    b.withTrimmedTop (88.0f), juce::Justification::centred, false);
        return;
    }

    // Ruler with the time and the hint for what the mouse is doing.
    auto ruler = b.reduced (8.0f, 0.0f).withHeight (rulerHeight).withTrimmedLeft (namesWidth);
    {
        const double pxPerSec = ruler.getWidth() / viewLen;
        g.setFont (mono (10.0f));
        const double spb = secondsPerBar();
        if (spb > 0.0)
        {
            // Bars (compases), as in the DAW: a number every few bars, a small tick on each.
            int every = 1;
            for (int k : { 1, 2, 4, 8, 16, 32, 64 }) { every = k; if (k * spb * pxPerSec >= 44.0) break; }
            const double one = barOneOnTrack();
            const int first = juce::jmax (1, (int) std::floor ((viewStart - one) / spb) + 1);
            for (int bar = first; one + (bar - 1) * spb <= viewStart + viewLen; ++bar)
            {
                const float x = xOf (one + (bar - 1) * spb);
                if (x < ruler.getX()) continue;
                const bool labelled = ((bar - 1) % every) == 0;
                g.setColour (textDim.withAlpha (labelled ? 0.6f : 0.25f));
                g.fillRect (x, ruler.getBottom() - (labelled ? 8.0f : 4.0f), 1.0f, labelled ? 8.0f : 4.0f);
                if (labelled && x + 24.0f < ruler.getRight())
                {
                    g.setColour (textDim.withAlpha (0.85f));
                    g.drawText (juce::String (bar), juce::Rectangle<float> (x + 3.0f, ruler.getY() + 4.0f, 40.0f, 14.0f), juce::Justification::centredLeft, false);
                }
            }
        }
        else
        {
            double step = 0.1;
            for (double s : { 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0 })
                if (s * pxPerSec >= 70.0) { step = s; break; } else step = s;
            for (double t = std::ceil (viewStart / step) * step; t <= viewStart + viewLen; t += step)
            {
                const float x = xOf (t);
                g.setColour (textDim.withAlpha (0.5f));
                g.fillRect (x, ruler.getBottom() - 6.0f, 1.0f, 6.0f);
                g.setColour (textDim.withAlpha (0.8f));
                g.drawText (timeString (t, step < 1.0), juce::Rectangle<float> (x + 3.0f, ruler.getY() + 4.0f, 60.0f, 14.0f), juce::Justification::centredLeft, false);
            }
        }
        if (n == 1)
        {
            const auto& t = proc.getTrack (0);
            juce::String info;
            if (! t.analysed) info = juce::String::fromUTF8 ("analizando...");
            else if (t.failed) info = juce::String::fromUTF8 ("no pude leerla");
            else
            {
                info = juce::String (t.result.pieces) + (t.result.pieces == 1 ? " parte" : " partes");
            }
            g.setFont (wide (11.0f, 0.06f));
            const float nw = juce::jmin (220.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), t.name) + 4.0f);
            g.setFont (font (10.5f));
            const float iw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), info + "   ");
            auto box = ruler.withTrimmedBottom (9.0f).removeFromRight (nw + iw + 22.0f);
            g.setColour (screen);
            g.fillRect (box);
            box = box.withTrimmedRight (6.0f);
            g.setFont (wide (11.0f, 0.06f));
            g.setColour (cream);
            g.drawFittedText (t.name, box.removeFromRight (nw).toNearestInt(), juce::Justification::centredRight, 1, 0.8f);
            g.setFont (font (10.5f));
            g.setColour (t.analysed && ! t.failed ? textDim : amber);
            g.drawText (info + "   ", box, juce::Justification::centredRight, false);
        }
    }
    g.setColour (edge.brighter (0.3f));
    g.fillRect (b.getX() + 8.0f, ruler.getBottom() + 1.0f, b.getWidth() - 16.0f, 1.0f);

    const auto area = lanesArea();
    g.saveState();
    g.reduceClipRegion (area.toNearestInt());
    for (int t = 0; t < n; ++t)
    {
        const auto r = laneBounds (t);
        if (r.getBottom() < area.getY() || r.getY() > area.getBottom()) continue;
        paintLane (g, t, r);
    }
    g.restoreState();

    // Preview cursor.
    const double pv = proc.getPreviewSeconds();
    if (pv >= viewStart && pv <= viewStart + viewLen)
    {
        g.setColour (cream);
        g.fillRect (xOf (pv) - 0.5f, area.getY(), 1.5f, area.getHeight());
    }
    // The song's position: a line that follows PLAY, with the bar and the time on top.
    const double ph = playheadSeconds();
    if (ph >= viewStart && ph <= viewStart + viewLen)
    {
        const float x = xOf (ph);
        const juce::Colour lineCol (0xffff7a59);
        g.setColour (lineCol.withAlpha (0.25f));
        g.fillRect (x - 2.0f, area.getY(), 5.0f, area.getHeight());
        g.setColour (lineCol);
        g.fillRect (x - 0.75f, area.getY(), 1.5f, area.getHeight());
        juce::Path tri;
        tri.addTriangle (x - 6.0f, area.getY() - 9.0f, x + 6.0f, area.getY() - 9.0f, x, area.getY() - 1.0f);
        g.fillPath (tri);
        juce::String where;
        const double spb = secondsPerBar();
        if (spb > 0.0)
        {
            const double bars = (ph - barOneOnTrack()) / spb;
            const auto sp = proc.getSongPosition();
            const int bar = (int) std::floor (bars) + 1;
            const int beat = (int) std::floor ((bars - std::floor (bars)) * sp.num) + 1;
            where = juce::String::fromUTF8 ("COMPÁS ") + juce::String (bar) + "." + juce::String (beat) + "  ";
        }
        where << timeString (ph - barOneOnTrack(), true);
        g.setFont (wide (10.0f, 0.08f));
        const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), where) + 14.0f;
        auto pill = juce::Rectangle<float> (juce::jlimit (area.getX(), area.getRight() - w, x + 6.0f), area.getY() + 4.0f, w, 17.0f);
        g.setColour (screen.withAlpha (0.9f));
        g.fillRoundedRectangle (pill, 3.0f);
        g.setColour (lineCol);
        g.drawRoundedRectangle (pill, 3.0f, 1.0f);
        g.drawText (where, pill, juce::Justification::centred, false);
    }

    // Bottom strip: what the mouse is doing (left) and the colours (right).
    {
        auto strip = b.reduced (14.0f, 0.0f).withTop (b.getBottom() - legendHeight).withTrimmedBottom (4.0f);
        const auto h = hint();
        g.setFont (wide (10.5f, 0.12f));
        g.setColour (amber);
        g.drawText (h.isNotEmpty() ? h : juce::String::fromUTF8 ("arrastra de lado = escoger sección  ·  doble clic = cambiar  ·  Cmd+clic = escuchar"),
                    strip.withTrimmedLeft (namesWidth - 6.0f), juce::Justification::centredLeft, false);
        auto lg = strip;
        g.setFont (font (10.5f));
        auto item = [&] (juce::Colour c, const juce::String& text)
        {
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 24.0f;
            auto r = lg.removeFromRight (w);
            g.setColour (c);
            g.fillRoundedRectangle (r.getX(), r.getCentreY() - 4.0f, 8.0f, 8.0f, 2.0f);
            g.setColour (textDim);
            g.drawText (text, r.withTrimmedLeft (12.0f), juce::Justification::centredLeft, false);
        };
        item (handTint, "a mano");
        item (silentGrey, "silencio");
        item (amber, "suena");
    }

    // Lanes scroll bar when there are more tracks than fit.
    const float full = laneHeight() * n;
    if (full > area.getHeight() + 1.0f)
    {
        const float h = area.getHeight() * area.getHeight() / full;
        const float y = area.getY() + (area.getHeight() - h) * scrollY / (full - area.getHeight());
        g.setColour (cream.withAlpha (0.25f));
        g.fillRoundedRectangle (b.getRight() - 6.0f, y, 3.0f, h, 1.5f);
    }
}

void CleanScreen::paintCapture (juce::Graphics& g, juce::Rectangle<float> b)
{
    const auto cap = proc.getCaptureState();
    const double secs = proc.getCapturedSeconds();
    auto top = b.reduced (16.0f, 0.0f).withHeight (rulerHeight + 4.0f);
    g.setFont (wide (12.0f, 0.14f));
    if (cap == CleanProcessor::Capture::armed)
    {
        g.setColour (amber);
        g.drawText (juce::String::fromUTF8 ("LISTO PARA CAPTURAR · DALE PLAY A LA CANCIÓN (STOP AL FINAL)"), b, juce::Justification::centred, false);
        return;
    }
    const bool blink = (juce::Time::getMillisecondCounter() / 500) % 2 == 0;
    g.setColour (rec.withAlpha (cap == CleanProcessor::Capture::capturing && blink ? 1.0f : 0.4f));
    g.fillEllipse (top.getX(), top.getCentreY() - 5.0f, 10.0f, 10.0f);
    g.setColour (cream);
    g.drawText (cap == CleanProcessor::Capture::finishing ? juce::String::fromUTF8 ("GUARDANDO LA CAPTURA...")
                                                          : "CAPTURANDO " + timeString (secs) + juce::String::fromUTF8 ("   ·   DALE STOP AL FINAL"),
                top.withTrimmedLeft (18.0f), juce::Justification::centredLeft, false);
    // The wave as it comes in, over at least 20 seconds.
    auto w = b.reduced (16.0f, 0.0f).withTrimmedTop (rulerHeight + 10.0f).withTrimmedBottom (legendHeight);
    const int frames = proc.getLiveFrames();
    const double fps = 1.0 / LevelEngine::hopSeconds;
    const int span = juce::jmax (frames, (int) (20.0 * fps));
    const int cols = (int) w.getWidth();
    const float mid = w.getCentreY(), half = w.getHeight() * 0.5f - 4.0f;
    juce::Path p;
    std::vector<float> h ((size_t) cols, 0.0f);
    for (int c = 0; c < cols; ++c)
    {
        const int f0 = (int) ((double) span * c / cols), f1 = juce::jmax (f0 + 1, (int) ((double) span * (c + 1) / cols));
        float pk = 0.0f;
        for (int f = f0; f < juce::jmin (f1, frames); ++f) pk = juce::jmax (pk, LevelEngine::decodePeak (proc.getLivePeak (f)));
        h[(size_t) c] = peakHeight (pk) * half;
    }
    p.startNewSubPath (w.getX(), mid);
    for (int c = 0; c < cols; ++c) p.lineTo (w.getX() + c, mid - h[(size_t) c]);
    for (int c = cols - 1; c >= 0; --c) p.lineTo (w.getX() + c, mid + h[(size_t) c]);
    p.closeSubPath();
    g.setColour (amber.withAlpha (0.75f));
    g.fillPath (p);
}

void CleanScreen::paintLane (juce::Graphics& g, int ti, juce::Rectangle<float> r)
{
    const auto& t = proc.getTrack (ti);
    auto names = r.removeFromLeft (namesWidth);
    const bool odd = (ti % 2) == 1;
    g.setColour (juce::Colours::white.withAlpha (odd ? 0.025f : 0.0f));
    g.fillRect (r);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRect (r.getX() - namesWidth, r.getBottom() - 1.0f, r.getWidth() + namesWidth, 1.0f);

    // Name column (only when several tracks are shown).
    if (namesWidth > 0.0f)
    {
        auto nr = names.reduced (8.0f, 4.0f);
        g.setColour (hoverTrack == ti ? cream : cream.withAlpha (0.92f));
        g.setFont (wide (11.5f, 0.06f));
        g.drawFittedText (t.name, nr.removeFromTop (juce::jmin (18.0f, nr.getHeight() * 0.5f)).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        g.setFont (font (10.5f));
        juce::String info;
        if (! t.analysed) info = juce::String::fromUTF8 ("analizando...");
        else if (t.failed) info = juce::String::fromUTF8 ("no pude leerla");
        else
        {
            info = juce::String (t.result.pieces) + (t.result.pieces == 1 ? " parte" : " partes");
            if (t.result.bleeds > 0) info << juce::String::fromUTF8 (" · fuga ") << t.result.bleeds;
            if (t.result.breaths > 0) info << juce::String::fromUTF8 (" · resp. ") << t.result.breaths;
        }
        g.setColour (t.analysed && ! t.failed ? textDim : amber);
        g.drawFittedText (info, nr.removeFromTop (16.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        if (t.exported.existsAsFile() && proc.isExportCurrent() && nr.getHeight() >= 12.0f)
        {
            g.setColour (amber.withAlpha (0.85f));
            g.setFont (font (10.0f));
            g.drawText (juce::String::fromUTF8 ("↧ arrastra esta pista"), nr.removeFromTop (14.0f), juce::Justification::centredLeft, false);
        }
        g.setColour (edge.brighter (0.4f));
        g.fillRect (names.getRight() - 1.0f, names.getY() + 4.0f, 1.0f, names.getHeight() - 8.0f);
    }

    if (! t.analysed || t.failed || t.analysis.peak.empty())
    {
        if (! t.analysed)
        {
            g.setColour (amber.withAlpha (0.25f + 0.2f * (float) std::sin (juce::Time::getMillisecondCounter() * 0.006)));
            g.fillRect (r.reduced (0.0f, r.getHeight() * 0.45f));
        }
        return;
    }

    const auto& a = t.analysis;
    const auto& res = t.result;
    const int nf = (int) a.peak.size();
    const double fs = t.frameSeconds();
    const float mid = r.getCentreY(), half = r.getHeight() * 0.5f - 5.0f;
    const int cols = juce::jmax (1, (int) r.getWidth());

    // Background: a light mint wash where it sounds, darker where it is silenced.
    std::vector<float> hOn ((size_t) cols, 0.0f), hOff ((size_t) cols, 0.0f);
    std::vector<std::uint8_t> mark ((size_t) cols, 0); // why it is silent: 1 bleed, 2 breath, 3 by hand
    std::vector<std::uint8_t> on ((size_t) cols, 0), hand ((size_t) cols, 0);
    for (int c = 0; c < cols; ++c)
    {
        const double s0 = viewStart + viewLen * c / cols, s1 = viewStart + viewLen * (c + 1) / cols;
        const int f0 = (int) std::floor (s0 / fs), f1 = juce::jmax (f0 + 1, (int) std::floor (s1 / fs));
        float po = 0.0f, pf = 0.0f;
        int audible = 0, total = 0;
        for (int f = juce::jmax (0, f0); f < juce::jmin (nf, f1); ++f)
        {
            const float pk = LevelEngine::decodePeak (a.peak[(size_t) f]);
            const float gn = f < (int) res.gain.size() ? res.gain[(size_t) f] : 1.0f;
            const auto st = f < (int) res.state.size() ? res.state[(size_t) f] : CleanEngine::sound;
            ++total;
            if (gn > 0.0f) { ++audible; po = juce::jmax (po, pk * gn); }
            else pf = juce::jmax (pf, pk);
            if (st == CleanEngine::bleed) mark[(size_t) c] = 1;
            else if (st == CleanEngine::breath && mark[(size_t) c] == 0) mark[(size_t) c] = 2;
            if (st == CleanEngine::userCut || st == CleanEngine::userKeep) hand[(size_t) c] = 1;
        }
        on[(size_t) c] = total > 0 && audible * 2 >= total ? 1 : 0;
        hOn[(size_t) c] = peakHeight (po) * half;
        hOff[(size_t) c] = peakHeight (pf) * half;
    }

    // Washes.
    for (int c = 0; c < cols;)
    {
        int e = c;
        while (e < cols && on[(size_t) e] == on[(size_t) c]) ++e;
        g.setColour (on[(size_t) c] ? amber.withAlpha (0.07f) : juce::Colours::black.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (r.getX() + c, r.getY(), (float) (e - c), r.getHeight() - 1.0f));
        c = e;
    }

    auto shape = [&] (const std::vector<float>& h)
    {
        juce::Path p;
        bool open = false;
        int startC = 0;
        auto close = [&] (int endC)
        {
            for (int k = endC; k >= startC; --k) p.lineTo (r.getX() + k + 0.5f, mid + h[(size_t) k]);
            p.closeSubPath();
        };
        for (int c = 0; c < cols; ++c)
        {
            const bool has = h[(size_t) c] > 0.2f;
            if (has && ! open) { p.startNewSubPath (r.getX() + c + 0.5f, mid - h[(size_t) c]); open = true; startC = c; }
            else if (has) p.lineTo (r.getX() + c + 0.5f, mid - h[(size_t) c]);
            else if (open) { close (c - 1); open = false; }
        }
        if (open) close (cols - 1);
        return p;
    };
    g.setColour (silentGrey.withAlpha (0.75f));
    g.fillPath (shape (hOff));
    {
        auto p = shape (hOn);
        g.setGradientFill (juce::ColourGradient (amber.brighter (0.25f), 0, mid - half, amber.darker (0.35f), 0, mid, true));
        g.fillPath (p);
    }
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRect (r.getX(), mid - 0.5f, r.getWidth(), 1.0f);

    // Why it is silent / edited by hand: thin marks along the bottom.
    for (int c = 0; c < cols; ++c)
    {
        if (mark[(size_t) c] == 1) { g.setColour (bleedTint); g.fillRect (r.getX() + c, r.getBottom() - 4.0f, 1.0f, 3.0f); }
        else if (mark[(size_t) c] == 2) { g.setColour (air); g.fillRect (r.getX() + c, r.getBottom() - 4.0f, 1.0f, 3.0f); }
        if (hand[(size_t) c]) { g.setColour (handTint.withAlpha (0.8f)); g.fillRect (r.getX() + c, r.getY() + 1.0f, 1.0f, 2.0f); }
    }

    // Loudness (thin line) and the UMBRAL line on the same scale: where the line of the
    // sound goes over the UMBRAL line, it sounds.
    if (res.openDb > -119.0f && a.loud.size() == a.peak.size())
    {
        juce::Path lp;
        for (int c = 0; c < cols; ++c)
        {
            const double s0 = viewStart + viewLen * c / cols, s1 = viewStart + viewLen * (c + 1) / cols;
            const int f0 = (int) std::floor (s0 / fs), f1 = juce::jmax (f0 + 1, (int) std::floor (s1 / fs));
            float mx = -200.0f;
            for (int f = juce::jmax (0, f0); f < juce::jmin (nf, f1); ++f) mx = juce::jmax (mx, a.loud[(size_t) f]);
            const float y = mid - peakHeight (std::pow (10.0f, mx / 20.0f)) * half;
            if (c == 0) lp.startNewSubPath (r.getX(), y); else lp.lineTo (r.getX() + c, y);
        }
        g.setColour (cream.withAlpha (0.45f));
        g.strokePath (lp, juce::PathStrokeType (1.0f));

        const float off = thresholdOffset (ti, r);
        const juce::Colour lineCol (0xffffd23f);
        const bool hot = hoverThreshold || drag == Drag::threshold;
        for (float y : { mid - off, mid + off })
        {
            juce::Path line, dashed;
            line.startNewSubPath (r.getX(), y);
            line.lineTo (r.getRight(), y);
            const float dashes[] = { 7.0f, 4.0f };
            juce::PathStrokeType (hot ? 2.0f : 1.4f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (lineCol.withAlpha (hot ? 1.0f : 0.85f));
            g.fillPath (dashed);
        }
        const auto label = "UMBRAL " + juce::String (res.openDb, 1) + " dB";
        g.setFont (wide (10.5f, 0.1f));
        const float lw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 14.0f;
        auto box = juce::Rectangle<float> (r.getX() + 8.0f, mid - off - 20.0f, lw, 16.0f);
        g.setColour (screen.withAlpha (0.85f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (lineCol);
        g.drawText (label, box, juce::Justification::centred, false);
    }

    // Borders of each sounding piece.
    for (int c = 1; c < cols; ++c)
        if (on[(size_t) c] != on[(size_t) c - 1])
        {
            g.setColour (amber.withAlpha (0.55f));
            g.fillRect (r.getX() + c - 0.5f, r.getY() + 3.0f, 1.0f, r.getHeight() - 7.0f);
        }
    if (hoverTrack == ti && hoverEdge >= 0.0 && drag == Drag::none)
    {
        g.setColour (cream);
        g.fillRect (xOf (hoverEdge) - 1.0f, r.getY() + 2.0f, 2.0f, r.getHeight() - 5.0f);
    }

    // The piece picked by hand.
    if (selTrack == ti && selEnd > selStart)
    {
        const float x0 = xOf (selStart), x1 = xOf (selEnd);
        g.setColour (cream.withAlpha (0.13f));
        g.fillRect (juce::Rectangle<float> (x0, r.getY() + 1.0f, juce::jmax (1.0f, x1 - x0), r.getHeight() - 3.0f));
        g.setColour (cream.withAlpha (0.8f));
        g.drawRect (juce::Rectangle<float> (x0, r.getY() + 1.0f, juce::jmax (1.0f, x1 - x0), r.getHeight() - 3.0f), 1.0f);
    }
}

//==============================================================================
double CleanScreen::secondsPerBar() const
{
    const auto sp = proc.getSongPosition();
    if (sp.bpm <= 1.0) return 0.0;
    return 60.0 / sp.bpm * sp.num * 4.0 / sp.den;
}

double CleanScreen::barOneOnTrack() const
{
    // Bar 1 is the start of the song; a capture starts somewhere in it.
    if (proc.getNumTracks() != 1) return 0.0;
    const auto sp = proc.getSongPosition();
    return -(double) proc.getTrack (0).origin / juce::jmax (1.0, sp.rate);
}

double CleanScreen::playheadSeconds() const
{
    if (proc.getNumTracks() != 1) return -1.0;
    const auto sp = proc.getSongPosition();
    const double t = (double) (sp.samples - proc.getTrack (0).origin) / juce::jmax (1.0, sp.rate);
    return t >= 0.0 && t <= totalSeconds() ? t : -1.0;
}

float CleanScreen::thresholdOffset (int track, juce::Rectangle<float> lane) const
{
    const auto& res = proc.getTrack (track).result;
    const float half = lane.getHeight() * 0.5f - 5.0f;
    return peakHeight (std::pow (10.0f, res.openDb / 20.0f)) * half;
}

bool CleanScreen::nearThreshold (float y) const
{
    if (proc.getNumTracks() != 1 || ! proc.getTrack (0).analysed || proc.getTrack (0).result.gain.empty()) return false;
    const auto r = laneBounds (0);
    const float off = thresholdOffset (0, r);
    return std::abs (y - (r.getCentreY() - off)) < 6.0f || std::abs (y - (r.getCentreY() + off)) < 6.0f;
}

void CleanScreen::setThresholdFromY (float y)
{
    const auto r = laneBounds (0);
    const float half = r.getHeight() * 0.5f - 5.0f;
    const float h = juce::jlimit (0.0f, 1.0f, std::abs (y - r.getCentreY()) / juce::jmax (1.0f, half));
    const float db = h * 60.0f - 60.0f;                 // same 60 dB scale as the wave
    const float rel = db - proc.getTrack (0).result.autoDb;
    if (auto* prm = proc.apvts.getParameter ("umbral"))
        prm->setValueNotifyingHost (prm->convertTo0to1 (juce::jlimit (-30.0f, 30.0f, rel)));
}

void CleanScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d)
{
    if (proc.getNumTracks() == 0) return;
    if (e.position.x < lanesArea().getX() + namesWidth || e.mods.isAltDown())
    {
        // Over the names (or Alt + wheel): up and down through the tracks.
        scrollY -= d.deltaY * (d.isSmooth ? 300.0f : 120.0f);
    }
    else if (std::abs (d.deltaX) > std::abs (d.deltaY) || e.mods.isShiftDown())
    {
        const float dx = std::abs (d.deltaX) > std::abs (d.deltaY) ? d.deltaX : d.deltaY;
        viewStart -= (d.isSmooth ? dx : (dx > 0 ? 0.15f : -0.15f)) * viewLen * (d.isSmooth ? 0.5 : 1.0);
    }
    else if (std::abs (d.deltaY) > 0.0f)
    {
        const double at = secondsAt (e.position.x);
        // LEO: wheel forward = zoom out. A mouse wheel moves one fixed step per click.
        const double factor = d.isSmooth ? std::exp (d.deltaY * 1.2) : (d.deltaY > 0 ? 1.3 : 1.0 / 1.3);
        const double newLen = viewLen * factor;
        viewStart = at - (at - viewStart) * (newLen / viewLen);
        viewLen = newLen;
    }
    clampView();
    repaint();
}

void CleanScreen::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    const double at = secondsAt (e.position.x);
    const double newLen = viewLen / juce::jmax (0.1f, scale);
    viewStart = at - (at - viewStart) * (newLen / viewLen);
    viewLen = newLen;
    clampView();
    repaint();
}

void CleanScreen::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    moved = false;
    pressX = e.position.x;
    pressY = e.position.y;
    overrideIndex = -1;
    const int t = trackAt (e.position.y);
    dragTrack = t;
    if (t < 0) return;
    const bool inNames = e.position.x < lanesArea().getX() + namesWidth;
    const double at = secondsAt (e.position.x);

    if (inNames)
    {
        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, juce::String::fromUTF8 ("Quitar esta pista"));
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, t] (int r)
            {
                if (r == 1) { proc.removeTrack (t); selTrack = -1; repaint(); }
            });
            return;
        }
        drag = Drag::nameDrag;
        return;
    }
    if (e.mods.isCommandDown())
    {
        if (proc.isPreviewing()) proc.stopPreview();
        else proc.startPreview (juce::jmax (0.0, at));
        return;
    }
    if (e.mods.isPopupMenu())
    {
        proc.beginEdit();
        if (! proc.removeOverridesAt (t, at)) proc.cancelEdit();
        repaint();
        return;
    }
    if (e.mods.isShiftDown()) { drag = Drag::pan; panAnchor = viewStart; return; }
    if (nearThreshold (e.position.y))
    {
        drag = Drag::threshold;
        if (auto* prm = proc.apvts.getParameter ("umbral")) prm->beginChangeGesture();
        return;
    }

    bool la = false, ra = false;
    const double edgeT = edgeNear (t, e.position.x, la, ra);
    if (edgeT >= 0.0 && ! (selTrack == t && at > selStart && at < selEnd))
    {
        drag = Drag::edge;
        edgeSeconds = edgeT;
        edgeLeftAudible = la;
        edgeRightAudible = ra;
        return;
    }
    if (selTrack == t && at >= selStart && at <= selEnd)
    {
        drag = Drag::piece;
        pieceDecided = false;
        return;
    }
    drag = Drag::select;
    anchorSeconds = at;
}

void CleanScreen::mouseDrag (const juce::MouseEvent& e)
{
    const float dx = e.position.x - pressX, dy = e.position.y - pressY;
    if (! moved && std::abs (dx) < 4.0f && std::abs (dy) < 4.0f) return;
    moved = true;
    const double total = totalSeconds();
    const double at = juce::jlimit (0.0, total, secondsAt (e.position.x));
    switch (drag)
    {
        case Drag::pan:
        {
            const auto a = lanesArea().withTrimmedLeft (namesWidth);
            viewStart = panAnchor - viewLen * dx / a.getWidth();
            clampView();
            break;
        }
        case Drag::select:
            selTrack = dragTrack;
            selStart = juce::jmin (anchorSeconds, at);
            selEnd = juce::jmax (anchorSeconds, at);
            break;
        case Drag::piece:
        {
            // A piece already picked: the first clear move decides. Up/down = sounds/silence,
            // sideways = pick a new piece instead.
            if (! pieceDecided)
            {
                if (std::abs (dx) > std::abs (dy) && std::abs (dx) > 6.0f)
                {
                    drag = Drag::select;
                    anchorSeconds = secondsAt (pressX);
                    selTrack = dragTrack;
                    selStart = juce::jmin (anchorSeconds, at);
                    selEnd = juce::jmax (anchorSeconds, at);
                    break;
                }
                if (std::abs (dy) < 10.0f) break;
                pieceDecided = true;
                pieceKeep = dy < 0.0f;
                proc.beginEdit();
                overrideIndex = proc.addOverride (selTrack, selStart, selEnd, pieceKeep);
            }
            else
            {
                const bool keep = dy < 0.0f;
                if (keep != pieceKeep && std::abs (dy) > 10.0f)
                {
                    pieceKeep = keep;
                    proc.updateOverride (selTrack, overrideIndex, selStart, selEnd, pieceKeep);
                }
            }
            break;
        }
        case Drag::edge:
        {
            // Dragging the border: what was on the far side spreads to where the mouse is.
            double a0 = edgeSeconds, a1 = at;
            bool keep = edgeLeftAudible;
            if (at < edgeSeconds) { a0 = at; a1 = edgeSeconds; keep = edgeRightAudible; }
            if (overrideIndex < 0)
            {
                proc.beginEdit();
                overrideIndex = proc.addOverride (dragTrack, a0, a1, keep);
            }
            else
                proc.updateOverride (dragTrack, overrideIndex, a0, a1, keep);
            break;
        }
        case Drag::nameDrag:
        {
            if (dragTrack >= 0 && proc.isExportCurrent())
            {
                const auto f = proc.getTrack (dragTrack).exported;
                drag = Drag::none;
                if (f.existsAsFile())
                    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
            }
            break;
        }
        case Drag::threshold:
            setThresholdFromY (e.position.y);
            break;
        case Drag::none: break;
    }
    repaint();
}

void CleanScreen::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::threshold)
        if (auto* prm = proc.apvts.getParameter ("umbral")) prm->endChangeGesture();
    if (! moved && (drag == Drag::select || drag == Drag::piece || drag == Drag::edge))
        selTrack = -1; // a plain click lets go of the piece
    if (drag == Drag::piece && pieceDecided) selTrack = -1;
    if (drag == Drag::select && selEnd - selStart < 0.005) selTrack = -1;
    drag = Drag::none;
    overrideIndex = -1;
    mouseMove (e);
    repaint();
}

void CleanScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.y < lanesArea().getY()) { showAll(); return; }
    const int t = trackAt (e.position.y);
    if (t < 0 || e.position.x < lanesArea().getX() + namesWidth) return;
    proc.beginEdit();
    proc.toggleRunAt (t, secondsAt (e.position.x));
    selTrack = -1;
    repaint();
}

void CleanScreen::mouseMove (const juce::MouseEvent& e)
{
    const int t = trackAt (e.position.y);
    double edgeT = -1.0;
    bool la = false, ra = false;
    if (t >= 0 && e.position.x >= lanesArea().getX() + namesWidth)
        edgeT = edgeNear (t, e.position.x, la, ra);
    const bool thr = t >= 0 && nearThreshold (e.position.y);
    if (thr) edgeT = -1.0;
    if (t != hoverTrack || edgeT != hoverEdge || thr != hoverThreshold)
    {
        hoverTrack = t;
        hoverEdge = edgeT;
        hoverThreshold = thr;
        repaint();
    }
    setMouseCursor (thr ? juce::MouseCursor::UpDownResizeCursor
                        : edgeT >= 0.0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void CleanScreen::mouseExit (const juce::MouseEvent&)
{
    hoverTrack = -1;
    hoverEdge = -1.0;
    repaint();
}

bool CleanScreen::applyToSelection (bool keep)
{
    if (! hasSelection()) return false;
    proc.beginEdit();
    proc.addOverride (selTrack, selStart, selEnd, keep);
    selTrack = -1;
    repaint();
    return true;
}

//==============================================================================
DragTile::DragTile (CleanProcessor& p) : proc (p)
{
    setTooltip (juce::String::fromUTF8 ("Arrastra esto a una pista de Ableton y suéltalo en el compás 1: es tu pista limpia en WAV (32 bits, mismo largo que el original). Clic: abre la carpeta."));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragTile::update()
{
    const bool r = proc.isExportCurrent() && ! proc.getExportedFiles().isEmpty();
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
    g.drawText (ready ? "ARRASTRA" : "LIMPIA", r.removeFromTop (r.getHeight() * 0.55f), juce::Justification::bottomLeft, false);
    g.setFont (font (10.5f));
    g.setColour (c.withAlpha (0.75f));
    g.drawText (ready ? "a Ableton (WAV)" : juce::String::fromUTF8 ("sale al EXPORTAR"), r, juce::Justification::topLeft, false);
}

void DragTile::mouseDown (const juce::MouseEvent&) { dragged = false; }

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! ready || dragged || e.getDistanceFromDragStart() < 6) return;
    dragged = true;
    juce::DragAndDropContainer::performExternalDragDropOfFiles (proc.getExportedFiles(), false, this);
}

void DragTile::mouseUp (const juce::MouseEvent&)
{
    if (! dragged && proc.getExportFolder().isDirectory()) proc.getExportFolder().revealToUser();
}

//==============================================================================
OutputMeter::OutputMeter (CleanProcessor& p) : proc (p)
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
CleanPanel::CleanPanel (CleanProcessor& p)
    : proc (p), screen (p), dragTile (p), meter (p),
      threshold (p.apvts, "umbral", "UMBRAL",
                 juce::String::fromUTF8 ("Mueve la línea amarilla de la pantalla: lo que pase por encima suena. 0 dB: automático (justo encima del ruido de la pista). "
                                         "Derecha: limpia más. Izquierda: deja pasar cosas más suaves."),
                 knobGreen),
      pre (p.apvts, "antes", "ANTES",
           juce::String::fromUTF8 ("Margen antes de cada entrada, para no cortar el ataque ni el aire antes de la nota. 30-60 ms va bien casi siempre."),
           knobGreen),
      tail (p.apvts, "cola", "COLA",
            juce::String::fromUTF8 ("Cuánto espera después de que la nota se apaga sola (la caída natural siempre se respeta) antes de cerrar con un fade suave."),
            knobGreen),
      join (p.apvts, "unir", "UNIR",
            juce::String::fromUTF8 ("Las pausas más cortas que esto se dejan como están, para no picar las frases. Más alto: menos cortes."),
            knobGreen)
{
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    captureButton.setTooltip (juce::String::fromUTF8 ("Para cualquier programa (Ableton, Logic...): pulsa CAPTURAR, pon el cursor al inicio de la canción, dale PLAY y STOP al final. "
                                                      "La pista suena igual mientras graba. Después se limpia sola cada vez que le das PLAY."));
    captureButton.onClick = [this]
    {
        if (proc.getCaptureState() == CleanProcessor::Capture::off) proc.startCapture();
        else proc.stopCapture();
        screen.clearSelection();
        timerCallback();
    };
    listen.setTooltip (juce::String::fromUTF8 ("Encendido: la pista suena limpia al darle PLAY. Apágalo para escuchar el original y comparar."));
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "listen", listen);
    loadButton.setTooltip (juce::String::fromUTF8 ("Elige el audio de la pista (consolídalo antes desde el compás 1 con Cmd+J). También puedes arrastrarlo a la pantalla."));
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 ("Elige la pista"),
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.caf");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
                              {
                                  juce::StringArray paths;
                                  for (auto& f : fc.getResults()) paths.add (f.getFullPathName());
                                  proc.addFiles (paths);
                                  timerCallback();
                              });
    };
    clearButton.setTooltip (juce::String::fromUTF8 ("Quita la pista de la pantalla (tu archivo no se toca)."));
    clearButton.onClick = [this] { proc.clearAll(); screen.clearSelection(); timerCallback(); };
    exportButton.setTooltip (juce::String::fromUTF8 ("Escribe la pista limpia en un WAV nuevo (mismo largo, misma calidad), en Música/LACH Clean. Tu original no se toca."));
    exportButton.setColour (juce::TextButton::buttonOnColourId, knobRed);
    exportButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff0d1f19));
    exportButton.onClick = [this] { proc.exportAll(); timerCallback(); };
    undoButton.setTooltip (juce::String::fromUTF8 ("Deshace el último cambio (perillas y cambios a mano). Cmd+Z"));
    redoButton.setTooltip (juce::String::fromUTF8 ("Vuelve a hacer lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undo(); timerCallback(); };
    redoButton.onClick = [this] { proc.redo(); timerCallback(); };

    setWantsKeyboardFocus (true);
    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &screen, &dragTile, &meter, &captureButton, &listen, &loadButton, &clearButton, &exportButton, &undoButton, &redoButton,
             &threshold, &pre, &tail, &join })
        addAndMakeVisible (c);
    help.setContent (cleanHelp(), amber);
    addAndMakeVisible (help);
    setSize (CleanEditor::baseWidth, CleanEditor::baseHeight);
    startTimerHz (30);
}

juce::String CleanPanel::statusText() const
{
    const int n = proc.getNumTracks();
    switch (proc.getCaptureState())
    {
        case CleanProcessor::Capture::armed:     return juce::String::fromUTF8 ("LISTO · DALE PLAY");
        case CleanProcessor::Capture::capturing: return juce::String::fromUTF8 ("CAPTURANDO · STOP AL FINAL");
        case CleanProcessor::Capture::finishing: return juce::String::fromUTF8 ("GUARDANDO...");
        case CleanProcessor::Capture::off: break;
    }
    if (n == 0) return juce::String::fromUTF8 ("ARRASTRA O CAPTURA LA PISTA");
    if (proc.isExporting())
        return "EXPORTANDO " + juce::String (juce::roundToInt (proc.getExportProgress() * 100.0f)) + " %...";
    if (proc.isAnalysing())
    {
        int done = 0;
        for (int i = 0; i < n; ++i) done += proc.getTrack (i).analysed ? 1 : 0;
        return n == 1 ? juce::String ("ANALIZANDO...") : "ANALIZANDO " + juce::String (done) + " DE " + juce::String (n) + "...";
    }
    if (proc.isPreviewing()) return juce::String::fromUTF8 ("ESCUCHANDO · CMD+CLIC PARA PARAR");
    if (proc.isCleaningLive()) return juce::String::fromUTF8 ("LIMPIA EN VIVO · DALE PLAY");
    if (proc.isExportCurrent()) return juce::String::fromUTF8 ("LISTO · ARRASTRA LA PISTA A ABLETON");
    return juce::String::fromUTF8 ("REVISA Y DALE EXPORTAR");
}

void CleanPanel::timerCallback()
{
    screen.tick();
    dragTile.update();
    if (meter.update()) meter.repaint();
    const auto cap = proc.getCaptureState();
    const bool recording = cap == CleanProcessor::Capture::armed || cap == CleanProcessor::Capture::capturing;
    captureButton.setButtonText (recording ? "DETENER" : "CAPTURAR");
    captureButton.setColour (juce::TextButton::buttonOnColourId, rec);
    captureButton.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    captureButton.setToggleState (recording, juce::dontSendNotification);
    captureButton.setEnabled (cap != CleanProcessor::Capture::finishing);
    loadButton.setEnabled (cap == CleanProcessor::Capture::off);
    undoButton.setEnabled (proc.canUndo());
    redoButton.setEnabled (proc.canRedo());
    clearButton.setEnabled (proc.getNumTracks() > 0);
    exportButton.setEnabled (proc.getNumTracks() > 0 && ! proc.isAnalysing() && ! proc.isExporting());
    exportButton.setToggleState (proc.getNumTracks() > 0 && ! proc.isAnalysing() && ! proc.isExportCurrent(), juce::dontSendNotification);
    const auto s = statusText();
    if (s != shownStatus) { shownStatus = s; repaint (860, 546, 330, 30); }
}

void CleanPanel::resized()
{
    meter.setBounds (890, 18, 290, 44);
    undoButton.setBounds (600, 26, 104, 30);
    redoButton.setBounds (710, 26, 104, 30);
    screen.setBounds (20, 76, 1160, 452);
    LabelledKnob* knobs[] = { &threshold, &pre, &tail, &join };
    for (int i = 0; i < 4; ++i) knobs[i]->setBounds (46 + i * 146, 576, 120, 124);
    captureButton.setBounds (656, 582, 156, 40);
    loadButton.setBounds (818, 582, 172, 40);
    clearButton.setBounds (996, 582, 168, 40);
    exportButton.setBounds (656, 638, 156, 52);
    dragTile.setBounds (818, 638, 146, 52);
    listen.setBounds (970, 650, 206, 28);

    // Help hotspot over "CLEAN" (drawn in paint, right after the LACH logo).
    float x = 28.0f;
    if (brandLogo.isValid())
        x += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 16.0f;
    const float w = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.12f), "CLEAN");
    help.setBounds (juce::Rectangle<float> (x - 4.0f, 19.0f, w + 24.0f, 36.0f).toNearestInt());
    help.setBadgeSize (14.0f);
}

void CleanPanel::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setGradientFill (juce::ColourGradient (bgTop, 0, 0, bgBottom, 0, b.getBottom(), false));
    g.fillAll();
    g.drawImageAt (enamel (getWidth(), getHeight()), 0, 0);
    drawScrews (g, b);

    // Header: LACH logo small at the top left with the name; meter at the top right.
    float x = 28.0f;
    if (brandLogo.isValid())
    {
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 24.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
        g.setColour (edge.brighter (0.4f));
        g.fillRect (x - 8.0f, 23.0f, 1.0f, 28.0f);
    }
    g.setFont (wide (24.0f, 0.12f));
    const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), "CLEAN");
    g.setColour (juce::Colours::white);
    g.drawText ("CLEAN", juce::Rectangle<float> (x, 17.0f, w + 8.0f, 40.0f), juce::Justification::centredLeft, false);

    {
        juce::Path sp;
        sp.addRoundedRectangle (screen.getBounds().toFloat(), 10.0f);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 16, { 0, 7 }).drawForPath (g, sp);
    }
    drawPanel (g, { 20.0f, 544.0f, 610.0f, 162.0f }, "LIMPIEZA");
    drawPanel (g, { 640.0f, 544.0f, 540.0f, 162.0f }, "PISTA");

    g.setFont (wide (10.0f, 0.1f));
    g.setColour (proc.isExportCurrent() ? amber : cream.withAlpha (0.8f));
    g.drawFittedText (shownStatus, juce::Rectangle<int> (880, 548, 292, 22), juce::Justification::centredRight, 1, 0.7f);
}

bool CleanPanel::keyPressed (const juce::KeyPress& k)
{
    const auto m = k.getModifiers();
    if (k.getKeyCode() == 'Z' && m.isCommandDown())
    {
        if (m.isShiftDown()) proc.redo(); else proc.undo();
        timerCallback();
        return true;
    }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) return screen.applyToSelection (false);
    if (k == juce::KeyPress::returnKey) return screen.applyToSelection (true);
    if (k == juce::KeyPress::escapeKey) { screen.clearSelection(); return true; }
    return false;
}

bool CleanPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (CleanProcessor::isAudioFile (f)) return true;
    return false;
}

void CleanPanel::fileDragEnter (const juce::StringArray&, int, int) { dragHover = true; repaint(); }
void CleanPanel::fileDragExit (const juce::StringArray&) { dragHover = false; repaint(); }

void CleanPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    proc.addFiles (files);
    timerCallback();
    repaint();
}

void CleanPanel::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover) return;
    const auto r = screen.getBounds().toFloat().reduced (6.0f);
    g.setColour (juce::Colour (0xd00b0d0f));
    g.fillRoundedRectangle (r, 8.0f);
    juce::Path outline, dashed;
    outline.addRoundedRectangle (r.reduced (8.0f), 8.0f);
    const float dashes[] = { 8.0f, 6.0f };
    juce::PathStrokeType (2.0f).createDashedStroke (dashed, outline, dashes, 2);
    g.setColour (amber);
    g.fillPath (dashed);
    g.setFont (wide (18.0f, 0.2f));
    g.drawText (juce::String::fromUTF8 ("SUELTA LA PISTA AQUÍ"), r, juce::Justification::centred, false);
}

//==============================================================================
CleanEditor::CleanEditor (CleanProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    // Resizable by dragging the corner: the whole interface is scaled as one picture, so the
    // layout never changes and it costs no CPU while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2,
                                         (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

CleanEditor::~CleanEditor() { setLookAndFeel (nullptr); }

void CleanEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
