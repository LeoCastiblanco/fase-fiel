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
            juce::ColourGradient grad (juce::Colour (0xff585f7b), c.x - r, c.y - r, juce::Colour (0xff15171d), c.x + r, c.y + r, false);
            g.setGradientFill (grad);
            g.fillEllipse (c.x - r, c.y - r, 2 * r, 2 * r);
            g.setColour (juce::Colour (0xff0c0d10));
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
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff181a21));
        setColour (juce::PopupMenu::textColourId, col::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, col::cyan.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff13141a));
        setColour (juce::TooltipWindow::textColourId, col::text);
        setColour (juce::TooltipWindow::outlineColourId, col::cyan.withAlpha (0.4f));
        setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff1f212b));
        setColour (juce::AlertWindow::textColourId, col::text);
        setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0f1115));
        setColour (juce::TextEditor::textColourId, col::text);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff262935));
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
            g.setColour (juce::Colour (0xff0d0e12));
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
        juce::ColourGradient skirt (juce::Colour (0xff292c38), c.x, c.y - body, juce::Colour (0xff060608), c.x, c.y + body, false);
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
        juce::ColourGradient metal (juce::Colour (0xffa0adde), c.x - cap * 0.5f, c.y - cap * 0.7f,
                                    juce::Colour (0xff3a3f51), c.x + cap * 0.6f, c.y + cap, true);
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
        g.setColour (juce::Colour (0xff090a0d));
        g.fillRoundedRectangle (track, 3.0f);
        auto lit = track.withRight (pos);
        g.setColour (col::cyan.withAlpha (0.25f));
        g.fillRoundedRectangle (lit.expanded (0.0f, 2.5f), 4.0f);
        g.setColour (col::cyan);
        g.fillRoundedRectangle (lit.reduced (0.0f, 1.0f), 2.0f);

        auto thumb = juce::Rectangle<float> (0.0f, 0.0f, 16.0f, 24.0f).withCentre ({ pos, cy });
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillRoundedRectangle (thumb.translated (0.0f, 2.0f), 4.0f);
        juce::ColourGradient m (juce::Colour (0xffbfceff), thumb.getX(), thumb.getY(), juce::Colour (0xff525972), thumb.getRight(), thumb.getBottom(), false);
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
        g.setColour (juce::Colour (down ? 0xff0e0f13 : (over ? 0xff262935 : 0xff191a22)));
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
        slider.addMouseListener (this, false);
        addAndMakeVisible (slider);
    }

    void Knob::resized()
    {
        if (side)
        {
            const int d = getHeight();
            slider.setBounds (0, 0, d, d);
            return;
        }
        auto r = getLocalBounds();
        r.removeFromBottom (big ? 18 : 15);
        const int d = juce::jmin (r.getWidth(), r.getHeight());
        slider.setBounds (r.withSizeKeepingCentre (d, d));
    }

    void Knob::paint (juce::Graphics& g)
    {
        if (side)
        {
            auto t = getLocalBounds().toFloat().withTrimmedLeft ((float) getHeight() + 6.0f);
            engraved (g, name, t.removeFromTop (t.getHeight() * 0.5f), 9.5f, juce::Justification::bottomLeft);
            engraved (g, slider.getTextFromValue (slider.getValue()), t, 9.5f, juce::Justification::topLeft, col::cyan);
            return;
        }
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
        const bool small = r.getHeight() < 60.0f;
        const float corner = small ? 5.0f : 7.0f;

        // Chrome bezel with a black gap, like a real meter mounted in the panel.
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), corner);
        juce::ColourGradient chrome (juce::Colour (0xffcbdbff), r.getX(), r.getY(), juce::Colour (0xff373b4c), r.getX(), r.getBottom(), false);
        chrome.addColour (0.45, juce::Colour (0xff818bb3));
        chrome.addColour (0.55, juce::Colour (0xff575d78));
        g.setGradientFill (chrome);
        g.fillRoundedRectangle (r, corner);
        auto gap = r.reduced (small ? 2.5f : 3.5f);
        g.setColour (juce::Colour (0xff060608));
        g.fillRoundedRectangle (gap, corner - 1.5f);
        auto face = gap.reduced (small ? 1.5f : 2.5f);

        // Warm back-lit face.
        juce::ColourGradient fg (juce::Colour (0xfffff0c8), face.getCentreX(), face.getBottom() - face.getHeight() * 0.15f,
                                 juce::Colour (0xffc8964e), face.getX(), face.getY(), true);
        fg.addColour (0.55, col::vuFace);
        g.setGradientFill (fg);
        g.fillRoundedRectangle (face, corner - 2.5f);
        g.saveState();
        g.reduceClipRegion (face.toNearestInt());

        const juce::Point<float> pivot (face.getCentreX(), face.getBottom() + face.getHeight() * (small ? 0.30f : 0.36f));
        const float radius = face.getHeight() * (small ? 1.0f : 0.98f);
        const float a0 = -0.78f, a1 = 0.78f;
        auto at = [&] (float p, float rr) { const float a = a0 + p * (a1 - a0); return juce::Point<float> (pivot.x + rr * std::sin (a), pivot.y - rr * std::cos (a)); };
        auto arcPath = [&] (float p0, float p1, float rr)
        {
            juce::Path p;
            for (int i = 0; i <= 32; ++i) { auto pt = at (p0 + (p1 - p0) * i / 32.0f, rr); if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt); }
            return p;
        };
        const juce::Colour ink (0xff231a12), redInk (0xffc8302a);
        const float zero = vuPos (0.0f), scaleR = radius * 0.84f;

        // Scale band: black to 0 VU, red above.
        g.setColour (ink);
        g.strokePath (arcPath (0.0f, zero, scaleR), juce::PathStrokeType (small ? 1.0f : 1.3f));
        g.setColour (redInk);
        g.strokePath (arcPath (zero, 1.0f, scaleR + (small ? 1.5f : 2.5f)), juce::PathStrokeType (small ? 3.0f : 5.0f));

        // Ticks: minor every dB from -10, majors with numbers.
        for (int db = -20; db <= 3; ++db)
        {
            if (db < -10 && db != -20 && db != -15) continue;
            const bool major = db == -20 || db == -10 || db == -7 || db == -5 || db == -3 || db == -2 || db == -1 || db == 0 || db == 1 || db == 2 || db == 3;
            const float p = vuPos ((float) db);
            const float len = (major ? 0.13f : 0.07f) * radius * (small ? 0.8f : 1.0f);
            g.setColour (db > 0 ? redInk : ink);
            g.drawLine ({ at (p, scaleR), at (p, scaleR + len) }, major ? 1.2f : 0.7f);
        }
        const float fs = juce::jlimit (6.0f, 12.5f, face.getHeight() * 0.16f);
        g.setFont (font (fs, false));
        for (int db : { -20, -10, -7, -5, -3, 0, 1, 3 })
        {
            if (db == -7 || (small && db == 1)) continue;
            const auto tp = at (vuPos ((float) db), scaleR + radius * 0.26f);
            g.setColour (db > 0 ? redInk : ink);
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (tp.x - 14.0f, tp.y - fs * 0.6f, 28.0f, fs * 1.2f),
                        juce::Justification::centred, false);
        }

        // "VU" mark and the meter's name.
        g.setColour (ink.withAlpha (0.85f));
        g.setFont (font (fs * (small ? 1.15f : 1.35f)).withExtraKerningFactor (0.08f));
        g.drawText ("VU", juce::Rectangle<float> (face.getCentreX() - 30.0f, pivot.y - radius * 0.56f - fs * 0.7f, 60.0f, fs * 1.4f),
                    juce::Justification::centred, false);
        g.setFont (font (fs * 0.75f));
        g.setColour (ink.withAlpha (0.6f));
        if (label.isNotEmpty())
            g.drawText (label, face.reduced (6.0f, 3.0f), juce::Justification::bottomRight, false);
        g.drawText ("LACH", face.reduced (6.0f, 3.0f), juce::Justification::bottomLeft, false);

        // Needle with a shadow, under a black pivot cover.
        const auto tip = at (juce::jlimit (-0.04f, 1.04f, shown), radius * 0.97f);
        g.setColour (juce::Colours::black.withAlpha (0.18f));
        g.drawLine (pivot.x + 3.0f, pivot.y, tip.x + 3.0f, tip.y + 2.0f, 2.0f);
        g.setColour (juce::Colour (0xff120c08));
        g.drawLine (pivot.x, pivot.y, tip.x, tip.y, small ? 1.1f : 1.4f);
        const auto tipBase = at (juce::jlimit (-0.04f, 1.04f, shown), radius * 0.80f);
        g.setColour (redInk);
        g.drawLine (tipBase.x, tipBase.y, tip.x, tip.y, small ? 1.3f : 1.7f);
        const float capR = face.getHeight() * (small ? 0.36f : 0.40f);
        juce::ColourGradient capG (juce::Colour (0xff3a3632), pivot.x, pivot.y - capR, juce::Colour (0xff0b0907), pivot.x, pivot.y, false);
        g.setGradientFill (capG);
        g.fillEllipse (pivot.x - capR * 1.25f, pivot.y - capR, capR * 2.5f, capR * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (pivot.x - capR * 1.25f, pivot.y - capR, capR * 2.5f, capR * 2.0f, 1.0f);

        // Peak light.
        if (peakLight)
        {
            const float lr = small ? 2.5f : 3.5f;
            const juce::Point<float> lc (face.getRight() - lr * 3.0f, face.getY() + lr * 3.0f);
            g.setColour (redInk.withAlpha (shown > 0.97f ? 0.45f : 0.0f));
            g.fillEllipse (lc.x - lr * 2.0f, lc.y - lr * 2.0f, lr * 4.0f, lr * 4.0f);
            g.setColour (shown > 0.97f ? juce::Colour (0xffff4a3a) : juce::Colour (0xff5a2a22));
            g.fillEllipse (lc.x - lr, lc.y - lr, lr * 2.0f, lr * 2.0f);
        }

        // Glass: soft curved reflection + inner shadow.
        juce::Path shine;
        shine.addEllipse (face.getX() - face.getWidth() * 0.2f, face.getY() - face.getHeight() * 0.9f, face.getWidth() * 1.4f, face.getHeight() * 1.35f);
        g.setColour (juce::Colours::white.withAlpha (0.13f));
        g.fillPath (shine);
        g.restoreState();
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (face, corner - 2.5f, 1.2f);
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
        juce::ColourGradient bg (juce::Colour (0xff14161c), r.getX(), r.getY(), juce::Colour (0xff0a0b0e), r.getX(), r.getBottom(), false);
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
    TapeScreen::TapeScreen (PolishProcessor& p) : proc (p) { setOpaque (true); }

    bool TapeScreen::update()
    {
        const bool isOn = proc.apvts.getRawParameterValue ("tapeOn")->load() > 0.5f;
        const float amt = proc.apvts.getRawParameterValue ("cinta")->load();
        bool changed = isOn != on || std::abs (amt - shownAmount) > 0.5f;
        on = isOn; shownAmount = amt;

        // Like a real machine: the reels turn while the song plays (Play in the DAW), the tape
        // goes from the left reel to the right one along the song, and the emptier reel turns faster.
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const double dt = juce::jlimit (0.0, 0.2, now - lastTravel);
        lastTravel = now;
        const bool rolling = proc.hasTransport() ? proc.isSongPlaying() : proc.isActive();
        const float f = (float) std::fmod (juce::jmax (0.0, proc.getSongSeconds()) / 600.0, 1.0); // a 10-minute reel
        const float lo = 0.30f, hi = 0.88f;
        const float p1 = std::sqrt (lo * lo + (hi * hi - lo * lo) * (1.0f - f));
        const float p2 = std::sqrt (lo * lo + (hi * hi - lo * lo) * f);
        if (std::abs (p1 - pack1) > 0.002f) { pack1 = p1; pack2 = p2; changed = true; }
        if (rolling)
        {
            angle += dt * 1.6 / pack1;
            angle2 += dt * 1.6 / pack2;
            changed = true;
        }
        if (changed) repaint();
        return changed;
    }

    void TapeScreen::paint (juce::Graphics& g)
    {
        // Minimal drawing of a tape machine: two reels, the tape, the head with its light.
        auto r = getLocalBounds().toFloat();
        juce::ColourGradient bg (juce::Colour (0xff16181e), r.getCentreX(), r.getY(), juce::Colour (0xff090a0d), r.getCentreX(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRect (r);

        const float R = r.getHeight() * 0.36f;
        const juce::Point<float> c1 (r.getX() + r.getWidth() * 0.27f, r.getY() + r.getHeight() * 0.42f),
                                 c2 (r.getX() + r.getWidth() * 0.73f, c1.y);
        const float packL = R * pack1, packR = R * pack2;
        const juce::Point<float> head (r.getCentreX(), r.getBottom() - r.getHeight() * 0.14f);
        const float glow = 0.25f + 0.75f * shownAmount / 100.0f;
        const juce::Colour line = col::text.withAlpha (on ? 0.75f : 0.35f);
        const juce::Colour warm = col::amber.withAlpha (on ? 1.0f : 0.4f);

        // Tape path: from each pack down around two guides to the head.
        const juce::Point<float> g1 (head.x - r.getWidth() * 0.13f, head.y), g2 (head.x + r.getWidth() * 0.13f, head.y);
        juce::Path tapeP;
        tapeP.startNewSubPath (c1.x - packL * 0.15f, c1.y + packL * 0.99f);
        tapeP.lineTo (g1.x, g1.y + 5.0f);
        tapeP.lineTo (g2.x, g2.y + 5.0f);
        tapeP.lineTo (c2.x + packR * 0.15f, c2.y + packR * 0.99f);
        g.setColour (juce::Colour (0xff6b4a2a).withAlpha (on ? 1.0f : 0.5f));
        g.strokePath (tapeP, juce::PathStrokeType (2.0f));
        for (auto gp : { g1, g2 })
        {
            g.setColour (line);
            g.drawEllipse (gp.x - 5.0f, gp.y, 10.0f, 10.0f, 1.3f);
        }

        // Head + light.
        auto headBox = juce::Rectangle<float> (0.0f, 0.0f, 26.0f, 14.0f).withCentre ({ head.x, head.y + 2.0f });
        g.setColour (warm.withAlpha (0.18f * glow));
        g.fillEllipse (headBox.getCentreX() - 26.0f, headBox.getY() - 22.0f, 52.0f, 44.0f);
        g.setColour (juce::Colour (0xff1c1e26));
        g.fillRoundedRectangle (headBox, 3.0f);
        g.setColour (line);
        g.drawRoundedRectangle (headBox, 3.0f, 1.2f);
        g.setColour (warm.withAlpha (on ? glow : 0.3f));
        g.fillEllipse (headBox.getCentreX() - 3.0f, headBox.getY() - 9.0f, 6.0f, 6.0f);

        // Reels.
        auto reel = [&] (juce::Point<float> c, float pack, float a)
        {
            g.setColour (juce::Colour (0xff2a1d14).withAlpha (on ? 1.0f : 0.6f));
            g.fillEllipse (c.x - pack, c.y - pack, 2 * pack, 2 * pack);
            g.setColour (juce::Colour (0xff8a5d35).withAlpha (on ? 0.7f : 0.3f));
            g.drawEllipse (c.x - pack, c.y - pack, 2 * pack, 2 * pack, 1.0f);
            // Flange: thin metal ring with three windows that turn.
            juce::Path flange;
            flange.addEllipse (c.x - R, c.y - R, 2 * R, 2 * R);
            for (int k = 0; k < 3; ++k)
            {
                const float wa = a + (float) k * 2.0f * pi / 3.0f;
                juce::Path win;
                win.addPieSegment (c.x - R * 0.86f, c.y - R * 0.86f, R * 1.72f, R * 1.72f, wa - 0.55f, wa + 0.55f, 0.36f);
                flange.addPath (win);
            }
            flange.setUsingNonZeroWinding (false);
            g.setColour (juce::Colour (0xffa8b5e9).withAlpha (on ? 0.16f : 0.08f));
            g.fillPath (flange);
            g.setColour (line);
            g.drawEllipse (c.x - R, c.y - R, 2 * R, 2 * R, 1.5f);
            for (int k = 0; k < 3; ++k)
            {
                const float wa = a + (float) k * 2.0f * pi / 3.0f;
                juce::Path win;
                win.addPieSegment (c.x - R * 0.86f, c.y - R * 0.86f, R * 1.72f, R * 1.72f, wa - 0.55f, wa + 0.55f, 0.36f);
                g.setColour (line.withMultipliedAlpha (0.6f));
                g.strokePath (win, juce::PathStrokeType (1.0f));
            }
            // Hub.
            const float hr = R * 0.2f;
            juce::ColourGradient hub (juce::Colour (0xffb5c3fb), c.x - hr, c.y - hr, juce::Colour (0xff383d4e), c.x + hr, c.y + hr, false);
            g.setGradientFill (hub);
            g.fillEllipse (c.x - hr, c.y - hr, 2 * hr, 2 * hr);
            g.setColour (juce::Colour (0xff0d0e12));
            g.fillEllipse (c.x - hr * 0.35f, c.y - hr * 0.35f, hr * 0.7f, hr * 0.7f);
        };
        // Both reels turn clockwise, pulling the tape from left to right.
        reel (c1, packL, (float) angle);
        reel (c2, packR, (float) angle2);

        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRect (r, 1.0f);
    }

    //==============================================================================
    RoomScreen::RoomScreen (PolishProcessor& p) : proc (p)
    {
        setOpaque (true);
        setTooltip (juce::String::fromUTF8 ("El cuarto donde suena tu guitarra. Flechas: cambia de cuarto "
                                            "(ESTUDIO A madera grande, ESTUDIO B más pequeño, CABINA seca, PIEDRA)."));
    }

    bool RoomScreen::update()
    {
        const int t = (int) proc.apvts.getRawParameterValue ("roomType")->load();
        // DISTANCIA: the amp glides closer / farther (eased, so it looks like it moves).
        const float target = proc.apvts.getRawParameterValue ("distancia")->load() / 100.0f;
        if (shownDist < 0.0f) shownDist = target;
        const float next = std::abs (target - shownDist) < 0.002f ? target : shownDist + 0.25f * (target - shownDist);
        if (t == shownRoom && next == shownDist) return false;
        shownRoom = t; shownDist = next;
        repaint();
        return true;
    }

    void RoomScreen::paint (juce::Graphics& g)
    {
        // Simple and clean: an empty room in perspective with one guitar amp in the middle.
        auto r = getLocalBounds().toFloat();
        const int type = juce::jlimit (0, tone::numRooms - 1, shownRoom);
        const bool stone = type == 3, booth = type == 2;
        const auto view = r.withTrimmedBottom (22.0f);
        g.fillAll (juce::Colour (0xff0a0c10));

        // Back wall size: a smaller room looks closer.
        static const float wallW[4] = { 0.50f, 0.60f, 0.72f, 0.48f };
        static const float wallH[4] = { 0.56f, 0.62f, 0.72f, 0.56f };
        const float bw = view.getWidth() * wallW[type], bh = view.getHeight() * wallH[type];
        const auto back = juce::Rectangle<float> (view.getCentreX() - bw * 0.5f, view.getY() + view.getHeight() * 0.12f, bw, bh);

        const juce::Colour tone = stone ? juce::Colour (0xff2a3038) : (booth ? juce::Colour (0xff23262c) : juce::Colour (0xff3a2a1c));
        const juce::Colour lineCol = stone ? juce::Colour (0xffb4c0cc) : (booth ? juce::Colour (0xff9aa0a8) : juce::Colour (0xffd9a66a));

        auto quad = [&] (juce::Point<float> a, juce::Point<float> b, juce::Point<float> c, juce::Point<float> d, juce::Colour top, juce::Colour bottom)
        {
            juce::Path p; p.startNewSubPath (a); p.lineTo (b); p.lineTo (c); p.lineTo (d); p.closeSubPath();
            const auto bb = p.getBounds();
            g.setGradientFill (juce::ColourGradient (top, bb.getX(), bb.getY(), bottom, bb.getX(), bb.getBottom(), false));
            g.fillPath (p);
        };
        const auto tl = view.getTopLeft(), tr = view.getTopRight(), bl = view.getBottomLeft(), br = view.getBottomRight();
        quad (tl, tr, back.getTopRight(), back.getTopLeft(), tone.darker (0.75f), tone.darker (0.5f));                // ceiling
        quad (tl, back.getTopLeft(), back.getBottomLeft(), bl, tone.darker (0.45f), tone.darker (0.6f));              // left wall
        quad (tr, back.getTopRight(), back.getBottomRight(), br, tone.darker (0.45f), tone.darker (0.6f));            // right wall
        quad (back.getBottomLeft(), back.getBottomRight(), br, bl, tone.darker (0.15f), tone.darker (0.55f));         // floor
        g.setGradientFill (juce::ColourGradient (tone.brighter (0.1f), back.getCentreX(), back.getY(), tone.darker (0.25f), back.getCentreX(), back.getBottom(), false));
        g.fillRect (back);

        // A few quiet details on the back wall: wood slats, foam, or stone.
        g.setColour (lineCol.withAlpha (0.10f));
        if (stone)
        {
            const float rowH = bh / 6.0f;
            for (int row = 1; row < 6; ++row) g.drawHorizontalLine ((int) (back.getY() + row * rowH), back.getX(), back.getRight());
            for (int row = 0; row < 6; ++row)
                for (float x = back.getX() + (row % 2 ? rowH * 0.8f : rowH * 1.9f); x < back.getRight(); x += rowH * 2.2f)
                    g.drawVerticalLine ((int) x, back.getY() + row * rowH, back.getY() + (row + 1) * rowH);
        }
        else if (booth)
        {
            const float cell = bw / 7.0f;
            for (float x = back.getX() + 2.0f; x + cell <= back.getRight() + 1.0f; x += cell)
                for (float y = back.getY() + 2.0f; y + cell <= back.getBottom() + 1.0f; y += cell)
                    g.fillRoundedRectangle (x + 1.5f, y + 1.5f, cell - 3.0f, cell - 3.0f, 2.0f);
        }
        else
            for (int k = 1; k < 12; ++k) g.drawVerticalLine ((int) (back.getX() + bw * k / 12.0f), back.getY(), back.getBottom());
        // Edges of the room.
        g.setColour (lineCol.withAlpha (0.22f));
        g.drawRect (back, 1.0f);
        g.drawLine ({ tl, back.getTopLeft() }, 1.0f);
        g.drawLine ({ tr, back.getTopRight() }, 1.0f);
        g.drawLine ({ bl, back.getBottomLeft() }, 1.0f);
        g.drawLine ({ br, back.getBottomRight() }, 1.0f);

        // Soft light from above onto the floor.
        const float dl = juce::jlimit (0.0f, 1.0f, shownDist);
        const auto floorC = juce::Point<float> (view.getCentreX(), juce::jmap (dl, view.getBottom() - 6.0f, back.getBottom() + 6.0f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffff0d0).withAlpha (0.16f), floorC.x, floorC.y,
                                                 juce::Colours::transparentWhite, floorC.x + view.getWidth() * 0.35f, floorC.y, true));
        g.fillEllipse (floorC.x - view.getWidth() * 0.35f, floorC.y - 20.0f, view.getWidth() * 0.7f, 40.0f);

        // The amp: a combo standing on the floor. Close mic (DISTANCIA 0) = the amp right in
        // front of you, big; far = small, back against the wall.
        const float d = juce::jlimit (0.0f, 1.0f, shownDist);
        const float ah = view.getHeight() * (0.62f - 0.40f * d), aw = ah * 1.35f;
        const float ampBottom = juce::jmap (d, view.getBottom() - 3.0f, back.getBottom() + 3.0f);
        const auto amp = juce::Rectangle<float> (view.getCentreX() - aw * 0.5f, ampBottom - ah, aw, ah);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (amp.getX() - 4.0f, amp.getBottom() - 4.0f, aw + 8.0f, 9.0f);                                // shadow
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2c), amp.getX(), amp.getY(), juce::Colour (0xff111113), amp.getX(), amp.getBottom(), false));
        g.fillRoundedRectangle (amp, 4.0f);                                                                          // tolex
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawRoundedRectangle (amp, 4.0f, 1.0f);
        // Control panel with knobs and a red jewel light.
        auto panel = amp.reduced (aw * 0.06f, 0.0f).withTrimmedTop (ah * 0.07f).withHeight (ah * 0.17f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8d2c4), panel.getX(), panel.getY(), juce::Colour (0xff8f897d), panel.getX(), panel.getBottom(), false));
        g.fillRoundedRectangle (panel, 1.5f);
        for (int k = 0; k < 6; ++k)
        {
            const float kx = panel.getX() + panel.getWidth() * (0.14f + 0.12f * k), ky = panel.getCentreY(), kr = panel.getHeight() * 0.26f;
            g.setColour (juce::Colour (0xff141414));
            g.fillEllipse (kx - kr, ky - kr, 2 * kr, 2 * kr);
        }
        const float jr = panel.getHeight() * 0.22f;
        const juce::Point<float> jewel (panel.getRight() - panel.getWidth() * 0.1f, panel.getCentreY());
        g.setColour (juce::Colour (0xffff3b2f).withAlpha (0.35f));
        g.fillEllipse (jewel.x - jr * 2.2f, jewel.y - jr * 2.2f, jr * 4.4f, jr * 4.4f);
        g.setColour (juce::Colour (0xffff5a40));
        g.fillEllipse (jewel.x - jr, jewel.y - jr, 2 * jr, 2 * jr);
        // Grille cloth with a fine weave.
        auto grille = amp.reduced (aw * 0.06f, 0.0f).withTrimmedTop (ah * 0.30f).withTrimmedBottom (ah * 0.08f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffb9ad92), grille.getX(), grille.getY(), juce::Colour (0xff6e6553), grille.getX(), grille.getBottom(), false));
        g.fillRoundedRectangle (grille, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        for (float x = grille.getX() + 2.0f; x < grille.getRight(); x += 2.5f) g.drawVerticalLine ((int) x, grille.getY(), grille.getBottom());
        for (float y = grille.getY() + 2.0f; y < grille.getBottom(); y += 2.5f) g.drawHorizontalLine ((int) y, grille.getX(), grille.getRight());
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.drawRoundedRectangle (grille, 2.0f, 1.0f);
        // Handle on top.
        auto handle = juce::Rectangle<float> (0.0f, 0.0f, aw * 0.32f, 5.0f).withCentre ({ amp.getCentreX(), amp.getY() - 1.5f });
        g.setColour (juce::Colour (0xff0c0c0d));
        g.fillRoundedRectangle (handle, 2.5f);

        // Name band + arrows.
        auto band = r.removeFromBottom (22.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (band);
        engraved (g, tone::roomInfo (type).name, band, 11.0f, juce::Justification::centred, lineCol.brighter (0.3f));
        auto chevron = [&] (float cx, bool left)
        {
            juce::Path p;
            const float cy = band.getCentreY(), s = 5.0f;
            p.startNewSubPath (cx + (left ? s * 0.6f : -s * 0.6f), cy - s);
            p.lineTo (cx + (left ? -s * 0.6f : s * 0.6f), cy);
            p.lineTo (cx + (left ? s * 0.6f : -s * 0.6f), cy + s);
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };
        chevron (20.0f, true);
        chevron ((float) getWidth() - 20.0f, false);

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
            g.setColour (juce::Colour (0xff0f1014));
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
        g.setColour (juce::Colour (0xff0c0d11));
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
        g.setColour (juce::Colour (down ? 0xff08080b : (over ? 0xff1b1d25 : 0xff101116)));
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
        juce::ColourGradient bez (juce::Colour (0xff3d4255), c.x, c.y - rad, juce::Colour (0xff07080a), c.x, c.y + rad, false);
        g.setGradientFill (bez);
        g.fillEllipse (r);
        auto inner = r.reduced (3.0f);
        if (on)
        {
            juce::ColourGradient glow (col::cyan.withAlpha (0.55f), c.x, c.y, juce::Colour (0xff1a1c23), c.x, c.y + inner.getHeight() * 0.6f, true);
            g.setGradientFill (glow);
        }
        else g.setColour (juce::Colour (over ? 0xff1e202a : 0xff13141a));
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
          cinta (p, "cinta", "CINTA", col::amber, juce::String::fromUTF8 ("Cuánta cinta: de un toque suave hasta muy saturada, con más graves y un agudo más dulce. El volumen se mantiene igual. 0: apagado."), true),
          wow (p, "wow", "WOW", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Cuánto se desafina como una cinta vieja (wow y flutter). Funciona aunque CINTA esté en 0. 0: nada, 100 %: muy desafinado.")),
          wowRate (p, "wowRate", "VELOCIDAD", juce::Colours::transparentBlack, juce::String::fromUTF8 ("Qué tan rápido se mueve el WOW: izquierda lento (ondulado), derecha rápido (temblor). Se puede automatizar en Live.")),
          room (p),
          cuarto (p, "cuarto", "CUARTO", col::cyan, juce::String::fromUTF8 ("Cuánto cuarto se oye (seco / mojado). 0: apagado.")),
          distancia (p, "distancia", "DISTANCIA", col::cyan, juce::String::fromUTF8 ("El micrófono cerca (izquierda) o lejos (derecha) del amplificador.")),
          cola (p, "cola", "COLA", col::cyan, juce::String::fromUTF8 ("Qué tan larga es la cola del cuarto.")),
          chain (p),
          lowCut (p, "lowCut", "LOW CUT", col::cyan, juce::String::fromUTF8 ("Quita los graves de abajo (después de la cinta, antes del cuarto). De fábrica 90 Hz. Todo a la izquierda: apagado.")),
          highCut (p, "highCut", "HIGH CUT", col::cyan, juce::String::fromUTF8 ("Quita los agudos de arriba (después de la cinta, antes del cuarto). De fábrica 10 kHz. Todo a la derecha: apagado."))
    {
        lowCut.side = highCut.side = true;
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
        vuL.peakLight = vuR.peakLight = true;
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
                                                                             &tape, &cinta, &wow, &wowRate, &room, &cuarto, &distancia, &cola, &chain, &lowCut, &highCut })
            addAndMakeVisible (c);

        entrada.setSliderStyle (juce::Slider::LinearHorizontal);
        entrada.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        entrada.setTooltip (juce::String::fromUTF8 ("ENTRADA: cuánta señal le entra al plugin. Más entrada = el compresor y la cinta trabajan más. Doble clic: 0 dB."));
        entrada.setDoubleClickReturnValue (true, 0.0);
        entrada.onDragStart = [this] { proc.beginEdit(); };
        entradaAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "entrada", entrada);
        entrada.onValueChange = [this] { repaint (900, 352, 300, 48); };
        addAndMakeVisible (entrada);
        help.setContent (guitarPolishHelp(), col::amber);
        addAndMakeVisible (help);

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
        if (logo.isValid())
        {
            // Help hotspot over "GUITAR POLISH" (engraved in paint, right after the LACH logo).
            const float x = 28.0f + 30.0f * logo.getWidth() / (float) logo.getHeight();
            const float w = lach::textWidth (font (15.0f).withExtraKerningFactor (0.12f), "GUITAR POLISH");
            help.setBounds (juce::Rectangle<float> (x - 4.0f, 15.0f, w + 24.0f, 34.0f).toNearestInt());
            help.setBadgeSize (14.0f);
        }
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
            cinta.setBounds (r.getX() + 16, 252, 104, 90);
            wow.setBounds (r.getRight() - 156, 268, 66, 65);
            wowRate.setBounds (r.getRight() - 92, 268, 86, 65);
        }
        row (3, { &cuarto, &distancia, &cola }, 262, 58);

        chain.setBounds (330, 356, 412, 34);
        lowCut.setBounds (30, 355, 120, 38);
        highCut.setBounds (160, 355, 126, 38);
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
        engraved (g, "ENTRADA", { 860.0f, 360.0f, 92.0f, 28.0f }, 10.0f, juce::Justification::centredRight, col::textDim);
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
