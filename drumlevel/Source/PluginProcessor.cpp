#include "PluginProcessor.h"
#include "PluginEditor.h"

DrumLevelProcessor::DrumLevelProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "LACHDrumLevel", createLayout())
{
    pTarget    = apvts.getRawParameterValue ("nivel");
    pThreshold = apvts.getRawParameterValue ("umbral");
    pAmount    = apvts.getRawParameterValue ("cuanto");
    pRange     = apvts.getRawParameterValue ("rango");
    pCompare   = apvts.getRawParameterValue ("comparar");
    pAuto      = apvts.getRawParameterValue ("auto");
    engine.prepare (44100.0, 2);
    setLatencySamples (engine.getLatencySamples());
    writerThread.startThread();
    startTimerHz (10);
}

DrumLevelProcessor::~DrumLevelProcessor()
{
    *alive = false;
    stopTimer();
    threaded.reset();
    if (finisher.joinable()) finisher.join();
    writerThread.stopThread (2000);
    if (tempFile.existsAsFile()) tempFile.deleteFile();
}

juce::File DrumLevelProcessor::dataFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("LACH Drum Level");
}

//==============================================================================
void DrumLevelProcessor::startCapture()
{
    if (getStage() == Stage::finishing) return;
    threaded.reset();
    if (tempFile.existsAsFile()) tempFile.deleteFile();
    lastError.clear();

    auto folder = dataFolder().getChildFile ("Capturas");
    folder.createDirectory();
    tempFile = folder.getChildFile (".grabando-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt64()) + ".wav");
    std::unique_ptr<juce::OutputStream> os (tempFile.createOutputStream());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w;
    if (os != nullptr)
    {
        w.reset (wav.createWriterFor (os.get(), sampleRateNow.load(), 2, 32, {}, 0));
        if (w != nullptr) os.release();   // the writer owns the stream now
    }
    if (w == nullptr)
    {
        lastError = juce::String::fromUTF8 ("No pude crear el archivo en ") + folder.getFullPathName();
        stage = (int) Stage::idle;
        return;
    }
    threaded = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), writerThread, 1 << 19);
    captured = 0;
    stopRequested = false;
    stage = (int) Stage::armed;
}

void DrumLevelProcessor::stopCapture()
{
    if (getStage() == Stage::armed) { threaded.reset(); tempFile.deleteFile(); stage = exportFile.existsAsFile() ? (int) Stage::ready : (int) Stage::idle; }
    else if (getStage() == Stage::capturing) stopRequested = true;
}

void DrumLevelProcessor::clearCapture()
{
    if (getStage() == Stage::capturing || getStage() == Stage::finishing) return;
    threaded.reset();
    if (tempFile.existsAsFile()) tempFile.deleteFile();
    exportFile = juce::File();
    apvts.state.setProperty ("export", juce::String(), nullptr);
    engine.getTimeline().clear();
    captured = 0;
    stage = (int) Stage::idle;
}

void DrumLevelProcessor::writeCapture (const juce::AudioBuffer<float>& buf, int n)
{
    auto* pos = getPlayHead();
    juce::Optional<juce::AudioPlayHead::PositionInfo> info;
    if (pos != nullptr) info = pos->getPosition();
    const bool playing = info.hasValue() && info->getIsPlaying() && info->getTimeInSamples().hasValue();
    auto st = getStage();

    if (! playing)
    {
        if (st == Stage::capturing) stopRequested = true;
        return;
    }

    // The host reports the song time of the audio coming IN; what goes out is that audio
    // 'latency' samples later, so it belongs to an earlier spot in the song.
    const juce::int64 stamp = *info->getTimeInSamples() - getLatencySamples();
    if (st == Stage::armed)
    {
        startStamp = juce::jmax<juce::int64> (0, stamp);
        nextStamp = stamp;
        stage = (int) Stage::capturing;
    }
    else if (stamp != nextStamp)
    {
        stopRequested = true;   // the song jumped (loop, click on the timeline): stop here
        return;
    }
    nextStamp = stamp + n;

    const int skip = stamp < 0 ? (int) juce::jmin<juce::int64> (n, -stamp) : 0;
    const int count = n - skip;
    if (count <= 0 || threaded == nullptr) return;

    const float* ch[2] = { buf.getReadPointer (0, skip), buf.getReadPointer (juce::jmin (1, buf.getNumChannels() - 1), skip) };
    while (! threaded->write (ch, count))
    {
        if (! isNonRealtime()) return;     // live: never block the audio (very unlikely with a 10 s buffer)
        juce::Thread::sleep (1);           // offline render (Freeze / Export): wait for the disk
    }
    captured += count;
}

void DrumLevelProcessor::timerCallback()
{
    if (stopRequested.exchange (false) && getStage() == Stage::capturing) finishCapture();
}

void DrumLevelProcessor::finishCapture()
{
    stage = (int) Stage::finishing;
    threaded.reset();   // flushes and closes the temporary file
    if (finisher.joinable()) finisher.join();

    juce::String base = trackName.isNotEmpty() ? juce::File::createLegalFileName (trackName) : juce::String ("Bateria");
    auto target = tempFile.getParentDirectory().getNonexistentChildFile (
        base + " nivelada " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S"), ".wav", false);
    const auto pad = startStamp;
    const auto src = tempFile;

    finisher = std::thread ([this, src, target, pad, alive = alive]
    {
        // Final file = silence up to where the capture started + the capture, so it lines up when
        // dropped at bar 1.
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (src));
        bool ok = false;
        if (reader != nullptr)
        {
            std::unique_ptr<juce::OutputStream> os (target.createOutputStream());
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w;
            if (os != nullptr)
            {
                w.reset (wav.createWriterFor (os.get(), reader->sampleRate, 2, 32, {}, 0));
                if (w != nullptr) os.release();
            }
            if (w != nullptr)
            {
                juce::AudioBuffer<float> chunk (2, 65536);
                chunk.clear();
                for (juce::int64 left = pad; left > 0; left -= chunk.getNumSamples())
                    w->writeFromAudioSampleBuffer (chunk, 0, (int) juce::jmin<juce::int64> (left, chunk.getNumSamples()));
                ok = w->writeFromAudioReader (*reader, 0, reader->lengthInSamples);
            }
        }
        reader.reset();
        src.deleteFile();
        juce::MessageManager::callAsync ([this, ok, target, alive]
        {
            if (! *alive) return;
            if (ok)
            {
                exportFile = target;
                apvts.state.setProperty ("export", target.getFullPathName(), nullptr);
                stage = (int) Stage::ready;
            }
            else
            {
                lastError = juce::String::fromUTF8 ("No pude guardar la captura.");
                stage = (int) Stage::idle;
            }
        });
    });
}

juce::AudioProcessorValueTreeState::ParameterLayout DrumLevelProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    auto db = [] (float v, int) { return String (v, 1) + " dB"; };
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "nivel", 1 }, "Nivel",
        NormalisableRange<float> (-36.0f, 0.0f, 0.1f), -6.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "umbral", 1 }, "Umbral",
        NormalisableRange<float> (-70.0f, 0.0f, 0.1f), -40.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "cuanto", 1 }, String::fromUTF8 ("Cuánto"),
        NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String ((int) v) + " %"; })));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "rango", 1 }, String::fromUTF8 ("Rango máximo"),
        NormalisableRange<float> (1.0f, 30.0f, 0.5f), 24.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String::fromUTF8 ("±") + String (v, 1) + " dB"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "comparar", 1 }, "Escuchar original", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "auto", 1 }, "Nivel auto", true));
    return layout;
}

bool DrumLevelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void DrumLevelProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateNow = sampleRate;
    engine.prepare (sampleRate, juce::jmax (1, getTotalNumOutputChannels()));
    setLatencySamples (engine.getLatencySamples());
}

void DrumLevelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels(), numOut = getTotalNumOutputChannels();
    for (int c = numIn; c < numOut; ++c) buffer.clear (c, 0, buffer.getNumSamples());

    DrumLevelEngine::Settings s;
    s.targetDb    = pTarget->load();
    s.thresholdDb = pThreshold->load();
    s.amount      = pAmount->load() / 100.0f;
    s.rangeDb     = pRange->load();
    s.bypassGain  = pCompare->load() > 0.5f;
    s.autoTarget  = pAuto->load() > 0.5f;

    // Song position from Ableton: the screen stands still when the song is stopped, and the
    // bar / beat is shown on screen.
    std::int64_t songStart = DrumLevelEngine::noSong;
    if (auto* ph = getPlayHead())
        if (auto info = ph->getPosition())
        {
            hostPlaying = info->getIsPlaying();
            if (auto bpm = info->getBpm()) hostBpm = *bpm;
            if (auto sig = info->getTimeSignature()) { sigNum = sig->numerator; sigDen = sig->denominator; }
            if (auto t = info->getTimeInSamples())
            {
                // What leaves the plugin now is the audio that came in 'latency' samples ago.
                const auto outTime = *t - getLatencySamples();
                playPos = outTime;
                if (info->getIsPlaying()) songStart = outTime;
                double ppq = 0.0;
                if (auto p = info->getPpqPosition()) ppq = *p;
                else ppq = (double) *t / sampleRateNow.load() * hostBpm.load() / 60.0;
                refTime = *t;
                refPpq = ppq;
                hasHostPosition = true;
            }
        }

    const int nc = juce::jmin (numOut, buffer.getNumChannels());
    engine.process (buffer.getArrayOfWritePointers(), nc, buffer.getNumSamples(), s, songStart);

    const auto st = getStage();
    if (st == Stage::armed || st == Stage::capturing) writeCapture (buffer, buffer.getNumSamples());

    for (int c = 0; c < 2; ++c)
    {
        const int src = juce::jmin (c, nc - 1);
        const float pk = src >= 0 ? buffer.getMagnitude (src, 0, buffer.getNumSamples()) : 0.0f;
        if (pk > 1.0f) clipped = true;
        // Simple peak meter with a gentle fall, read by the UI.
        const float prev = outMeter[c].load();
        outMeter[c].store (juce::jmax (pk, prev * 0.9f));
    }
}

void DrumLevelProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void DrumLevelProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            undoManager.clearUndoHistory();
            const auto path = apvts.state.getProperty ("export").toString();
            const juce::File f = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
            if (f.existsAsFile() && getStage() == Stage::idle) { exportFile = f; stage = (int) Stage::ready; }
        }
}

juce::AudioProcessorEditor* DrumLevelProcessor::createEditor() { return new DrumLevelEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DrumLevelProcessor(); }
