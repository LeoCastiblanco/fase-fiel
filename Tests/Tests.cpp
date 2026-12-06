// Test program for LACH Sound Replacement (formerly Pimp My Sound).
//  1. Replaced hits land at the exact position (and polarity) of the original hits.
//  2. With WET/DRY at 0 % the plugin output is the original, just delayed by the reported latency.
//  3. Renders a picture of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "../Source/DefaultSamples.h"
#include "../Source/PluginEditor.h"

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    float readInterp (const juce::AudioBuffer<float>& b, double pos)
    {
        const auto i = (int) std::floor (pos);
        const float mu = (float) (pos - i);
        auto at = [&] (int k) { return (k >= 0 && k < b.getNumSamples()) ? b.getSample (0, k) : 0.0f; };
        return at (i) + mu * (at (i + 1) - at (i));
    }

    void setParam (FaseFielProcessor& p, const juce::String& id, float value)
    {
        auto* param = p.apvts.getParameter (id);
        param->setValueNotifyingHost (param->convertTo0to1 (value));
    }

    struct TrueHit { double pos; float gain; int polarity; };

    const DrumSlot::HitInfo* nearestHit (const std::vector<DrumSlot::HitInfo>& log, double pos)
    {
        const DrumSlot::HitInfo* best = nullptr;
        for (auto& h : log)
            if (best == nullptr || std::abs (h.inputPosition - pos) < std::abs (best->inputPosition - pos))
                best = &h;
        return best;
    }

    /** Builds a drum track by placing 'kick' (fractional positions) plus some snare and noise. */
    juce::AudioBuffer<float> makeTrack (double sr, const juce::AudioBuffer<float>& kick,
                                        std::vector<TrueHit>& hits, bool addSnareAndNoise)
    {
        const int len = (int) (sr * 12.0);
        juce::AudioBuffer<float> track (2, len);
        track.clear();
        juce::Random rng (12345);

        double pos = sr * 0.3;
        while (pos < len - sr * 0.6)
        {
            TrueHit h { pos + rng.nextDouble(), 0.3f + 0.6f * rng.nextFloat(), rng.nextFloat() < 0.25f ? -1 : 1 };
            hits.push_back (h);
            for (int n = (int) h.pos; n < juce::jmin (len, (int) h.pos + kick.getNumSamples() + 2); ++n)
            {
                const float v = h.gain * (float) h.polarity * readInterp (kick, n - h.pos);
                track.addSample (0, n, v);
                track.addSample (1, n, v);
            }
            pos += sr * (0.25 + 0.35 * rng.nextDouble());
        }

        if (addSnareAndNoise)
        {
            auto snare = DefaultSamples::makeSnare (sr);
            for (double sp = sr * 0.5; sp < len - sr * 0.5; sp += sr * 0.5)
                for (int n = 0; n < snare.getNumSamples() && (int) sp + n < len; ++n)
                {
                    track.addSample (0, (int) sp + n, 0.25f * snare.getSample (0, n)); // snare bleed
                    track.addSample (1, (int) sp + n, 0.25f * snare.getSample (1, n));
                }
            for (int n = 0; n < len; ++n)
            {
                const float noise = 0.003f * (rng.nextFloat() * 2.0f - 1.0f);
                track.addSample (0, n, noise);
                track.addSample (1, n, noise);
            }
        }
        return track;
    }

    void runBlocks (FaseFielProcessor& p, juce::AudioBuffer<float>& audio, int blockSize)
    {
        juce::MidiBuffer midi;
        for (int start = 0; start < audio.getNumSamples(); start += blockSize)
        {
            const int n = juce::jmin (blockSize, audio.getNumSamples() - start);
            juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), 2, start, n);
            p.processBlock (view, midi);
        }
    }

    void alignmentTest (double sr, bool withBleed, float lowCutHz = 20.0f)
    {
        std::cout << "\nAlignment test @ " << sr << " Hz" << (withBleed ? " (with snare bleed + noise)" : "")
                  << (lowCutHz > 20.0f ? " LOW CUT " + juce::String (lowCutHz, 0).toStdString() + " Hz" : "") << std::endl;

        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (sr, 512);
        p.prepareToPlay (sr, 512);
        // With snare bleed the threshold is set above the bleed, as you would in a session.
        setParam (p, "kick_threshold", withBleed ? -18.0f : -30.0f);
        setParam (p, "kick_lowcut", lowCutHz);
        setParam (p, "mix", 1.0f);
        p.getSlot (0).enableHitLog (true);

        // The original track uses the same kick as the built-in replacement sound,
        // so a perfect alignment means a perfect match.
        auto kick = DefaultSamples::makeKick (sr);
        std::vector<TrueHit> truth;
        auto track = makeTrack (sr, kick, truth, withBleed);
        runBlocks (p, track, 512);

        const auto log = p.getSlot (0).takeHitLog();
        check (log.size() == truth.size(), "detected " + juce::String ((int) log.size()) + " of "
                                               + juce::String ((int) truth.size()) + " kicks, no extra hits");

        // Clean track: a quarter of a sample. With heavy snare bleed inside the kick
        // window: 0.2 ms, which is about 7 degrees of phase at 100 Hz.
        const double tolerance = withBleed ? 0.0002 * sr : 0.25;
        double maxErr = 0.0;
        int polarityOk = 0;
        for (size_t i = 0; i < truth.size(); ++i)
        {
            const auto* hit = nearestHit (log, truth[i].pos);
            const double err = hit != nullptr ? std::abs (hit->inputPosition - truth[i].pos) : 1.0e9;
            if (err > tolerance && std::getenv ("FASEFIEL_VERBOSE") != nullptr)
                std::cout << "     hit " << i << " at " << truth[i].pos / sr << " s gain " << truth[i].gain
                          << " pol " << truth[i].polarity << " -> error " << err
                          << " detect-true " << (hit ? hit->detectTime - truth[i].pos : 0) << " match " << (hit ? hit->match : 0) << std::endl;
            maxErr = juce::jmax (maxErr, err);
            if (hit != nullptr && hit->polarity == truth[i].polarity) ++polarityOk;
        }
        check (maxErr < tolerance, "max position error " + juce::String (maxErr, 3) + " samples (" +
                                  juce::String (maxErr / sr * 1.0e6, 2) + " microseconds)");
        check (polarityOk == (int) truth.size(), "polarity correct on " + juce::String (polarityOk) + " of "
                                                    + juce::String ((int) truth.size()) + " hits (some were flipped on purpose)");
    }

    void differentSampleTest (double sr)
    {
        std::cout << "\nDifferent replacement sample @ " << sr << " Hz" << std::endl;

        // Original kick: a lower kick with a softer attack and a different decay,
        // like a real mic'd kick that we replace with the built-in one.
        juce::AudioBuffer<float> original (1, (int) (0.5 * sr));
        double ph = 0.0;
        for (int i = 0; i < original.getNumSamples(); ++i)
        {
            const double t = i / sr;
            ph += juce::MathConstants<double>::twoPi * (44.0 + 90.0 * std::exp (-t / 0.05)) / sr;
            original.setSample (0, i, (float) (std::sin (ph) * std::exp (-t / 0.12) * juce::jmin (1.0, t / 0.002)));
        }

        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (sr, 256);
        p.prepareToPlay (sr, 256);
        setParam (p, "kick_threshold", -30.0f);
        p.getSlot (0).enableHitLog (true);

        std::vector<TrueHit> truth;
        auto track = makeTrack (sr, original, truth, false);
        runBlocks (p, track, 256);
        const auto log = p.getSlot (0).takeHitLog();
        if (std::getenv ("FASEFIEL_VERBOSE") != nullptr)
            for (auto& h : log) std::cout << "     log " << h.inputPosition / sr << " match " << h.match << std::endl;

        check (log.size() == truth.size(), "detected " + juce::String ((int) log.size()) + " of " + juce::String ((int) truth.size()));
        std::vector<double> errorsMs;
        double minMatch = 1.0;
        for (size_t i = 0; i < truth.size(); ++i)
        {
            const auto* hit = nearestHit (log, truth[i].pos);
            const double errMs = hit != nullptr ? std::abs (hit->inputPosition - truth[i].pos) / sr * 1000.0 : 1.0e9;
            errorsMs.push_back (errMs);
            if (hit != nullptr) minMatch = juce::jmin (minMatch, (double) hit->match);
            if (hit != nullptr && std::getenv ("FASEFIEL_VERBOSE") != nullptr)
                std::cout << "     hit " << i << " at " << truth[i].pos / sr << " s gain " << truth[i].gain << " err ms "
                          << (hit->inputPosition - truth[i].pos) / sr * 1000.0 << " detect-true ms "
                          << (hit->detectTime - truth[i].pos) / sr * 1000.0 << " match " << hit->match << std::endl;
        }
        std::sort (errorsMs.begin(), errorsMs.end());
        const double medianMs = errorsMs[errorsMs.size() / 2], maxMs = errorsMs.back();
        int within1 = 0;
        for (auto e : errorsMs) if (e < 1.0) ++within1;

        // With a different sample there is no single "true" offset: the waveforms are lined up
        // where they match best, which must stay close to where each real hit starts.
        check (medianMs < 1.0 && maxMs < 6.0,
               juce::String (within1) + " of " + juce::String ((int) errorsMs.size()) + " hits within 1 ms of the real start, median "
                   + juce::String (medianMs, 2) + " ms, worst " + juce::String (maxMs, 2) + " ms (hits ringing into each other), waveform match >= "
                   + juce::String (minMatch * 100.0, 1) + " %");
    }

    void dryNullTest (double sr)
    {
        std::cout << "\nDry path / latency test @ " << sr << " Hz" << std::endl;
        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (sr, 300);
        setParam (p, "mix", 0.0f);
        p.prepareToPlay (sr, 300);

        auto kick = DefaultSamples::makeKick (sr);
        std::vector<TrueHit> truth;
        auto input = makeTrack (sr, kick, truth, true);
        auto output = input;
        runBlocks (p, output, 300);

        const int L = p.getLatencySamples();
        double maxDiff = 0.0;
        for (int n = L; n < input.getNumSamples(); ++n)
            for (int c = 0; c < 2; ++c)
                maxDiff = juce::jmax (maxDiff, (double) std::abs (output.getSample (c, n) - input.getSample (c, n - L)));
        check (maxDiff < 1.0e-6, "output = input delayed by the reported latency (" + juce::String (L) + " samples), max diff "
                                     + juce::String (maxDiff));
    }

    void wetMatchesDryTest (double sr)
    {
        std::cout << "\nWet vs dry phase test @ " << sr << " Hz" << std::endl;
        // Same kick in and out, dynamics off, gain matched: wet should cancel the dry almost completely.
        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (sr, 512);
        p.prepareToPlay (sr, 512);
        setParam (p, "kick_dynamics", 0.0f);
        setParam (p, "kick_threshold", -30.0f);
        setParam (p, "mix", 1.0f);

        auto kick = DefaultSamples::makeKick (sr);
        juce::AudioBuffer<float> track (2, (int) (sr * 3));
        track.clear();
        const double hitPos[] = { 0.4 * sr + 0.31, 1.3 * sr + 0.77, 2.1 * sr + 0.5 };
        for (double hp : hitPos)
            for (int n = (int) hp; n < (int) hp + kick.getNumSamples() && n < track.getNumSamples(); ++n)
            {
                track.addSample (0, n, readInterp (kick, n - hp));
                track.addSample (1, n, readInterp (kick, n - hp));
            }

        auto wet = track;
        p.getSlot (0).enableHitLog (true);
        runBlocks (p, wet, 512);
        const int L = p.getLatencySamples();
        if (std::getenv ("FASEFIEL_VERBOSE") != nullptr)
            for (auto& h : p.getSlot (0).takeHitLog())
                std::cout << "     wet hit at " << h.inputPosition << " gain " << h.gain << " match " << h.match << std::endl;

        double sig = 0.0, err = 0.0;
        for (int n = L; n < track.getNumSamples(); ++n)
        {
            const double d = track.getSample (0, n - L), w = wet.getSample (0, n);
            sig += d * d;
            err += (d - w) * (d - w);
        }
        const double nullDb = 10.0 * std::log10 (err / sig + 1.0e-20);
        check (nullDb < -30.0, "wet minus dry residual " + juce::String (nullDb, 1) + " dB (lower is more in phase)");
    }

    /** Loud hits, ghost notes and a crescendo. At DINAMICA 100 % every replaced hit must be as
        loud as the original; UMBRAL decides whether the ghost notes are caught. */
    void dynamicsAndGhostTest (double sr)
    {
        std::cout << "\nDynamics + ghost notes test @ " << sr << " Hz" << std::endl;
        auto kick = DefaultSamples::makeKick (sr);

        juce::AudioBuffer<float> track (2, (int) (sr * 8));
        track.clear();
        std::vector<TrueHit> loud, ghosts;
        double pos = 0.3 * sr;
        for (int i = 0; i < 12; ++i, pos += 0.5 * sr)       // crescendo, -26 dB up to 0 dB, with ghosts between
        {
            loud.push_back ({ pos + 0.37, juce::Decibels::decibelsToGain (-26.0f + 26.0f * (float) i / 11.0f), 1 });
            if (i % 2 == 1)
                ghosts.push_back ({ pos + 0.25 * sr + 0.61, juce::Decibels::decibelsToGain (-38.0f), 1 });
        }
        auto place = [&] (const TrueHit& h)
        {
            for (int n = (int) h.pos; n < juce::jmin (track.getNumSamples(), (int) h.pos + kick.getNumSamples() + 2); ++n)
                for (int c = 0; c < 2; ++c)
                    track.addSample (c, n, h.gain * readInterp (kick, n - h.pos));
        };
        for (auto& h : loud) place (h);
        for (auto& h : ghosts) place (h);

        auto run = [&] (float thresholdDb)
        {
            FaseFielProcessor p;
            p.setRateAndBufferSizeDetails (sr, 512);
            p.prepareToPlay (sr, 512);
            setParam (p, "kick_threshold", thresholdDb);
            setParam (p, "mix", 1.0f);
            p.getSlot (0).enableHitLog (true);
            auto audio = track;
            runBlocks (p, audio, 512);
            return p.getSlot (0).takeHitLog();
        };

        // Threshold above the ghosts, below the softest loud hit: only the loud hits.
        const auto high = run (-34.0f);
        check (high.size() == loud.size(), "UMBRAL -34 dB: " + juce::String ((int) high.size()) + " hits, expected "
                                              + juce::String ((int) loud.size()) + " (ghost notes ignored)");
        double worst = 0.0;
        for (auto& h : loud)
            if (auto* d = nearestHit (high, h.pos))
                worst = juce::jmax (worst, (double) std::abs (juce::Decibels::gainToDecibels (std::abs (d->gain))
                                                              - juce::Decibels::gainToDecibels (h.gain)));
        check (worst < 1.0, "sample follows the crescendo, worst level error " + juce::String (worst, 2) + " dB");

        // Threshold under the ghosts: they are caught too, and stay soft.
        const auto low = run (-48.0f);
        check (low.size() == loud.size() + ghosts.size(), "UMBRAL -48 dB: " + juce::String ((int) low.size()) + " hits, expected "
                                                              + juce::String ((int) (loud.size() + ghosts.size())) + " (ghost notes caught)");
        double worstGhost = 0.0;
        for (auto& h : ghosts)
            if (auto* d = nearestHit (low, h.pos))
                worstGhost = juce::jmax (worstGhost, (double) std::abs (juce::Decibels::gainToDecibels (std::abs (d->gain)) + 38.0f));
        check (worstGhost < 2.0, "ghost notes stay soft, worst level error " + juce::String (worstGhost, 2) + " dB");
    }

    /** Dragging a sample in: real paths and file:// links count, other files don't. */
    void dropTest()
    {
        std::cout << "\nDrag and drop test" << std::endl;
        auto dir = juce::File::createTempFile ("pms_drop");
        dir.createDirectory();
        auto wav = dir.getChildFile ("Mi Kick 01.wav");
        auto txt = dir.getChildFile ("notas.txt");
        {
            juce::AudioBuffer<float> kick = DefaultSamples::makeKick (44100.0);
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (new juce::FileOutputStream (wav), 44100.0, 1, 24, {}, 0));
            w->writeFromAudioSampleBuffer (kick, 0, kick.getNumSamples());
        }
        txt.replaceWithText ("hola");

        check (FaseFielEditor::findAudioFile ({ wav.getFullPathName() }) == wav, "Finder-style path accepted");
        check (FaseFielEditor::findAudioFile ({ juce::URL (wav).toString (false) }) == wav, "file:// link accepted (" + juce::URL (wav).toString (false) + ")");
        check (FaseFielEditor::findAudioFile ({ txt.getFullPathName(), wav.getFullPathName() }) == wav, "first audio file picked from a mixed drag");
        check (FaseFielEditor::findAudioFile ({ txt.getFullPathName() }) == juce::File(), "non-audio file ignored");

        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* fe = dynamic_cast<FaseFielEditor*> (ed.get());
        fe->filesDropped ({ wav.getFullPathName() }, 500, 300);
        check (p.getSampleName (0).containsIgnoreCase ("Mi Kick 01"), "dropping the file loads it: " + p.getSampleName (0));
        dir.deleteRecursively();
    }

    /** The window can be resized; the size is kept with the session. */
    void resizeTest (const juce::File& snapshotFile)
    {
        std::cout << "\nWindow size test" << std::endl;
        juce::MemoryBlock saved;
        {
            FaseFielProcessor p;
            p.prepareToPlay (48000.0, 512);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            check (ed->getWidth() == 1000 && ed->getHeight() == 640, "opens at 100 % (1000 x 640)");
            ed->setSize (1500, 960);
            check (std::abs (p.uiScale.load() - 1.5f) < 0.001f, "dragged to 150 %");
            if (snapshotFile != juce::File())
            {
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
                juce::PNGImageFormat png;
                auto f = snapshotFile.getSiblingFile (snapshotFile.getFileNameWithoutExtension() + "-150.png");
                f.deleteFile();
                juce::FileOutputStream os (f);
                check (os.openedOk() && png.writeImageToStream (img, os), "150 % view rendered");
            }
            ed.reset();
            p.getStateInformation (saved);
        }
        FaseFielProcessor p2;
        p2.setStateInformation (saved.getData(), (int) saved.getSize());
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (p2.createEditor());
        check (ed2->getWidth() == 1500 && ed2->getHeight() == 960, "reopens at the saved size ("
                                       + juce::String (ed2->getWidth()) + " x " + juce::String (ed2->getHeight()) + ")");
    }

    /** Output meter: reports the peak, and the CLIP light only when the output reaches 0 dB. */
    void meterTest()
    {
        std::cout << "\nOutput meter test" << std::endl;
        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        setParam (p, "mix", 0.0f);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> b (2, 512);
        for (int i = 0; i < 40; ++i)
        {
            for (int n = 0; n < 512; ++n) for (int c = 0; c < 2; ++c) b.setSample (c, n, 0.5f * std::sin (0.05f * (float) n));
            p.processBlock (b, midi);
        }
        const float pk = p.outPeak[0].exchange (0.0f);
        check (std::abs (pk - 0.5f) < 0.01f && ! p.outClipped.exchange (false), "quiet signal: peak " + juce::String (pk, 3) + ", no CLIP");
        for (int i = 0; i < 40; ++i)
        {
            for (int n = 0; n < 512; ++n) for (int c = 0; c < 2; ++c) b.setSample (c, n, 1.2f * std::sin (0.05f * (float) n));
            p.processBlock (b, midi);
        }
        check (p.outClipped.exchange (false), "signal over 0 dB lights CLIP");
    }

    /** DESHACER / REHACER bring knob changes back and forth. */
    void undoTest()
    {
        std::cout << "\nUndo / redo test" << std::endl;
        FaseFielProcessor p;
        p.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor()); // the editor starts a new step per knob turn
        auto* thr = p.apvts.getParameter ("kick_threshold");
        auto value = [&] { return thr->convertFrom0to1 (thr->getValue()); };
        const float before = value();

        thr->beginChangeGesture();
        thr->setValueNotifyingHost (thr->convertTo0to1 (-40.0f));
        thr->endChangeGesture();
        p.apvts.copyState(); // let the change reach the history (normally done by a timer)
        check (p.undoManager.canUndo(), "a knob turn can be undone");

        p.undoManager.undo();
        check (std::abs (value() - before) < 0.05f, "DESHACER puts UMBRAL back to " + juce::String (value(), 1) + " dB");
        p.undoManager.redo();
        check (std::abs (value() + 40.0f) < 0.05f, "REHACER brings it to " + juce::String (value(), 1) + " dB again");
    }

    void snapshot (const juce::File& file)
    {
        std::cout << "\nRendering interface to " << file.getFullPathName() << std::endl;
        FaseFielProcessor p;
        p.setRateAndBufferSizeDetails (48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());

        // Play a drum track (kick with some snare bleed) so the waveform screen has something to show.
        setParam (p, "kick_threshold", -18.0f);
        auto kick = DefaultSamples::makeKick (48000.0);
        std::vector<TrueHit> truth;
        auto track = makeTrack (48000.0, kick, truth, true);
        track.applyGain (0.8f);
        runBlocks (p, track, 512);
        if (auto* fe = dynamic_cast<FaseFielEditor*> (ed.get()))
            fe->refreshNow();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png;
        file.deleteFile();
        juce::FileOutputStream os (file);
        check (os.openedOk() && png.writeImageToStream (img, os), "interface rendered");

        // Same interface while a file is being dragged over it.
        if (auto* fe = dynamic_cast<FaseFielEditor*> (ed.get()))
        {
            fe->fileDragEnter ({}, 500, 300);
            auto dragImg = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            auto dragFile = file.getSiblingFile (file.getFileNameWithoutExtension() + "-arrastrar.png");
            dragFile.deleteFile();
            juce::FileOutputStream ds (dragFile);
            check (ds.openedOk() && png.writeImageToStream (dragImg, ds), "drag-over view rendered");
            fe->fileDragExit ({});
        }

        // The help panel (click the plugin's name).
        if (auto* help = lach::findHelpHotspot (ed.get()))
        {
            help->show();
            auto helpImg = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            auto helpFile = file.getSiblingFile (file.getFileNameWithoutExtension() + "-ayuda.png");
            helpFile.deleteFile();
            juce::FileOutputStream hs (helpFile);
            check (hs.openedOk() && png.writeImageToStream (helpImg, hs), "help panel rendered");
            help->hide();
        }
        else check (false, "help hotspot found over the plugin name");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    alignmentTest (44100.0, false);
    alignmentTest (48000.0, true);
    alignmentTest (96000.0, true);
    alignmentTest (48000.0, true, 45.0f);
    differentSampleTest (48000.0);
    dryNullTest (48000.0);
    wetMatchesDryTest (48000.0);
    wetMatchesDryTest (44100.0);
    dynamicsAndGhostTest (48000.0);
    dropTest();
    meterTest();
    undoTest();
    resizeTest (argc > 1 ? juce::File (juce::String (argv[1])) : juce::File());

    if (argc > 1)
        snapshot (juce::File (juce::String (argv[1])));

    std::cout << "\n" << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
