#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "HelpText.h"
#include "GoldLook.h"

//==============================================================================
struct LabelledKnob : public juce::Component
{
    LabelledKnob (DrumLevelProcessor&, const juce::String& paramId, const juce::String& title,
                  const juce::String& tooltip, juce::Colour accent);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;
    juce::String title;
    juce::Colour accent;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

//==============================================================================
/** The screen: the drums as they come in (white line), as they leave (blue), a mark on every
    hit with the volume it got, the NIVEL line (green, where hits land) and the UMBRAL line (pink,
    softer hits are left alone). Both lines can be dragged up and down. */
class HitScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit HitScreen (DrumLevelProcessor&);
    bool update();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;

    static constexpr int secondsShown = 4;          // normal view
    static constexpr int minEntries = 500, maxEntries = 30000;   // zoom: 0.5 s .. 30 s on screen

private:
    DrumLevelProcessor& proc;
    std::int64_t shownWritten = -1;
    float shownTarget = 0.0f;
    juce::int64 shownPos = -1, lastHostPos = -1;
    double lastHostMs = 0.0, smoothPos = 0.0;
    juce::RangedAudioParameter* dragging = nullptr;
    // Zoom / scroll: how many 1 ms blocks are on screen, and where the view starts when it is not
    // following Ableton (after a zoom or drag with the song stopped; PLAY follows again).
    int entriesShown = secondsShown * 1000;
    bool follow = true, wasPlaying = false, panning = false;
    double viewFirst = 0.0, shownFirst = 0.0, panAnchor = 0.0;
    void zoomAt (float x, double factor);
    void clampView();

    juce::Rectangle<float> area() const;
    juce::Rectangle<float> gainLane() const;
    float yOfDb (float db, bool top) const;
    float dbOfY (float y) const;
    juce::RangedAudioParameter* lineAt (float y) const;
};

//==============================================================================
/** Drag the captured, leveled drums from here into the song (click: show it in Finder). */
class DragTile : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DragTile (DrumLevelProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void update();

private:
    DrumLevelProcessor& proc;
    bool ready = false, dragged = false;
};

//==============================================================================
class IconButton : public juce::Button
{
public:
    IconButton (bool isRedo) : juce::Button (isRedo ? "REHACER" : "DESHACER"), redo (isRedo) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
private:
    bool redo;
};

//==============================================================================
class DrumLevelPanel : public juce::Component, private juce::Timer
{
public:
    explicit DrumLevelPanel (DrumLevelProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void refreshNow() { timerCallback(); }

private:
    void timerCallback() override;
    void drawOutputMeter (juce::Graphics&);
    juce::String statusText() const;

    DrumLevelProcessor& proc;
    juce::Image brandLogo;
    HitScreen screen;
    DragTile dragTile;
    IconButton undoButton { false }, redoButton { true };
    juce::TextButton captureButton { "CAPTURAR" }, clearButton { "BORRAR" };
    juce::ToggleButton compare { "ESCUCHAR ORIGINAL" }, autoToggle { "NIVEL AUTO" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compareAtt;
    LabelledKnob level, threshold, amount, range;
    lach::HelpHotspot help; // click the plugin's name: what every control does

    const juce::Rectangle<int> meterArea { 710, 16, 266, 58 };
    float meterL = 0.0f, meterR = 0.0f;
    bool shownClip = false;
    juce::String readout, status, barText;
    bool shownPlaying = false;
    DrumLevelProcessor::Stage shownStage = DrumLevelProcessor::Stage::idle;
};

//==============================================================================
class DrumLevelEditor : public juce::AudioProcessorEditor
{
public:
    explicit DrumLevelEditor (DrumLevelProcessor&);
    ~DrumLevelEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1000, baseHeight = 660;
    void refreshNow() { panel.refreshNow(); }

private:
    DrumLevelProcessor& proc;
    GoldLook look;
    DrumLevelPanel panel;
};
