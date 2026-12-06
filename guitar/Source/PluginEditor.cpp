#include "PluginEditor.h"
#include "BinaryData.h"

namespace polish
{
    namespace
    {
        constexpr float pi = juce::MathConstants<float>::pi;

        juce::Font font (float h, bool bold = true)
        {
            return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
        }

        /** Engraved text: dark shadow under light text, like letters cut into the metal. */
        void engraved (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float h,
                       juce::Justification j = juce::Justification::centred, juce::Colour c = col::text)
        {
            g.setFont (font (h).withExtraKerningFactor (0.12f));
            g.setColour (juce::Colours::black.withAlpha (0.65f));
            g.drawText (s, r.translated (0.0f, 1.0f), j, false);
            g.setColour (c);
            g.drawText (s, r, j, false);
        }

        void screw (juce::Graphics& g, juce::Point<float> c, float r = 4.0f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillEllipse (c.x - r, c.y - r + 1.0f, 2 * r, 2 * r);
            juce::ColourGradient grad (juce::Colour (0xff5d6866), c.x - r, c.y - r, juce::Colour (0xff141a19), c.x + r, c.y + r, false);
            g.setGradientFill (grad);
            g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
            g.setColour (juce::Colour (0xff0a0f0e));
            g.drawLine (c.x - r * 0.6f, c.y + r * 0.35f, c.x + r * 0.6f, c.y - r * 0.35f, 1.2f);
        }

        /** A raised metal plate with a bevel and four screws. */
        void plate (juce::Graphics& g, juce::Rectangle<float> r, float corner, bool screws = true)
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRoundedRectangle (r.translated (0.0f, 3.0f).expanded (1.0f), corner + 1.0f);
            juce::ColourGradient grad (col::plateHi.withAlpha (0.92f), r.getX(), r.getY(),
                                       col::plate.darker (0.25f).withAlpha (0.92f), r.getX(), r.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (r, corner);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (r.reduced (1.0f), corner, 1.0f);
            g.setColour (col::edge);
            g.drawRoundedRectangle (r, corner, 1.2f);
            if (screws)
            {
                const float m = 9.0f;
                screw (g, { r.getX() + m, r.getY() + m });
                screw (g, { r.getRight() - m, r.getY() + m });
                screw (g, { r.getX() + m, r.getBottom() - m });
                screw (g, { r.getRight() - m, r.getBottom() - m });
            }
        }

        /** Dark glass window sunk into the plate (for the screens). */
        void well (juce::Graphics& g, juce::Rectangle<float> r, float corner)
        {
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.fillRoundedRectangle (r.expanded (3.0f), corner + 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawRoundedRectangle (r.expanded (3.0f), corner + 3.0f, 1.0f);
        }

        float vuPos (float vuDb)
        {
            // Real VU scale: position follows voltage, -20 at the left, +3 at the right.
            const float v = std::pow (10.0f, juce::jlimit (-25.0f, 3.5f, vuDb) / 20.0f);
            return (v - 0.1f) / (1.4125f - 0.1f);
        }
    }

    //==============================================================================
    Look::Look()
    {
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff141e1d));
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::cyan.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff101817));
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::cyan.withAlpha (0.4f));
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff1a2726));
        setColour (juce::AlertWindow::textColourId, col::text);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0c1413));
        setColour (juce::TextEditor::textColourId, col::text);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff22302e));
    }

    void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                 float start, float end, juce::Slider& s)
    {
        const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const auto c = bounds.getCentre();
        const float R = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 2.0f;
        const float angle = start + pos * (end - start);
        const auto ring = s.findColour (juce::Slider::rotarySliderFillColourId);

        if (ring.getAlpha() > 0)
        {
            // Coloured ring: dark track + glowing value arc.
            juce::Path track;
            track.addCentredArc (c.x, c.y, R - 2.0f, R - 2.0f, 0.0f, start, end, true);
            g.setColour (juce::Colour (0xff0a1110));
            g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, R - 2.0f, R - 2.0f, 0.0f, start, angle, true);
            g.setColour (ring.withAlpha (0.25f));
            g.strokePath (arc, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (ring);
            g.strokePath (arc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            // Plain knob (compressor): a scale of ticks around it.
            g.setColour (col::text.withAlpha (0.55f));
            for (int i = 0; i <= 10; ++i)
            {
                const float a = start + (end - start) * (float) i / 10.0f;
                const float r1 = R - 3.5f, r2 = R + 0.5f;
                g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), c.x + r2 * std::sin (a), c.y - r2 * std::cos (a),
                            i % 5 == 0 ? 1.4f : 0.8f);
            }
        }

        // Body: black skirt + brushed metal cap.
        const float body = R - 6.5f;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (c.x - body, c.y - body + 3.0f, 2 * body, 2 * body);
        juce::ColourGradient skirt (juce::Colour (0xff2a302f), c.x, c.y - body, juce::Colour (0xff050707), c.x, c.y + body, false);
        g.setGradientFill (skirt);
        g.fillEllipse (c.x - body, c.y - body, 2 * body, 2 * body);
        // Knurled edge.
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (int i = 0; i < 36; ++i)
        {
            const float a = (float) i * 2.0f * pi / 36.0f;
            g.drawLine (c.x + body * 0.84f * std::sin (a), c.y - body * 0.84f * std::cos (a),
                        c.x + body * 0.98f * std::sin (a), c.y - body * 0.98f * std::cos (a), 0.8f);
        }
        const float cap = body * 0.78f;
        juce::ColourGradient metal (juce::Colour (0xffb2b8b5), c.x - cap * 0.5f, c.y - cap * 0.7f,
                                    juce::Colour (0xff3e4443), c.x + cap * 0.6f, c.y + cap, true);
        g.setGradientFill (metal);
        g.fillEllipse (c.x - cap, c.y - cap, 2 * cap, 2 * cap);
        for (float rr = cap * 0.18f; rr < cap; rr += 1.6f)
        {
            g.setColour ((((int) (rr * 7.0f)) % 3 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha (0.06f));
            g.drawEllipse (c.x - rr, c.y - rr, 2 * rr, 2 * rr, 0.7f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (c.x - cap, c.y - cap, 2 * cap, 2 * cap, 1.0f);

        // Pointer.
        const float p1 = cap * 0.15f, p2 = body * 0.95f;
        g.setColour (juce::Colours::black.withAlpha (0.4f));
        g.drawLine (c.x + p1 * std::sin (angle) + 0.8f, c.y - p1 * std::cos (angle) + 0.8f,
                    c.x + p2 * std::sin (angle) + 0.8f, c.y - p2 * std::cos (angle) + 0.8f, 2.4f);
        g.setColour (juce::Colours::white.withAlpha (0.95f));
        g.drawLine (c.x + p1 * std::sin (angle), c.y - p1 * std::cos (angle),
                    c.x + p2 * std::sin (angle), c.y - p2 * std::cos (angle), 1.8f);
    }

    void Look::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                 juce::Slider::SliderStyle, juce::Slider&)
    {
        const auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        const float cy = r.getCentreY();
        auto track = juce::Rectangle<float> (r.getX(), cy - 3.0f, r.getWidth(), 6.0f);
        g.setColour (juce::Colour (0xff070c0b));
        g.fillRoundedRectangle (track, 3.0f);
        auto lit = track.withRight (pos);
        g.setColour (col::cyan.withAlpha (0.25f));
        g.fillRoundedRectangle (lit.expanded (0.0f, 2.5f), 4.0f);
        g.setColour (col::cyan);
        g.fillRoundedRectangle (lit.reduced (0.0f, 1.0f), 2.0f);

        auto thumb = juce::Rectangle<float> (0.0f, 0.0f, 16.0f, 24.0f).withCentre ({ pos, cy });
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (thumb.translated (0.0f, 2.0f), 4.0f);
        juce::ColourGradient m (juce::Colour (0xffd5dbd8), thumb.getX(), thumb.getY(), juce::Colour (0xff59605e), thumb.getRight(), thumb.getBottom(), false);
        g.setGradientFill (m);
        g.fillRoundedRectangle (thumb, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.drawRoundedRectangle (thumb, 4.0f, 1.0f);
        g.drawLine (thumb.getCentreX(), thumb.getY() + 5.0f, thumb.getCentreX(), thumb.getBottom() - 5.0f, 1.2f);
    }

    void Look::drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) {}

    void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colour (down ? 0xff0b1211 : (over ? 0xff22302e : 0xff151f1e)));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.setColour (col::text);
        g.setFont (font (14.0f));
        g.drawText (b.getButtonText(), r, juce::Justification::centred, false);
    }

    //==============================================================================
    Knob::Knob (PolishProcessor& p, const juce::String& id, const juce::String& n, juce::Colour ring,
                const juce::String& tip, bool isBig)
        : name (n), big (isBig)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRotaryParameters (pi * 1.2f, pi * 2.8f, true);
        slider.setColour (juce::Slider::rotarySliderFillColourId, ring);
        slider.setTooltip (tip);
        slider.setMouseDragSensitivity (220);
        slider.setVelocityBasedMode (false);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
        if (auto* param = p.apvts.getParameter (id))
            slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        slider.onDragStart = [&p] { p.beginEdit(); };
        slider.onValueChange = [this] { repaint(); };
        addAndMakeVisible (slider);
    }

    void Knob::resized()
    {
        auto r = getLocalBounds();
        r.removeFromBottom (big ? 18 : 15);
        const int d = juce::jmin (r.getWidth(), r.getHeight());
        slider.setBounds (r.withSizeKeepingCentre (d, d));
        slider.addMouseListener (this, false);
    }

    void Knob::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat().removeFromBottom (big ? 18.0f : 15.0f);
        const bool touching = slider.isMouseButtonDown() || slider.isMouseOver();
        const auto text = touching ? slider.getTextFromValue (slider.getValue()) : name;
        engraved (g, text, r, big ? 12.5f : 10.5f, juce::Justification::centred, touching ? juce::Colours::white : col::text);
    }

    //==============================================================================
    void Vu::setValue (float v)
    {
        float target;
        if (mode == output) target = vuPos (juce::Decibels::gainToDecibels (v, -60.0f) + 18.0f);
        else                target = vuPos (juce::jmax (-25.0f, v)); // v = reduction (<= 0 dB)
        needle += 0.35f * (target - needle);
        const float q = std::round (needle * 400.0f) / 400.0f;
        if (! juce::approximatelyEqual (q, shown)) { shown = q; repaint(); }
    }

    void Vu::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        // Bezel.
        g.setColour (juce::Colour (0xff060909));
        g.fillRoundedRectangle (r, 6.0f);
        juce::ColourGradient bez (juce::Colour (0xff59605d), r.getX(), r.getY(), juce::Colour (0xff121716), r.getX(), r.getBottom(), false);
        g.setGradientFill (bez);
        g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
        auto face = r.reduced (juce::jmax (4.0f, r.getHeight() * 0.07f));
        juce::ColourGradient fg (col::vuFace.brighter (0.15f), face.getCentreX(), face.getY() + face.getHeight() * 0.3f,
                                 col::vuFace.darker (0.55f), face.getX(), face.getBottom(), true);
        g.setGradientFill (fg);
        g.fillRoundedRectangle (face, 3.0f);

        // Scale.
        const float small = face.getHeight() < 60.0f ? 1.0f : 0.0f;
        const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * 0.42f);
        const float radius = face.getHeight() * (1.05f - 0.05f * small);
        const float a0 = -0.80f, a1 = 0.80f;
        auto at = [&] (float p, float rr) { const float a = a0 + p * (a1 - a0); return juce::Point<float> (pivot.x + rr * std::sin (a), pivot.y - rr * std::cos (a)); };
        juce::Path arc;
        for (int i = 0; i <= 40; ++i) { auto pt = at (i / 40.0f, radius * 0.9f); if (i == 0) arc.startNewSubPath (pt); else arc.lineTo (pt); }
        g.setColour (juce::Colour (0xff2b2116));
        g.strokePath (arc, juce::PathStrokeType (1.0f));
        juce::Path redArc;
        for (int i = 0; i <= 20; ++i) { const float p = vuPos (0.0f) + (1.0f - vuPos (0.0f)) * i / 20.0f; auto pt = at (p, radius * 0.93f); if (i == 0) redArc.startNewSubPath (pt); else redArc.lineTo (pt); }
        g.setColour (col::red.darker (0.2f));
        g.strokePath (redArc, juce::PathStrokeType (face.getHeight() * 0.06f));

        const float fs = juce::jlimit (6.5f, 12.0f, face.getHeight() * 0.17f);
        g.setFont (font (fs, false));
        const float marks[] = { -20, -10, -7, -3, 0, 1, 3 };
        for (float m : marks)
        {
            const float p = vuPos (m);
            const auto in = at (p, radius * 0.9f), out = at (p, radius * 1.0f);
            const bool red = m > 0.0f;
            g.setColour (red ? col::red.darker (0.2f) : juce::Colour (0xff2b2116));
            g.drawLine ({ in, out }, 1.0f);
            if (small > 0.5f && (m == -7 || m == -5 || m == 1)) continue;
            const auto tp = at (p, radius * 1.13f);
            g.drawText ((m > 0 ? "+" : "") + juce::String ((int) m), juce::Rectangle<float> (tp.x - 14.0f, tp.y - fs * 0.6f, 28.0f, fs * 1.2f),
                        juce::Justification::centred, false);
        }
        if (label.isNotEmpty())
        {
            g.setFont (font (fs * 0.9f));
            g.setColour (juce::Colour (0xff2b2116).withAlpha (0.8f));
            g.drawText (label, face.withTrimmedTop (face.getHeight() * 0.55f).withTrimmedBottom (2.0f), juce::Justification::centredBottom, false);
        }

        // Needle.
        g.saveState();
        g.reduceClipRegion (face.toNearestInt());
        const auto tip = at (juce::jlimit (-0.04f, 1.04f, shown), radius * 0.98f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine (pivot.x + 2.0f, pivot.y, tip.x + 2.0f, tip.y + 1.0f, 1.6f);
        g.setColour (juce::Colour (0xff1b1410));
        g.drawLine (pivot.x, pivot.y, tip.x, tip.y, 1.3f);
        g.restoreState();

        // Glass shine + warm light.
        juce::ColourGradient shine (juce::Colours::white.withAlpha (0.18f), face.getX(), face.getY(),
                                    juce::Colours::transparentWhite, face.getX(), face.getCentreY(), false);
        g.setGradientFill (shine);
        g.fillRoundedRectangle (face.withHeight (face.getHeight() * 0.5f), 3.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRoundedRectangle (face, 3.0f, 1.0f);
    }

    //==============================================================================
    LedMeter::LedMeter (PolishProcessor& p) : proc (p)
    {
        setTooltip (juce::String::fromUTF8 ("Salida. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                                            "La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
    }

    bool LedMeter::update()
    {
        bool changed = false;
        for (int c = 0; c < 2; ++c)
        {
            const float db = juce::Decibels::gainToDecibels (proc.getOutputPeak (c), -60.0f);
            const float v = std::round (juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 51.0f) * 60.0f) / 60.0f;
            if (! juce::approximatelyEqual (v, shown[c])) { shown[c] = v; changed = true; }
        }
        if (proc.hasClipped() != clip) { clip = proc.hasClipped(); changed = true; }
        if (changed) repaint();
        return changed;
    }

    void LedMeter::mouseDown (const juce::MouseEvent&) { proc.resetClip(); update(); }

    void LedMeter::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        auto clipR = r.removeFromTop (12.0f).reduced (1.0f, 0.0f);
        g.setColour (clip ? col::red : juce::Colour (0xff2a1514));
        g.fillRoundedRectangle (clipR, 2.0f);
        if (clip) { g.setColour (col::red.withAlpha (0.4f)); g.drawRoundedRectangle (clipR.expanded (1.5f), 3.0f, 1.5f); }
        g.setFont (font (7.0f));
        g.setColour (clip ? juce::Colours::white : col::textDim.withAlpha (0.7f));
        g.drawText ("CLIP", clipR, juce::Justification::centred, false);
        r.removeFromTop (3.0f);
        const float bw = (r.getWidth() - 3.0f) / 2.0f;
        const int segs = 14;
        const float sh = r.getHeight() / (float) segs;
        for (int c = 0; c < 2; ++c)
        {
            auto bar = juce::Rectangle<float> (r.getX() + c * (bw + 3.0f), r.getY(), bw, r.getHeight());
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.fillRoundedRectangle (bar, 1.5f);
            for (int s = 0; s < segs; ++s)
            {
                const float frac = (s + 1) / (float) segs;
                auto seg = juce::Rectangle<float> (bar.getX() + 1.0f, bar.getBottom() - (s + 1) * sh + 0.8f, bar.getWidth() - 2.0f, sh - 1.4f);
                const juce::Colour colr = s >= segs - 1 ? col::red : (s >= segs - 4 ? col::yellow : juce::Colour (0xff3ddc6a));
                g.setColour (shown[c] >= frac - 0.5f / segs ? colr : colr.withAlpha (0.12f));
                g.fillRect (seg);
            }
        }
    }

    //==============================================================================
    EqScreen::EqScreen (PolishProcessor& p) : proc (p)
    {
        setOpaque (true);
        setTooltip (juce::String::fromUTF8 ("Tu curva de EQ en vivo. Los puntos se arrastran (arriba / abajo). "
                                            "Las bajadas se mueven solas cuando una zona suena de más: ese es el EQ inteligente. "
                                            "Doble clic en un punto: vuelve a tu curva."));
    }

    juce::Rectangle<float> EqScreen::plot() const { return getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (16.0f).withTrimmedTop (8.0f).withTrimmedRight (10.0f); }
    float EqScreen::xOf (double f) const { auto p = plot(); return p.getX() + p.getWidth() * (float) (std::log (f / 20.0) / std::log (1000.0)); }
    float EqScreen::yOf (double db) const { auto p = plot(); return p.getCentreY() - (float) db / 12.0f * p.getHeight() * 0.5f; }

    juce::Point<float> EqScreen::nodePos (int i) const
    {
        static const double hz[4] = { 250.0, 700.0, 3300.0, 7000.0 };
        const int n = (int) curve.size();
        float db = 0.0f;
        if (n > 1)
        {
            const float pos = (float) (std::log (hz[i] / 20.0) / std::log (1000.0)) * (float) (n - 1);
            db = curve[(size_t) juce::jlimit (0, n - 1, juce::roundToInt (pos))];
        }
        return { xOf (hz[i]), yOf (db) };
    }

    juce::RangedAudioParameter* EqScreen::nodeParam (int i) const
    {
        static const char* ids[4] = { "cuerpo", "medios", "filo", "brillo" };
        return proc.apvts.getParameter (ids[i]);
    }

    bool EqScreen::update()
    {
        const int n = 160;
        curve.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
            curve[(size_t) i] = (float) proc.eqResponseDb (20.0 * std::pow (1000.0, i / (double) (n - 1)));
        bool changed = curve.size() != shownCurve.size();
        for (size_t i = 0; ! changed && i < curve.size(); ++i)
            changed = std::abs (curve[i] - shownCurve[i]) > 0.02f;
        if (changed) { shownCurve = curve; repaint(); }
        return changed;
    }

    void EqScreen::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        juce::ColourGradient bg (juce::Colour (0xff0f1b1a), r.getX(), r.getY(), juce::Colour (0xff070d0c), r.getX(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRect (r);
        const auto p = plot();
        const bool on = proc.apvts.getRawParameterValue ("eqOn")->load() > 0.5f;

        // Grid.
        g.setFont (font (9.0f, false));
        for (int db : { 12, 6, 0, -6, -12 })
        {
            const float y = yOf (db);
            g.setColour (juce::Colours::white.withAlpha (db == 0 ? 0.16f : 0.07f));
            g.drawHorizontalLine ((int) y, p.getX(), p.getRight());
            g.setColour (col::textDim);
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (0.0f, y - 6.0f, 26.0f, 12.0f), juce::Justification::centredRight, false);
        }
        for (double f : { 20.0, 30.0, 40.0, 50.0, 60.0, 70.0, 80.0, 90.0, 100.0, 200.0, 300.0, 400.0, 500.0, 600.0, 700.0, 800.0, 900.0,
                          1000.0, 2000.0, 3000.0, 4000.0, 5000.0, 6000.0, 7000.0, 8000.0, 9000.0, 10000.0, 20000.0 })
        {
            g.setColour (juce::Colours::white.withAlpha (0.045f));
            g.drawVerticalLine ((int) xOf (f), p.getY(), p.getBottom());
        }
        const std::pair<double, const char*> labels[] = { { 20, "20" }, { 50, "50" }, { 100, "100" }, { 250, "250" }, { 500, "500" },
                                                          { 1000, "1k" }, { 2000, "2k" }, { 5000, "5k" }, { 10000, "10k" }, { 20000, "20k" } };
        for (auto& l : labels)
        {
            g.setColour (col::textDim);
            g.drawText (l.second, juce::Rectangle<float> (xOf (l.first) - 16.0f, p.getBottom() + 2.0f, 32.0f, 12.0f), juce::Justification::centred, false);
        }

        if (curve.size() < 2) return;
        juce::Path line, fill;
        const int n = (int) curve.size();
        for (int i = 0; i < n; ++i)
        {
            const float x = p.getX() + p.getWidth() * i / (float) (n - 1);
            const float y = yOf (juce::jlimit (-13.0f, 13.0f, curve[(size_t) i]));
            if (i == 0) { line.startNewSubPath (x, y); fill.startNewSubPath (x, yOf (0)); fill.lineTo (x, y); }
            else { line.lineTo (x, y); fill.lineTo (x, y); }
        }
        fill.lineTo (p.getRight(), yOf (0));
        fill.closeSubPath();

        juce::ColourGradient grad (col::cyan, xOf (90), 0.0f, col::orange, xOf (9000), 0.0f, false);
        grad.addColour ((std::log (700.0 / 90.0)) / std::log (100.0), col::purple);
        grad.addColour ((std::log (2500.0 / 90.0)) / std::log (100.0), col::yellow);
        if (! on) grad = juce::ColourGradient (col::textDim, 0.0f, 0.0f, col::textDim, 1.0f, 0.0f, false);
        auto gf = grad;
        for (int i = 0; i < gf.getNumColours(); ++i) gf.setColour (i, gf.getColour (i).withAlpha (0.22f));
        g.setGradientFill (gf);
        g.fillPath (fill);
        auto glow = grad;
        for (int i = 0; i < glow.getNumColours(); ++i) glow.setColour (i, glow.getColour (i).withAlpha (0.3f));
        g.setGradientFill (glow);
        g.strokePath (line, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setGradientFill (grad);
        g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const juce::Colour nodeCol[4] = { col::cyan, col::purple, col::yellow, col::orange };
        for (int i = 0; i < 4; ++i)
        {
            const auto c = nodePos (i);
            const auto nc = on ? nodeCol[i] : col::textDim;
            g.setColour (nc.withAlpha (0.3f));
            g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);
            g.setColour (nc);
            g.fillEllipse (c.x - 5.5f, c.y - 5.5f, 11.0f, 11.0f);
            g.setColour (juce::Colours::white.withAlpha (0.6f));
            g.fillEllipse (c.x - 2.5f, c.y - 3.0f, 3.5f, 3.0f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawRect (r, 1.0f);
    }

    void EqScreen::mouseDown (const juce::MouseEvent& e)
    {
        dragNode = -1;
        float best = 16.0f;
        for (int i = 0; i < 4; ++i)
        {
            const float d = nodePos (i).getDistanceFrom (e.position);
            if (d < best) { best = d; dragNode = i; }
        }
        if (dragNode >= 0)
        {
            proc.beginEdit();
            auto* prm = nodeParam (dragNode);
            dragStart = prm->getValue();
            prm->beginChangeGesture();
        }
    }

    void EqScreen::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragNode < 0) return;
        // Cuts: down = deeper cut. BRILLO (orange): up = brighter.
        const float dir = dragNode == 3 ? -1.0f : 1.0f;
        auto* prm = nodeParam (dragNode);
        prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, dragStart + dir * (float) e.getDistanceFromDragStartY() / 120.0f));
    }

    void EqScreen::mouseUp (const juce::MouseEvent&)
    {
        if (dragNode >= 0) nodeParam (dragNode)->endChangeGesture();
        dragNode = -1;
    }

    void EqScreen::mouseDoubleClick (const juce::MouseEvent& e)
    {
        for (int i = 0; i < 4; ++i)
            if (nodePos (i).getDistanceFrom (e.position) < 16.0f)
            {
                proc.beginEdit();
                auto* prm = nodeParam (i);
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->getDefaultValue());
                prm->endChangeGesture();
            }
    }

    //==============================================================================
    TapeScreen::TapeScreen (PolishProcessor& p) : proc (p)
    {
        setOpaque (true);
        reels = juce::ImageCache::getFromMemory (BinaryData::reels_jpg, BinaryData::reels_jpgSize);
    }

    bool TapeScreen::update()
    {
        const double t = proc.getTapeTravel();
        const bool isOn = proc.apvts.getRawParameterValue ("tapeOn")->load() > 0.5f;
        bool changed = isOn != on;
        on = isOn;
        if (on && proc.isActive() && t != lastTravel)
        {
            angle += juce::jlimit (0.0, 0.5, t - lastTravel) * 2.2;
            changed = true;
        }
        lastTravel = t;
        if (changed) repaint();
        return changed;
    }

    void TapeScreen::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        g.fillAll (juce::Colours::black);
        if (! reels.isValid()) return;
        // Cover-fit the picture.
        const float sc = juce::jmax (r.getWidth() / reels.getWidth(), r.getHeight() / reels.getHeight());
        const float ox = r.getCentreX() - reels.getWidth() * sc * 0.5f, oy = r.getCentreY() - reels.getHeight() * sc * 0.5f;
        const auto toScreen = juce::AffineTransform::scale (sc).translated (ox, oy);
        g.drawImageTransformed (reels, toScreen);

        // The reels turn: redraw each disc rotated around its own centre.
        const juce::Point<float> centres[2] = { { 98.0f, 60.0f }, { 348.0f, 60.0f } };
        const float radius = 99.0f;
        for (int i = 0; i < 2; ++i)
        {
            const auto c = centres[i];
            g.saveState();
            juce::Path disc;
            disc.addEllipse (c.x - radius, c.y - radius, 2 * radius, 2 * radius);
            g.reduceClipRegion (disc, toScreen);
            const float a = (float) angle * (i == 0 ? 1.0f : 0.8f);
            g.drawImageTransformed (reels, juce::AffineTransform::rotation (a, c.x, c.y).followedBy (toScreen));
            g.restoreState();
        }
        if (! on)
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillRect (r);
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRect (r, 1.0f);
    }

    //==============================================================================
    RoomScreen::RoomScreen (PolishProcessor& p) : proc (p)
    {
        setOpaque (true);
        setTooltip (juce::String::fromUTF8 ("El cuarto donde suena tu guitarra. Flechas: cambia de cuarto "
                                            "(ESTUDIO A madera grande, ESTUDIO B más pequeño, CABINA seca, PIEDRA)."));
        const auto base = juce::ImageCache::getFromMemory (BinaryData::room_jpg, BinaryData::room_jpgSize);
        if (! base.isValid()) return;
        const int w = base.getWidth(), h = base.getHeight();
        auto zoomed = [&] (float z, float yShift)
        {
            juce::Image im (juce::Image::RGB, w, h, true);
            juce::Graphics gg (im);
            gg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            gg.drawImageTransformed (base, juce::AffineTransform::scale (z, z, w * 0.5f, h * (0.5f + yShift)));
            return im;
        };
        auto tint = [] (juce::Image im, float sat, juce::Colour mul, float bright)
        {
            juce::Image::BitmapData d (im, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < d.height; ++y)
                for (int x = 0; x < d.width; ++x)
                {
                    const auto c = d.getPixelColour (x, y);
                    const float l = 0.3f * c.getFloatRed() + 0.59f * c.getFloatGreen() + 0.11f * c.getFloatBlue();
                    auto ch = [&] (float v, float m) { return juce::jlimit (0.0f, 1.0f, (l + sat * (v - l)) * m * bright); };
                    d.setPixelColour (x, y, juce::Colour::fromFloatRGBA (ch (c.getFloatRed(), mul.getFloatRed()),
                                                                         ch (c.getFloatGreen(), mul.getFloatGreen()),
                                                                         ch (c.getFloatBlue(), mul.getFloatBlue()), 1.0f));
                }
            return im;
        };
        pics[0] = base;
        pics[1] = zoomed (1.3f, 0.06f);
        pics[2] = tint (zoomed (1.8f, 0.1f), 0.8f, juce::Colour::fromFloatRGBA (1.0f, 0.95f, 0.9f, 1.0f), 0.8f);
        pics[3] = tint (base.createCopy(), 0.15f, juce::Colour::fromFloatRGBA (0.85f, 0.97f, 1.15f, 1.0f), 1.15f);
    }

    bool RoomScreen::update()
    {
        const int t = (int) proc.apvts.getRawParameterValue ("roomType")->load();
        if (t == shownRoom) return false;
        shownRoom = t;
        repaint();
        return true;
    }

    void RoomScreen::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat();
        g.fillAll (juce::Colours::black);
        const auto& im = pics[juce::jlimit (0, tone::numRooms - 1, shownRoom)];
        if (im.isValid())
        {
            g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            const float sc = juce::jmax (r.getWidth() / im.getWidth(), r.getHeight() / im.getHeight());
            g.drawImageTransformed (im, juce::AffineTransform::scale (sc).translated (r.getCentreX() - im.getWidth() * sc * 0.5f,
                                                                                     r.getCentreY() - im.getHeight() * sc * 0.5f));
        }
        // Name band at the bottom.
        auto band = r.removeFromBottom (22.0f);
        juce::ColourGradient bg (juce::Colours::transparentBlack, 0.0f, band.getY() - 10.0f, juce::Colours::black.withAlpha (0.75f), 0.0f, band.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRect (band.withTop (band.getY() - 10.0f));
        engraved (g, tone::roomInfo (shownRoom).name, band, 11.0f, juce::Justification::centred, juce::Colour (0xfff3dcb0));
        // Arrows.
        auto chevron = [&] (float cx, bool left)
        {
            juce::Path p;
            const float cy = getHeight() * 0.45f, s = 9.0f;
            p.startNewSubPath (cx + (left ? s * 0.5f : -s * 0.5f), cy - s);
            p.lineTo (cx + (left ? -s * 0.5f : s * 0.5f), cy);
            p.lineTo (cx + (left ? s * 0.5f : -s * 0.5f), cy + s);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.strokePath (p, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (0.0f, 1.0f));
            g.setColour (juce::Colours::white.withAlpha (0.92f));
            g.strokePath (p, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        chevron (16.0f, true);
        chevron ((float) getWidth() - 16.0f, false);
        if (proc.apvts.getRawParameterValue ("roomOn")->load() < 0.5f)
        {
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillAll();
        }
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRect (getLocalBounds().toFloat(), 1.0f);
    }

    void RoomScreen::mouseUp (const juce::MouseEvent& e)
    {
        int delta = 0;
        if (e.x < getWidth() * 0.3f) delta = -1;
        else if (e.x > getWidth() * 0.7f) delta = 1;
        if (delta == 0) return;
        auto* prm = proc.apvts.getParameter ("roomType");
        const int now = (int) proc.apvts.getRawParameterValue ("roomType")->load();
        const int next = (now + delta + tone::numRooms) % tone::numRooms;
        proc.beginEdit();
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 ((float) next));
        prm->endChangeGesture();
        update();
    }

    //==============================================================================
    ChainRow::ChainRow (PolishProcessor& p) : proc (p)
    {
        setTooltip (juce::String::fromUTF8 ("El orden en que pasa tu guitarra. Arrastra un módulo sobre otro para cambiarlos de lugar."));
    }

    juce::Rectangle<float> ChainRow::pill (int slot) const
    {
        const float w = 74.0f, gap = (getWidth() - 4.0f * w) / 3.0f;
        return { slot * (w + gap), (getHeight() - 24.0f) * 0.5f, w, 24.0f };
    }

    int ChainRow::slotAt (float x) const
    {
        for (int i = 0; i < tone::numModules; ++i)
            if (pill (i).expanded (12.0f, 10.0f).contains (x, pill (i).getCentreY())) return i;
        return -1;
    }

    bool ChainRow::update()
    {
        const auto o = proc.getOrder();
        const char* ids[4] = { "eqOn", "compOn", "tapeOn", "roomOn" };
        std::array<bool, tone::numModules> on {};
        for (int i = 0; i < 4; ++i) on[(size_t) i] = proc.apvts.getRawParameterValue (ids[i])->load() > 0.5f;
        if (o == shown && on == onShown) return false;
        shown = o; onShown = on;
        repaint();
        return true;
    }

    void ChainRow::paint (juce::Graphics& g)
    {
        static const char* names[4] = { "EQ", "COMP", "CINTA", "CUARTO" };
        for (int s = 0; s < tone::numModules; ++s)
        {
            auto r = pill (s);
            if (s == dragging) r = r.withX (juce::jlimit (0.0f, getWidth() - r.getWidth(), dragX - r.getWidth() * 0.5f));
            const int m = shown[(size_t) s];
            const bool on = m >= 0 && onShown[(size_t) m];
            g.setColour (juce::Colour (0xff0b1312));
            g.fillRoundedRectangle (r, 12.0f);
            g.setColour ((on ? col::cyan : col::textDim).withAlpha (s == hover ? 0.4f : 0.18f));
            g.drawRoundedRectangle (r.expanded (1.5f), 13.0f, 3.0f);
            g.setColour (on ? col::cyan : col::textDim);
            g.drawRoundedRectangle (r, 12.0f, 1.3f);
            if (m >= 0) engraved (g, names[m], r, 10.5f, juce::Justification::centred, on ? col::text : col::textDim);
            if (s < 3)
            {
                const float ax = pill (s).getRight() + (pill (s + 1).getX() - pill (s).getRight()) * 0.5f, ay = r.getCentreY();
                juce::Path a;
                a.startNewSubPath (ax - 7.0f, ay); a.lineTo (ax + 6.0f, ay);
                a.startNewSubPath (ax + 2.0f, ay - 4.0f); a.lineTo (ax + 6.0f, ay); a.lineTo (ax + 2.0f, ay + 4.0f);
                g.setColour (col::textDim);
                g.strokePath (a, juce::PathStrokeType (1.3f));
            }
        }
    }

    void ChainRow::mouseDown (const juce::MouseEvent& e) { dragging = slotAt (e.position.x); dragX = e.position.x; }

    void ChainRow::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragging < 0) return;
        dragX = e.position.x;
        hover = slotAt (dragX);
        if (hover == dragging) hover = -1;
        repaint();
    }

    void ChainRow::mouseUp (const juce::MouseEvent& e)
    {
        const int to = slotAt (e.position.x);
        if (dragging >= 0 && to >= 0 && to != dragging)
        {
            auto o = proc.getOrder();
            std::swap (o[(size_t) dragging], o[(size_t) to]);
            proc.setOrder (o);
        }
        dragging = hover = -1;
        shown = { -1, -1, -1, -1 };
        update();
        repaint();
    }

    //==============================================================================
    PresetBar::PresetBar (PolishProcessor& p) : proc (p)
    {
        setTooltip (juce::String::fromUTF8 ("Presets. Flechas: anterior / siguiente. Clic en el nombre: la lista completa."));
    }

    bool PresetBar::update()
    {
        const auto n = proc.getPresetName();
        if (n == shown) return false;
        shown = n;
        repaint();
        return true;
    }

    void PresetBar::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 9.0f);
        g.setColour (juce::Colour (0xff0a100f));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.drawRoundedRectangle (r, 9.0f, 1.0f);
        auto left = r.removeFromLeft (34.0f), right = r.removeFromRight (34.0f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.drawVerticalLine ((int) left.getRight(), r.getY() + 4.0f, r.getBottom() - 4.0f);
        g.drawVerticalLine ((int) right.getX(), r.getY() + 4.0f, r.getBottom() - 4.0f);
        auto chevron = [&] (juce::Rectangle<float> a, bool isLeft)
        {
            juce::Path p;
            const auto c = a.getCentre();
            p.startNewSubPath (c.x + (isLeft ? 3.0f : -3.0f), c.y - 6.0f);
            p.lineTo (c.x + (isLeft ? -3.0f : 3.0f), c.y);
            p.lineTo (c.x + (isLeft ? 3.0f : -3.0f), c.y + 6.0f);
            g.setColour (col::text);
            g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        chevron (left, true);
        chevron (right, false);
        g.setColour (col::cyan.brighter (0.3f));
        g.setFont (font (14.0f));
        g.drawText (shown, r, juce::Justification::centred, true);
    }

    void PresetBar::mouseUp (const juce::MouseEvent& e)
    {
        if (e.x < 34) { proc.stepPreset (-1); update(); return; }
        if (e.x > getWidth() - 34) { proc.stepPreset (1); update(); return; }
        juce::PopupMenu m;
        const auto list = proc.getPresets();
        for (int i = 0; i < list.size(); ++i)
        {
            if (i > 0 && list.getReference (i).file != juce::File() && list.getReference (i - 1).file == juce::File())
                m.addSeparator();
            m.addItem (i + 1, list.getReference (i).name, true, list.getReference (i).name == shown);
        }
        juce::Component::SafePointer<PresetBar> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
        {
            if (safe != nullptr && r > 0) { safe->proc.loadPreset (r - 1); safe->update(); }
        });
    }

    //==============================================================================
    void IconButton::paintButton (juce::Graphics& g, bool over, bool down)
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (r.translated (0.0f, 2.0f), 8.0f);
        g.setColour (juce::Colour (down ? 0xff060a09 : (over ? 0xff18221f : 0xff0d1413)));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (juce::Colours::white.withAlpha (0.1f));
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
        const auto c = r.getCentre();
        const auto ink = isEnabled() ? col::text : col::textDim.withAlpha (0.4f);
        g.setColour (ink);
        juce::Path p;
        if (icon == save)
        {
            auto b = juce::Rectangle<float> (0, 0, 16, 16).withCentre (c);
            p.startNewSubPath (b.getX(), b.getY());
            p.lineTo (b.getRight() - 4.0f, b.getY());
            p.lineTo (b.getRight(), b.getY() + 4.0f);
            p.lineTo (b.getRight(), b.getBottom());
            p.lineTo (b.getX(), b.getBottom());
            p.closeSubPath();
            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.drawRect (juce::Rectangle<float> (b.getX() + 4.0f, b.getY(), 7.0f, 5.0f), 1.4f);
            g.drawRect (juce::Rectangle<float> (b.getX() + 3.5f, b.getY() + 9.0f, 9.0f, 7.0f), 1.4f);
        }
        else
        {
            const float s = icon == undo ? 1.0f : -1.0f;
            p.addCentredArc (c.x, c.y + 2.0f, 7.0f, 6.0f, 0.0f, -s * 2.2f, s * 1.3f, true);
            g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float ax = c.x + 7.0f * std::sin (-s * 2.2f), ay = c.y + 2.0f - 6.0f * std::cos (-s * 2.2f);
            juce::Path head;
            head.startNewSubPath (ax - s * 4.0f, ay - 3.5f);
            head.lineTo (ax, ay);
            head.lineTo (ax + s * 4.5f, ay - 1.0f);
            g.strokePath (head, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void PowerButton::paintButton (juce::Graphics& g, bool over, bool)
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const auto c = r.getCentre();
        const float rad = r.getWidth() * 0.5f;
        const bool on = getToggleState();
        if (on)
        {
            g.setColour (col::cyan.withAlpha (0.25f));
            g.fillEllipse (r.expanded (1.5f));
        }
        juce::ColourGradient bez (juce::Colour (0xff3f4947), c.x, c.y - rad, juce::Colour (0xff060909), c.x, c.y + rad, false);
        g.setGradientFill (bez);
        g.fillEllipse (r);
        auto inner = r.reduced (3.0f);
        if (on)
        {
            juce::ColourGradient glow (col::cyan.withAlpha (0.55f), c.x, c.y, juce::Colour (0xff0b2524), c.x, c.y + inner.getHeight() * 0.6f, true);
            g.setGradientFill (glow);
        }
        else g.setColour (juce::Colour (over ? 0xff1c2524 : 0xff111716));
        g.fillEllipse (inner);
        juce::Path p;
        const float pr = rad * 0.45f;
        p.addCentredArc (c.x, c.y, pr, pr, 0.0f, 0.7f, 2.0f * pi - 0.7f, true);
        p.startNewSubPath (c.x, c.y - pr * 1.25f);
        p.lineTo (c.x, c.y - pr * 0.1f);
        g.setColour (on ? juce::Colour (0xffd8fffb) : col::textDim);
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    //==============================================================================
    Panel::Panel (PolishProcessor& p)
        : proc (p), presets (p), leds (p),
          salida (p, "salida", "SALIDA", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Volumen de salida del plugin.")),
          eq (p),
          cuerpo (p, "cuerpo", "CUERPO", col::cyan, juce::String::fromUTF8 ("El corte en 250 Hz (el barro / lo retumbón). Centro: tu curva. Derecha: corta más. Izquierda: no corta.")),
          medios (p, "medios", "MEDIOS", col::purple, juce::String::fromUTF8 ("El corte en 700 Hz (lo nasal / a caja de cartón). Centro: tu curva.")),
          filo (p, "filo", "FILO", col::yellow, juce::String::fromUTF8 ("Los cortes en 2.5 kHz y 4-4.5 kHz (lo que pica y lastima el oído). Centro: tu curva.")),
          brillo (p, "brillo", "BRILLO", col::orange, juce::String::fromUTF8 ("El brillo tipo amplificador Fender en 7 kHz y el corte de todo lo de arriba de 10 kHz. Centro: tu curva. Derecha: más brillante. Izquierda: más oscuro.")),
          comp (p, "comp", "COMP", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Cuánto aprieta el compresor funk. 0: apagado. Más: más sustain y más \"squish\".")),
          attack (p, "attack", "ATAQUE", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Qué tan rápido agarra. Lento (derecha): deja pasar el golpe de la púa, más funk. Rápido: más parejo.")),
          release (p, "release", "RELEASE", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Qué tan rápido suelta. Lento: más sustain y bombeo.")),
          compLevel (p, "compLevel", "NIVEL", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Volumen después del compresor (ya sube solo lo que baja; aquí lo ajustas).")),
          tape (p),
          cinta (p, "cinta", "CINTA", col::amber, juce::String::fromUTF8 ("Cuánta cinta: saturación suave, un poquito más de graves y un agudo más dulce. 0: apagado."), true),
          wow (p, "wow", "WOW", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Cuánto se mueve la afinación como en una cinta real (wow y flutter). 0: nada.")),
          room (p),
          cuarto (p, "cuarto", "CUARTO", col::cyan, juce::String::fromUTF8 ("Cuánto cuarto se oye (seco / mojado). 0: apagado.")),
          distancia (p, "distancia", "DISTANCIA", col::cyan, juce::String::fromUTF8 ("El micrófono cerca (izquierda) o lejos (derecha) del amplificador.")),
          cola (p, "cola", "COLA", col::cyan, juce::String::fromUTF8 ("Qué tan larga es la cola del cuarto.")),
          chain (p)
    {
        setWantsKeyboardFocus (true);
        logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);

        // Brushed metal texture (made once).
        brushed = juce::Image (juce::Image::ARGB, W * 2, H * 2, true);
        {
            juce::Graphics gg (brushed);
            gg.fillAll (col::plate);
            juce::Random rng (7);
            for (int y = 0; y < H * 2; ++y)
            {
                const float a = rng.nextFloat() * 0.06f;
                gg.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (a));
                gg.drawHorizontalLine (y, 0.0f, (float) W * 2);
                for (int k = 0; k < 3; ++k)
                {
                    const float x0 = rng.nextFloat() * W * 2, len = 40.0f + rng.nextFloat() * 260.0f;
                    gg.setColour ((rng.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (0.05f + rng.nextFloat() * 0.06f));
                    gg.drawHorizontalLine (y, x0, x0 + len);
                }
            }
        }

        addAndMakeVisible (presets);
        for (auto* b : { (juce::Button*) &saveButton, (juce::Button*) &undoButton, (juce::Button*) &redoButton })
            addAndMakeVisible (b);
        saveButton.setTooltip (juce::String::fromUTF8 ("Guarda tu propio preset."));
        undoButton.setTooltip (juce::String::fromUTF8 ("Deshace el último cambio. Cmd+Z"));
        redoButton.setTooltip (juce::String::fromUTF8 ("Rehace lo que deshiciste. Cmd+Shift+Z"));
        saveButton.onClick = [this] { askPresetName(); };
        undoButton.onClick = [this] { proc.undo(); refreshNow(); };
        redoButton.onClick = [this] { proc.redo(); refreshNow(); };

        vuL.label = "L"; vuR.label = "R"; compVu.label = "GR";
        addAndMakeVisible (vuL); addAndMakeVisible (vuR); addAndMakeVisible (compVu);
        addAndMakeVisible (leds);
        addAndMakeVisible (salida);

        static const char* ids[4] = { "eqOn", "compOn", "tapeOn", "roomOn" };
        static const char* tips[4] = { "Prende / apaga el EQ.", "Prende / apaga el compresor.", "Prende / apaga la cinta.", "Prende / apaga el cuarto." };
        for (int m = 0; m < tone::numModules; ++m)
        {
            power[m].setTooltip (juce::String::fromUTF8 (tips[m]));
            power[m].onStateChange = nullptr;
            power[m].onClick = nullptr;
            addAndMakeVisible (power[m]);
            powerAtt[m] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ids[m], power[m]);
            power[m].addMouseListener (this, false);
        }

        for (juce::Component* c : std::initializer_list<juce::Component*> { &eq, &cuerpo, &medios, &filo, &brillo, &comp, &attack, &release, &compLevel,
                                                                             &tape, &cinta, &wow, &room, &cuarto, &distancia, &cola, &chain })
            addAndMakeVisible (c);

        entrada.setSliderStyle (juce::Slider::LinearHorizontal);
        entrada.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        entrada.setTooltip (juce::String::fromUTF8 ("ENTRADA: cuánta señal le entra al plugin. Más entrada = el compresor y la cinta trabajan más. Doble clic: 0 dB."));
        entrada.setDoubleClickReturnValue (true, 0.0);
        entrada.onDragStart = [this] { proc.beginEdit(); };
        entradaAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "entrada", entrada);
        entrada.onValueChange = [this] { repaint (900, 352, 300, 48); };
        addAndMakeVisible (entrada);

        setSize (W, H);
        timerCallback();
        startTimerHz (30);
    }

    Panel::~Panel() { stopTimer(); }

    juce::Rectangle<int> Panel::module (int m) const
    {
        static const int xs[4] = { 13, 386, 638, 921 }, ws[4] = { 363, 241, 272, 270 };
        return { xs[m], 74, ws[m], 272 };
    }

    void Panel::resized()
    {
        presets.setBounds (420, 15, 228, 34);
        saveButton.setBounds (664, 15, 36, 34);
        undoButton.setBounds (720, 15, 40, 34);
        redoButton.setBounds (762, 15, 40, 34);
        vuL.setBounds (842, 6, 112, 52);
        vuR.setBounds (958, 6, 112, 52);
        leds.setBounds (1082, 8, 22, 50);
        salida.setBounds (1116, 2, 70, 62);

        for (int m = 0; m < tone::numModules; ++m)
            power[m].setBounds (module (m).getX() + 12, module (m).getY() + 10, 30, 30);

        auto screenOf = [this] (int m) { auto r = module (m); return juce::Rectangle<int> (r.getX() + 14, r.getY() + 46, r.getWidth() - 28, 134); };
        eq.setBounds (screenOf (0));
        tape.setBounds (screenOf (2));
        room.setBounds (screenOf (3));
        {
            auto r = module (1);
            compVu.setBounds (r.getX() + 24, r.getY() + 46, r.getWidth() - 48, 86);
        }

        auto row = [this] (int m, std::initializer_list<Knob*> knobs, int y, int size)
        {
            const auto r = module (m);
            const int n = (int) knobs.size();
            const float step = (float) (r.getWidth() - 20) / (float) n;
            int i = 0;
            for (auto* k : knobs)
            {
                const int cx = r.getX() + 10 + juce::roundToInt (step * (i + 0.5f));
                k->setBounds (cx - size / 2 - 6, y, size + 12, size + 15);
                ++i;
            }
        };
        row (0, { &cuerpo, &medios, &filo, &brillo }, 262, 58);
        row (1, { &comp, &attack }, 205, 50);
        row (1, { &release, &compLevel }, 273, 50);
        {
            const auto r = module (2);
            cinta.setBounds (r.getX() + 40, 252, 104, 90);
            wow.setBounds (r.getRight() - 106, 268, 66, 65);
        }
        row (3, { &cuarto, &distancia, &cola }, 262, 58);

        chain.setBounds (330, 356, 412, 34);
        entrada.setBounds (962, 360, 214, 26);
    }

    void Panel::paint (juce::Graphics& g)
    {
        g.drawImage (brushed, getLocalBounds().toFloat());
        // Soft light from the top.
        juce::ColourGradient light (juce::Colours::white.withAlpha (0.05f), (float) W * 0.4f, 0.0f, juce::Colours::black.withAlpha (0.25f), (float) W * 0.4f, (float) H, false);
        g.setGradientFill (light);
        g.fillRect (getLocalBounds());

        // Top bar.
        plate (g, { 4.0f, 3.0f, (float) W - 8.0f, 60.0f }, 6.0f);
        if (logo.isValid())
        {
            const float h = 30.0f, w = h * logo.getWidth() / (float) logo.getHeight();
            g.setOpacity (0.92f);
            g.drawImage (logo, juce::Rectangle<float> (24.0f, 17.0f, w, h), juce::RectanglePlacement::centred);
            g.setOpacity (1.0f);
            engraved (g, "GUITAR POLISH", { 28.0f + w, 17.0f, 220.0f, 30.0f }, 15.0f, juce::Justification::centredLeft);
        }
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawVerticalLine (708, 18.0f, 48.0f);
        g.drawVerticalLine (816, 18.0f, 48.0f);

        // Modules.
        static const char* titles[4] = { "EQ", "COMP", "CINTA", "CUARTO" };
        for (int m = 0; m < tone::numModules; ++m)
        {
            const auto r = module (m).toFloat();
            plate (g, r, 7.0f);
            engraved (g, titles[m], { r.getX() + 48.0f, r.getY() + 12.0f, 120.0f, 26.0f }, 13.0f, juce::Justification::centredLeft);
        }
        well (g, eq.getBounds().toFloat(), 3.0f);
        well (g, tape.getBounds().toFloat(), 3.0f);
        well (g, room.getBounds().toFloat(), 3.0f);
        well (g, compVu.getBounds().toFloat(), 6.0f);

        // Bottom bar.
        plate (g, { 4.0f, 351.0f, (float) W - 8.0f, 45.0f }, 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawVerticalLine (300, 360.0f, 388.0f);
        g.drawVerticalLine (772, 360.0f, 388.0f);
        engraved (g, juce::String::fromUTF8 ("CADENA"), { 210.0f, 360.0f, 80.0f, 28.0f }, 10.0f, juce::Justification::centredRight, col::textDim);
        engraved (g, "ENTRADA", { 860.0f, 360.0f, 92.0f, 28.0f }, 10.0f, juce::Justification::centredRight, col::textDim);
        engraved (g, "LACH Music", { 26.0f, 360.0f, 160.0f, 28.0f }, 10.0f, juce::Justification::centredLeft, col::textDim);
        const float db = (float) entrada.getValue();
        engraved (g, (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB", { 1110.0f, 384.0f, 70.0f, 12.0f }, 8.5f,
                  juce::Justification::centredRight, col::textDim);
    }

    void Panel::paintOverChildren (juce::Graphics& g)
    {
        // A module that is off looks dimmed (its screen does its own dimming).
        for (int m = 0; m < tone::numModules; ++m)
            if (! shownOn[m])
            {
                auto r = module (m).toFloat().withTrimmedTop (184.0f).reduced (4.0f);
                if (m == 1) r = module (m).toFloat().withTrimmedTop (132.0f).reduced (4.0f);
                g.setColour (juce::Colours::black.withAlpha (0.4f));
                g.fillRoundedRectangle (r, 6.0f);
            }
    }

    void Panel::timerCallback()
    {
        vuL.setValue (proc.getOutputVu (0));
        vuR.setValue (proc.getOutputVu (1));
        compVu.setValue (proc.apvts.getRawParameterValue ("compOn")->load() > 0.5f ? proc.getCompReductionDb() : 0.0f);
        leds.update();
        eq.update();
        tape.update();
        room.update();
        chain.update();
        presets.update();
        undoButton.setEnabled (proc.undoManager.canUndo());
        redoButton.setEnabled (proc.undoManager.canRedo());
        static const char* ids[4] = { "eqOn", "compOn", "tapeOn", "roomOn" };
        bool changed = false;
        for (int m = 0; m < tone::numModules; ++m)
        {
            const bool on = proc.apvts.getRawParameterValue (ids[m])->load() > 0.5f;
            if (on != shownOn[m]) { shownOn[m] = on; changed = true; }
        }
        if (changed) { repaint(); eq.repaint(); tape.repaint(); room.repaint(); }
    }

    bool Panel::keyPressed (const juce::KeyPress& k)
    {
        if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
        {
            if (k.getModifiers().isShiftDown()) proc.redo(); else proc.undo();
            refreshNow();
            return true;
        }
        return false;
    }

    void Panel::askPresetName()
    {
        nameBox = std::make_unique<juce::AlertWindow> (juce::String::fromUTF8 ("Guardar preset"),
                                                       juce::String::fromUTF8 ("Nombre de tu preset:"), juce::MessageBoxIconType::NoIcon, this);
        nameBox->addTextEditor ("name", proc.getPresetName());
        nameBox->addButton ("GUARDAR", 1, juce::KeyPress (juce::KeyPress::returnKey));
        nameBox->addButton ("CANCELAR", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<Panel> safe (this);
        nameBox->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int r)
        {
            if (safe == nullptr || safe->nameBox == nullptr) return;
            if (r == 1) safe->proc.saveUserPreset (safe->nameBox->getTextEditorContents ("name"));
            safe->nameBox.reset();
            safe->refreshNow();
        }), false);
    }
}

//==============================================================================
PolishEditor::PolishEditor (PolishProcessor& p)
    : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    constexpr int W = polish::Panel::W, H = polish::Panel::H;
    // Resizable by dragging the corner. The whole interface is scaled as one picture,
    // so the layout never changes and it costs no extra CPU while it sits open.
    const int savedWidth = juce::jlimit (W / 2, W * 2, (int) proc.apvts.state.getProperty ("uiWidth", 1080));
    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 2, H * 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / (double) H);
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) H / W));
}

PolishEditor::~PolishEditor() { setLookAndFeel (nullptr); }

void PolishEditor::resized()
{
    constexpr int W = polish::Panel::W, H = polish::Panel::H;
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, W, H);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) W));
}
