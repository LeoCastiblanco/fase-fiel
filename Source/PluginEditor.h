#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "RackLookAndFeel.h"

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
/** One channel module: KICK or SNARE. Files can be dropped onto it. */
class SlotPanel : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    SlotPanel (FaseFielProcessor&, int slotIndex);

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragOver = false; repaint(); }

    void refresh(); // called by the editor's timer

private:
    void loadFile (const juce::File&);

    FaseFielProcessor& proc;
    const int slot;

    juce::ToggleButton power { "ON" }, polarity { "FASE AUTO" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt, polarityAtt;
    juce::TextButton loadButton { "CARGAR" }, builtInButton { "INTERNO" };
    LabelledKnob threshold, hold, focus, dynamics, level, offset;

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
};

//==============================================================================
class FaseFielEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FaseFielEditor (FaseFielProcessor&);
    ~FaseFielEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Refresh the screen and lights right away (used by the tests). */
    void refreshNow() { timerCallback(); }

private:
    void timerCallback() override;

    RackLookAndFeel lnf;
    juce::Image brandLogo;
    FaseFielProcessor& proc;
    WaveformDisplay display;
    SlotPanel kick;
    LabelledKnob mix, output;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaseFielEditor)
};
