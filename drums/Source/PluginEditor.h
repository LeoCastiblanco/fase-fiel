#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "DrumGroup.h"
#include "SunburstLook.h"
#include "HelpText.h"

//==============================================================================
/** A row of choices like GUÍA | SIGUE. */
class Segmented : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Segmented (juce::StringArray options) : items (std::move (options)) {}
    void setSelected (int i) { if (i != selected) { selected = i; repaint(); } }
    int getSelected() const { return selected; }
    std::function<void (int)> onChange;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    juce::StringArray items;
    int selected = 0;
};

//==============================================================================
/** The big ALINEAR button (shows progress while it works). */
class AlignButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onClick;
    void setProgress (double p, bool working) { progress = p; busy = working; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override;

private:
    bool hover = false, down = false, busy = false;
    double progress = 0.0;
};

//==============================================================================
/** Both screens: on the left every track of the kit (waveform, the shared cuts, the grid),
    on the right the live phase of every track against the reference (first GUÍA track).
    Same rows on both sides, one scroll. */
class TrackList : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit TrackList (DrumsProcessor& owner);
    void update();               // ~20 times a second
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void zoomAt (float x, double factor);
    void mouseMagnify (const juce::MouseEvent&, float) override;

    static constexpr float headerH = 44.0f, rowH = 50.0f, gap = 18.0f;
    juce::Rectangle<float> leftScreen() const;
    juce::Rectangle<float> rightScreen() const;
    /** For the tests: show this part of the song. */
    void setView (juce::int64 start, double bars) { viewStart = (double) start; barsShown = bars; follow = false; }

private:
    struct Row
    {
        DrumsProcessor* track = nullptr;
        juce::String name;
        bool guide = false, isRef = false, hasMap = false;
        std::vector<float> origMin, origMax, outMin, outMax;
        float phaseOut = 0.0f, phaseOrig = 0.0f;
        bool phaseValid = false;
    };

    void computeWave (Row&, int width, double start, double length);
    double viewLength() const;
    int rowAt (juce::Point<float>) const;
    void drawLeft (juce::Graphics&, juce::Rectangle<float>);
    void drawRight (juce::Graphics&, juce::Rectangle<float>);
    void startRename (int row);
    /** The arrow (hit group) under the mouse, or -1. */
    int arrowAt (juce::Point<float>) const;
    juce::int64 snapTarget (double sample, bool free) const;
    double sampleAtX (float x) const;

    DrumsProcessor& owner;
    DrumGroup& group;
    std::vector<Row> rows;
    std::map<DrumsProcessor*, std::pair<float, float>> smoothed;
    std::shared_ptr<const DrumEngine::EditMap> map;
    double viewStart = 0.0, barsShown = 2.0, dragAnchor = 0.0;
    float scroll = 0.0f, dragX = 0.0f;
    bool follow = true;
    juce::int64 playPos = 0;
    bool playingNow = false;
    juce::TextEditor rename;
    DrumsProcessor* renaming = nullptr;
    juce::Image wood;
    int draggingArrow = -1;            // index into map->hits
    juce::int64 dragTarget = 0;
};

//==============================================================================
class DrumsEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DrumsEditor (DrumsProcessor&);
    ~DrumsEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void refreshNow() { timerCallback(); }
    /** Output meter area (design coordinates), top right. */
    static juce::Rectangle<float> meterArea() { return { 868.0f, 62.0f, 256.0f, 40.0f }; }
    TrackList& getTrackList() { return tracks; }
    static constexpr int designW = 1180, designH = 780;

private:
    void timerCallback() override;
    juce::String statusText() const;
    void buildBackground();

    SunburstLookAndFeel lnf;
    DrumsProcessor& proc;
    DrumGroup& group;
    juce::Image logo, background, panelWood;
    TrackList tracks;
    juce::Slider amount;
    AlignButton alignButton;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    Segmented role { { juce::String::fromUTF8 ("GUÍA"), "SIGUE" } };
    Segmented grid { { "1/4", "1/8", "1/16", "1/32" } };
    Segmented feel { { "RECTO", "TRESILLO", "AUTO" } };
    juce::TextButton exportButton { "EXPORTAR WAVS" };
    juce::TextButton undoButton { juce::String::fromUTF8 ("\xe2\x86\xb6  DESHACER") }, redoButton { juce::String::fromUTF8 ("REHACER  \xe2\x86\xb7") };
    juce::TooltipWindow tooltips { this, 600 };
    juce::String shownStatus;
    juce::uint32 exportShownUntil = 0;
    bool wasExporting = false;
    float scale = 1.0f;
    float level[2] { 0.0f, 0.0f }, hold[2] { 0.0f, 0.0f };
    int holdFrames[2] { 0, 0 };
    bool clipShown = false;
    void drawMeter (juce::Graphics&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumsEditor)
};
