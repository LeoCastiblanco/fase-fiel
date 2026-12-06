#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const char* const paramIds[] = { "umbral", "antes", "cola", "unir", "fuga", "resp" };

    juce::String overridesToString (const std::vector<CleanEngine::Override>& v)
    {
        juce::StringArray parts;
        for (const auto& o : v)
            parts.add (juce::String (o.start, 4) + ":" + juce::String (o.end, 4) + ":" + (o.keep ? "1" : "0"));
        return parts.joinIntoString (";");
    }

    std::vector<CleanEngine::Override> overridesFromString (const juce::String& s)
    {
        std::vector<CleanEngine::Override> v;
        for (const auto& p : juce::StringArray::fromTokens (s, ";", {}))
        {
            auto f = juce::StringArray::fromTokens (p, ":", {});
            if (f.size() != 3) continue;
            v.push_back ({ f[0].getDoubleValue(), f[1].getDoubleValue(), f[2] == "1" });
        }
        return v;
    }
}

CleanProcessor::CleanProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LACHClean", createLayout())
{
    formats.registerBasicFormats();
    for (auto* id : paramIds)
    {
        apvts.addParameterListener (id, this);
        if (auto* p = apvts.getParameter (id)) p->addListener (this);
    }
}

CleanProcessor::~CleanProcessor()
{
    *alive = false;
    for (auto* id : paramIds)
        if (auto* p = apvts.getParameter (id)) p->removeListener (this);
    pool.removeAllJobs (true, 10000);
    if (exportThread) exportThread->stopThread (10000);
    if (previewThread) previewThread->stopThread (5000);
    cancelPendingUpdate();
}

juce::AudioProcessorValueTreeState::ParameterLayout CleanProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    auto ms = [] (float v, int) { return juce::String (juce::roundToInt (v)) + " ms"; };
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> v;
    v.push_back (std::make_unique<P> (juce::ParameterID { "umbral", 1 }, "Umbral", R (-20.0f, 20.0f, 0.5f), 0.0f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float x, int) { return (x > 0 ? "+" : "") + juce::String (x, 1) + " dB"; })));
    v.push_back (std::make_unique<P> (juce::ParameterID { "antes", 1 }, "Antes", R (0.0f, 300.0f, 1.0f, 0.6f), 40.0f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    v.push_back (std::make_unique<P> (juce::ParameterID { "cola", 1 }, "Cola", R (0.0f, 1500.0f, 1.0f, 0.5f), 150.0f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    v.push_back (std::make_unique<P> (juce::ParameterID { "unir", 1 }, "Unir", R (0.0f, 2000.0f, 1.0f, 0.5f), 350.0f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (ms)));
    v.push_back (std::make_unique<P> (juce::ParameterID { "fuga", 1 }, "Fuga", R (0.0f, 100.0f, 1.0f), 50.0f,
                                      juce::AudioParameterFloatAttributes().withStringFromValueFunction (
                                          [] (float x, int) { return x < 0.5f ? juce::String ("APAGADO") : juce::String (juce::roundToInt (x)) + " %"; })));
    v.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "resp", 1 }, "Respiraciones",
                                                               juce::StringArray { "MANTENER", "BAJAR", "QUITAR" }, 0));
    return { v.begin(), v.end() };
}

CleanEngine::Settings CleanProcessor::currentSettings() const
{
    CleanEngine::Settings s;
    s.thresholdDb = apvts.getRawParameterValue ("umbral")->load();
    s.preMs = apvts.getRawParameterValue ("antes")->load();
    s.tailMs = apvts.getRawParameterValue ("cola")->load();
    s.joinMs = apvts.getRawParameterValue ("unir")->load();
    s.bleed = apvts.getRawParameterValue ("fuga")->load() / 100.0f;
    s.breaths = juce::roundToInt (apvts.getRawParameterValue ("resp")->load());
    return s;
}

//==============================================================================
void CleanProcessor::prepareToPlay (double sampleRate, int)
{
    currentRate = sampleRate > 0.0 ? sampleRate : 44100.0;
}

bool CleanProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return l.getMainInputChannelSet() == out;
}

void CleanProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = buffer.getNumChannels();

    bool hostPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition()) hostPlaying = pos->getIsPlaying();

    // The track's own audio passes untouched. The preview (Cmd + click) plays on top, only
    // while the song is stopped.
    if (previewOn.load())
    {
        const juce::SpinLock::ScopedTryLockType l (previewLock);
        if (l.isLocked() && previewBuf != nullptr && ! hostPlaying)
        {
            auto pos = previewPos.load();
            const auto len = (juce::int64) previewBuf->getNumSamples();
            const double step = previewRate / currentRate;
            for (int i = 0; i < n; ++i)
            {
                const auto idx = (juce::int64) ((double) pos + i * step);
                if (idx >= len) { previewOn = false; break; }
                for (int c = 0; c < numCh; ++c)
                    buffer.addSample (c, i, previewBuf->getSample (juce::jmin (c, previewBuf->getNumChannels() - 1), (int) idx));
            }
            previewPos = pos + (juce::int64) std::lround (n * step);
        }
        else if (hostPlaying)
            previewOn = false;
    }

    for (int c = 0; c < 2; ++c)
    {
        const float pk = buffer.getMagnitude (juce::jmin (c, numCh - 1), 0, n);
        if (pk > 1.0f) clipped = true;
        const float prev = outMeter[c].load();
        outMeter[c] = juce::jmax (pk, prev * 0.85f);
    }
}

//==============================================================================
bool CleanProcessor::isAudioFile (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("wav;aif;aiff;flac;mp3;m4a;caf;ogg");
}

CleanProcessor::Track* CleanProcessor::findTrack (int uid)
{
    for (auto& t : tracks) if (t->uid == uid) return t.get();
    return nullptr;
}

void CleanProcessor::addFiles (const juce::StringArray& paths)
{
    for (const auto& path : paths)
    {
        const juce::File f (path);
        if (! isAudioFile (path) || ! f.existsAsFile()) continue;
        bool already = false;
        for (auto& t : tracks) already = already || t->file == f;
        if (already) continue;
        auto t = std::make_unique<Track>();
        t->uid = nextUid++;
        t->file = f;
        t->name = f.getFileNameWithoutExtension();
        const int uid = t->uid;
        tracks.push_back (std::move (t));
        analyseTrack (uid);
    }
    exportCurrent = false;
    ++generation;
}

void CleanProcessor::analyseTrack (int uid)
{
    auto* t = findTrack (uid);
    if (t == nullptr) return;
    const auto file = t->file;
    auto aliveFlag = alive;
    pool.addJob ([this, uid, file, aliveFlag]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        auto result = std::make_shared<LevelEngine::Analysis>();
        double sr = 0.0;
        juce::int64 len = 0;
        int ch = 0;
        if (reader != nullptr && reader->lengthInSamples > 0 && reader->sampleRate > 0.0)
        {
            sr = reader->sampleRate;
            len = reader->lengthInSamples;
            ch = (int) reader->numChannels;
            std::vector<float> mono ((size_t) len, 0.0f);
            juce::AudioBuffer<float> block (juce::jmax (1, ch), 65536);
            for (juce::int64 pos = 0; pos < len && *aliveFlag;)
            {
                const int count = (int) juce::jmin<juce::int64> (65536, len - pos);
                reader->read (&block, 0, count, pos, true, true);
                const float scale = 1.0f / (float) juce::jmax (1, ch);
                for (int c = 0; c < block.getNumChannels(); ++c)
                {
                    const float* src = block.getReadPointer (c);
                    float* dst = mono.data() + pos;
                    for (int i = 0; i < count; ++i) dst[i] += src[i] * scale;
                }
                pos += count;
            }
            std::atomic<bool> cancel { false };
            if (*aliveFlag) *result = LevelEngine::analyse (mono.data(), len, sr, &cancel);
        }
        if (! *aliveFlag) return;
        juce::MessageManager::callAsync ([this, uid, result, sr, len, ch, aliveFlag]
        {
            if (! *aliveFlag) return;
            auto* tr = findTrack (uid);
            if (tr == nullptr) return;
            tr->sampleRate = sr;
            tr->length = len;
            tr->channels = ch;
            tr->failed = result->loud.empty();
            tr->analysis = std::move (*result);
            tr->analysed = true;
            recompute();
        });
    });
}

void CleanProcessor::removeTrack (int index)
{
    if (index < 0 || index >= (int) tracks.size()) return;
    tracks.erase (tracks.begin() + index);
    recompute();
}

void CleanProcessor::clearAll()
{
    stopPreview();
    pool.removeAllJobs (true, 0);
    tracks.clear();
    undoStack.clear();
    redoStack.clear();
    exportCurrent = false;
    ++generation;
}

bool CleanProcessor::isAnalysing() const noexcept
{
    for (auto& t : tracks) if (! t->analysed) return true;
    return false;
}

double CleanProcessor::getLongestSeconds() const noexcept
{
    double s = 0.0;
    for (auto& t : tracks) s = juce::jmax (s, t->seconds());
    return s;
}

void CleanProcessor::recompute()
{
    cancelPendingUpdate();
    std::vector<CleanEngine::TrackInput> in;
    std::vector<Track*> which;
    for (auto& t : tracks)
        if (t->analysed && ! t->failed)
        {
            in.push_back ({ &t->analysis, &t->overrides });
            which.push_back (t.get());
        }
    auto results = CleanEngine::compute (in, currentSettings());
    for (size_t i = 0; i < which.size(); ++i) which[i]->result = std::move (results[i]);
    exportCurrent = false;
    ++generation;
}

void CleanProcessor::handleAsyncUpdate() { recompute(); }

void CleanProcessor::parameterChanged (const juce::String&, float)
{
    if (! restoring) triggerAsyncUpdate();
}

void CleanProcessor::parameterGestureChanged (int, bool starting)
{
    if (starting && ! restoring && juce::MessageManager::existsAndIsCurrentThread()) beginEdit();
}

//==============================================================================
int CleanProcessor::addOverride (int track, double start, double end, bool keep)
{
    if (track < 0 || track >= (int) tracks.size()) return -1;
    if (end < start) std::swap (start, end);
    auto& v = tracks[(size_t) track]->overrides;
    v.push_back ({ juce::jmax (0.0, start), end, keep });
    recompute();
    return (int) v.size() - 1;
}

void CleanProcessor::updateOverride (int track, int index, double start, double end, bool keep)
{
    if (track < 0 || track >= (int) tracks.size()) return;
    auto& v = tracks[(size_t) track]->overrides;
    if (index < 0 || index >= (int) v.size()) return;
    if (end < start) std::swap (start, end);
    v[(size_t) index] = { juce::jmax (0.0, start), end, keep };
    recompute();
}

bool CleanProcessor::removeOverridesAt (int track, double seconds)
{
    if (track < 0 || track >= (int) tracks.size()) return false;
    auto& v = tracks[(size_t) track]->overrides;
    const auto before = v.size();
    v.erase (std::remove_if (v.begin(), v.end(), [seconds] (const CleanEngine::Override& o)
                             { return seconds >= o.start && seconds < o.end; }), v.end());
    if (v.size() == before) return false;
    recompute();
    return true;
}

void CleanProcessor::toggleRunAt (int track, double seconds)
{
    if (track < 0 || track >= (int) tracks.size()) return;
    auto& t = *tracks[(size_t) track];
    if (t.result.gain.empty()) return;
    const double fs = t.frameSeconds();
    int s = 0, e = 0;
    CleanEngine::runAround (t.result, (int) std::floor (seconds / fs), s, e);
    const bool on = t.result.gain[(size_t) juce::jlimit (0, (int) t.result.gain.size() - 1, s)] > 0.0f;
    t.overrides.push_back ({ s * fs, e * fs, ! on });
    recompute();
}

//==============================================================================
CleanProcessor::UndoState CleanProcessor::snapshot() const
{
    UndoState u;
    for (int i = 0; i < numParams; ++i) u.values[i] = apvts.getRawParameterValue (paramIds[i])->load();
    for (auto& t : tracks) u.overrides.push_back ({ t->uid, t->overrides });
    return u;
}

void CleanProcessor::restore (const UndoState& u)
{
    restoring = true;
    for (int i = 0; i < numParams; ++i)
        if (auto* p = apvts.getParameter (paramIds[i]))
            p->setValueNotifyingHost (p->convertTo0to1 (u.values[i]));
    for (auto& [uid, ov] : u.overrides)
        if (auto* t = findTrack (uid)) t->overrides = ov;
    restoring = false;
    recompute();
}

void CleanProcessor::beginEdit()
{
    undoStack.push_back (snapshot());
    if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void CleanProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (snapshot());
    auto u = undoStack.back();
    undoStack.pop_back();
    restore (u);
}

void CleanProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (snapshot());
    auto u = redoStack.back();
    redoStack.pop_back();
    restore (u);
}

//==============================================================================
juce::File CleanProcessor::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Clean");
}

namespace
{
    struct ExportJob
    {
        juce::File source, target;
        std::vector<float> gain;
        int hop = 0;
    };

    /** Writes the source again, multiplied by the gain curve: same length, same rate,
        same channels, 32-bit float, so it lines up exactly with the original. */
    bool writeClean (const ExportJob& j, std::function<bool()> keepGoing, std::function<void (float)> progress)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (j.source));
        if (reader == nullptr || j.hop <= 0) return false;
        const int ch = (int) reader->numChannels;
        const auto len = reader->lengthInSamples;
        j.target.deleteFile();
        std::unique_ptr<juce::OutputStream> os (j.target.createOutputStream());
        if (os == nullptr) return false;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), reader->sampleRate, (unsigned) ch, 32, {}, 0));
        if (w == nullptr) return false;
        os.release();
        juce::AudioBuffer<float> block (ch, 32768);
        for (juce::int64 pos = 0; pos < len;)
        {
            if (! keepGoing()) return false;
            const int count = (int) juce::jmin<juce::int64> (32768, len - pos);
            reader->read (&block, 0, count, pos, true, true);
            for (int i = 0; i < count; ++i)
            {
                const float g = LevelEngine::gainAt (j.gain, j.hop, pos + i);
                if (g == 1.0f) continue;
                for (int c = 0; c < ch; ++c) block.getWritePointer (c)[i] *= g;
            }
            w->writeFromAudioSampleBuffer (block, 0, count);
            pos += count;
            progress ((float) pos / (float) len);
        }
        return true;
    }

    juce::String safeName (const juce::String& s)
    {
        return juce::File::createLegalFileName (s).trim();
    }
}

void CleanProcessor::exportAll()
{
    if (exporting.load() || tracks.empty() || isAnalysing()) return;
    exportFolder = dataFolder().getChildFile ("Exportado " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
    exportFolder.createDirectory();
    auto jobs = std::make_shared<std::vector<std::pair<int, ExportJob>>>();
    for (auto& t : tracks)
    {
        if (t->failed || t->result.gain.empty()) continue;
        ExportJob j;
        j.source = t->file;
        j.target = exportFolder.getChildFile (safeName (t->name) + " (Clean).wav");
        j.gain = t->result.gain;
        j.hop = t->analysis.hop;
        jobs->push_back ({ t->uid, std::move (j) });
    }
    exporting = true;
    exportProgress = 0.0f;
    if (exportThread) exportThread->stopThread (10000);
    const int gen = generation;
    auto aliveFlag = alive;
    struct T : juce::Thread
    {
        explicit T (std::function<void (juce::Thread&)> f) : Thread ("LACH Clean export"), fn (std::move (f)) {}
        void run() override { fn (*this); }
        std::function<void (juce::Thread&)> fn;
    };
    exportThread = std::make_unique<T> ([this, jobs, gen, aliveFlag] (juce::Thread& th)
    {
        auto done = std::make_shared<std::vector<std::pair<int, juce::File>>>();
        const float total = (float) juce::jmax ((size_t) 1, jobs->size());
        for (size_t i = 0; i < jobs->size(); ++i)
        {
            auto& [uid, j] = (*jobs)[i];
            const bool ok = writeClean (j, [&th, aliveFlag] { return ! th.threadShouldExit() && aliveFlag->load(); },
                                        [this, i, total] (float p) { exportProgress = ((float) i + p) / total; });
            if (ok) done->push_back ({ uid, j.target });
            if (th.threadShouldExit() || ! *aliveFlag) return;
        }
        juce::MessageManager::callAsync ([this, done, gen, aliveFlag]
        {
            if (! *aliveFlag) return;
            for (auto& [uid, f] : *done)
                if (auto* t = findTrack (uid)) t->exported = f;
            exporting = false;
            exportCurrent = (gen == generation);
            ++generation;
        });
    });
    exportThread->startThread();
}

juce::StringArray CleanProcessor::getExportedFiles() const
{
    juce::StringArray s;
    if (! exportCurrent) return s;
    for (auto& t : tracks)
        if (t->exported.existsAsFile()) s.add (t->exported.getFullPathName());
    return s;
}

//==============================================================================
void CleanProcessor::startPreview (double seconds)
{
    stopPreview();
    if (tracks.empty()) return;
    struct Src { juce::File file; std::vector<float> gain; int hop = 0; };
    auto srcs = std::make_shared<std::vector<Src>>();
    for (auto& t : tracks)
        if (! t->failed && ! t->result.gain.empty()) srcs->push_back ({ t->file, t->result.gain, t->analysis.hop });
    if (srcs->empty()) return;
    previewLoading = true;
    const double rate = currentRate;
    auto aliveFlag = alive;
    struct T : juce::Thread
    {
        explicit T (std::function<void (juce::Thread&)> f) : Thread ("LACH Clean preview"), fn (std::move (f)) {}
        void run() override { fn (*this); }
        std::function<void (juce::Thread&)> fn;
    };
    previewThread = std::make_unique<T> ([this, srcs, seconds, rate, aliveFlag] (juce::Thread& th)
    {
        constexpr double windowSeconds = 30.0;
        auto mix = std::make_unique<juce::AudioBuffer<float>>();
        double mixRate = 0.0;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (auto& s : *srcs)
        {
            if (th.threadShouldExit()) return;
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (s.file));
            if (r == nullptr) continue;
            if (mixRate == 0.0)
            {
                mixRate = r->sampleRate;
                mix->setSize (2, (int) (windowSeconds * mixRate));
                mix->clear();
            }
            const auto start = (juce::int64) (seconds * r->sampleRate);
            const int count = (int) juce::jmin<juce::int64> (mix->getNumSamples(), r->lengthInSamples - start);
            if (count <= 0) continue;
            juce::AudioBuffer<float> b ((int) r->numChannels, count);
            r->read (&b, 0, count, start, true, true);
            const double ratio = r->sampleRate / mixRate; // simple, enough for listening
            for (int i = 0; i < mix->getNumSamples(); ++i)
            {
                const int si = (int) (i * ratio);
                if (si >= count) break;
                const float g = LevelEngine::gainAt (s.gain, s.hop, start + si);
                if (g <= 0.0f) continue;
                for (int c = 0; c < 2; ++c)
                    mix->addSample (c, i, b.getSample (juce::jmin (c, b.getNumChannels() - 1), si) * g);
            }
        }
        if (mixRate == 0.0 || ! *aliveFlag) { previewLoading = false; return; }
        {
            const juce::SpinLock::ScopedLockType l (previewLock);
            previewBuf = std::move (mix);
            previewRate = mixRate;
            previewStartSeconds = seconds;
            previewPos = 0;
        }
        juce::ignoreUnused (rate);
        previewOn = true;
        previewLoading = false;
    });
    previewThread->startThread();
}

void CleanProcessor::stopPreview()
{
    previewOn = false;
    if (previewThread) previewThread->stopThread (3000);
    previewLoading = false;
}

double CleanProcessor::getPreviewSeconds() const noexcept
{
    if (! previewOn.load() || previewRate <= 0.0) return -1.0;
    return previewStartSeconds + (double) previewPos.load() / previewRate;
}

//==============================================================================
void CleanProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        for (auto& t : tracks)
        {
            auto* e = xml->createNewChildElement ("CleanTrack");
            e->setAttribute ("file", t->file.getFullPathName());
            e->setAttribute ("overrides", overridesToString (t->overrides));
            if (t->analysed && ! t->failed)
            {
                e->setAttribute ("rate", t->sampleRate);
                e->setAttribute ("length", juce::String (t->length));
                e->setAttribute ("channels", t->channels);
                e->addTextElement (t->analysis.toMemory().toBase64Encoding());
            }
        }
        copyXmlToBinary (*xml, dest);
    }
}

void CleanProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    std::vector<std::unique_ptr<Track>> restored;
    for (auto* e : xml->getChildWithTagNameIterator ("CleanTrack"))
    {
        auto t = std::make_unique<Track>();
        t->uid = nextUid++;
        t->file = juce::File (e->getStringAttribute ("file"));
        t->name = t->file.getFileNameWithoutExtension();
        t->overrides = overridesFromString (e->getStringAttribute ("overrides"));
        const auto text = e->getAllSubText().trim();
        if (text.isNotEmpty())
        {
            juce::MemoryBlock mb;
            if (mb.fromBase64Encoding (text))
            {
                t->analysis = LevelEngine::Analysis::fromMemory (mb);
                t->sampleRate = e->getDoubleAttribute ("rate");
                t->length = e->getStringAttribute ("length").getLargeIntValue();
                t->channels = e->getIntAttribute ("channels");
                t->analysed = ! t->analysis.loud.empty();
            }
        }
        restored.push_back (std::move (t));
    }
    // Remove our children before handing the parameters back.
    xml->deleteAllChildElementsWithTagName ("CleanTrack");
    restoring = true;
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    restoring = false;

    pool.removeAllJobs (true, 2000);
    tracks = std::move (restored);
    for (auto& t : tracks)
        if (! t->analysed) analyseTrack (t->uid);
    undoStack.clear();
    redoStack.clear();
    recompute();
}

juce::AudioProcessorEditor* CleanProcessor::createEditor() { return new CleanEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new CleanProcessor(); }
