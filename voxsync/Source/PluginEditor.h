#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "NeonLookAndFeel.h"
#include "HelpText.h"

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
/** Draws 'content' into 'layer' (at the screen's real pixel density) only when 'dirty' or the
    size changed, then puts the picture on screen. */
template <typename Content>
inline void paintCached (juce::Graphics& g, juce::Component& c, juce::Image& layer, bool& dirty, Content&& content)
{
    const float scale = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int w = juce::jmax (1, juce::roundToInt ((float) c.getWidth() * scale));
    const int h = juce::jmax (1, juce::roundToInt ((float) c.getHeight() * scale));
    if (c.getWidth() <= 0 || c.getHeight() <= 0) return;
    if (dirty || layer.getWidth() != w || layer.getHeight() != h)
    {
        if (layer.getWidth() != w || layer.getHeight() != h) layer = juce::Image (juce::Image::ARGB, w, h, true);
        else layer.clear (layer.getBounds());
        juce::Graphics lg (layer);
        lg.addTransform (juce::AffineTransform::scale ((float) w / (float) c.getWidth(), (float) h / (float) c.getHeight()));
        content (lg);
        dirty = false;
    }
    g.drawImageTransformed (layer, juce::AffineTransform::scale ((float) c.getWidth() / (float) w, (float) c.getHeight() / (float) h));
}

//==============================================================================
/** The big screen. Top: the guide against what you hear (aligned voice, or your original
    take when ESCUCHAR ALINEADA is off) with a sync bar. Bottom: the original take.
    Zoom with the mouse wheel / trackpad pinch or the + and - buttons, drag to move. */
class VoxScreen : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit VoxScreen (VoxSyncProcessor& p) : proc (p)
    {
        setTooltip (juce::String::fromUTF8 ("Arriba está TU VOZ ALINEADA (la guía es solo la línea de referencia). Arrastra en la onda para elegir un pedazo y arrástralo a los lados para correrlo "
                                            "(Cmd = fino, flechas = 1 ms, clic derecho = vuelve a lo automático). Puntos WARP (con zoom): arrastra un triángulo de la franja de arriba para alargar o acortar; "
                                            "doble clic pone o quita un punto. Abajo: arrastra para moverte. Zoom: rueda o + y −."));
        setWantsKeyboardFocus (true);
    }
    void update();
    void paint (juce::Graphics&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    /** For the tests: show a zoomed-in part. */
    void setView (double start, double length) { viewStart = start; viewLen = length; clampView(); redraw(); }
    void setListenBlendNow (float b) { listenBlend = b; redraw(); }
    /** Something on the screen changed: draw the whole picture again (not just the song position). */
    void redraw() { layerDirty = true; repaint(); }

private:
    VoxSyncProcessor& proc;
    std::vector<float> guide, dub, aligned;
    int generation = -1;
    // The waveforms are drawn once into a picture; while the song plays only the position line
    // and the bar counter are drawn on top of it (much lighter on the CPU).
    juce::Image layer;
    bool layerDirty = true, shownGuideRole = false;
    juce::Rectangle<float> counterRect, playhead;
    int ticks = 0, lastFullTick = 0;
    void paintContent (juce::Graphics&);
    void paintOverlay (juce::Graphics&);
    juce::int64 shownLength = -1, shownPos = -1;
    VoxSyncProcessor::Stage shownStage = VoxSyncProcessor::Stage::empty;
    bool blink = false;

    void clampView();
    double minViewLen() const;
    void zoomAround (double frac, double factor);
    double fracAt (float x) const;
    double viewStart = 0.0, viewLen = 1.0, dragAnchor = -1.0;
    float listenBlend = 1.0f, lastLaneX = 0.0f, lastLaneW = 0.0f;

    // Moving pieces by hand on the top lane: drag to select a piece, drag the piece sideways
    // to move it, right-click it to give it back to the automatic alignment.
    juce::Rectangle<float> lastTopLane;
    enum class Drag { none, pan, select, move, warp };
    Drag drag = Drag::none;
    double selA = -1.0, selB = -1.0;     // selected piece (fraction of the take)
    double dragFrac = 0.0, previewShift = 0.0;
    bool canEdit() const;
    double secondsPerPixel() const;

    // Warp markers: a strip at the top of the top lane holds their handles.
    static constexpr float warpStripH = 18.0f;
    static constexpr double warpMaxVisibleSeconds = 30.0;   // shown only when zoomed in this far
    bool warpVisible() const;
    juce::Rectangle<float> warpStrip() const { return lastTopLane.withHeight (warpStripH); }
    /** Index of the marker whose line is within 'px' pixels of x, or -1. */
    int markerAt (const std::vector<AlignEngine::WarpMarker>&, float x, float px) const;
    float xOfSeconds (double s) const;
    double secondsAtX (float x) const;
    double warpDub = 0.0, warpOld = 0.0, warpNew = 0.0, warpLo = 0.0, warpHi = 0.0;
public:
    /** For the tests: drag the warp marker nearest to 'dubSec' to 'outSec'. */
    void testDragWarp (double dubSec, double outSec);
private:
public:
    /** For the tests: select a piece (fractions of the take) and move it by 'shift' seconds. */
    void testMovePiece (double a, double b, double shift);
private:
    juce::Rectangle<float> zoomInArea, zoomOutArea, zoomAllArea;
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
/** All the tracks at once: every track in the song that has LACH Background, one lane each,
    stacked on the same song timeline (bars of Ableton), with its role and state, and
    CAPTURAR TODAS / ALINEAR TODAS. Shown over the screen and the panels. */
class TrackList : public juce::Component
{
public:
    explicit TrackList (VoxSyncProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float scale) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void update();
    void redraw() { layerDirty = true; repaint(); }
    std::function<void()> onClose;

    /** The copy whose edits the undo buttons should undo: the last one edited here (if it
        still exists), otherwise this window's own copy. */
    VoxSyncProcessor& undoTarget() const;

    /** For the tests: select a piece of a copy (seconds of its take) and move it; drag a warp marker. */
    void testMovePiece (VoxSyncProcessor& p, double a, double b, double shift);
    void testShowSeconds (double songSecStart, double seconds);

    static juce::String shortStatus (VoxSyncProcessor&);

private:
    VoxSyncProcessor& proc;
    juce::TextButton captureAll { "CAPTURAR TODAS" }, alignAll { "ALINEAR TODAS" }, close { "VOLVER A ESTA PISTA" };
    juce::TextButton zoomOut { juce::String::fromUTF8 ("\xe2\x88\x92") }, zoomIn { "+" }, zoomAll { "TODO" };
    int scroll = 0, ticks = 0, lastFullTick = 0;
    juce::String shownKey;
    juce::Image layer;
    bool layerDirty = true;
    juce::Rectangle<float> playhead;
    double phStart = 0.0, phLen = 0.0;
    void paintContent (juce::Graphics&);

    // Song timeline shown, in samples (all lanes share it). viewLen 0 = everything.
    double viewStart = 0.0, viewLen = 0.0, dragAnchor = -1.0;
    double songStart = 0.0, songEnd = 1.0;
    void computeSong();
    void zoomAround (float x, double factor);   // factor > 1 = closer
    void clampView();
    juce::Rectangle<float> wavesArea() const;
    int laneHeight (int count) const;
    int visibleRows (int count) const;

    static constexpr int headerH = 46, rulerH = 22, footerH = 50, nameW = 214;

    // Editing the doubles right here, against the guide (like the single-track screen):
    // drag on a double to select a piece, drag the piece sideways to move it, warp markers
    // on top of each double when zoomed in, double-click adds/removes a marker.
    struct LaneHit { juce::Rectangle<float> lane; VoxSyncProcessor* p; };
    std::vector<LaneHit> lanes;                 // filled by paint
    enum class Drag { none, pan, select, move, warp };
    Drag drag = Drag::none;
    VoxSyncProcessor* editP = nullptr;          // the double being edited / with a selection
    VoxSyncProcessor* lastEdited = nullptr;
    double selA = -1.0, selB = -1.0;            // selection, seconds of editP's take
    double dragT0 = 0.0, previewShift = 0.0;
    double warpDub = 0.0, warpOld = 0.0, warpNew = 0.0, warpLo = 0.0, warpHi = 0.0;
    static constexpr float warpStripH = 14.0f;
    static bool alive (const VoxSyncProcessor*);
    static bool editable (const VoxSyncProcessor&);
    const LaneHit* laneAt (juce::Point<float>) const;
    double visibleStart() const { return viewLen > 0.0 ? viewStart : songStart; }
    double visibleLength() const { return viewLen > 0.0 ? viewLen : songEnd - songStart; }
    bool warpVisible() const;
    double takeSecAt (const VoxSyncProcessor&, float x) const;
    float xAtTakeSec (const VoxSyncProcessor&, double t) const;
    double secondsPerPixel() const;
};

//==============================================================================
/** Small HUD button with a curved arrow: undo (left) or redo (right). */
class UndoButton : public juce::Button
{
public:
    explicit UndoButton (bool redoArrow) : juce::Button (redoArrow ? "REHACER" : "DESHACER"), redo (redoArrow) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
private:
    bool redo;
};

//==============================================================================
class VoxSyncEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit VoxSyncEditor (VoxSyncProcessor&);
    ~VoxSyncEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

    // Drag a consolidated clip (Cmd+J) onto the plugin instead of capturing.
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;
    void loadFile (const juce::File&);

    void refreshNow() { timerCallback(); }
    /** For the tests: draw everything again from scratch (as when something changed). */
    void testForceRedraw() { screen.redraw(); trackList.redraw(); }
    void testShowTracks (bool show) { showTrackList (show); }
    juce::Component& testWaveView (bool tracks) { return tracks ? (juce::Component&) trackList : (juce::Component&) screen; }
    static constexpr int baseWidth = 940, baseHeight = 620;
    float uiScale() const;
    VoxScreen& getScreen() { return screen; }

    VoxSyncProcessor& undoProc() { return trackList.isVisible() ? trackList.undoTarget() : proc; }
    TrackList& getTrackList() { return trackList; }
private:
    void timerCallback() override;
    juce::String statusText() const;
    void mouseDown (const juce::MouseEvent&) override;
    void drawOutputMeter (juce::Graphics&);
    void repaintMeter();
    static juce::Colour meterColour (float db);

    const juce::Rectangle<int> meterArea { 740, 12, 176, 58 };
    float meterL = 0.0f, meterR = 0.0f;
    int clipHold = 0;

    NeonLookAndFeel lnf;
    juce::Image brandLogo;
    VoxSyncProcessor& proc;
    VoxScreen screen;
    DragTile dragTile;
    juce::TextButton captureButton { "CAPTURAR" }, alignButton { "ALINEAR" }, clearButton { "BORRAR" }, loadButton { "CARGAR" };
    std::unique_ptr<juce::FileChooser> chooser;
    bool dragHover = false;
    UndoButton undoButton { false }, redoButton { true };
    TrackList trackList;
    bool screenWasHidden = false, tooltipGuideRole = false;
    juce::TextButton tracksButton { "PISTAS" };
public:
    /** The playlist of every track with LACH Background (over the screen). */
    void showTrackList (bool show);
private:
    bool keyPressed (const juce::KeyPress&) override;
    juce::String loadError;
    int loadErrorTicks = 0;
    juce::ToggleButton listen { "ESCUCHAR ALINEADA" };
    juce::TextButton roleDub { "DOBLE" }, roleGuide { juce::String::fromUTF8 ("GUÍA") };
    juce::TextButton modeVoice { "VOZ" }, modeSoft { "SUAVE" };   // ESTIRADO
    juce::RangedAudioParameter* roleParameter = nullptr;
    bool shownGuideRole = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> listenAtt;
    LabelledKnob strength, flex, output;
    lach::HelpHotspot help; // click the plugin's name: what every control does
    juce::TooltipWindow tooltips { this, 600 };

    float guideLed = 0.0f, dubLed = 0.0f;
    int ticks = 0;
    juce::String shownStatus;
    VoxSyncProcessor::Stage shownStage = VoxSyncProcessor::Stage::empty;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoxSyncEditor)
};
