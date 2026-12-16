#include "PluginProcessor.h"
#include "PluginEditor.h"

VistaProcessor::VistaProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHVista", createLayout())
{
    for (auto& m : outMeter) m = 0.0f;
    for (auto& v : vuLevel) v = 0.0f;
    engine.prepare (48000.0);
    startTimerHz (10);
}

juce::AudioProcessorValueTreeState::ParameterLayout VistaProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    StringArray names;
    for (auto& t : lvis::targets) names.add (String::fromUTF8 (t.pill));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "target", 1 }, "Objetivo", names, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "range", 1 }, "Tiempo Historia", StringArray { "1 min", "5 min", String::fromUTF8 ("Canción") }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "specmode", 1 }, "Espectro", StringArray { "Barras", "Curva" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "specch", 1 }, "Espectro Canales", StringArray { "Mono", "L/R", "Todo" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "vuref", 1 }, "VU 0 =", StringArray { "-18 dBFS", "-14 dBFS", "-10 dBFS" }, 0));
    return l;
}

bool VistaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void VistaProcessor::prepareToPlay (double sampleRate, int)
{
    // A new sample rate means new filters; the numbers measured so far stay.
    if (! juce::approximatelyEqual (sampleRate, engine.getSampleRate())) engine.prepare (sampleRate);
}

void VistaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    const int n = buffer.getNumSamples();
    const int chans = buffer.getNumChannels();
    if (chans == 0 || n == 0) return;
    const float* l = buffer.getReadPointer (0);
    const float* r = chans > 1 ? buffer.getReadPointer (1) : l;
    stereoIn = chans > 1;

    if (! paused.load())
    {
        engine.process (l, r, n, chans > 1);
        auto pos = writePos.load();
        for (int i = 0; i < n; ++i)
        {
            const auto k = (size_t) ((pos + i) & (ringSize - 1));
            ringL[k] = l[i];
            ringR[k] = r[i];
        }
        writePos = pos + n;
    }

    // Output meter (same as every LACH plugin).
    const float decay = std::pow (0.5f, (float) n / (float) (getSampleRate() > 0 ? getSampleRate() * 0.12 : 5760.0));
    for (int c = 0; c < 2; ++c)
    {
        const int ch = juce::jmin (c, chans - 1);
        const float peak = buffer.getMagnitude (ch, 0, n);
        if (peak > 1.0f) clipped = true;
        outMeter[(size_t) c] = juce::jmax (peak, outMeter[(size_t) c].load() * decay);
        // VU: full-wave rectified average (x pi/2 so a sine reads its peak level, AES17 dBFS); the needle's
        // 300 ms ballistics are done on screen.
        const float* x = buffer.getReadPointer (ch);
        const float a = 1.0f - std::exp (-1.0f / (0.05f * (float) (getSampleRate() > 0 ? getSampleRate() : 48000.0)));
        float e = vuEnv[(size_t) c];
        for (int i = 0; i < n; ++i) e += a * (std::abs (x[i]) * 1.5708f - e);
        vuEnv[(size_t) c] = e < 1.0e-9f ? 0.0f : e;
        vuLevel[(size_t) c] = vuEnv[(size_t) c];
    }
}

void VistaProcessor::pullSteps()
{
    bool any = false;
    for (;;)
    {
        const int k = engine.pull (pulled.data(), (int) pulled.size());
        if (k <= 0) break;
        for (int i = 0; i < k; ++i)
            if (pulled[(size_t) i].epoch == epoch) { stats.add (pulled[(size_t) i]); any = true; }
    }
    if (any) stats.finish();
}

void VistaProcessor::resetMeasurements()
{
    ++epoch;
    engine.setEpoch (epoch);
    stats.clear();
    resetClip();
}

int VistaProcessor::currentTargetIndex() const
{
    return juce::jlimit (0, lvis::numTargets - 1, (int) apvts.getRawParameterValue ("target")->load());
}

const lvis::Target& VistaProcessor::currentTarget() const { return lvis::targets[currentTargetIndex()]; }

int VistaProcessor::copySamples (juce::int64 from, int n, float* l, float* r) const
{
    const auto end = writePos.load();
    from = juce::jmax (from, end - (juce::int64) (ringSize / 2));
    n = (int) juce::jmin ((juce::int64) n, end - from);
    for (int i = 0; i < n; ++i)
    {
        const auto k = (size_t) ((from + i) & (ringSize - 1));
        l[i] = ringL[k];
        r[i] = ringR[k];
    }
    return juce::jmax (0, n);
}

juce::String VistaProcessor::makeLog() const
{
    auto num = [] (float v, int d = 1) { return v <= lvis::silence + 1.0f ? juce::String ("") : juce::String (v, d); };
    const auto& s = stats.get();
    const auto& t = currentTarget();
    juce::String out;
    out << "LACH Vista - registro\n";
    out << "Fecha," << juce::Time::getCurrentTime().toString (true, true) << "\n";
    out << "Objetivo," << juce::String::fromUTF8 (t.name) << " (" << t.lufs << " LUFS / " << t.truePeakMax << " dBTP)\n";
    out << "Tiempo medido (s)," << juce::String (s.seconds, 1) << "\n";
    out << "Integrado (LUFS)," << num (s.integrated) << "\n";
    out << "Rango dinamico LRA (LU)," << juce::String (s.lra, 1) << "\n";
    out << "True Peak max (dBTP)," << num (s.truePeakMax) << "\n";
    out << "PLR (dB)," << (s.integrated > -70.0f && s.truePeakMax > -99.0f ? juce::String (s.truePeakMax - s.integrated, 1) : juce::String()) << "\n";
    out << "Corto max (LUFS)," << num (s.shortMax) << "\n";
    out << "Momentaneo max (LUFS)," << num (s.momentaryMax) << "\n\n";
    out << "Segundo,Momentaneo (LUFS),Corto (LUFS)\n";
    const auto& m = stats.momentaryHistory();
    const auto& st = stats.shortHistory();
    for (size_t i = 9; i < m.size(); i += 10)
        out << juce::String ((double) (i + 1) / 10.0, 1) << "," << num (m[i]) << "," << num (st[i]) << "\n";
    return out;
}

juce::AudioProcessorEditor* VistaProcessor::createEditor() { return new VistaEditor (*this); }

void VistaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void VistaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            undoManager.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VistaProcessor(); }
