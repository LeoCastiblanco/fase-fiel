#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "VintageLookAndFeel.h"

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
class FaseFielEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FaseFielEditor (FaseFielProcessor&);
    ~FaseFielEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    VintageLookAndFeel lnf;
    FaseFielProcessor& proc;
    SlotPanel kick, snare;
    LabelledKnob mix, output;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FaseFielEditor)
};
