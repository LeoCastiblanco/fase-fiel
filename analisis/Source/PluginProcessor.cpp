#include "PluginProcessor.h"
#include "PluginEditor.h"

PiProcessor::PiProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LachPI", createLayout())
{
    formats.addDefaultFormats();
    listenParam = apvts.getRawParameterValue ("escuchar");
    autoParam = apvts.getRawParameterValue ("auto");
    levelParam = apvts.getRawParameterValue ("nivel");
    clickParam = apvts.getRawParameterValue ("clic");
    worker.startThread (juce::Thread::Priority::low);
    startTimerHz (60);
}

PiProcessor::~PiProcessor()
{
    stopTimer();
    cancel = true;
    worker.signalThreadShouldExit();
    worker.go.signal();
    worker.stopThread (4000);
    if (live != nullptr) live->removeListener (this);
    tester.reset();
    live.reset();
}

juce::AudioProcessorValueTreeState::ParameterLayout PiProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "escuchar", 1 }, "Escuchar plugin", true));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "auto", 1 }, "Auto", true));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "nivel", 1 }, "Nivel de prueba",
                                                         juce::NormalisableRange<float> (-36.0f, 0.0f, 1.0f), -12.0f,
                                                         juce::AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { "clic", 1 }, juce::String::fromUTF8 ("Medir con clic"), false));
    return l;
}

bool PiProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

//==============================================================================
void PiProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate;
    currentBlock = juce::jmax (32, samplesPerBlock);
    const juce::ScopedLock sl (liveLock);
    scratch.setSize (16, currentBlock * 2);
    if (live != nullptr)
    {
        live->setRateAndBufferSizeDetails (currentRate, currentBlock);
        live->prepareToPlay (currentRate, currentBlock);
    }
}

void PiProcessor::releaseResources()
{
    const juce::ScopedLock sl (liveLock);
    if (live != nullptr) live->releaseResources();
}

void PiProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int ours = buffer.getNumChannels();

    {
        const juce::ScopedTryLock sl (liveLock);
        if (sl.isLocked() && live != nullptr && listenParam->load() > 0.5f)
        {
            const int need = juce::jmax (live->getTotalNumInputChannels(), live->getTotalNumOutputChannels(), 2);
            if (need <= scratch.getNumChannels() && n <= scratch.getNumSamples())
            {
                for (int c = 0; c < need; ++c)
                {
                    if (c < ours) scratch.copyFrom (c, 0, buffer, c, 0, n);
                    else if (c < 2 && ours == 1) scratch.copyFrom (c, 0, buffer, 0, 0, n);
                    else scratch.clear (c, 0, n);
                }
                juce::AudioBuffer<float> view (scratch.getArrayOfWritePointers(), need, n);
                live->setPlayHead (getPlayHead());
                const auto t0 = juce::Time::getHighResolutionTicks();
                live->processBlock (view, midi);
                const double secs = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
                const float pct = (float) (100.0 * secs * currentRate / juce::jmax (1, n));
                liveCpu = liveCpu.load() * 0.95f + pct * 0.05f;
                const int outs = juce::jmax (1, live->getTotalNumOutputChannels());
                for (int c = 0; c < ours; ++c)
                    buffer.copyFrom (c, 0, scratch, juce::jmin (c, outs - 1), 0, n);
            }
        }
    }

    for (int c = 0; c < juce::jmin (2, ours); ++c)
    {
        const float m = buffer.getMagnitude (c, 0, n);
        if (m > 1.0f) clipped = true;
        peak[c] = juce::jmax (m, peak[c].load() * 0.92f);
    }
    if (ours == 1) peak[1] = peak[0].load();
}

//==============================================================================
void PiProcessor::makeStereo (juce::AudioProcessor& p)
{
    p.enableAllBuses();
    auto layout = p.getBusesLayout();
    if (! layout.inputBuses.isEmpty()) layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (! layout.outputBuses.isEmpty()) layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
    if (! p.setBusesLayout (layout))
    {
        // Try mono in / stereo out, then leave the plugin's own choice.
        auto mono = layout;
        if (! mono.inputBuses.isEmpty()) mono.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
        p.setBusesLayout (mono);
    }
}

std::unique_ptr<juce::AudioPluginInstance> PiProcessor::createInstance (const juce::PluginDescription& d, juce::String& error)
{
    auto inst = formats.createPluginInstance (d, currentRate, currentBlock, error);
    if (inst != nullptr) makeStereo (*inst);
    return inst;
}

bool PiProcessor::describeFile (const juce::File& file, juce::PluginDescription& d)
{
    juce::OwnedArray<juce::PluginDescription> found;
    for (auto* f : formats.getFormats())
        if (f->fileMightContainThisPluginType (file.getFullPathName()))
            f->findAllTypesForFile (found, file.getFullPathName());
    if (found.isEmpty()) return false;
    d = *found[0];
    return true;
}

juce::String PiProcessor::loadPlugin (const juce::File& file)
{
    juce::PluginDescription d;
    if (! describeFile (file, d))
        return juce::String::fromUTF8 ("No pude abrir ") + file.getFileName() + juce::String::fromUTF8 (" como plugin.");
    return loadPlugin (d);
}

//==============================================================================
/** Swapping the plugin under test, as one undo step. Each side remembers the plugin's
    settings at the moment you left it, so undo/redo bring it back exactly as it was. */
struct PiProcessor::PluginSwap : public juce::UndoableAction
{
    struct Side { bool has = false; juce::PluginDescription desc; juce::MemoryBlock state; };
    PluginSwap (PiProcessor& o, Side from, Side to) : p (o), before (std::move (from)), after (std::move (to)) {}

    static Side current (PiProcessor& p)
    {
        Side s;
        if (p.live != nullptr) { s.has = true; s.desc = p.desc; p.live->getStateInformation (s.state); }
        return s;
    }
    bool apply (Side& leaving, const Side& target)
    {
        leaving = current (p);
        if (! target.has) { p.unloadPlugin(); return true; }
        p.lastLoadError = p.loadPlugin (target.desc, target.state.getSize() > 0 ? &target.state : nullptr);
        return p.lastLoadError.isEmpty();
    }
    bool perform() override { return apply (before, after); }
    bool undo() override    { return apply (after, before); }
    int getSizeInUnits() override { return 100 + (int) (before.state.getSize() + after.state.getSize()) / 64; }

    PiProcessor& p;
    Side before, after;
};

juce::String PiProcessor::loadPluginUndoable (const juce::File& file)
{
    PluginSwap::Side to;
    if (! describeFile (file, to.desc))
        return juce::String::fromUTF8 ("No pude abrir ") + file.getFileName() + juce::String::fromUTF8 (" como plugin.");
    if (to.desc.name.startsWithIgnoreCase ("LACH P.I"))
        return juce::String::fromUTF8 ("No puedo analizarme a mí mismo.");
    to.has = true;
    lastLoadError = {};
    undoManager.beginNewTransaction ("Cargar plugin");
    undoManager.perform (new PluginSwap (*this, PluginSwap::current (*this), to));
    return lastLoadError;
}

void PiProcessor::removePluginUndoable()
{
    if (live == nullptr) return;
    undoManager.beginNewTransaction ("Quitar plugin");
    undoManager.perform (new PluginSwap (*this, PluginSwap::current (*this), {}));
}

juce::String PiProcessor::loadPlugin (const juce::PluginDescription& d, const juce::MemoryBlock* state)
{
    if (d.name.startsWithIgnoreCase ("LACH P.I"))
        return juce::String::fromUTF8 ("No puedo analizarme a mí mismo.");

    juce::String error;
    auto inst = createInstance (d, error);
    if (inst == nullptr)
        return juce::String::fromUTF8 ("No pude cargar ") + d.name + (error.isNotEmpty() ? ": " + error : juce::String());
    if (state != nullptr && state->getSize() > 0)
        inst->setStateInformation (state->getData(), (int) state->getSize());
    inst->setRateAndBufferSizeDetails (currentRate, currentBlock);
    inst->prepareToPlay (currentRate, currentBlock);

    unloadPlugin();
    desc = d;
    inst->addListener (this);
    {
        const juce::ScopedLock sl (liveLock);
        live = std::move (inst);
    }
    setLatencySamples (live->getLatencySamples());
    updateHostDisplay();
    {
        const juce::ScopedLock sl (resultLock);
        result = {};
    }
    ++resultGeneration;
    requestAnalysis();
    return {};
}

void PiProcessor::unloadPlugin()
{
    if (onPluginChanging) onPluginChanging();
    cancel = true;
    while (busy.load()) juce::Thread::sleep (5);
    cancel = false;
    pending = false;
    tester.reset();

    std::unique_ptr<juce::AudioPluginInstance> old;
    {
        const juce::ScopedLock sl (liveLock);
        old = std::move (live);
    }
    if (old != nullptr)
    {
        old->removeListener (this);
        old->releaseResources();
        old.reset();
        desc = {};
        setLatencySamples (0);
        const juce::ScopedLock sl (resultLock);
        result = {};
        ++resultGeneration;
    }
}

juce::String PiProcessor::getPluginInfo() const
{
    if (live == nullptr) return testName.isNotEmpty() ? juce::String::fromUTF8 ("VST3  ·  prueba") : juce::String();
    juce::String s = desc.pluginFormatName;
    const auto dot = juce::String::fromUTF8 ("  ·  ");
    if (desc.manufacturerName.isNotEmpty()) s << dot << desc.manufacturerName;
    if (desc.version.isNotEmpty()) s << dot << "v" << desc.version;
    return s;
}

juce::Array<juce::File> PiProcessor::findPluginFiles()
{
    juce::Array<juce::File> dirs, files;
#if JUCE_MAC
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    dirs.add (juce::File ("/Library/Audio/Plug-Ins/VST3"), home.getChildFile ("Library/Audio/Plug-Ins/VST3"),
              juce::File ("/Library/Audio/Plug-Ins/Components"), home.getChildFile ("Library/Audio/Plug-Ins/Components"));
#elif JUCE_WINDOWS
    dirs.add (juce::File ("C:\\Program Files\\Common Files\\VST3"));
#else
    dirs.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".vst3"), juce::File ("/usr/lib/vst3"));
#endif
    for (auto& d : dirs)
        for (auto& f : d.findChildFiles (juce::File::findFilesAndDirectories, false))
        {
            const auto name = f.getFileName();
            if (name.startsWith (".") || name.startsWithIgnoreCase ("LACH P.I")) continue;
            if (f.hasFileExtension ("vst3") || f.hasFileExtension ("component")) files.add (f);
        }
    return files;
}

//==============================================================================
void PiProcessor::requestAnalysis (bool quick)
{
    if (live == nullptr) return;
    if (busy.load()) { pending = true; return; }
    pending = false;
    dirty = false;

    if (tester == nullptr)
    {
        juce::String error;
        tester = createInstance (desc, error);
        if (tester == nullptr)
        {
            const juce::ScopedLock sl (resultLock);
            result = {};
            result.error = juce::String::fromUTF8 ("No pude crear la copia de prueba: ") + error;
            ++resultGeneration;
            return;
        }
    }
    // The copy gets exactly the same settings as the plugin you are hearing.
    juce::MemoryBlock state;
    live->getStateInformation (state);
    if (state.getSize() > 0) tester->setStateInformation (state.getData(), (int) state.getSize());

    jobSettings.sampleRate = currentRate;
    jobSettings.blockSize = currentBlock;
    jobSettings.testLevelDb = levelParam->load();
    jobSettings.quick = quick;
    jobSettings.click = clickParam->load() > 0.5f;
    busy = true;
    worker.go.signal();
}

void PiProcessor::Worker::run()
{
    while (! threadShouldExit())
    {
        go.wait (-1);
        if (threadShouldExit()) break;
        if (! owner.busy.load() || owner.tester == nullptr) continue;
        auto r = Analyzer::run (*owner.tester, owner.jobSettings, &owner.cancel);
        if (! owner.cancel.load())
        {
            const juce::ScopedLock sl (owner.resultLock);
            if (owner.jobSettings.quick && owner.result.ok)
            {
                // Quick pass: keep the last distortion / CPU numbers until the full pass.
                r.toneHz = owner.result.toneHz;
                r.harmonicsDb = owner.result.harmonicsDb;
                r.thdPercent = owner.result.thdPercent;
                r.gainAtToneDb = owner.result.gainAtToneDb;
                r.cpuPercent = owner.result.cpuPercent;
            }
            owner.result = std::move (r);
            ++owner.resultGeneration;
        }
        owner.busy = false;
    }
}

AnalysisResult PiProcessor::getResult() const
{
    const juce::ScopedLock sl (resultLock);
    return result;
}

void PiProcessor::setResultForTests (const AnalysisResult& r, const juce::String& name)
{
    testName = name;
    const juce::ScopedLock sl (resultLock);
    result = r;
    ++resultGeneration;
}

void PiProcessor::audioProcessorParameterChanged (juce::AudioProcessor*, int, float)
{
    dirty = true;
}

void PiProcessor::audioProcessorChanged (juce::AudioProcessor*, const juce::AudioProcessorListener::ChangeDetails&)
{
    dirty = true;
}

void PiProcessor::timerCallback()
{
    if (live == nullptr) return;
    if (live->getLatencySamples() != getLatencySamples()) setLatencySamples (live->getLatencySamples());

    // While you turn a knob: quick measurements back to back (frequency, phase, bands), so the
    // graph follows you. When you stop for a moment: one full measurement (distortion, CPU too).
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (dirty.exchange (false)) { lastChangeMs = now; changedSinceJob = true; }
    if (busy.load()) return;
    const bool autoOn = autoParam->load() > 0.5f;
    if (pending.load()) { needFull = false; requestAnalysis (false); }
    else if (autoOn && changedSinceJob) { changedSinceJob = false; needFull = true; requestAnalysis (true); }
    else if (autoOn && needFull && now - lastChangeMs > 350.0) { needFull = false; requestAnalysis (false); }
}

//==============================================================================
void PiProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::XmlElement xml ("LACHPIAnalisis");
    xml.addChildElement (state.createXml().release());
    if (live != nullptr)
    {
        auto* p = xml.createNewChildElement ("Plugin");
        p->addChildElement (desc.createXml().release());
        juce::MemoryBlock mb;
        live->getStateInformation (mb);
        p->setAttribute ("state", mb.toBase64Encoding());
    }
    copyXmlToBinary (xml, dest);
}

void PiProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    if (auto* s = xml->getChildByName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*s));

    if (auto* p = xml->getChildByName ("Plugin"))
        if (auto* dx = p->getChildByName ("PLUGIN"))
        {
            juce::PluginDescription d;
            if (d.loadFromXml (*dx))
            {
                auto mb = std::make_shared<juce::MemoryBlock>();
                mb->fromBase64Encoding (p->getStringAttribute ("state"));
                auto doLoad = [this, d, mb] { loadPlugin (d, mb.get()); };
                if (juce::MessageManager::getInstance()->isThisTheMessageThread()) doLoad();
                else juce::MessageManager::callAsync (doLoad);
            }
        }
}

juce::AudioProcessorEditor* PiProcessor::createEditor() { return new PiEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PiProcessor(); }
