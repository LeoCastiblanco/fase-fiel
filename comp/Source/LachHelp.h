// LachHelp.h — the help panel shared by every LACH plugin.
// Click the plugin's name (top-left, next to the LACH logo) and a panel opens that
// explains, in simple Spanish, what every button, knob and mouse gesture does.
// Clic en cualquier parte o Esc para cerrar. Same look in every plugin; only the
// accent colour and the texts change.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
#include <vector>

namespace lach
{
struct HelpItem    { juce::String name, text; };
struct HelpSection { juce::String title; std::vector<HelpItem> items; };
struct HelpContent
{
    juce::String plugin;               // "LACH SOUND REPLACEMENT"
    juce::String summary;              // one or two sentences: what the plugin is for
    std::vector<HelpSection> sections; // every control, grouped as on screen
};

inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

/** Width of a title as drawn (letter spacing included), to size the hotspot over it. */
inline float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getRight();
}

//==============================================================================
// The scrolling text inside the card.
class HelpBody : public juce::Component
{
public:
    HelpBody (const HelpContent& c, juce::Colour a) : content (c), accent (a)
    {
        setInterceptsMouseClicks (false, false); // clicks go to the overlay (close)
    }

    int layoutFor (int width)
    {
        blocks.clear();
        const float w = (float) width - 2.0f * pad;
        float y = pad;
        auto add = [&] (juce::AttributedString s, float gapAfter, bool rule = false)
        {
            s.setWordWrap (juce::AttributedString::byWord);
            juce::TextLayout tl;
            tl.createLayout (s, w);
            blocks.push_back ({ std::move (tl), y, rule });
            y += blocks.back().layout.getHeight() + gapAfter;
        };

        if (content.summary.isNotEmpty())
        {
            juce::AttributedString s;
            s.append (content.summary, font (15.0f), juce::Colour (0xffe8e8ea));
            add (s, 14.0f);
        }

        for (auto& sec : content.sections)
        {
            if (sec.title.isNotEmpty())
            {
                y += 6.0f;
                juce::AttributedString s;
                s.append (sec.title.toUpperCase(), font (13.5f, true), accent);
                add (s, 8.0f, true);
            }
            for (auto& it : sec.items)
            {
                juce::AttributedString s;
                if (it.name.isNotEmpty())
                    s.append (it.name + "   ", font (14.5f, true), juce::Colours::white);
                s.append (it.text, font (14.5f), juce::Colour (0xffc4c6cc));
                add (s, 9.0f);
            }
        }
        return (int) std::ceil (y + pad);
    }

    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth() - 2.0f * pad;
        for (auto& b : blocks)
        {
            if (b.rule)
            {
                g.setColour (accent.withAlpha (0.35f));
                g.fillRect (pad, b.y + b.layout.getHeight() + 3.0f, w, 1.0f);
            }
            b.layout.draw (g, { pad, b.y, w, b.layout.getHeight() });
        }
    }

    static juce::Font font (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

private:
    struct Block { juce::TextLayout layout; float y; bool rule; };
    HelpContent content;
    juce::Colour accent;
    std::vector<Block> blocks;
    static constexpr float pad = 22.0f;
};

//==============================================================================
// Dark veil over the whole plugin with the help card in the middle.
class HelpOverlay : public juce::Component
{
public:
    std::function<void()> onClose;

    HelpOverlay (const HelpContent& c, juce::Colour a) : content (c), accent (a), body (c, a)
    {
        setWantsKeyboardFocus (true);
        viewport.setViewedComponent (&body, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (8);
        viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, accent.withAlpha (0.7f));
        viewport.setInterceptsMouseClicks (false, true);
        addAndMakeVisible (viewport);
    }

    void parentSizeChanged() override
    {
        if (auto* p = getParentComponent()) setBounds (p->getLocalBounds());
    }

    juce::Rectangle<float> card() const
    {
        auto r = getLocalBounds().toFloat();
        const float w = juce::jmin (720.0f, r.getWidth() - 40.0f);
        const float h = r.getHeight() - juce::jmax (24.0f, r.getHeight() * 0.06f) * 2.0f;
        return r.withSizeKeepingCentre (w, h);
    }

    void resized() override
    {
        auto c = card().toNearestInt();
        c.removeFromTop (headerH);
        c.removeFromBottom (footerH);
        viewport.setBounds (c.reduced (2, 0));
        body.setSize (viewport.getWidth() - viewport.getScrollBarThickness(), 10);
        body.setSize (body.getWidth(), body.layoutFor (body.getWidth()));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.62f));
        auto c = card();
        g.setColour (juce::Colour (0xf2141519));
        g.fillRoundedRectangle (c, 12.0f);
        g.setColour (accent.withAlpha (0.55f));
        g.drawRoundedRectangle (c.reduced (0.5f), 12.0f, 1.2f);

        auto head = c.removeFromTop ((float) headerH).reduced (22.0f, 0.0f);
        g.setColour (accent);
        g.setFont (HelpBody::font (20.0f, true));
        g.drawText (content.plugin, head.withTrimmedRight (120.0f), juce::Justification::centredLeft, true);
        g.setColour (juce::Colour (0xff9a9ca3));
        g.setFont (HelpBody::font (13.0f, true));
        g.drawText (u8 ("AYUDA  \xc2\xb7  QUÉ HACE CADA COSA"), head, juce::Justification::centredRight, false);
        g.setColour (accent.withAlpha (0.35f));
        g.fillRect (c.getX() + 22.0f, c.getY(), c.getWidth() - 44.0f, 1.0f);

        auto foot = c.removeFromBottom ((float) footerH);
        g.setColour (juce::Colour (0xff8a8c93));
        g.setFont (HelpBody::font (12.5f));
        g.drawText (u8 ("Rueda del mouse para bajar  \xc2\xb7  Clic en cualquier parte o Esc para cerrar"),
                    foot, juce::Justification::centred, false);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        // Scroll the text ourselves. (Handing the wheel to the viewport crashed the host: at the top
        // or bottom the viewport passes the wheel back up to us, we passed it down again... forever.)
        const float dy = w.deltaY * 240.0f;
        viewport.setViewPosition (0, viewport.getViewPositionY() - juce::roundToInt (dy));
    }
    void mouseUp (const juce::MouseEvent&) override { close(); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::escapeKey) { close(); return true; }
        if (k == juce::KeyPress::downKey || k == juce::KeyPress::pageDownKey)
            { viewport.setViewPosition (0, viewport.getViewPositionY() + (k == juce::KeyPress::downKey ? 40 : viewport.getHeight() - 40)); return true; }
        if (k == juce::KeyPress::upKey || k == juce::KeyPress::pageUpKey)
            { viewport.setViewPosition (0, viewport.getViewPositionY() - (k == juce::KeyPress::upKey ? 40 : viewport.getHeight() - 40)); return true; }
        return false;
    }

    void close() { if (onClose) juce::MessageManager::callAsync ([f = onClose] { f(); }); }

private:
    HelpContent content;
    juce::Colour accent;
    HelpBody body;
    juce::Viewport viewport;
    static constexpr int headerH = 58, footerH = 34;
};

//==============================================================================
// Invisible button laid over the plugin's name. A small "?" next to the name
// tells you it can be clicked; the name lights up a little under the mouse.
class HelpHotspot : public juce::Component
{
public:
    HelpHotspot()
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle ("Ayuda");
    }
    ~HelpHotspot() override { hide(); }

    void setContent (HelpContent c, juce::Colour accentColour)
    {
        content = std::move (c);
        accent = accentColour;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        if (isMouseOver())
        {
            g.setColour (accent.withAlpha (0.10f));
            g.fillRoundedRectangle (r, 6.0f);
        }
        const float d = juce::jmin (badgeSize, r.getHeight() - 4.0f);
        auto badge = juce::Rectangle<float> (r.getRight() - d - 3.0f, r.getCentreY() - d * 0.5f, d, d);
        g.setColour (accent.withAlpha (isMouseOver() ? 1.0f : 0.6f));
        g.drawEllipse (badge.reduced (0.6f), 1.2f);
        g.setFont (HelpBody::font (d * 0.72f, true));
        g.drawText ("?", badge.translated (0.0f, 0.5f), juce::Justification::centred, false);
    }

    /** Size of the "?" circle drawn at the right end of the hotspot. */
    void setBadgeSize (float d) { badgeSize = d; repaint(); }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && contains (e.getPosition())) show();
    }

    void show()
    {
        if (overlay != nullptr) return;
        juce::Component* host = findParentComponentOfClass<juce::AudioProcessorEditor>();
        if (host == nullptr) host = getTopLevelComponent();
        if (host == nullptr) return;
        overlay = std::make_unique<HelpOverlay> (content, accent);
        overlay->onClose = [safe = juce::Component::SafePointer<HelpHotspot> (this)]
            { if (safe != nullptr) safe->hide(); };
        host->addAndMakeVisible (*overlay);
        overlay->setBounds (host->getLocalBounds());
        overlay->toFront (true);
        overlay->grabKeyboardFocus();
    }
    void hide() { overlay.reset(); }
    bool isShowing() const { return overlay != nullptr; }

private:
    HelpContent content;
    juce::Colour accent { 0xffe0b040 };
    float badgeSize = 16.0f;
    std::unique_ptr<HelpOverlay> overlay;
};

/** Finds the help hotspot anywhere inside a component (used by the tests to open the panel). */
inline HelpHotspot* findHelpHotspot (juce::Component* root)
{
    if (root == nullptr) return nullptr;
    if (auto* h = dynamic_cast<HelpHotspot*> (root)) return h;
    for (auto* c : root->getChildren())
        if (auto* h = findHelpHotspot (c)) return h;
    return nullptr;
}

/** Used by the tests: opens the help panel on an editor and saves a picture of it.
    Run a plugin's test program with LACH_HELP_SHOT=/path/picture.png to get one. */
inline bool saveHelpSnapshot (juce::Component& editor, const juce::File& file)
{
    auto* help = findHelpHotspot (&editor);
    if (help == nullptr) return false;
    juce::PNGImageFormat png;
    {
        auto plain = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
        auto f = file.getSiblingFile (file.getFileNameWithoutExtension() + "-normal.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        if (os.openedOk()) png.writeImageToStream (plain, os);
    }
    help->show();
    auto img = editor.createComponentSnapshot (editor.getLocalBounds(), true, 2.0f);
    help->hide();
    file.deleteFile();
    juce::FileOutputStream os (file);
    return os.openedOk() && png.writeImageToStream (img, os);
}

/** For the tests' main(): if LACH_HELP_SHOT is set, render the help panel and say so. */
template <typename Processor>
inline bool helpShotRequested()
{
    const auto path = juce::SystemStats::getEnvironmentVariable ("LACH_HELP_SHOT", {});
    if (path.isEmpty()) return false;
    Processor p;
    p.setRateAndBufferSizeDetails (48000.0, 512);
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    const bool ok = ed != nullptr && saveHelpSnapshot (*ed, juce::File (path));
    std::cout << (ok ? "  [OK]   help panel rendered to " : "  [FAIL] help panel not found, ") << path << std::endl;
    ed.reset();
    p.releaseResources();
    return true;
}
} // namespace lach
