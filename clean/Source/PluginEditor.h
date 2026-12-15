#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"
#include "CleanLook.h"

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
/** The screen: the track's wave. Mint = sounds, grey = silenced.
    Drag sideways to pick an exact section, then drag it up (sounds) or down (silence). Drag the
    border of any piece to move it. Double click flips a whole stretch. Right click undoes
    hand edits there. Wheel = zoom, Shift = sideways. */
class CleanScreen : public juce::Component
{
public:
    explicit CleanScreen (CleanProcessor&);
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    /** Keyboard on the selected piece: true = sounds, false = silence. */
    bool applyToSelection (bool keep);
    void clearSelection() { selTrack = -1; repaint(); }
    bool hasSelection() const noexcept { return selTrack >= 0 && selEnd > selStart; }
    void showAll() { viewStart = 0.0; viewLen = totalSeconds(); repaint(); }
    void setView (double start, double length) { viewStart = start; viewLen = length; clampView(); repaint(); }
    void tick(); // ~30 times a second, from the panel

    static constexpr float namesWidth = 0.0f, rulerHeight = 26.0f, legendHeight = 28.0f;

private:
    CleanProcessor& proc;
    double viewStart = 0.0, viewLen = 10.0;
    float scrollY = 0.0f;
    int shownGen = -1;
    double shownPreview = -2.0;

    enum class Drag { none, pan, select, piece, edge, nameDrag, threshold };
    Drag drag = Drag::none;
    int dragTrack = -1, overrideIndex = -1;
    bool moved = false, pieceDecided = false, pieceKeep = true;
    double anchorSeconds = 0.0, panAnchor = 0.0, edgeSeconds = 0.0;
    bool edgeLeftAudible = false, edgeRightAudible = false;
    float pressX = 0.0f, pressY = 0.0f;

    int selTrack = -1;
    double selStart = 0.0, selEnd = 0.0;
    int hoverTrack = -1;
    double hoverEdge = -1.0;

    juce::Rectangle<float> lanesArea() const;
    float laneHeight() const;
    int trackAt (float y) const;
    juce::Rectangle<float> laneBounds (int track) const;
    double totalSeconds() const;
    void clampView();
    double secondsAt (float x) const;
    float xOf (double seconds) const;
    /** The border between sounding and silent nearest to x on a track (within 6 px), or -1. */
    double edgeNear (int track, float x, bool& leftAudible, bool& rightAudible) const;
    bool audibleAt (int track, double seconds) const;
    void paintLane (juce::Graphics&, int track, juce::Rectangle<float> r);
    void paintCapture (juce::Graphics&, juce::Rectangle<float> b);
    /** The UMBRAL line: its height on the lane (distance from the centre), and back. */
    float thresholdOffset (int track, juce::Rectangle<float> lane) const;
    bool nearThreshold (float y) const;
    void setThresholdFromY (float y);
    bool hoverThreshold = false;
    /** The song's position on this track's time line (seconds from the track start), or -1. */
    double playheadSeconds() const;
    /** Seconds per bar (0 when the DAW gives no tempo) and where bar 1 is on the track. */
    double secondsPerBar() const;
    double barOneOnTrack() const;
    double shownPlayhead = -1.0;
    double shownLongest = -1.0;
    juce::String hint() const;
};

//==============================================================================
/** Drag the clean track from here into Ableton. Click: open the folder. */
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (CleanProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();

private:
    CleanProcessor& proc;
    bool ready = false, dragged = false;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin). */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (CleanProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update();

private:
    CleanProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
class CleanPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit CleanPanel (CleanProcessor&);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    bool keyPressed (const juce::KeyPress&) override;
    void refreshNow() { timerCallback(); }
    CleanScreen& getScreen() { return screen; }

private:
    void timerCallback() override;
    juce::String statusText() const;

    CleanProcessor& proc;
    juce::Image brandLogo;
    CleanScreen screen;
    DragTile dragTile;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    OutputMeter meter;
    juce::TextButton captureButton { "CAPTURAR" };
    juce::ToggleButton listen { "ESCUCHAR LIMPIA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    juce::TextButton loadButton { "CARGAR PISTA" }, clearButton { "BORRAR" }, exportButton { "EXPORTAR" };
    juce::TextButton undoButton { "DESHACER" }, redoButton { "REHACER" };
    LabelledKnob threshold, pre, tail, join;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;
    juce::String shownStatus;
};

//==============================================================================
class CleanEditor : public juce::AudioProcessorEditor
{
public:
    explicit CleanEditor (CleanProcessor&);
    ~CleanEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1200, baseHeight = 720;
    CleanPanel& getPanel() { return panel; }

private:
    CleanLook look;
    CleanProcessor& proc;
    CleanPanel panel;
    juce::TooltipWindow tooltips { this, 700 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CleanEditor)
};
