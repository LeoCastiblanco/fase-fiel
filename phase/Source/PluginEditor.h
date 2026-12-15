#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "LachHelp.h"

//==============================================================================
/** Round knobs with a white arc, dark buttons, thin width sliders. */
class PhaseLook : public juce::LookAndFeel_V4
{
public:
    PhaseLook();
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
};

//==============================================================================
/** A knob with its title and value, attached to a parameter. Starts a new undo step on each drag. */
struct LabelledKnob : public juce::Component
{
    LabelledKnob (PhaseProcessor&, const juce::String& paramId, const juce::String& title, const juce::String& tooltip);
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** The stereo image: a goniometer drawn like an old oscilloscope tube, with glowing
    phosphor. Lows amber, mids green, highs blue. Up = mono, sideways = out of phase. */
class StereoScope : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit StereoScope (PhaseProcessor&);
    void update();                 // pulls new samples and repaints
    void setSolo (int band) { solo = band; repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Rectangle<float> screen() const;
    PhaseProcessor& proc;
    int solo = -1;
    juce::int64 readPos = -1;
    float peak = 1.0e-3f;
    int bw = 0, bh = 0;
    std::vector<float> accum;      // rgb energy, fades every frame
    juce::Image phosphor;
    std::vector<lph::PhaseAnalyzer::Frame> frames;
    std::array<juce::uint8, 2048> lut {};
};

//==============================================================================
/** One band: name and range, the correlation meter, a 10-second history line and numbers.
    Click it to see only this band in the stereo image. */
class BandStrip : public juce::Component, public juce::SettableTooltipClient
{
public:
    BandStrip (PhaseProcessor&, int band);
    void resized() override;
    void setStats (const lph::BandStats&);
    void setRange (float fromHz, float toHz);
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onClick;

private:
    int band;
    bool selected = false;
    // The fixes for this band: MONO and ANCHO.
    juce::TextButton monoButton { "MONO" }, soloButton { "SOLO" };
    juce::Slider widthSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> monoAtt, soloAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> widthAtt;
    lph::BandStats st;
    float minHold = 1.0f;
    int minHoldTicks = 0;
    float lo = 0, hi = 0;
    std::array<float, 300> history {};
    int histPos = 0, histCount = 0;
};

//==============================================================================
/** Big running graph (modern look): the correlation of each band over the last 15 seconds,
    a line with a soft fill, and red spikes hanging from the top when a band gets into trouble. */
class TimeGraph : public juce::Component, public juce::SettableTooltipClient
{
public:
    TimeGraph();
    void push (const lph::BandStats st[lph::numBands]);
    void setSolo (int band) { solo = band; repaint(); }
    void paint (juce::Graphics&) override;

    static constexpr int size = 450;
private:
    std::array<std::array<float, size>, lph::numBands> hist {};
    std::array<std::array<bool, size>, lph::numBands> on {};
    int pos = 0, count = 0, solo = -1;
};

//==============================================================================
/** Pill switch: Todas / Subs / M. bajos / Medios / M. altos / Agudos (what the image and the graph show). */
class PillSelector : public juce::Component
{
public:
    PillSelector();
    void setSelected (int band) { if (band != selected) { selected = band; repaint(); } }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::function<void (int)> onChange;
private:
    int selected = -1;
};

//==============================================================================
/** Whole-mix correlation, under the stereo image. */
class TotalMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    TotalMeter();
    void setStats (const lph::BandStats&);
    void paint (juce::Graphics&) override;

private:
    lph::BandStats st;
    float minHold = 1.0f;
    int minHoldTicks = 0;
};

//==============================================================================
/** CONSEJOS: what to fix, in plain words, worst first. */
class AdvicePanel : public juce::Component
{
public:
    void setAdvice (std::vector<lph::Advice>);
    void setFixing (bool f, bool solo) { if (f != fixing || solo != soloing) { fixing = f; soloing = solo; repaint(); } }
    void paint (juce::Graphics&) override;

private:
    std::vector<lph::Advice> items;
    bool fixing = false, soloing = false;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin): green, yellow near the top, red
    when it goes over 0 dBFS. The CLIP light stays on until you click it. */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (PhaseProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    PhaseProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
/** Everything, laid out at the base size; the editor scales it as a whole. */
class PhasePanel : public juce::Component, private juce::Timer
{
public:
    explicit PhasePanel (PhaseProcessor&);
    ~PhasePanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refreshNow (bool withAdvice = true);

private:
    void timerCallback() override;
    void setSolo (int band);

    PhaseProcessor& proc;
    juce::Image brandLogo;
    lach::HelpHotspot help;
    OutputMeter meter;
    juce::TextButton undoButton, redoButton;
    StereoScope scope;
    TotalMeter total;
    std::array<std::unique_ptr<BandStrip>, lph::numBands> strips;
    TimeGraph graph;
    PillSelector pills;
    juce::TextButton flipL { juce::String::fromUTF8 ("\xc3\x98 L") }, flipR { juce::String::fromUTF8 ("\xc3\x98 R") };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> flipLAtt, flipRAtt, linearAtt;
    juce::TextButton linearButton { "FASE LINEAL" };
    bool shownFixing = false;
    AdvicePanel advice;
    std::array<std::unique_ptr<LabelledKnob>, lph::numSplits> splitKnobs;
    LabelledKnob respKnob;
    int solo = -1, ticks = 0;
    float lagMs[lph::numBands] {};
};

//==============================================================================
class PhaseEditor : public juce::AudioProcessorEditor
{
public:
    explicit PhaseEditor (PhaseProcessor&);
    ~PhaseEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}
    void refreshNow() { panel.refreshNow(); }

    static constexpr int baseWidth = 1100, baseHeight = 690;

private:
    PhaseLook look;
    PhaseProcessor& proc;
    PhasePanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PhaseEditor)
};
