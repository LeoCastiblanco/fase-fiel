#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"
#include "ChromeLook.h"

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
/** The screen: your take on top (white), the left double (cyan) and the right double (green).
    Drag sideways to choose a piece, then up/down to change its volume in the doubles;
    breaths are shaded and can be dragged the same way. */
class MirrorScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MirrorScreen (MirrorProcessor&);
    void update();
    void paint (juce::Graphics&) override;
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
    MirrorProcessor& proc;
    MirrorProcessor::Display disp;
    std::vector<std::uint8_t> live;
    int generation = -1;
    juce::int64 shownPos = -1;
    MirrorProcessor::Stage shownStage = MirrorProcessor::Stage::empty;

    double viewStart = 0.0, viewLen = 1.0;
    int selected = -1, hovered = -1;
    float dragStartDb = 0.0f;
    double panAnchor = -1.0;
    bool draggingBreath = false, voicePending = false, selecting = false;
    int selA = -1, selB = -1, candidate = -1;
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
/** Drag the doubles (stereo WAV) from here into the song (or click to see it in Finder). */
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (MirrorProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();

private:
    MirrorProcessor& proc;
    bool ready = false, dragged = false;
};

//==============================================================================
/** Output meter (top right, same in every LACH plugin): green, yellow near the top, red
    when it goes over 0 dBFS. The CLIP light stays on until you click it. */
class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (MirrorProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool update(); // true if it needs a repaint

private:
    MirrorProcessor& proc;
    float shown[2] { -1.0f, -1.0f }, hold[2] { 0.0f, 0.0f };
    int holdTicks[2] { 0, 0 };
    bool shownClip = false;
};

//==============================================================================
/** Everything, laid out at the base size; the editor scales this as a whole. */
class MirrorPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MirrorPanel (MirrorProcessor&);
    ~MirrorPanel() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void resized() override;
    void refreshNow() { timerCallback(); }
    MirrorScreen& getScreen() { return screen; }

private:
    void timerCallback() override;
    juce::String statusText() const;
    void setChoice (const juce::String& id, int index);

    MirrorProcessor& proc;
    juce::Image brandLogo;
    MirrorScreen screen;
    DragTile dragTile;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    OutputMeter meter;
    juce::TextButton captureButton { "CAPTURAR" }, loadButton { "CARGAR" }, clearButton { "BORRAR" };
    juce::TextButton newTakeButton { juce::String::fromUTF8 ("NUEVA TOMA") };
    juce::TextButton undoButton { "DESHACER" }, redoButton { "REHACER" };
    juce::TextButton voz { "VOZ" }, guitarra { "GUITARRA" };
    juce::TextButton v1 { "1" }, v2 { "2" }, v4 { "4" };
    // Mixer: ORIGINAL, DOBLE L, DOBLE R, each with M (mute), S (solo) and a volume fader.
    juce::TextButton muteB[3], soloB[3];
    juce::Slider chanVol[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAtt[3], soloAtt[3];
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> volAtt[3];
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;
    LabelledKnob timing, pitch, vibrato, vari, formant, ess, breath, width;

    juce::String shownStatus;
    MirrorProcessor::Stage shownStage = MirrorProcessor::Stage::empty;
    bool shownRendering = false;
    int shownProgress = -1;
};

//==============================================================================
class MirrorEditor : public juce::AudioProcessorEditor
{
public:
    explicit MirrorEditor (MirrorProcessor&);
    ~MirrorEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1100, baseHeight = 600;
    MirrorPanel& getPanel() { return panel; }
    void refreshNow() { panel.refreshNow(); }

private:
    ChromeLook look;
    MirrorProcessor& proc;
    MirrorPanel panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MirrorEditor)
};
