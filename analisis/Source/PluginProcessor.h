#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Analyzer.h"

/** LACH P.I Análisis: loads another plugin inside, plays it live in the track, and measures it
    with test signals on a second (hidden) copy of it, so the music never stops. */
class PiProcessor : public juce::AudioProcessor,
                    private juce::AudioProcessorListener,
                    private juce::Timer
{
public:
    PiProcessor();
    ~PiProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    // The plugin under test (message thread only).
    juce::String loadPlugin (const juce::File&);
    juce::String loadPlugin (const juce::PluginDescription&, const juce::MemoryBlock* state = nullptr);
    void unloadPlugin();
    bool hasPlugin() const { return live != nullptr || testName.isNotEmpty(); }
    juce::AudioPluginInstance* getPlugin() const { return live.get(); }
    juce::String getPluginName() const { return live != nullptr ? desc.name : testName; }
    juce::String getPluginInfo() const;

    /** Plugin files found in the usual folders (VST3 and, on Mac, AU). */
    static juce::Array<juce::File> findPluginFiles();

    /** Called just before the plugin is removed or replaced (the editor closes its window). */
    std::function<void()> onPluginChanging;

    //==========================================================================
    void requestAnalysis (bool quick = false);
    bool isAnalysing() const { return busy.load(); }
    int getResultGeneration() const { return resultGeneration.load(); }
    AnalysisResult getResult() const;
    void setResultForTests (const AnalysisResult&, const juce::String& pluginName);

    //==========================================================================
    float getPeak (int ch) const { return peak[ch].load(); }
    bool hasClipped() const { return clipped.load(); }
    void resetClip() { clipped = false; }
    float getLiveCpu() const { return liveCpu.load(); }

    /** Undo / redo (buttons at the top): test level, switches, loading and removing plugins. */
    juce::UndoManager undoManager { 30000, 50 };
    juce::String loadPluginUndoable (const juce::File&);
    void removePluginUndoable();

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    bool describeFile (const juce::File&, juce::PluginDescription&);
    struct PluginSwap;
    juce::String lastLoadError;

    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override;
    void audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails&) override;
    void timerCallback() override;

    std::unique_ptr<juce::AudioPluginInstance> createInstance (const juce::PluginDescription&, juce::String& error);
    static void makeStereo (juce::AudioProcessor&);

    juce::AudioPluginFormatManager formats;
    juce::PluginDescription desc;
    juce::String testName;
    std::unique_ptr<juce::AudioPluginInstance> live, tester;
    juce::CriticalSection liveLock;
    juce::AudioBuffer<float> scratch;
    double currentRate = 48000.0;
    int currentBlock = 512;

    // Background analysis on the hidden copy.
    struct Worker : public juce::Thread
    {
        explicit Worker (PiProcessor& o) : juce::Thread ("LACH P.I Analisis"), owner (o) {}
        void run() override;
        PiProcessor& owner;
        juce::WaitableEvent go;
    };
    Worker worker { *this };
    Analyzer::Settings jobSettings;
    std::atomic<bool> busy { false }, cancel { false }, pending { false };
    std::atomic<bool> dirty { false };
    double lastChangeMs = 0.0;
    bool changedSinceJob = false, needFull = false;
    mutable juce::CriticalSection resultLock;
    AnalysisResult result;
    std::atomic<int> resultGeneration { 0 };

    std::atomic<float> peak[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };
    std::atomic<float> liveCpu { 0.0f };
    std::atomic<float>* listenParam = nullptr;
    std::atomic<float>* autoParam = nullptr;
    std::atomic<float>* levelParam = nullptr;
    std::atomic<float>* clickParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PiProcessor)
};
