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
/** LACH Level Choirs: what part of the song every coro lane shows (song samples), so all the
    coros stay lined up in time, like tracks in Ableton. Zoom or scroll one lane: all follow. */
struct SongView
{
    double start = 0.0, end = 0.0;           // on screen
    double extentStart = 0.0, extentEnd = 0.0; // from the earliest coro to the end of the last
    bool whole = true;                        // showing everything (follows when a new take is longer)
    int changes = 0;                          // bumps on every move, so the lanes repaint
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
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void setView (double start, double length) { viewStart = start; viewLen = length; clampView(); pushView(); repaint(); }
    /** One lane of the coros: shares the song's time with the other lanes. Compact = short lane
        (no legend, no times). */
    void setLane (SongView* view, bool compactLane, bool showBarNumbers)
    { song = view; compact = compactLane; showBars = showBarNumbers; }
    LevelProcessor& getProcessor() noexcept { return proc; }
    /** The colour of this coro's wave (its track colour in Ableton). */
    void setWaveColour (juce::Colour c) { if (c != waveColour) { waveColour = c; repaint(); } }
    void selectSegment (int s) { selected = s; repaint(); }

private:
    LevelProcessor& proc;
    LevelProcessor::Display disp;
    std::vector<std::uint8_t> live;
    int generation = -1;
    juce::int64 shownPos = -1;
    LevelProcessor::Stage shownStage = LevelProcessor::Stage::empty;

    double viewStart = 0.0, viewLen = 1.0;
    int selected = -1, hovered = -1;
    float dragStartDb = 0.0f;
    double panAnchor = -1.0;
    bool draggingBreath = false, voicePending = false, selecting = false;
    bool flatDraw = false; // Cmd + Option + drag: a totally flat line
    bool cmdPending = false, drawingHand = false;
    int blinkPhase = 0, shownPerBar = 0;
    double shownBpm = -1.0;
    int lastDrawFrame = 0;
    float lastDrawDb = 0.0f, drawCursorDb = 0.0f, drawCursorX = 0.0f;
    float dbAtY (float y) const;
    int selA = -1, selB = -1, candidate = -1;
    int pressFrame = 0;
    int voicePieceAtX (float x) const;

    juce::Rectangle<float> wave() const;
    void clampView();
    void pullView();   // lanes: take the song's view
    void pushView();   // lanes: give our view to the song (every lane follows)
    bool laneSamples (double& origin, double& hopSamples, int& n) const;
    SongView* song = nullptr;
    juce::Colour waveColour { 0xffe8901a }; // deep amber at the edges of the warm gold
    bool compact = false, showBars = true;
    int songChanges = -1;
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
/** COROS: every coro track that has the plugin, one per row (name from Ableton + a light for
    its state). Click a row to see and edit that coro here; drop a file on a row to load it there. */
class ChoirList : public juce::Component, public juce::FileDragAndDropTarget, public juce::SettableTooltipClient
{
public:
    ChoirList (LevelProcessor& own, LevelProcessor& shown, std::function<void (LevelProcessor*)> onPick);
    void setRowHeight (int h) { rowHeight = juce::jmax (12, h); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void update();

private:
    int rowHeight = 30;
    int rowAt (int y) const;
    LevelProcessor& own;
    LevelProcessor& shown;
    std::function<void (LevelProcessor*)> onPick;
    juce::Array<LevelProcessor*> rows;
    juce::String signature;
    int hover = -1, dropRow = -1, scroll = 0;
    int blink = 0;
};

//==============================================================================
/** Everything, laid out at the base size; the editor scales this as a whole. */
class LevelPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    LevelPanel (LevelProcessor& shown, LevelProcessor& own, SongView& song,
                std::function<void (LevelProcessor*)> onPick, std::function<void()> onMembersChanged);
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void resized() override;
    void refreshNow() { timerCallback(); }
    LevelScreen& getScreen() { return *screen; }
    /** Height of the lanes area: every coro of the song, one under the other, lined up in time. */
    static constexpr int lanesTop = 104, lanesHeight = 430, bottomShift = 160;

private:
    void timerCallback() override;
    juce::String statusText() const;

    LevelProcessor& proc;
    juce::Image brandLogo;
    ChoirList choirs;
    juce::TextButton captureAllButton { "CAPTURAR TODOS" };
    juce::ToggleButton together { "IGUAL A TODOS" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> togetherAtt;
    SongView& song;
    juce::OwnedArray<LevelScreen> lanes;   // one per coro, same order as the list
    LevelScreen* screen = nullptr;         // the lane of the coro the knobs below belong to
    juce::Array<LevelProcessor*> laneOwners;
    std::function<void()> onMembersChanged;
    bool rebuildAsked = false;
    LevelScreen* laneAt (juce::Point<int>) const;
    void updateSongExtent();
    DragTile dragTile;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    OutputMeter meter;
    juce::TextButton captureButton { "CAPTURAR" }, loadButton { "CARGAR VOZ" }, clearButton { "BORRAR" };
    juce::TextButton undoButton { "DESHACER" }, redoButton { "REHACER" };
    bool keyPressed (const juce::KeyPress&) override;
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;
    juce::ToggleButton listen { "ESCUCHAR NIVELADA" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    LabelledKnob amount, level, breath, speed, ess;

    juce::String shownStatus;
    LevelProcessor::Stage shownStage = LevelProcessor::Stage::empty;
    float shownIn = -1.0f, shownGain = -100.0f;
};

//==============================================================================
class LevelEditor : public juce::AudioProcessorEditor, private ChoirLink::Listener
{
public:
    explicit LevelEditor (LevelProcessor&);
    ~LevelEditor() override;
    void resized() override;
    void paint (juce::Graphics&) override {}

    static constexpr int baseWidth = 1080, baseHeight = 760;
    LevelPanel& getPanel() { return *panel; }
    void refreshNow() { panel->refreshNow(); }
    /** Show another coro of the song in this window (from the COROS list). */
    void showChoir (LevelProcessor*);
    LevelProcessor& getShown() const noexcept { return *shown; }

private:
    void choirLeaving (LevelProcessor*) override;
    void makePanel (LevelProcessor&);
    ConsoleLook look;
    LevelProcessor& proc;
    LevelProcessor* shown = nullptr;
    SongView song; // kept when switching coros, so the zoom stays
    std::unique_ptr<LevelPanel> panel;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelEditor)
};
