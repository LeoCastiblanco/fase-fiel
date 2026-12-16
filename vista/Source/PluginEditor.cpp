#include "PluginEditor.h"
#include "HelpText.h"
#include "BinaryData.h"

namespace
{
using C = juce::Colour;
const C bg (0xff16181c), card (0xff1d2025), well (0xff0c0d10), line (0xff262a30), edge (0xff2a2e35);
const C text (0xffe9eaec), textDim (0xff7d8590), textFaint (0xff5f6670);
const C accent (0xfff0b54a);                // LACH Vista gold
const C blue (0xff3d9bff), green (0xff3fd16a), yellow (0xfff0c93a), red (0xffe8453c), purple (0xffb48ae8);

juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

juce::Font wide (float h, float kern = 0.1f, bool bold = true)
{
    juce::Font f (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    f.setExtraKerningFactor (kern);
    return f;
}
juce::Font plain (float h) { return juce::Font (juce::FontOptions (h)); }
juce::Font light (float h) { return juce::Font (juce::FontOptions (h)); }

const juce::String minus = u8 ("\xe2\x88\x92");

/** "-14,2" with a real minus sign and a comma, or "—" when there is nothing yet. */
juce::String num (float v, int decimals = 1, bool plus = false)
{
    if (v <= lvis::silence + 1.0f) return u8 ("\xe2\x80\x94");
    auto s = juce::String (std::abs (v), decimals).replaceCharacter ('.', ',');
    if (s == "0" || s == "0,0") return s;
    return (v < 0.0f ? minus : (plus ? juce::String ("+") : juce::String())) + s;
}

void drawLabel (juce::Graphics& g, const juce::String& t, float x, float y, float w = 300.0f)
{
    g.setFont (wide (10.0f, 0.22f));
    g.setColour (textDim);
    g.drawText (t, juce::Rectangle<float> (x, y, w, 14.0f), juce::Justification::centredLeft, false);
}

/** Colour of a loudness value compared with the target. */
juce::Colour targetColour (float diff, float tol)
{
    if (diff > tol + 2.0f) return red;
    if (diff > tol) return yellow;
    if (diff >= -tol - 2.0f) return green;
    return blue;
}


//==============================================================================
// 3D look: raised panels/buttons (soft drop shadow, light from above, bevelled edge)
// and sunken screens (inner shadow on top, a thin light lip at the bottom).
void drawRaised (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour top, juce::Colour bottom, float depth = 1.0f)
{
    for (int i = 6; i >= 1; --i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.07f * depth));
        g.fillRoundedRectangle (r.translated (0.0f, (float) i * 0.9f * depth).expanded ((float) i * 0.55f * depth), rad + (float) i * 0.5f);
    }
    g.setGradientFill (juce::ColourGradient (top, 0, r.getY(), bottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    // Bevel: bright top edge fading down, dark bottom edge.
    const float bevel = juce::jlimit (0.25f, 1.0f, depth);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f * bevel), 0, r.getY(),
                                             juce::Colours::white.withAlpha (0.0f), 0, r.getY() + juce::jmin (r.getHeight() * 0.5f, 28.0f), false));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.0f), 0, r.getBottom() - juce::jmin (r.getHeight() * 0.5f, 24.0f),
                                             juce::Colours::black.withAlpha (0.55f * bevel), 0, r.getBottom(), false));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.2f);
}

void drawRecessed (juce::Graphics& g, juce::Rectangle<float> r, float rad, juce::Colour fill)
{
    g.setColour (fill);
    g.fillRoundedRectangle (r, rad);
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path p;
    p.addRoundedRectangle (r, rad);
    g.reduceClipRegion (p);
    const float d = juce::jmin (12.0f, r.getHeight() * 0.45f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.65f), 0, r.getY(), juce::Colours::transparentBlack, 0, r.getY() + d, false));
    g.fillRect (r.withHeight (d));
    const float sd = juce::jmin (6.0f, r.getWidth() * 0.2f);
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), r.getX(), 0, juce::Colours::transparentBlack, r.getX() + sd, 0, false));
    g.fillRect (r.withWidth (sd));
    g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), r.getRight(), 0, juce::Colours::transparentBlack, r.getRight() - sd, 0, false));
    g.fillRect (r.withLeft (r.getRight() - sd));
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
}

/** The light lip under a sunken screen (drawn outside it). */
void drawLip (juce::Graphics& g, juce::Rectangle<float> r, float rad)
{
    g.setGradientFill (juce::ColourGradient (juce::Colours::transparentWhite, 0, r.getCentreY(), juce::Colours::white.withAlpha (0.09f), 0, r.getBottom() + 1.0f, false));
    g.drawRoundedRectangle (r.expanded (1.0f), rad + 1.0f, 1.0f);
}

/** Text with a soft shadow under it, so it sits on the panel. */
void drawText3D (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour c)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.drawText (t, r.translated (0.0f, 1.5f), j, false);
    g.setColour (c);
    g.drawText (t, r, j, false);
}

/** Horizontal meter bar green -> yellow -> red. */
void drawPeakBar (juce::Graphics& g, juce::Rectangle<float> bar, float frac, float holdFrac, float yellowAt, float redAt)
{
    drawRecessed (g, bar.expanded (1.0f), 3.0f, C (0xff121417));
    drawLip (g, bar.expanded (1.0f), 3.0f);
    auto lit = bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, frac));
    auto seg = [&] (float a, float b, juce::Colour c)
    {
        auto x0 = bar.getX() + bar.getWidth() * a, x1 = bar.getX() + bar.getWidth() * b;
        auto part = lit.withLeft (juce::jmax (lit.getX(), x0)).withRight (juce::jmin (lit.getRight(), x1));
        if (part.getWidth() > 0.0f)
        {
            g.setGradientFill (juce::ColourGradient (c.brighter (0.35f), 0, part.getY(), c.darker (0.35f), 0, part.getBottom(), false));
            g.fillRect (part);
        }
    };
    seg (0.0f, yellowAt, green);
    seg (yellowAt, redAt, yellow);
    seg (redAt, 1.0f, red);
    if (holdFrac > 0.005f)
    {
        const float hx = bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, holdFrac);
        g.setColour (holdFrac >= redAt ? red : text.withAlpha (0.85f));
        g.fillRect (juce::jmin (hx, bar.getRight() - 2.0f), bar.getY(), 2.0f, bar.getHeight());
    }
}
} // namespace

//==============================================================================
VistaLook::VistaLook()
{
    setColour (juce::TooltipWindow::backgroundColourId, C (0xf0101215));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, edge);
}

void VistaLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (2.0f, 2.5f);
    if (down) { drawRecessed (g, r, 6.0f, C (0xff181a1e)); return; }
    if (b.getToggleState())
    {
        const auto on = b.findColour (juce::TextButton::buttonOnColourId);
        drawRaised (g, r, 6.0f, on.brighter (0.25f), on.darker (0.3f), 0.7f);
        return;
    }
    const float lift = over && b.isEnabled() ? 0.06f : 0.0f;
    drawRaised (g, r, 6.0f, C (0xff30353d).brighter (lift), C (0xff1d2025).brighter (lift), b.isEnabled() ? 0.8f : 0.4f);
}

void VistaLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (wide (10.5f, 0.16f));
    g.setColour (b.getToggleState() ? C (0xff16181c) : b.isEnabled() ? C (0xffaab1bb) : C (0xffaab1bb).withAlpha (0.35f));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
ChoicePills::ChoicePills (VistaProcessor& p, const juce::String& paramId, juce::StringArray l, int cols)
    : proc (p), id (paramId), labels (std::move (l)), columns (cols)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int ChoicePills::getSelected() const { return (int) proc.apvts.getRawParameterValue (id)->load(); }

void ChoicePills::refresh()
{
    if (getSelected() != shown) { shown = getSelected(); repaint(); }
}

juce::Rectangle<float> ChoicePills::cell (int i) const
{
    const auto r = getLocalBounds().toFloat();
    if (columns <= 0)
    {
        const float w = r.getWidth() / (float) labels.size();
        return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
    }
    const int rows = (labels.size() + columns - 1) / columns;
    const float w = r.getWidth() / (float) columns, h = r.getHeight() / (float) rows;
    return { r.getX() + w * (float) (i % columns), r.getY() + h * (float) (i / columns), w, h };
}

void ChoicePills::paint (juce::Graphics& g)
{
    shown = getSelected();
    if (columns <= 0)
    {
        auto r = getLocalBounds().toFloat();
        drawRecessed (g, r, r.getHeight() * 0.5f, C (0xff15171b));
        drawLip (g, r, r.getHeight() * 0.5f);
    }
    for (int i = 0; i < labels.size(); ++i)
    {
        auto c = cell (i).reduced (columns > 0 ? 2.0f : 2.0f);
        const bool sel = i == shown;
        if (sel)
            drawRaised (g, c.reduced (1.0f, 1.5f), c.getHeight() * 0.5f, accent.brighter (0.08f), accent.darker (0.1f), 0.3f);
        else if (columns > 0)
            drawRaised (g, c.reduced (1.0f, 1.5f), c.getHeight() * 0.5f, C (0xff282c33), C (0xff22252b), 0.3f);
        const float fs = juce::jmin (12.0f, (float) c.getHeight() * 0.62f);
        g.setFont (sel ? juce::Font (juce::FontOptions (fs, juce::Font::bold)) : plain (fs));
        g.setColour (sel ? C (0xff1a1a1a) : C (0xff9aa1ab));
        g.drawText (labels[i], c, juce::Justification::centred, false);
    }
}

void ChoicePills::mouseUp (const juce::MouseEvent& e)
{
    if (! e.mouseWasClicked()) return;
    for (int i = 0; i < labels.size(); ++i)
        if (cell (i).contains (e.position) && i != getSelected())
        {
            auto* prm = proc.apvts.getParameter (id);
            proc.undoManager.beginNewTransaction();
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i));
            prm->endChangeGesture();
            refresh();
            return;
        }
}

//==============================================================================
StereoView::StereoView (VistaProcessor& p) : proc (p)
{
    setTooltip (u8 ("Imagen estéreo. Arriba = centro (mono). Hacia la L o la R = cargado a ese lado. "
                    "El abanico azul se abre según lo ancho de la mezcla y se inclina hacia el lado más fuerte; lo que cae adentro se pinta azul. "
                    "Lo que está fuera de fase (se cancela en mono) se pinta de rojo, en las zonas rojizas de los lados."));
    for (size_t i = 0; i < lut.size(); ++i)
        lut[i] = (juce::uint8) juce::jlimit (0, 255, (int) std::round (255.0 * (1.0 - std::exp (-(double) i / 256.0 * 1.6))));
}

juce::Rectangle<float> StereoView::screen() const
{
    return getLocalBounds().toFloat().withTrimmedTop (36.0f).withTrimmedBottom (34.0f).reduced (12.0f, 0.0f);
}

void StereoView::resized()
{
    const auto s = screen();
    bw = juce::jmax (1, juce::roundToInt (s.getWidth() * 1.5f));
    bh = juce::jmax (1, juce::roundToInt (s.getHeight() * 1.5f));
    accum.assign ((size_t) (bw * bh * 3), 0.0f);
    phosphor = juce::Image (juce::Image::RGB, bw, bh, true);
}

void StereoView::update()
{
    if (bw <= 1) return;
    const auto end = proc.getWritePosition();
    if (readPos < 0 || end < readPos || end - readPos > (juce::int64) bufL.size()) readPos = juce::jmax ((juce::int64) 0, end - (juce::int64) bufL.size());
    const int n = proc.copySamples (readPos, (int) (end - readPos), bufL.data(), bufR.data());
    readPos += n;

    for (auto& v : accum) v *= 0.78f;

    if (n > 0)
    {
        // Running powers (about 300 ms) -> correlation, balance, fan.
        double sl = 0, sr = 0, sm = 0, ss = 0, slr = 0;
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const double l = bufL[(size_t) i], r = bufR[(size_t) i];
            sl += l * l; sr += r * r; slr += l * r;
            const double m = 0.5 * (l + r), s = 0.5 * (l - r);
            sm += m * m; ss += s * s;
            pk = juce::jmax (pk, std::abs ((float) l), std::abs ((float) r));
        }
        const double rate = juce::jmax (8000.0, proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0);
        const double a = std::exp (-(double) n / (0.3 * rate));
        auto mix = [&] (double& acc, double v) { acc = a * acc + (1.0 - a) * v / (double) n; };
        mix (pL, sl); mix (pR, sr); mix (pM, sm); mix (pS, ss); mix (pLR, slr);

        st.active = pL + pR > 1.0e-9;
        if (st.active)
        {
            st.corr = (float) juce::jlimit (-1.0, 1.0, pLR / std::sqrt (juce::jmax (1.0e-20, pL * pR)));
            st.balanceDb = (float) juce::jlimit (-24.0, 24.0, 10.0 * std::log10 ((pR + 1.0e-20) / (pL + 1.0e-20)));
            st.sideMinusMidDb = (float) juce::jlimit (-60.0, 30.0, 10.0 * std::log10 ((pS + 1.0e-20) / (pM + 1.0e-20)));
            st.halfAngle = (float) std::atan (std::sqrt (pS / juce::jmax (1.0e-20, pM)));
            const double ql = std::sqrt (pL), qr = std::sqrt (pR);
            st.tilt = (float) std::atan ((qr - ql) / juce::jmax (1.0e-20, qr + ql));
            st.outOfPhase = (float) juce::jlimit (0.0, 1.0, (pS - pM) / juce::jmax (1.0e-20, pS + pM));
        }

        peak = juce::jmax (pk, peak * 0.94f, 1.0e-4f);
        const float cx = (float) bw * 0.5f, cy = (float) bh * 0.5f, radius = (float) juce::jmin (bw, bh) * 0.46f;
        const float gain = radius * 0.92f / (peak * 1.41421356f);
        const float energy = 0.6f * juce::jmin (1.0f, std::sqrt (900.0f / (float) n));
        // Red only when the mix really goes out of phase (as in LACH Phase Prism).
        const float badness = juce::jlimit (0.0f, 1.0f, (0.5f - st.corr) / 0.6f);
        const float half = st.halfAngle, tilt = st.tilt;
        for (int i = 0; i < n; ++i)
        {
            const float l = bufL[(size_t) i], r = bufR[(size_t) i];
            float x = (r - l) * 0.70710678f, y = (l + r) * 0.70710678f;
            const float px = cx + x * gain, py = cy - y * gain;
            const int x0 = (int) std::floor (px), y0 = (int) std::floor (py);
            if (x0 < 0 || y0 < 0 || x0 >= bw - 1 || y0 >= bh - 1) continue;
            if (y < 0.0f) { x = -x; y = -y; }
            float cr = 0.62f, cg = 0.68f, cb = 0.80f;                     // grey-white
            const float ang = std::atan2 (x, y);
            if (std::abs (ang - tilt) <= half) { cr = 0.20f; cg = 0.55f; cb = 1.00f; }   // inside the fan: blue
            const float sd = std::abs (l - r), m = std::abs (l + r);
            if (badness > 0.0f && sd > m)
            {
                const float t = badness * juce::jlimit (0.0f, 1.0f, 2.0f * (sd - m) / (sd + m + 1.0e-9f));
                cr += (1.25f - cr) * t; cg += (0.30f - cg) * t; cb += (0.25f - cb) * t;
            }
            cr *= energy; cg *= energy; cb *= energy;
            const float fx = px - (float) x0, fy = py - (float) y0;
            const float w[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
            const int idx[4] = { y0 * bw + x0, y0 * bw + x0 + 1, (y0 + 1) * bw + x0, (y0 + 1) * bw + x0 + 1 };
            for (int k = 0; k < 4; ++k)
            {
                float* d = accum.data() + idx[k] * 3;
                d[0] += cr * w[k]; d[1] += cg * w[k]; d[2] += cb * w[k];
            }
        }
    }
    else if (proc.isPaused() == false)
    {
        // Silence: let the numbers fall back.
        pL *= 0.9; pR *= 0.9; pM *= 0.9; pS *= 0.9; pLR *= 0.9;
        if (pL + pR < 1.0e-9) st.active = false;
    }

    // Widest opening held for 2 s, then falls.
    if (st.active && st.halfAngle >= holdAngle) { holdAngle = st.halfAngle; holdTicks = 60; }
    else if (--holdTicks <= 0) holdAngle = juce::jmax (st.active ? st.halfAngle : 0.0f, holdAngle - 0.01f);

    juce::Image::BitmapData bd (phosphor, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < bh; ++y)
    {
        auto* row = bd.getLinePointer (y);
        const float* a = accum.data() + y * bw * 3;
        const float* up = accum.data() + juce::jmax (0, y - 1) * bw * 3;
        const float* dn = accum.data() + juce::jmin (bh - 1, y + 1) * bw * 3;
        for (int x = 0; x < bw; ++x)
        {
            const int xl = juce::jmax (0, x - 1) * 3, xr = juce::jmin (bw - 1, x + 1) * 3, xc = x * 3;
            auto* px = row + x * bd.pixelStride;
            for (int c = 0; c < 3; ++c)
            {
                const float v = a[xc + c] + 0.18f * (a[xl + c] + a[xr + c] + up[xc + c] + dn[xc + c]);
                px[2 - c] = lut[(size_t) juce::jmin ((int) lut.size() - 1, (int) (v * 256.0f))];
            }
        }
    }
    repaint();
}

void StereoView::paint (juce::Graphics& g)
{
    drawLabel (g, u8 ("IMAGEN ESTÉREO"), 16.0f, 12.0f);
    const auto s = screen();
    drawRecessed (g, s, 10.0f, well);
    drawLip (g, s, 10.0f);
    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (s, 10.0f);
    g.reduceClipRegion (clip);

    const auto c = s.getCentre();
    const float R = juce::jmin (s.getWidth(), s.getHeight()) * 0.46f;
    const float d = R * 0.70710678f;
    // Out-of-phase zones (left and right wedges), faintly red.
    {
        juce::Path zones;
        for (float side : { -1.0f, 1.0f })
        {
            zones.startNewSubPath (c);
            zones.addCentredArc (c.x, c.y, R, R, 0.0f, side * juce::MathConstants<float>::pi * 0.25f,
                                 side * juce::MathConstants<float>::pi * 0.75f, false);
            zones.closeSubPath();
        }
        g.setColour (red.withAlpha (0.08f));
        g.fillPath (zones);
    }
    g.setColour (C (0xff23272d));
    g.drawLine (c.x, c.y - R, c.x, c.y + R, 1.0f);
    g.drawLine (c.x - R, c.y, c.x + R, c.y, 1.0f);
    g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d, 1.0f);
    g.drawLine (c.x + d, c.y - d, c.x - d, c.y + d, 1.0f);

    g.drawImage (phosphor, s, juce::RectanglePlacement::stretchToFit);

    // The fan.
    if (st.active)
    {
        const float fr = R * 0.98f;
        const float half = juce::jlimit (0.01f, juce::MathConstants<float>::halfPi, st.halfAngle);
        juce::Path fan;
        fan.startNewSubPath (c);
        fan.addCentredArc (c.x, c.y, fr, fr, 0.0f, st.tilt - half, st.tilt + half, false);
        fan.closeSubPath();
        g.setGradientFill (juce::ColourGradient (blue.withAlpha (0.08f), c.x, c.y, blue.withAlpha (0.24f), c.x, c.y - fr, false));
        g.fillPath (fan);
        g.setColour (blue);
        g.strokePath (fan, juce::PathStrokeType (2.0f, juce::PathStrokeType::mitered));
        // Widest recent opening (dashed).
        const float hh = juce::jlimit (0.0f, juce::MathConstants<float>::halfPi, holdAngle);
        juce::Path dashes;
        for (float a : { st.tilt - hh, st.tilt + hh })
        {
            juce::Path ln;
            ln.startNewSubPath (c);
            ln.lineTo (c.x + std::sin (a) * fr, c.y - std::cos (a) * fr);
            const float dl[] = { 3.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashes, ln, dl, 2);
        }
        g.setColour (blue.withAlpha (0.65f));
        g.fillPath (dashes);
        g.setColour (blue);
        g.fillEllipse (c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f);
    }

    g.setFont (wide (9.0f, 0.1f));
    g.setColour (textFaint);
    g.drawText ("MONO", juce::Rectangle<float> (c.x - 30, c.y - R - 14, 60, 12), juce::Justification::centred, false);
    g.drawText ("L", juce::Rectangle<float> (c.x - d - 16, c.y - d - 14, 12, 12), juce::Justification::centred, false);
    g.drawText ("R", juce::Rectangle<float> (c.x + d + 4, c.y - d - 14, 12, 12), juce::Justification::centred, false);
    g.setColour (red.withAlpha (0.6f));
    g.drawText ("FUERA DE FASE", juce::Rectangle<float> (s.getX() + 6, c.y + 6, 120, 12), juce::Justification::centredLeft, false);
    g.drawText ("FUERA DE FASE", juce::Rectangle<float> (s.getRight() - 126, c.y + 6, 120, 12), juce::Justification::centredRight, false);
    g.restoreState();

    // Numbers under the screen.
    auto row = getLocalBounds().toFloat().removeFromBottom (30.0f).reduced (16.0f, 4.0f);
    const float w3 = row.getWidth() / 3.0f;
    auto item = [&] (int i, const juce::String& name, const juce::String& value, juce::Colour vc)
    {
        auto r = juce::Rectangle<float> (row.getX() + w3 * (float) i, row.getY(), w3, row.getHeight());
        g.setFont (plain (11.0f));
        g.setColour (textDim);
        g.drawText (name, r, juce::Justification::centredLeft, false);
        const float nw = juce::GlyphArrangement::getStringWidth (plain (11.0f), name) + 5.0f;
        g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
        g.setColour (vc);
        g.drawText (value, r.withTrimmedLeft (nw), juce::Justification::centredLeft, false);
    };
    const bool on = st.active;
    item (0, "Ancho", on ? juce::String (juce::roundToInt (st.halfAngle / juce::MathConstants<float>::pi * 400.0f)) + " %" : u8 ("\xe2\x80\x94"), text);
    item (1, "Fase", on ? juce::String (juce::roundToInt (st.outOfPhase * 100.0f)) + " %" : u8 ("\xe2\x80\x94"), on && st.outOfPhase > 0.005f ? red : text);
    const juce::String bal = ! on ? u8 ("\xe2\x80\x94") : std::abs (st.balanceDb) < 0.05f ? juce::String ("centro")
                           : (st.balanceDb > 0 ? "R +" : "L +") + juce::String (std::abs (st.balanceDb), 1).replaceCharacter ('.', ',');
    item (2, "Bal.", bal, text);
}

//==============================================================================
BalanceView::BalanceView (VistaProcessor& p, const StereoView& s) : proc (p), stereo (s)
{
    setTooltip (u8 ("Correlación: +1 igual en los dos lados (mono), 0 muy ancho, negativo = se cancela en mono. "
                    "Balance: qué lado suena más fuerte. Mid/Side: cuánto de la mezcla es lados frente al centro. "
                    "Pico real: el True Peak de cada lado (con sobremuestreo 4x), la rayita marca el más alto de los últimos segundos."));
}

void BalanceView::update()
{
    for (int c = 0; c < 2; ++c)
    {
        tp[c] = proc.getTruePeakNow (c);
        if (tp[c] >= tpHold[c]) { tpHold[c] = tp[c]; tpHoldTicks[c] = 90; }
        else if (--tpHoldTicks[c] <= 0) tpHold[c] = juce::jmax (tp[c], tpHold[c] - 0.6f);
    }
    repaint();
}

void BalanceView::paint (juce::Graphics& g)
{
    const auto& st = stereo.state();
    auto bar = [&] (float y, const juce::String& title, float value, const juce::String& valueText, juce::Colour col)
    {
        g.setFont (wide (9.5f, 0.12f));
        g.setColour (textDim);
        g.drawText (title, juce::Rectangle<float> (16, y, 160, 12), juce::Justification::centredLeft, false);
        g.setColour (text);
        g.drawText (valueText, juce::Rectangle<float> (130, y, 120, 12), juce::Justification::centredRight, false);
        auto r = juce::Rectangle<float> (16, y + 17, 234, 8);
        drawRecessed (g, r.expanded (1.0f), 3.0f, C (0xff121417));
        drawLip (g, r.expanded (1.0f), 3.0f);
        const float cx = r.getCentreX(), x = r.getX() + r.getWidth() * (juce::jlimit (-1.0f, 1.0f, value) + 1.0f) * 0.5f;
        g.setColour (textFaint);
        g.fillRect (cx - 0.5f, r.getY() - 3, 1.0f, r.getHeight() + 6);
        if (st.active)
        {
            g.setGradientFill (juce::ColourGradient (col.brighter (0.35f), 0, r.getY(), col.darker (0.35f), 0, r.getBottom(), false));
            g.fillRect (juce::Rectangle<float> (juce::jmin (x, cx), r.getY(), std::abs (x - cx), r.getHeight()));
            g.setColour (juce::Colours::white);
            g.fillRect (x - 1.0f, r.getY() - 3, 2.0f, r.getHeight() + 6);
        }
    };
    const auto corrCol = st.corr < 0.0f ? red : st.corr < 0.3f ? yellow : green;
    bar (12, u8 ("CORRELACIÓN"), st.corr, st.active ? num (st.corr, 2, true) : u8 ("\xe2\x80\x94"), corrCol);
    const juce::String balText = ! st.active ? u8 ("\xe2\x80\x94") : std::abs (st.balanceDb) < 0.05f ? juce::String ("centro")
        : (st.balanceDb > 0 ? "R +" : "L +") + juce::String (std::abs (st.balanceDb), 1).replaceCharacter ('.', ',') + " dB";
    bar (50, u8 ("BALANCE  L \xe2\x86\x94 R"), st.balanceDb / 6.0f, balText, blue);
    // Mid/side: centre = side as loud as mid; left = mostly mid (narrow), right = more side.
    bar (88, u8 ("MID \xe2\x86\x94 SIDE"), juce::jlimit (-1.0f, 1.0f, st.sideMinusMidDb / 24.0f),
         st.active ? "Side " + num (st.sideMinusMidDb, 1, true) + " dB" : u8 ("\xe2\x80\x94"), purple);

    g.setFont (wide (9.5f, 0.12f));
    g.setColour (textDim);
    g.drawText ("PICO REAL (dBTP)", juce::Rectangle<float> (16, 128, 200, 12), juce::Justification::centredLeft, false);
    auto frac = [] (float db) { return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f); };   // -60 .. +3
    for (int c = 0; c < 2; ++c)
    {
        const float y = 146.0f + (float) c * 17.0f;
        g.setFont (plain (10.0f));
        g.setColour (textFaint);
        g.drawText (c == 0 ? "L" : "R", juce::Rectangle<float> (16, y - 1, 10, 11), juce::Justification::centredLeft, false);
        drawPeakBar (g, { 30, y, 172, 9 }, frac (tp[c]), frac (tpHold[c]), frac (-6.0f), frac (-1.0f));
        g.setColour (tpHold[c] > proc.currentTarget().truePeakMax ? red : text);
        g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)));
        g.drawText (num (tpHold[c]), juce::Rectangle<float> (204, y - 2, 46, 13), juce::Justification::centredRight, false);
    }
}

//==============================================================================
SpectrumView::SpectrumView (VistaProcessor& p)
    : proc (p),
      mode (p, "specmode", { "Barras", "Curva" }),
      chans (p, "specch", { "Mono", "L/R", "Todo" })
{
    setTooltip (u8 ("Espectro por tercios de octava (31 bandas, de 20 Hz a 20 kHz). Barras o Curva; Mono = la suma de los dos lados, "
                    "L/R = cada lado por separado (L azul, R dorado), Todo = la suma en barras y encima las líneas de L y R. La rayita arriba de cada barra es el máximo reciente."));
    mode.setTooltip (u8 ("Cómo se dibuja el espectro: barras o una curva."));
    chans.setTooltip (u8 ("Mono: la suma de los dos lados. L/R: cada lado por separado. Todo: las tres a la vez."));
    addAndMakeVisible (mode);
    addAndMakeVisible (chans);
    for (int i = 0; i < size; ++i)
        window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) size);
    for (auto& a : shown) a.fill (-120.0f);
    for (auto& a : caps) a.fill (-120.0f);
}

void SpectrumView::resized()
{
    chans.setBounds (getWidth() - 14 - 150, 10, 150, 26);
    mode.setBounds (getWidth() - 14 - 150 - 8 - 116, 10, 116, 26);
}

static const char* bandLabel (int k)
{
    static const char* n[] = { "20", "25", "31", "40", "50", "63", "80", "100", "125", "160", "200", "250", "315", "400", "500", "630",
                               "800", "1k", "1.2k", "1.6k", "2k", "2.5k", "3.1k", "4k", "5k", "6.3k", "8k", "10k", "12k", "16k", "20k" };
    return n[k];
}

void SpectrumView::analyse (const float* x, std::array<float, numBands>& out)
{
    for (int i = 0; i < size; ++i) work[(size_t) i] = x[i] * window[(size_t) i];
    std::fill (work.begin() + size, work.end(), 0.0f);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);
    double sw2 = 0.0;
    for (auto w : window) sw2 += (double) w * w;
    const double norm = 4.0 / ((double) size * sw2);
    for (int k = 0; k < numBands; ++k)
    {
        double p = 0.0;
        for (int b = bins[(size_t) k].first; b <= bins[(size_t) k].second; ++b) p += (double) work[(size_t) b] * work[(size_t) b];
        p *= binScale[(size_t) k];
        out[(size_t) k] = (float) (10.0 * std::log10 (p * norm + 1.0e-14));
    }
}

void SpectrumView::update()
{
    mode.refresh();
    chans.refresh();
    const double rate = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    if (rate != lastRate)
    {
        lastRate = rate;
        const double df = rate / (double) size;
        for (int k = 0; k < numBands; ++k)
        {
            const double fc = 1000.0 * std::pow (2.0, (k - 17) / 3.0);
            const int lo = (int) std::ceil (fc * std::pow (2.0, -1.0 / 6.0) / df), hi = (int) std::floor (fc * std::pow (2.0, 1.0 / 6.0) / df);
            if (hi >= lo && lo >= 1) { bins[(size_t) k] = { lo, juce::jmin (hi, size / 2 - 1) }; binScale[(size_t) k] = 1.0f; }
            else
            {
                // Band narrower than one FFT bin: use the nearest bin, scaled to the band's width.
                const int b = juce::jlimit (1, size / 2 - 1, (int) std::round (fc / df));
                bins[(size_t) k] = { b, b };
                binScale[(size_t) k] = (float) ((fc * (std::pow (2.0, 1.0 / 6.0) - std::pow (2.0, -1.0 / 6.0))) / df);
            }
        }
    }
    const auto end = proc.getWritePosition();
    const int n = proc.copySamples (end - size, size, l.data(), r.data());
    // Always works out the three: 0 = L, 1 = R, 2 = mono (both sides added).
    std::array<std::array<float, numBands>, 3> now;
    if (n == size)
    {
        analyse (l.data(), now[0]);
        analyse (r.data(), now[1]);
        for (int i = 0; i < size; ++i) m[(size_t) i] = 0.5f * (l[(size_t) i] + r[(size_t) i]);
        analyse (m.data(), now[2]);
    }
    else for (auto& a : now) a.fill (-120.0f);
    if (proc.isPaused()) now = shown;
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < numBands; ++k)
        {
            auto& s = shown[(size_t) c][(size_t) k];
            s = juce::jmax (now[(size_t) c][(size_t) k], s - 1.0f);          // falls ~15 dB/s
            auto& cap = caps[(size_t) c][(size_t) k];
            if (s >= cap) { cap = s; capTicks[(size_t) c][(size_t) k] = 20; }
            else if (--capTicks[(size_t) c][(size_t) k] <= 0) cap = juce::jmax (s, cap - 0.6f);
        }
    repaint();
}

void SpectrumView::paint (juce::Graphics& g)
{
    drawLabel (g, u8 ("ESPECTRO · 1/3 DE OCTAVA"), 16.0f, 14.0f);
    const float L = 34.0f, T = 48.0f, W = (float) getWidth() - 34.0f - 46.0f, H = (float) getHeight() - 48.0f - 30.0f;
    const float top = 0.0f, bottom = -72.0f;
    auto yOf = [&] (float db) { return T + H * juce::jlimit (0.0f, 1.0f, (top - db) / (top - bottom)); };
    {
        auto plot = juce::Rectangle<float> (L - 8, T - 18, W + 12, H + 22);
        drawRecessed (g, plot, 8.0f, C (0xff111316));
        drawLip (g, plot, 8.0f);
    }
    g.setFont (plain (9.5f));
    for (float db = 0.0f; db >= bottom; db -= 12.0f)
    {
        g.setColour (line);
        g.drawHorizontalLine ((int) yOf (db), L, L + W);
        g.setColour (textFaint);
        g.drawText (num (db, 0), juce::Rectangle<float> (L + W + 9, yOf (db) - 6, 36, 12), juce::Justification::centredLeft, false);
    }
    const float bw = W / (float) numBands;
    const bool bars = mode.getSelected() == 0;
    const int sel = chans.getSelected();            // 0 mono, 1 L/R, 2 todo
    const C colL (0xff6fb0e8), colR = accent, colM (0xff6f8fb8);
    for (int k = 0; k < numBands; ++k)
        if (k % 3 == 0 || k == numBands - 1)
        {
            g.setColour (textFaint);
            g.drawText (bandLabel (k), juce::Rectangle<float> (L + bw * (float) k - 6, T + H + 6, bw + 12, 12), juce::Justification::centred, false);
        }
    auto curve = [&] (int c, bool fill, juce::Colour col, float thick)
    {
        juce::Path p, area;
        for (int k = 0; k < numBands; ++k)
        {
            const float x = L + bw * ((float) k + 0.5f), y = yOf (shown[(size_t) c][(size_t) k]);
            if (k == 0) { p.startNewSubPath (x, y); area.startNewSubPath (x, T + H); area.lineTo (x, y); }
            else
            {
                const float px = L + bw * ((float) k - 0.5f), py = yOf (shown[(size_t) c][(size_t) k - 1]);
                p.cubicTo (px + bw * 0.5f, py, x - bw * 0.5f, y, x, y);
                area.cubicTo (px + bw * 0.5f, py, x - bw * 0.5f, y, x, y);
            }
        }
        if (fill)
        {
            area.lineTo (L + bw * ((float) numBands - 0.5f), T + H);
            area.closeSubPath();
            g.setGradientFill (juce::ColourGradient (col.withAlpha (0.35f), 0, T, col.withAlpha (0.02f), 0, T + H, false));
            g.fillPath (area);
        }
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved));
    };
    auto barsOf = [&] (int c, juce::Colour col, int slot, int slots)
    {
        for (int k = 0; k < numBands; ++k)
        {
            const float w = (bw - 3.0f) / (float) slots, x = L + bw * (float) k + 1.5f + (float) slot * w;
            const float y = yOf (shown[(size_t) c][(size_t) k]);
            g.setGradientFill (juce::ColourGradient (col.brighter (0.6f), 0, T, col.darker (0.5f), 0, T + H, false));
            g.fillRect (juce::Rectangle<float> (x, y, w, T + H - y));
            g.setColour (col.brighter (0.8f));
            g.fillRect (x, yOf (caps[(size_t) c][(size_t) k]) - 2.0f, w, 2.0f);
        }
    };
    if (sel == 0)
    {
        if (bars) barsOf (2, colL, 0, 1); else curve (2, true, colL, 2.0f);
    }
    else if (sel == 1)
    {
        if (bars) { barsOf (0, colL, 0, 2); barsOf (1, colR, 1, 2); }
        else { curve (0, true, colL, 2.0f); curve (1, true, colR, 2.0f); }
    }
    else
    {
        // Todo: the sum underneath (bars or filled curve), L and R as lines on top.
        if (bars) barsOf (2, colM, 0, 1); else curve (2, true, colM, 2.0f);
        curve (0, false, colL.brighter (0.3f), 1.6f);
        curve (1, false, colR, 1.6f);
    }
    if (sel > 0)
    {
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        float x = L;
        if (sel == 2) { g.setColour (colM.brighter (0.4f)); g.drawText ("MONO", juce::Rectangle<float> (x, T - 14, 40, 12), juce::Justification::centredLeft, false); x += 42; }
        g.setColour (colL.brighter (0.3f)); g.drawText ("L", juce::Rectangle<float> (x, T - 14, 14, 12), juce::Justification::centredLeft, false);
        g.setColour (colR); g.drawText ("R", juce::Rectangle<float> (x + 16, T - 14, 14, 12), juce::Justification::centredLeft, false);
    }
}

//==============================================================================
HistoryView::HistoryView (VistaProcessor& p)
    : proc (p),
      range (p, "range", { "1 min", "5 min", u8 ("Canción") })
{
    setTooltip (u8 ("Historia del volumen. La línea dorada es el volumen corto (3 s), la gris el momentáneo; la franja verde es el objetivo. "
                    "La barrita de la izquierda (M) es el volumen de este instante."));
    range.setTooltip (u8 ("Cuánto tiempo se ve: el último minuto, los últimos 5 minutos o toda la canción."));
    addAndMakeVisible (range);
}

void HistoryView::resized()
{
    range.setBounds (getWidth() - 14 - 186, 10, 186, 26);
}

int HistoryView::visibleSteps() const
{
    const int sel = range.getSelected();
    if (sel == 0) return 600;
    if (sel == 1) return 3000;
    return juce::jmax (600, (int) proc.getStats().shortHistory().size());
}

void HistoryView::update()
{
    range.refresh();
    repaint();
}

void HistoryView::paint (juce::Graphics& g)
{
    drawLabel (g, "HISTORIA DE VOLUMEN", 16.0f, 16.0f);
    auto area = getLocalBounds().toFloat().withTrimmedTop (44.0f).reduced (12.0f, 6.0f);
    paintGraph (g, area);
}

void HistoryView::paintGraph (juce::Graphics& g, juce::Rectangle<float> a)
{
    const auto& t = proc.currentTarget();
    const float top = t.lufs + 12.0f, bottom = t.lufs - 24.0f;
    const float L = a.getX() + 26.0f, T = a.getY() + 4.0f, W = a.getRight() - 40.0f - L, H = a.getHeight() - 26.0f;
    auto yOf = [&] (float v) { return T + H * juce::jlimit (0.0f, 1.0f, (top - v) / (top - bottom)); };
    {
        auto plot = juce::Rectangle<float> (L - 6, T - 6, W + 12, H + 12);
        drawRecessed (g, plot, 8.0f, C (0xff111316));
        drawLip (g, plot, 8.0f);
    }
    g.setFont (plain (9.5f));
    for (float v = std::ceil (top / 6.0f) * 6.0f; v >= bottom; v -= 6.0f)
    {
        if (v > top) continue;
        g.setColour (line);
        g.drawHorizontalLine ((int) yOf (v), L, L + W);
        g.setColour (textFaint);
        g.drawText (num (v, 0), juce::Rectangle<float> (L + W + 10, yOf (v) - 6, 34, 12), juce::Justification::centredLeft, false);
    }
    // Target band.
    g.setColour (green.withAlpha (0.10f));
    g.fillRect (juce::Rectangle<float> (L, yOf (t.lufs + t.tolerance), W, yOf (t.lufs - t.tolerance) - yOf (t.lufs + t.tolerance)));
    {
        juce::Path dl;
        dl.startNewSubPath (L, yOf (t.lufs));
        dl.lineTo (L + W, yOf (t.lufs));
        juce::Path dashed;
        const float d[] = { 4.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, dl, d, 2);
        g.setColour (green);
        g.fillPath (dashed);
        g.setFont (plain (10.0f));
        g.drawText ("objetivo " + num (t.lufs, 0), juce::Rectangle<float> (L + 4, yOf (t.lufs) - 15, 120, 12), juce::Justification::centredLeft, false);
    }

    const auto& st = proc.getStats().shortHistory();
    const auto& mo = proc.getStats().momentaryHistory();
    const int steps = visibleSteps();
    const int count = (int) st.size();
    const float dx = W / (float) steps;
    // Group values per pixel column (fast for long songs).
    const int per = juce::jmax (1, (int) std::floor (1.0f / dx));
    auto build = [&] (const std::vector<float>& h, juce::Path& p, juce::Path* fill)
    {
        bool open = false;
        float lastX = L;
        const int first = juce::jmax (0, count - steps);
        for (int i = first; i < count; i += per)
        {
            float v = lvis::silence;
            for (int k = i; k < juce::jmin (count, i + per); ++k) v = juce::jmax (v, h[(size_t) k]);
            const float x = L + W - (float) (count - 1 - i) * dx;
            if (v < -70.0f) { if (open && fill) { fill->lineTo (lastX, T + H); fill->closeSubPath(); } open = false; continue; }
            const float y = yOf (v);
            if (! open)
            {
                p.startNewSubPath (x, y);
                if (fill) { fill->startNewSubPath (x, T + H); fill->lineTo (x, y); }
                open = true;
            }
            else { p.lineTo (x, y); if (fill) fill->lineTo (x, y); }
            lastX = x;
        }
        if (open && fill) { fill->lineTo (lastX, T + H); fill->closeSubPath(); }
    };
    juce::Path mp, sp, sf;
    build (mo, mp, nullptr);
    build (st, sp, &sf);
    g.setColour (C (0xffa0aab9).withAlpha (0.35f));
    g.strokePath (mp, juce::PathStrokeType (1.0f));
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.32f), 0, T, accent.withAlpha (0.0f), 0, T + H, false));
    g.fillPath (sf);
    g.setColour (accent);
    g.strokePath (sp, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Momentary bar at the left.
    const auto mom = proc.getMomentaryNow();
    auto mb = juce::Rectangle<float> (a.getX(), T, 12.0f, H);
    drawRecessed (g, mb.expanded (1.5f), 3.0f, C (0xff111316));
    drawLip (g, mb.expanded (1.5f), 3.0f);
    if (mom > bottom)
    {
        const auto mc = targetColour (mom - t.lufs, t.tolerance);
        g.setGradientFill (juce::ColourGradient (mc.brighter (0.35f), mb.getX(), 0, mc.darker (0.35f), mb.getRight(), 0, false));
        g.fillRect (mb.withTop (yOf (mom)));
    }
    g.setFont (plain (9.5f));
    g.setColour (textFaint);
    g.drawText ("M", juce::Rectangle<float> (a.getX(), T + H + 4, 12, 12), juce::Justification::centred, false);
    const char* from[] = { "hace 1 min", "hace 5 min", "inicio" };
    g.drawText (from[range.getSelected()], juce::Rectangle<float> (L, T + H + 4, 100, 12), juce::Justification::centredLeft, false);
    g.drawText ("ahora", juce::Rectangle<float> (L + W - 60, T + H + 4, 60, 12), juce::Justification::centredRight, false);
    g.setColour (accent);
    g.drawText (u8 ("\xe2\x80\x94 Corto (3 s)"), juce::Rectangle<float> (L + 110, T + H + 4, 90, 12), juce::Justification::centredLeft, false);
    g.setColour (C (0xffa0aab9));
    g.drawText (u8 ("\xe2\x80\x94 Momentáneo"), juce::Rectangle<float> (L + 200, T + H + 4, 100, 12), juce::Justification::centredLeft, false);
}

//==============================================================================
VuView::VuView (VistaProcessor& p) : proc (p)
{
    setTooltip (u8 ("Vúmetro de cada lado, con la velocidad de un VU clásico (300 ms): muestra el cuerpo del sonido, no los picos. "
                    "0 VU = −18 dBFS (puedes cambiarlo a −14 o −10 arriba a la derecha). Lo sano en una mezcla es que la aguja baile alrededor de 0 y entre poco en la zona roja. "
                    "La rayita marca lo más alto de los últimos segundos."));
}

float VuView::reference() const
{
    const float refs[] = { -18.0f, -14.0f, -10.0f };
    return refs[juce::jlimit (0, 2, (int) proc.apvts.getRawParameterValue ("vuref")->load())];
}

void VuView::update()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    const float dt = lastTime > 0.0 ? (float) juce::jlimit (0.001, 0.1, now - lastTime) : 1.0f / 30.0f;
    lastTime = now;
    // Critically damped needle: reaches 99 % in about 300 ms, like a real VU.
    const float w = 15.5f;
    for (int c = 0; c < 2; ++c)
    {
        const float target = juce::jlimit (-22.0f, 5.0f, vuOf (proc.getVuLevel (c)) - 18.0f - reference());
        const int steps = 4;
        const float h = dt / (float) steps;
        for (int k = 0; k < steps; ++k)
        {
            const float acc = w * w * (target - pos[c]) - 2.0f * w * vel[c];
            vel[c] += acc * h;
            pos[c] += vel[c] * h;
        }
        pos[c] = juce::jlimit (-22.0f, 5.0f, pos[c]);
        if (pos[c] >= peakHold[c]) { peakHold[c] = pos[c]; peakTicks[c] = 75; }
        else if (--peakTicks[c] <= 0) peakHold[c] = juce::jmax (pos[c], peakHold[c] - 0.4f);
    }
    repaint();
}

void VuView::paint (juce::Graphics& g)
{
    // One wide, flat dial with two glowing bands: L outside, R inside.
    const auto r = getLocalBounds().toFloat();
    drawRecessed (g, r, 8.0f, C (0xff0b0d10));
    drawLip (g, r, 8.0f);
    juce::Graphics::ScopedSaveState ss (g);
    juce::Path clip;
    clip.addRoundedRectangle (r, 8.0f);
    g.reduceClipRegion (clip);

    const float a0 = -0.62f, a1 = 0.62f;                              // radians from 12 o'clock
    const float rad = (r.getWidth() * 0.5f - 24.0f) / std::sin (a1);
    const juce::Point<float> pv (r.getCentreX(), r.getY() + 21.0f + rad);
    auto angOf = [&] (float vu)
    {
        // A VU scale is not linear in dB: more room near 0 VU.
        const float p = std::pow (10.0f, juce::jlimit (-20.0f, 3.0f, vu) / 20.0f);
        const float t = (p - 0.1f) / (std::pow (10.0f, 0.15f) - 0.1f);
        return a0 + (a1 - a0) * t;
    };
    auto pt = [&] (float ang, float rr) { return juce::Point<float> (pv.x + std::sin (ang) * rr, pv.y - std::cos (ang) * rr); };
    const C cyan (0xff7cc4f0);
    auto colOf = [&] (float vu) { return vu >= 0.0f ? red : (vu >= -3.0f ? accent : cyan); };

    // Scale: ticks and numbers over the outer band.
    g.setFont (plain (8.5f));
    for (float v : { -20.0f, -10.0f, -7.0f, -5.0f, -3.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, 3.0f })
    {
        const float an = angOf (v);
        const bool major = v == -20.0f || v == -10.0f || v == -5.0f || v == -3.0f || v == -1.0f || v == 0.0f || v == 3.0f;
        g.setColour ((v >= 0.0f ? red : cyan).withAlpha (major ? 0.7f : 0.35f));
        g.drawLine (juce::Line<float> (pt (an, rad - 1.0f), pt (an, rad + (major ? 4.0f : 2.0f))), 1.0f);
        if (major)
        {
            const auto tp = pt (an, rad + 11.0f);
            g.setColour ((v >= 0.0f ? red : textDim).withAlpha (0.9f));
            g.drawText (v > 0 ? "+" + juce::String ((int) v) : (v < 0 ? minus + juce::String ((int) -v) : juce::String ("0")),
                        juce::Rectangle<float> (tp.x - 12, tp.y - 6, 24, 12), juce::Justification::centred, false);
        }
    }

    const int segs = 34;
    for (int ch = 0; ch < 2; ++ch)
    {
        const float br = rad - 9.0f - (float) ch * 15.0f;              // band radius
        const float v = pos[ch];
        for (int i = 0; i < segs; ++i)
        {
            const float sa = a0 + (a1 - a0) * ((float) i + 0.12f) / (float) segs;
            const float sb = a0 + (a1 - a0) * ((float) i + 0.88f) / (float) segs;
            const float mid = a0 + (a1 - a0) * ((float) i + 0.5f) / (float) segs;
            float segVu = -20.0f;
            for (float test = -20.0f; test <= 3.0f; test += 0.25f) if (angOf (test) <= mid) segVu = test;
            const auto col = colOf (segVu);
            juce::Path seg;
            seg.addCentredArc (pv.x, pv.y, br, br, 0.0f, sa, sb, true);
            if (mid <= angOf (v) && v > -20.5f)
            {
                g.setColour (col.withAlpha (0.2f));
                g.strokePath (seg, juce::PathStrokeType (14.0f));
                g.setColour (col.withAlpha (0.95f));
                g.strokePath (seg, juce::PathStrokeType (8.0f));
            }
            else
            {
                g.setColour (col.withAlpha (0.09f));
                g.strokePath (seg, juce::PathStrokeType (8.0f));
            }
        }
        // Pointer: a bright glowing bar across the band at the needle position.
        const float an = angOf (v);
        const auto colN = colOf (v);
        g.setColour (colN.withAlpha (0.35f));
        g.drawLine (juce::Line<float> (pt (an, br - 8.0f), pt (an, br + 8.0f)), 5.0f);
        g.setColour (juce::Colours::white);
        g.drawLine (juce::Line<float> (pt (an, br - 6.0f), pt (an, br + 6.0f)), 1.6f);
        // Peak hold.
        const float ah = angOf (peakHold[ch]);
        g.setColour (colOf (peakHold[ch]).withAlpha (0.9f));
        g.drawLine (juce::Line<float> (pt (ah, br - 5.0f), pt (ah, br + 5.0f)), 1.2f);
        // Side name at the start of the band.
        const auto lp = pt (a0 - 0.07f, br);
        g.setFont (wide (9.0f, 0.1f));
        g.setColour (textDim);
        g.drawText (ch == 0 ? "L" : "R", juce::Rectangle<float> (lp.x - 14, lp.y - 6, 12, 12), juce::Justification::centred, false);
    }

    // Glass reflection.
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.06f), r.getX(), r.getY(),
                                             juce::Colours::transparentWhite, r.getX(), r.getCentreY(), false));
    g.fillRect (r.withHeight (r.getHeight() * 0.5f));

    // Values.
    g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
    for (int ch = 0; ch < 2; ++ch)
    {
        const float v = pos[ch];
        auto box = juce::Rectangle<float> (ch == 0 ? r.getX() + 10 : r.getRight() - 70, r.getBottom() - 18, 60, 14);
        g.setColour (v > -20.5f ? colOf (v) : textFaint);
        g.drawText ((ch == 0 ? "L " : "R ") + (v > -20.5f ? num (v, 1, true) : u8 ("\xe2\x80\x94")), box,
                    ch == 0 ? juce::Justification::centredLeft : juce::Justification::centredRight, false);
    }
    g.setFont (wide (8.0f, 0.25f));
    g.setColour (textFaint);
    g.drawText ("VU", juce::Rectangle<float> (r.getCentreX() - 15, r.getBottom() - 18, 30, 14), juce::Justification::centred, false);
}

//==============================================================================
NumbersView::NumbersView (VistaProcessor& p, const StereoView& s)
    : proc (p), stereo (s),
      vuRef (p, "vuref", { u8 ("\xe2\x88\x92" "18"), u8 ("\xe2\x88\x92" "14"), u8 ("\xe2\x88\x92" "10") }), vu (p)
{
    vuRef.setTooltip (u8 ("A cuántos dBFS marca 0 el vúmetro. −18: lo clásico para grabar y mezclar. −14 o −10: para un máster fuerte, así la aguja no se queda pegada arriba."));
    addAndMakeVisible (vuRef);
    addAndMakeVisible (vu);
}

void NumbersView::resized()
{
    vu.setBounds (12, 378, getWidth() - 24, 94);
    vuRef.setBounds (getWidth() - 16 - 104, 352, 104, 22);
}

std::vector<NumbersView::Advice> NumbersView::makeAdvice (const lvis::Summary& s, const lvis::Target& t, const StereoState& st, bool hasSignal)
{
    std::vector<Advice> out;
    const juce::String name = juce::String::fromUTF8 (t.name);
    auto db = [] (float v) { return juce::String (std::abs (v), 1).replaceCharacter ('.', ','); };
    if (! hasSignal)
    {
        out.push_back ({ 0, u8 ("Dale play: empiezo a medir en cuanto suene algo.") });
        return out;
    }
    float ceiling = t.truePeakMax;
    const bool spotify = juce::String (t.name) == "Spotify";
    if (spotify && s.integrated > t.lufs) ceiling = -2.0f;   // Spotify asks -2 dBTP for loud masters
    if (s.truePeakMax > ceiling + 0.05f)
        out.push_back ({ 2, u8 ("El pico real llegó a ") + num (s.truePeakMax) + u8 (" dBTP y ") + name + u8 (" pide máximo ") + num (ceiling)
                             + u8 (". Baja el techo (ceiling) del limitador ") + db (s.truePeakMax - ceiling) + " dB." });
    if (s.seconds < 10.0)
        out.push_back ({ 0, u8 ("Midiendo... el integrado es confiable después de unos 10 segundos (mejor la canción completa).") });
    else
    {
        const float diff = s.integrated - t.lufs;
        if (diff > t.tolerance)
            out.push_back ({ t.broadcast ? 2 : 1, t.broadcast
                ? u8 ("Estás ") + db (diff) + u8 (" dB por encima de ") + name + u8 (": para TV tienes que bajar el volumen ") + db (diff) + " dB."
                : u8 ("Estás ") + db (diff) + u8 (" dB más fuerte que ") + name + u8 (". Lo van a bajar ") + db (diff)
                  + u8 (" dB: no pasa nada, pero ese volumen extra solo te quita golpe.") });
        else if (diff < -t.tolerance)
            out.push_back ({ t.broadcast ? 2 : 1, u8 ("Estás ") + db (diff) + u8 (" dB por debajo de ") + name
                             + u8 (". Súbele ") + db (diff) + u8 (" dB al limitador (o a la ganancia) para llegar.") });
        const float plr = s.truePeakMax - s.integrated;
        if (! t.broadcast && plr < 8.0f)
            out.push_back ({ 1, u8 ("PLR de ") + db (plr) + u8 (" dB: la mezcla está muy aplastada. Bájale un poco al limitador y recuperas golpe.") });
        if (s.lra > 15.0f && ! t.broadcast)
            out.push_back ({ 1, u8 ("LRA de ") + db (s.lra) + u8 (" LU: mucha diferencia entre partes suaves y fuertes. En el carro o el celular las partes suaves se pueden perder.") });
    }
    if (st.active && st.corr < 0.0f)
        out.push_back ({ 2, u8 ("Hay sonido fuera de fase (correlación ") + num (st.corr, 2) + u8 ("). En mono se va a cancelar: revisa con LACH Phase Prism qué banda es.") });
    if (st.active && std::abs (st.balanceDb) > 1.5f)
        out.push_back ({ 1, u8 ("La mezcla está cargada a la ") + (st.balanceDb > 0 ? u8 ("derecha") : u8 ("izquierda")) + " (" + db (st.balanceDb) + " dB)." });
    if (out.empty())
        out.push_back ({ 0, u8 ("Todo en orden para ") + name + "." });
    std::stable_sort (out.begin(), out.end(), [] (const Advice& a, const Advice& b) { return a.level > b.level; });
    if (out.size() > 2) out.resize (2);
    return out;
}

void NumbersView::update()
{
    vuRef.refresh();
    const auto& s = proc.getStats().get();
    if (++ticks % 10 == 1 || advice.empty())
        advice = makeAdvice (s, proc.currentTarget(), stereo.state(), s.integrated > -70.0f);
    repaint();
}

void NumbersView::paint (juce::Graphics& g)
{
    const auto& s = proc.getStats().get();
    const auto& t = proc.currentTarget();
    const float x = 16.0f, w = (float) getWidth() - 32.0f;
    drawLabel (g, u8 ("INTEGRADO · TODA LA CANCIÓN"), x, 20.0f);
    const bool has = s.integrated > -70.0f;
    const float diff = s.integrated - t.lufs;
    const auto col = has ? targetColour (diff, t.tolerance) : text;
    g.setFont (juce::Font (juce::FontOptions (54.0f)));
    const auto big = num (s.integrated);
    drawText3D (g, big, juce::Rectangle<float> (x - 2, 32, w, 62), juce::Justification::centredLeft, col);
    const float bwid = juce::GlyphArrangement::getStringWidth (juce::Font (juce::FontOptions (54.0f)), big);
    g.setFont (plain (13.0f));
    g.setColour (textDim);
    g.drawText ("LUFS", juce::Rectangle<float> (x + bwid + 4, 68, 60, 16), juce::Justification::centredLeft, false);

    juce::String status;
    if (! has) status = u8 ("esperando sonido");
    else if (std::abs (diff) <= t.tolerance) status = u8 ("en el objetivo de ") + juce::String::fromUTF8 (t.name);
    else status = juce::String (std::abs (diff), 1).replaceCharacter ('.', ',') + (diff > 0 ? u8 (" dB arriba de ") : u8 (" dB abajo de ")) + juce::String::fromUTF8 (t.name);
    g.setColour (col);
    g.fillEllipse (x, 101, 8, 8);
    g.setFont (plain (12.0f));
    g.drawText (status, juce::Rectangle<float> (x + 13, 96, w, 18), juce::Justification::centredLeft, false);

    drawLabel (g, u8 ("CORTO · 3 s"), x, 124.0f, 110.0f);
    drawLabel (g, u8 ("MOMENTÁNEO"), x + 112.0f, 124.0f, 110.0f);
    g.setFont (juce::Font (juce::FontOptions (28.0f)));
    drawText3D (g, num (s.shortTerm), juce::Rectangle<float> (x - 1, 138, 110, 34), juce::Justification::centredLeft, text);
    drawText3D (g, num (proc.isPaused() ? s.momentary : proc.getMomentaryNow()), juce::Rectangle<float> (x + 111, 138, 110, 34), juce::Justification::centredLeft, text);

    float ceiling = t.truePeakMax;
    if (juce::String (t.name) == "Spotify" && s.integrated > t.lufs) ceiling = -2.0f;
    const int secs = (int) s.seconds;
    const juce::String rows[6][2] = {
        { u8 ("Rango dinámico (LRA)"), s.lra > 0.0f ? juce::String (s.lra, 1).replaceCharacter ('.', ',') + " LU" : u8 ("\xe2\x80\x94") },
        { u8 ("True Peak máximo"), num (s.truePeakMax) + " dBTP" },
        { u8 ("Pico \xe2\x86\x94 volumen (PLR)"), has && s.truePeakMax > -99.0f ? juce::String (s.truePeakMax - s.integrated, 1).replaceCharacter ('.', ',') + " dB" : u8 ("\xe2\x80\x94") },
        { u8 ("Corto máximo"), num (s.shortMax) + " LUFS" },
        { u8 ("Momentáneo máximo"), num (s.momentaryMax) + " LUFS" },
        { u8 ("Tiempo medido"), juce::String (secs / 60) + ":" + juce::String (secs % 60).paddedLeft ('0', 2) + (proc.isPaused() ? u8 (" (pausa)") : juce::String()) },
    };
    for (int i = 0; i < 6; ++i)
    {
        const float y = 192.0f + (float) i * 26.0f;
        g.setFont (plain (13.0f));
        g.setColour (C (0xffcfd3da));
        g.drawText (rows[i][0], juce::Rectangle<float> (x, y, w, 25), juce::Justification::centredLeft, false);
        g.setColour (i == 1 && s.truePeakMax > ceiling ? red : (i == 1 && s.truePeakMax > ceiling - 0.5f ? yellow : text));
        g.drawText (rows[i][1], juce::Rectangle<float> (x, y, w, 25), juce::Justification::centredRight, false);
        g.setColour (line);
        g.fillRect (x, y + 25.0f, w, 1.0f);
    }


    // Advice box.
    drawLabel (g, u8 ("VÚMETRO"), x, 356.0f);
    drawLabel (g, "CONSEJOS", x, 478.0f);
    auto box = juce::Rectangle<float> (12, 496, (float) getWidth() - 24, (float) getHeight() - 508);
    const int worst = advice.empty() ? 0 : advice.front().level;
    const auto bc = worst == 2 ? red : worst == 1 ? accent : green;
    drawRecessed (g, box, 6.0f, C (0xff15171b));
    g.setColour (bc.withAlpha (0.10f));
    g.fillRoundedRectangle (box, 6.0f);
    drawLip (g, box, 6.0f);
    g.setColour (bc);
    g.fillRect (box.getX() + 1.0f, box.getY() + 3.0f, 3.0f, box.getHeight() - 6.0f);
    auto inner = box.reduced (10.0f, 6.0f).withTrimmedLeft (2.0f);
    for (auto& a : advice)
    {
        juce::AttributedString as;
        as.append (a.text, plain (11.5f), a.level == 2 ? C (0xfff3c2bd) : a.level == 1 ? C (0xffe8d9b8) : C (0xffc8ecd0));
        as.setWordWrap (juce::AttributedString::byWord);
        juce::TextLayout tl;
        tl.createLayout (as, inner.getWidth());
        tl.draw (g, inner.withHeight (tl.getHeight()));
        inner.removeFromTop (tl.getHeight() + 5.0f);
        if (inner.getHeight() < 12.0f) break;
    }
}

//==============================================================================
OutputMeter::OutputMeter (VistaProcessor& p) : proc (p)
{
    setTooltip (u8 ("Salida del plugin (es la misma que entra: LACH Vista no cambia el sonido). Verde: bien. "
                    "Amarillo: cerca del tope. Rojo: se pasa de 0 dB. La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
}

static float peakHeight (float lin)
{
    const float db = juce::Decibels::gainToDecibels (lin, -100.0f);
    return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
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
    auto clip = r.removeFromRight (44.0f).reduced (4.0f, 6.0f);
    r.removeFromRight (6.0f);
    auto label = r.removeFromLeft (14.0f);
    auto scale = r.removeFromBottom (12.0f);
    const float barH = (r.getHeight() - 4.0f) / 2.0f;
    auto xOf = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX(), r.getY() + (float) c * (barH + 4.0f), r.getWidth(), barH);
        drawPeakBar (g, bar, juce::jmax (0.0f, shown[c]), hold[c], 0.9f, 1.0f);
        g.setFont (plain (9.0f));
        g.setColour (textDim);
        g.drawText (c == 0 ? "L" : "R", label.withY (bar.getY()).withHeight (bar.getHeight()), juce::Justification::centredLeft, false);
    }
    g.setFont (plain (8.5f));
    for (int db : { -48, -24, -12, -6, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (textDim);
        g.fillRect (x - 0.5f, scale.getY(), 1.0f, 3.0f);
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY() + 2.0f, 28.0f, 10.0f), juce::Justification::centred, false);
    }
    drawRaised (g, clip, 4.0f, shownClip ? red.brighter (0.3f) : C (0xff4a2020), shownClip ? red.darker (0.3f) : C (0xff2a1212), 0.6f);
    g.setFont (wide (9.0f, 0.1f));
    g.setColour (shownClip ? juce::Colours::white : C (0xff8a4040));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
VistaPanel::VistaPanel (VistaProcessor& p)
    : proc (p), meter (p), stereo (p), balance (p, stereo), spectrum (p), history (p), numbers (p, stereo)
{
    setWantsKeyboardFocus (true);
    brandLogo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    help.setContent (vistaHelp(), accent);
    addAndMakeVisible (help);
    addAndMakeVisible (meter);

    pauseButton.setClickingTogglesState (true);
    pauseButton.setColour (juce::TextButton::buttonOnColourId, accent);
    pauseButton.setTooltip (u8 ("Congela la medición (el sonido sigue pasando). Úsalo para leer los números con calma. Otro clic: sigue midiendo."));
    pauseButton.onClick = [this] { proc.setPaused (pauseButton.getToggleState()); };
    resetButton.setTooltip (u8 ("Borra todo lo medido y empieza de cero (integrado, máximos, LRA, historia). Úsalo antes de darle play a la canción desde el principio."));
    resetButton.onClick = [this] { proc.resetMeasurements(); refreshNow(); };
    saveButton.setTooltip (u8 ("Guarda la medición en un archivo (.csv, se abre en Excel o Numbers): los números y el volumen de cada segundo."));
    saveButton.onClick = [this] { saveLog(); };
    undoButton.setTooltip (u8 ("Deshace el último cambio (tiempo de la gráfica, espectro). Cmd+Z"));
    redoButton.setTooltip (u8 ("Rehace lo que deshiciste. Cmd+Shift+Z"));
    undoButton.onClick = [this] { proc.undoManager.undo(); refreshNow(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); refreshNow(); };
    for (auto* b : { &pauseButton, &resetButton, &saveButton, &undoButton, &redoButton }) addAndMakeVisible (*b);
    pauseButton.setToggleState (proc.isPaused(), juce::dontSendNotification);

    addAndMakeVisible (stereo);
    addAndMakeVisible (balance);
    addAndMakeVisible (spectrum);
    addAndMakeVisible (history);
    addAndMakeVisible (numbers);
    setSize (VistaEditor::baseWidth, VistaEditor::baseHeight);
    refreshNow();
    startTimerHz (30);
}

VistaPanel::~VistaPanel() { stopTimer(); }

void VistaPanel::resized()
{
    pauseButton.setBounds (372, 24, 78, 28);
    resetButton.setBounds (456, 24, 98, 28);
    saveButton.setBounds (560, 24, 88, 28);
    undoButton.setBounds (676, 24, 92, 28);
    redoButton.setBounds (774, 24, 88, 28);
    meter.setBounds (876, 16, 204, 44);

    numbers.setBounds (18, 78, 250, 596);
    history.setBounds (282, 78, 520, 300);
    spectrum.setBounds (282, 390, 520, 284);
    stereo.setBounds (816, 78, 266, 394);
    balance.setBounds (816, 484, 266, 190);
    {
        float x = 26.0f;
        if (brandLogo.isValid())
            x += 26.0f * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight()) + 16.0f;
        const float w = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.18f), "LACH VISTA");
        help.setBounds (juce::Rectangle<float> (x - 4.0f, 18.0f, w + 26.0f, 36.0f).toNearestInt());
        help.setBadgeSize (14.0f);
    }
}

void VistaPanel::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (C (0xff1d2025), 0, 0, C (0xff101215), 0, (float) getHeight(), false));
    g.fillAll();
    // Header plate, slightly raised.
    drawRaised (g, juce::Rectangle<float> (6.0f, 6.0f, (float) getWidth() - 12.0f, 60.0f), 10.0f, C (0xff272b31), C (0xff1a1d21), 0.8f);
    float x = 26.0f;
    if (brandLogo.isValid())
    {
        const float h = 26.0f, w = h * (float) brandLogo.getWidth() / (float) juce::jmax (1, brandLogo.getHeight());
        g.setColour (text);
        g.drawImage (brandLogo, juce::Rectangle<float> (x, 23.0f, w, h), juce::RectanglePlacement::centred);
        x += w + 16.0f;
        g.setColour (C (0xff3a3f47));
        g.fillRect (x - 8.0f, 20.0f, 1.0f, 32.0f);
    }
    g.setFont (wide (24.0f, 0.18f));
    drawText3D (g, "LACH", juce::Rectangle<float> (x, 20.0f, 200.0f, 32.0f), juce::Justification::centredLeft, text);
    const float lw = juce::GlyphArrangement::getStringWidth (wide (24.0f, 0.18f), "LACH ");
    drawText3D (g, "VISTA", juce::Rectangle<float> (x + lw, 20.0f, 200.0f, 32.0f), juce::Justification::centredLeft, accent);

    // Cards: raised panels.
    for (auto* c : std::initializer_list<juce::Component*> { &numbers, &history, &spectrum, &stereo, &balance })
        drawRaised (g, c->getBounds().toFloat(), 12.0f, C (0xff252930), C (0xff1a1d22));
}

bool VistaPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && k.getKeyCode() == 'Z')
    {
        if (k.getModifiers().isShiftDown()) proc.undoManager.redo(); else proc.undoManager.undo();
        refreshNow();
        return true;
    }
    return false;
}

void VistaPanel::refreshNow()
{
    stereo.update();
    numbers.vu.update();
    balance.update();
    spectrum.update();
    history.update();
    numbers.update();
    if (meter.update()) meter.repaint();
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
}

void VistaPanel::timerCallback()
{
    ++ticks;
    stereo.update();
    numbers.vu.update();
    balance.update();
    if (meter.update()) meter.repaint();
    if (ticks % 2 == 0) spectrum.update();
    if (ticks % 3 == 0)
    {
        history.update();
        numbers.update();
        undoButton.setEnabled (proc.undoManager.canUndo());
        redoButton.setEnabled (proc.undoManager.canRedo());
        if (pauseButton.getToggleState() != proc.isPaused()) pauseButton.setToggleState (proc.isPaused(), juce::dontSendNotification);
    }
}

void VistaPanel::saveLog()
{
    const auto start = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                           .getChildFile ("LACH Vista " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M") + ".csv");
    chooser = std::make_unique<juce::FileChooser> (u8 ("Guardar la medición"), start, "*.csv");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == juce::File()) return;
                              if (! f.hasFileExtension ("csv")) f = f.withFileExtension ("csv");
                              // UTF-8 with BOM so Excel shows the accents right.
                              juce::MemoryOutputStream mo;
                              mo.writeByte ((char) 0xEF); mo.writeByte ((char) 0xBB); mo.writeByte ((char) 0xBF);
                              mo << proc.makeLog();
                              f.replaceWithData (mo.getData(), mo.getDataSize());
                          });
}

//==============================================================================
VistaEditor::VistaEditor (VistaProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    // Resizable by dragging the corner: the whole interface is scaled with a transform,
    // so it costs nothing extra while it sits open.
    const int savedWidth = juce::jlimit (baseWidth / 2, baseWidth * 2, (int) proc.apvts.state.getProperty ("uiWidth", baseWidth));
    setResizable (true, true);
    setResizeLimits (baseWidth / 2, baseHeight / 2, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / baseWidth));
}

VistaEditor::~VistaEditor() { setLookAndFeel (nullptr); }

void VistaEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, baseWidth, baseHeight);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseWidth));
}
