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

MirrorProcessor::MirrorProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Voz", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Salida", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "LACHMirror", createLayout())
{
    breathParam  = apvts.getRawParameterValue ("breath");
    essParam     = apvts.getRawParameterValue ("ess");
    timingParam  = apvts.getRawParameterValue ("timing");
    pitchParam   = apvts.getRawParameterValue ("pitch");
    vibratoParam = apvts.getRawParameterValue ("vibrato");
    variParam    = apvts.getRawParameterValue ("vari");
    formantParam = apvts.getRawParameterValue ("formant");
    widthParam   = apvts.getRawParameterValue ("width");
    sourceParam  = apvts.getRawParameterValue ("source");
    voicesParam  = apvts.getRawParameterValue ("voices");
    seedParam    = apvts.getRawParameterValue ("seed");
    const char* const chanIds[3] = { "orig", "dubl", "dubr" };
    for (int c = 0; c < 3; ++c)
    {
        volParam[c]  = apvts.getRawParameterValue (juce::String (chanIds[c]) + "vol");
        muteParam[c] = apvts.getRawParameterValue (juce::String (chanIds[c]) + "mute");
        soloParam[c] = apvts.getRawParameterValue (juce::String (chanIds[c]) + "solo");
    }
    for (auto& c : chunks) c.store (nullptr);
    startTimerHz (10);
}

MirrorProcessor::~MirrorProcessor()
{
    stopTimer();
    cancelBackgroundWork();
}

juce::AudioProcessorValueTreeState::ParameterLayout MirrorProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + " %"; });
    auto db = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });
    auto breathDb = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return v <= -60.0f ? String ("MUDO") : (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; });

    auto ms = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + " ms"; });
    auto cents = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (v, 1) + " cents"; });
    auto pm = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String::fromUTF8 ("±") + String (v, 1) + " dB"; });
    auto pctF = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (v, 1) + " %"; });
    auto vib = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String::fromUTF8 ("±") + String (roundToInt (v)) + " %"; });
    auto breathDb2 = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return v <= -60.0f ? String ("QUITAR") : (v > -0.05f ? String ("ORIGINAL") : String (v, 1) + " dB"); });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "timing", 1 }, "Timing",
                                                       NormalisableRange<float> (0.0f, 50.0f, 1.0f), 20.0f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "pitch", 1 }, String::fromUTF8 ("Afinación"),
                                                       NormalisableRange<float> (0.0f, 30.0f, 0.5f), 9.0f, cents));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vibrato", 1 }, "Vibrato",
                                                       NormalisableRange<float> (0.0f, 50.0f, 1.0f), 25.0f, vib));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vari", 1 }, "Nivel",
                                                       NormalisableRange<float> (0.0f, 4.0f, 0.1f), 1.5f, pm));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "formant", 1 }, "Formante",
                                                       NormalisableRange<float> (0.0f, 6.0f, 0.1f), 1.2f, pctF));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ess", 1 }, "S / Aire",
                                                       NormalisableRange<float> (-24.0f, 0.0f, 0.1f), -7.0f, db));
    NormalisableRange<float> br (-60.0f, 0.0f, 0.1f);
    br.setSkewForCentre (-12.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "breath", 1 }, "Respiraciones", br, -60.0f, breathDb2));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Ancho",
                                                       NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "source", 1 }, "Fuente",
                                                        StringArray { "VOZ", "GUITARRA" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "voices", 1 }, "Dobles",
                                                        StringArray { "1", "2", "4" }, 1));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "seed", 1 }, "Toma", 1, 9999, 1));
    // Mixer. The original starts muted: the plugin goes on a copy of the track, so by default
    // only the two doubles sound (one left, one right, nothing in the centre).
    const char* const chanIds[3] = { "orig", "dubl", "dubr" };
    const char* const chanNames[3] = { "Original", "Doble L", "Doble R" };
    for (int c = 0; c < 3; ++c)
    {
        const String id (chanIds[c]), nm (chanNames[c]);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id + "vol", 1 }, nm + " volumen",
                                                           NormalisableRange<float> (-30.0f, 6.0f, 0.1f), 0.0f, db));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id + "mute", 1 }, nm + " mute", c == 0));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { id + "solo", 1 }, nm + " solo", false));
    }
    return layout;
}

bool MirrorProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

void MirrorProcessor::prepareToPlay (double sampleRate, int)
{
    currentRate = sampleRate;
    widthSmooth.reset (sampleRate, 0.03);
    for (int c = 0; c < 3; ++c)
    {
        chanSmooth[c].reset (sampleRate, 0.02);
        chanSmooth[c].setCurrentAndTargetValue (channelGain (c));
    }
    widthSmooth.setCurrentAndTargetValue (widthParam->load() / 100.0f);

    // A curve made at another sample rate no longer lines up with the song.
    if (captureRate > 0.0 && ! juce::approximatelyEqual (captureRate, sampleRate) && stage.load() != Stage::empty)
        clearAll();
}

LevelEngine::Settings MirrorProcessor::currentSettings() const
{
    LevelEngine::Settings s;
    s.amount = 0.0f;   // Mirror never levels: the curve only moves breaths, "s" and pieces chosen by hand
    s.levelDb = 0.0f;
    s.breathDb = breathParam->load();
    s.speed = 1;
    s.essDb = essParam->load();
    return s;
}

float MirrorProcessor::channelGain (int c) const noexcept
{
    const bool anySolo = soloParam[0]->load() > 0.5f || soloParam[1]->load() > 0.5f || soloParam[2]->load() > 0.5f;
    const bool on = anySolo ? soloParam[c]->load() > 0.5f : muteParam[c]->load() < 0.5f;
    return on ? juce::Decibels::decibelsToGain (volParam[c]->load()) : 0.0f;
}

MirrorEngine::Settings MirrorProcessor::mirrorSettings() const
{
    MirrorEngine::Settings m;
    m.timingMs = timingParam->load();
    m.pitchCents = pitchParam->load();
    m.vibrato = vibratoParam->load() / 100.0f;
    m.levelDb = variParam->load();
    m.formant = formantParam->load() / 100.0f;
    m.guitar = sourceParam->load() > 0.5f;
    const int vi = juce::roundToInt (voicesParam->load());
    m.voices = vi == 0 ? 1 : (vi == 2 ? 4 : 2);
    m.seed = juce::roundToInt (seedParam->load());
    return m;
}

void MirrorProcessor::newTake()
{
    if (auto* p = apvts.getParameter ("seed"))
    {
        const int cur = juce::roundToInt (seedParam->load());
        const int next = cur >= 9999 ? 1 : cur + 1;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) next));
        p->endChangeGesture();
    }
}

//==============================================================================
void MirrorProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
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

void MirrorProcessor::applyOriginalOnly (juce::AudioBuffer<float>& buffer, int numCh)
{
    const int n = buffer.getNumSamples();
    for (int c = 0; c < 3; ++c) chanSmooth[c].setTargetValue (channelGain (c));
    for (int i = 0; i < n; ++i)
    {
        const float g = chanSmooth[0].getNextValue();
        chanSmooth[1].getNextValue();
        chanSmooth[2].getNextValue();
        for (int c = 0; c < numCh; ++c) buffer.setSample (c, i, buffer.getSample (c, i) * g);
    }
}

void MirrorProcessor::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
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

    // --- The mixer: the original (centre) and the doubles (one hard left, one hard right).
    for (int c = 0; c < 3; ++c) chanSmooth[c].setTargetValue (channelGain (c));
    widthSmooth.setTargetValue (widthParam->load() / 100.0f);
    if (playing && previewOn.load()) previewOn = false;
    const bool previewing = st == Stage::ready && ! playing && (previewOn.load() || previewFade > 0.0f);
    if (previewing)
        if (const auto startAt = previewStartAt.exchange (-1); startAt >= 0) { previewPos = startAt; previewFade = 0.0f; }

    if (st != Stage::ready || (! playing && ! previewing))
    {
        if (! playing) previewFade = 0.0f;
        // Until the doubles exist the track sounds as it is; stopped, only the original
        // (through its fader) can sound.
        if (st == Stage::ready) applyOriginalOnly (buffer, numCh);
        currentGainDb = 0.0f;
        return;
    }

    const juce::SpinLock::ScopedTryLockType dl (dubLock);
    const juce::SpinLock::ScopedTryLockType cl (curveLock);
    if (! dl.isLocked() || dubs == nullptr || ! dubs->res.isValid())
    {
        applyOriginalOnly (buffer, numCh);
        return;
    }
    const auto& R = dubs->res;
    const auto len = dubs->length;
    const int hop = R.hop;
    const Curve* cv = (cl.isLocked() && curve != nullptr && ! curve->lin.empty()) ? curve.get() : nullptr;
    float* ch[2] = { buffer.getWritePointer (0), numCh > 1 ? buffer.getWritePointer (1) : nullptr };
    const float step = 1.0f / (0.005f * (float) currentRate);
    juce::int64 p = previewing ? previewPos.load() : pos - captureOrigin.load();
    float lastG = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float fade = 1.0f;
        if (previewing)
        {
            const bool on = previewOn.load() && p < len;
            previewFade = juce::jlimit (0.0f, 1.0f, previewFade + (on ? step : -step));
            fade = previewFade;
        }
        float l = 0.0f, r = 0.0f;
        if (p >= 0 && p < len)
        {
            l = R.left[(size_t) p];
            r = R.right[(size_t) p];
            if (cv != nullptr)
            {
                // Breaths, "s" and the pieces chosen by hand, at the spot of the take each side sings.
                const float gl = LevelEngine::gainAt (cv->lin, cv->hop, (juce::int64) (MirrorEngine::frameValueAt (R.srcLeft, hop, p) * hop));
                const float gr = LevelEngine::gainAt (cv->lin, cv->hop, (juce::int64) (MirrorEngine::frameValueAt (R.srcRight, hop, p) * hop));
                l *= gl; r *= gr;
                lastG = 0.5f * (gl + gr);
            }
        }
        const float w = widthSmooth.getNextValue();
        const float go = chanSmooth[0].getNextValue();
        l *= chanSmooth[1].getNextValue() * fade;
        r *= chanSmooth[2].getNextValue() * fade;
        const float a = 0.5f + 0.5f * w, b = 0.5f - 0.5f * w;
        const float inL = previewing ? 0.0f : ch[0][i], inR = previewing ? 0.0f : (ch[1] != nullptr ? ch[1][i] : inL);
        const float outL = inL * go + l * a + r * b;
        const float outR = inR * go + r * a + l * b;
        if (ch[1] != nullptr) { ch[0][i] = outL; ch[1][i] = outR; }
        else ch[0][i] = 0.5f * (outL + outR);
        if (! previewing || previewFade > 0.0f || previewOn.load()) ++p;
    }
    if (previewing)
    {
        previewPos = p;
        if (p >= len) previewOn = false;
    }
    currentGainDb = juce::Decibels::gainToDecibels (lastG, -80.0f);
}

//==============================================================================
float* MirrorProcessor::chunkForWriting (juce::int64 ci)
{
    // Ableton renders a Freeze or an export faster than real time: there, nothing waits for
    // the audio, so the memory can be made right here instead of falling behind.
    if (! isNonRealtime()) return nullptr;
    ensureChunks ((ci + 30) * chunkLength);
    return chunks[(size_t) ci].load();
}

void MirrorProcessor::ensureChunks (juce::int64 upToSample)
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

void MirrorProcessor::freeChunks()
{
    const std::lock_guard<std::mutex> lock (chunkMutex);
    for (auto& c : chunks) c.store (nullptr);
    ownedChunks.clear();
    ownedChunks.shrink_to_fit();
}

void MirrorProcessor::cancelBackgroundWork()
{
    cancelFlag = true;
    pool.removeAllJobs (true, 20000);
    cancelFlag = false;
    busy = false;
}

void MirrorProcessor::startCapture()
{
    cancelBackgroundWork();
    {
        const juce::SpinLock::ScopedLockType dl (dubLock);
        dubs.reset();
    }
    dubsReady = false;
    take.clear(); take.shrink_to_fit();
    model = {};
    haveRendered = false;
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

void MirrorProcessor::stopCapture()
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

void MirrorProcessor::clearAll()
{
    previewOn = false;
    cancelBackgroundWork();
    {
        const juce::SpinLock::ScopedLockType dl (dubLock);
        dubs.reset();
    }
    dubsReady = false;
    take.clear(); take.shrink_to_fit();
    model = {};
    haveRendered = false;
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

void MirrorProcessor::markEdited()
{
    curveDirty = true;
    lastEditTime = juce::Time::getMillisecondCounter();
}

void MirrorProcessor::setBreathOffset (int segment, float db)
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

void MirrorProcessor::toggleBreath (int segment)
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

bool MirrorProcessor::splitSegment (int segment, int frame)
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

int MirrorProcessor::voicePieceAt (int frame, bool create)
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

bool MirrorProcessor::cutVoice (int frame)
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

int MirrorProcessor::addVoicePiece (int start, int end)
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

void MirrorProcessor::removeSegment (int segment)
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

void MirrorProcessor::startPreview (int frame)
{
    if (stage.load() != Stage::ready || ! dubsReady.load()) return;
    juce::int64 startAt = 0;
    {
        const juce::ScopedLock l (analysisLock);
        startAt = (juce::int64) juce::jmax (0, frame) * juce::jmax (1, analysis.hop);
    }
    previewStartAt = startAt;
    previewOn = true;
}

void MirrorProcessor::stopPreview()
{
    previewOn = false;
}

void MirrorProcessor::resetBreath (int segment) { setBreathOffset (segment, 0.0f); }

//==============================================================================
namespace
{
    constexpr int numUndoParams = 20;
    const char* const undoParamIds[numUndoParams] = { "timing", "pitch", "vibrato", "vari", "formant", "ess", "breath",
                                                      "width", "source", "voices", "seed",
                                                      "origvol", "origmute", "origsolo", "dublvol", "dublmute", "dublsolo",
                                                      "dubrvol", "dubrmute", "dubrsolo" };
}

bool MirrorProcessor::UndoState::sameAs (const UndoState& o) const noexcept
{
    for (int i = 0; i < numUndoParams; ++i)
        if (! juce::approximatelyEqual (values[i], o.values[i])) return false;
    if (analysisId != o.analysisId || segments.size() != o.segments.size()) return false;
    for (size_t i = 0; i < segments.size(); ++i)
    {
        const auto& a = segments[i]; const auto& b = o.segments[i];
        if (a.start != b.start || a.end != b.end || a.breath != b.breath || a.manual != b.manual || a.user != b.user
            || ! juce::approximatelyEqual (a.offsetDb, b.offsetDb)) return false;
    }
    return true;
}

MirrorProcessor::UndoState MirrorProcessor::captureUndoState() const
{
    UndoState u;
    for (int i = 0; i < numUndoParams; ++i)
        if (auto* v = apvts.getRawParameterValue (undoParamIds[i])) u.values[i] = v->load();
    const juce::ScopedLock l (analysisLock);
    u.segments = analysis.segments;
    u.analysisId = analysisId;
    return u;
}

void MirrorProcessor::applyUndoState (const UndoState& u)
{
    for (int i = 0; i < numUndoParams; ++i)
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
            segs = true;
        }
    }
    if (segs) markEdited();
    if (stage.load() == Stage::ready) rebuildCurve();
    committed = seen = captureUndoState();
    haveCommitted = true;
    seenSince = juce::Time::getMillisecondCounter();
}

void MirrorProcessor::trackHistory()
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

void MirrorProcessor::commitPendingKnobs()
{
    // A knob moved just before a breath edit is its own step, even if it never settled.
    if (! haveCommitted) return;
    auto cur = captureUndoState();
    for (int i = 0; i < numUndoParams; ++i)
        if (! juce::approximatelyEqual (cur.values[i], committed.values[i]))
        {
            undoStack.push_back (committed);
            redoStack.clear();
            committed = seen = cur;
            seenSince = juce::Time::getMillisecondCounter();
            return;
        }
}

void MirrorProcessor::undo()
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

void MirrorProcessor::redo()
{
    if (redoStack.empty()) return;
    auto cur = captureUndoState();
    if (haveCommitted && ! cur.sameAs (committed)) { redoStack.clear(); trackHistory(); return; }
    undoStack.push_back (committed);
    const auto target = redoStack.back();
    redoStack.pop_back();
    applyUndoState (target);
}

void MirrorProcessor::rebuildCurve()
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
    lastBreath = breathParam->load();
    lastEss = essParam->load();
    curveDirty = false;
    exportReady = false;
    lastEditTime = juce::Time::getMillisecondCounter();
    ++generation;
}

void MirrorProcessor::timerCallback()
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

    if (curveDirty || ! juce::approximatelyEqual (breathParam->load(), lastBreath)
        || ! juce::approximatelyEqual (essParam->load(), lastEss))
        rebuildCurve();

    // Make the doubles again once the knobs that shape them have settled.
    {
        const auto now = juce::Time::getMillisecondCounter();
        const auto ms = mirrorSettings();
        if (! ms.sameAs (pendingSettings)) { pendingSettings = ms; settingsChangedAt = now; }
        if ((! haveRendered || ! ms.sameAs (renderedSettings)) && now - settingsChangedAt >= 350)
        {
            launchRender();
            return;
        }
    }

    // Once the knobs have stopped moving, write the leveled WAV for drag and drop.
    if (dubsReady.load() && ! exportReady.load() && exportedGeneration != generation.load()
        && juce::Time::getMillisecondCounter() - lastEditTime > exportDelayMs)
        launchExport();
}

void MirrorProcessor::launchAnalysis()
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
            lastBreath = breathParam->load();
            lastEss = essParam->load();
        }
        take = std::move (mono);
        takeRate = sr;
        model = {};
        haveRendered = false;
        stage = Stage::ready;
        freeChunks();
        lastEditTime = juce::Time::getMillisecondCounter();
        ++generation;
        progress = 1.0;
        busy = false;
    });
}

void MirrorProcessor::launchRender()
{
    busy = true;
    renderBusy = true;
    renderProgress = 0.0;
    const auto settings = mirrorSettings();
    renderedSettings = pendingSettings = settings;
    haveRendered = true;
    const auto id = captureId;
    pool.addJob ([this, settings, id]
    {
        auto finish = [this] { renderPhase = 0; renderBusy = false; busy = false; };
        // The take: in memory after a capture, otherwise from Capturas (a reopened song).
        if (take.empty())
        {
            renderPhase = 1;
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (dataFolder().getChildFile ("Capturas").getChildFile (id + ".wav")));
            if (reader == nullptr || reader->lengthInSamples <= 0) { finish(); return; }
            const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
            juce::AudioBuffer<float> buf (channels, (int) reader->lengthInSamples);
            reader->read (&buf, 0, buf.getNumSamples(), 0, true, channels > 1);
            take.resize ((size_t) buf.getNumSamples());
            for (int i = 0; i < buf.getNumSamples(); ++i)
                take[(size_t) i] = channels > 1 ? 0.5f * (buf.getSample (0, i) + buf.getSample (1, i)) : buf.getSample (0, i);
            takeRate = reader->sampleRate;
        }
        LevelEngine::Analysis a;
        {
            const juce::ScopedLock l (analysisLock);
            a = analysis;
        }
        if (! a.isValid() || take.empty()) { finish(); return; }
        const auto len = (juce::int64) take.size();
        if (! settings.guitar && (! model.isValid() || modelId != id))
        {
            renderPhase = 1;
            model = MirrorEngine::analyse (take.data(), len, a.sampleRate, a.hop, a.kind, &cancelFlag, &renderProgress);
            modelId = id;
            if (cancelFlag.load()) { model = {}; finish(); return; }
        }
        renderPhase = 2;
        renderProgress = 0.0;
        auto res = MirrorEngine::render (take.data(), len, model, a, settings, &cancelFlag, &renderProgress);
        if (cancelFlag.load() || ! res.isValid()) { finish(); return; }
        auto d = std::make_shared<Dubs>();
        d->length = (juce::int64) res.left.size();
        const int hop = res.hop;
        const auto frames = (size_t) (d->length / hop + 1);
        d->peakL.assign (frames, 0);
        d->peakR.assign (frames, 0);
        for (juce::int64 i = 0; i < d->length; ++i)
        {
            const auto f = (size_t) (i / hop);
            d->peakL[f] = juce::jmax (d->peakL[f], LevelEngine::encodePeak (std::abs (res.left[(size_t) i])));
            d->peakR[f] = juce::jmax (d->peakR[f], LevelEngine::encodePeak (std::abs (res.right[(size_t) i])));
        }
        d->res = std::move (res);
        {
            const juce::SpinLock::ScopedLockType dl (dubLock);
            std::swap (dubs, d);
        }
        d.reset(); // the old doubles are freed here, not on the audio thread
        dubsReady = true;
        exportReady = false;
        lastEditTime = juce::Time::getMillisecondCounter();
        ++generation;
        finish();
    });
}

void MirrorProcessor::launchExport()
{
    busy = true;
    exportedGeneration = generation.load();
    std::vector<float> lin;
    int curveHop = 0;
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        if (curve == nullptr) { busy = false; return; }
        lin = curve->lin;
        curveHop = curve->hop;
    }
    const auto origin = juce::jmax ((juce::int64) 0, captureOrigin.load());
    const auto target = getExportFile();
    const int gen = exportedGeneration;
    const float w = widthParam->load() / 100.0f;
    const float volL = juce::Decibels::decibelsToGain (volParam[1]->load());
    const float volR = juce::Decibels::decibelsToGain (volParam[2]->load());
    const double sr = captureRate > 0.0 ? captureRate : currentRate;
    pool.addJob ([this, lin = std::move (lin), curveHop, origin, target, gen, w, volL, volR, sr]
    {
        juce::AudioBuffer<float> block (2, 8192);
        target.getParentDirectory().createDirectory();
        const auto temp = target.getSiblingFile (target.getFileNameWithoutExtension() + ".tmp");
        temp.deleteFile();
        bool ok = false;
        {
            juce::WavAudioFormat wav;
            auto stream = temp.createOutputStream();
            if (stream == nullptr) { busy = false; return; }
            std::unique_ptr<juce::OutputStream> os (stream.release());
            std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (os.get(), sr, 2, 32, {}, 0));
            if (wr == nullptr) { busy = false; return; }
            os.release();
            // Starts at the beginning of the song, so it lands in place when dragged to bar 1.
            block.clear();
            for (auto left = origin; left > 0;)
            {
                const int count = (int) juce::jmin<juce::int64> (left, 8192);
                wr->writeFromAudioSampleBuffer (block, 0, count);
                left -= count;
            }
            std::shared_ptr<Dubs> dd;
            {
                const juce::SpinLock::ScopedLockType dl (dubLock);
                dd = dubs;
            }
            if (dd == nullptr) { busy = false; return; }
            const auto& R = dd->res;
            const float a = 0.5f + 0.5f * w, b = 0.5f - 0.5f * w;
            for (juce::int64 done = 0; done < dd->length;)
            {
                if (cancelFlag.load()) { busy = false; return; }
                const int count = (int) juce::jmin<juce::int64> (8192, dd->length - done);
                for (int i = 0; i < count; ++i)
                {
                    const auto p = done + i;
                    const float gl = LevelEngine::gainAt (lin, curveHop, (juce::int64) (MirrorEngine::frameValueAt (R.srcLeft, R.hop, p) * R.hop));
                    const float gr = LevelEngine::gainAt (lin, curveHop, (juce::int64) (MirrorEngine::frameValueAt (R.srcRight, R.hop, p) * R.hop));
                    const float l = R.left[(size_t) p] * gl * volL, r = R.right[(size_t) p] * gr * volR;
                    block.setSample (0, i, l * a + r * b);
                    block.setSample (1, i, r * a + l * b);
                }
                wr->writeFromAudioSampleBuffer (block, 0, count);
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
bool MirrorProcessor::isAudioFile (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("wav;aif;aiff;flac;mp3;m4a;caf;ogg");
}

double MirrorProcessor::getLocateSeconds() const noexcept
{
    return liveFrames.load() * LevelEngine::hopSeconds;
}

void MirrorProcessor::loadFile (const juce::File& file)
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
        take = std::move (mono);
        takeRate = sr;
        model = {};
        haveRendered = false;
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
        lastBreath = breathParam->load();
        lastEss = essParam->load();
        ++generation;
        progress = 1.0;
        stage = Stage::locating;
        busy = false;
    });
}

void MirrorProcessor::collectLocateFrames()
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

void MirrorProcessor::launchLocate()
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
bool MirrorProcessor::getDisplay (Display& d, int& gen) const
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
        const juce::SpinLock::ScopedLockType dl (dubLock);
        if (dubs != nullptr) { d.peakL = dubs->peakL; d.peakR = dubs->peakR; d.srcL = dubs->res.srcLeft; d.srcR = dubs->res.srcRight; }
        else { d.peakL.clear(); d.peakR.clear(); d.srcL.clear(); d.srcR.clear(); }
    }
    {
        const juce::SpinLock::ScopedLockType sl (curveLock);
        if (curve != nullptr) d.curveDb = curve->db; else d.curveDb.clear();
    }
    return true;
}

int MirrorProcessor::copyLivePeaks (std::vector<std::uint8_t>& dest) const
{
    const int hop = liveHop.load();
    const auto frames = (size_t) juce::jmin<juce::int64> ((juce::int64) livePeaks.size(), (captureLength.load() + hop - 1) / hop);
    dest.assign (livePeaks.begin(), livePeaks.begin() + (std::ptrdiff_t) frames);
    return hop;
}

juce::File MirrorProcessor::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Mirror");
}

juce::File MirrorProcessor::getExportFile() const
{
    return dataFolder().getChildFile ("LACH Mirror " + captureId + " dobles.wav");
}

void MirrorProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        if (stage.load() == Stage::ready)
        {
            const juce::ScopedLock l (analysisLock);
            if (analysis.isValid())
            {
                auto* e = xml->createNewChildElement ("LACHMirrorAnalysis");
                e->setAttribute ("captureId", captureId);
                e->setAttribute ("origin", juce::String (captureOrigin.load()));
                e->addTextElement (analysis.toMemory().toBase64Encoding());
            }
        }
        copyXmlToBinary (*xml, dest);
    }
}

void MirrorProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    LevelEngine::Analysis restored;
    juce::String id;
    juce::int64 origin = 0;
    if (auto* e = xml->getChildByName ("LACHMirrorAnalysis"))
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
        take.clear();
        model = {};
        haveRendered = false;
        stage = Stage::ready;
        rebuildCurve();
    }
}

bool MirrorProcessor::waitUntilIdle (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < end)
    {
        timerCallback();
        const auto st = stage.load();
        if (! busy.load() && st != Stage::analysing && st != Stage::capturing
            && (st != Stage::ready || (haveRendered && mirrorSettings().sameAs (renderedSettings))))
            return true;
        juce::Thread::sleep (20);
    }
    return false;
}

juce::AudioProcessorEditor* MirrorProcessor::createEditor()
{
    return new MirrorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MirrorProcessor();
}
