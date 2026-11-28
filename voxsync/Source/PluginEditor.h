#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "NeonLookAndFeel.h"

//==============================================================================
/** A labelled knob attached to a parameter. */
struct LabelledKnob : public juce::Component
{
    LabelledKnob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
                  const juce::String& title, const juce::String& tooltip, juce::Colour accent);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** The big screen: guide (green) with the aligned dub (pink) on top, and the original
    dub (purple) below, over the whole captured section, plus the song position. */
class VoxScreen : public juce::Component
{
public:
    explicit VoxScreen (VoxSyncProcessor& p) : proc (p) {}
    void update();
    void paint (juce::Graphics&) override;

private:
    VoxSyncProcessor& proc;
    std::vector<float> guide, dub, aligned;
    int generation = -1;
    juce::int64 shownLength = -1, shownPos = -1;
    VoxSyncProcessor::Stage shownStage = VoxSyncProcessor::Stage::empty;
    bool blink = false;
};

//==============================================================================
/** Drag the aligned vocal from here into the song (or click to show it in Finder). */
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (VoxSyncProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();

private:
    VoxSyncProcessor& proc;
    bool ready = false, dragged = false;
};

//==============================================================================
class VoxSyncEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit VoxSyncEditor (VoxSyncProcessor&);
    ~VoxSyncEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void refreshNow() { timerCallback(); }

private:
    void timerCallback() override;
    juce::String statusText() const;

    NeonLookAndFeel lnf;
    juce::Image brandLogo;
    VoxSyncProcessor& proc;
    VoxScreen screen;
    DragTile dragTile;
    juce::TextButton captureButton { "CAPTURAR" }, alignButton { "ALINEAR" }, clearButton { "BORRAR" };
    juce::ToggleButton listen { "ESCUCHAR ALINEADA" };
    juce::TextButton roleDub { "DOBLE" }, roleGuide { juce::String::fromUTF8 ("GUÍA") };
    juce::RangedAudioParameter* roleParameter = nullptr;
    bool shownGuideRole = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    LabelledKnob strength, flex, output;
    juce::TooltipWindow tooltips { this, 600 };

    float guideLed = 0.0f, dubLed = 0.0f;
    int ticks = 0;
    juce::String shownStatus;
    VoxSyncProcessor::Stage shownStage = VoxSyncProcessor::Stage::empty;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxSyncEditor)
};
