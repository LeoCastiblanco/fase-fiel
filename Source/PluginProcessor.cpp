#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "DefaultSamples.h"

using APVTS = juce::AudioProcessorValueTreeState;

//==============================================================================
APVTS::ParameterLayout FaseFielProcessor::createLayout()
{
    APVTS::ParameterLayout layout;
    using namespace juce;

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; });
    auto withUnit = [] (const char* unit, int decimals)
    {
        return AudioParameterFloatAttributes()
            .withLabel (unit)
            .withStringFromValueFunction ([unit, decimals] (float v, int) { return String (v, decimals) + " " + unit; })
            .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue(); });
    };

    for (int s = 0; s < numSlots; ++s)
    {
        const auto p = slotPrefix (s);
        const auto name = String (s == 0 ? "Kick " : "Snare ");
        const bool kick = s == 0;

        layout.add (std::make_unique<AudioParameterBool>  (ParameterID { p + "enabled", 1 }, name + "On", true));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "threshold", 1 }, name + "Threshold",
                        NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -24.0f, withUnit ("dB", 1)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "hold", 1 }, name + "Retrigger",
                        NormalisableRange<float> (10.0f, 300.0f, 1.0f, 0.5f), kick ? 60.0f : 50.0f, withUnit ("ms", 0)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "lowcut", 1 }, name + "Low Cut",
                        NormalisableRange<float> (20.0f, 250.0f, 1.0f, 0.5f), 20.0f, withUnit ("Hz", 0)));
        // (ID stays "focus" so sessions saved with older versions keep their setting.)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "focus", 1 }, name + (kick ? "High Cut" : "Focus"),
                        kick ? NormalisableRange<float> (40.0f, 400.0f, 1.0f, 0.5f)
                             : NormalisableRange<float> (100.0f, 2000.0f, 1.0f, 0.4f),
                        kick ? 100.0f : 220.0f, withUnit ("Hz", 0)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "dynamics", 1 }, name + "Dynamics",
                        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f, pct));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "level", 1 }, name + "Level",
                        NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, withUnit ("dB", 1)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "offset", 1 }, name + "Offset",
                        NormalisableRange<float> (-2.0f, 5.0f, 0.01f), 0.0f, withUnit ("ms", 2)));
        layout.add (std::make_unique<AudioParameterBool>  (ParameterID { p + "polarity", 1 }, name + "Auto Polarity", true));
    }

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Wet/Dry",
                    NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, pct));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
                    NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, withUnit ("dB", 1)));
    return layout;
}

FaseFielProcessor::FaseFielProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "FaseFiel", createLayout())
{
    formatManager.registerBasicFormats();

    slots[0] = std::make_unique<DrumSlot> (DrumSlot::Kind::kick);

    for (int s = 0; s < numSlots; ++s)
    {
        const auto p = slotPrefix (s);
        auto& sp = slotParams[(size_t) s];
        sp.enabled   = apvts.getRawParameterValue (p + "enabled");
        sp.threshold = apvts.getRawParameterValue (p + "threshold");
        sp.hold      = apvts.getRawParameterValue (p + "hold");
        sp.focus     = apvts.getRawParameterValue (p + "focus");
        sp.lowCut    = apvts.getRawParameterValue (p + "lowcut");
        sp.dynamics  = apvts.getRawParameterValue (p + "dynamics");
        sp.level     = apvts.getRawParameterValue (p + "level");
        sp.offset    = apvts.getRawParameterValue (p + "offset");
        sp.polarity  = apvts.getRawParameterValue (p + "polarity");
    }
    mixParam    = apvts.getRawParameterValue ("mix");
    outputParam = apvts.getRawParameterValue ("output");

    // Set an initial latency so hosts that ask before prepareToPlay get the right value.
    latency = DrumSlot::latencyFor (44100.0);
    setLatencySamples (latency);
}

bool FaseFielProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

//==============================================================================
void FaseFielProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentRate = sampleRate;
    latency = DrumSlot::latencyFor (sampleRate);
    setLatencySamples (latency);

    for (auto& s : slots)
        s->prepare (sampleRate);

    for (int s = 0; s < numSlots; ++s)
        installSample (s);

    dryDelay.setSize (2, juce::jmax (1, latency)); // read-then-write = delay of exactly 'latency'
    dryDelay.clear();
    dryWritePos = 0;
    wetBuffer.setSize (2, samplesPerBlock);
    mono.assign ((size_t) samplesPerBlock, 0.0f);
    hitMarks.assign ((size_t) samplesPerBlock, 0);
    detector.assign ((size_t) samplesPerBlock, 0.0f);
    detectorDelay.assign ((size_t) juce::jmax (1, latency), 0.0f);
    columnLength = juce::jmax (1, juce::roundToInt (sampleRate * displaySeconds / displayColumns));
    columnFill = 0;
    currentColumn = {};
    sampleCounter = 0;

    mixSmooth.reset (sampleRate, 0.03);
    outSmooth.reset (sampleRate, 0.03);
    mixSmooth.setCurrentAndTargetValue (mixParam->load());
    outSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));
}

void FaseFielProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int n = buffer.getNumSamples();
    const int chans = juce::jmin (2, buffer.getNumChannels());
    if (n == 0 || chans == 0)
        return;

    if ((int) mono.size() < n)        // host sent a bigger block than announced
    {
        mono.resize ((size_t) n);
        hitMarks.resize ((size_t) n);
        detector.resize ((size_t) n);
        wetBuffer.setSize (2, n, false, false, true);
    }

    // Mono sum used for detection.
    for (int i = 0; i < n; ++i)
    {
        float m = 0.0f;
        for (int c = 0; c < chans; ++c) m += buffer.getSample (c, i);
        mono[(size_t) i] = m / (float) chans;
    }

    // Replacement drums.
    wetBuffer.clear (0, n);
    std::fill (hitMarks.begin(), hitMarks.begin() + n, (juce::uint8) 0);
    std::fill (detector.begin(), detector.begin() + n, 0.0f);
    for (int s = 0; s < numSlots; ++s)
    {
        const auto& sp = slotParams[(size_t) s];
        SlotSettings st;
        st.enabled      = sp.enabled->load() > 0.5f;
        st.thresholdDb  = sp.threshold->load();
        st.holdMs       = sp.hold->load();
        st.focusHz      = sp.focus->load();
        st.lowCutHz     = sp.lowCut->load();
        st.dynamics     = sp.dynamics->load();
        st.levelDb      = sp.level->load();
        st.offsetMs     = sp.offset->load();
        st.autoPolarity = sp.polarity->load() > 0.5f;
        slots[(size_t) s]->setSettings (st);
        slots[(size_t) s]->process (mono.data(), wetBuffer.getWritePointer (0), wetBuffer.getWritePointer (1), n, sampleCounter,
                                       hitMarks.data(), (juce::uint8) (1 << s), detector.data());
    }
    sampleCounter += n;

    // Delay the original by the same latency so dry and wet stay aligned, then mix.
    mixSmooth.setTargetValue (mixParam->load());
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (outputParam->load()));

    const int delayLen = dryDelay.getNumSamples();
    for (int i = 0; i < n; ++i)
    {
        const float mix = mixSmooth.getNextValue();
        const float out = outSmooth.getNextValue();
        float dryMono = 0.0f, wetMono = 0.0f;
        for (int c = 0; c < chans; ++c)
        {
            float* d = dryDelay.getWritePointer (c);
            const float in = buffer.getSample (c, i);
            const float dry = d[dryWritePos];       // written 'latency' samples ago
            d[dryWritePos] = in;
            const float wet = wetBuffer.getSample (chans == 1 ? 0 : c, i);
            buffer.setSample (c, i, out * (dry * (1.0f - mix) + wet * mix));
            dryMono += dry;
            wetMono += wet;
        }
        const float det = detectorDelay[(size_t) dryWritePos];
        detectorDelay[(size_t) dryWritePos] = detector[(size_t) i];
        pushDisplay (dryMono / (float) chans, wetMono / (float) chans, hitMarks[(size_t) i], det);
        if (++dryWritePos >= delayLen) dryWritePos = 0;
    }

    for (int c = chans; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, n);

    // Output meter.
    for (int c = 0; c < 2; ++c)
    {
        const float pk = buffer.getMagnitude (juce::jmin (c, chans - 1), 0, n);
        if (pk > outPeak[c].load (std::memory_order_relaxed))
            outPeak[c].store (pk, std::memory_order_relaxed);
        if (pk >= 0.999f)
            outClipped.store (true, std::memory_order_relaxed);
    }
}

void FaseFielProcessor::pushDisplay (float dry, float wet, juce::uint8 hits, float det) noexcept
{
    auto& col = currentColumn;
    if (columnFill == 0)
    {
        col.dryMin = col.dryMax = dry;
        col.wetMin = col.wetMax = wet;
        col.hits = 0;
        col.detector = 0.0f;
    }
    col.detector = juce::jmax (col.detector, det);
    col.dryMin = juce::jmin (col.dryMin, dry); col.dryMax = juce::jmax (col.dryMax, dry);
    col.wetMin = juce::jmin (col.wetMin, wet); col.wetMax = juce::jmax (col.wetMax, wet);
    col.hits |= hits;

    if (++columnFill >= columnLength)
    {
        columnFill = 0;
        const auto scope = displayFifo.write (1); // if the screen isn't open and the buffer is full, drop it
        if (scope.blockSize1 > 0) displayBuffer[(size_t) scope.startIndex1] = col;
        else if (scope.blockSize2 > 0) displayBuffer[(size_t) scope.startIndex2] = col;
    }
}

int FaseFielProcessor::popDisplayColumns (DisplayColumn* dest, int maxColumns)
{
    const auto scope = displayFifo.read (juce::jmin (maxColumns, displayFifo.getNumReady()));
    for (int i = 0; i < scope.blockSize1; ++i) dest[i] = displayBuffer[(size_t) (scope.startIndex1 + i)];
    for (int i = 0; i < scope.blockSize2; ++i) dest[scope.blockSize1 + i] = displayBuffer[(size_t) (scope.startIndex2 + i)];
    return scope.blockSize1 + scope.blockSize2;
}

//==============================================================================
bool FaseFielProcessor::loadSample (int slot, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formatManager.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0)
        return false;

    const auto len = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 10.0));
    juce::AudioBuffer<float> audio ((int) juce::jlimit (1u, 2u, reader->numChannels), len);
    reader->read (&audio, 0, len, 0, true, audio.getNumChannels() > 1);

    {
        const juce::ScopedLock sl (sourceLock);
        auto& src = sources[(size_t) slot];
        src.audio = std::move (audio);
        src.rate = reader->sampleRate;
        src.file = file;
    }
    installSample (slot);
    return true;
}

void FaseFielProcessor::useBuiltInSample (int slot)
{
    {
        const juce::ScopedLock sl (sourceLock);
        sources[(size_t) slot] = Source();
    }
    installSample (slot);
}

void FaseFielProcessor::installSample (int slot)
{
    const juce::ScopedLock sl (sourceLock);
    const auto& src = sources[(size_t) slot];

    if (src.audio.getNumSamples() == 0)
    {
        slots[(size_t) slot]->setSample (slot == 0 ? DefaultSamples::makeKick (currentRate)
                                                   : DefaultSamples::makeSnare (currentRate),
                                         slot == 0 ? "Interno: Kick 74" : "Interno: Snare 74");
        return;
    }

    // Convert to the session sample rate and always store as stereo.
    const double ratio = src.rate / currentRate;
    const int outLen = juce::jmax (1, (int) std::ceil (src.audio.getNumSamples() / ratio));
    juce::AudioBuffer<float> converted (2, outLen);

    for (int c = 0; c < 2; ++c)
    {
        const float* in = src.audio.getReadPointer (juce::jmin (c, src.audio.getNumChannels() - 1));
        if (juce::approximatelyEqual (ratio, 1.0))
        {
            converted.copyFrom (c, 0, in, juce::jmin (outLen, src.audio.getNumSamples()));
        }
        else
        {
            juce::LagrangeInterpolator interp;
            converted.clear (c, 0, outLen);
            // Pad the source so the interpolator never reads past the end.
            std::vector<float> padded ((size_t) src.audio.getNumSamples() + 8, 0.0f);
            std::copy (in, in + src.audio.getNumSamples(), padded.begin());
            interp.process (ratio, padded.data(), converted.getWritePointer (c), outLen);
        }
    }

    slots[(size_t) slot]->setSample (std::move (converted), src.file.getFileNameWithoutExtension());
}

//==============================================================================
void FaseFielProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    {
        const juce::ScopedLock sl (sourceLock);
        for (int s = 0; s < numSlots; ++s)
            state.setProperty (slotPrefix (s) + "file", sources[(size_t) s].file.getFullPathName(), nullptr);
    }
    state.setProperty ("uiScale", uiScale.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void FaseFielProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    uiScale.store ((float) juce::jlimit (0.5, 2.0, (double) state.getProperty ("uiScale", 1.0)));
    state.removeProperty ("uiScale", nullptr);
    apvts.replaceState (state);
    undoManager.clearUndoHistory(); // loading a session starts a fresh history

    for (int s = 0; s < numSlots; ++s)
    {
        const juce::String path = state.getProperty (slotPrefix (s) + "file").toString();
        if (path.isNotEmpty() && juce::File (path).existsAsFile())
            loadSample (s, juce::File (path));
        else
            useBuiltInSample (s);
    }
}

//==============================================================================
juce::AudioProcessorEditor* FaseFielProcessor::createEditor()
{
    return new FaseFielEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FaseFielProcessor();
}
