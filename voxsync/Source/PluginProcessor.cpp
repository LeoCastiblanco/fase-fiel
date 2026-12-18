#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "ClipLocator.h"

namespace
{
    constexpr double maxCaptureSeconds = 600.0; // 10 minutes: a whole song
    constexpr double minCaptureSeconds = 0.5;
    constexpr double maxShiftSeconds = 0.25;

    /** All copies of the plugin share this: which copy is the GUIA. */
    struct GuideRegistry
    {
        std::mutex lock;
        std::vector<VoxSyncProcessor*> guides;
        std::atomic<int> count { 0 };
        std::atomic<float> level { 0.0f };

        static GuideRegistry& get()
        {
            static GuideRegistry r;
            return r;
        }
    };

    /** Every copy of the plugin, for the playlist. Changed and read on the message thread;
        the lock is there for hosts that create plugins elsewhere. */
    struct CopyRegistry
    {
        std::mutex lock;
        std::vector<VoxSyncProcessor*> copies;
        int nextNumber = 1;

        static CopyRegistry& get()
        {
            static CopyRegistry r;
            return r;
        }
    };

    float peakOf (const float* x, int n)
    {
        float p = 0.0f;
        for (int i = 0; i < n; ++i) p = juce::jmax (p, std::abs (x[i]));
        return p;
    }
}

VoxSyncProcessor::VoxSyncProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Voz", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Salida", juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Guia", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "VoxSync", createLayout())
{
    strengthParam = apvts.getRawParameterValue ("strength");
    flexParam     = apvts.getRawParameterValue ("flex");
    outputParam   = apvts.getRawParameterValue ("output");
    listenParam   = apvts.getRawParameterValue ("listen");
    roleParam     = apvts.getRawParameterValue ("role");
    modeParam     = apvts.getRawParameterValue ("stretchMode");
    {
        auto& all = CopyRegistry::get();
        const std::lock_guard<std::mutex> l (all.lock);
        copyNumber = all.nextNumber++;
        all.copies.push_back (this);
    }
    startTimerHz (10);
}

VoxSyncProcessor::~VoxSyncProcessor()
{
    stopTimer();
    {
        auto& all = CopyRegistry::get();
        const std::lock_guard<std::mutex> l (all.lock);
        all.copies.erase (std::remove (all.copies.begin(), all.copies.end(), this), all.copies.end());
        if (all.copies.empty()) all.nextNumber = 1;
    }
    cancelBackgroundWork();
    auto& reg = GuideRegistry::get();
    const std::lock_guard<std::mutex> l (reg.lock);
    reg.guides.erase (std::remove (reg.guides.begin(), reg.guides.end(), this), reg.guides.end());
    reg.count = (int) reg.guides.size();
}

bool VoxSyncProcessor::sharedGuideAvailable() noexcept { return GuideRegistry::get().count.load() > 0; }
float VoxSyncProcessor::sharedGuideLevel() noexcept { return GuideRegistry::get().level.load(); }

std::vector<VoxSyncProcessor*> VoxSyncProcessor::allCopies()
{
    auto& all = CopyRegistry::get();
    const std::lock_guard<std::mutex> l (all.lock);
    return all.copies;
}

void VoxSyncProcessor::updateTrackProperties (const TrackProperties& p)
{
    trackName = p.name.trim();
    trackColour = p.colour;
}

juce::String VoxSyncProcessor::getTrackLabel() const
{
    return trackName.isNotEmpty() ? trackName : "PISTA " + juce::String (copyNumber);
}

juce::Colour VoxSyncProcessor::getTrackColour() const { return trackColour; }

bool VoxSyncProcessor::anyCapturing()
{
    for (auto* p : allCopies())
        if (! p->isGuideRole() && (p->getStage() == Stage::armed || p->getStage() == Stage::capturing))
            return true;
    return false;
}

int VoxSyncProcessor::captureAll()
{
    const bool stopping = anyCapturing();
    int changed = 0;
    for (auto* p : allCopies())
    {
        if (p->isGuideRole()) continue;
        const auto st = p->getStage();
        if (stopping)
        {
            if (st == Stage::armed || st == Stage::capturing) { p->stopCapture(); ++changed; }
        }
        else if (st != Stage::analysing)
        {
            p->startCapture();
            ++changed;
        }
    }
    return changed;
}

int VoxSyncProcessor::alignAll()
{
    int changed = 0;
    for (auto* p : allCopies())
        if (! p->isGuideRole() && (p->getStage() == Stage::ready || p->getStage() == Stage::failed))
        {
            p->realign();
            ++changed;
        }
    return changed;
}

double VoxSyncProcessor::getGuideRecordedSeconds() const noexcept
{
    return (double) guideRecorded.load() / juce::jmax (1.0, currentRate);
}

void VoxSyncProcessor::updateRole()
{
    auto& reg = GuideRegistry::get();
    if (isGuideRole() && ! registeredAsGuide.load())
    {
        cancelBackgroundWork();
        {
            const juce::SpinLock::ScopedLockType sl (renderLock);
            rendered.reset();
        }
        stage = Stage::empty;
        ensureCapacity (currentRate);   // the audio thread is not writing (buffers not ready yet)
        std::fill (guidePeaks.begin(), guidePeaks.end(), 0.0f);
        std::fill (guideCovered.begin(), guideCovered.end(), (uint8_t) 0);
        guideRecorded = 0;
        captureLength = 0;
        captureOrigin = 0;
        captureRate = currentRate;
        ++renderGeneration;
        guideBuffersReady = true;
        const std::lock_guard<std::mutex> l (reg.lock);
        reg.guides.push_back (this);
        reg.count = (int) reg.guides.size();
        registeredAsGuide = true;
    }
    else if (! isGuideRole() && registeredAsGuide.load())
    {
        guideBuffersReady = false;
        {
            const std::lock_guard<std::mutex> l (reg.lock);
            reg.guides.erase (std::remove (reg.guides.begin(), reg.guides.end(), this), reg.guides.end());
            reg.count = (int) reg.guides.size();
        }
        registeredAsGuide = false;
        captureLength = 0;
        ++renderGeneration;
    }
}

bool VoxSyncProcessor::copyRecordedGuide (juce::int64 start, juce::int64 length, double rate, float* dest) const
{
    if (! juce::approximatelyEqual (rate, currentRate) || ! guideBuffersReady.load()) return false;
    const auto recorded = guideRecorded.load();
    float peak = 0.0f;
    for (juce::int64 i = 0; i < length; ++i)
    {
        const auto idx = start + i;
        const float v = (idx >= 0 && idx < recorded) ? guideCap[(size_t) idx] : 0.0f;
        dest[i] = v;
        peak = juce::jmax (peak, std::abs (v));
    }
    return peak > 1.0e-4f; // the guide actually sang in this section
}

double VoxSyncProcessor::guideCoverage (juce::int64 start, juce::int64 length, double rate,
                                        const std::vector<float>* mask) const
{
    if (! juce::approximatelyEqual (rate, currentRate) || ! guideBuffersReady.load() || length <= 0) return 0.0;
    juce::int64 total = 0, covered = 0;
    for (juce::int64 k = 0; k * peakResolution < length; ++k)
    {
        if (mask != nullptr && (k >= (juce::int64) mask->size() || (*mask)[(size_t) k] < 0.003f)) continue;  // silent there
        const auto b = (start + k * peakResolution) / peakResolution;
        ++total;
        if (b >= 0 && b < (juce::int64) guideCovered.size() && guideCovered[(size_t) b] != 0) ++covered;
    }
    return total > 0 ? (double) covered / (double) total : 0.0;
}

double VoxSyncProcessor::sharedGuideCoverage (juce::int64 start, juce::int64 length, double rate,
                                              const std::vector<float>* mask)
{
    auto& reg = GuideRegistry::get();
    const std::lock_guard<std::mutex> l (reg.lock);
    double best = 0.0;
    for (auto* g : reg.guides)
        best = juce::jmax (best, g->guideCoverage (start, length, rate, mask));
    return best;
}

bool VoxSyncProcessor::fetchSharedGuide (juce::int64 start, juce::int64 length, double rate, float* dest)
{
    auto& reg = GuideRegistry::get();
    const std::lock_guard<std::mutex> l (reg.lock);
    for (auto* g : reg.guides)
        if (g->copyRecordedGuide (start, length, rate, dest))
            return true;
    return false;
}

juce::AudioProcessorValueTreeState::ParameterLayout VoxSyncProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (juce::roundToInt (v)) + " %"; });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "strength", 1 }, "Fuerza",
                                                       NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "flex", 1 }, "Flexibilidad",
                                                       NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pct));   // LEO: as tight to the guide as possible
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Salida",
                                                       NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "listen", 1 }, "Escuchar alineada", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "role", 1 }, "Rol",
                                                        StringArray { "DOBLE", String::fromUTF8 ("GUÍA") }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "stretchMode", 1 }, "Estirado",
                                                        StringArray { "VOZ", "SUAVE" }, 0));
    return layout;
}

bool VoxSyncProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    if (in != out) return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto side = layouts.getChannelSet (true, 1);
        if (! side.isDisabled() && side != juce::AudioChannelSet::mono() && side != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void VoxSyncProcessor::prepareToPlay (double sampleRate, int)
{
    currentRate = sampleRate;
    outGain.reset (sampleRate, 0.05);
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    // A capture made at another sample rate no longer lines up: start over.
    if (captureRate > 0.0 && ! juce::approximatelyEqual (captureRate, sampleRate) && stage.load() != Stage::empty)
    {
        cancelBackgroundWork();
        const juce::SpinLock::ScopedLockType sl (renderLock);
        rendered.reset();
        stage = Stage::empty;
        captureLength = 0;
    }
}

void VoxSyncProcessor::ensureCapacity (double sr)
{
    const auto needed = (size_t) (sr * maxCaptureSeconds);
    if (guideCap.size() != needed)
    {
        guideCap.assign (needed, 0.0f);
        dubCap.assign (needed, 0.0f);
        guidePeaks.assign (needed / peakResolution + 1, 0.0f);
        dubPeaks.assign (needed / peakResolution + 1, 0.0f);
        guideCovered.assign (needed / peakResolution + 1, 0);
    }
}

//==============================================================================
void VoxSyncProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    auto mainBus = getBusBuffer (buffer, true, 0);
    const int numOut = getMainBusNumOutputChannels();

    // Where are we on the song timeline?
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
            if (auto bpm = info->getBpm(); bpm && *bpm > 1.0) hostBpm = *bpm;
            if (auto sig = info->getTimeSignature(); sig && sig->numerator > 0 && sig->denominator > 0)
            {
                sigNum = sig->numerator;
                sigDen = sig->denominator;
            }
            if (auto ppq = info->getPpqPosition()) { hostPpq = *ppq; musicalKnown = true; }
            else hostPpq = (double) pos / currentRate * hostBpm.load() / 60.0;
        }
    }
    freeRunningPos = pos + n;
    hostPlaying = playing;
    lastTimelinePos = pos;

    // Mono versions of both voices.
    const float* guideCh[2] = { nullptr, nullptr };
    int numGuide = 0;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto side = getBusBuffer (buffer, true, 1);
        numGuide = juce::jmin (2, side.getNumChannels());
        for (int c = 0; c < numGuide; ++c) guideCh[c] = side.getReadPointer (c);
    }
    const int numDub = juce::jmin (2, mainBus.getNumChannels());

    auto guideAt = [&] (int i)
    {
        if (numGuide == 0) return 0.0f;
        return numGuide == 1 ? guideCh[0][i] : 0.5f * (guideCh[0][i] + guideCh[1][i]);
    };
    auto dubAt = [&] (int i)
    {
        if (numDub == 0) return 0.0f;
        return numDub == 1 ? mainBus.getSample (0, i) : 0.5f * (mainBus.getSample (0, i) + mainBus.getSample (1, i));
    };

    // Meters.
    {
        float gp = 0.0f, dp = 0.0f;
        for (int c = 0; c < numGuide; ++c) gp = juce::jmax (gp, peakOf (guideCh[c], n));
        for (int c = 0; c < numDub; ++c) dp = juce::jmax (dp, peakOf (mainBus.getReadPointer (c), n));
        guideMeter = juce::jmax (gp, guideMeter.load() * 0.9f);
        dubMeter   = juce::jmax (dp, dubMeter.load() * 0.9f);
    }

    // A dragged-in file is waiting to be found in the song: listen to the track.
    if (locatingActive.load())
    {
        const float* chs[2] = { mainBus.getReadPointer (0), numDub > 1 ? mainBus.getReadPointer (1) : nullptr };
        feedLocator (chs, numDub, n, pos, playing);
    }

    // GUIA mode: record this track against the song timeline for the DOBLE copies, and
    // let the audio through untouched.
    if (isGuideRole())
    {
        if (guideBuffersReady.load())
        {
            GuideRegistry::get().level = guideMeter.load() > dubMeter.load() ? guideMeter.load() : dubMeter.load();
            if (playing && pos >= 0)
            {
                const auto capacity = (juce::int64) guideCap.size();
                auto furthest = guideRecorded.load();
                for (int i = 0; i < n; ++i)
                {
                    const auto idx = pos + i;
                    if (idx >= capacity) break;
                    const float d = dubAt (i);
                    guideCap[(size_t) idx] = d;
                    const auto p = (size_t) (idx / peakResolution);
                    if (idx % peakResolution == 0) guidePeaks[p] = 0.0f;
                    guidePeaks[p] = juce::jmax (guidePeaks[p], std::abs (d));
                    guideCovered[p] = 1;
                    furthest = juce::jmax (furthest, idx + 1);
                }
                // Anything skipped over (the song started later than 0:00) counts as silence.
                guideRecorded = furthest;
                captureLength = furthest;
                guideDirty = true;
            }
        }
        for (int c = numOut; c < buffer.getNumChannels(); ++c)
            buffer.clear (c, 0, n);
        return;
    }

    // Capture.
    auto st = stage.load();
    if (st == Stage::armed && playing && ! guideCap.empty())
    {
        captureOrigin = pos;
        captureLength = 0;
        captureRate = currentRate;
        guideSeenPeak = 0.0f;
        usedSidechain = false;
        missingGuide = false;
        stage = st = Stage::capturing;
    }

    if (st == Stage::capturing)
    {
        if (! playing)
        {
            stopCapture();
            st = stage.load();
        }
        else
        {
            const auto capacity = (juce::int64) guideCap.size();
            const juce::int64 start = pos - captureOrigin.load();
            juce::int64 furthest = captureLength.load();
            for (int i = 0; i < n; ++i)
            {
                const auto idx = start + i;
                if (idx < 0 || idx >= capacity) continue;
                const float g = guideAt (i), d = dubAt (i);
                guideCap[(size_t) idx] = g;
                dubCap[(size_t) idx] = d;
                guideSeenPeak = juce::jmax (guideSeenPeak, std::abs (g));
                if (guideSeenPeak > 1.0e-4f) usedSidechain = true;
                const auto p = (size_t) (idx / peakResolution);
                if (idx % peakResolution == 0) { guidePeaks[p] = 0.0f; dubPeaks[p] = 0.0f; }
                guidePeaks[p] = juce::jmax (guidePeaks[p], std::abs (g));
                dubPeaks[p]   = juce::jmax (dubPeaks[p], std::abs (d));
                furthest = juce::jmax (furthest, idx + 1);
            }
            captureLength = furthest;
            missingGuide = (double) furthest > currentRate * 2.0 && guideSeenPeak < 1.0e-4f && ! sharedGuideAvailable();
            if (start + n >= capacity)
            {
                stopCapture();   // memory full (10 minutes)
                st = stage.load();
            }
        }
    }

    // Playback: replace the track with the aligned dub inside the captured section.
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
    bool replaced = false;
    if (st == Stage::ready && playing && listenParam->load() > 0.5f)
    {
        const juce::SpinLock::ScopedTryLockType tl (renderLock);
        if (tl.isLocked() && rendered != nullptr && rendered->audio != nullptr && ! rendered->audio->empty())
        {
            const auto& a = *rendered->audio;
            const auto len = (juce::int64) a.size();
            const juce::int64 start = pos - captureOrigin.load();
            if (start < len && start + n > 0)
            {
                replaced = true;
                for (int i = 0; i < n; ++i)
                {
                    const auto idx = start + i;
                    const bool inside = idx >= 0 && idx < len;
                    const float g = outGain.getNextValue();
                    for (int c = 0; c < numOut; ++c)
                    {
                        const float v = inside ? a[(size_t) idx] : mainBus.getSample (juce::jmin (c, numDub - 1), i);
                        mainBus.setSample (c, i, v * g);
                    }
                }
            }
        }
    }

    if (! replaced)
    {
        if (outGain.isSmoothing())
            for (int i = 0; i < n; ++i)
            {
                const float g = outGain.getNextValue();
                for (int c = 0; c < numOut; ++c) mainBus.setSample (c, i, mainBus.getSample (c, i) * g);
            }
        else
            mainBus.applyGain (outGain.getTargetValue());
    }

    // Output meter.
    for (int c = 0; c < 2; ++c)
    {
        const int src = juce::jmin (c, numOut - 1);
        const float pk = src >= 0 ? peakOf (mainBus.getReadPointer (src), n) : 0.0f;
        if (pk >= 1.0f) outClipped = true;
        outMeter[c] = juce::jmax (pk, outMeter[c].load() * 0.9f);
    }

    for (int c = numOut; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);
}

//==============================================================================
void VoxSyncProcessor::cancelBackgroundWork()
{
    cancelFlag = true;
    pool.removeAllJobs (true, 20000);
    cancelFlag = false;
    busy = false;
}

void VoxSyncProcessor::startCapture()
{
    locatingActive = false;
    cancelBackgroundWork();
    {
        const juce::SpinLock::ScopedLockType sl (renderLock);
        rendered.reset();
    }
    stage = Stage::empty;          // the audio thread leaves the buffers alone now
    ensureCapacity (currentRate);
    std::fill (guidePeaks.begin(), guidePeaks.end(), 0.0f);
    std::fill (dubPeaks.begin(), dubPeaks.end(), 0.0f);
    captureLength = 0;
    exportReady = false;
    path = {};
    setMoves ({});
    captureId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
    ++renderGeneration;
    stage = Stage::armed;
}

void VoxSyncProcessor::stopCapture()
{
    const auto st = stage.load();
    if (st == Stage::armed)
    {
        stage = Stage::empty;
        return;
    }
    if (st != Stage::capturing) return;

    if ((double) captureLength.load() < captureRate * minCaptureSeconds)
    {
        stage = Stage::armed; // too short: keep waiting for a proper take
        return;
    }
    wantAnalyse = true;
    stage = Stage::analysing; // the timer picks it up on the message thread
}

void VoxSyncProcessor::realign()
{
    const auto st = stage.load();
    if (st != Stage::ready && st != Stage::failed) return;
    cancelBackgroundWork();
    wantAnalyse = true;
    stage = Stage::analysing;
}

void VoxSyncProcessor::clearAll()
{
    locatingActive = false;
    cancelBackgroundWork();
    {
        const juce::SpinLock::ScopedLockType sl (renderLock);
        rendered.reset();
    }
    stage = Stage::empty;
    captureLength = 0;
    exportReady = false;
    path = {};
    captureId = {};
    setMoves ({});
    setPins ({});
    ++renderGeneration;
}

std::vector<AlignEngine::ManualMove> VoxSyncProcessor::getMoves() const
{
    const juce::SpinLock::ScopedLockType sl (movesLock);
    return moves;
}

void VoxSyncProcessor::setMoves (std::vector<AlignEngine::ManualMove> m)
{
    {
        const juce::SpinLock::ScopedLockType sl (movesLock);
        moves = std::move (m);
    }
    ++movesVersion;
}

double VoxSyncProcessor::manualShiftAt (double t) const
{
    // Same shape as AlignEngine::applyMoves, without the ramps' smoothing detail mattering here.
    double total = 0.0;
    for (const auto& mv : getMoves())
    {
        const double ramp = juce::jmax (0.03, 3.0 * std::abs (mv.shift));
        double w = 1.0;
        if (t < mv.start)    w = 1.0 - (mv.start - t) / ramp;
        else if (t > mv.end) w = 1.0 - (t - mv.end) / ramp;
        w = juce::jlimit (0.0, 1.0, w);
        total += w * w * (3.0 - 2.0 * w) * mv.shift;
    }
    return total;
}

void VoxSyncProcessor::setPins (std::vector<AlignEngine::WarpPin> p)
{
    {
        const juce::SpinLock::ScopedLockType sl (movesLock);
        pins = std::move (p);
    }
    ++movesVersion;
}

std::vector<AlignEngine::WarpPin> VoxSyncProcessor::getPins() const
{
    const juce::SpinLock::ScopedLockType sl (movesLock);
    return pins;
}

std::vector<AlignEngine::WarpMarker> VoxSyncProcessor::getWarpMarkers() const
{
    const juce::SpinLock::ScopedLockType sl (shownLock);
    return shownMarkers;
}

double VoxSyncProcessor::dubSecondsAt (double outSec) const
{
    const juce::SpinLock::ScopedLockType sl (shownLock);
    if (shownMap.empty() || shownRate <= 0.0) return outSec;
    return AlignEngine::mapAt (shownMap, shownHop, outSec * shownRate) / shownRate;
}

/** Hand moves and warp pins as one undoable step. */
struct VoxSyncProcessor::MovesAction : public juce::UndoableAction
{
    MovesAction (VoxSyncProcessor& p, std::vector<AlignEngine::ManualMove> nextMoves, std::vector<AlignEngine::WarpPin> nextPins)
        : proc (p), before (p.getMoves()), after (std::move (nextMoves)), pinsBefore (p.getPins()), pinsAfter (std::move (nextPins)) {}
    bool perform() override { proc.setMoves (after); proc.setPins (pinsAfter); return true; }
    bool undo() override    { proc.setMoves (before); proc.setPins (pinsBefore); return true; }
    int getSizeInUnits() override { return 1; }
    VoxSyncProcessor& proc;
    std::vector<AlignEngine::ManualMove> before, after;
    std::vector<AlignEngine::WarpPin> pinsBefore, pinsAfter;
};

void VoxSyncProcessor::setEditsUndoable (std::vector<AlignEngine::ManualMove> nextMoves, std::vector<AlignEngine::WarpPin> nextPins, const juce::String& name)
{
    undoManager.beginNewTransaction (name);
    undoManager.perform (new MovesAction (*this, std::move (nextMoves), std::move (nextPins)));
}

void VoxSyncProcessor::setMovesUndoable (std::vector<AlignEngine::ManualMove> next, const juce::String& name)
{
    setEditsUndoable (std::move (next), getPins(), name);
}

void VoxSyncProcessor::setWarpPin (double dubSec, double outSec, const juce::String& undoName)
{
    auto p = getPins();
    bool found = false;
    for (auto& pin : p)
        if (std::abs (pin.dubSec - dubSec) < 0.015) { pin.outSec = outSec; found = true; break; }
    if (! found) p.push_back ({ dubSec, outSec });
    setEditsUndoable (getMoves(), std::move (p), undoName);
}

bool VoxSyncProcessor::removeWarpPin (double dubSec, double tolerance)
{
    auto p = getPins();
    int best = -1;
    for (int i = 0; i < (int) p.size(); ++i)
        if (std::abs (p[(size_t) i].dubSec - dubSec) <= tolerance
            && (best < 0 || std::abs (p[(size_t) i].dubSec - dubSec) < std::abs (p[(size_t) best].dubSec - dubSec)))
            best = i;
    if (best < 0) return false;
    p.erase (p.begin() + best);
    setEditsUndoable (getMoves(), std::move (p), juce::String::fromUTF8 ("Quitar punto warp"));
    return true;
}

void VoxSyncProcessor::addMove (double start, double end, double shift)
{
    if (end <= start || std::abs (shift) < 0.0005) return;
    auto m = getMoves();
    // Moving the same piece again adds up instead of stacking a second move.
    for (auto& mv : m)
        if (std::abs (mv.start - start) < 0.002 && std::abs (mv.end - end) < 0.002)
        {
            mv.shift += shift;
            setMovesUndoable (std::move (m), juce::String::fromUTF8 ("Mover pedazo"));
            return;
        }
    m.push_back ({ start, end, shift });
    setMovesUndoable (std::move (m), juce::String::fromUTF8 ("Mover pedazo"));
}

void VoxSyncProcessor::removeMovesIn (double start, double end)
{
    auto m = getMoves();
    const auto before = m.size();
    m.erase (std::remove_if (m.begin(), m.end(), [=] (const AlignEngine::ManualMove& mv) { return mv.end > start && mv.start < end; }), m.end());
    if (m.size() != before) setMovesUndoable (std::move (m), juce::String::fromUTF8 ("Quitar ajuste a mano"));
}

/** BORRAR as an undoable step: undo reloads the take from the saved captures. */
struct VoxSyncProcessor::ClearAction : public juce::UndoableAction
{
    ClearAction (VoxSyncProcessor& p) : proc (p),
        id (p.captureId), origin (p.captureOrigin.load()), length (p.captureLength.load()), rate (p.captureRate),
        handMoves (p.getMoves()), warpPins (p.getPins()) {}

    bool perform() override { proc.clearAll(); return true; }
    bool undo() override
    {
        if (id.isEmpty() || length <= 0 || rate <= 0.0) return false;
        proc.captureOrigin = origin;
        proc.loadCapturesFromDisk (id, rate, length);
        proc.setMoves (handMoves);
        proc.setPins (warpPins);
        return true;
    }
    int getSizeInUnits() override { return 10; }
    std::vector<AlignEngine::ManualMove> handMoves;
    std::vector<AlignEngine::WarpPin> warpPins;

    VoxSyncProcessor& proc;
    juce::String id;
    juce::int64 origin, length;
    double rate;
};

void VoxSyncProcessor::clearAllUndoable()
{
    const auto st = stage.load();
    const bool saved = (st == Stage::ready || st == Stage::failed) && captureId.isNotEmpty()
                       && dataFolder().getChildFile ("Capturas").getChildFile (captureId + " voz.wav").existsAsFile();
    if (! saved) { clearAll(); return; }
    undoManager.beginNewTransaction (juce::String::fromUTF8 ("Borrar"));
    undoManager.perform (new ClearAction (*this));
}

void VoxSyncProcessor::timerCallback()
{
    if (busy.load()) return;
    updateRole();
    if (locatingActive.load())
    {
        launchLocate();
        if (busy.load()) return;
    }
    if (isGuideRole())
    {
        if (pendingGuideId.isNotEmpty() && guideBuffersReady.load() && ! hostPlaying.load())
        {
            restoreGuideFromDisk();
            return;
        }
        // Save the guide a second after the song stops, so it comes back with the song.
        stoppedTicks = hostPlaying.load() ? 0 : stoppedTicks + 1;
        if (guideDirty.load() && stoppedTicks >= 10 && ! locatingActive.load()) saveGuideSoon();
        return;
    }

    const auto st = stage.load();
    // A dragged-in voice was found in the song: align as soon as the guide covers it.
    if (st == Stage::waitingGuide)
    {
        if (sharedGuideCoverage (captureOrigin.load(), captureLength.load(), captureRate, &dubPeaks) >= 0.98)
        {
            wantAnalyse = true;
            stage = Stage::analysing;
            launchJob (true);
            wantAnalyse = false;
        }
        return;
    }
    if (st == Stage::analysing && wantAnalyse.exchange (false))
    {
        launchJob (true);
        return;
    }

    // FUERZA / FLEXIBILIDAD moved: render again with the same analysis (fast).
    if (st == Stage::ready && path.isValid()
        && (! juce::approximatelyEqual (strengthParam->load(), lastStrength)
            || ! juce::approximatelyEqual (flexParam->load(), lastFlex)
            || movesVersion.load() != lastMovesVersion))
        launchJob (false);
}

namespace
{
    std::atomic<int> heavyJobsRunning { 0 };
    constexpr int maxHeavyJobs = 2;
}

VoxSyncProcessor::HeavySlot::HeavySlot (const std::atomic<bool>& cancel)
{
    for (;;)
    {
        int n = heavyJobsRunning.load();
        if (n < maxHeavyJobs && heavyJobsRunning.compare_exchange_weak (n, n + 1)) { held = true; return; }
        if (cancel.load()) return;
        juce::Thread::sleep (20);
    }
}

VoxSyncProcessor::HeavySlot::~HeavySlot()
{
    if (held) --heavyJobsRunning;
}

void VoxSyncProcessor::launchJob (bool analyse)
{
    busy = true;
    AlignEngine::Settings s;
    s.strength = strengthParam->load() / 100.0f;
    s.flexibility = flexParam->load() / 100.0f;
    s.maxShiftSeconds = maxShiftSeconds;
    lastStrength = strengthParam->load();
    lastFlex = flexParam->load();
    // LEO: always the smooth (spectral, Complex Pro style) stretch; no option to choose.
    s.smoothStretch = true;
    lastMovesVersion = movesVersion.load();
    const auto handMoves = getMoves();
    const auto handPins = getPins();
    const auto length = (int) captureLength.load();
    const double sr = captureRate;
    const bool saveInputs = analyse;

    pool.addJob ([this, analyse, s, length, sr, saveInputs, handMoves, handPins]
    {
        // ALINEAR TODAS starts every copy at once: only two align at the same time,
        // the rest wait their turn, so the computer is never flooded.
        const HeavySlot slot (cancelFlag);
        if (analyse)
        {
            progress = 0.1;
            failReason = 0;
            // No guide on the sidechain: take it from the copy of the plugin in GUIA mode.
            if (! usedSidechain.load())
            {
                if (! fetchSharedGuide (captureOrigin.load(), length, sr, guideCap.data()))
                {
                    failReason = 1;
                    stage = Stage::failed;
                    busy = false;
                    return;
                }
                rebuildInputPeaks (length);
                ++renderGeneration;
            }
            auto p = AlignEngine::findPath (guideCap.data(), length, dubCap.data(), length, sr,
                                            s.maxShiftSeconds, &cancelFlag);
            if (cancelFlag.load()) { busy = false; return; }
            if (! p.isValid()) { failReason = 2; stage = Stage::failed; busy = false; return; }
            path = std::move (p);
        }

        progress = 0.7;
        auto map = AlignEngine::buildTimeMap (path, s);
        AlignEngine::applyMoves (map, path.hop, sr, handMoves);
        std::vector<double> onsets;
        for (float st : path.dubOnsets) onsets.push_back ((double) st * path.hop / sr);
        AlignEngine::applyWarps (map, path.hop, sr, onsets, handPins);
        {
            auto markers = AlignEngine::warpMarkers (map, path.hop, sr, onsets, handPins);
            const juce::SpinLock::ScopedLockType sl (shownLock);
            shownMap = map;
            shownMarkers = std::move (markers);
            shownHop = path.hop;
            shownRate = sr;
        }
        auto audio = AlignEngine::render (dubCap.data(), length, map, path.hop, length, sr, &cancelFlag, s.smoothStretch);
        if (cancelFlag.load() || audio.empty()) { busy = false; return; }

        auto r = std::make_unique<Rendered>();
        r->peaks.assign ((size_t) (length / peakResolution + 1), 0.0f);
        for (int i = 0; i < length && i < (int) audio.size(); ++i)
            r->peaks[(size_t) (i / peakResolution)] = juce::jmax (r->peaks[(size_t) (i / peakResolution)], std::abs (audio[(size_t) i]));
        auto shared = std::make_shared<const std::vector<float>> (std::move (audio));
        r->audio = shared;

        {
            const juce::SpinLock::ScopedLockType sl (renderLock);
            std::swap (rendered, r);
        }
        r.reset();
        ++renderGeneration;
        stage = Stage::ready;
        progress = 1.0;

        // The aligned take as a WAV you can drag into the song (starts at bar 1).
        exportReady = false;
        {
            const auto file = getExportFile();
            file.getParentDirectory().createDirectory();
            file.deleteFile();
            juce::WavAudioFormat wav;
            if (auto stream = file.createOutputStream())
            {
                std::unique_ptr<juce::OutputStream> os (stream.release());
                if (auto writer = std::unique_ptr<juce::AudioFormatWriter> (
                        wav.createWriterFor (os.get(), sr, 1, 24, {}, 0)))
                {
                    os.release(); // the writer owns the stream now
                    std::vector<float> silence (8192, 0.0f);
                    auto remaining = juce::jmax ((juce::int64) 0, captureOrigin.load());
                    while (remaining > 0)
                    {
                        const auto chunk = (int) juce::jmin<juce::int64> (remaining, (juce::int64) silence.size());
                        const float* ch[] = { silence.data() };
                        writer->writeFromFloatArrays (ch, 1, chunk);
                        remaining -= chunk;
                    }
                    const float* ch[] = { shared->data() };
                    writer->writeFromFloatArrays (ch, 1, (int) shared->size());
                }
            }
            exportReady = file.existsAsFile();
        }

        if (saveInputs)
        {
            saveCapturesToDisk();
            // Keep only what was sung: frees the rest of the 10-minute buffers.
            guideCap.resize ((size_t) length); guideCap.shrink_to_fit();
            dubCap.resize ((size_t) length);   dubCap.shrink_to_fit();
        }
        busy = false;
    });
}

//==============================================================================
bool VoxSyncProcessor::isAudioFileName (const juce::String& path)
{
    return juce::File (path).hasFileExtension ("wav;aif;aiff;flac;mp3;m4a;caf;ogg");
}

juce::String VoxSyncProcessor::loadAudioFile (const juce::File& file)
{
    if (! file.existsAsFile()) return juce::String::fromUTF8 ("NO ENCUENTRO EL ARCHIVO");
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr) return juce::String::fromUTF8 ("ESE ARCHIVO NO ES DE AUDIO");
    const double fileRate = reader->sampleRate;
    const auto len = reader->lengthInSamples;
    if (fileRate <= 0.0 || (double) len < fileRate * minCaptureSeconds)
        return juce::String::fromUTF8 ("EL ARCHIVO ES DEMASIADO CORTO");
    if ((double) len / fileRate > maxCaptureSeconds)
        return juce::String::fromUTF8 ("EL ARCHIVO DURA MÁS DE 10 MINUTOS");

    const int numCh = (int) juce::jlimit (1u, 2u, reader->numChannels);
    juce::AudioBuffer<float> buf (numCh, (int) len);
    reader->read (&buf, 0, (int) len, 0, true, numCh > 1);
    std::vector<float> mono ((size_t) len);
    for (int i = 0; i < (int) len; ++i)
        mono[(size_t) i] = numCh == 1 ? buf.getSample (0, i) : 0.5f * (buf.getSample (0, i) + buf.getSample (1, i));
    if (! juce::approximatelyEqual (fileRate, currentRate))
    {
        const auto outLen = (int) std::floor ((double) len * currentRate / fileRate);
        std::vector<float> out ((size_t) outLen, 0.0f);
        juce::LagrangeInterpolator interp;
        interp.process (fileRate / currentRate, mono.data(), out.data(), outLen, (int) len, 0);
        mono = std::move (out);
    }

    // Stop whatever was going on and start listening for this file.
    locatingActive = false;
    cancelBackgroundWork();
    {
        const juce::SpinLock::ScopedLockType sl (listenLock);
        listenBuf.assign ((size_t) (currentRate * 10.0), 0.0f);
        listenCount = 0;
        listenNext = -1;
        ++listenGen;
    }
    lastLocateTry = 0;
    const int hop = juce::jmax (1, juce::roundToInt (currentRate * ClipLocator::hopSeconds));
    fileClip = std::move (mono);
    fileEnv = ClipLocator::envelope (fileClip.data(), (juce::int64) fileClip.size(), hop);
    loadedFileName = file.getFileName();

    if (isGuideRole())
    {
        guideFileLocated = false;
        // Show it right away: where the guide already sounded here it is found now, otherwise it
        // goes at the start of the song until PLAY finds its place.
        if (guideBuffersReady.load())
        {
            provisionalOrigin = -1;
            busy = true;
            pool.addJob ([this] { findGuideFileInRecording(); busy = false; });
        }
    }
    else
    {
        {
            const juce::SpinLock::ScopedLockType sl (renderLock);
            rendered.reset();
        }
        stage = Stage::empty;          // the audio thread leaves the buffers alone now
        ensureCapacity (currentRate);
        const auto n = (juce::int64) juce::jmin (fileClip.size(), dubCap.size());
        std::copy (fileClip.begin(), fileClip.begin() + (std::ptrdiff_t) n, dubCap.begin());
        std::fill (guideCap.begin(), guideCap.begin() + (std::ptrdiff_t) n, 0.0f);
        rebuildInputPeaks (n);
        captureOrigin = 0;
        captureLength = n;
        captureRate = currentRate;
        exportReady = false;
        failReason = 0;
        path = {};
        setMoves ({});
        captureId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        ++renderGeneration;
        stage = Stage::locating;
    }
    locatingActive = true;
    return {};
}

void VoxSyncProcessor::feedLocator (const float* const* ch, int numCh, int n, juce::int64 pos, bool playing)
{
    const juce::SpinLock::ScopedTryLockType tl (listenLock);
    if (! tl.isLocked() || listenBuf.empty()) return;
    if (resetListen.exchange (false))
    {
        listenCount = 0;
        listenNext = -1;
        ++listenGen;
    }
    if (! playing || numCh <= 0) return;

    int count = listenCount.load();
    if (pos != listenNext.load() || count == 0)
    {
        if (count != 0) ++listenGen;   // the song jumped: start listening again
        count = 0;
        listenStart = pos;
    }
    const int cap = (int) listenBuf.size();
    const int m = juce::jmin (n, cap - count);
    for (int i = 0; i < m; ++i)
        listenBuf[(size_t) (count + i)] = numCh == 1 ? ch[0][i] : 0.5f * (ch[0][i] + ch[1][i]);
    listenCount = count + m;
    listenNext = pos + n;
}

void VoxSyncProcessor::launchLocate()
{
    const int count = listenCount.load();
    const int cap = (int) listenBuf.size();
    if (count < lastLocateTry) lastLocateTry = 0;              // started listening again
    if ((double) count < currentRate * 3.0) return;            // needs 3 seconds of the song
    if (count < cap && (double) (count - lastLocateTry) < currentRate) return;   // try once per second
    if (count >= cap && lastLocateTry >= cap)
    {
        resetListen = true;    // heard 10 s and still not sure: listen to a fresh piece
        lastLocateTry = 0;
        return;
    }
    lastLocateTry = count;
    const int gen = listenGen.load();
    const auto start = listenStart.load();
    busy = true;
    pool.addJob ([this, count, gen, start]
    {
        const int hop = juce::jmax (1, juce::roundToInt (currentRate * ClipLocator::hopSeconds));
        const auto r = ClipLocator::locate (listenBuf.data(), count, fileClip.data(), (juce::int64) fileClip.size(),
                                            fileEnv, hop);
        if (r.found && listenGen.load() == gen && locatingActive.load())
            applyLocatedFile (start - r.offset);
        busy = false;
    });
}

void VoxSyncProcessor::applyLocatedFile (juce::int64 origin)
{
    const auto len = (juce::int64) fileClip.size();
    if (isGuideRole())
    {
        placeGuideFile (origin, true);
        return;
    }

    // DOBLE: the file is now a take that starts at 'origin' on the song timeline.
    const auto n = juce::jmin (len, (juce::int64) dubCap.size());
    std::copy (fileClip.begin(), fileClip.begin() + (std::ptrdiff_t) n, dubCap.begin());
    std::fill (guideCap.begin(), guideCap.begin() + (std::ptrdiff_t) n, 0.0f);
    captureOrigin = origin;
    captureLength = n;
    captureRate = currentRate;
    usedSidechain = false;
    missingGuide = false;
    rebuildInputPeaks (n);
    locatingActive = false;
    ++renderGeneration;
    stage = Stage::waitingGuide;   // the timer starts the alignment once the guide covers it
}

//==============================================================================
void VoxSyncProcessor::rebuildGuidePeaks (juce::int64 from, juce::int64 to)
{
    const auto capacity = (juce::int64) guideCap.size();
    from = juce::jlimit ((juce::int64) 0, capacity, (from / peakResolution) * peakResolution);
    to = juce::jlimit ((juce::int64) 0, capacity, to);
    for (auto b = from; b < to; b += peakResolution)
    {
        float pk = 0.0f;
        for (auto i = b; i < juce::jmin (b + peakResolution, capacity); ++i) pk = juce::jmax (pk, std::abs (guideCap[(size_t) i]));
        guidePeaks[(size_t) (b / peakResolution)] = pk;
    }
}

void VoxSyncProcessor::placeGuideFile (juce::int64 origin, bool confirmed)
{
    if (! guideBuffersReady.load() || fileClip.empty()) return;
    const auto len = (juce::int64) fileClip.size();
    const auto capacity = (juce::int64) guideCap.size();

    // Shown at the start before PLAY and now found elsewhere: take it away from there first.
    const auto old = provisionalOrigin.load();
    if (old >= 0 && old != origin)
    {
        const auto a = juce::jmax ((juce::int64) 0, old), b = juce::jmin (old + len, capacity);
        for (auto i = a; i < b; ++i) guideCap[(size_t) i] = 0.0f;
        rebuildGuidePeaks (a, b);
    }
    for (juce::int64 i = 0; i < len; ++i)
    {
        const auto idx = origin + i;
        if (idx < 0) continue;
        if (idx >= capacity) break;
        guideCap[(size_t) idx] = fileClip[(size_t) i];
    }
    const auto a = juce::jmax ((juce::int64) 0, origin), end = juce::jmin (origin + len, capacity);
    rebuildGuidePeaks (a, end);
    if (confirmed)
        for (auto p = a / peakResolution; p * peakResolution < end; ++p) guideCovered[(size_t) p] = 1;
    if (end > guideRecorded.load()) guideRecorded = end;
    captureLength = guideRecorded.load();
    if (confirmed)
    {
        provisionalOrigin = -1;
        guideFileLocated = true;
        locatingActive = false;
    }
    else
    {
        provisionalOrigin = origin;   // PLAY keeps listening to confirm or move it
    }
    guideDirty = true;
    ++renderGeneration;
}

void VoxSyncProcessor::findGuideFileInRecording()
{
    // The guide already sounded on this track (recorded or restored): find the file in it now.
    const auto rec = guideRecorded.load();
    const auto win = (juce::int64) (currentRate * 10.0);
    if (rec >= win && ! fileClip.empty())
    {
        // The loudest 10 seconds that were really heard.
        const auto blocksPerWin = win / peakResolution;
        double best = -1.0;
        juce::int64 bestStart = -1;
        for (juce::int64 b = 0; (b + blocksPerWin) * peakResolution <= rec; b += blocksPerWin / 4)
        {
            double e = 0.0;
            bool heard = true;
            for (juce::int64 k = b; k < b + blocksPerWin; ++k)
            {
                heard = heard && guideCovered[(size_t) k] != 0;
                e += (double) guidePeaks[(size_t) k] * guidePeaks[(size_t) k];
            }
            if (heard && e > best) { best = e; bestStart = b * peakResolution; }
        }
        if (bestStart >= 0 && best > 1.0e-6)
        {
            const int hop = juce::jmax (1, juce::roundToInt (currentRate * ClipLocator::hopSeconds));
            const auto r = ClipLocator::locate (guideCap.data() + bestStart, win, fileClip.data(), (juce::int64) fileClip.size(),
                                                fileEnv, hop);
            if (r.found)
            {
                placeGuideFile (bestStart - r.offset, true);
                return;
            }
        }
    }
    placeGuideFile (0, false);
}

void VoxSyncProcessor::restartGuide()
{
    if (! isGuideRole()) return;
    locatingActive = false;
    cancelBackgroundWork();
    if (guideBuffersReady.load())
    {
        std::fill (guideCap.begin(), guideCap.end(), 0.0f);
        std::fill (guidePeaks.begin(), guidePeaks.end(), 0.0f);
        std::fill (guideCovered.begin(), guideCovered.end(), (uint8_t) 0);
    }
    guideRecorded = 0;
    captureLength = 0;
    provisionalOrigin = -1;
    guideFileLocated = false;
    loadedFileName = {};
    guideFileId = {};     // the next recording is saved as a new file
    pendingGuideId = {};
    guideDirty = false;
    ++renderGeneration;
}

juce::File VoxSyncProcessor::guideFileFor (const juce::String& id) const
{
    return dataFolder().getChildFile ("Capturas").getChildFile ("GUIA " + id + ".wav");
}

juce::String VoxSyncProcessor::coveredRanges() const
{
    // Which parts of the timeline really were heard, in seconds: "from-to;from-to".
    juce::StringArray runs;
    const auto blocks = (juce::int64) juce::jmin (guideCovered.size(),
                                                  (size_t) ((guideRecorded.load() + peakResolution - 1) / peakResolution));
    const double secPerBlock = peakResolution / currentRate;
    for (juce::int64 b = 0; b < blocks;)
    {
        if (guideCovered[(size_t) b] == 0) { ++b; continue; }
        auto e = b;
        while (e < blocks && guideCovered[(size_t) e] != 0) ++e;
        runs.add (juce::String (b * secPerBlock, 3) + "-" + juce::String (e * secPerBlock, 3));
        b = e;
    }
    return runs.joinIntoString (";");
}

bool VoxSyncProcessor::writeGuideFile()
{
    const std::lock_guard<std::mutex> l (guideFileLock);
    const auto len = guideRecorded.load();
    if (! guideBuffersReady.load() || len <= 0 || (juce::int64) guideCap.size() < len) return false;
    guideDirty = false;   // anything recorded from now on marks it again
    if (guideFileId.isEmpty())
        guideFileId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S") + "-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt());
    auto file = guideFileFor (guideFileId);
    file.getParentDirectory().createDirectory();
    auto temp = file.getSiblingFile (file.getFileNameWithoutExtension() + " (guardando).wav");
    temp.deleteFile();
    bool ok = false;
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (temp.createOutputStream().release());
        if (os != nullptr)
            if (std::unique_ptr<juce::AudioFormatWriter> w { wav.createWriterFor (os.get(), currentRate, 1, 24, {}, 0) })
            {
                os.release();
                const float* ch[] = { guideCap.data() };
                ok = w->writeFromFloatArrays (ch, 1, (int) len);
            }
    }
    ok = ok && temp.moveFileTo (file);
    if (! ok) { temp.deleteFile(); guideDirty = true; }
    return ok;
}

void VoxSyncProcessor::saveGuideSoon()
{
    busy = true;
    pool.addJob ([this] { writeGuideFile(); busy = false; });
}

void VoxSyncProcessor::restoreGuideFromDisk()
{
    const auto id = pendingGuideId;
    const auto covered = pendingGuideCovered;
    pendingGuideId = {};
    busy = true;
    pool.addJob ([this, id, covered]
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (guideFileFor (id)));
        if (r != nullptr && r->lengthInSamples > 0 && guideBuffersReady.load())
        {
            const auto fileLen = (int) juce::jmin (r->lengthInSamples, (juce::int64) (r->sampleRate * maxCaptureSeconds));
            std::vector<float> mono ((size_t) fileLen);
            float* dst[] = { mono.data() };
            r->read (dst, 1, 0, fileLen);
            if (! juce::approximatelyEqual (r->sampleRate, currentRate))
            {
                const auto outLen = (int) std::floor ((double) fileLen * currentRate / r->sampleRate);
                std::vector<float> out ((size_t) outLen, 0.0f);
                juce::LagrangeInterpolator interp;
                interp.process (r->sampleRate / currentRate, mono.data(), out.data(), outLen, fileLen, 0);
                mono = std::move (out);
            }
            const auto len = (juce::int64) juce::jmin (mono.size(), guideCap.size());
            std::copy (mono.begin(), mono.begin() + (std::ptrdiff_t) len, guideCap.begin());
            rebuildGuidePeaks (0, len);
            std::fill (guideCovered.begin(), guideCovered.end(), (uint8_t) 0);
            for (const auto& run : juce::StringArray::fromTokens (covered, ";", {}))
            {
                const auto a = (juce::int64) (run.upToFirstOccurrenceOf ("-", false, false).getDoubleValue() * currentRate);
                const auto b = (juce::int64) (run.fromFirstOccurrenceOf ("-", false, false).getDoubleValue() * currentRate);
                for (auto p = juce::jmax ((juce::int64) 0, a) / peakResolution;
                     p * peakResolution < juce::jmin (b, len) && p < (juce::int64) guideCovered.size(); ++p)
                    guideCovered[(size_t) p] = 1;
            }
            guideRecorded = len;
            captureLength = len;
            guideFileId = id;
            guideDirty = false;
            ++renderGeneration;
        }
        busy = false;
    });
}

//==============================================================================
juce::File VoxSyncProcessor::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Background");
}

juce::File VoxSyncProcessor::getExportFile() const
{
    return dataFolder().getChildFile ("LACH Background " + captureId + " alineada.wav");
}

int VoxSyncProcessor::copyPeaks (std::vector<float>& guide, std::vector<float>& dub, std::vector<float>& aligned) const
{
    const auto count = (size_t) ((captureLength.load() + peakResolution - 1) / peakResolution);
    const auto safe = juce::jmin (count, guidePeaks.size());
    guide.assign (guidePeaks.begin(), guidePeaks.begin() + (std::ptrdiff_t) safe);
    dub.assign (dubPeaks.begin(), dubPeaks.begin() + (std::ptrdiff_t) safe);

    const juce::SpinLock::ScopedLockType sl (renderLock);
    if (rendered != nullptr) aligned = rendered->peaks; else aligned.clear();
    return (int) safe;
}

void VoxSyncProcessor::rebuildInputPeaks (juce::int64 length)
{
    std::fill (guidePeaks.begin(), guidePeaks.end(), 0.0f);
    std::fill (dubPeaks.begin(), dubPeaks.end(), 0.0f);
    for (juce::int64 i = 0; i < length; ++i)
    {
        const auto p = (size_t) (i / peakResolution);
        guidePeaks[p] = juce::jmax (guidePeaks[p], std::abs (guideCap[(size_t) i]));
        dubPeaks[p]   = juce::jmax (dubPeaks[p], std::abs (dubCap[(size_t) i]));
    }
}

void VoxSyncProcessor::saveCapturesToDisk()
{
    const auto folder = dataFolder().getChildFile ("Capturas");
    folder.createDirectory();
    const auto length = (int) captureLength.load();
    for (int which = 0; which < 2; ++which)
    {
        const auto file = folder.getChildFile (captureId + (which == 0 ? " guia.wav" : " voz.wav"));
        file.deleteFile();
        juce::WavAudioFormat wav;
        auto stream = file.createOutputStream();
        if (stream == nullptr) continue;
        std::unique_ptr<juce::OutputStream> os (stream.release());
        std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (os.get(), captureRate, 1, 32, {}, 0));
        if (writer == nullptr) continue;
        os.release();
        const float* ch[] = { which == 0 ? guideCap.data() : dubCap.data() };
        writer->writeFromFloatArrays (ch, 1, length);
    }
}

void VoxSyncProcessor::loadCapturesFromDisk (juce::String id, double rate, juce::int64 length)
{
    cancelBackgroundWork();
    busy = true;
    pool.addJob ([this, id, rate, length]
    {
        auto folder = dataFolder().getChildFile ("Capturas");
        if (! folder.getChildFile (id + " guia.wav").existsAsFile())   // saved before the rename
            folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory)
                         .getChildFile ("Pimp My Background").getChildFile ("Capturas");
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> g (fm.createReaderFor (folder.getChildFile (id + " guia.wav")));
        std::unique_ptr<juce::AudioFormatReader> d (fm.createReaderFor (folder.getChildFile (id + " voz.wav")));
        if (g == nullptr || d == nullptr) { busy = false; return; }

        ensureCapacity (rate);
        const auto len = juce::jmin (length, (juce::int64) g->lengthInSamples, (juce::int64) d->lengthInSamples,
                                     (juce::int64) guideCap.size());
        float* gp[] = { guideCap.data() };
        float* dp[] = { dubCap.data() };
        g->read (gp, 1, 0, (int) len);
        d->read (dp, 1, 0, (int) len);
        rebuildInputPeaks (len);
        captureId = id;
        usedSidechain = true; // the guide is in the saved file
        captureRate = rate;
        captureLength = len;
        wantAnalyse = true;
        stage = Stage::analysing;
        busy = false;
    });
}

void VoxSyncProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        const auto st = stage.load();
        if (captureId.isNotEmpty() && (st == Stage::ready || st == Stage::analysing))
        {
            xml->setAttribute ("captureId", captureId);
            xml->setAttribute ("captureOrigin", juce::String (captureOrigin.load()));
            xml->setAttribute ("captureLength", juce::String (captureLength.load()));
            xml->setAttribute ("captureRate", captureRate);
            juce::StringArray mv;
            for (const auto& m : getMoves())
                mv.add (juce::String (m.start, 4) + ":" + juce::String (m.end, 4) + ":" + juce::String (m.shift, 5));
            if (! mv.isEmpty()) xml->setAttribute ("handMoves", mv.joinIntoString (";"));
            juce::StringArray wp;
            for (const auto& p : getPins())
                wp.add (juce::String (p.dubSec, 5) + ":" + juce::String (p.outSec, 5));
            if (! wp.isEmpty()) xml->setAttribute ("warpPins", wp.joinIntoString (";"));
        }
        if (isGuideRole() && guideRecorded.load() > 0)
        {
            if (guideDirty.load() && ! hostPlaying.load()) writeGuideFile();
            if (guideFileId.isNotEmpty() && guideFileFor (guideFileId).existsAsFile())
            {
                xml->setAttribute ("guideFile", guideFileId);
                xml->setAttribute ("guideHeard", coveredRanges());
            }
        }
        else if (isGuideRole() && pendingGuideId.isNotEmpty())   // not restored yet: keep it
        {
            xml->setAttribute ("guideFile", pendingGuideId);
            xml->setAttribute ("guideHeard", pendingGuideCovered);
        }
        copyXmlToBinary (*xml, dest);
    }
}

void VoxSyncProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    const auto id = xml->getStringAttribute ("captureId");
    const auto origin = xml->getStringAttribute ("captureOrigin").getLargeIntValue();
    const auto length = xml->getStringAttribute ("captureLength").getLargeIntValue();
    const auto rate = xml->getDoubleAttribute ("captureRate");
    std::vector<AlignEngine::ManualMove> restored;
    for (const auto& item : juce::StringArray::fromTokens (xml->getStringAttribute ("handMoves"), ";", {}))
    {
        const auto parts = juce::StringArray::fromTokens (item, ":", {});
        if (parts.size() == 3) restored.push_back ({ parts[0].getDoubleValue(), parts[1].getDoubleValue(), parts[2].getDoubleValue() });
    }
    std::vector<AlignEngine::WarpPin> restoredPins;
    for (const auto& item : juce::StringArray::fromTokens (xml->getStringAttribute ("warpPins"), ";", {}))
    {
        const auto parts = juce::StringArray::fromTokens (item, ":", {});
        if (parts.size() == 2) restoredPins.push_back ({ parts[0].getDoubleValue(), parts[1].getDoubleValue() });
    }
    pendingGuideId = xml->getStringAttribute ("guideFile");
    pendingGuideCovered = xml->getStringAttribute ("guideHeard");
    xml->removeAttribute ("guideFile");
    xml->removeAttribute ("guideHeard");
    xml->removeAttribute ("warpPins");
    xml->removeAttribute ("handMoves");
    xml->removeAttribute ("captureId");
    xml->removeAttribute ("captureOrigin");
    xml->removeAttribute ("captureLength");
    xml->removeAttribute ("captureRate");
    apvts.replaceState (juce::ValueTree::fromXml (*xml));
    undoManager.clearUndoHistory();

    if (id.isNotEmpty() && length > 0 && rate > 0.0)
    {
        captureOrigin = origin;
        loadCapturesFromDisk (id, rate, length);
        setMoves (std::move (restored));
        setPins (std::move (restoredPins));
    }
}

bool VoxSyncProcessor::waitUntilIdle (int timeoutMs)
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

juce::AudioProcessorEditor* VoxSyncProcessor::createEditor()
{
    return new VoxSyncEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxSyncProcessor();
}
