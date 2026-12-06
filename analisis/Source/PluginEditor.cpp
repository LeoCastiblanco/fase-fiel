#include "PluginEditor.h"
#include "BinaryData.h"
#include "PluginList.h"

namespace lab
{
    juce::Colour bandColour (int b)
    {
        static const juce::uint32 c[numBands] { 0xffb5482f, 0xffd9822b, 0xffd6a92e, 0xff6fa443, 0xff3f8fb0, 0xff8a6fd1 };
        return juce::Colour (c[juce::jlimit (0, numBands - 1, b)]);
    }

    juce::Font font (float size, bool bold)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }
}

namespace
{
    juce::String u (const char* s) { return juce::String::fromUTF8 (s); }

    juce::String dbText (float v, int decimals = 1)
    {
        if (std::abs (v) < 0.05f && decimals == 1) v = 0.0f;
        return (v > 0.0f ? "+" : (v == 0.0f ? juce::String::fromUTF8 ("±") : juce::String())) + juce::String (v, decimals) + " dB";
    }

    juce::String hzText (float hz)
    {
        return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz < 10000.0f ? 1 : 0).replace (".0", "") + "k"
                             : juce::String (juce::roundToInt (hz));
    }

    float meterPos (float linear) // 0..1 on a 60 dB scale
    {
        if (linear <= 1.0e-6f) return 0.0f;
        return juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (linear) + 60.0f) / 60.0f);
    }
}

//==============================================================================
LabLook::LabLook()
{
    setColour (juce::PopupMenu::backgroundColourId, lab::card);
    setColour (juce::PopupMenu::textColourId, lab::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, lab::accent.withAlpha (0.85f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, lab::dim);
    setColour (juce::TooltipWindow::backgroundColourId, lab::paper);
    setColour (juce::TooltipWindow::textColourId, lab::paperInk);
    setColour (juce::TooltipWindow::outlineColourId, lab::paperInk.withAlpha (0.4f));
    setColour (juce::Slider::textBoxTextColourId, lab::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::textColourOffId, lab::text);
    setColour (juce::TextButton::textColourOnId, lab::frame);
    setColour (juce::ResizableWindow::backgroundColourId, lab::frame);
}

void LabLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool primary = b.getProperties()["primary"];
    const bool on = b.getToggleState();
    juce::Colour fill = primary ? lab::accent : (on ? lab::paper : lab::card.brighter (0.06f));
    if (! b.isEnabled()) fill = fill.withMultipliedSaturation (0.2f).withMultipliedBrightness (0.6f);
    else if (down) fill = fill.darker (0.2f);
    else if (over) fill = fill.brighter (0.1f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (primary || on ? fill.darker (0.3f) : lab::edge.brighter (0.25f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

void LabLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool primary = b.getProperties()["primary"];
    const bool on = b.getToggleState();
    auto col = primary ? juce::Colours::white : (on ? lab::paperInk : lab::text);
    if (! b.isEnabled()) col = col.withAlpha (0.4f);
    g.setColour (col);
    g.setFont (lab::font (primary ? 15.0f : 13.0f, true));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

void LabLook::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromLeft (34.0f).withSizeKeepingCentre (30.0f, 16.0f);
    const bool on = b.getToggleState();
    g.setColour (on ? lab::accent : lab::edge);
    g.fillRoundedRectangle (sw, 8.0f);
    g.setColour (on ? juce::Colours::white : lab::dim.brighter (over ? 0.3f : 0.0f));
    const float k = on ? sw.getRight() - 14.0f : sw.getX() + 2.0f;
    g.fillEllipse (k, sw.getY() + 2.0f, 12.0f, 12.0f);
    g.setColour (on ? lab::text : lab::dim);
    g.setFont (lab::font (12.5f, true));
    g.drawText (b.getButtonText(), r.withTrimmedLeft (6.0f), juce::Justification::centredLeft, true);
}

void LabLook::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                juce::Slider::SliderStyle, juce::Slider&)
{
    auto track = juce::Rectangle<float> ((float) x, y + h * 0.5f - 2.0f, (float) w, 4.0f);
    g.setColour (lab::edge);
    g.fillRoundedRectangle (track, 2.0f);
    g.setColour (lab::accent);
    g.fillRoundedRectangle (track.withRight (pos), 2.0f);
    g.setColour (lab::paper);
    g.fillEllipse (pos - 7.0f, y + h * 0.5f - 7.0f, 14.0f, 14.0f);
}

//==============================================================================
juce::Rectangle<float> GraphView::plotArea() const
{
    return getLocalBounds().toFloat().reduced (12.0f).withTrimmedLeft (34.0f).withTrimmedBottom (26.0f);
}

float GraphView::xOfHz (float hz) const
{
    const auto a = plotArea();
    return a.getX() + a.getWidth() * std::log (hz / 20.0f) / std::log (1000.0f);
}

float GraphView::hzOfX (float x) const
{
    const auto a = plotArea();
    return 20.0f * std::pow (1000.0f, (x - a.getX()) / a.getWidth());
}

float GraphView::freqRange() const
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (size_t i = 0; i < res.magDb[c].size(); ++i)
            if (res.freqs[i] < res.sampleRate * 0.5) m = std::max (m, std::abs (res.magDb[c][i]));
    for (float r : { 3.0f, 6.0f, 12.0f, 24.0f, 48.0f })
        if (m * 1.15f <= r) return r;
    return 60.0f; // deep cuts just run off the bottom
}

void GraphView::paintFrequencyGrid (juce::Graphics& g, juce::Rectangle<float> a)
{
    // Fine millimetre-paper lines, then the main frequencies.
    g.setColour (lab::paperInk.withAlpha (0.07f));
    for (float d = 20.0f; d < 20000.0f; d *= 10.0f)
        for (int k = 2; k <= 9; ++k)
            if (d * k <= 20000.0f) g.drawVerticalLine (juce::roundToInt (xOfHz (d * k)), a.getY(), a.getBottom());
    g.setFont (lab::font (11.0f, true));
    for (float hz : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f })
    {
        const float x = xOfHz (hz);
        g.setColour (lab::paperInk.withAlpha (0.2f));
        g.drawVerticalLine (juce::roundToInt (x), a.getY(), a.getBottom());
        g.setColour (lab::paperInk.withAlpha (0.7f));
        g.drawText (hzText (hz), juce::Rectangle<float> (x - 20.0f, a.getBottom() + 9.0f, 40.0f, 14.0f), juce::Justification::centred, false);
    }
    // Coloured band ruler under the graph, same colours as the tiles below.
    const auto& bands = getBands();
    for (int b = 0; b < numBands; ++b)
    {
        const float x0 = xOfHz (bands[(size_t) b].lowHz), x1 = xOfHz (bands[(size_t) b].highHz);
        g.setColour (lab::bandColour (b).withAlpha (res.strongestBand == b ? 0.95f : 0.55f));
        g.fillRect (juce::Rectangle<float> (x0 + 1.0f, a.getBottom() + 2.0f, x1 - x0 - 2.0f, 5.0f));
        if (res.strongestBand == b && res.ok && mode == Mode::frequency)
        {
            g.setColour (lab::bandColour (b).withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (x0, a.getY(), x1 - x0, a.getHeight()));
        }
    }
}

void GraphView::paintCurve (juce::Graphics& g, juce::Rectangle<float> a, const std::vector<float>& v, float lo, float hi,
                            juce::Colour col, bool dashed)
{
    if (v.empty()) return;
    juce::Path p;
    bool started = false;
    for (size_t i = 0; i < v.size(); ++i)
    {
        if (res.freqs[i] >= res.sampleRate * 0.5) break;
        if (std::isnan (v[i])) { started = false; continue; }   // no sound here
        const float x = xOfHz (res.freqs[i]);
        const float y = juce::jmap (juce::jlimit (lo, hi, v[i]), lo, hi, a.getBottom(), a.getY());
        // Phase wraps around at ±180°: start a new line instead of drawing a vertical jump.
        const bool wrap = mode == Mode::phase && i > 0 && ! std::isnan (v[i - 1]) && std::abs (v[i] - v[i - 1]) > 180.0f;
        if (! started || wrap) { p.startNewSubPath (x, y); started = true; }
        else p.lineTo (x, y);
    }
    g.setColour (col);
    if (dashed)
    {
        juce::Path d;
        const float dash[] { 6.0f, 4.0f };
        juce::PathStrokeType (1.6f).createDashedStroke (d, p, dash, 2);
        g.fillPath (d);
    }
    else
        g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void GraphView::paintDistortion (juce::Graphics& g, juce::Rectangle<float> a)
{
    const float lo = -140.0f, hi = 0.0f;
    g.setFont (lab::font (11.0f, true));
    for (float d = hi; d >= lo; d -= 20.0f)
    {
        const float y = juce::jmap (d, lo, hi, a.getBottom(), a.getY());
        g.setColour (lab::paperInk.withAlpha (d == 0.0f ? 0.3f : 0.12f));
        g.drawHorizontalLine (juce::roundToInt (y), a.getX(), a.getRight());
        g.setColour (lab::paperInk.withAlpha (0.7f));
        g.drawText (juce::String ((int) d), juce::Rectangle<float> (a.getX() - 40.0f, y - 7.0f, 34.0f, 14.0f), juce::Justification::centredRight, false);
    }
    const float slot = a.getWidth() / 10.0f;
    for (int h = 0; h < 10; ++h)
    {
        const float v = res.ok ? res.harmonicsDb[(size_t) h] : lo;
        const float x = a.getX() + slot * h;
        auto bar = juce::Rectangle<float> (x + slot * 0.28f, 0.0f, slot * 0.44f, 0.0f)
                       .withTop (juce::jmap (juce::jlimit (lo, hi, v), lo, hi, a.getBottom(), a.getY()))
                       .withBottom (a.getBottom());
        g.setColour ((h == 0 ? lab::paperInk : ((h + 1) % 2 == 1 ? lab::green : lab::blue)).withAlpha (0.85f));
        if (v > lo + 1.0f) g.fillRect (bar);
        g.setColour (lab::paperInk.withAlpha (0.75f));
        const auto label = h == 0 ? u ("TONO") : juce::String (h + 1) + juce::String::fromUTF8 ("º");
        g.drawText (label, juce::Rectangle<float> (x, a.getBottom() + 6.0f, slot, 14.0f), juce::Justification::centred, false);
        if (res.ok && h > 0 && v > lo + 1.0f)
            g.drawText (juce::String (juce::roundToInt (v)), juce::Rectangle<float> (x, bar.getY() - 15.0f, slot, 13.0f), juce::Justification::centred, false);
    }
    g.setColour (lab::paperInk);
    g.setFont (lab::font (12.0f, true));
    auto legend = a.reduced (8.0f).removeFromTop (16.0f);
    g.drawText (u ("Tono de ") + hzText (res.toneHz) + u (" Hz  ·  verde = armónicos impares  ·  azul = pares"), legend, juce::Justification::centredRight, false);
}

void GraphView::setResult (const AnalysisResult& r, bool hasPlugin)
{
    const bool glide = res.ok && r.ok && res.freqs.size() == r.freqs.size() && plugin == hasPlugin
                       && drawnMag[0].size() == r.magDb[0].size() && drawnMag[1].size() == r.magDb[1].size()
                       && drawnPhase[0].size() == r.phaseDeg[0].size() && drawnPhase[1].size() == r.phaseDeg[1].size();
    res = r;
    plugin = hasPlugin;
    if (! glide)
        for (int c = 0; c < 2; ++c) { drawnMag[c] = res.magDb[c]; drawnPhase[c] = res.phaseDeg[c]; }
    animating = glide;
    repaint();
}

void GraphView::animate()
{
    if (! animating) return;
    // Each frame covers about a third of the way left: smooth, but it still arrives in ~150 ms.
    constexpr float k = 0.35f;
    float moved = 0.0f;
    for (int c = 0; c < 2; ++c)
    {
        for (size_t i = 0; i < drawnMag[c].size(); ++i)
        {
            auto& d = drawnMag[c][i];
            const float t = res.magDb[c][i];
            const float diff = t - d;
            if (std::abs (diff) < 0.01f) d = t; else { d += k * diff; moved = std::max (moved, std::abs (diff)); }
        }
        for (size_t i = 0; i < drawnPhase[c].size(); ++i)
        {
            auto& d = drawnPhase[c][i];
            const float t = res.phaseDeg[c][i];
            if (std::isnan (t) || std::isnan (d)) { d = t; continue; }
            // Shortest way round the circle, so +179° to -179° is a small step, not a full turn.
            float diff = std::remainder (t - d, 360.0f);
            if (std::abs (diff) < 0.05f) { d = t; continue; }
            d += k * diff;
            if (d > 180.0f) d -= 360.0f;
            if (d < -180.0f) d += 360.0f;
            moved = std::max (moved, std::abs (diff) * 0.05f);
        }
    }
    if (mode != Mode::distortion) repaint();
    if (moved == 0.0f) animating = false;
}

void GraphView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (lab::paper);
    g.fillRoundedRectangle (r, 8.0f);
    const auto a = plotArea();

    if (mode == Mode::distortion) paintDistortion (g, a);
    else
    {
        paintFrequencyGrid (g, a);
        const float range = mode == Mode::phase ? 180.0f : freqRange();
        const float lo = -range, hi = range;
        const float step = mode == Mode::phase ? 45.0f : (range <= 6.0f ? range / 3.0f : range / 4.0f);
        g.setFont (lab::font (11.0f, true));
        for (float d = lo; d <= hi + 0.01f; d += step)
        {
            const float y = juce::jmap (d, lo, hi, a.getBottom(), a.getY());
            g.setColour (lab::paperInk.withAlpha (std::abs (d) < 0.01f ? 0.45f : 0.12f));
            g.drawHorizontalLine (juce::roundToInt (y), a.getX(), a.getRight());
            g.setColour (lab::paperInk.withAlpha (0.7f));
            const auto label = (d > 0 ? "+" : "") + juce::String (d, range < 6.0f ? 1 : 0).replace (".0", "") + (mode == Mode::phase ? juce::String::fromUTF8 ("°") : "");
            g.drawText (label, juce::Rectangle<float> (a.getX() - 44.0f, y - 7.0f, 40.0f, 14.0f), juce::Justification::centredRight, false);
        }
        if (res.ok && res.kind != AnalysisResult::Kind::silent)
        {
            const auto& L = mode == Mode::phase ? drawnPhase[0] : drawnMag[0];
            const auto& R = mode == Mode::phase ? drawnPhase[1] : drawnMag[1];
            const auto col = mode == Mode::phase ? lab::blue : lab::red;
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (a.toNearestInt());
                if (res.stereoDiffers) paintCurve (g, a, R, lo, hi, col.darker (0.4f), true);
                paintCurve (g, a, L, lo, hi, col, false);
            }
            g.setFont (lab::font (12.0f, true));
            g.setColour (lab::paperInk);
            auto legend = a.reduced (8.0f).removeFromTop (16.0f);
            g.drawText (mode == Mode::phase ? u ("Fase (sin contar la latencia)") : u ("Cuánto sube o baja cada frecuencia"),
                        legend, juce::Justification::centredLeft, false);
            if (res.stereoDiffers)
                g.drawText (u ("línea = izquierdo  ·  rayas = derecho"), legend, juce::Justification::centredRight, false);

            // Readout under the mouse.
            if (hoverX >= a.getX() && hoverX <= a.getRight())
            {
                const float hz = hzOfX (hoverX);
                size_t best = 0;
                for (size_t i = 0; i < res.freqs.size(); ++i)
                    if (std::abs (res.freqs[i] - hz) < std::abs (res.freqs[best] - hz)) best = i;
                g.setColour (lab::paperInk.withAlpha (0.35f));
                g.drawVerticalLine (juce::roundToInt (hoverX), a.getY(), a.getBottom());
                const float v = L.empty() ? 0.0f : L[best];
                const auto t = hzText (res.freqs[best]) + " Hz   "
                             + (std::isnan (v) ? juce::String::fromUTF8 ("sin sonido")
                                               : (mode == Mode::phase ? juce::String (v, 1) + juce::String::fromUTF8 ("°") : dbText (v)));
                auto box = juce::Rectangle<float> (juce::jmin (hoverX + 8.0f, a.getRight() - 130.0f), a.getY() + 26.0f, 122.0f, 20.0f);
                g.setColour (lab::paperInk);
                g.fillRoundedRectangle (box, 4.0f);
                g.setColour (lab::paper);
                g.drawText (t, box, juce::Justification::centred, false);
            }
        }
    }

    // Messages over the paper.
    juce::String msg;
    if (! plugin) msg = u ("Carga un plugin con CARGAR PLUGIN (o arrastra aquí su archivo .vst3)\ny verás qué le hace al sonido.");
    else if (busy && ! res.ok) msg = u ("Midiendo...");
    else if (res.ok && res.kind == AnalysisResult::Kind::silent) msg = u ("El plugin no deja salir sonido.");
    else if (! res.ok && res.error.isNotEmpty()) msg = res.error;
    if (msg.isNotEmpty())
    {
        g.setColour (lab::paperInk.withAlpha (0.8f));
        g.setFont (lab::font (16.0f, true));
        g.drawFittedText (msg, a.reduced (30.0f).toNearestInt(), juce::Justification::centred, 3);
    }
}

//==============================================================================
void BandStrip::paint (juce::Graphics& g)
{
    const auto& bands = getBands();
    auto r = getLocalBounds().toFloat().withTrimmedTop (10.0f);
    const float gap = 10.0f, w = (r.getWidth() - gap * (numBands - 1)) / numBands;
    const bool have = res.ok && res.kind != AnalysisResult::Kind::silent;

    for (int b = 0; b < numBands; ++b)
    {
        auto t = juce::Rectangle<float> (r.getX() + b * (w + gap), r.getY(), w, r.getHeight());
        const bool star = have && res.strongestBand == b;
        const auto col = lab::bandColour (b);
        g.setColour (star ? col.withAlpha (0.22f) : lab::card);
        g.fillRoundedRectangle (t, 8.0f);
        g.setColour (star ? col : lab::edge);
        g.drawRoundedRectangle (t.reduced (0.5f), 8.0f, star ? 2.0f : 1.0f);
        g.setColour (col);
        g.fillRoundedRectangle (t.withHeight (5.0f).reduced (10.0f, 0.0f).translated (0.0f, 8.0f), 2.5f);

        auto inner = t.reduced (12.0f, 10.0f).withTrimmedTop (8.0f);
        g.setColour (lab::text);
        g.setFont (lab::font (13.0f, true));
        g.drawText (juce::String::fromUTF8 (bands[(size_t) b].name), inner.removeFromTop (18.0f), juce::Justification::centredLeft, false);
        g.setColour (lab::dim);
        g.setFont (lab::font (11.0f));
        g.drawText (hzText (bands[(size_t) b].lowHz) + " - " + hzText (bands[(size_t) b].highHz) + " Hz", inner.removeFromTop (14.0f),
                    juce::Justification::centredLeft, false);

        const float v = res.bandDb[(size_t) b];
        g.setColour (have ? (star ? juce::Colours::white : lab::text) : lab::dim.withAlpha (0.5f));
        g.setFont (lab::font (24.0f, true));
        g.drawText (have ? (v < -60.0f ? u ("CORTADO") : dbText (v)) : juce::String ("--"), inner.removeFromTop (36.0f), juce::Justification::centredLeft, false);

        // Small centre-zero bar: left = cuts, right = boosts (±12 dB).
        auto bar = inner.removeFromTop (8.0f).withTrimmedTop (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (bar, 3.0f);
        if (have)
        {
            const float mid = bar.getCentreX(), x = mid + bar.getWidth() * 0.5f * juce::jlimit (-1.0f, 1.0f, v / 12.0f);
            g.setColour (col);
            g.fillRect (juce::Rectangle<float> (juce::jmin (mid, x), bar.getY(), std::abs (x - mid) + 1.0f, bar.getHeight()));
        }
        g.setColour (lab::dim.withAlpha (0.8f));
        g.fillRect (bar.getCentreX() - 0.5f, bar.getY() - 2.0f, 1.0f, bar.getHeight() + 4.0f);

        if (star)
        {
            auto badge = juce::Rectangle<float> (t.getCentreX() - 30.0f, t.getY() - 9.0f, 60.0f, 18.0f);
            g.setColour (col);
            g.fillRoundedRectangle (badge, 9.0f);
            g.setColour (juce::Colours::white);
            g.setFont (lab::font (10.5f, true));
            g.drawText (u ("AQUÍ"), badge, juce::Justification::centred, false);
        }
    }
}

//==============================================================================
juce::String ExplainBox::title (GraphView::Mode m)
{
    switch (m)
    {
        case GraphView::Mode::frequency:  return u ("¿QUÉ ES LA FRECUENCIA?");
        case GraphView::Mode::phase:      return u ("¿QUÉ ES LA FASE?");
        case GraphView::Mode::distortion: return u ("¿QUÉ ES LA DISTORSIÓN?");
    }
    return {};
}

juce::String ExplainBox::body (GraphView::Mode m)
{
    switch (m)
    {
        case GraphView::Mode::frequency:
            return u ("Cuánto sube o baja el plugin cada frecuencia: graves a la izquierda, agudos a la derecha.\n"
                      "•  Arriba de 0 = la sube. Abajo de 0 = la baja.\n"
                      "•  Línea plana en 0 = no cambia el tono.\n"
                      "Es como la curva de un EQ, pero medida de verdad.");
        case GraphView::Mode::phase:
            return u ("Si el plugin retrasa un poquito unas frecuencias respecto a otras (como mover el micrófono unos milímetros solo para esos tonos).\n"
                      "•  Línea plana en 0° = no mueve nada.\n"
                      "•  Un EQ siempre mueve la fase donde ecualiza: es normal.\n"
                      "•  Importa al mezclar con la pista original (paralelo, varios micros, bombo con bajo): mucha fase = sonido hueco o débil.\n"
                      "•  Si salta de +180° a -180° es la curva dando la vuelta, no un error.");
        case GraphView::Mode::distortion:
            return u ("Le mandamos una nota pura (1 kHz) y vemos qué notas extra agrega: los armónicos. Barras más altas = más color.\n"
                      "•  PARES (azul: 2º, 4º...): cálidos y musicales, como válvulas o cinta.\n"
                      "•  IMPARES (verde: 3º, 5º...): más filo, como transistores o saturación dura.\n"
                      "•  Sin barras = limpio. THD es el total: menos de 0.1 % casi no se oye; más de 1 % ya colorea.");
    }
    return {};
}

juce::String ExplainBox::aboutThisPlugin (GraphView::Mode m, const AnalysisResult& r)
{
    if (! r.ok || r.kind == AnalysisResult::Kind::silent) return {};
    switch (m)
    {
        case GraphView::Mode::frequency: return Analyzer::verdict (r);
        case GraphView::Mode::phase:
            if (r.maxPhaseDeg < 1.0f)  return u ("No mueve la fase: puedes mezclarlo en paralelo sin problema.");
            if (r.maxPhaseDeg < 45.0f) return u ("Mueve poco la fase (hasta ") + juce::String (juce::roundToInt (r.maxPhaseDeg)) + u ("°): seguro para mezclar en paralelo.");
            return u ("Mueve bastante la fase (hasta ") + juce::String (juce::roundToInt (r.maxPhaseDeg))
                   + u ("°): normal en un EQ, pero cuidado si lo mezclas en paralelo con la pista original.");
        case GraphView::Mode::distortion: return Analyzer::distortionText (r);
    }
    return {};
}

void ExplainBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillRoundedRectangle (r.translated (0.0f, 3.0f), 8.0f);
    g.setColour (lab::frame.withAlpha (0.94f));
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (lab::accent.withAlpha (0.8f));
    g.drawRoundedRectangle (r, 8.0f, 1.2f);

    auto in = r.reduced (14.0f, 10.0f);
    g.setColour (lab::accent);
    g.setFont (lab::font (11.5f, true));
    g.drawText (title (mode), in.removeFromTop (16.0f), juce::Justification::centredLeft, false);
    in.removeFromTop (4.0f);

    const auto about = plugin ? aboutThisPlugin (mode, res) : juce::String();
    auto aboutArea = about.isNotEmpty() ? in.removeFromBottom (36.0f) : juce::Rectangle<float>();
    g.setColour (lab::text);
    g.setFont (lab::font (12.5f));
    g.drawFittedText (body (mode), in.toNearestInt(), juce::Justification::topLeft, 14, 1.0f);
    if (about.isNotEmpty())
    {
        g.setColour (lab::edge.brighter (0.3f));
        g.fillRect (aboutArea.getX(), aboutArea.getY(), aboutArea.getWidth(), 1.0f);
        g.setColour (lab::accent);
        g.setFont (lab::font (12.0f, true));
        g.drawFittedText (u ("En este plugin: ") + about, aboutArea.withTrimmedTop (5.0f).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    }
}

//==============================================================================
void UndoButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = isEnabled();
    g.setColour (down ? lab::card.darker (0.2f) : (over && on ? lab::card.brighter (0.15f) : lab::card.brighter (0.05f)));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (lab::edge.brighter (0.25f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);

    // Curved arrow: an arc with an arrow head, mirrored for redo.
    auto c = r.reduced (r.getHeight() * 0.26f);
    juce::Path arc;
    const float cx = c.getCentreX(), cy = c.getCentreY() + c.getHeight() * 0.12f, rad = c.getHeight() * 0.42f;
    arc.addCentredArc (cx, cy, rad, rad, 0.0f, -juce::MathConstants<float>::halfPi * 1.05f, juce::MathConstants<float>::halfPi * 0.95f, true);
    juce::Path head;
    const float hx = cx - rad * 1.05f, hy = cy;
    head.addTriangle (hx - 5.0f, hy - 1.0f, hx + 5.0f, hy - 1.0f, hx, hy + 6.0f);
    juce::Path icon;
    icon.addPath (arc);
    const auto col = on ? lab::text : lab::dim.withAlpha (0.4f);
    g.setColour (col);
    auto t = redo ? juce::AffineTransform::scale (-1.0f, 1.0f, c.getCentreX(), c.getCentreY()) : juce::AffineTransform();
    juce::Path stroked;
    juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroked, arc);
    stroked.applyTransform (t);
    head.applyTransform (t);
    g.fillPath (stroked);
    g.fillPath (head);
}

//==============================================================================
OutputMeter::OutputMeter (PiProcessor& p) : proc (p)
{
    setTooltip (u ("Salida. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                   "La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
}

bool OutputMeter::update()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float v = meterPos (proc.getPeak (c));
        if (v >= hold[c]) { hold[c] = v; holdTicks[c] = 45; }
        else if (--holdTicks[c] <= 0) hold[c] = juce::jmax (0.0f, hold[c] - 0.02f);
        if (std::abs (v - shown[c]) > 0.002f) { shown[c] = v; changed = true; }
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
    const juce::Colour red (0xffff3b30);
    auto r = getLocalBounds().toFloat();
    auto clip = r.removeFromRight (40.0f).reduced (4.0f, 5.0f);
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
        auto lit = bar.withRight (r.getX() + r.getWidth() * juce::jmax (0.0f, shown[c]));
        auto seg = [&] (float from, float to, juce::Colour col)
        {
            auto part = lit.withLeft (juce::jmax (lit.getX(), from)).withRight (juce::jmin (lit.getRight(), to));
            if (part.getWidth() > 0.0f) { g.setColour (col); g.fillRect (part); }
        };
        seg (bar.getX(), yellowAt, juce::Colour (0xff3ddc6a));
        seg (yellowAt, redAt, juce::Colour (0xffffd23f));
        seg (redAt, bar.getRight(), red);
        const float hx = r.getX() + r.getWidth() * hold[c];
        if (hold[c] > 0.01f)
        {
            g.setColour (hx >= redAt ? red : lab::paper.withAlpha (0.85f));
            g.fillRect (juce::jmin (hx, bar.getRight() - 2.0f), bar.getY(), 2.0f, bar.getHeight());
        }
        g.setFont (lab::font (9.0f, true));
        g.setColour (lab::dim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (lab::font (8.5f));
    for (int d : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) d);
        g.setColour (lab::dim.withAlpha (0.8f));
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        g.drawText (juce::String (d), juce::Rectangle<float> (x - 14.0f, scale.getY() + 2.0f, 28.0f, 10.0f), juce::Justification::centred, false);
    }
    g.setColour (shownClip ? red : juce::Colour (0xff2a1514));
    g.fillRoundedRectangle (clip, 3.0f);
    if (shownClip)
    {
        g.setColour (red.withAlpha (0.35f));
        g.drawRoundedRectangle (clip.expanded (2.0f), 4.0f, 2.0f);
    }
    g.setFont (lab::font (9.0f, true));
    g.setColour (shownClip ? juce::Colours::white : lab::dim.withAlpha (0.6f));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
HostedWindow::HostedWindow (const juce::String& name, juce::AudioProcessorEditor* editor, std::function<void()> onClose)
    : juce::DocumentWindow (name, lab::frame, juce::DocumentWindow::closeButton), closed (std::move (onClose))
{
    setUsingNativeTitleBar (true);
    setContentOwned (editor, true);
    setResizable (editor->isResizable(), false);
    setAlwaysOnTop (true);
    centreWithSize (getWidth(), getHeight());
    setVisible (true);
}

//==============================================================================
PiPanel::PiPanel (PiProcessor& p) : proc (p), meter (p)
{
    logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

    analyseButton.getProperties().set ("primary", true);
    loadButton.setTooltip (u ("Elige el plugin que quieres analizar. Sigue sonando en la pista mientras lo mides."));
    openButton.setTooltip (u ("Abre la ventana del plugin cargado para mover sus perillas."));
    removeButton.setTooltip (u ("Saca el plugin cargado."));
    analyseButton.setTooltip (u ("Mide el plugin otra vez (tarda menos de un segundo; la música no se detiene)."));
    listen.setTooltip (u ("Encendido: escuchas la pista a través del plugin cargado. Apagado: escuchas la pista sin él."));
    autoButton.setTooltip (u ("Vuelve a medir solo cada vez que mueves algo en el plugin cargado."));
    level.setTooltip (u ("Qué tan fuertes son las señales de prueba. Úsalo con compresores o saturadores: cambia lo que miden."));

    loadButton.onClick = [this] { showLoadMenu(); };
    openButton.onClick = [this] { openPluginWindow(); };
    removeButton.onClick = [this] { proc.removePluginUndoable(); refreshNow(); };
    explainButton.setClickingTogglesState (true);
    explainButton.setToggleState (false, juce::dontSendNotification); // always starts hidden; shown only on click
    explainButton.setTooltip (u ("Muestra u oculta la explicación del gráfico."));
    explainButton.onClick = [this] { updateExplain(); };
    addChildComponent (explain);
    explain.setInterceptsMouseClicks (false, false);
    undoButton.setTooltip (u ("Deshacer (Cmd+Z)"));
    redoButton.setTooltip (u ("Rehacer (Cmd+Shift+Z)"));
    undoButton.onClick = [this] { doUndo (false); };
    redoButton.onClick = [this] { doUndo (true); };
    listen.onClick = [this] { proc.undoManager.beginNewTransaction ("Escuchar"); };
    autoButton.onClick = [this] { proc.undoManager.beginNewTransaction ("Auto"); };
    level.onDragStart = [this] { proc.undoManager.beginNewTransaction ("Nivel de prueba"); };
    setWantsKeyboardFocus (true);
    analyseButton.onClick = [this] { proc.requestAnalysis(); };

    for (auto* t : { &tabFreq, &tabPhase, &tabDist })
    {
        t->setClickingTogglesState (true);
        t->setRadioGroupId (1);
        addAndMakeVisible (t);
    }
    tabFreq.setToggleState (true, juce::dontSendNotification);
    tabFreq.onClick = [this] { showTab (GraphView::Mode::frequency); };
    tabPhase.onClick = [this] { showTab (GraphView::Mode::phase); };
    tabDist.onClick = [this] { showTab (GraphView::Mode::distortion); };

    level.setTextValueSuffix (" dB");
    level.setColour (juce::Slider::textBoxTextColourId, lab::text);
    level.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    level.setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    listenAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "escuchar", listen);
    autoAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "auto", autoButton);
    levelAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "nivel", level);
    level.onDragEnd = [this] { proc.requestAnalysis(); };

    // Test signal: BARRIDO (a tone through all frequencies, like sustained music) or CLIC (one hit).
    sweepButton.setTooltip (u ("Mide con un tono que recorre todas las frecuencias: el plugin reacciona como con música sostenida."));
    clickButton.setTooltip (u ("Mide con un solo golpe: compresores y saturadores casi no alcanzan a reaccionar. Es como miden otros analizadores."));
    for (auto* b : { &sweepButton, &clickButton })
    {
        b->setClickingTogglesState (true);
        b->setRadioGroupId (2);
        addAndMakeVisible (b);
    }
    auto setSignal = [this] (bool click)
    {
        auto* p = proc.apvts.getParameter ("clic");
        if ((p->getValue() > 0.5f) == click) return;
        proc.undoManager.beginNewTransaction (u ("Señal de prueba"));
        p->beginChangeGesture();
        p->setValueNotifyingHost (click ? 1.0f : 0.0f);
        p->endChangeGesture();
        proc.requestAnalysis();
    };
    sweepButton.onClick = [setSignal] { setSignal (false); };
    clickButton.onClick = [setSignal] { setSignal (true); };

    for (auto* c : std::initializer_list<juce::Component*> { &explainButton, &undoButton, &redoButton, &graph, &bands, &meter, &loadButton, &openButton, &removeButton,
                                                             &analyseButton, &listen, &autoButton, &level })
        addAndMakeVisible (c);

    help.setContent (analisisHelp(), lab::accent);
    addAndMakeVisible (help);

    browser.onPick = [this] (const juce::File& f) { closeBrowser(); load (f); };
    browser.onBrowseFile = [this] { browseForFile(); };
    browser.onClose = [this] { closeBrowser(); };
    addChildComponent (browser);

    proc.onPluginChanging = [this] { closePluginWindow(); };
    setSize (PiEditor::baseWidth, PiEditor::baseHeight);
    refreshNow();
    startTimerHz (30);
}

PiPanel::~PiPanel()
{
    proc.onPluginChanging = nullptr;
    closePluginWindow();
}

void PiPanel::updateExplain()
{
    // Bottom-left of the graph for frequency/phase (curves usually sit around the middle line),
    // top-right for distortion (the bars grow from the bottom).
    const bool dist = graph.getMode() == GraphView::Mode::distortion;
    const int w = 350, h = dist ? 218 : (graph.getMode() == GraphView::Mode::phase ? 236 : 166);
    explain.setBounds (dist ? graph.getRight() - w - 14 : graph.getX() + 60,
                       dist ? graph.getY() + 34 : graph.getBottom() - h - 40, w, h);
    explain.set (graph.getMode(), shown, proc.hasPlugin());
    explain.setVisible (explainButton.getToggleState());
    explain.toFront (false);
    if (browser.isVisible()) browser.toFront (false);
}

void PiPanel::showTab (GraphView::Mode m)
{
    graph.setMode (m);
    updateExplain();
    tabFreq.setToggleState (m == GraphView::Mode::frequency, juce::dontSendNotification);
    tabPhase.setToggleState (m == GraphView::Mode::phase, juce::dontSendNotification);
    tabDist.setToggleState (m == GraphView::Mode::distortion, juce::dontSendNotification);
}

void PiPanel::resized()
{
    meter.setBounds (676, 16, 300, 40);
    {
        // Help hotspot over "P.I ANÁLISIS" (drawn in paint, right after the LACH logo).
        float x = 24.0f;
        if (logo.isValid())
            x += 26.0f * (float) logo.getWidth() / (float) juce::jmax (1, logo.getHeight()) + 16.0f;
        const float w = lach::textWidth (lab::font (22.0f, true), juce::String::fromUTF8 ("P.I ANÁLISIS"));
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 16.0f, w + 24.0f, 26.0f).toNearestInt());
        help.setBadgeSize (14.0f);
    }
    undoButton.setBounds (568, 18, 44, 34);
    redoButton.setBounds (618, 18, 44, 34);
    loadButton.setBounds (24, 76, 180, 40);
    openButton.setBounds (620, 76, 100, 40);
    removeButton.setBounds (726, 76, 80, 40);
    analyseButton.setBounds (836, 76, 140, 40);

    tabFreq.setBounds (24, 130, 128, 28);
    tabPhase.setBounds (156, 130, 100, 28);
    tabDist.setBounds (260, 130, 128, 28);
    graph.setBounds (24, 164, 652, 318);
    explainButton.setBounds (548, 130, 128, 28);
    updateExplain();

    listen.setBounds (706, 368, 254, 24);
    autoButton.setBounds (706, 394, 254, 24);
    sweepButton.setBounds (818, 424, 72, 22);
    clickButton.setBounds (894, 424, 72, 22);
    level.setBounds (818, 452, 148, 24);
    level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 22);

    bands.setBounds (24, 520, 952, 126);
    browser.setBounds (24, 124, 952, 522);
}

void PiPanel::doUndo (bool redo)
{
    if (redo) proc.undoManager.redo();
    else proc.undoManager.undo();
    message = {};
    proc.requestAnalysis(); // e.g. the test level came back
    refreshNow();
    repaint();
}

bool PiPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        doUndo (k.getModifiers().isShiftDown());
        return true;
    }
    return false;
}

void PiPanel::updatePluginButtons()
{
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    const bool has = proc.hasPlugin();
    openButton.setEnabled (has && proc.getPlugin() != nullptr && proc.getPlugin()->hasEditor());
    removeButton.setEnabled (has);
    analyseButton.setEnabled (has);
}

void PiPanel::timerCallback()
{
    const bool click = proc.apvts.getRawParameterValue ("clic")->load() > 0.5f;
    if (clickButton.getToggleState() != click || sweepButton.getToggleState() == click)
    {
        clickButton.setToggleState (click, juce::dontSendNotification);
        sweepButton.setToggleState (! click, juce::dontSendNotification);
    }
    if (meter.update()) meter.repaint();
    updatePluginButtons();

    const bool busy = proc.isAnalysing();
    if (proc.getResultGeneration() != shownGeneration || busy != shownBusy)
    {
        shownGeneration = proc.getResultGeneration();
        shownBusy = busy;
        shown = proc.getResult();
        graph.setResult (shown, proc.hasPlugin());
        updateExplain();
        bands.setResult (shown);
        analyseButton.setButtonText (busy && ! shown.ok ? u ("MIDIENDO...") : u ("ANALIZAR"));
        repaint();
    }
    graph.setBusy (busy);
    const float cpu = proc.getLiveCpu();
    if (std::abs (cpu - shownCpu) > 0.05f) { shownCpu = cpu; repaint (690, 128, 286, 260); }
}

void PiPanel::showLoadMenu()
{
    // Browser with a search box, companies on the left and plugins A-Z on the right.
    browser.setPlugins (PluginList::describe (PiProcessor::findPluginFiles()));
    browser.setVisible (true);
    browser.toFront (false);
    browser.focusSearch();
}

void PiPanel::closeBrowser()
{
    browser.setVisible (false);
}

void PiPanel::browseForFile()
{
    chooser = std::make_unique<juce::FileChooser> (u ("Elige un plugin (.vst3 o .component)"),
                                                   juce::File ("/Library/Audio/Plug-Ins"), "*.vst3;*.component");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectDirectories,
                          [this] (const juce::FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (f != juce::File()) { closeBrowser(); load (f); }
                          });
}

void PiPanel::load (const juce::File& f)
{
    message = u ("Cargando ") + f.getFileNameWithoutExtension() + "...";
    repaint();
    message = proc.loadPluginUndoable (f);
    refreshNow();
}

bool PiPanel::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".vst3") || f.endsWithIgnoreCase (".component")) return true;
    return false;
}

void PiPanel::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files)
        if (f.endsWithIgnoreCase (".vst3") || f.endsWithIgnoreCase (".component")) { load (juce::File (f)); break; }
}

void PiPanel::openPluginWindow()
{
    auto* plugin = proc.getPlugin();
    if (plugin == nullptr) return;
    if (window != nullptr) { window->toFront (true); return; }
    if (auto* ed = plugin->createEditorIfNeeded())
        window = std::make_unique<HostedWindow> (proc.getPluginName(), ed,
                                                 [this] { juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PiPanel> (this)]
                                                                                           { if (sp != nullptr) sp->closePluginWindow(); }); });
}

void PiPanel::closePluginWindow()
{
    window.reset();
}

void PiPanel::paint (juce::Graphics& g)
{
    g.fillAll (lab::frame);

    // Header: LACH logo (small, top left), the name, and the meter on the right.
    float x = 24.0f;
    if (logo.isValid())
    {
        const float h = 26.0f, w = h * (float) logo.getWidth() / (float) juce::jmax (1, logo.getHeight());
        g.drawImage (logo, juce::Rectangle<float> (x, 22.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
        g.setColour (lab::edge.brighter (0.2f));
        g.fillRect (x - 8.0f, 20.0f, 1.0f, 30.0f);
    }
    g.setColour (lab::text);
    g.setFont (lab::font (22.0f, true));
    g.drawText (u ("P.I ANÁLISIS"), juce::Rectangle<float> (x, 16.0f, 300.0f, 26.0f), juce::Justification::centredLeft, false);
    g.setColour (lab::dim);
    g.setFont (lab::font (11.5f));
    g.drawText (u ("laboratorio de plugins  ·  qué le hace cada plugin a tu sonido"), juce::Rectangle<float> (x, 40.0f, 360.0f, 16.0f),
                juce::Justification::centredLeft, false);

    // Loaded plugin box.
    auto box = juce::Rectangle<float> (214.0f, 76.0f, 396.0f, 40.0f);
    g.setColour (lab::card);
    g.fillRoundedRectangle (box, 6.0f);
    g.setColour (lab::edge);
    g.drawRoundedRectangle (box.reduced (0.5f), 6.0f, 1.0f);
    auto inner = box.reduced (12.0f, 3.0f);
    if (proc.hasPlugin())
    {
        g.setColour (lab::text);
        g.setFont (lab::font (15.0f, true));
        g.drawText (proc.getPluginName(), inner.removeFromTop (19.0f), juce::Justification::bottomLeft, true);
        g.setColour (lab::dim);
        g.setFont (lab::font (11.0f));
        g.drawText (proc.getPluginInfo(), inner, juce::Justification::topLeft, true);
    }
    else
    {
        g.setColour (message.isNotEmpty() ? lab::accent : lab::dim);
        g.setFont (lab::font (13.0f));
        g.drawFittedText (message.isNotEmpty() ? message : u ("Ningún plugin cargado"), inner.toNearestInt(), juce::Justification::centredLeft, 2);
    }

    // Results card.
    auto card = juce::Rectangle<float> (690.0f, 130.0f, 286.0f, 352.0f);
    g.setColour (lab::card);
    g.fillRoundedRectangle (card, 8.0f);
    g.setColour (lab::edge);
    g.drawRoundedRectangle (card.reduced (0.5f), 8.0f, 1.0f);
    auto c = card.reduced (16.0f, 12.0f);
    g.setColour (lab::accent);
    g.setFont (lab::font (11.0f, true));
    g.drawText (u ("RESULTADO"), c.removeFromTop (16.0f), juce::Justification::centredLeft, false);
    const bool have = shown.ok && proc.hasPlugin();
    g.setColour (lab::text);
    g.setFont (lab::font (15.0f, true));
    g.drawFittedText (have ? Analyzer::verdict (shown) : (proc.hasPlugin() ? u ("Midiendo...") : u ("Carga un plugin para empezar.")),
                      c.removeFromTop (44.0f).toNearestInt(), juce::Justification::topLeft, 2);
    g.setColour (lab::dim);
    g.setFont (lab::font (12.0f));
    g.drawFittedText (have ? Analyzer::distortionText (shown) : juce::String(), c.removeFromTop (30.0f).toNearestInt(),
                      juce::Justification::topLeft, 2);
    c.removeFromTop (4.0f);

    auto row = [&] (const juce::String& name, const juce::String& value, juce::Colour col, const juce::String& note = {})
    {
        auto line = c.removeFromTop (note.isEmpty() ? 26.0f : 40.0f);
        g.setColour (lab::edge);
        g.fillRect (line.getX(), line.getY(), line.getWidth(), 1.0f);
        auto top = line.removeFromTop (26.0f);
        g.setColour (lab::dim);
        g.setFont (lab::font (11.5f, true));
        g.drawText (name, top, juce::Justification::centredLeft, false);
        g.setColour (col);
        g.setFont (lab::font (14.0f, true));
        g.drawText (value, top, juce::Justification::centredRight, false);
        if (note.isNotEmpty())
        {
            g.setColour (lab::accent);
            g.setFont (lab::font (11.0f));
            g.drawText (note, line, juce::Justification::topRight, true);
        }
    };
    const auto dash = juce::String ("--");
    if (have)
    {
        const int latS = shown.measuredLatency >= 0 ? shown.measuredLatency : shown.reportedLatency;
        const juce::String lat = juce::String (latS) + " muestras  (" + juce::String (latS * 1000.0 / shown.sampleRate, 1) + " ms)";
        juce::String latNote;
        if (shown.measuredLatency >= 0 && std::abs (shown.measuredLatency - shown.reportedLatency) > 2)
            latNote = u ("¡Avisa ") + juce::String (shown.reportedLatency) + u (" a Ableton pero mide ") + juce::String (shown.measuredLatency) + "!";
        row (u ("LATENCIA"), lat, lab::text, latNote);
        row (u ("VOLUMEN (a 1 kHz)"), dbText (shown.gainAtToneDb), lab::text);
        row (u ("DISTORSIÓN (THD)"), juce::String (shown.thdPercent, shown.thdPercent < 0.1f ? 3 : 2) + " %",
             shown.thdPercent < 0.01f ? lab::text : lab::accent);
        row (u ("CAMBIO DE FASE"), shown.maxPhaseDeg < 1.0f ? u ("ninguno") : u ("hasta ") + juce::String (juce::roundToInt (shown.maxPhaseDeg)) + juce::String::fromUTF8 ("°"),
             lab::text);
        row (u ("CPU (prueba / en vivo)"), juce::String (shown.cpuPercent, 1) + " % / " + juce::String (shownCpu < 0 ? 0.0f : shownCpu, 1) + " %", lab::text);
    }
    else
        for (auto* n : { "LATENCIA", "VOLUMEN (a 1 kHz)", "DISTORSIÓN (THD)", "CAMBIO DE FASE", "CPU (prueba / en vivo)" })
            row (u (n), dash, lab::dim);

    g.setColour (lab::dim);
    g.setFont (lab::font (11.5f, true));
    g.drawText (u ("SEÑAL DE PRUEBA"), juce::Rectangle<float> (706.0f, 423.0f, 110.0f, 24.0f), juce::Justification::centredLeft, false);
    g.drawText (u ("NIVEL DE PRUEBA"), juce::Rectangle<float> (706.0f, 452.0f, 110.0f, 24.0f), juce::Justification::centredLeft, false);

    // Bands title.
    g.setColour (lab::accent);
    g.setFont (lab::font (11.0f, true));
    g.drawText (u ("DÓNDE ACTÚA"), juce::Rectangle<float> (24.0f, 496.0f, 120.0f, 24.0f), juce::Justification::centredLeft, false);
    g.setColour (lab::text);
    g.setFont (lab::font (14.0f, true));
    juce::String bandLine = u ("Cambio promedio de cada banda");
    if (have && shown.kind == AnalysisResult::Kind::eq) bandLine = Analyzer::verdict (shown);
    else if (have) bandLine = Analyzer::verdict (shown);
    g.drawText (bandLine, juce::Rectangle<float> (140.0f, 496.0f, 836.0f, 24.0f), juce::Justification::centredLeft, true);
}

void PiPanel::paintOverChildren (juce::Graphics& g)
{
    if (! dragHover) return;
    g.setColour (lab::accent.withAlpha (0.15f));
    g.fillRect (getLocalBounds());
    g.setColour (lab::accent);
    g.drawRect (getLocalBounds().reduced (4), 3);
    g.setFont (lab::font (22.0f, true));
    g.drawText (u ("Suelta el plugin para analizarlo"), getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
PiEditor::PiEditor (PiProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);

    // Resizable by dragging the corner. The whole interface is scaled with a transform,
    // so the layout never changes and there is no extra CPU cost while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2, (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

PiEditor::~PiEditor() { setLookAndFeel (nullptr); }

void PiEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
