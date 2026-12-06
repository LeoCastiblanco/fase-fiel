#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "HelpText.h"
#include "PluginBrowser.h"

//==============================================================================
/** "Lab notebook" look: dark ink frame, cream graph paper, coloured ink curves. */
namespace lab
{
    const juce::Colour frame   { 0xff14161b };
    const juce::Colour card    { 0xff1d2027 };
    const juce::Colour edge    { 0xff2c313b };
    const juce::Colour paper   { 0xfff3ecda };
    const juce::Colour paperInk{ 0xff3b3326 };
    const juce::Colour text    { 0xffe9e4d8 };
    const juce::Colour dim     { 0xff8d909a };
    const juce::Colour accent  { 0xffff6b4a };
    const juce::Colour red     { 0xffc4352b };
    const juce::Colour blue    { 0xff2552b8 };
    const juce::Colour green   { 0xff2f8a57 };
    juce::Colour bandColour (int band);
    juce::Font font (float size, bool bold = false);
}

class LabLook : public juce::LookAndFeel_V4
{
public:
    LabLook();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return lab::font (13.0f, true); }
    juce::Font getPopupMenuFont() override { return lab::font (14.0f); }
};

//==============================================================================
/** The graph paper: frequency response, phase, or the harmonics of a 1 kHz tone. */
class GraphView : public juce::Component
{
public:
    enum class Mode { frequency, phase, distortion };
    void setMode (Mode m) { mode = m; repaint(); }
    Mode getMode() const { return mode; }
    void setResult (const AnalysisResult& r, bool hasPlugin);
    void setBusy (bool b) { if (busy != b) { busy = b; repaint(); } }

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { hoverX = e.position.x; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hoverX = -1.0f; repaint(); }

private:
    juce::Rectangle<float> plotArea() const;
    float xOfHz (float hz) const;
    float hzOfX (float x) const;
    void paintFrequencyGrid (juce::Graphics&, juce::Rectangle<float>);
    void paintCurve (juce::Graphics&, juce::Rectangle<float>, const std::vector<float>&, float lo, float hi, juce::Colour, bool dashed);
    void paintDistortion (juce::Graphics&, juce::Rectangle<float>);
    float freqRange() const;

    void animate();

    Mode mode = Mode::frequency;
    AnalysisResult res;
    bool plugin = false, busy = false;
    float hoverX = -1.0f;
    // What is drawn glides towards the newest measurement at screen speed, so the curve moves
    // smoothly while you turn a knob instead of jumping from one measurement to the next.
    std::vector<float> drawnMag[2], drawnPhase[2];
    bool animating = false;
    juce::VBlankAttachment vblank { this, [this] { animate(); } };
};

//==============================================================================
/** Six tiles, one per band, with how much each one changes; the strongest one lights up. */
class BandStrip : public juce::Component
{
public:
    void setResult (const AnalysisResult& r) { res = r; repaint(); }
    void paint (juce::Graphics&) override;

private:
    AnalysisResult res;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin): green, yellow near the top, red over 0 dB.
    The CLIP light stays on until you click it. */
/** Round arrow button for undo (left) / redo (right), drawn as a path so it looks the same everywhere. */
class UndoButton : public juce::Button
{
public:
    explicit UndoButton (bool isRedo) : juce::Button (isRedo ? "rehacer" : "deshacer"), redo (isRedo) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;

private:
    bool redo;
};

//==============================================================================
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (PiProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    PiProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
/** Window that shows the loaded plugin's own interface. */
class HostedWindow : public juce::DocumentWindow
{
public:
    HostedWindow (const juce::String& name, juce::AudioProcessorEditor* editor, std::function<void()> onClose);
    void closeButtonPressed() override { if (closed) closed(); }

private:
    std::function<void()> closed;
};

//==============================================================================
/** Box over the graph that explains, in musician words, what the current graph means and
    what it says about the loaded plugin. Toggled with the EXPLICAR button. */
class ExplainBox : public juce::Component
{
public:
    void set (GraphView::Mode m, const AnalysisResult& r, bool hasPlugin) { mode = m; res = r; plugin = hasPlugin; repaint(); }
    void paint (juce::Graphics&) override;
    static juce::String title (GraphView::Mode);
    static juce::String body (GraphView::Mode);
    static juce::String aboutThisPlugin (GraphView::Mode, const AnalysisResult&);

private:
    GraphView::Mode mode = GraphView::Mode::frequency;
    AnalysisResult res;
    bool plugin = false;
};

//==============================================================================
class PiPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit PiPanel (PiProcessor&);
    ~PiPanel() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    void refreshNow() { shownGeneration = -1; timerCallback(); }
    GraphView& getGraph() { return graph; }
    void showTab (GraphView::Mode);
    PluginBrowser& getBrowser() { return browser; }
    void openBrowser() { showLoadMenu(); }

private:
    void timerCallback() override;
    void showLoadMenu();
    void browseForFile();
    void closeBrowser();
    void load (const juce::File&);
    void openPluginWindow();
    void closePluginWindow();
    void updatePluginButtons();

    PiProcessor& proc;
    juce::Image logo;
    GraphView graph;
    BandStrip bands;
    OutputMeter meter;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    juce::TextButton loadButton { juce::String::fromUTF8 ("CARGAR PLUGIN  ▾") }, openButton { "VER PLUGIN" },
                     removeButton { "QUITAR" }, analyseButton { "ANALIZAR" };
    juce::TextButton sweepButton { "BARRIDO" }, clickButton { "CLIC" };
    juce::TextButton tabFreq { "FRECUENCIA" }, tabPhase { "FASE" }, tabDist { juce::String::fromUTF8 ("DISTORSIÓN") };
    juce::ToggleButton listen { "ESCUCHAR PLUGIN" }, autoButton { juce::String::fromUTF8 ("AUTO (al mover perillas)") };
    juce::Slider level { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt, autoAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> levelAtt;
    std::unique_ptr<juce::FileChooser> chooser;
    PluginBrowser browser;
    UndoButton undoButton { false }, redoButton { true };
    ExplainBox explain;
    juce::TextButton explainButton { juce::String::fromUTF8 ("?  EXPLICAR") };
    void updateExplain();
    bool keyPressed (const juce::KeyPress&) override;
    void doUndo (bool redo);
    std::unique_ptr<HostedWindow> window;

    AnalysisResult shown;
    int shownGeneration = -1;
    bool shownBusy = false, dragHover = false;
    juce::String message;
    float shownCpu = -1.0f;
};

//==============================================================================
class PiEditor : public juce::AudioProcessorEditor
{
public:
    explicit PiEditor (PiProcessor&);
    ~PiEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1000, baseHeight = 660;
    PiPanel& getPanel() { return panel; }

private:
    LabLook look;
    PiProcessor& proc;
    PiPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PiEditor)
};
