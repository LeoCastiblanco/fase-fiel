#include "PluginProcessor.h"
#include "PluginEditor.h"

PhaseProcessor::PhaseProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHPhase", createLayout())
{
    for (int k = 0; k < lph::numSplits; ++k) splitParam[(size_t) k] = apvts.getRawParameterValue ("x" + juce::String (k + 1));
    for (int k = 0; k < lph::numBands; ++k)
    {
        widthParam[(size_t) k] = apvts.getRawParameterValue ("w" + juce::String (k + 1));
        monoParam[(size_t) k] = apvts.getRawParameterValue ("mono" + juce::String (k + 1));
        soloParam[(size_t) k] = apvts.getRawParameterValue ("solo" + juce::String (k + 1));
    }
    flipL = apvts.getRawParameterValue ("flipl");
    flipR = apvts.getRawParameterValue ("flipr");
    resp = apvts.getRawParameterValue ("resp");
    linearParam = apvts.getRawParameterValue ("linear");
    startTimerHz (15);
    for (auto& f : fixSplit) f.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    for (auto& m : outMeter) m = 0.0f;
}

juce::AudioProcessorValueTreeState::ParameterLayout PhaseProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto hzText = [] (float v, int) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    NormalisableRange<float> respRange (0.2f, 3.0f, 0.01f);
    respRange.setSkewForCentre (0.8f);
    // Where each band ends.
    const float lo[] = { 30.0f, 150.0f, 600.0f, 3000.0f }, hi[] = { 150.0f, 600.0f, 4000.0f, 12000.0f };
    const char* splitNames[] = { "Fin Subs", "Fin Medios Bajos", "Fin Medios", "Fin Medios Altos" };
    for (int k = 0; k < lph::numSplits; ++k)
    {
        NormalisableRange<float> range (lo[k], hi[k], 1.0f);
        range.setSkewForCentre (lph::defaultSplits[k]);
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "x" + String (k + 1), 1 }, splitNames[k], range, lph::defaultSplits[k],
                                                      AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
    }
    // The fixes (all off by default: the plugin doesn't touch the sound).
    const char* bandNames[] = { "Subs", "Medios Bajos", "Medios", "Medios Altos", "Agudos" };
    for (int k = 0; k < lph::numBands; ++k)
    {
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "w" + String (k + 1), 1 }, String ("Ancho ") + bandNames[k],
                                                      NormalisableRange<float> (0.0f, 1.5f, 0.01f), 1.0f,
                                                      AudioParameterFloatAttributes().withLabel ("%")
                                                          .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "mono" + String (k + 1), 1 }, String ("Mono ") + bandNames[k], false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "solo" + String (k + 1), 1 }, String ("Solo ") + bandNames[k], false));
    }
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "linear", 1 }, "Fase Lineal", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "flipl", 1 }, "Invertir L", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "flipr", 1 }, "Invertir R", false));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "resp", 1 }, "Respuesta", respRange, 0.8f,
                                                  AudioParameterFloatAttributes().withLabel ("s")
                                                      .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " s"; })));
    return l;
}

bool PhaseProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void PhaseProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    float hz[lph::numSplits];
    for (int k = 0; k < lph::numSplits; ++k) hz[k] = splitParam[(size_t) k]->load();
    analyzer.setCrossovers (hz);
    shownResp = resp->load();
    analyzer.setResponse (shownResp);
    analyzer.prepare (sampleRate);
    juce::dsp::ProcessSpec spec { sampleRate, 4096, 2 };
    for (int k = 0; k < lph::numSplits; ++k)
    {
        fixSplit[(size_t) k].prepare (spec);
        fixSplit[(size_t) k].setCutoffFrequency (juce::jmin (hz[k], (float) sampleRate * 0.45f));
    }
    for (int k = 0; k < lph::numBands; ++k)
        gainNow[(size_t) k] = monoParam[(size_t) k]->load() > 0.5f ? 0.0f : widthParam[(size_t) k]->load();
    soloNow.fill (1.0f);
    mixNow = 0.0f;
    linFix.prepare (sampleRate, juce::jmax (64, samplesPerBlock));
    linearOn = false;
    refreshLinear();
}

void PhaseProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    float hz[lph::numSplits];
    for (int k = 0; k < lph::numSplits; ++k)
    {
        hz[k] = splitParam[(size_t) k]->load();
        // Keep them in order, the same way the analyzer does.
        if (k > 0) hz[k] = juce::jmax (hz[k], hz[k - 1] * 1.25f);
        const float f = juce::jmin (hz[k], (float) getSampleRate() * 0.45f);
        if (f != fixSplit[(size_t) k].getCutoffFrequency()) fixSplit[(size_t) k].setCutoffFrequency (f);
    }
    analyzer.setCrossovers (hz);
    if (resp->load() != shownResp) { shownResp = resp->load(); analyzer.setResponse (shownResp); }

    const int n = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (chans == 0 || n == 0) return;
    // ---- Fixes ----
    if (chans > 1)
    {
        float target[lph::numBands], soloTarget[lph::numBands];
        bool anyBand = false, anySolo = false;
        for (int k = 0; k < lph::numBands; ++k)
        {
            target[k] = monoParam[(size_t) k]->load() > 0.5f ? 0.0f : widthParam[(size_t) k]->load();
            anyBand = anyBand || std::abs (target[k] - 1.0f) > 1.0e-4f;
            anySolo = anySolo || soloParam[(size_t) k]->load() > 0.5f;
        }
        // SOLO: only the soloed bands are heard (1), the rest are muted (0). No solo: all at 1.
        for (int k = 0; k < lph::numBands; ++k)
            soloTarget[k] = (! anySolo || soloParam[(size_t) k]->load() > 0.5f) ? 1.0f : 0.0f;
        anyBand = anyBand || anySolo;
        const float sl = flipL->load() > 0.5f ? -1.0f : 1.0f, sr = flipR->load() > 0.5f ? -1.0f : 1.0f;
        const float mixTarget = anyBand ? 1.0f : 0.0f;
        auto* L = buffer.getWritePointer (0);
        auto* R = buffer.getWritePointer (1);
        const bool busy = anyBand || mixNow > 0.0f || std::abs (mixTarget - mixNow) > 0.0f;
        if (sl < 0.0f) juce::FloatVectorOperations::negate (L, L, n);
        if (sr < 0.0f) juce::FloatVectorOperations::negate (R, R, n);
        if (linearOn.load())
        {
            // FASE LINEAL: everything (widths, MONO, SOLO) is inside the two linear-phase filters.
            linFix.process (L, R, n);
            for (int k = 0; k < lph::numBands; ++k) { gainNow[(size_t) k] = target[k]; soloNow[(size_t) k] = soloTarget[k]; }
            mixNow = 0.0f;
        }
        else if (busy)
        {
            // Smooth changes over the block; switching the band processing on/off crossfades in ~30 ms.
            const float mixStep = 1.0f / (0.03f * (float) getSampleRate());
            float gainStep[lph::numBands];
            float soloStep[lph::numBands];
            for (int k = 0; k < lph::numBands; ++k)
            {
                gainStep[k] = (target[k] - gainNow[(size_t) k]) / (float) n;
                soloStep[k] = (soloTarget[k] - soloNow[(size_t) k]) / (float) n;
            }
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]);
                float restM = m, restS = s, outM = 0.0f, outS = 0.0f;
                for (int k = 0; k < lph::numBands; ++k)
                {
                    gainNow[(size_t) k] += gainStep[k];
                    soloNow[(size_t) k] += soloStep[k];
                    float bm = restM, bs = restS;
                    if (k < lph::numSplits)
                    {
                        float hm, hs;
                        fixSplit[(size_t) k].processSample (0, restM, bm, hm);
                        fixSplit[(size_t) k].processSample (1, restS, bs, hs);
                        restM = hm; restS = hs;
                    }
                    outM += bm * soloNow[(size_t) k];
                    outS += bs * gainNow[(size_t) k] * soloNow[(size_t) k];
                }
                mixNow = mixTarget > mixNow ? juce::jmin (mixTarget, mixNow + mixStep) : juce::jmax (mixTarget, mixNow - mixStep);
                const float fl = outM + outS, fr = outM - outS;
                L[i] += mixNow * (fl - L[i]);
                R[i] += mixNow * (fr - R[i]);
            }
            for (int k = 0; k < lph::numBands; ++k) { gainNow[(size_t) k] = target[k]; soloNow[(size_t) k] = soloTarget[k]; }
            if (mixNow <= 0.0f && ! anyBand)
                for (auto& f : fixSplit) f.reset();
        }
        else
        {
            for (int k = 0; k < lph::numBands; ++k) { gainNow[(size_t) k] = target[k]; soloNow[(size_t) k] = soloTarget[k]; }
        }
        fixing = anyBand || sl < 0.0f || sr < 0.0f || linearOn.load();
        soloing = anySolo;
    }

    // ---- Measure what comes out (so you see your fixes working) ----
    const float* l = buffer.getReadPointer (0);
    const float* r = chans > 1 ? buffer.getReadPointer (1) : nullptr;
    analyzer.process (l, r, n);

    // Output meter.
    const float decay = std::pow (0.5f, (float) n / (float) (getSampleRate() * 0.12));
    for (int c = 0; c < 2; ++c)
    {
        const int ch = juce::jmin (c, chans - 1);
        const float peak = buffer.getMagnitude (ch, 0, n);
        if (peak > 1.0f) clipped = true;
        outMeter[(size_t) c] = juce::jmax (peak, outMeter[(size_t) c].load() * decay);
    }
}

void PhaseProcessor::refreshLinear()
{
    float hz[lph::numSplits], midGain[lph::numBands], sideGain[lph::numBands];
    for (int k = 0; k < lph::numSplits; ++k)
    {
        hz[k] = splitParam[(size_t) k]->load();
        if (k > 0) hz[k] = juce::jmax (hz[k], hz[k - 1] * 1.25f);
    }
    bool anySolo = false;
    for (int k = 0; k < lph::numBands; ++k) anySolo = anySolo || soloParam[(size_t) k]->load() > 0.5f;
    for (int k = 0; k < lph::numBands; ++k)
    {
        midGain[k] = (! anySolo || soloParam[(size_t) k]->load() > 0.5f) ? 1.0f : 0.0f;
        sideGain[k] = midGain[k] * (monoParam[(size_t) k]->load() > 0.5f ? 0.0f : widthParam[(size_t) k]->load());
    }
    const bool want = linearParam->load() > 0.5f;
    if (want) linFix.setTargets (hz, midGain, sideGain);
    const bool on = want && linFix.isReady();
    if (on != linearOn.load())
    {
        if (on) linFix.reset();
        setLatencySamples (on ? linFix.getLatency() : 0);
        linearOn = on;
    }
}

juce::AudioProcessorEditor* PhaseProcessor::createEditor() { return new PhaseEditor (*this); }

void PhaseProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void PhaseProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            undoManager.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PhaseProcessor(); }
