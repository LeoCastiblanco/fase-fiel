#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"

namespace polish
{
    namespace col
    {
        const juce::Colour plate     { 0xff191c23 };
        const juce::Colour plateHi   { 0xff262a34 };
        const juce::Colour edge      { 0xff0e0f13 };
        const juce::Colour text      { 0xffd0d5de };
        const juce::Colour textDim   { 0xff808897 };
        const juce::Colour cyan      { 0xff3fe0d6 };
        const juce::Colour purple    { 0xffa974f2 };
        const juce::Colour yellow    { 0xfff2d146 };
        const juce::Colour orange    { 0xfff28a33 };
        const juce::Colour amber     { 0xfff3a531 };
        const juce::Colour vuFace    { 0xffeccb8e };
        const juce::Colour red       { 0xffe5413b };
    }

    /** Knobs (brushed metal with a coloured ring), power buttons, the input slider. */
    class Look : public juce::LookAndFeel_V4
    {
    public:
        Look();
        void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                               float start, float end, juce::Slider&) override;
        void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                               juce::Slider::SliderStyle, juce::Slider&) override;
        void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
        void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
        void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override {}
        juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (15.0f)); }
    };

    /** A knob with its name under it (shows the value while you touch it). */
    struct Knob : public juce::Component
    {
        Knob (PolishProcessor&, const juce::String& id, const juce::String& name, juce::Colour ring,
              const juce::String& tip, bool big = false);
        void resized() override;
        void paint (juce::Graphics&) override;
        // The name comes back as soon as the mouse leaves the knob (value only while touching it).
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseUp (const juce::MouseEvent&) override { repaint(); }
        juce::Slider slider;
        juce::String name;
        bool big;
        bool side = false;   // name and value to the right of the knob (bottom bar)
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    /** Round amber VU meter. Mode output (0 VU = -18 dBFS) or gain reduction (rests at 0). */
    class Vu : public juce::Component
    {
    public:
        enum Mode { output, reduction };
        Vu (Mode m) : mode (m) {}
        void setValue (float linearOrDb);
        void paint (juce::Graphics&) override;
        juce::String label;
        bool peakLight = false;
    private:
        Mode mode;
        float needle = 0.0f;   // 0..1 across the scale
        float shown = -1.0f;
    };

    /** Small LED meter (green/yellow/red) with the CLIP light, same in every LACH plugin. */
    class LedMeter : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit LedMeter (PolishProcessor& p);
        bool update();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
    private:
        PolishProcessor& proc;
        float shown[2] { -1.0f, -1.0f };
        bool clip = false;
    };

    /** EQ screen: LEO's curve, live (the dips move when the smart cuts work). Drag a dot. */
    class EqScreen : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit EqScreen (PolishProcessor& p);
        bool update();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
    private:
        PolishProcessor& proc;
        std::vector<float> curve, shownCurve;
        int dragNode = -1;
        float dragStart = 0.0f;
        juce::Rectangle<float> plot() const;
        float xOf (double f) const;
        float yOf (double db) const;
        juce::Point<float> nodePos (int i) const;
        juce::RangedAudioParameter* nodeParam (int i) const;
    };

    /** The tape machine: LEO's reels, spinning while the guitar plays. */
    class TapeScreen : public juce::Component
    {
    public:
        explicit TapeScreen (PolishProcessor& p);
        bool update();
        void paint (juce::Graphics&) override;
    private:
        PolishProcessor& proc;
        double angle = 0.0, angle2 = 0.7, lastTravel = 0.0;
        float shownAmount = -1.0f, pack1 = 0.88f, pack2 = 0.30f;
        bool on = true;
    };

    /** The room picture, with arrows to change the room. */
    class RoomScreen : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit RoomScreen (PolishProcessor& p);
        bool update();
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
    private:
        PolishProcessor& proc;
        int shownRoom = -1;
        float shownDist = -1.0f, shownMix = -1.0f;
    };

    /** Bottom row: the order of the modules. Drag one onto another to swap them. */
    class ChainRow : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit ChainRow (PolishProcessor& p);
        bool update();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
    private:
        PolishProcessor& proc;
        std::array<int, tone::numModules> shown { -1, -1, -1, -1 };
        std::array<bool, tone::numModules> onShown {};
        int dragging = -1, hover = -1;
        float dragX = 0.0f;
        juce::Rectangle<float> pill (int slot) const;
        int slotAt (float x) const;
    };

    /** Preset name with < > (click the name for the full list). */
    class PresetBar : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit PresetBar (PolishProcessor& p);
        bool update();
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
    private:
        PolishProcessor& proc;
        juce::String shown;
    };

    /** Icon buttons (save, undo, redo, arrows). */
    class IconButton : public juce::Button
    {
    public:
        enum Icon { save, undo, redo };
        IconButton (Icon i) : juce::Button ("icon"), icon (i) {}
        void paintButton (juce::Graphics&, bool over, bool down) override;
    private:
        Icon icon;
    };

    /** Power button of a module. */
    class PowerButton : public juce::ToggleButton
    {
    public:
        PowerButton() = default;
        void paintButton (juce::Graphics&, bool over, bool down) override;
    };

    //==============================================================================
    class Panel : public juce::Component, private juce::Timer
    {
    public:
        static constexpr int W = 1200, H = 400;
        explicit Panel (PolishProcessor&);
        ~Panel() override;
        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void refreshNow() { timerCallback(); }

    private:
        void timerCallback() override;
        void askPresetName();
        juce::Rectangle<int> module (int m) const;

        PolishProcessor& proc;
        juce::Image logo, brushed;
        PresetBar presets;
        IconButton saveButton { IconButton::save }, undoButton { IconButton::undo }, redoButton { IconButton::redo };
        Vu vuL { Vu::output }, vuR { Vu::output }, compVu { Vu::reduction };
        LedMeter leds;
        Knob salida;
        PowerButton power[tone::numModules];
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt[tone::numModules];
        EqScreen eq;
        Knob cuerpo, medios, filo, brillo;
        Knob comp, attack, release, compLevel;
        TapeScreen tape;
        Knob cinta, wow, wowRate;
        RoomScreen room;
        Knob cuarto, distancia, cola;
        ChainRow chain;
        Knob lowCut, highCut;
        juce::Slider entrada;
        lach::HelpHotspot help; // click the plugin's name: what every control does
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> entradaAtt;
        bool shownOn[tone::numModules] { true, true, true, true };
        std::unique_ptr<juce::AlertWindow> nameBox;
    };
}

//==============================================================================
class PolishEditor : public juce::AudioProcessorEditor
{
public:
    explicit PolishEditor (PolishProcessor&);
    ~PolishEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    polish::Panel& getPanel() { return panel; }

private:
    PolishProcessor& proc;
    polish::Look look;
    polish::Panel panel;
};
