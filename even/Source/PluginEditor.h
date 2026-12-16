#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"
#include "ConsoleLook.h"

//==============================================================================
/** A knob with its title, attached to a parameter. */
struct LabelledKnob : public juce::Component
{
    LabelledKnob (juce::AudioProcessorValueTreeState&, const juce::String& paramId, const juce::String& title,
                  const juce::String& tooltip, juce::Colour accent);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** The screen: your take (grey), the leveled take (amber), the breaths (blue) and the
    volume curve (cream line). Click a breath and drag up/down to change only that one. */
class LevelScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LevelScreen (LevelProcessor&);
    void update();
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void setView (double start, double length) { viewStart = start; viewLen = length; clampView(); repaint(); }
    void selectSegment (int s) { selected = s; repaint(); }

private:
    LevelProcessor& proc;
    LevelProcessor::Display disp;
    std::vector<std::uint8_t> live;
    int generation = -1;
    juce::int64 shownPos = -1;
    int shownPct = -1;
    LevelProcessor::Stage shownStage = LevelProcessor::Stage::empty;

    double viewStart = 0.0, viewLen = 1.0;
    int selected = -1, hovered = -1;
    float dragStartDb = 0.0f;
    double panAnchor = -1.0;
    bool draggingBreath = false, voicePending = false, altPending = false, altIsCut = false;
    int grabPiece = -1;
    float altStartX = 0.0f, altCurX = 0.0f;
    bool flatDraw = false; // Cmd + Option + drag: a totally flat line
    bool cmdPending = false, drawingHand = false;
    int lastDrawFrame = 0;
    float lastDrawDb = 0.0f, drawCursorDb = 0.0f, drawCursorX = 0.0f;
    float dbAtY (float y) const;
    int pressFrame = 0;
    int voicePieceAtX (float x) const;

    juce::Rectangle<float> wave() const;
    void clampView();
    int frameAt (float x) const;
    float xOfFrame (double f) const;
    int segmentAt (float x, bool breathsOnly) const;
    int totalFrames() const;
};

//==============================================================================
/** Drag the leveled vocal from here into the song (or click to see it in Finder). */
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (LevelProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();

private:
    LevelProcessor& proc;
    bool ready = false, dragged = false;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin): green, yellow near the top, red
    when it goes over 0 dBFS. The CLIP light stays on until you click it. */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (LevelProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update(); // true if it needs a repaint

private:
    LevelProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
/** Everything, laid out at the base size; the editor scales this as a whole. */
class LevelPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit LevelPanel (LevelProcessor&);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void resized() override;
    void refreshNow() { timerCallback(); }
    LevelScreen& getScreen() { return screen; }

private:
    void timerCallback() override;
    juce::String statusText() const;

    LevelProcessor& proc;
    juce::Image brandLogo;
    LevelScreen screen;
    DragTile dragTile;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    OutputMeter meter;
    juce::TextButton captureButton { "CAPTURAR" }, loadButton { "CARGAR" }, clearButton { "BORRAR" };
    juce::TextButton undoButton { "DESHACER" }, redoButton { "REHACER" };
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;
    juce::ToggleButton listen { "ESCUCHAR NIVELADA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    LabelledKnob amount, level, speed, trans;

    juce::String shownStatus;
    LevelProcessor::Stage shownStage = LevelProcessor::Stage::empty;
    float shownIn = -1.0f, shownGain = -100.0f;
};

//==============================================================================
class LevelEditor : public juce::AudioProcessorEditor
{
public:
    explicit LevelEditor (LevelProcessor&);
    ~LevelEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1080, baseHeight = 600;
    LevelPanel& getPanel() { return panel; }
    void refreshNow() { panel.refreshNow(); }

private:
    ConsoleLook look;
    LevelProcessor& proc;
    LevelPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelEditor)
};
