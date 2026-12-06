#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "RackLookAndFeel.h"
#include "HelpText.h"

//==============================================================================
/** A labelled knob attached to a parameter. */
struct LabelledKnob : public juce::Component
{
    LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                  const juce::String& title, const juce::String& tooltip);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** The kick module: KICK ORIGINAL + KICK SAMPLE. Audio files dropped anywhere on the
    plugin window end up here (the editor handles the drag). */
class SlotPanel : public juce::Component
{
public:
    SlotPanel (FaseFielProcessor&, int slotIndex);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    void refresh(); // called by the editor's timer
    void loadFile (const juce::File&);
    void setDragHighlight (bool shouldShow) { if (dragOver != shouldShow) { dragOver = shouldShow; repaint(); } }

private:

    FaseFielProcessor& proc;
    const int slot;

    juce::ToggleButton power { "ON" }, polarity { "FASE AUTO" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt, polarityAtt;
    juce::TextButton loadButton { "CARGAR" }, builtInButton { "INTERNO" };
    LabelledKnob threshold, hold, lowCut, focus, dynamics, level, offset;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::String sampleName, errorText;
    float lampGlow = 0.0f;
    bool dragOver = false;
    juce::Rectangle<int> lampArea, tapeArea;
};

//==============================================================================
/** Screen with the original (light blue), the replacement (green) and a green
    marker where every replacement hit starts, so you can see they line up. */
class WaveformDisplay : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit WaveformDisplay (FaseFielProcessor& p);
    void update();  // called by the editor's timer
    void paint (juce::Graphics&) override;

    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;

    /** The screen draws levels in dB: 0 at the centre line (-60 dB) to 1 at the edge (0 dB). */
    static constexpr float floorDb = -60.0f;
    static float levelOf (float v) noexcept;

private:
    juce::Rectangle<float> screenArea() const;
    float thresholdDb() const;
    float dbAtY (float y) const;
    void setThresholdFromY (float y);

    FaseFielProcessor& proc;
    juce::RangedAudioParameter* thresholdParam = nullptr;
    std::vector<DisplayColumn> history, incoming;
    int writePos = 0;
    float shownThreshold = 1.0f;
    bool dragging = false;
    // Zoom: how many of the newest columns fill the screen, and how far back from "now" the view is.
    int visibleCols = FaseFielProcessor::displayColumns, colsBack = 0;
    void zoomAt (float x, double factor);
    void clampView();
};

//==============================================================================
/** Round button with a curved arrow: undo (pointing left) or redo (pointing right). */
class HistoryButton : public juce::Button
{
public:
    HistoryButton (bool isRedo, const juce::String& label) : juce::Button (label), redo (isRedo) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    const bool redo;
};

//==============================================================================
/** The whole rack, always laid out at its design size (1000 x 640). The editor
    scales it to the window size with a transform, so any size costs no extra CPU. */
class RackView : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1000, designHeight = 640;

    explicit RackView (FaseFielProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

    SlotPanel& getKick() { return kick; }
    void refreshNow() { timerCallback(); }
    void mouseDown (const juce::MouseEvent&) override;

    /** Output meter in the top-right corner. */
    static juce::Rectangle<float> meterArea() { return { 744.0f, 24.0f, 220.0f, 58.0f }; }

private:
    void timerCallback() override;
    void drawMeter (juce::Graphics&) const;

    HistoryButton undoButton { false, "DESHACER" }, redoButton { true, "REHACER" };

    float meterDb[2] { -100.0f, -100.0f }, holdDb[2] { -100.0f, -100.0f };
    int holdFrames[2] { 0, 0 }, clipFrames = 0;

    juce::Image brandLogo;
    FaseFielProcessor& proc;
    WaveformDisplay display;
    SlotPanel kick;
    LabelledKnob mix, output;
    lach::HelpHotspot help; // click the plugin's name: what every control does
};

//==============================================================================
class FaseFielEditor : public juce::AudioProcessorEditor,
                       public juce::FileDragAndDropTarget,
                       public juce::TextDragAndDropTarget,
                       private juce::AudioProcessorListener
{
public:
    explicit FaseFielEditor (FaseFielProcessor&);
    ~FaseFielEditor() override;

    /** The first audio file among dragged paths or file:// links (Finder, Ableton's browser...). */
    static juce::File findAudioFile (const juce::StringArray& items);

    // Drop a sample anywhere on the plugin.
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return findAudioFile (files) != juce::File(); }
    void fileDragEnter (const juce::StringArray&, int, int) override { rack.getKick().setDragHighlight (true); }
    void fileDragExit (const juce::StringArray&) override { rack.getKick().setDragHighlight (false); }
    void filesDropped (const juce::StringArray& files, int, int) override { dropItems (files); }

    // Some apps drag a path or a file:// link as text.
    bool isInterestedInTextDrag (const juce::String& t) override { return findAudioFile (lines (t)) != juce::File(); }
    void textDragEnter (const juce::String&, int, int) override { rack.getKick().setDragHighlight (true); }
    void textDragExit (const juce::String&) override { rack.getKick().setDragHighlight (false); }
    void textDropped (const juce::String& t, int, int) override { dropItems (lines (t)); }

    void resized() override;

    /** Refresh the screen and lights right away (used by the tests). */
    void refreshNow() { rack.refreshNow(); }

private:
    // Each knob turn (from mouse-down to mouse-up) becomes one step you can undo.
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { proc.undoManager.beginNewTransaction(); }
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}

    static juce::StringArray lines (const juce::String& t) { return juce::StringArray::fromLines (t); }
    void dropItems (const juce::StringArray& items);

    RackLookAndFeel lnf;
    FaseFielProcessor& proc;
    RackView rack;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaseFielEditor)
};
