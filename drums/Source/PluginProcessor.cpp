#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "DrumGroup.h"

namespace
{
    // Room for 10 minutes of song at up to 192 kHz (memory is only used where it plays).
    constexpr juce::int64 maxTimelineSamples = (juce::int64) (192000.0 * 600.0);
}

DrumsProcessor::DrumsProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Entrada", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Salida", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PimpMyDrums", createLayout()),
      group (DrumGroup::get())
{
    roleParam = apvts.getRawParameterValue ("role");
    capture.reset (maxTimelineSamples);
    phaseIn.reset (new float[phaseRingSize]());
    phaseOut.reset (new float[phaseRingSize]());
    phaseTag.reset (new juce::int64[phaseRingSize]);
    for (int i = 0; i < phaseRingSize; ++i) phaseTag[i] = -1;
    uid = juce::Uuid().toString().substring (0, 12);
    trackNumber = group.nextTrackNumber();
    group.add (this);

    // The first copy in the song starts as GUÍA (it is usually the kick).
    if (group.size() == 1)
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("role")))
            *c = 1;

    startTimerHz (20);
}

DrumsProcessor::~DrumsProcessor()
{
    stopTimer();
    group.remove (this);   // waits until the background work stops reading this track
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumsProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "role", 1 }, "Esta pista",
                                                              juce::StringArray { "SIGUE", juce::String::fromUTF8 ("GUÍA") }, 0));
    return layout;
}

bool DrumsProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return in == out;
}

void DrumsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    if (currentRate > 0.0 && ! juce::approximatelyEqual (currentRate, sampleRate))
    {
        // Recorded at another sample rate: it no longer lines up with the song.
        capture.forget();
        removeMap();
    }
    currentRate = sampleRate;
    lpCoef = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * 250.0 / sampleRate));
    const auto size = (size_t) juce::jmax (samplesPerBlock, 8192);
    scratchL.assign (size, 0.0f);
    scratchR.assign (size, 0.0f);
    needsMapRefresh = true;
}

void DrumsProcessor::setGuide (bool shouldBeGuide)
{
    if (auto* p = apvts.getParameter ("role"))
        p->setValueNotifyingHost (shouldBeGuide ? 1.0f : 0.0f);
}

juce::String DrumsProcessor::getTrackName() const
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    if (customName.isNotEmpty()) return customName;
    if (hostName.isNotEmpty()) return hostName;
    return "Pista " + juce::String (trackNumber);
}

void DrumsProcessor::setCustomName (const juce::String& n)
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    customName = n.trim().substring (0, 40);
}

juce::Colour DrumsProcessor::getTrackColour() const
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    return hostColour;
}

void DrumsProcessor::updateTrackProperties (const TrackProperties& props)
{
    const juce::SpinLock::ScopedLockType sl (nameLock);
    hostName = props.name;
    hostColour = props.colour;
}

//==============================================================================
void DrumsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, getTotalNumOutputChannels(), buffer.getNumChannels());
    if (numCh <= 0 || n <= 0) return;

    // Where are we on the song timeline?
    bool isPlay = true;
    juce::int64 pos = freeRunningPos;
    if (auto* ph = getPlayHead())
    {
        if (auto info = ph->getPosition())
        {
            isPlay = info->getIsPlaying() || info->getIsRecording();
            if (auto t = info->getTimeInSamples())
                pos = *t;
            else if (auto ppq = info->getPpqPosition(); ppq && info->getBpm())
                pos = (juce::int64) std::llround (*ppq * 60.0 / *info->getBpm() * currentRate);
            if (isPlay)
                if (auto bpm = info->getBpm(); bpm && *bpm > 1.0)
                    if (auto ppq = info->getPpqPosition())
                        group.reportTempo (*bpm, *ppq, pos, currentRate);
        }
    }
    freeRunningPos = pos + n;
    playing = isPlay;
    lastPos = pos;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (numCh > 1 ? 1 : 0);

    {
        float pk = 0.0f;
        for (int i = 0; i < n; ++i) pk = juce::jmax (pk, std::abs (left[i]), std::abs (right[i]));
        level = juce::jmax (pk, level.load() * 0.85f);
    }

    // 1. Record the original (it keeps arriving from the clip, even after aligning).
    if (isPlay && ! capture.write (pos, left, right, n))
        missedWrite = true;

    const bool canMeter = (size_t) n <= scratchL.size();
    if (canMeter)
        for (int i = 0; i < n; ++i)
            scratchL[(size_t) i] = 0.5f * (left[i] + right[i]);

    // 2. Play it through the kit's edit map.
    if (isPlay)
    {
        const juce::SpinLock::ScopedTryLockType tl (installLock);
        if (tl.isLocked() && installed != nullptr && installed->map != nullptr && installed->map->isValid())
        {
            const auto& m = *installed->map;
            if (pos < m.regionEnd && pos + n > m.regionStart)
            {
                const Capture* cap = &capture;
                for (int c = 0; c < numCh; ++c)
                {
                    const DrumEngine::Reader read = [cap, c] (juce::int64 i) { return cap->get (c, i); };
                    const auto& shapes = installed->shapes[c];
                    float* out = buffer.getWritePointer (c);
                    size_t seg = m.segmentAt (pos);
                    for (int i = 0; i < n; ++i)
                    {
                        const auto t = pos + i;
                        if (t < m.regionStart || t >= m.regionEnd) continue; // outside: untouched
                        while (seg + 1 < m.segments.size() && t >= m.segments[seg + 1].start) ++seg;
                        out[i] = DrumEngine::renderSample (m, shapes, seg, t, read);
                    }
                }
                if (numCh == 1) right = left;
            }
        }
    }

    // Output meter (what leaves this track).
    for (int ch = 0; ch < 2; ++ch)
    {
        const float mag = buffer.getMagnitude (juce::jmin (ch, numCh - 1), 0, n);
        if (mag > outPeak[ch].load (std::memory_order_relaxed)) outPeak[ch].store (mag, std::memory_order_relaxed);
        if (mag >= 1.0f) clipped.store (true, std::memory_order_relaxed);
    }

    // 3. Phase meter feed: low-passed original and output, every 4th sample.
    if (canMeter && pos >= 0)
    {
        for (int i = 0; i < n; ++i)
        {
            const float o = numCh > 1 ? 0.5f * (buffer.getSample (0, i) + buffer.getSample (1, i)) : buffer.getSample (0, i);
            lpIn[0]  += lpCoef * (scratchL[(size_t) i] - lpIn[0]);
            lpIn[1]  += lpCoef * (lpIn[0] - lpIn[1]);
            lpOut[0] += lpCoef * (o - lpOut[0]);
            lpOut[1] += lpCoef * (lpOut[0] - lpOut[1]);
            const auto t = pos + i;
            if ((t % phaseDecimation) == 0)
            {
                const auto d = t / phaseDecimation;
                const auto slot = (size_t) (d & (phaseRingSize - 1));
                phaseIn[slot] = lpIn[1];
                phaseOut[slot] = lpOut[1];
                phaseTag[slot] = d;
            }
        }
        phaseWritePos = (pos + n) / phaseDecimation;
    }

    for (int c = numCh; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);
}

bool DrumsProcessor::readPhase (juce::int64 d, float& original, float& output) const noexcept
{
    if (d < 0) return false;
    const auto slot = (size_t) (d & (phaseRingSize - 1));
    if (phaseTag[slot] != d) return false;
    original = phaseIn[slot];
    output = phaseOut[slot];
    return true;
}

void DrumsProcessor::installMap (std::shared_ptr<const DrumEngine::EditMap> m, std::vector<float> shapesL, std::vector<float> shapesR)
{
    auto fresh = std::make_unique<Installed>();
    fresh->map = std::move (m);
    fresh->shapes[0] = std::move (shapesL);
    fresh->shapes[1] = std::move (shapesR);
    {
        const juce::SpinLock::ScopedLockType sl (installLock);
        std::swap (installed, fresh);
    }
    mapInstalled = true;
    // 'fresh' (the old one) is freed here, outside the audio thread.
}

void DrumsProcessor::removeMap()
{
    std::unique_ptr<Installed> old;
    {
        const juce::SpinLock::ScopedLockType sl (installLock);
        std::swap (installed, old);
    }
    mapInstalled = false;
}

void DrumsProcessor::renderOffline (juce::int64 start, int n, float* l, float* r) const
{
    // Take a copy of the map quickly, then render without holding the lock (the audio
    // thread must never wait for this).
    std::shared_ptr<const DrumEngine::EditMap> mp;
    std::vector<float> shapes[2];
    {
        const juce::SpinLock::ScopedLockType sl (installLock);
        if (installed != nullptr)
        {
            mp = installed->map;
            shapes[0] = installed->shapes[0];
            shapes[1] = installed->shapes[1];
        }
    }
    const Capture* cap = &capture;
    for (int c = 0; c < 2; ++c)
    {
        float* out = c == 0 ? l : r;
        const DrumEngine::Reader read = [cap, c] (juce::int64 i) { return cap->get (c, i); };
        if (mp == nullptr || ! mp->isValid())
        {
            for (int i = 0; i < n; ++i) out[i] = read (start + i);
            continue;
        }
        const auto& m = *mp;
        size_t seg = m.segmentAt (start);
        for (int i = 0; i < n; ++i)
        {
            const auto t = start + i;
            while (seg + 1 < m.segments.size() && t >= m.segments[seg + 1].start) ++seg;
            out[i] = (t < m.regionStart || t >= m.regionEnd) ? read (t)
                                                             : DrumEngine::renderSample (m, shapes[c], seg, t, read);
        }
    }
}

void DrumsProcessor::timerCallback()
{
    // Memory just ahead of the playhead, so recording never has to wait.
    capture.prepareAround (lastPos.load(), 1, playing.load() ? 20 : 8);
    group.tick();
    if (needsMapRefresh.exchange (false) && group.getMap() != nullptr)
        group.trackLoaded (this);
}

//==============================================================================
juce::File DrumsProcessor::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Drums");
}

void DrumsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("uid", uid);
        xml->setAttribute ("uiScale", (double) editorScale.load());
        {
            const juce::SpinLock::ScopedLockType sl (nameLock);
            xml->setAttribute ("customName", customName);
        }
        group.writeState (*xml);
        copyXmlToBinary (*xml, dest);
    }
}

void DrumsProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    if (auto u = xml->getStringAttribute ("uid"); u.isNotEmpty()) uid = u;
    setCustomName (xml->getStringAttribute ("customName"));
    editorScale = juce::jlimit (0.5f, 2.0f, (float) xml->getDoubleAttribute ("uiScale", 1.0));
    group.restoreState (*xml);
    const auto session = xml->getStringAttribute ("session");

    for (auto* a : { "uid", "uiScale", "customName", "amount", "division", "feel", "session", "regionStart", "regionEnd",
                     "regionRate", "gridBpm", "gridPpq", "gridSample", "onsets", "manual" })
        xml->removeAttribute (a);
    apvts.replaceState (juce::ValueTree::fromXml (*xml));

    if (session.isNotEmpty() && session == group.getSessionId())
        group.loadCaptureInBackground (this, session);
}

juce::AudioProcessorEditor* DrumsProcessor::createEditor()
{
    return new DrumsEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new DrumsProcessor();
}
