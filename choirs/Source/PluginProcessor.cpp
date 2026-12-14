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
    speedParam  = apvts.getRawParameterValue ("speed");
    essParam    = apvts.getRawParameterValue ("ess");
    togetherParam = apvts.getRawParameterValue ("together");
    for (auto& c : chunks) c.store (nullptr);
    link->join (this);
    startTimerHz (10);
}

LevelProcessor::~LevelProcessor()
{
    link->leave (this);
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
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "speed", 1 }, "Velocidad",
                                                        StringArray { "LENTO", "AUTO", String::fromUTF8 ("RÁPIDO") }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ess", 1 }, "De-esser",
                                                       NormalisableRange<float> (-12.0f, 6.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "together", 1 }, "Igual a todos", true));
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
    s.speed = juce::jlimit (0, 2, juce::roundToInt (speedParam->load()));
    s.essDb = essParam->load();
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
            if (auto bpm = info->getBpm(); bpm && *bpm > 1.0) hostBpm = *bpm;
            if (auto sig = info->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
            { sigNum = sig->numerator; sigDen = sig->denominator; }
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
                if (chunk == nullptr) chunk = chunkForWriting (ci);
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

    // --- A loaded file: send the song's loudness so the message thread can find where it sits.
    if (st == Stage::locating)
    {
        if (playing && pos >= 0)
        {
            const int hop = liveHop.load();
            for (int i = 0; i < n; ++i)
            {
                const auto frame = (pos + i) / hop;
                if (frame != locCurFrame)
                {
                    if (locCurFrame >= 0 && locCount > 0)
                    {
                        const auto scope = locFifo.write (1);
                        if (scope.blockSize1 > 0)
                        {
                            locFrame[(size_t) scope.startIndex1] = locCurFrame;
                            locDb[(size_t) scope.startIndex1] = (float) (10.0 * std::log10 (locAcc / locCount + 1.0e-12));
                        }
                    }
                    locCurFrame = frame;
                    locAcc = 0.0;
                    locCount = 0;
                }
                const float m = numCh > 1 ? 0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)) : buffer.getSample (0, i);
                locAcc += (double) m * m;
                ++locCount;
            }
        }
        else
            locCurFrame = -1;
        currentGainDb = 0.0f;
        return; // untouched until we know where the voice sits
    }

    // --- Preview (Cmd + click), only while the song is stopped.
    if (playing && previewOn.load()) previewOn = false;
    if (st == Stage::ready && ! playing && (previewOn.load() || previewFade > 0.0f))
    {
        if (const auto startAt = previewStartAt.exchange (-1); startAt >= 0) { previewPos = startAt; previewFade = 0.0f; }
        const juce::SpinLock::ScopedTryLockType pl (previewLock);
        const juce::SpinLock::ScopedTryLockType cl (curveLock);
        if (pl.isLocked() && cl.isLocked() && previewBuf != nullptr && curve != nullptr && ! curve->lin.empty())
        {
            const auto& src = *previewBuf;
            const auto len = (juce::int64) src.getNumSamples();
            const int srcCh = src.getNumChannels();
            const float step = 1.0f / (0.005f * (float) currentRate);
            const bool listen = listenParam->load() > 0.5f;
            auto p = previewPos.load();
            float* ch[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };
            for (int i = 0; i < n; ++i)
            {
                const bool on = previewOn.load() && p < len;
                previewFade = juce::jlimit (0.0f, 1.0f, previewFade + (on ? step : -step));
                float l = 0.0f, r = 0.0f;
                if (p >= 0 && p < len)
                {
                    const float g = (listen && p < curve->length) ? LevelEngine::gainAt (curve->lin, curve->hop, p) : 1.0f;
                    l = src.getSample (0, (int) p) * g;
                    r = (srcCh > 1 ? src.getSample (1, (int) p) : src.getSample (0, (int) p)) * g;
                }
                ch[0][i] = l * previewFade;
                if (ch[1] != nullptr) ch[1][i] = r * previewFade;
                if (previewFade > 0.0f || on) ++p;
            }
            previewPos = p;
            if (p >= len) previewOn = false;
            currentGainDb = 0.0f;
            return;
        }
    }
    else if (playing)
        previewFade = 0.0f;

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
float* LevelProcessor::chunkForWriting (juce::int64 ci)
{
    // Ableton renders a Freeze or an export faster than real time: there, nothing waits for
    // the audio, so the memory can be made right here instead of falling behind.
    if (! isNonRealtime()) return nullptr;
    ensureChunks ((ci + 30) * chunkLength);
    return chunks[(size_t) ci].load();
}

void LevelProcessor::ensureChunks (juce::int64 upToSample)
{
    const std::lock_guard<std::mutex> lock (chunkMutex);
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
    const std::lock_guard<std::mutex> lock (chunkMutex);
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
        ++analysisId;
    }
    freeChunks();
    chunkLength = juce::jmax (1, (int) (currentRate * chunkSeconds));
    liveHop = juce::jmax (1, juce::roundToInt (currentRate * LevelEngine::hopSeconds));
    livePeaks.assign ((size_t) (maxChunks * chunkSeconds / LevelEngine::hopSeconds) + 2, 0);
    ensureChunks ((juce::int64) chunkLength * 12);
    captureLength = 0;
    exportReady = false;
    captureId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    loadError = 0;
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
    previewOn = false;
    cancelBackgroundWork();
    stage = Stage::empty;
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        curve.reset();
    }
    {
        const juce::ScopedLock l (analysisLock);
        analysis = {};
        ++analysisId;
    }
    freeChunks();
    captureLength = 0;
    exportReady = false;
    captureId = {};
    currentGainDb = 0.0f;
    fileEnv.clear();
    liveEnv.clear();
    liveStart = -1;
    liveFrames = 0;
    ++generation;
}

void LevelProcessor::markEdited()
{
    curveDirty = true;
    lastEditTime = juce::Time::getMillisecondCounter();
}

void LevelProcessor::setBreathOffset (int segment, float db)
{
    commitPendingKnobs();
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
    commitPendingKnobs();
    {
        const juce::ScopedLock l (analysisLock);
        if (! juce::isPositiveAndBelow (segment, (int) analysis.segments.size())) return;
        auto& s = analysis.segments[(size_t) segment];
        if (s.user) return;
        s.breath = ! s.breath;
        s.manual = true;
        s.offsetDb = 0.0f;
    }
    markEdited();
    rebuildCurve();
}

bool LevelProcessor::splitSegment (int segment, int frame)
{
    commitPendingKnobs();
    {
        const juce::ScopedLock l (analysisLock);
        if (! juce::isPositiveAndBelow (segment, (int) analysis.segments.size())) return false;
        auto& s = analysis.segments[(size_t) segment];
        if (frame <= s.start || frame >= s.end) return false;
        auto right = s;
        s.end = frame;
        s.manual = true;
        right.start = frame;
        right.manual = true;
        analysis.segments.insert (analysis.segments.begin() + segment + 1, right);
    }
    markEdited();
    rebuildCurve();
    return true;
}

int LevelProcessor::voicePieceAt (int frame, bool create)
{
    int idx = -1;
    {
        const juce::ScopedLock l (analysisLock);
        const int n = analysis.numFrames();
        if (n <= 0) return -1;
        for (int i = 0; i < (int) analysis.segments.size(); ++i)
        {
            const auto& sg = analysis.segments[(size_t) i];
            if (sg.user && frame >= sg.start && frame < sg.end) return i;
        }
        if (! create) return -1;
        int a = 0, b = 0;
        LevelEngine::phraseAround (analysis, frame, a, b);
        LevelEngine::Segment sg;
        sg.start = a; sg.end = b; sg.user = true; sg.manual = true;
        analysis.segments.push_back (sg);
        idx = (int) analysis.segments.size() - 1;
    }
    commitPendingKnobs();
    markEdited();
    return idx;
}

bool LevelProcessor::cutVoice (int frame)
{
    const int existing = voicePieceAt (frame, false);
    if (existing >= 0) return splitSegment (existing, frame);
    commitPendingKnobs();
    {
        const juce::ScopedLock l (analysisLock);
        const int n = analysis.numFrames();
        if (frame <= 0 || frame >= n) return false;
        int a = 0, b = 0;
        LevelEngine::phraseAround (analysis, frame, a, b);
        if (frame <= a || frame >= b) return false;
        LevelEngine::Segment left, right;
        left.start = a; left.end = frame; right.start = frame; right.end = b;
        left.user = right.user = left.manual = right.manual = true;
        analysis.segments.push_back (left);
        analysis.segments.push_back (right);
    }
    markEdited();
    rebuildCurve();
    return true;
}

int LevelProcessor::addVoicePiece (int start, int end)
{
    commitPendingKnobs();
    int idx = -1;
    {
        const juce::ScopedLock l (analysisLock);
        const int n = analysis.numFrames();
        start = juce::jlimit (0, n, start);
        end = juce::jlimit (0, n, end);
        if (end - start < 2) return -1;
        auto& segs = analysis.segments;
        std::vector<LevelEngine::Segment> extra;
        for (int i = (int) segs.size() - 1; i >= 0; --i)
        {
            auto& sg = segs[(size_t) i];
            if (! sg.user || sg.end <= start || sg.start >= end) continue;
            if (sg.start < start && sg.end > end)       // the new piece sits inside: split it
            {
                auto right = sg;
                right.start = end;
                sg.end = start;
                extra.push_back (right);
            }
            else if (sg.start < start) sg.end = start;
            else if (sg.end > end) sg.start = end;
            else segs.erase (segs.begin() + i);
        }
        for (auto& e : extra) segs.push_back (e);
        LevelEngine::Segment sg;
        sg.start = start; sg.end = end; sg.user = true; sg.manual = true;
        segs.push_back (sg);
        idx = (int) segs.size() - 1;
    }
    markEdited();
    rebuildCurve();
    return idx;
}

void LevelProcessor::beginHandStroke()
{
    commitPendingKnobs();
    const juce::ScopedLock l (analysisLock);
    if (! analysis.isValid()) { strokeBase.clear(); return; }
    auto noHand = analysis;
    noHand.handDb.clear();
    strokeBase = LevelEngine::computeCurve (noHand, currentSettings());
    if (analysis.handDb.size() != (size_t) analysis.numFrames())
        analysis.handDb.assign ((size_t) analysis.numFrames(), 0.0f);
}

void LevelProcessor::drawHand (int f0, float db0, int f1, float db1)
{
    {
        const juce::ScopedLock l (analysisLock);
        const int n = analysis.numFrames();
        if (strokeBase.size() != (size_t) n || analysis.handDb.size() != (size_t) n) return;
        if (f1 < f0) { std::swap (f0, f1); std::swap (db0, db1); }
        const int a = juce::jlimit (0, n - 1, f0), b = juce::jlimit (0, n - 1, f1);
        for (int f = a; f <= b; ++f)
        {
            if (strokeBase[(size_t) f] <= -79.9f) continue; // a muted breath stays muted
            const float t = f1 > f0 ? (float) (f - f0) / (float) (f1 - f0) : 0.0f;
            const float want = juce::jlimit (-24.0f, 24.0f, db0 + t * (db1 - db0));
            analysis.handDb[(size_t) f] = want - strokeBase[(size_t) f];
        }
    }
    markEdited();
    rebuildCurve();
}

void LevelProcessor::endHandStroke()
{
    strokeBase.clear();
    strokeBase.shrink_to_fit();
}

void LevelProcessor::clearHand (int f0, int f1)
{
    commitPendingKnobs();
    {
        const juce::ScopedLock l (analysisLock);
        auto& h = analysis.handDb;
        if (h.empty()) return;
        const int n = (int) h.size();
        for (int f = juce::jlimit (0, n, juce::jmin (f0, f1)); f < juce::jlimit (0, n, juce::jmax (f0, f1)); ++f) h[(size_t) f] = 0.0f;
        bool any = false;
        for (auto v : h) any = any || v != 0.0f;
        if (! any) h.clear();
    }
    markEdited();
    rebuildCurve();
}

void LevelProcessor::removeSegment (int segment)
{
    commitPendingKnobs();
    {
        const juce::ScopedLock l (analysisLock);
        if (! juce::isPositiveAndBelow (segment, (int) analysis.segments.size())) return;
        analysis.segments.erase (analysis.segments.begin() + segment);
    }
    markEdited();
    rebuildCurve();
}

void LevelProcessor::startPreview (int frame)
{
    if (stage.load() != Stage::ready) return;
    juce::int64 startAt = 0;
    {
        const juce::ScopedLock l (analysisLock);
        startAt = (juce::int64) juce::jmax (0, frame) * juce::jmax (1, analysis.hop);
    }
    const auto id = captureId;
    bool have = false;
    {
        const juce::SpinLock::ScopedLockType pl (previewLock);
        have = previewBuf != nullptr && previewId == id;
    }
    if (have)
    {
        previewStartAt = startAt;
        previewOn = true;
        return;
    }
    if (previewLoading.exchange (true)) return;
    pool.addJob ([this, id, startAt]
    {
        auto file = dataFolder().getChildFile ("Capturas").getChildFile (id + ".wav");
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        std::unique_ptr<juce::AudioBuffer<float>> buf;
        if (reader != nullptr && reader->lengthInSamples > 0)
        {
            const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
            buf = std::make_unique<juce::AudioBuffer<float>> (channels, (int) reader->lengthInSamples);
            reader->read (buf.get(), 0, (int) reader->lengthInSamples, 0, true, channels > 1);
        }
        if (buf != nullptr)
        {
            {
                const juce::SpinLock::ScopedLockType pl (previewLock);
                std::swap (previewBuf, buf);
                previewId = id;
            }
            previewStartAt = startAt;
            previewOn = true;
        }
        previewLoading = false;
        // the old buffer (if any) is freed here, off the audio thread
    });
}

void LevelProcessor::stopPreview()
{
    previewOn = false;
}

void LevelProcessor::resetBreath (int segment) { setBreathOffset (segment, 0.0f); }

//==============================================================================
namespace { const char* const undoParamIds[6] = { "amount", "level", "breath", "speed", "ess", "listen" }; }

bool LevelProcessor::UndoState::sameAs (const UndoState& o) const noexcept
{
    for (int i = 0; i < 6; ++i)
        if (! juce::approximatelyEqual (values[i], o.values[i])) return false;
    if (analysisId != o.analysisId || segments.size() != o.segments.size() || handDb != o.handDb) return false;
    for (size_t i = 0; i < segments.size(); ++i)
    {
        const auto& a = segments[i]; const auto& b = o.segments[i];
        if (a.start != b.start || a.end != b.end || a.breath != b.breath || a.manual != b.manual || a.user != b.user
            || ! juce::approximatelyEqual (a.offsetDb, b.offsetDb)) return false;
    }
    return true;
}

LevelProcessor::UndoState LevelProcessor::captureUndoState() const
{
    UndoState u;
    for (int i = 0; i < 6; ++i)
        if (auto* v = apvts.getRawParameterValue (undoParamIds[i])) u.values[i] = v->load();
    const juce::ScopedLock l (analysisLock);
    u.segments = analysis.segments;
    u.handDb = analysis.handDb;
    u.analysisId = analysisId;
    return u;
}

void LevelProcessor::applyUndoState (const UndoState& u)
{
    for (int i = 0; i < 6; ++i)
        if (auto* p = apvts.getParameter (undoParamIds[i]))
        {
            const float v = p->convertTo0to1 (u.values[i]);
            if (std::abs (p->getValue() - v) < 1.0e-6f) continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost (v);
            p->endChangeGesture();
        }
    bool segs = false;
    {
        const juce::ScopedLock l (analysisLock);
        // Breath edits only apply to the take they were made on.
        if (u.analysisId == analysisId) // a cut changes how many pieces there are: restore them all
        {
            analysis.segments = u.segments;
            analysis.handDb = u.handDb;
            segs = true;
        }
    }
    if (segs) markEdited();
    if (stage.load() == Stage::ready) rebuildCurve();
    committed = seen = captureUndoState();
    haveCommitted = true;
    seenSince = juce::Time::getMillisecondCounter();
}

void LevelProcessor::trackHistory()
{
    const auto now = juce::Time::getMillisecondCounter();
    auto cur = captureUndoState();
    if (! haveCommitted) { committed = seen = cur; haveCommitted = true; seenSince = now; return; }
    if (! cur.sameAs (seen)) { seen = std::move (cur); seenSince = now; return; }
    // Once a knob or a breath has stopped moving for a moment, that move is one step.
    if (! seen.sameAs (committed) && now - seenSince >= 350)
    {
        undoStack.push_back (committed);
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
        committed = seen;
    }
}

void LevelProcessor::commitPendingKnobs()
{
    // A knob moved just before a breath edit is its own step, even if it never settled.
    if (! haveCommitted) return;
    auto cur = captureUndoState();
    for (int i = 0; i < 6; ++i)
        if (! juce::approximatelyEqual (cur.values[i], committed.values[i]))
        {
            undoStack.push_back (committed);
            redoStack.clear();
            committed = seen = cur;
            seenSince = juce::Time::getMillisecondCounter();
            return;
        }
}

void LevelProcessor::undo()
{
    auto cur = captureUndoState();
    if (haveCommitted && ! cur.sameAs (committed)) // a move that hasn't settled yet counts too
    {
        undoStack.push_back (committed);
        committed = cur;
    }
    if (undoStack.empty()) return;
    redoStack.push_back (committed);
    const auto target = undoStack.back();
    undoStack.pop_back();
    applyUndoState (target);
}

void LevelProcessor::redo()
{
    if (redoStack.empty()) return;
    auto cur = captureUndoState();
    if (haveCommitted && ! cur.sameAs (committed)) { redoStack.clear(); trackHistory(); return; }
    undoStack.push_back (committed);
    const auto target = redoStack.back();
    redoStack.pop_back();
    applyUndoState (target);
}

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
    lastSpeed = speedParam->load();
    lastEss = essParam->load();
    curveDirty = false;
    exportReady = false;
    lastEditTime = juce::Time::getMillisecondCounter();
    ++generation;
}

void LevelProcessor::timerCallback()
{
    trackHistory();
    const auto st = stage.load();
    if (st == Stage::capturing || st == Stage::armed)
    {
        ensureChunks (captureLength.load() + (juce::int64) chunkLength * 30);
        if (st == Stage::capturing) ++generation;
        return;
    }
    if (busy.load()) return;

    if (st == Stage::analysing && wantAnalyse.exchange (false))
    {
        launchAnalysis();
        return;
    }
    if (st == Stage::locating)
    {
        collectLocateFrames();
        return;
    }
    if (st != Stage::ready) return;

    if (curveDirty || ! juce::approximatelyEqual (amountParam->load(), lastAmount)
        || ! juce::approximatelyEqual (levelParam->load(), lastLevel)
        || ! juce::approximatelyEqual (breathParam->load(), lastBreath)
        || ! juce::approximatelyEqual (speedParam->load(), lastSpeed)
        || ! juce::approximatelyEqual (essParam->load(), lastEss))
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
            ++analysisId;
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
            lastSpeed = speedParam->load();
            lastEss = essParam->load();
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
bool LevelProcessor::isAudioFile (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("wav;aif;aiff;flac;mp3;m4a;caf;ogg");
}

double LevelProcessor::getLocateSeconds() const noexcept
{
    return liveFrames.load() * LevelEngine::hopSeconds;
}

void LevelProcessor::loadFile (const juce::File& file)
{
    clearAll();
    loadError = 0;
    captureId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    stage = Stage::loading;
    busy = true;
    progress = 0.1;
    const double sr = currentRate;
    pool.addJob ([this, file, sr]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        {
            loadError = 1; stage = Stage::failed; busy = false; return;
        }
        const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
        const auto maxIn = (juce::int64) (maxChunks * chunkSeconds * reader->sampleRate);
        const int inLen = (int) juce::jmin (reader->lengthInSamples, maxIn);
        juce::AudioBuffer<float> in (channels, inLen);
        reader->read (&in, 0, inLen, 0, true, channels > 1);

        // Same sample rate as the song (Ableton usually already matches it).
        juce::AudioBuffer<float> audio;
        if (std::abs (reader->sampleRate - sr) < 0.5)
            audio = std::move (in);
        else
        {
            const double ratio = reader->sampleRate / sr;
            const int outLen = (int) std::floor (inLen / ratio);
            audio.setSize (channels, outLen);
            for (int c = 0; c < channels; ++c)
            {
                juce::LagrangeInterpolator interp;
                interp.process (ratio, in.getReadPointer (c), audio.getWritePointer (c), outLen, inLen, 0);
            }
        }
        if (cancelFlag.load()) { busy = false; return; }
        const int len = audio.getNumSamples();
        std::vector<float> mono ((size_t) len);
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] = channels > 1 ? 0.5f * (audio.getSample (0, i) + audio.getSample (1, i)) : audio.getSample (0, i);
        progress = 0.4;
        auto a = LevelEngine::analyse (mono.data(), len, sr, &cancelFlag);
        if (cancelFlag.load()) { busy = false; return; }
        if (! a.isValid()) { loadError = 2; stage = Stage::failed; busy = false; return; }

        // Loudness every 5 ms, the same way the song is measured while it plays.
        std::vector<float> env ((size_t) a.numFrames(), -120.0f);
        for (int f = 0; f < a.numFrames(); ++f)
        {
            double e = 0;
            const int s0 = f * a.hop, s1 = juce::jmin (len, s0 + a.hop);
            for (int i = s0; i < s1; ++i) e += (double) mono[(size_t) i] * mono[(size_t) i];
            env[(size_t) f] = (float) (10.0 * std::log10 (e / juce::jmax (1, s1 - s0) + 1.0e-12));
        }

        // A copy for the WAV export.
        {
            const auto folder = dataFolder().getChildFile ("Capturas");
            folder.createDirectory();
            const auto out = folder.getChildFile (captureId + ".wav");
            out.deleteFile();
            juce::WavAudioFormat wav;
            if (auto stream = out.createOutputStream())
            {
                std::unique_ptr<juce::OutputStream> os (stream.release());
                if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), sr, (unsigned) channels, 32, {}, 0)))
                {
                    os.release();
                    w->writeFromAudioSampleBuffer (audio, 0, len);
                }
            }
        }
        {
            const juce::ScopedLock l (analysisLock);
            analysis = std::move (a);
            ++analysisId;
        }
        fileEnv = std::move (env);
        captureRate = sr;
        captureLength = len;
        capturedChannels = channels;
        captureOrigin = 0;
        liveHop = juce::jmax (1, juce::roundToInt (sr * LevelEngine::hopSeconds));
        liveEnv.clear();
        liveStart = -1;
        liveFrames = 0;
        lastLocateTry = 0;
        locFifo.reset();
        // Show it on the screen right away (as it was recorded) while we find its place.
        {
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
            const juce::SpinLock::ScopedLockType sl (curveLock);
            std::swap (curve, c);
        }
        lastAmount = amountParam->load();
        lastLevel = levelParam->load();
        lastBreath = breathParam->load();
        lastSpeed = speedParam->load();
        lastEss = essParam->load();
        ++generation;
        progress = 1.0;
        stage = Stage::locating;
        busy = false;
    });
}

void LevelProcessor::collectLocateFrames()
{
    const auto ready = locFifo.getNumReady();
    if (ready > 0)
    {
        const auto scope = locFifo.read (ready);
        auto take = [&] (int start, int count)
        {
            for (int k = 0; k < count; ++k)
            {
                const auto frame = locFrame[(size_t) (start + k)];
                const float db = locDb[(size_t) (start + k)];
                if (liveStart < 0 || frame != liveStart + (juce::int64) liveEnv.size())
                {
                    // The song jumped (you moved the cursor): start listening again from here.
                    liveEnv.clear();
                    liveStart = frame;
                    lastLocateTry = 0;
                }
                liveEnv.push_back (db);
            }
        };
        take (scope.startIndex1, scope.blockSize1);
        take (scope.startIndex2, scope.blockSize2);
        // Keep the last 30 s at most.
        constexpr size_t keep = 6000;
        if (liveEnv.size() > keep)
        {
            const auto drop = liveEnv.size() - keep;
            liveEnv.erase (liveEnv.begin(), liveEnv.begin() + (std::ptrdiff_t) drop);
            liveStart += (juce::int64) drop;
        }
        liveFrames = (int) liveEnv.size();
        ++generation;
    }
    // Try once there are 3 s, then again every second until it is sure.
    const int have = (int) liveEnv.size();
    if (! busy.load() && have >= 600 && have - lastLocateTry >= 200)
    {
        lastLocateTry = have;
        launchLocate();
    }
}

void LevelProcessor::launchLocate()
{
    // Only listen to a window where something is sung (not just silence).
    float lo = 1e9f, hi = -1e9f;
    for (auto v : liveEnv) { lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
    if (hi - lo < 15.0f || hi < -70.0f) return;

    busy = true;
    // The last 10 s at most: plenty to recognise the place, and quick to search.
    const size_t use = juce::jmin<size_t> (liveEnv.size(), 2000);
    std::vector<float> live (liveEnv.end() - (std::ptrdiff_t) use, liveEnv.end());
    const auto start = liveStart + (juce::int64) (liveEnv.size() - use);
    const int hop = liveHop.load();
    pool.addJob ([this, live = std::move (live), start, hop]
    {
        const auto& f = fileEnv;
        const int n = (int) live.size(), m = (int) f.size();
        auto clampDb = [] (float v) { return juce::jlimit (-80.0f, 0.0f, v); };
        std::vector<double> x ((size_t) n);
        for (int k = 0; k < n; ++k) x[(size_t) k] = clampDb (live[(size_t) k]);
        std::vector<double> y ((size_t) m);
        for (int j = 0; j < m; ++j) y[(size_t) j] = clampDb (f[(size_t) j]);

        // Pearson correlation of the song's loudness against every position in the file
        // (at least 80 % of the heard part must overlap the file).
        const int minOverlap = juce::jmax (200, n * 8 / 10);
        std::vector<double> score ((size_t) (m + n), -2.0);
        int best = 0;
        double bestR = -2.0;
        for (int s = -(n - minOverlap); s <= m - minOverlap; ++s)
        {
            const int k0 = juce::jmax (0, -s), k1 = juce::jmin (n, m - s);
            const int cnt = k1 - k0;
            if (cnt < minOverlap) continue;
            double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
            for (int k = k0; k < k1; ++k)
            {
                const double a = x[(size_t) k], b = y[(size_t) (s + k)];
                sx += a; sy += b; sxx += a * a; syy += b * b; sxy += a * b;
            }
            const double vx = sxx - sx * sx / cnt, vy = syy - sy * sy / cnt;
            const double r = (vx > 1e-9 && vy > 1e-9) ? (sxy - sx * sy / cnt) / std::sqrt (vx * vy) : -2.0;
            score[(size_t) (s + n)] = r;
            if (r > bestR) { bestR = r; best = s; }
            if (cancelFlag.load()) { busy = false; return; }
        }
        // Sure enough? High match and clearly better than any other place.
        double second = -2.0;
        for (int s = -(n - minOverlap); s <= m - minOverlap; ++s)
            if (std::abs (s - best) > 40) second = juce::jmax (second, score[(size_t) (s + n)]);
        if (bestR < 0.85 || bestR - second < 0.08) { busy = false; return; }

        // Between frames: fit a parabola through the peak.
        double delta = 0.0;
        if (best - 1 >= -(n - minOverlap) && best + 1 <= m - minOverlap)
        {
            const double a = score[(size_t) (best - 1 + n)], b = bestR, c = score[(size_t) (best + 1 + n)];
            const double den = a - 2.0 * b + c;
            if (a > -1.5 && c > -1.5 && std::abs (den) > 1e-12) delta = juce::jlimit (-0.5, 0.5, 0.5 * (a - c) / den);
        }
        const auto origin = (juce::int64) std::llround (((double) start - best - delta) * hop);
        captureOrigin = origin;
        stage = Stage::ready;
        lastEditTime = juce::Time::getMillisecondCounter();
        exportReady = false;
        ++generation;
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
        d.ess.clear();
        if (std::abs (essParam->load()) > 0.05f && analysis.bright.size() == analysis.kind.size())
        {
            const auto breaths = analysis.breathMask();
            d.ess.assign (analysis.kind.size(), 0);
            for (size_t f = 0; f < d.ess.size(); ++f)
                d.ess[f] = analysis.kind[f] == LevelEngine::unvoiced && analysis.bright[f] >= LevelEngine::sibilantBright
                           && ! breaths[f] ? 1 : 0;
        }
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
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Level Choirs");
}

juce::File LevelProcessor::getExportFile() const
{
    return dataFolder().getChildFile ("LACH Level Choirs " + captureId + " nivelada.wav");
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
            ++analysisId;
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

//==============================================================================
juce::String LevelProcessor::getTrackName() const
{
    {
        const juce::SpinLock::ScopedLockType sl (nameLock);
        if (trackName.isNotEmpty()) return trackName.toUpperCase();
    }
    return "CORO " + juce::String (juce::jmax (1, link->numberOf (const_cast<LevelProcessor*> (this))));
}

void LevelProcessor::updateTrackProperties (const TrackProperties& p)
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    trackName = p.name.trim();
    trackColour = p.colour;
}

//==============================================================================
void ChoirLink::syncNow()
{
    const auto list = getMembers();
    auto value = [] (LevelProcessor* p, int i) { return p->apvts.getRawParameterValue (sharedId (i))->load(); };

    // 1. Who moved a knob since last time? (a coro that just joined, or just turned IGUAL A TODOS
    //    on, takes the group's values instead of imposing its own)
    for (auto* p : list)
    {
        const bool together = p->isTogether();
        if (together && ! p->lastTogether) p->syncFresh = true;
        p->lastTogether = together;
        if (! together) continue;

        for (int i = 0; i < numShared; ++i)
        {
            const float v = value (p, i);
            if (! haveGroup) { group[i] = v; continue; }
            if (! p->syncFresh && ! juce::approximatelyEqual (v, p->lastSync[i]))
                group[i] = v;
        }
        haveGroup = true;
    }

    // 2. Everyone with IGUAL A TODOS on takes the group's values.
    for (auto* p : list)
    {
        if (! p->isTogether()) continue;
        for (int i = 0; i < numShared; ++i)
        {
            if (! juce::approximatelyEqual (value (p, i), group[i]))
                if (auto* param = p->apvts.getParameter (sharedId (i)))
                    param->setValueNotifyingHost (param->convertTo0to1 (group[i]));
            p->lastSync[i] = value (p, i);
        }
        p->syncFresh = false;
    }
}

bool ChoirLink::anyRecording() const
{
    for (auto* p : getMembers())
    {
        const auto st = p->getStage();
        if (st == LevelProcessor::Stage::armed || st == LevelProcessor::Stage::capturing) return true;
    }
    return false;
}

void ChoirLink::captureAll()
{
    const bool stop = anyRecording();
    for (auto* p : getMembers())
    {
        const auto st = p->getStage();
        const bool rec = st == LevelProcessor::Stage::armed || st == LevelProcessor::Stage::capturing;
        if (stop && rec) p->stopCapture();
        else if (! stop && ! rec) p->startCapture();
    }
}

juce::Colour LevelProcessor::getTrackColour() const
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    return trackColour;
}
