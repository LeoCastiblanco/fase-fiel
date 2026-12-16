#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "PluginProcessor.h"
#include "LachHelp.h"

//==============================================================================
class VistaLook : public juce::LookAndFeel_V4
{
public:
    VistaLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
};

//==============================================================================
/** Segmented pill switch tied to a choice parameter (each click is one undo step). */
class ChoicePills : public juce::Component, public juce::SettableTooltipClient
{
public:
    ChoicePills (VistaProcessor&, const juce::String& paramId, juce::StringArray labels, int columns = 0);
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    /** Repaints if the parameter changed (undo, automation). */
    void refresh();
    int getSelected() const;

private:
    juce::Rectangle<float> cell (int i) const;
    VistaProcessor& proc;
    juce::String id;
    juce::StringArray labels;
    int columns, shown = -1;
};

//==============================================================================
/** Stereo numbers worked out from the newest samples (shared by the image and the meters). */
struct StereoState
{
    float corr = 1.0f;          // -1 .. +1
    float balanceDb = 0.0f;     // + = louder on the right
    float sideMinusMidDb = -60.0f;
    float halfAngle = 0.0f;     // fan opening (radians): 0 mono, pi/4 very wide, more = out of phase
    float tilt = 0.0f;          // fan lean (radians): + = right
    float outOfPhase = 0.0f;    // 0..1 share of side over mid
    bool active = false;
};

//==============================================================================
/** Stereo image: glowing goniometer cloud + the blue fan (opening = width, lean = balance).
    Points inside the fan glow blue, out-of-phase points turn red. */
class StereoView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StereoView (VistaProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;
    const StereoState& state() const noexcept { return st; }

private:
    juce::Rectangle<float> screen() const;
    VistaProcessor& proc;
    juce::int64 readPos = -1;
    std::vector<float> bufL = std::vector<float> (8192), bufR = std::vector<float> (8192);
    double pL = 0, pR = 0, pM = 0, pS = 0, pLR = 0;     // smoothed powers
    StereoState st;
    float holdAngle = 0.0f;
    int holdTicks = 0;
    float peak = 1.0e-3f;
    int bw = 0, bh = 0;
    std::vector<float> accum;
    juce::Image phosphor;
    std::array<juce::uint8, 2048> lut {};
};

//==============================================================================
/** Correlation, balance L/R, mid/side and true peak bars. */
class BalanceView : public juce::Component, public juce::SettableTooltipClient
{
public:
    BalanceView (VistaProcessor&, const StereoView&);
    void update();
    void paint (juce::Graphics&) override;

private:
    VistaProcessor& proc;
    const StereoView& stereo;
    float tp[2] { -100.0f, -100.0f }, tpHold[2] { -100.0f, -100.0f };
    int tpHoldTicks[2] { 0, 0 };
};

//==============================================================================
/** 1/3-octave spectrum (31 bands, 20 Hz - 20 kHz). */
class SpectrumView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit SpectrumView (VistaProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;
    static constexpr int numBands = 31;

private:
    void analyse (const float* x, std::array<float, numBands>& out);
    VistaProcessor& proc;
    ChoicePills mode, chans;
    static constexpr int order = 14, size = 1 << order;
    juce::dsp::FFT fft { order };
    std::vector<float> window = std::vector<float> (size), work = std::vector<float> (size * 2),
                       l = std::vector<float> (size), r = std::vector<float> (size), m = std::vector<float> (size);
    std::array<std::array<float, numBands>, 3> shown {}, caps {};
    std::array<std::array<int, numBands>, 3> capTicks {};
    std::array<std::pair<int, int>, numBands> bins {};
    std::array<float, numBands> binScale {};
    double lastRate = 0;
};

//==============================================================================
/** Loudness history: a running graph against the target. */
class HistoryView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit HistoryView (VistaProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void paintGraph (juce::Graphics&, juce::Rectangle<float>);
    int visibleSteps() const;
    VistaProcessor& proc;
    ChoicePills range;
};

//==============================================================================
/** Stereo VU meter: one wide dial with two glowing bands (L outside, R inside) on dark glass, with real VU ballistics
    (300 ms). 0 VU = -18 dBFS. */
class VuView : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit VuView (VistaProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    /** VU reading of a level, with 0 VU = -18 dBFS. */
    static float vuOf (float linear) { return juce::Decibels::gainToDecibels (linear, -100.0f) + 18.0f; }
    /** Where 0 VU sits, in dBFS (-18, -14 or -10). */
    float reference() const;

private:
    VistaProcessor& proc;
    float pos[2] { -20.0f, -20.0f }, vel[2] { 0.0f, 0.0f }, peakHold[2] { -20.0f, -20.0f };
    int peakTicks[2] { 0, 0 };
    double lastTime = 0.0;
};

//==============================================================================
/** Left column: the loudness numbers, the target and the advice. */
class NumbersView : public juce::Component
{
public:
    NumbersView (VistaProcessor&, const StereoView&);
    void update();
    void paint (juce::Graphics&) override;
    void resized() override;

    struct Advice { int level; juce::String text; };   // level 0 good, 1 check, 2 problem
    static std::vector<Advice> makeAdvice (const lvis::Summary&, const lvis::Target&, const StereoState&, bool hasSignal);

private:
    VistaProcessor& proc;
    const StereoView& stereo;
    std::vector<Advice> advice;
    int ticks = 0;
    ChoicePills vuRef;
public:
    VuView vu;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin). */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (VistaProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    VistaProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
class VistaPanel : public juce::Component, private juce::Timer
{
public:
    explicit VistaPanel (VistaProcessor&);
    ~VistaPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refreshNow();

private:
    void timerCallback() override;
    void saveLog();

    VistaProcessor& proc;
    juce::Image brandLogo;
    lach::HelpHotspot help;
    OutputMeter meter;
    juce::TextButton pauseButton { "PAUSA" }, resetButton { "REINICIAR" }, saveButton { "GUARDAR" },
                     undoButton { "DESHACER" }, redoButton { "REHACER" };
    StereoView stereo;
    BalanceView balance;
    SpectrumView spectrum;
    HistoryView history;
    NumbersView numbers;
    std::unique_ptr<juce::FileChooser> chooser;
    int ticks = 0;
};

//==============================================================================
class VistaEditor : public juce::AudioProcessorEditor
{
public:
    explicit VistaEditor (VistaProcessor&);
    ~VistaEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    void refreshNow() { panel.refreshNow(); }

    static constexpr int baseWidth = 1100, baseHeight = 690;

private:
    VistaLook look;
    VistaProcessor& proc;
    VistaPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VistaEditor)
};
