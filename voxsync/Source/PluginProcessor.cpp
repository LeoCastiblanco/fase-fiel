#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double maxCaptureSeconds = 600.0; // 10 minutes: a whole song
    constexpr double minCaptureSeconds = 0.5;
    constexpr double maxShiftSeconds = 0.75;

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
      apvts (*this, nullptr, "VoxSync", createLayout())
{
    strengthParam = apvts.getRawParameterValue ("strength");
    flexParam     = apvts.getRawParameterValue ("flex");
    outputParam   = apvts.getRawParameterValue ("output");
    listenParam   = apvts.getRawParameterValue ("listen");
    roleParam     = apvts.getRawParameterValue ("role");
    startTimerHz (10);
}

VoxSyncProcessor::~VoxSyncProcessor()
{
    stopTimer();
    cancelBackgroundWork();
    auto& reg = GuideRegistry::get();
    const std::lock_guard<std::mutex> l (reg.lock);
    reg.guides.erase (std::remove (reg.guides.begin(), reg.guides.end(), this), reg.guides.end());
    reg.count = (int) reg.guides.size();
}

bool VoxSyncProcessor::sharedGuideAvailable() noexcept { return GuideRegistry::get().count.load() > 0; }
float VoxSyncProcessor::sharedGuideLevel() noexcept { return GuideRegistry::get().level.load(); }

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
                                                       NormalisableRange<float> (0.0f, 100.0f, 1.0f), 60.0f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Salida",
                                                       NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "listen", 1 }, "Escuchar alineada", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "role", 1 }, "Rol",
                                                        StringArray { "DOBLE", String::fromUTF8 ("GUÍA") }, 0));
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
                    furthest = juce::jmax (furthest, idx + 1);
                }
                // Anything skipped over (the song started later than 0:00) counts as silence.
                guideRecorded = furthest;
                captureLength = furthest;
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
    ++renderGeneration;
}

void VoxSyncProcessor::timerCallback()
{
    if (busy.load()) return;
    updateRole();
    if (isGuideRole()) return;

    const auto st = stage.load();
    if (st == Stage::analysing && wantAnalyse.exchange (false))
    {
        launchJob (true);
        return;
    }

    // FUERZA / FLEXIBILIDAD moved: render again with the same analysis (fast).
    if (st == Stage::ready && path.isValid()
        && (! juce::approximatelyEqual (strengthParam->load(), lastStrength)
            || ! juce::approximatelyEqual (flexParam->load(), lastFlex)))
        launchJob (false);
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
    const auto length = (int) captureLength.load();
    const double sr = captureRate;
    const bool saveInputs = analyse;

    pool.addJob ([this, analyse, s, length, sr, saveInputs]
    {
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
        const auto map = AlignEngine::buildTimeMap (path, s);
        auto audio = AlignEngine::render (dubCap.data(), length, map, path.hop, length, sr, &cancelFlag);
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
    xml->removeAttribute ("captureId");
    xml->removeAttribute ("captureOrigin");
    xml->removeAttribute ("captureLength");
    xml->removeAttribute ("captureRate");
    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    if (id.isNotEmpty() && length > 0 && rate > 0.0)
    {
        captureOrigin = origin;
        loadCapturesFromDisk (id, rate, length);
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
