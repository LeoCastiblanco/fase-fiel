#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double minCaptureSeconds = 0.5;
    constexpr juce::uint32 exportDelayMs = 1200;

    float peakOf (const float* x, int n)
    {
        float p = 0.0f;
        for (int i = 0; i < n; ++i) p = juce::jmax (p, std::abs (x[i]));
        return p;
    }
}

LevelProcessor::LevelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Voz", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Salida", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PimpMyLevel", createLayout())
{
    amountParam = apvts.getRawParameterValue ("amount");
    levelParam  = apvts.getRawParameterValue ("level");
    breathParam = apvts.getRawParameterValue ("breath");
    listenParam = apvts.getRawParameterValue ("listen");
    for (auto& c : chunks) c.store (nullptr);
    startTimerHz (10);
}

LevelProcessor::~LevelProcessor()
{
    stopTimer();
    cancelBackgroundWork();
}

juce::AudioProcessorValueTreeState::ParameterLayout LevelProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto db = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });
    auto breathDb = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return v <= -60.0f ? String ("MUDO") : (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, String::fromUTF8 ("Cuánto"),
                                                       NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "level", 1 }, "Nivel",
                                                       NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    NormalisableRange<float> br (-60.0f, 6.0f, 0.1f);
    br.setSkewForCentre (-12.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "breath", 1 }, "Respiraciones", br, 0.0f, breathDb));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "listen", 1 }, "Escuchar nivelada", true));
    return layout;
}

bool LevelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

void LevelProcessor::prepareToPlay (double sampleRate, int)
{
    currentRate = sampleRate;
    listenMix.reset (sampleRate, 0.03);
    listenMix.setCurrentAndTargetValue (listenParam->load() > 0.5f ? 1.0f : 0.0f);

    // A curve made at another sample rate no longer lines up with the song.
    if (captureRate > 0.0 && ! juce::approximatelyEqual (captureRate, sampleRate) && stage.load() != Stage::empty)
        clearAll();
}

LevelEngine::Settings LevelProcessor::currentSettings() const
{
    LevelEngine::Settings s;
    s.amount = amountParam->load() / 100.0f;
    s.levelDb = levelParam->load();
    s.breathDb = breathParam->load();
    return s;
}

//==============================================================================
void LevelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    process (buffer, midi);

    // Output meter (after the leveling): what leaves the plugin.
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels());
    for (int c = 0; c < 2; ++c)
    {
        const float p = peakOf (buffer.getReadPointer (juce::jmin (c, numCh - 1)), n);
        outMeter[c] = juce::jmax (p, outMeter[c].load() * 0.88f);
        if (p > 1.0f) clipped = true;
    }
}

void LevelProcessor::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, n);
    const int numCh = juce::jmin (2, numOut);

    bool playing = true;
    juce::int64 pos = freeRunningPos;
    if (auto* ph = getPlayHead())
    {
        if (auto info = ph->getPosition())
        {
            playing = info->getIsPlaying() || info->getIsRecording();
            if (auto t = info->getTimeInSamples())
                pos = *t;
            else if (auto ppq = info->getPpqPosition(); ppq && info->getBpm())
                pos = (juce::int64) std::llround (*ppq * 60.0 / *info->getBpm() * currentRate);
        }
    }
    freeRunningPos = pos + n;
    hostPlaying = playing;
    lastTimelinePos = pos;

    {
        float p = 0.0f;
        for (int c = 0; c < numCh; ++c) p = juce::jmax (p, peakOf (buffer.getReadPointer (c), n));
        inMeter = juce::jmax (p, inMeter.load() * 0.9f);
    }

    // --- Capture.
    auto st = stage.load();
    if (st == Stage::armed && playing && chunks[0].load() != nullptr)
    {
        captureOrigin = pos;
        captureLength = 0;
        captureRate = currentRate;
        capturedChannels = numCh;
        stage = st = Stage::capturing;
    }
    if (st == Stage::capturing)
    {
        if (! playing)
        {
            stopCapture();
        }
        else
        {
            const juce::int64 start = pos - captureOrigin.load();
            const int hop = liveHop.load();
            auto furthest = captureLength.load();
            bool full = false;
            for (int i = 0; i < n; ++i)
            {
                const auto idx = start + i;
                if (idx < 0) continue;
                const auto ci = idx / chunkLength;
                if (ci >= maxChunks) { full = true; break; }
                float* chunk = chunks[(size_t) ci].load();
                if (chunk == nullptr) continue; // not allocated yet (should not happen)
                const auto off = (size_t) (idx % chunkLength);
                const float l = buffer.getSample (0, i);
                const float r = numCh > 1 ? buffer.getSample (1, i) : l;
                chunk[off] = l;
                chunk[(size_t) chunkLength + off] = r;
                const auto f = (size_t) (idx / hop);
                if (f < livePeaks.size())
                {
                    if (idx % hop == 0) livePeaks[f] = 0;
                    livePeaks[f] = juce::jmax (livePeaks[f], LevelEngine::encodePeak (juce::jmax (std::abs (l), std::abs (r))));
                }
                furthest = juce::jmax (furthest, idx + 1);
            }
            captureLength = furthest;
            if (full) stopCapture();
        }
        currentGainDb = 0.0f;
        return; // while recording the track sounds exactly as it is
    }

    // --- Playback: multiply the track by the volume curve at this point of the song.
    listenMix.setTargetValue (listenParam->load() > 0.5f ? 1.0f : 0.0f);
    if (st != Stage::ready || ! playing)
    {
        listenMix.setCurrentAndTargetValue (listenMix.getTargetValue());
        currentGainDb = 0.0f;
        return;
    }

    const juce::SpinLock::ScopedTryLockType tl (curveLock);
    if (! tl.isLocked() || curve == nullptr || curve->lin.empty())
        return;

    const auto& lin = curve->lin;
    const int hop = curve->hop;
    const auto len = curve->length;
    const juce::int64 start = pos - captureOrigin.load();
    float* ch[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };
    float last = 1.0f;
    for (int i = 0; i < n; ++i)
    {
        const auto idx = start + i;
        float g = (idx >= 0 && idx < len) ? LevelEngine::gainAt (lin, hop, idx) : 1.0f;
        const float mix = listenMix.getNextValue();
        if (mix < 1.0f) g = 1.0f + mix * (g - 1.0f);
        last = g;
        if (g == 1.0f) continue; // untouched means untouched: not even a multiply
        ch[0][i] *= g;
        if (ch[1] != nullptr) ch[1][i] *= g;
    }
    currentGainDb = juce::Decibels::gainToDecibels (last, -80.0f);
}

//==============================================================================
void LevelProcessor::ensureChunks (juce::int64 upToSample)
{
    const auto need = (int) juce::jmin<juce::int64> (maxChunks, upToSample / chunkLength + 1);
    while ((int) ownedChunks.size() < need)
    {
        auto block = std::make_unique<float[]> ((size_t) chunkLength * 2);
        std::fill (block.get(), block.get() + (size_t) chunkLength * 2, 0.0f);
        chunks[ownedChunks.size()].store (block.get());
        ownedChunks.push_back (std::move (block));
    }
}

void LevelProcessor::freeChunks()
{
    for (auto& c : chunks) c.store (nullptr);
    ownedChunks.clear();
    ownedChunks.shrink_to_fit();
}

void LevelProcessor::cancelBackgroundWork()
{
    cancelFlag = true;
    pool.removeAllJobs (true, 20000);
    cancelFlag = false;
    busy = false;
}

void LevelProcessor::startCapture()
{
    cancelBackgroundWork();
    stage = Stage::empty; // the audio thread leaves the buffers alone now
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        curve.reset();
    }
    {
        const juce::ScopedLock l (analysisLock);
        analysis = {};
    }
    freeChunks();
    chunkLength = juce::jmax (1, (int) (currentRate * chunkSeconds));
    liveHop = juce::jmax (1, juce::roundToInt (currentRate * LevelEngine::hopSeconds));
    livePeaks.assign ((size_t) (maxChunks * chunkSeconds / LevelEngine::hopSeconds) + 2, 0);
    ensureChunks ((juce::int64) chunkLength * 12);
    captureLength = 0;
    exportReady = false;
    captureId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    ++generation;
    stage = Stage::armed;
}

void LevelProcessor::stopCapture()
{
    const auto st = stage.load();
    if (st == Stage::armed)
    {
        stage = Stage::empty;
        freeChunks();
        return;
    }
    if (st != Stage::capturing) return;
    if ((double) captureLength.load() < captureRate * minCaptureSeconds)
    {
        stage = Stage::armed; // too short: wait for a proper take
        return;
    }
    wantAnalyse = true;
    stage = Stage::analysing; // the timer starts the work on the message thread
}

void LevelProcessor::clearAll()
{
    cancelBackgroundWork();
    stage = Stage::empty;
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        curve.reset();
    }
    {
        const juce::ScopedLock l (analysisLock);
        analysis = {};
    }
    freeChunks();
    captureLength = 0;
    exportReady = false;
    captureId = {};
    currentGainDb = 0.0f;
    ++generation;
}

void LevelProcessor::markEdited()
{
    curveDirty = true;
    lastEditTime = juce::Time::getMillisecondCounter();
}

void LevelProcessor::setBreathOffset (int segment, float db)
{
    {
        const juce::ScopedLock l (analysisLock);
        if (! juce::isPositiveAndBelow (segment, (int) analysis.segments.size())) return;
        analysis.segments[(size_t) segment].offsetDb = juce::jlimit (-60.0f, 18.0f, db);
    }
    markEdited();
    rebuildCurve();
}

void LevelProcessor::toggleBreath (int segment)
{
    {
        const juce::ScopedLock l (analysisLock);
        if (! juce::isPositiveAndBelow (segment, (int) analysis.segments.size())) return;
        auto& s = analysis.segments[(size_t) segment];
        s.breath = ! s.breath;
        s.manual = true;
        s.offsetDb = 0.0f;
    }
    markEdited();
    rebuildCurve();
}

void LevelProcessor::resetBreath (int segment) { setBreathOffset (segment, 0.0f); }

void LevelProcessor::rebuildCurve()
{
    auto c = std::make_unique<Curve>();
    {
        const juce::ScopedLock l (analysisLock);
        if (! analysis.isValid()) return;
        c->db = LevelEngine::computeCurve (analysis, currentSettings());
        c->hop = analysis.hop;
        c->length = analysis.length;
    }
    c->lin.resize (c->db.size());
    for (size_t i = 0; i < c->db.size(); ++i)
        c->lin[i] = c->db[i] == 0.0f ? 1.0f : (c->db[i] <= -79.9f ? 0.0f : juce::Decibels::decibelsToGain (c->db[i], -200.0f));
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        std::swap (curve, c);
    }
    c.reset(); // the old curve is freed here, not on the audio thread
    lastAmount = amountParam->load();
    lastLevel = levelParam->load();
    lastBreath = breathParam->load();
    curveDirty = false;
    exportReady = false;
    lastEditTime = juce::Time::getMillisecondCounter();
    ++generation;
}

void LevelProcessor::timerCallback()
{
    const auto st = stage.load();
    if (st == Stage::capturing || st == Stage::armed)
    {
        ensureChunks (captureLength.load() + (juce::int64) chunkLength * 10);
        if (st == Stage::capturing) ++generation;
        return;
    }
    if (busy.load()) return;

    if (st == Stage::analysing && wantAnalyse.exchange (false))
    {
        launchAnalysis();
        return;
    }
    if (st != Stage::ready) return;

    if (curveDirty || ! juce::approximatelyEqual (amountParam->load(), lastAmount)
        || ! juce::approximatelyEqual (levelParam->load(), lastLevel)
        || ! juce::approximatelyEqual (breathParam->load(), lastBreath))
        rebuildCurve();

    // Once the knobs have stopped moving, write the leveled WAV for drag and drop.
    if (! exportReady.load() && exportedGeneration != generation.load()
        && juce::Time::getMillisecondCounter() - lastEditTime > exportDelayMs)
        launchExport();
}

void LevelProcessor::launchAnalysis()
{
    busy = true;
    progress = 0.1;
    const auto length = captureLength.load();
    const double sr = captureRate;
    pool.addJob ([this, length, sr]
    {
        const int channels = capturedChannels.load();
        // Mono copy for listening; the original stays in the chunks.
        std::vector<float> mono ((size_t) length);
        for (juce::int64 i = 0; i < length; ++i)
        {
            const float* c = chunks[(size_t) (i / chunkLength)].load();
            const auto off = (size_t) (i % chunkLength);
            mono[(size_t) i] = c == nullptr ? 0.0f : (channels > 1 ? 0.5f * (c[off] + c[(size_t) chunkLength + off]) : c[off]);
        }
        progress = 0.3;
        auto a = LevelEngine::analyse (mono.data(), length, sr, &cancelFlag);
        mono.clear(); mono.shrink_to_fit();
        if (cancelFlag.load()) { busy = false; return; }
        if (! a.isValid()) { stage = Stage::failed; busy = false; return; }

        // Keep the take on disk (for the WAV export after reopening the song), then free memory.
        progress = 0.7;
        {
            const auto folder = dataFolder().getChildFile ("Capturas");
            folder.createDirectory();
            const auto file = folder.getChildFile (captureId + ".wav");
            file.deleteFile();
            juce::WavAudioFormat wav;
            if (auto stream = file.createOutputStream())
            {
                std::unique_ptr<juce::OutputStream> os (stream.release());
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), sr, (unsigned) channels, 32, {}, 0)))
                {
                    os.release();
                    for (juce::int64 done = 0; done < length;)
                    {
                        const auto ci = (size_t) (done / chunkLength);
                        const int count = (int) juce::jmin<juce::int64> (chunkLength, length - done);
                        const float* c = chunks[ci].load();
                        const float* ptrs[2] = { c, c + chunkLength };
                        if (c != nullptr) w->writeFromFloatArrays (ptrs, channels, count);
                        done += count;
                    }
                }
            }
        }
        {
            const juce::ScopedLock l (analysisLock);
            analysis = std::move (a);
        }
        {
            // The curve is quick to make; do it here so playback is ready at once.
            auto c = std::make_unique<Curve>();
            {
                const juce::ScopedLock l (analysisLock);
                c->db = LevelEngine::computeCurve (analysis, currentSettings());
                c->hop = analysis.hop;
                c->length = analysis.length;
            }
            c->lin.resize (c->db.size());
            for (size_t i = 0; i < c->db.size(); ++i)
                c->lin[i] = c->db[i] == 0.0f ? 1.0f : (c->db[i] <= -79.9f ? 0.0f : juce::Decibels::decibelsToGain (c->db[i], -200.0f));
            {
                const juce::SpinLock::ScopedLockType sl (curveLock);
                std::swap (curve, c);
            }
            lastAmount = amountParam->load();
            lastLevel = levelParam->load();
            lastBreath = breathParam->load();
        }
        stage = Stage::ready;
        freeChunks();
        lastEditTime = juce::Time::getMillisecondCounter();
        ++generation;
        progress = 1.0;
        busy = false;
    });
}

void LevelProcessor::launchExport()
{
    busy = true;
    exportedGeneration = generation.load();
    std::vector<float> lin;
    int hop = 0;
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        if (curve == nullptr) { busy = false; return; }
        lin = curve->lin;
        hop = curve->hop;
    }
    const auto origin = juce::jmax ((juce::int64) 0, captureOrigin.load());
    const auto source = dataFolder().getChildFile ("Capturas").getChildFile (captureId + ".wav");
    const auto target = getExportFile();
    const int gen = exportedGeneration;
    pool.addJob ([this, lin = std::move (lin), hop, origin, source, target, gen]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (source));
        if (reader == nullptr) { busy = false; return; }
        const int channels = (int) reader->numChannels;
        target.getParentDirectory().createDirectory();
        const auto temp = target.getSiblingFile (target.getFileNameWithoutExtension() + ".tmp");
        temp.deleteFile();
        bool ok = false;
        {
            juce::WavAudioFormat wav;
            auto stream = temp.createOutputStream();
            if (stream == nullptr) { busy = false; return; }
            std::unique_ptr<juce::OutputStream> os (stream.release());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), reader->sampleRate, (unsigned) channels, 32, {}, 0));
            if (w == nullptr) { busy = false; return; }
            os.release();

            // Starts at the beginning of the song, so it lands in place when dragged to bar 1.
            juce::AudioBuffer<float> block (channels, 8192);
            block.clear();
            for (auto left = origin; left > 0;)
            {
                const int count = (int) juce::jmin<juce::int64> (left, 8192);
                w->writeFromAudioSampleBuffer (block, 0, count);
                left -= count;
            }
            for (juce::int64 done = 0; done < reader->lengthInSamples;)
            {
                if (cancelFlag.load()) { busy = false; return; }
                const int count = (int) juce::jmin<juce::int64> (8192, reader->lengthInSamples - done);
                reader->read (&block, 0, count, done, true, true);
                for (int c = 0; c < channels; ++c)
                {
                    auto* d = block.getWritePointer (c);
                    for (int i = 0; i < count; ++i)
                    {
                        const float g = LevelEngine::gainAt (lin, hop, done + i);
                        if (g != 1.0f) d[i] *= g;
                    }
                }
                w->writeFromAudioSampleBuffer (block, 0, count);
                done += count;
            }
            ok = true;
        }
        if (ok && gen == generation.load())
        {
            target.deleteFile();
            exportReady = temp.moveFileTo (target);
        }
        else
            temp.deleteFile();
        busy = false;
    });
}

//==============================================================================
bool LevelProcessor::getDisplay (Display& d, int& gen) const
{
    const int now = generation.load();
    if (now == gen) return false;
    gen = now;
    {
        const juce::ScopedLock l (analysisLock);
        d.hop = analysis.hop;
        d.sampleRate = analysis.sampleRate;
        d.length = analysis.length;
        d.peak = analysis.peak;
        d.kind = analysis.kind;
        d.segments = analysis.segments;
    }
    d.origin = captureOrigin.load();
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        if (curve != nullptr) d.curveDb = curve->db; else d.curveDb.clear();
    }
    return true;
}

int LevelProcessor::copyLivePeaks (std::vector<std::uint8_t>& dest) const
{
    const int hop = liveHop.load();
    const auto frames = (size_t) juce::jmin<juce::int64> ((juce::int64) livePeaks.size(), (captureLength.load() + hop - 1) / hop);
    dest.assign (livePeaks.begin(), livePeaks.begin() + (std::ptrdiff_t) frames);
    return hop;
}

juce::File LevelProcessor::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Pimp My Level");
}

juce::File LevelProcessor::getExportFile() const
{
    return dataFolder().getChildFile ("Pimp My Level " + captureId + " nivelada.wav");
}

void LevelProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        if (stage.load() == Stage::ready)
        {
            const juce::ScopedLock l (analysisLock);
            if (analysis.isValid())
            {
                auto* e = xml->createNewChildElement ("PimpMyLevelAnalysis");
                e->setAttribute ("captureId", captureId);
                e->setAttribute ("origin", juce::String (captureOrigin.load()));
                e->addTextElement (analysis.toMemory().toBase64Encoding());
            }
        }
        copyXmlToBinary (*xml, dest);
    }
}

void LevelProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    LevelEngine::Analysis restored;
    juce::String id;
    juce::int64 origin = 0;
    if (auto* e = xml->getChildByName ("PimpMyLevelAnalysis"))
    {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding (e->getAllSubText().trim()))
            restored = LevelEngine::Analysis::fromMemory (mb);
        id = e->getStringAttribute ("captureId");
        origin = e->getStringAttribute ("origin").getLargeIntValue();
        xml->removeChildElement (e, true);
    }
    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    if (restored.isValid())
    {
        cancelBackgroundWork();
        stage = Stage::empty;
        {
            const juce::ScopedLock l (analysisLock);
            analysis = std::move (restored);
            captureRate = analysis.sampleRate;
            captureLength = analysis.length;
        }
        captureOrigin = origin;
        captureId = id;
        stage = Stage::ready;
        rebuildCurve();
    }
}

bool LevelProcessor::waitUntilIdle (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < end)
    {
        timerCallback();
        const auto st = stage.load();
        if (! busy.load() && st != Stage::analysing && st != Stage::capturing)
            return true;
        juce::Thread::sleep (20);
    }
    return false;
}

juce::AudioProcessorEditor* LevelProcessor::createEditor()
{
    return new LevelEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LevelProcessor();
}
