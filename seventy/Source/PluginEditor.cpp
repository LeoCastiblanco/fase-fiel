#include "PluginEditor.h"
#include "HelpText.h"
#include "BinaryData.h"

using namespace seventy;
using lach::u8;

namespace
{
juce::String percent (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }

void styleButton (juce::Button& b, const char* style, float fontSize = 0.0f)
{
    b.getProperties().set ("style", style);
    if (fontSize > 0.0f) b.getProperties().set ("fontSize", fontSize);
}

juce::RangedAudioParameter& param (SeventyProcessor& p, const juce::String& id) { return *p.apvts.getParameter (id); }

void setParam (SeventyProcessor& p, const juce::String& id, float value)
{
    if (auto* pr = p.apvts.getParameter (id))
    {
        p.undoManager.beginNewTransaction();
        pr->beginChangeGesture();
        pr->setValueNotifyingHost (pr->convertTo0to1 (value));
        pr->endChangeGesture();
    }
}

float paramValue (SeventyProcessor& p, const juce::String& id) { return p.apvts.getRawParameterValue (id)->load(); }
} // namespace

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& st, const juce::String& id, const juce::String& t) : s (st), title (t)
{
    slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setMouseDragSensitivity (180);
    slider.setVelocityBasedMode (false);
    slider.onValueChange = [this] { if (showValue) repaint(); };
    addAndMakeVisible (slider);
    attach (id);
}

void Knob::attach (const juce::String& id)
{
    att.reset();
    if (auto* p = s.getParameter (id))
    {
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }
    repaint();
}

void Knob::resized()
{
    const int k = (int) knobSize;
    slider.setBounds ((getWidth() - k) / 2, 0, k, k);
}

void Knob::paint (juce::Graphics& g)
{
    g.setColour (darkPanel ? look::cream : look::ink);
    g.setFont (look::spaced (look::heavy (juce::jmax (8.0f, knobSize * 0.19f)), 0.06f));
    const auto t = showValue ? title + " " + slider.getTextFromValue (slider.getValue()) : title;
    g.drawFittedText (t, 0, (int) knobSize + 2, getWidth(), 13, juce::Justification::centred, 1, 0.7f);
}

//==============================================================================
VuMeter::VuMeter (juce::String l, juce::String s, bool isGr) : label (std::move (l)), sub (std::move (s)), gr (isGr) {}

void VuMeter::setDb (float db)
{
    // VU scale: -20 .. +3 VU, 0 VU = -16 dBFS RMS. GR: 0 .. 20 dB of reduction, shown from the left.
    float v;
    if (gr) v = juce::jlimit (0.0f, 1.0f, db / 20.0f);
    else
    {
        const float vu = db + 16.0f;
        v = juce::jlimit (0.0f, 1.0f, (vu + 20.0f) / 23.0f);
        v = std::pow (v, 1.8f);   // VU scales are squeezed at the bottom
    }
    target = v;
    needle += (target - needle) * 0.35f;
    repaint();
}

void VuMeter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    // bezel
    juce::ColourGradient bz (juce::Colour (0xff4a3626), 0, b.getY(), juce::Colour (0xff120c08), 0, b.getBottom(), false);
    g.setGradientFill (bz);
    g.fillRoundedRectangle (b, 7.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (b.reduced (0.5f), 7.0f, 1.0f);
    for (auto pt : { b.getTopLeft() + juce::Point<float> (6, 6), b.getTopRight() + juce::Point<float> (-6, 6),
                     b.getBottomLeft() + juce::Point<float> (6, -6), b.getBottomRight() + juce::Point<float> (-6, -6) })
        look::drawScrew (g, pt.x, pt.y, 2.8f);
    auto face = b.reduced (11.0f, 11.0f);
    g.setColour (juce::Colour (0xff0a0604));
    g.fillRoundedRectangle (face.expanded (1.5f), 4.0f);
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip; clip.addRoundedRectangle (face, 3.0f);
        g.reduceClipRegion (clip);
        juce::ColourGradient fg (juce::Colour (0xfffff1c4), face.getCentreX(), face.getBottom(), juce::Colour (0xffa98440),
                                 face.getX(), face.getY(), true);
        fg.addColour (0.5, juce::Colour (0xfff1d998));
        fg.addColour (0.85, juce::Colour (0xffcfa95c));
        g.setGradientFill (fg);
        g.fillRect (face);

        const float W = face.getWidth(), H = face.getHeight();
        const float cx = face.getCentreX(), cy = face.getY() + H + 0.22f * H;
        const float R = H * 0.97f;
        auto pt = [&] (float deg, float r) { const float a = juce::degreesToRadians (deg); return juce::Point<float> (cx + r * std::sin (a), cy - r * std::cos (a)); };
        const float a0 = -46.0f, a1 = 42.0f, redAt = 14.0f;
        // arcs
        juce::Path arc, red;
        arc.addCentredArc (cx, cy, R, R, 0.0f, juce::degreesToRadians (a0), juce::degreesToRadians (redAt), true);
        red.addCentredArc (cx, cy, R, R, 0.0f, juce::degreesToRadians (redAt), juce::degreesToRadians (a1), true);
        const juce::Colour inkC (0xff2a1d12), redC (0xffa3231a);
        if (gr)
        {
            g.setColour (inkC); g.strokePath (arc, juce::PathStrokeType (0.9f));
            g.strokePath (red, juce::PathStrokeType (0.9f));
        }
        else
        {
            g.setColour (inkC); g.strokePath (arc, juce::PathStrokeType (0.9f));
            g.setColour (redC); g.strokePath (red, juce::PathStrokeType (3.5f));
        }
        // ticks and numbers
        struct M { float val; const char* txt; };
        const M vuMarks[] = { { -20, "20" }, { -10, "10" }, { -7, "7" }, { -5, "5" }, { -3, "3" }, { -2, "" }, { -1, "" }, { 0, "0" }, { 1, "+1" }, { 2, "+2" }, { 3, "+3" } };
        const M grMarks[] = { { 0, "0" }, { 2, "2" }, { 4, "4" }, { 6, "6" }, { 8, "8" }, { 10, "10" }, { 14, "14" }, { 20, "20" } };
        auto angleOf = [&] (float val)
        {
            if (gr) return a0 + (a1 - a0) * (val / 20.0f);
            float v = juce::jlimit (0.0f, 1.0f, (val + 20.0f) / 23.0f);
            return a0 + (a1 - a0) * std::pow (v, 1.8f);
        };
        g.setFont (look::serif (juce::jmax (7.0f, H * 0.1f)));
        auto drawMark = [&] (float val, const char* txt)
        {
            const float a = angleOf (val);
            const bool r = ! gr && val > 0.0f;
            g.setColour (r ? redC : inkC);
            g.drawLine ({ pt (a, R - 5.0f), pt (a, R + 3.0f) }, 1.1f);
            if (*txt)
            {
                const auto p = pt (a, R + H * 0.13f);
                g.drawText (txt, juce::Rectangle<float> (p.x - 10.0f, p.y - 5.0f, 20.0f, 10.0f), juce::Justification::centred, false);
            }
        };
        if (gr) for (auto& m : grMarks) drawMark (m.val, m.txt);
        else    for (auto& m : vuMarks) drawMark (m.val, m.txt);
        g.setColour (inkC);
        for (float a = a0; a < (gr ? a1 : redAt); a += 3.0f) g.drawLine ({ pt (a, R - 2.0f), pt (a, R + 1.0f) }, 0.5f);
        // labels
        g.setFont (look::serif (H * 0.2f, true));
        g.drawText (label, juce::Rectangle<float> (face.getX(), face.getY() + H * 0.45f, W, H * 0.22f), juce::Justification::centred, false);
        g.setColour (juce::Colour (0xff6b4a2a));
        g.setFont (look::spaced (look::heavy (juce::jmax (5.5f, H * 0.075f)), 0.18f));
        g.drawText (sub, juce::Rectangle<float> (face.getX(), face.getY() + H * 0.67f, W, H * 0.1f), juce::Justification::centred, false);
        // needle
        const float na = a0 + (a1 - a0) * needle;
        const auto tip = pt (na, R + 4.0f), base = juce::Point<float> (cx, face.getBottom() + 10.0f);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawLine ({ base.translated (1.5f, 1.5f), tip.translated (1.5f, 1.5f) }, 1.1f);
        g.setColour (juce::Colour (0xff141010));
        g.drawLine ({ base, tip }, 1.1f);
        // pivot cover
        juce::Path cover;
        cover.startNewSubPath (face.getX(), face.getBottom() - H * 0.09f);
        cover.quadraticTo (cx, face.getBottom() - H * 0.2f, face.getRight(), face.getBottom() - H * 0.09f);
        cover.lineTo (face.getRight(), face.getBottom()); cover.lineTo (face.getX(), face.getBottom()); cover.closeSubPath();
        g.setColour (juce::Colour (0xff1a120c));
        g.fillPath (cover);
        // glass
        juce::ColourGradient gl (juce::Colours::white.withAlpha (0.38f), face.getX(), face.getY(), juce::Colours::white.withAlpha (0.0f),
                                 face.getX() + W * 0.45f, face.getY() + H * 0.6f, false);
        g.setGradientFill (gl);
        g.fillRect (face);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.drawRect (face, 3.0f);
    }
}

//==============================================================================
bool RoomView::refresh()
{
    const float v = paramValue (proc, prefix + "room_size");
    if (std::abs (v - shown) < 0.002f) return false;
    shown = v; repaint(); return true;
}

void RoomView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (b.translated (0, 2), 6.0f);
    g.setColour (juce::Colour (0xff140d08));
    g.fillRoundedRectangle (b, 6.0f);
    const float W = b.getWidth(), H = b.getHeight(), s = juce::jlimit (0.0f, 1.0f, shown);
    const float bw = W * (0.62f - 0.4f * s), bh = H * (0.62f - 0.4f * s);
    const float x0 = b.getX() + (W - bw) / 2, y0 = b.getY() + (H - bh) / 2;
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (b.toNearestInt());
    for (int i = 1; i < 4; ++i)
    {
        const float t = (float) i / 4.0f;
        g.setColour (look::gold.withAlpha (0.16f));
        g.drawRect (juce::Rectangle<float> (b.getX() + (x0 - b.getX()) * t, b.getY() + (y0 - b.getY()) * t,
                                            W + (bw - W) * t, H + (bh - H) * t), 0.8f);
    }
    g.setColour (look::gold);
    g.drawRect (juce::Rectangle<float> (x0, y0, bw, bh), 1.1f);
    g.drawLine (b.getX(), b.getY(), x0, y0, 1.1f);
    g.drawLine (b.getRight(), b.getY(), x0 + bw, y0, 1.1f);
    g.drawLine (b.getX(), b.getBottom(), x0, y0 + bh, 1.1f);
    g.drawLine (b.getRight(), b.getBottom(), x0 + bw, y0 + bh, 1.1f);
    const float cx = b.getCentreX(), cy = y0 + bh * 0.78f;
    const float rr[] = { 6, 13, 21, 30 }, op[] = { 0.9f, 0.5f, 0.28f, 0.14f };
    for (int i = 0; i < 4; ++i)
    {
        const float r = rr[i] * (0.8f + 0.6f * s);
        g.setColour (look::orange.withAlpha (op[i]));
        g.drawEllipse (cx - r, cy - r, r * 2, r * 2, 1.0f);
    }
    g.setColour (look::orange);
    g.fillEllipse (cx - 2.5f, cy - 2.5f, 5, 5);
    g.setColour (juce::Colours::black);
    g.drawRoundedRectangle (b.reduced (0.5f), 6.0f, 1.0f);
}

//==============================================================================
SeqGrid::SeqGrid (SeventyProcessor& p) : proc (p) {}

juce::Rectangle<float> SeqGrid::cellRect (int row, int col) const
{
    const float cw = ((float) stepsW + 4.0f) / 16.0f;
    return { (float) stepsX + col * cw, (float) (row * rowH + 4), cw - 4.0f, (float) rowH - 8.0f };
}

int SeqGrid::colAt (int x) const
{
    const float cw = ((float) stepsW + 4.0f) / 16.0f;
    if (x < stepsX || x >= stepsX + stepsW) return -1;
    return juce::jlimit (0, 15, (int) ((x - stepsX) / cw));
}

bool SeqGrid::refresh()
{
    // repaint only when something visible changed
    juce::uint32 h = (juce::uint32) (proc.getEditPattern() * 131 + proc.getEditSlot() * 17 + page * 7 + selectedTrack * 3 + (selectedStep + 1) * 1031);
    const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
    const bool showPlay = proc.isRunning() && proc.getPlayingPattern() == pt && (proc.getPlayingSlot() == sl);
    for (int t = 0; t < numTracks; ++t)
    {
        h = h * 31u + (juce::uint32) proc.bank.length (pt, sl, t);
        for (int i = 0; i < 16; ++i) h = h * 16777619u ^ proc.bank.raw (Bank::index (pt, sl, t, page * 16 + i));
        h = h * 31u + (juce::uint32) (showPlay ? proc.getTrackStep (t) + 2 : 0);
        h = h * 31u + (paramValue (proc, SeventyProcessor::pid (t, "mute")) > 0.5f ? 1u : 0u) + (paramValue (proc, SeventyProcessor::pid (t, "solo")) > 0.5f ? 2u : 0u);
        h = h * 31u + (juce::uint32) (proc.getTrackFlash (t) * 8.0f);
    }
    if (h == shownHash) return false;
    shownHash = h;
    repaint();
    return true;
}

void SeqGrid::paint (juce::Graphics& g)
{
    const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
    const bool showPlay = proc.isRunning() && proc.getPlayingPattern() == pt && proc.getPlayingSlot() == sl;
    for (int t = 0; t < numTracks; ++t)
    {
        const float y = (float) (t * rowH);
        if (t == selectedTrack)
        {
            g.setColour (juce::Colour (0xffe3d2ae));
            g.fillRoundedRectangle (0.0f, y + 1.0f, (float) getWidth(), (float) rowH - 2.0f, 6.0f);
        }
        const auto col = look::trackColour (t);
        const float flash = proc.getTrackFlash (t);
        g.setColour (col.brighter (flash * 0.6f));
        g.fillEllipse ((float) nameX + 2.0f, y + rowH * 0.5f - 5.0f, 10.0f, 10.0f);
        if (flash > 0.05f) { g.setColour (col.withAlpha (flash * 0.5f)); g.fillEllipse ((float) nameX - 1.0f, y + rowH * 0.5f - 8.0f, 16.0f, 16.0f); }
        g.setColour (look::ink);
        g.setFont (look::heavy (12.0f));
        g.drawText (SeventyProcessor::trackName (t), nameX + 18, (int) y, 140, rowH, juce::Justification::centredLeft, false);
        // M / S
        const bool m = paramValue (proc, SeventyProcessor::pid (t, "mute")) > 0.5f;
        const bool s = paramValue (proc, SeventyProcessor::pid (t, "solo")) > 0.5f;
        auto mr = juce::Rectangle<float> ((float) msX, y + 7.0f, 20.0f, 20.0f), sr = mr.translated (23.0f, 0.0f);
        look::drawPad (g, mr, m ? look::rust : look::creamDk, m, 0.0f, 4.0f);
        look::drawPad (g, sr, s ? look::gold : look::creamDk, s, 0.0f, 4.0f);
        g.setFont (look::heavy (10.0f));
        g.setColour (m ? juce::Colours::white : juce::Colour (0xff7a5a38)); g.drawText ("M", mr, juce::Justification::centred, false);
        g.setColour (s ? look::brown : juce::Colour (0xff7a5a38)); g.drawText ("S", sr, juce::Justification::centred, false);

        const int len = proc.bank.length (pt, sl, t);
        const int playStep = showPlay ? proc.getTrackStep (t) : -1;
        for (int i = 0; i < 16; ++i)
        {
            const int si = page * 16 + i;
            auto r = cellRect (t, i);
            if (si >= len)
            {
                g.setColour (look::creamDk.withAlpha (0.35f));
                g.fillRoundedRectangle (r, 5.0f);
                continue;
            }
            const auto st = proc.bank.get (pt, sl, t, si);
            const bool beat = i % 4 == 0;
            if (st.on())
            {
                const float v = (float) st.vel / 127.0f;
                auto body = col.withMultipliedAlpha (0.55f + 0.45f * v);
                body = look::cream.interpolatedWith (col, 0.4f + 0.6f * v);
                look::drawPad (g, r, body, true, si == playStep ? 1.0f : 0.35f, 5.0f);
                // velocity bar on the left edge
                g.setColour (juce::Colours::black.withAlpha (0.3f));
                g.fillRect (r.getX() + 1.0f, r.getBottom() - r.getHeight() * v, 3.0f, r.getHeight() * v - 1.0f);
                g.setColour (juce::Colours::white);
                juce::String mark;
                if (st.ratchet > 1) mark = juce::String::repeatedString (u8 ("▮"), st.ratchet);
                if (st.cond != 0) mark = conditionName (st.cond) == "SOLO EN FILL" ? "FILL" : conditionName (st.cond) == "NO EN FILL" ? "!FILL" : conditionName (st.cond);
                if (st.prob < 100) mark = juce::String (st.prob) + "%";
                if (mark.isNotEmpty())
                {
                    g.setFont (look::heavy (9.5f));
                    g.drawText (mark, r.reduced (2.0f, 1.0f), juce::Justification::centred, false);
                }
                if (voicesForTrack (t) > 1)
                {
                    g.setFont (look::heavy (8.0f));
                    g.setColour (juce::Colours::white.withAlpha (0.9f));
                    g.drawText (voiceName (t, st.voice).substring (0, 1), r.reduced (4.0f, 2.0f), juce::Justification::bottomRight, false);
                }
                if (st.flam) { g.setColour (juce::Colours::white.withAlpha (0.85f)); g.fillEllipse (r.getRight() - 8.0f, r.getY() + 3.0f, 4.0f, 4.0f); }
                if (st.colour) { g.setColour (look::gold); g.drawRoundedRectangle (r.reduced (1.5f), 4.0f, 1.5f); }
            }
            else
            {
                look::drawPad (g, r, beat ? juce::Colour (0xffd4c094) : juce::Colour (0xffe2d3b2), false, 0.0f, 5.0f);
            }
            if (si == playStep)
            {
                g.setColour (look::orange.withAlpha (st.on() ? 0.9f : 0.55f));
                g.drawRoundedRectangle (r.expanded (1.0f), 6.0f, 2.0f);
            }
            if (t == selectedTrack && si == selectedStep)
            {
                g.setColour (look::brown);
                g.drawRoundedRectangle (r.expanded (2.0f), 6.0f, 1.6f);
            }
        }
        g.setColour (look::inkDim);
        g.setFont (look::heavy (11.0f));
        g.drawText (juce::String (len), lenX, (int) y, 40, rowH, juce::Justification::centred, false);
    }
}

void SeqGrid::mouseDown (const juce::MouseEvent& e)
{
    const int t = rowAt (e.y);
    const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
    dragTrack = -1;
    if (e.x < msX)
    {
        selectedTrack = t;
        proc.audition (t, 0, 0.85f);
        if (onSelectionChanged) onSelectionChanged();
        repaint();
        return;
    }
    if (e.x < msX + 22) { setParam (proc, SeventyProcessor::pid (t, "mute"), paramValue (proc, SeventyProcessor::pid (t, "mute")) > 0.5f ? 0.0f : 1.0f); return; }
    if (e.x < stepsX - 4) { setParam (proc, SeventyProcessor::pid (t, "solo"), paramValue (proc, SeventyProcessor::pid (t, "solo")) > 0.5f ? 0.0f : 1.0f); return; }
    if (e.x >= lenX) { lengthMenu (t); return; }
    const int c = colAt (e.x);
    if (c < 0) return;
    const int si = page * 16 + c;
    if (si >= proc.bank.length (pt, sl, t)) return;
    auto st = proc.bank.get (pt, sl, t, si);
    const bool changedTrack = selectedTrack != t;
    selectedTrack = t;
    if (e.mods.isPopupMenu())
    {
        if (! st.on()) { st = Step {}; st.vel = 100; proc.setStep (pt, sl, t, si, st); }
        selectedStep = si;
        if (onSelectionChanged) onSelectionChanged();
        stepMenu (t, si);
        return;
    }
    if (e.mods.isShiftDown()) { selectedStep = si; if (onSelectionChanged) onSelectionChanged(); repaint(); return; }
    dragTrack = t; dragStep = si; dragWasOn = st.on(); dragMoved = false;
    if (! st.on())
    {
        Step ns; ns.vel = 100;
        proc.setStep (pt, sl, t, si, ns);
        proc.audition (t, 0, 0.6f);
        selectedStep = si;
    }
    else selectedStep = si;
    dragStartVel = proc.bank.get (pt, sl, t, si).vel;
    juce::ignoreUnused (changedTrack);
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

void SeqGrid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragTrack < 0) return;
    const int dy = e.getDistanceFromDragStartY();
    if (! dragMoved && std::abs (dy) < 4) return;
    dragMoved = true;
    const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
    auto st = proc.bank.get (pt, sl, dragTrack, dragStep);
    if (! st.on()) return;
    st.vel = juce::jlimit (1, 127, dragStartVel - (int) std::round (dy * 1.3));
    proc.setStep (pt, sl, dragTrack, dragStep, st, false);
    repaint();
}

void SeqGrid::mouseUp (const juce::MouseEvent&)
{
    if (dragTrack >= 0 && dragWasOn && ! dragMoved)
    {
        proc.setStep (proc.getEditPattern(), proc.getEditSlot(), dragTrack, dragStep, Step {});
        selectedStep = -1;
        if (onSelectionChanged) onSelectionChanged();
    }
    dragTrack = -1;
    repaint();
}

void SeqGrid::filesDropped (const juce::StringArray& files, int, int y)
{
    if (files.isEmpty()) return;
    const int t = rowAt (y);
    if (proc.loadSample (t, juce::File (files[0])))
    {
        selectedTrack = t;
        if (onSelectionChanged) onSelectionChanged();
    }
}

void SeqGrid::lengthMenu (int t)
{
    juce::PopupMenu m;
    m.addSectionHeader (u8 ("LARGO DE ") + SeventyProcessor::trackName (t));
    const int cur = proc.bank.length (proc.getEditPattern(), proc.getEditSlot(), t);
    for (int l : { 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 20, 24, 32, 48, 64 })
        m.addItem (l, juce::String (l) + " pasos", true, l == cur);
    m.addSeparator();
    m.addItem (1000, u8 ("Todas las pistas igual que esta"));
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, t, cur] (int r)
    {
        const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
        if (r == 1000) { for (int k = 0; k < numTracks; ++k) proc.setLength (pt, sl, k, cur); }
        else if (r > 0) proc.setLength (pt, sl, t, r);
        page = juce::jmin (page, (proc.bank.masterLength (pt, sl) - 1) / 16);
        repaint();
    });
}

void SeqGrid::stepMenu (int t, int si)
{
    const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
    const auto st = proc.bank.get (pt, sl, t, si);
    juce::PopupMenu m, rat, cond, prob, nudge, vel, voice;
    for (int r = 1; r <= 4; ++r) rat.addItem (100 + r, r == 1 ? u8 ("Normal (1 golpe)") : "x" + juce::String (r) + " golpes", true, st.ratchet == r);
    for (int c = 0; c < numConditions; ++c) cond.addItem (200 + c, conditionName (c), true, st.cond == c);
    for (int p : { 100, 90, 75, 50, 33, 25, 10 }) prob.addItem (300 + p, juce::String (p) + " %", true, st.prob == p);
    for (int n : { -20, -15, -10, -6, -3, 0, 3, 6, 10, 15, 20 }) nudge.addItem (450 + n, (n > 0 ? "+" : "") + juce::String (n) + " ms", true, st.nudge == n);
    for (int v : { 127, 110, 100, 85, 70, 50, 35, 20 }) vel.addItem (600 + v, juce::String (v), true, st.vel == v);
    m.addSectionHeader (SeventyProcessor::trackName (t) + u8 (" · PASO ") + juce::String (si + 1));
    m.addSubMenu ("FUERZA (" + juce::String (st.vel) + ")", vel);
    m.addSubMenu ("REDOBLE", rat);
    m.addSubMenu (u8 ("CONDICIÓN"), cond);
    m.addSubMenu ("PROBABILIDAD", prob);
    m.addSubMenu ("MOVER", nudge);
    if (voicesForTrack (t) > 1)
    {
        for (int v = 0; v < voicesForTrack (t); ++v) voice.addItem (800 + v, voiceName (t, v), true, st.voice == v);
        m.addSubMenu (t == toms ? "TOM" : "GOLPE", voice);
    }
    m.addItem (900, "FLAM", true, st.flam);
    m.addItem (901, "COLOR en este paso", true, st.colour);
    m.addSeparator();
    m.addItem (999, "Borrar paso");
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, pt, sl, t, si] (int r)
    {
        if (r <= 0) return;
        auto s = proc.bank.get (pt, sl, t, si);
        if (r == 999) { proc.setStep (pt, sl, t, si, Step {}); selectedStep = -1; }
        else
        {
            if (r > 100 && r <= 104) s.ratchet = r - 100;
            else if (r >= 200 && r < 200 + numConditions) s.cond = r - 200;
            else if (r >= 300 && r <= 400) s.prob = r - 300;
            else if (r >= 430 && r <= 470) s.nudge = r - 450;
            else if (r >= 600 && r <= 727) s.vel = r - 600;
            else if (r >= 800 && r < 803) { s.voice = r - 800; proc.audition (t, s.voice, 0.8f); }
            else if (r == 900) s.flam = ! s.flam;
            else if (r == 901) s.colour = ! s.colour;
            proc.setStep (pt, sl, t, si, s);
        }
        if (onSelectionChanged) onSelectionChanged();
        repaint();
    });
}

//==============================================================================
namespace
{
const char* knobIds[] = { "tone", "attack", "decay", "towel", "damage", "vol", "pan", "swing" };
const char* knobNames[] = { "TONO", "ATAQUE", "DECAY", "TOALLA", "DAÑAR", "VOLUMEN", "PAN", "SWING" };
}

SoundPanel::SoundPanel (SeventyProcessor& p, SeqGrid& g) : proc (p), grid (g)
{
    for (auto* b : { &colour, &load, &spread })
    {
        styleButton (*b, "chip", 10.0f);
        addAndMakeVisible (b);
    }
    colour.setClickingTogglesState (false);
    colour.onClick = [this]
    {
        const auto id = SeventyProcessor::pid (grid.selectedTrack, "colour");
        setParam (proc, id, paramValue (proc, id) > 0.5f ? 0.0f : 1.0f);
        proc.audition (grid.selectedTrack, 0, 0.85f);
    };
    load.onClick = [this] { loadSample(); };
    spread.onClick = [this] { showRepartir(); };
    colour.setTooltip (u8 ("La otra versión del sonido (aro en el redoblante, mazo duro en el bombo...). También se puede activar paso por paso."));
    load.setTooltip (u8 ("Carga tu propio sample en esta pista (WAV, AIFF...). También puedes arrastrar el archivo sobre la pista."));
    spread.setTooltip (u8 ("Reparte automáticamente golpes en la pista, lo más parejo posible."));

    for (auto* b : { &srcSynth, &srcSample, &srcBoth, &reverse, &remove })
    {
        styleButton (*b, "chip", 9.5f);
        addChildComponent (b);
    }
    srcSynth.onClick  = [this] { setParam (proc, SeventyProcessor::pid (grid.selectedTrack, "smode"), 0.0f); };
    srcSample.onClick = [this] { setParam (proc, SeventyProcessor::pid (grid.selectedTrack, "smode"), 1.0f); };
    srcBoth.onClick   = [this] { setParam (proc, SeventyProcessor::pid (grid.selectedTrack, "smode"), 2.0f); };
    reverse.onClick   = [this] { const auto id = SeventyProcessor::pid (grid.selectedTrack, "srev"); setParam (proc, id, paramValue (proc, id) > 0.5f ? 0.0f : 1.0f); };
    remove.onClick    = [this] { proc.clearSample (grid.selectedTrack); trackChanged(); };

    for (int i = 0; i < (int) std::size (knobIds); ++i)
    {
        auto* k = knobs.add (new Knob (proc.apvts, SeventyProcessor::pid (1, knobIds[i]), u8 (knobNames[i])));
        k->darkPanel = true;
        k->showValue = juce::String (knobIds[i]) == "swing";
        k->slider.setPopupDisplayEnabled (true, true, nullptr);
        addAndMakeVisible (k);
    }
    stepLabel.setFont (look::heavy (10.0f));
    stepLabel.setColour (juce::Label::textColourId, look::orange);
    addAndMakeVisible (stepLabel);
    trackChanged();
}

bool SoundPanel::hasSample() const { return proc.getSampleName (grid.selectedTrack).isNotEmpty(); }

void SoundPanel::trackChanged()
{
    const int t = grid.selectedTrack;
    for (int i = 0; i < knobs.size(); ++i) knobs[i]->attach (SeventyProcessor::pid (t, knobIds[i]));
    shownTrack = t;
    shownSample = proc.getSampleName (t);
    overview = proc.getSampleOverview (t, 300);
    shownHasSample = shownSample.isNotEmpty();
    shownStepHash = 0xffffffff;
    resized();
    refresh();
    repaint();
}

juce::Rectangle<int> SoundPanel::waveRect() const { return { 14, 58, getWidth() - 28, 58 }; }

void SoundPanel::resized()
{
    const int w = getWidth();
    colour.setBounds (w - 238, 13, 52, 21);
    load.setBounds (w - 182, 13, 100, 21);
    spread.setBounds (w - 78, 13, 66, 21);
    const bool smp = hasSample();
    for (auto* b : { &srcSynth, &srcSample, &srcBoth, &reverse, &remove }) b->setVisible (smp);
    if (smp)
    {
        const int y = waveRect().getBottom() + 6;
        srcSynth.setBounds (14, y, 48, 20); srcSample.setBounds (62, y, 56, 20); srcBoth.setBounds (118, y, 58, 20);
        reverse.setBounds (186, y, 78, 20); remove.setBounds (270, y, 72, 20);
    }
    const int cols = smp ? 8 : 4;
    const float ks = smp ? 34.0f : 46.0f;
    const int top = smp ? 156 : 50, rowStep = smp ? 54 : 74;
    const int cw = (w - 20) / cols;
    for (int i = 0; i < knobs.size(); ++i)
    {
        knobs[i]->knobSize = ks;
        knobs[i]->setBounds (10 + (i % cols) * cw, top + (i / cols) * rowStep, cw, (int) ks + 16);
    }
    layoutStepBar();
}

void SoundPanel::layoutStepBar()
{
    const int y0 = hasSample() ? getHeight() - 52 : getHeight() - 66;
    stepLabel.setBounds (12, y0, stepChips.isEmpty() ? 300 : 70, 22);
    int x = 80, y = y0;
    for (auto* c : stepChips)
    {
        const int cw = (int) look::heavy (9.5f).getStringWidthFloat (c->getButtonText()) + 16;
        if (x + cw > getWidth() - 10) { x = 12; y += 25; }
        c->setBounds (x, y + 1, cw, 21);
        x += cw + 5;
    }
}

bool SoundPanel::refresh()
{
    bool changed = false;
    const int t = grid.selectedTrack;
    if (t != shownTrack || proc.getSampleName (t) != shownSample) { trackChanged(); changed = true; }
    const bool col = paramValue (proc, SeventyProcessor::pid (t, "colour")) > 0.5f;
    if (colour.getToggleState() != col) { colour.setToggleState (col, juce::dontSendNotification); changed = true; }
    load.setToggleState (hasSample(), juce::dontSendNotification);
    if (hasSample())
    {
        const int mode = (int) paramValue (proc, SeventyProcessor::pid (t, "smode"));
        srcSynth.setToggleState (mode == 0, juce::dontSendNotification);
        srcSample.setToggleState (mode == 1, juce::dontSendNotification);
        srcBoth.setToggleState (mode == 2, juce::dontSendNotification);
        reverse.setToggleState (paramValue (proc, SeventyProcessor::pid (t, "srev")) > 0.5f, juce::dontSendNotification);
        static float lastS = -1, lastE = -1;
        const float s = paramValue (proc, SeventyProcessor::pid (t, "sstart")), e = paramValue (proc, SeventyProcessor::pid (t, "send"));
        if (s != lastS || e != lastE) { lastS = s; lastE = e; repaint (waveRect().expanded (4)); }
    }

    // selected step chips
    const int pt = proc.getEditPattern(), sl = proc.getEditSlot(), si = grid.selectedStep;
    const auto st = si >= 0 ? proc.bank.get (pt, sl, t, si) : Step {};
    const juce::uint32 h = (si >= 0 && st.on()) ? (st.pack() ^ (juce::uint32) (si * 7919 + t * 104729 + pt * 13 + sl)) : (juce::uint32) (t + 1) * 3u;
    if (h != shownStepHash)
    {
        shownStepHash = h;
        stepChips.clear();
        if (si >= 0 && st.on())
        {
            stepLabel.setText ("PASO " + juce::String (si + 1), juce::dontSendNotification);
            auto add = [this] (const juce::String& text, std::function<void (juce::TextButton&)> click, bool on = false)
            {
                auto* b = stepChips.add (new juce::TextButton (text));
                styleButton (*b, "chip", 9.5f);
                b->setToggleState (on, juce::dontSendNotification);
                b->onClick = [b, click] { click (*b); };
                addAndMakeVisible (b);
            };
            auto menuFor = [this, pt, sl, t, si] (juce::PopupMenu m, std::function<void (Step&, int)> apply, juce::Component* c)
            {
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (c), [this, pt, sl, t, si, apply] (int r)
                {
                    if (r == 0) return;
                    auto s = proc.bank.get (pt, sl, t, si);
                    apply (s, r);
                    proc.setStep (pt, sl, t, si, s);
                });
            };
            add ("FUERZA " + juce::String (st.vel), [=] (juce::TextButton& b)
            {
                juce::PopupMenu m;
                for (int v : { 127, 110, 100, 85, 70, 50, 35, 20 }) m.addItem (v, juce::String (v), true, st.vel == v);
                menuFor (m, [] (Step& s, int r) { s.vel = r; }, &b);
            });
            add ("REDOBLE x" + juce::String (st.ratchet), [=] (juce::TextButton& b)
            {
                juce::PopupMenu m;
                for (int r = 1; r <= 4; ++r) m.addItem (r, r == 1 ? u8 ("Normal") : "x" + juce::String (r), true, st.ratchet == r);
                menuFor (m, [] (Step& s, int r) { s.ratchet = r; }, &b);
            }, st.ratchet > 1);
            add (u8 ("CONDICIÓN ") + conditionName (st.cond).toLowerCase(), [=] (juce::TextButton& b)
            {
                juce::PopupMenu m;
                for (int c = 0; c < numConditions; ++c) m.addItem (c + 1, conditionName (c), true, st.cond == c);
                menuFor (m, [] (Step& s, int r) { s.cond = r - 1; }, &b);
            }, st.cond != 0);
            add ("PROB " + juce::String (st.prob) + "%", [=] (juce::TextButton& b)
            {
                juce::PopupMenu m;
                for (int p : { 100, 90, 75, 50, 33, 25, 10 }) m.addItem (p, juce::String (p) + " %", true, st.prob == p);
                menuFor (m, [] (Step& s, int r) { s.prob = r; }, &b);
            }, st.prob < 100);
            add (st.flam ? "FLAM on" : "FLAM off", [=] (juce::TextButton&)
            {
                auto s = proc.bank.get (pt, sl, t, si); s.flam = ! s.flam; proc.setStep (pt, sl, t, si, s);
            }, st.flam);
            add ("COLOR PASO", [=] (juce::TextButton&)
            {
                auto s = proc.bank.get (pt, sl, t, si); s.colour = ! s.colour; proc.setStep (pt, sl, t, si, s);
            }, st.colour);
            add ("MOVER " + juce::String (st.nudge > 0 ? "+" : "") + juce::String (st.nudge) + " ms", [=] (juce::TextButton& b)
            {
                juce::PopupMenu m;
                for (int n : { -20, -15, -10, -6, -3, 0, 3, 6, 10, 15, 20 }) m.addItem (n + 100, (n > 0 ? "+" : "") + juce::String (n) + " ms", true, st.nudge == n);
                menuFor (m, [] (Step& s, int r) { s.nudge = r - 100; }, &b);
            }, st.nudge != 0);
            if (voicesForTrack (t) > 1)
                add (voiceName (t, st.voice), [=] (juce::TextButton& b)
                {
                    juce::PopupMenu m;
                    for (int v = 0; v < voicesForTrack (t); ++v) m.addItem (v + 1, voiceName (t, v), true, st.voice == v);
                    menuFor (m, [this, t] (Step& s, int r) { s.voice = r - 1; proc.audition (t, s.voice, 0.8f); }, &b);
                });
        }
        else stepLabel.setText (u8 ("Clic en un paso para editarlo"), juce::dontSendNotification);
        layoutStepBar();
        changed = true;
    }
    if (changed) repaint();
    return changed;
}

void SoundPanel::paint (juce::Graphics& g)
{
    look::drawPlate (g, getLocalBounds().toFloat(), true, 10.0f);
    g.setColour (look::orange);
    g.setFont (look::spaced (look::title (24.0f), 0.08f));
    g.drawText (SeventyProcessor::trackName (grid.selectedTrack), 14, 10, 200, 28, juce::Justification::centredLeft, false);
    if (hasSample())
    {
        auto box = juce::Rectangle<int> (8, 40, getWidth() - 16, 108);
        g.setColour (juce::Colour (0xff1a120c));
        g.fillRoundedRectangle (box.toFloat(), 8.0f);
        g.setColour (look::gold);
        g.setFont (look::heavy (10.0f));
        g.drawText (u8 ("▶ ") + shownSample, 14, 42, getWidth() - 110, 14, juce::Justification::centredLeft, true);
        g.setColour (look::inkDim);
        g.setFont (look::bold (9.0f));
        g.drawText (juce::String (proc.getSampleSeconds (grid.selectedTrack), 2).replace (".", ",") + " s", getWidth() - 90, 42, 76, 14, juce::Justification::centredRight, false);
        auto wr = waveRect().toFloat();
        g.setColour (juce::Colour (0xff120c08));
        g.fillRoundedRectangle (wr, 6.0f);
        g.setColour (look::brownMd);
        g.drawHorizontalLine ((int) wr.getCentreY(), wr.getX(), wr.getRight());
        juce::Path wave;
        const int n = (int) overview.size();
        for (int i = 0; i < n; ++i)
        {
            const float x = wr.getX() + wr.getWidth() * (float) i / (float) (n - 1);
            const float a = overview[(size_t) i] * wr.getHeight() * 0.46f;
            if (i == 0) wave.startNewSubPath (x, wr.getCentreY() - a); else wave.lineTo (x, wr.getCentreY() - a);
        }
        for (int i = n - 1; i >= 0; --i)
        {
            const float x = wr.getX() + wr.getWidth() * (float) i / (float) (n - 1);
            wave.lineTo (x, wr.getCentreY() + overview[(size_t) i] * wr.getHeight() * 0.46f);
        }
        wave.closeSubPath();
        g.setColour (look::orange.withAlpha (0.9f));
        g.fillPath (wave);
        const int t = grid.selectedTrack;
        const float s = paramValue (proc, SeventyProcessor::pid (t, "sstart")), e = paramValue (proc, SeventyProcessor::pid (t, "send"));
        const float xs = wr.getX() + wr.getWidth() * s, xe = wr.getX() + wr.getWidth() * e;
        g.setColour (juce::Colour (0xb3120c08));
        g.fillRect (juce::Rectangle<float> (wr.getX(), wr.getY(), xs - wr.getX(), wr.getHeight()));
        g.fillRect (juce::Rectangle<float> (xe, wr.getY(), wr.getRight() - xe, wr.getHeight()));
        g.setColour (look::gold);
        g.drawLine (xs, wr.getY(), xs, wr.getBottom(), 2.0f);
        g.drawLine (xe, wr.getY(), xe, wr.getBottom(), 2.0f);
        g.fillRect (xs - 1.0f, wr.getY(), 34.0f, 12.0f);
        g.fillRect (xe - 22.0f, wr.getBottom() - 12.0f, 23.0f, 12.0f);
        g.setColour (look::brown);
        g.setFont (look::heavy (8.0f));
        g.drawText ("INICIO", juce::Rectangle<float> (xs, wr.getY(), 32.0f, 12.0f), juce::Justification::centred, false);
        g.drawText ("FIN", juce::Rectangle<float> (xe - 22.0f, wr.getBottom() - 12.0f, 22.0f, 12.0f), juce::Justification::centred, false);
    }
}

void SoundPanel::mouseDown (const juce::MouseEvent& e)
{
    dragMarker = -1;
    if (! hasSample() || ! waveRect().expanded (6).contains (e.getPosition())) return;
    auto wr = waveRect().toFloat();
    const int t = grid.selectedTrack;
    const float s = paramValue (proc, SeventyProcessor::pid (t, "sstart")), en = paramValue (proc, SeventyProcessor::pid (t, "send"));
    const float xs = wr.getX() + wr.getWidth() * s, xe = wr.getX() + wr.getWidth() * en;
    dragMarker = std::abs (e.x - xs) < std::abs (e.x - xe) ? 0 : 1;
    proc.undoManager.beginNewTransaction();
    mouseDrag (e);
}

void SoundPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMarker < 0) return;
    auto wr = waveRect().toFloat();
    const float v = juce::jlimit (0.0f, 1.0f, (e.x - wr.getX()) / wr.getWidth());
    const int t = grid.selectedTrack;
    const auto id = SeventyProcessor::pid (t, dragMarker == 0 ? "sstart" : "send");
    const float other = paramValue (proc, SeventyProcessor::pid (t, dragMarker == 0 ? "send" : "sstart"));
    const float val = dragMarker == 0 ? juce::jmin (v, other - 0.01f) : juce::jmax (v, other + 0.01f);
    if (auto* pr = proc.apvts.getParameter (id)) pr->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, val));
    repaint();
}

void SoundPanel::loadSample()
{
    chooser = std::make_unique<juce::FileChooser> (u8 ("Elige un sample para ") + SeventyProcessor::trackName (grid.selectedTrack),
                                                   juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg");
    const int t = grid.selectedTrack;
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, t] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile() && proc.loadSample (t, f)) { trackChanged(); proc.audition (t); }
    });
}

namespace
{
/** REPARTIR: hits spread evenly. */
struct RepartirBox : public juce::Component
{
    RepartirBox (SeventyProcessor& p, int track) : proc (p), t (track)
    {
        const int len = p.bank.length (p.getEditPattern(), p.getEditSlot(), t);
        for (auto* s : { &hits, &rot })
        {
            s->setSliderStyle (juce::Slider::LinearHorizontal);
            s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 34, 20);
            s->setColour (juce::Slider::thumbColourId, look::orange);
            s->setColour (juce::Slider::trackColourId, look::gold);
            s->setColour (juce::Slider::backgroundColourId, look::brownMd);
            s->setColour (juce::Slider::textBoxTextColourId, look::cream);
            s->setColour (juce::Slider::textBoxOutlineColourId, look::brownLt);
            addAndMakeVisible (s);
            s->onValueChange = [this] { repaint(); };
        }
        hits.setRange (0, len, 1); hits.setValue (juce::jmin (5, len));
        rot.setRange (0, juce::jmax (1, len - 1), 1); rot.setValue (0);
        styleButton (apply, "chip", 11.0f);
        apply.setButtonText ("APLICAR");
        apply.onClick = [this]
        {
            const int pt = proc.getEditPattern(), sl = proc.getEditSlot();
            const int n = proc.bank.length (pt, sl, t);
            const auto on = spreadHits ((int) hits.getValue(), n, (int) rot.getValue());
            std::vector<std::pair<int, uint32_t>> ch;
            for (int i = 0; i < n; ++i)
            {
                Step s; if (on[(size_t) i]) s.vel = 100;
                ch.push_back ({ Bank::index (pt, sl, t, i), s.pack() });
            }
            proc.setSteps (ch);
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        };
        addAndMakeVisible (apply);
        setSize (300, 150);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (look::gold);
        g.setFont (look::title (20.0f));
        g.drawText ("REPARTIR  " + SeventyProcessor::trackName (t), 10, 4, 280, 24, juce::Justification::centredLeft, false);
        g.setColour (look::tan);
        g.setFont (look::heavy (10.0f));
        g.drawText ("GOLPES", 10, 34, 70, 20, juce::Justification::centredLeft, false);
        g.drawText ("ROTAR", 10, 64, 70, 20, juce::Justification::centredLeft, false);
        // preview
        const int n = juce::jmax (1, (int) hits.getMaximum());
        const auto on = spreadHits ((int) hits.getValue(), n, (int) rot.getValue());
        const float w = 280.0f / (float) n;
        for (int i = 0; i < n; ++i)
        {
            g.setColour (on[(size_t) i] ? look::trackColour (t) : look::brownMd);
            g.fillRoundedRectangle (10.0f + i * w, 94.0f, w - 2.0f, 12.0f, 2.0f);
        }
    }
    void resized() override
    {
        hits.setBounds (76, 34, 214, 20);
        rot.setBounds (76, 64, 214, 20);
        apply.setBounds (190, 116, 100, 26);
    }
    SeventyProcessor& proc;
    int t;
    juce::Slider hits, rot;
    juce::TextButton apply;
};
}

void SoundPanel::showRepartir()
{
    auto box = std::make_unique<RepartirBox> (proc, grid.selectedTrack);
    juce::CallOutBox::launchAsynchronously (std::move (box), spread.getScreenBounds(), nullptr);
}

//==============================================================================
OutputMeter::OutputMeter (SeventyProcessor& p) : proc (p)
{
    setTooltip (u8 ("Salida del plugin. Verde: bien. Amarillo: cerca del tope. Rojo: se pasa de 0 dB. "
                    "La luz CLIP queda encendida si se pasó; haz clic para apagarla."));
}

static float meterPos (float lin) { return lin <= 0.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (lin) + 60.0f) / 60.0f); }

bool OutputMeter::refresh()
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float v = std::round (meterPos (proc.getOutputLevel (c)) * 200.0f) / 200.0f;
        if (! juce::approximatelyEqual (v, shown[c])) { shown[c] = v; changed = true; }
    }
    if (proc.hasClipped() != shownClip) { shownClip = proc.hasClipped(); changed = true; }
    if (changed) repaint();
    return changed;
}

void OutputMeter::mouseDown (const juce::MouseEvent&) { proc.resetClip(); refresh(); }

void OutputMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto clip = r.removeFromRight (34.0f).reduced (2.0f, 6.0f);
    r.removeFromRight (6.0f);
    auto scale = r.removeFromBottom (10.0f);
    const float barH = (r.getHeight() - 4.0f) / 2.0f;
    auto xOf = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    const float yellowAt = xOf (-6.0f), redAt = xOf (0.0f);
    for (int c = 0; c < 2; ++c)
    {
        auto bar = juce::Rectangle<float> (r.getX(), r.getY() + c * (barH + 4.0f), r.getWidth(), barH);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.fillRoundedRectangle (bar, 2.0f);
        auto lit = bar.withRight (r.getX() + r.getWidth() * juce::jmax (0.0f, shown[c]));
        auto seg = [&] (float from, float to, juce::Colour col)
        {
            auto part = lit.withLeft (juce::jmax (lit.getX(), from)).withRight (juce::jmin (lit.getRight(), to));
            if (part.getWidth() > 0.0f) { g.setColour (col); g.fillRect (part); }
        };
        seg (bar.getX(), yellowAt, juce::Colour (0xff3fae4a));
        seg (yellowAt, redAt, juce::Colour (0xffe9c53a));
        seg (redAt, bar.getRight(), look::rec);
    }
    g.setFont (look::bold (7.5f));
    for (int db : { -48, -24, -12, 0 })
    {
        const float x = xOf ((float) db);
        g.setColour (look::tan.withAlpha (0.8f));
        g.drawText (juce::String (db), juce::Rectangle<float> (x - 14.0f, scale.getY(), 28.0f, 10.0f), juce::Justification::centred, false);
    }
    g.setColour (shownClip ? look::rec : juce::Colour (0xff3a1612));
    g.fillRoundedRectangle (clip, 3.0f);
    g.setFont (look::heavy (8.0f));
    g.setColour (shownClip ? juce::Colours::white : juce::Colour (0xff7a3a3a));
    g.drawText ("CLIP", clip, juce::Justification::centred, false);
}

//==============================================================================
void ArrowButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    getProperties().set ("style", "box");
    getLookAndFeel().drawButtonBackground (g, *this, {}, over, down);
    const bool r = ! redo;
    auto b = getLocalBounds().toFloat().reduced (8.0f);
    const float cx = b.getCentreX(), cy = b.getCentreY() + 1.5f, rad = b.getWidth() * 0.42f;
    juce::Path arc;
    arc.addCentredArc (cx, cy, rad, rad, 0.0f, r ? -2.2f : 2.2f, r ? 0.9f : -0.9f, true);
    const auto col = isEnabled() ? (over ? look::gold : look::cream) : look::tan.withAlpha (0.35f);
    g.setColour (col);
    g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const auto tip = arc.getPointAlongPath (0.0f);
    const float dir = r ? 1.0f : -1.0f;
    juce::Path head;
    head.addTriangle (tip.x - dir * 4.5f, tip.y - 1.0f, tip.x + dir * 2.5f, tip.y - 4.5f, tip.x + dir * 1.5f, tip.y + 3.5f);
    g.fillPath (head);
}

//==============================================================================
ValueBox::ValueBox (juce::RangedAudioParameter& p, juce::String cap, std::function<juce::String (float)> f)
    : param (p), att (p, [this] (float v) { value = v; repaint(); }), caption (std::move (cap)), format (std::move (f))
{
    att.sendInitialUpdate();
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

bool ValueBox::refresh()
{
    const auto t = overrideText ? overrideText() : format (value);
    if (t == shownText) return false;
    shownText = t; repaint(); return true;
}

void ValueBox::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    juce::ColourGradient cg (juce::Colour (0xff3e2b1d), 0, 0, juce::Colour (0xff2a1c12), 0, r.getBottom(), false);
    g.setGradientFill (cg);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (look::tan);
    g.setFont (look::spaced (look::heavy (8.5f), 0.08f));
    g.drawText (caption, 12, 5, getWidth() - 16, 10, juce::Justification::left);
    g.setColour (look::cream);
    g.setFont (look::heavy (13.0f));
    g.drawText (overrideText ? overrideText() : format (value), 12, 16, getWidth() - 16, 20, juce::Justification::left, true);
}

void ValueBox::mouseDown (const juce::MouseEvent&) { if (overrideText && overrideText().contains ("DAW")) return; startValue = value; att.beginGesture(); }
void ValueBox::mouseDrag (const juce::MouseEvent& e)
{
    if (overrideText && overrideText().contains ("DAW")) return;
    const auto range = param.getNormalisableRange();
    const float span = range.end - range.start;
    att.setValueAsPartOfGesture (juce::jlimit (range.start, range.end, startValue - (float) e.getDistanceFromDragStartY() * span / 200.0f));
}
void ValueBox::mouseUp (const juce::MouseEvent&) { att.endGesture(); }
void ValueBox::mouseDoubleClick (const juce::MouseEvent&) { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }

//==============================================================================
MidiDrag::MidiDrag (SeventyProcessor& p) : proc (p)
{
    setTooltip (u8 ("Arrastra el patrón a una pista MIDI de Ableton: queda como clip MIDI con las notas de batería (General MIDI)."));
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void MidiDrag::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    look::drawPad (g, r.reduced (1.0f), look::creamDk, false, 0.0f, 5.0f);
    g.setColour (look::ink);
    g.setFont (look::heavy (10.0f));
    g.drawFittedText (u8 ("ARRASTRA MIDI ⇣"), getLocalBounds().reduced (4, 2), juce::Justification::centred, 1);
}

void MidiDrag::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true;
    const auto f = proc.writePatternMidi();
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this,
                                                                [safe = juce::Component::SafePointer<MidiDrag> (this)] { if (safe) safe->dragging = false; });
}

void MidiDrag::mouseUp (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() < 6) proc.writePatternMidi().revealToUser();
    dragging = false;
}

//==============================================================================
namespace
{
struct FxDef { const char* id; const char* name; };
const FxDef fxDefs[] = {
    { "tape_drive", "SATURACIÓN" }, { "tape_bright", "BRILLO" }, { "tape_wow", "WOW" }, { "tape_noise", "RUIDO" },
    { "comp_amount", "CANTIDAD" }, { "comp_pump", "BOMBEO" }, { "comp_mix", "MEZCLA" },
    { "dly_time", "TIEMPO" }, { "dly_rep", "REPETIC." }, { "dly_wear", "DESGASTE" }, { "dly_mix", "MEZCLA" },
    { "room_size", "TAMAÑO" }, { "room_mix", "MEZCLA" }, { "room_lc", "LOW CUT" }, { "room_hc", "HIGH CUT" },
};
// FX modules on screen
const juce::Rectangle<int> modCinta (461, 440, 184, 284), modComp (658, 440, 184, 284), modDelay (855, 440, 184, 284), modRoom (1051, 440, 168, 284);
}

MainPanel::MainPanel (SeventyProcessor& p)
    : proc (p),
      tempo (param (p, "tempo"), "TEMPO", [] (float v) { return juce::String (v, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + " BPM"; }),
      swing (param (p, "swing"), "SWING", [] (float v) { return juce::String (juce::roundToInt (v)) + " %"; }),
      meter (p), midiDrag (p), grid (p), sound (p, grid), roomView (p)
{
    logo = juce::ImageCache::getFromMemory (BinaryData::lach_logo_png, BinaryData::lach_logo_pngSize);
    woodL = look::woodImage (40, H, 3);
    woodR = look::woodImage (40, H, 8);
    grain = look::grainImage (256);

    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    undoButton.setTooltip (u8 ("Deshacer el último cambio."));
    redoButton.setTooltip (u8 ("Rehacer."));
    undoButton.onClick = [this] { proc.undoManager.undo(); };
    redoButton.onClick = [this] { proc.undoManager.redo(); };

    kitBox.addItemList (kitNames(), 1);
    kitBox.getProperties().set ("caption", "KIT");
    kitBox.setTooltip (u8 ("El juego de tambores: Funk 70s, Seco 70s, Garaje 60s o Disco 70s."));
    kitAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "kit", kitBox);
    addAndMakeVisible (kitBox);

    styleButton (play, "play");
    play.setButtonText (u8 ("▶"));
    play.getProperties().set ("fontSize", 15.0f);
    play.setTooltip (u8 ("Toca el patrón sin darle play al DAW. Cuando el DAW está en play, LACH Seventy lo sigue solo."));
    play.onClick = [this] { proc.setInternalPlaying (! proc.isInternalPlaying()); };
    addAndMakeVisible (play);

    tempo.overrideText = [this]() -> juce::String
    {
        if (proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone)
            return juce::String (proc.getBpm(), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") + u8 (" BPM · sigue al DAW");
        return {};
    };
    if (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone) tempo.overrideText = nullptr;
    tempo.setTooltip (u8 ("El tempo. En un DAW lo toma del DAW. Solo (sin DAW): arrastra arriba / abajo para cambiarlo."));
    swing.setTooltip (u8 ("Swing: atrasa las semicorcheas pares. 50 % = recto, 66 % = tresillo. Arrastra arriba / abajo; doble clic = 54 %."));
    addAndMakeVisible (tempo);
    addAndMakeVisible (swing);

    for (int pc : { 50, 75, 90, 100, 125, 150 }) sizeBox.addItem (juce::String (pc) + " %", pc);
    sizeBox.getProperties().set ("caption", juce::String::fromUTF8 ("TAMAÑO"));
    sizeBox.setTooltip (u8 ("Tamaño de la ventana. También puedes arrastrar la esquina de abajo a la derecha."));
    sizeBox.onChange = [this] { if (onSizeChosen && sizeBox.getSelectedId() > 0) onSizeChosen (sizeBox.getSelectedId()); };
    addAndMakeVisible (sizeBox);
    addAndMakeVisible (meter);
    help.setContent (seventyHelp(), look::gold);
    addAndMakeVisible (help);

    for (int i = 0; i < numPatterns; ++i)
    {
        auto* b = patterns.add (new juce::TextButton (juce::String::charToString ((juce::juce_wchar) ('A' + i))));
        styleButton (*b, "pad", 13.0f);
        b->setTooltip (u8 ("Patrón ") + b->getButtonText() + u8 (". Clic: tocar / editar (si está sonando, cambia al terminar el patrón). "
                       "Shift + clic: encadenar después. Clic derecho: copiar, pegar, borrar."));
        b->onClick = [this, i]
        {
            if (juce::ModifierKeys::currentModifiers.isPopupMenu()) return;
            if (juce::ModifierKeys::currentModifiers.isShiftDown()) proc.addToChain (i);
            else proc.setEditPattern (i);
        };
        b->addMouseListener (this, false);
        addAndMakeVisible (b);
    }
    for (int i = 0; i < numSlots; ++i)
    {
        auto* b = slots.add (new juce::TextButton (i == fillSlot ? "FILL" : "VAR " + juce::String (i + 1)));
        styleButton (*b, "var", 11.0f);
        b->setTooltip (i == fillSlot ? u8 ("FILL: con el patrón sonando, el próximo compás toca el fill. Parado: clic para editar el fill. Clic derecho: fill automático.")
                                     : u8 ("Variación ") + juce::String (i + 1) + u8 (" del patrón: otra versión del mismo groove."));
        b->onClick = [this, i]
        {
            if (juce::ModifierKeys::currentModifiers.isPopupMenu()) return;
            if (i == fillSlot && proc.isRunning() && ! juce::ModifierKeys::currentModifiers.isAltDown()) proc.requestFill();
            else proc.setEditSlot (i);
        };
        b->addMouseListener (this, false);
        addAndMakeVisible (b);
    }
    for (int i = 0; i < 4; ++i)
    {
        auto* b = pages.add (new juce::TextButton (juce::String (i + 1)));
        styleButton (*b, "var", 10.0f);
        b->setTooltip (u8 ("Página de pasos (1-16, 17-32...) para pistas de más de 16 pasos."));
        b->onClick = [this, i] { grid.page = i; grid.repaint(); };
        addAndMakeVisible (b);
    }
    addAndMakeVisible (midiDrag);
    addAndMakeVisible (grid);
    addAndMakeVisible (sound);
    grid.onSelectionChanged = [this] { sound.refresh(); };

    for (auto& d : fxDefs)
    {
        auto* k = fxKnobs.add (new Knob (proc.apvts, d.id, u8 (d.name)));
        k->knobSize = 44.0f;
        k->slider.setPopupDisplayEnabled (true, true, this);
        if (juce::String (d.id) == "dly_time")
            k->slider.textFromValueFunction = [] (double v) { return seventy::TapeDelay::divisionNames()[seventy::TapeDelay::divisionFromKnob ((float) v)]; };
        addAndMakeVisible (k);
    }
    styleButton (crush, "crush", 11.0f);
    crush.setClickingTogglesState (true);
    crush.setTooltip (u8 ("APLASTAR: el compresor se vuelve brutal (relación 20:1, ataque instantáneo): todos los golpes quedan al frente."));
    addAndMakeVisible (crush);
    for (auto* v : std::initializer_list<juce::Component*> { &vuTape, &vuComp, &vuDelay, &roomView }) addAndMakeVisible (v);

    // which chain the effect knobs show: the chosen sound, or MASTER (the whole kit)
    for (auto* b : { &fxTrack, &fxMasterButton })
    {
        styleButton (*b, "var", 11.0f);
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }
    fxTrack.setTooltip (u8 ("Efectos solo de este sonido (el que está elegido en el secuenciador)."));
    fxMasterButton.setTooltip (u8 ("Efectos de toda la batería junta, al final de todo."));
    fxTrack.onClick = [this] { setFxTarget (false); };
    fxMasterButton.onClick = [this] { setFxTarget (true); };
    setFxTarget (false);

    setSize (W, H);
    startTimerHz (30);
}

MainPanel::~MainPanel() { stopTimer(); }

void MainPanel::setFxTarget (bool master)
{
    fxMaster = master;
    fxShownTrack = grid.selectedTrack;
    const auto pre = SeventyProcessor::fxPrefix (fxStrip());
    int i = 0;
    for (auto& d : fxDefs) fxKnobs[i++]->attach (pre + d.id);
    crushAtt.reset();
    crushAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, pre + "comp_crush", crush);
    roomView.setPrefix (pre);
    fxTrack.setButtonText (SeventyProcessor::trackName (grid.selectedTrack));
    fxTrack.setToggleState (! master, juce::dontSendNotification);
    fxMasterButton.setToggleState (master, juce::dontSendNotification);
    repaint();
}

void MainPanel::resized()
{
    undoButton.setBounds (297, 15, 32, 32);
    redoButton.setBounds (337, 15, 32, 32);
    kitBox.setBounds (387, 12, 118, 40);
    play.setBounds (517, 15, 34, 34);
    tempo.setBounds (563, 12, 190, 40);
    swing.setBounds (765, 12, 70, 40);
    sizeBox.setBounds (986, 12, 76, 40);
    meter.setBounds (1074, 18, 150, 30);
    help.setBounds (140, 14, 140, 38);
    help.setBadgeSize (15.0f);

    for (int i = 0; i < numPatterns; ++i) patterns[i]->setBounds (136 + i * 39, 87, 30, 30);
    const int sx[] = { 773, 826, 879, 932, 985 }, sw[] = { 49, 49, 49, 49, 42 };
    for (int i = 0; i < numSlots; ++i) slots[i]->setBounds (sx[i], 88, sw[i], 28);
    for (int i = 0; i < 4; ++i) pages[i]->setBounds (1036 + i * 19, 91, 17, 22);
    midiDrag.setBounds (1116, 88, 104, 28);
    grid.setBounds (40, 128, 1200, numTracks * SeqGrid::rowH);
    sound.setBounds (60, 412, 388, 312);

    auto placeKnob = [this] (int idx, juce::Rectangle<int> mod, int col, int row)
    {
        const int cw = mod.getWidth() / 2;
        fxKnobs[idx]->setBounds (mod.getX() + col * cw, mod.getY() + 38 + row * 66, cw, 62);
    };
    placeKnob (0, modCinta, 0, 0); placeKnob (1, modCinta, 1, 0); placeKnob (2, modCinta, 0, 1); placeKnob (3, modCinta, 1, 1);
    placeKnob (4, modComp, 0, 0); placeKnob (5, modComp, 1, 0); placeKnob (6, modComp, 0, 1);
    crush.setBounds (modComp.getX() + 102, modComp.getY() + 117, 72, 24);
    fxTrack.setBounds (566, 412, 150, 24);
    fxMasterButton.setBounds (722, 412, 120, 24);
    placeKnob (7, modDelay, 0, 0); placeKnob (8, modDelay, 1, 0); placeKnob (9, modDelay, 0, 1); placeKnob (10, modDelay, 1, 1);
    placeKnob (11, modRoom, 0, 0); placeKnob (12, modRoom, 1, 0); placeKnob (13, modRoom, 0, 1); placeKnob (14, modRoom, 1, 1);
    auto vuArea = [] (juce::Rectangle<int> m) { return juce::Rectangle<int> (m.getX() + 8, m.getBottom() - 108, m.getWidth() - 16, 98); };
    vuTape.setBounds (vuArea (modCinta));
    vuComp.setBounds (vuArea (modComp));
    vuDelay.setBounds (vuArea (modDelay));
    roomView.setBounds (modRoom.getX() + 10, modRoom.getBottom() - 100, modRoom.getWidth() - 20, 90);
}

void MainPanel::paint (juce::Graphics& g)
{
    // walnut cheeks
    g.drawImageAt (woodL, 0, 0);
    g.drawImageAt (woodR, W - 40, 0);
    for (int side = 0; side < 2; ++side)
    {
        const float x = side == 0 ? 40.0f : (float) W - 40.0f;
        juce::ColourGradient sh (juce::Colours::black.withAlpha (0.5f), x, 0, juce::Colours::transparentBlack, side == 0 ? x - 8.0f : x + 8.0f, 0, false);
        g.setGradientFill (sh);
        g.fillRect (side == 0 ? 30 : W - 40, 0, 10, H);
    }
    // cream panel
    const juce::Rectangle<float> panel (40.0f, 0.0f, (float) W - 80.0f, (float) H);
    juce::ColourGradient pg (juce::Colour (0xfff2e6cc), 0, 0, juce::Colour (0xffe8d8b6), 0, (float) H, false);
    g.setGradientFill (pg);
    g.fillRect (panel);
    g.setTiledImageFill (grain, 0, 0, 1.0f);
    g.fillRect (panel);

    // header
    auto hdr = juce::Rectangle<float> (40.0f, 0.0f, (float) W - 80.0f, 64.0f);
    juce::ColourGradient hg (juce::Colour (0xff2e2016), 0, 0, juce::Colour (0xff1a110b), 0, 64, false);
    g.setGradientFill (hg);
    g.fillRect (hdr);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine (63, 40.0f, (float) W - 40.0f);
    g.setOpacity (1.0f);
    if (logo.isValid())
        g.drawImage (logo, juce::Rectangle<float> (58.0f, 19.0f, 73.0f, 26.0f), juce::RectanglePlacement::centred);
    g.setColour (look::gold);
    g.setFont (look::spaced (look::title (36.0f), 0.1f));
    g.drawText ("SEVENTY", 147, 14, 120, 38, juce::Justification::centredLeft, false);
    // stripes
    const juce::Colour st[] = { look::gold, look::mustard, look::orange, look::rust };
    for (int i = 0; i < 4; ++i) { g.setColour (st[i]); g.fillRect (40.0f, 64.0f + i * 2.5f, (float) W - 80.0f, 2.5f); }

    // pattern bar labels
    g.setColour (look::inkDim);
    g.setFont (look::spaced (look::heavy (10.0f), 0.15f));
    g.drawText ("PATRONES", 60, 92, 76, 20, juce::Justification::centredLeft, false);
    g.drawText (u8 ("PÁG"), 1036, 76, 60, 12, juce::Justification::centredLeft, false);
    g.drawText ("EFECTOS DE", 463, 412, 100, 24, juce::Justification::centredLeft, false);
    g.setFont (look::bold (10.5f));
    g.drawText (fxMaster ? u8 ("Cinta, compresor, eco y cuarto de toda la batería junta")
                         : u8 ("Cinta, compresor, eco y cuarto solo de ") + SeventyProcessor::trackName (grid.selectedTrack).toLowerCase(),
                852, 412, 368, 24, juce::Justification::centredRight, false);

    // FX modules
    const struct { juce::Rectangle<int> r; const char* title; } mods[] = {
        { modCinta, "CINTA" }, { modComp, "COMPRESOR 70S" }, { modDelay, "TAPE DELAY" }, { modRoom, "CUARTO" } };
    for (auto& m : mods)
    {
        auto r = m.r.toFloat();
        look::drawPlate (g, r, false, 10.0f);
        for (auto pt : { r.getTopLeft() + juce::Point<float> (7, 7), r.getTopRight() + juce::Point<float> (-7, 7),
                         r.getBottomLeft() + juce::Point<float> (7, -7), r.getBottomRight() + juce::Point<float> (-7, -7) })
            look::drawScrew (g, pt.x, pt.y, 3.2f);
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.setFont (look::spaced (look::title (22.0f), 0.08f));
        g.drawText (m.title, (int) r.getX() + 12, (int) r.getY() + 11, (int) r.getWidth() - 20, 24, juce::Justification::centredLeft, false);
        g.setColour (look::rust);
        g.drawText (m.title, (int) r.getX() + 12, (int) r.getY() + 10, (int) r.getWidth() - 20, 24, juce::Justification::centredLeft, false);
    }
}

void MainPanel::paintOverChildren (juce::Graphics& g)
{
    // the chain of patterns (shift + click), shown under the pattern buttons
    const auto ch = proc.getChain();
    if (ch.size() > 1)
    {
        g.setColour (look::orange);
        g.setFont (look::heavy (8.0f));
        for (int i = 0; i < ch.size(); ++i)
        {
            auto* b = patterns[ch[i]];
            g.fillEllipse ((float) b->getRight() - 4.0f, (float) b->getY() - 3.0f, 7.0f, 7.0f);
        }
    }
}

void MainPanel::timerCallback()
{
    undoButton.setEnabled (proc.undoManager.canUndo());
    redoButton.setEnabled (proc.undoManager.canRedo());
    const bool running = proc.isRunning();
    play.setToggleState (running, juce::dontSendNotification);
    play.setButtonText (running && ! proc.hostIsPlaying() ? u8 ("■") : u8 ("▶"));
    const int ep = proc.getEditPattern(), pp = proc.getPlayingPattern(), qp = proc.getQueuedPattern();
    for (int i = 0; i < numPatterns; ++i)
    {
        auto* b = patterns[i];
        const bool on = i == (running ? pp : ep);
        b->setToggleState (on, juce::dontSendNotification);
        const bool q = (qp == i) || (running && i == ep && ep != pp);
        if ((bool) b->getProperties()["queued"] != q) { b->getProperties().set ("queued", q); b->repaint(); }
    }
    const int es = proc.getEditSlot(), ps = proc.getPlayingSlot();
    for (int i = 0; i < numSlots; ++i)
    {
        const bool on = i == es || (running && i == fillSlot && ps == fillSlot);
        slots[i]->setToggleState (on, juce::dontSendNotification);
    }
    const int pagesNeeded = (proc.bank.masterLength (ep, es) + 15) / 16;
    for (int i = 0; i < 4; ++i)
    {
        pages[i]->setVisible (pagesNeeded > 1);
        pages[i]->setEnabled (i < pagesNeeded);
        pages[i]->setToggleState (grid.page == i, juce::dontSendNotification);
    }
    if (grid.page >= pagesNeeded) grid.page = 0;
    grid.refresh();
    sound.refresh();
    meter.refresh();
    tempo.refresh();
    swing.refresh();
    roomView.refresh();
    if (grid.selectedTrack != fxShownTrack) setFxTarget (false);   // choosing a sound shows its own effects
    vuTape.setDb (proc.getTapeVu (fxStrip()));
    vuComp.setDb (proc.getCompGr (fxStrip()));
    vuDelay.setDb (proc.getDelayVu (fxStrip()));
    const int pct = juce::roundToInt (getTransform().mat00 * 100.0f);
    if (sizeBox.getSelectedId() != pct) sizeBox.setSelectedId (pct, juce::dontSendNotification);
    if (sizeBox.getSelectedId() == 0) sizeBox.setText (juce::String (pct) + " %", juce::dontSendNotification);
}

void MainPanel::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.isEmpty()) return;
    if (proc.loadSample (grid.selectedTrack, juce::File (files[0]))) { sound.trackChanged(); proc.audition (grid.selectedTrack); }
}

void MainPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    for (int i = 0; i < patterns.size(); ++i)
        if (e.eventComponent == patterns[i]) { patternMenu (i); return; }
    if (e.eventComponent == slots[fillSlot]) fillMenu();
}

void MainPanel::patternMenu (int pt)
{
    juce::PopupMenu m;
    const juce::String name = juce::String::charToString ((juce::juce_wchar) ('A' + pt));
    const int slot = proc.getEditSlot();
    const juce::String slotName = slot == fillSlot ? "FILL" : "VAR " + juce::String (slot + 1);
    m.addSectionHeader (u8 ("PATRÓN ") + name + " · " + slotName);
    m.addItem (1, "Copiar " + slotName);
    m.addItem (2, "Pegar en " + slotName, clipPattern >= 0);
    m.addItem (3, "Borrar " + slotName);
    m.addSeparator();
    m.addItem (4, u8 ("Quitar la cadena de patrones"), proc.getChain().size() > 1);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this, pt, slot] (int r)
    {
        if (r == 1) { clipPattern = pt; clipSlot = slot; }
        else if (r == 2 && clipPattern >= 0) proc.copySlot (clipPattern, clipSlot, pt, slot);
        else if (r == 3) proc.clearSlot (pt, slot);
        else if (r == 4) proc.clearChain();
    });
}

void MainPanel::fillMenu()
{
    juce::PopupMenu m;
    const int cur = (int) paramValue (proc, "autofill");
    m.addSectionHeader ("FILL");
    m.addItem (1, "Editar el fill");
    m.addSeparator();
    const char* names[] = { "Fill automático: no", "Fill automático: cada 4", "Fill automático: cada 8", "Fill automático: cada 16" };
    for (int i = 0; i < 4; ++i) m.addItem (10 + i, u8 (names[i]), true, cur == i);
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [this] (int r)
    {
        if (r == 1) proc.setEditSlot (fillSlot);
        else if (r >= 10) setParam (proc, "autofill", (float) (r - 10));
    });
}

//==============================================================================
SeventyEditor::SeventyEditor (SeventyProcessor& p) : AudioProcessorEditor (p), proc (p), panel (p)
{
    setLookAndFeel (&lookAndFeel);
    panel.setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (panel);
    const int W = MainPanel::W, H = MainPanel::H;
    panel.onSizeChosen = [this, W] (int pct) { setSize (W * pct / 100, MainPanel::H * pct / 100); };
    const int saved = juce::jlimit (W / 2, W * 3 / 2, (int) proc.apvts.state.getProperty ("uiWidth", W * 9 / 10));
    setResizable (true, true);
    setResizeLimits (W / 2, H / 2, W * 3 / 2, H * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) W / H);
    setSize (saved, juce::roundToInt (saved * (double) H / W));
}

SeventyEditor::~SeventyEditor()
{
    panel.setLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void SeventyEditor::resized()
{
    if (getWidth() > 0) proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
    panel.setBounds (0, 0, MainPanel::W, MainPanel::H);
    panel.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) MainPanel::W));
}
