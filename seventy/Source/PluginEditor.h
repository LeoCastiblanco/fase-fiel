#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "SeventyLook.h"
#include "LachHelp.h"

/** A console knob with its name below. Can be re-pointed at another parameter (the sound panel follows the selected track). */
struct Knob : public juce::Component
{
    Knob (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& title);
    void attach (const juce::String& id);
    void resized() override;
    void paint (juce::Graphics&) override;
    juce::AudioProcessorValueTreeState& s;
    juce::Slider slider;
    juce::String title;
    float knobSize = 46.0f;
    bool darkPanel = false;
    bool showValue = false;   // writes the value next to the name (SWING: "GLOBAL" / "58 %")
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
};

/** Vintage needle meter: VU (level) or GR (how much the compressor pulls down). */
class VuMeter : public juce::Component
{
public:
    VuMeter (juce::String label, juce::String sub, bool gr);
    void setDb (float db);     // VU: level in dBFS (0 VU = -16 dBFS); GR: dB of reduction
    void paint (juce::Graphics&) override;
private:
    juce::String label, sub;
    bool gr;
    float needle = 0.0f, target = 0.0f;
};

/** CUARTO: a minimal room in perspective; the back wall moves away as TAMAÑO goes up. */
class RoomView : public juce::Component
{
public:
    explicit RoomView (SeventyProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    bool refresh();
    void setPrefix (const juce::String& p) { prefix = p; shown = -1.0f; refresh(); }
private:
    SeventyProcessor& proc;
    juce::String prefix;
    float shown = -1.0f;
};

/** The sequencer: 8 tracks x 16 steps (pages for longer tracks). */
class SeqGrid : public juce::Component, public juce::FileDragAndDropTarget
{
public:
    explicit SeqGrid (SeventyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    bool refresh();

    int selectedTrack = 1, selectedStep = -1, page = 0;
    std::function<void()> onSelectionChanged;

    static constexpr int rowH = 34, nameX = 20, msX = 165, stepsX = 216, stepsW = 922, lenX = 1145;
private:
    juce::Rectangle<float> cellRect (int row, int col) const;
    int rowAt (int y) const { return juce::jlimit (0, seventy::numTracks - 1, y / rowH); }
    int colAt (int x) const;
    void stepMenu (int track, int step);
    void lengthMenu (int track);
    SeventyProcessor& proc;
    int dragTrack = -1, dragStep = -1, dragStartVel = 0;
    bool dragWasOn = false, dragMoved = false;
    juce::uint32 shownHash = 0;
};

/** Selected sound: knobs, COLOR / CARGAR SAMPLE / REPARTIR, the sample view and the selected step. */
class SoundPanel : public juce::Component
{
public:
    SoundPanel (SeventyProcessor&, SeqGrid&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void trackChanged();
    bool refresh();
private:
    void layoutStepBar();
    void showRepartir();
    void loadSample();
    juce::Rectangle<int> waveRect() const;
    bool hasSample() const;
    SeventyProcessor& proc;
    SeqGrid& grid;
    juce::TextButton colour { "COLOR" }, load { "CARGAR SAMPLE" }, spread { "REPARTIR" };
    juce::TextButton srcSynth { "SINTE" }, srcSample { "SAMPLE" }, srcBoth { "LOS DOS" }, reverse { "INVERTIR" }, remove { juce::String::fromUTF8 ("✕ QUITAR") };
    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::TextButton> stepChips;
    juce::Label stepLabel;
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<float> overview;
    juce::String shownSample;
    int dragMarker = -1, shownTrack = -1;
    juce::uint32 shownStepHash = 0xffffffff;
    bool shownHasSample = false;
};

class OutputMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit OutputMeter (SeventyProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    bool refresh();
private:
    SeventyProcessor& proc;
    float shown[2] { -1.0f, -1.0f };
    bool shownClip = false;
};

class ArrowButton : public juce::TextButton
{
public:
    explicit ArrowButton (bool isRedo) : redo (isRedo) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    bool redo;
};

/** Drag-the-value box in the header (SWING, TEMPO). */
class ValueBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    ValueBox (juce::RangedAudioParameter&, juce::String caption, std::function<juce::String (float)> format);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<juce::String()> overrideText;   // e.g. "98 BPM · sigue al DAW"
    bool refresh();
private:
    juce::RangedAudioParameter& param;
    juce::ParameterAttachment att;
    juce::String caption, shownText;
    std::function<juce::String (float)> format;
    float value = 0.0f, startValue = 0.0f;
};

/** Drag the pattern into the DAW as a MIDI clip. */
class MidiDrag : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit MidiDrag (SeventyProcessor& p);
    void paint (juce::Graphics&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
private:
    SeventyProcessor& proc;
    bool dragging = false;
};

//==============================================================================
class MainPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    static constexpr int W = 1280, H = 740;
    explicit MainPanel (SeventyProcessor&);
    ~MainPanel() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void refreshNow() { timerCallback(); }
    void mouseDown (const juce::MouseEvent&) override;
    std::function<void (int percent)> onSizeChosen;
    SeqGrid& getGrid() { return grid; }
private:
    void timerCallback() override;
    void patternMenu (int p);
    void fillMenu();
    /** Points the effect knobs and meters at one sound or at MASTER. */
    void setFxTarget (bool master);
    int fxStrip() const { return fxMaster ? SeventyProcessor::masterStrip : grid.selectedTrack; }
    SeventyProcessor& proc;
    juce::Image logo, woodL, woodR, grain;
    ArrowButton undoButton { false }, redoButton { true };
    juce::ComboBox kitBox, sizeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> kitAtt;
    juce::TextButton play;
    ValueBox tempo, swing;
    OutputMeter meter;
    lach::HelpHotspot help;
    juce::OwnedArray<juce::TextButton> patterns, slots, pages;
    MidiDrag midiDrag;
    SeqGrid grid;
    SoundPanel sound;
    juce::OwnedArray<Knob> fxKnobs;
    juce::TextButton crush { "APLASTAR" };
    juce::TextButton fxTrack, fxMasterButton { "MASTER (TODO)" };
    bool fxMaster = false;
    int fxShownTrack = -1;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> crushAtt;
    VuMeter vuTape { "VU", "NIVEL DE CINTA", false }, vuComp { "GR", juce::String::fromUTF8 ("REDUCCIÓN DE GANANCIA"), true }, vuDelay { "VU", "SALIDA DEL ECO", false };
    RoomView roomView;
    int clipPattern = -1, clipSlot = -1;
    juce::TooltipWindow tooltips { this, 700 };
};

class SeventyEditor : public juce::AudioProcessorEditor
{
public:
    explicit SeventyEditor (SeventyProcessor&);
    ~SeventyEditor() override;
    void resized() override;
    MainPanel& getPanel() { return panel; }
private:
    SeventyProcessor& proc;
    SeventyLook lookAndFeel;
    MainPanel panel;
};
