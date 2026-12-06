// LACH Clean tests: a synthetic session of three tracks recorded together.
//   VOZ:  sung phrases (pitched, with vibrato) separated by pauses, a breath before each
//         phrase, and room noise.
//   BOMBO: kick hits with a natural decay.
//   TOM:  its own tom hits, plus the kick leaking into the mic about 26 dB down.
// Checks: phrases kept with their attack (ANTES) and tail, silences removed, bleed removed
// (and kept when FUGA is off), breaths kept / removed, hand edits, undo/redo, export of
// same-length WAVs, saved state, and pictures of the interface.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok   " : "  FAIL ") << what << std::endl;
    if (! ok) ++failures;
}

namespace
{
    constexpr double sr = 48000.0;
    constexpr double songSeconds = 20.0;

    struct Session
    {
        std::vector<float> voz, bombo, tom;
        std::vector<std::pair<double, double>> phrases;  // seconds
        std::vector<std::pair<double, double>> breaths;
        std::vector<double> kicks, toms;
    };

    Session makeSession()
    {
        Session s;
        const int n = (int) (songSeconds * sr);
        s.voz.assign ((size_t) n, 0.0f);
        s.bombo.assign ((size_t) n, 0.0f);
        s.tom.assign ((size_t) n, 0.0f);
        juce::Random rng (7);
        for (int i = 0; i < n; ++i)
        {
            s.voz[(size_t) i] = 0.0008f * (rng.nextFloat() * 2.0f - 1.0f);   // room noise (about -66 dBFS)
            s.tom[(size_t) i] = 0.0005f * (rng.nextFloat() * 2.0f - 1.0f);
        }
        // Voice: four phrases, each with a breath 0.5 s before it.
        s.phrases = { { 1.5, 4.0 }, { 6.0, 8.2 }, { 10.5, 13.0 }, { 15.0, 17.5 } };
        for (auto [a, b] : s.phrases)
        {
            const double br0 = a - 0.55, br1 = a - 0.15;
            s.breaths.push_back ({ br0, br1 });
            juce::IIRFilter lp;
            lp.setCoefficients (juce::IIRCoefficients::makeLowPass (sr, 2500.0));
            for (int i = (int) (br0 * sr); i < (int) (br1 * sr); ++i)
            {
                const double t = (i / sr - br0) / (br1 - br0);
                const float env = (float) std::sin (juce::MathConstants<double>::pi * t);
                s.voz[(size_t) i] += lp.processSingleSampleRaw (0.05f * env * (rng.nextFloat() * 2.0f - 1.0f));
            }
            double ph = 0.0;
            for (int i = (int) (a * sr); i < (int) (b * sr); ++i)
            {
                const double t = i / sr - a, len = b - a;
                const double f0 = 220.0 * (1.0 + 0.01 * std::sin (2.0 * juce::MathConstants<double>::pi * 5.5 * t));
                ph += 2.0 * juce::MathConstants<double>::pi * f0 / sr;
                double env = juce::jmin (1.0, t / 0.03) * juce::jmin (1.0, (len - t) / 0.08);
                env *= 0.6 + 0.4 * std::sin (juce::MathConstants<double>::pi * t / len); // phrase shape
                const double v = std::sin (ph) + 0.5 * std::sin (2 * ph) + 0.25 * std::sin (3 * ph);
                s.voz[(size_t) i] += (float) (0.2 * env * v);
            }
        }
        // Kick on every beat between 1 s and 18 s (120 bpm), and tom hits now and then.
        for (double t = 1.0; t < 18.0; t += 0.5) s.kicks.push_back (t);
        s.toms = { 3.25, 7.75, 12.25, 16.75 };
        auto hit = [&] (std::vector<float>& dst, double at, double freq, float gain, double decay)
        {
            const int start = (int) (at * sr);
            for (int i = 0; i < (int) (decay * 6.0 * sr) && start + i < n; ++i)
            {
                const double t = i / sr;
                const double f = freq * (1.0 + 1.5 * std::exp (-t / 0.01));
                dst[(size_t) (start + i)] += (float) (gain * std::exp (-t / decay) * std::sin (2.0 * juce::MathConstants<double>::pi * f * t));
            }
        };
        for (double k : s.kicks)
        {
            hit (s.bombo, k, 55.0, 0.8f, 0.06);
            hit (s.tom, k + 0.003, 55.0, 0.04f, 0.06);   // the kick leaking into the tom mic
        }
        for (double t : s.toms) hit (s.tom, t, 110.0, 0.8f, 0.12);
        return s;
    }

    juce::File writeWav (const juce::File& dir, const juce::String& name, const std::vector<float>& x)
    {
        auto f = dir.getChildFile (name + ".wav");
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 1, 24, {}, 0));
        os.release();
        juce::AudioBuffer<float> b (1, (int) x.size());
        b.copyFrom (0, 0, x.data(), (int) x.size());
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    const CleanProcessor::Track* trackNamed (const CleanProcessor& p, const juce::String& name)
    {
        for (int i = 0; i < p.getNumTracks(); ++i)
            if (p.getTrack (i).name == name) return &p.getTrack (i);
        return nullptr;
    }

    int indexNamed (const CleanProcessor& p, const juce::String& name)
    {
        for (int i = 0; i < p.getNumTracks(); ++i)
            if (p.getTrack (i).name == name) return i;
        return -1;
    }

    /** Share of the time between a and b (seconds) that sounds. */
    double audibleShare (const CleanProcessor::Track& t, double a, double b)
    {
        const double fs = t.frameSeconds();
        int on = 0, all = 0;
        for (int f = (int) std::lround (a / fs); f < (int) std::lround (b / fs) && f < (int) t.result.gain.size(); ++f, ++all)
            on += t.result.gain[(size_t) f] > 0.0f ? 1 : 0;
        return all > 0 ? (double) on / all : 0.0;
    }

    bool waitFor (std::function<bool()> done, int ms)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;
        while (! done())
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            if (juce::Time::getMillisecondCounter() > end) return false;
        }
        return true;
    }

    void setParam (CleanProcessor& p, const juce::String& id, float value)
    {
        auto* prm = p.apvts.getParameter (id);
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
        p.recomputeNow();
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lach-clean-test");
    dir.deleteRecursively();
    dir.createDirectory();
    const auto session = makeSession();
    const auto fVoz = writeWav (dir, "VOZ", session.voz);
    const auto fBombo = writeWav (dir, "BOMBO", session.bombo);
    const auto fTom = writeWav (dir, "TOM", session.tom);

    CleanProcessor proc;
    proc.setRateAndBufferSizeDetails (sr, 512);
    proc.prepareToPlay (sr, 512);
    proc.addFiles ({ fVoz.getFullPathName(), fBombo.getFullPathName(), fTom.getFullPathName(), fVoz.getFullPathName() });
    check (proc.getNumTracks() == 3, "three tracks loaded (the same file twice is skipped)");
    check (waitFor ([&] { return ! proc.isAnalysing(); }, 120000), "all tracks analysed");

    const auto* voz = trackNamed (proc, "VOZ");
    const auto* bombo = trackNamed (proc, "BOMBO");
    const auto* tom = trackNamed (proc, "TOM");
    check (voz && bombo && tom, "tracks found by name");
    if (! (voz && bombo && tom)) return 1;
    check (voz->result.voiceLike, "VOZ is recognised as a voice");
    check (! bombo->result.voiceLike, "BOMBO is not a voice");

    // Voice: phrases kept, long pauses silenced, the start never cut.
    {
        double minShare = 1.0;
        for (auto [a, b] : session.phrases) minShare = juce::jmin (minShare, audibleShare (*voz, a, b));
        check (minShare > 0.97, "every sung phrase sounds (" + juce::String (minShare * 100.0, 1) + " %)");
        const double attack = audibleShare (*voz, session.phrases[1].first - 0.03, session.phrases[1].first);
        check (attack > 0.9, "ANTES: the 30 ms before an entry sound too");
        check (audibleShare (*voz, 4.5, 5.2) < 0.05, "a long pause in the voice is silenced");
        check (audibleShare (*voz, 18.5, 19.8) < 0.05, "the end of the take is silenced");
        const double breathShare = audibleShare (*voz, session.breaths[2].first + 0.1, session.breaths[2].second - 0.1);
        check (breathShare > 0.8, "MANTENER: breaths stay");
    }
    // Kick: every hit and its decay kept, silent between hits only if the pause is long.
    {
        double minShare = 1.0;
        for (double k : session.kicks) minShare = juce::jmin (minShare, audibleShare (*bombo, k, k + 0.08));
        check (minShare > 0.95, "every kick hit sounds with its decay");
        check (audibleShare (*bombo, 18.6, 19.8) < 0.05, "after the last kick it is silent");
    }
    // Tom: own hits kept, kick bleed removed.
    {
        double minShare = 1.0;
        for (double t : session.toms) minShare = juce::jmin (minShare, audibleShare (*tom, t, t + 0.3));
        check (minShare > 0.95, "every tom hit sounds");
        int bleedKept = 0, bleedChecked = 0;
        for (double k : session.kicks)
        {
            bool nearTom = false;
            for (double t : session.toms) nearTom = nearTom || (k > t - 0.2 && k < t + 0.9);
            if (nearTom) continue;
            ++bleedChecked;
            if (audibleShare (*tom, k, k + 0.05) > 0.5) { ++bleedKept; std::cout << "    bleed kept at " << k << std::endl; }
        }
        check (bleedChecked > 10 && bleedKept == 0, "FUGA: the kick leaking into the tom is silenced ("
                                                      + juce::String (bleedKept) + " of " + juce::String (bleedChecked) + " left)");
        check (tom->result.bleeds > 10, "the tom lane counts the bleed (" + juce::String (tom->result.bleeds) + ")");

        setParam (proc, "fuga", 0.0f);
        int keptNow = 0;
        for (double k : session.kicks) keptNow += audibleShare (*tom, k, k + 0.05) > 0.5 ? 1 : 0;
        check (keptNow > 10, "FUGA off: the bleed is kept (" + juce::String (keptNow) + ")");
        proc.undo();
        check (juce::approximatelyEqual (proc.apvts.getRawParameterValue ("fuga")->load(), 50.0f) && tom->result.bleeds > 10,
               "DESHACER brings FUGA back");
        proc.redo();
        check (proc.apvts.getRawParameterValue ("fuga")->load() < 0.5f, "REHACER");
        proc.undo();
    }
    // Breaths: QUITAR / BAJAR.
    {
        setParam (proc, "resp", 2.0f);
        const auto& b = session.breaths[2];
        check (audibleShare (*voz, b.first + 0.1, b.second - 0.1) < 0.2, "QUITAR: the breath is silenced");
        check (audibleShare (*voz, session.phrases[2].first, session.phrases[2].second) > 0.97, "QUITAR keeps the phrase itself");
        check (voz->result.breaths >= 3, "breaths counted (" + juce::String (voz->result.breaths) + ")");
        setParam (proc, "resp", 1.0f);
        const double fs = voz->frameSeconds();
        const float g = voz->result.gain[(size_t) ((b.first + b.second) * 0.5 / fs)];
        check (g > 0.2f && g < 0.5f, "BAJAR: the breath is 10 dB lower (" + juce::String (g, 2) + ")");
        setParam (proc, "resp", 0.0f);
    }
    // ANTES / UMBRAL knobs move things.
    {
        const int before = voz->result.pieces;
        setParam (proc, "unir", 2000.0f);
        check (voz->result.pieces < before || before <= 4, "UNIR high: fewer pieces (" + juce::String (before) + " -> " + juce::String (voz->result.pieces) + ")");
        proc.undo();
    }
    // Hand edits.
    {
        const int vi = indexNamed (proc, "VOZ");
        proc.beginEdit();
        proc.addOverride (vi, 2.0, 2.5, false);
        check (audibleShare (*voz, 2.0, 2.5) < 0.01, "a piece silenced by hand");
        proc.beginEdit();
        proc.addOverride (vi, 4.6, 5.0, true);
        check (audibleShare (*voz, 4.6, 5.0) > 0.99, "a piece brought back by hand");
        proc.undo();
        check (audibleShare (*voz, 4.6, 5.0) < 0.05 && audibleShare (*voz, 2.0, 2.5) < 0.01, "undo removes only the last edit");
        proc.beginEdit();
        check (proc.removeOverridesAt (vi, 2.2), "right click forgets the hand edit");
        check (audibleShare (*voz, 2.0, 2.5) > 0.99, "and it sounds again");
        proc.beginEdit();
        proc.toggleRunAt (vi, 5.0);
        check (audibleShare (*voz, 4.5, 5.2) > 0.99, "double click on a silence makes it sound");
        proc.undo();
        check (audibleShare (*voz, 4.5, 5.2) < 0.05, "undo the double click");
    }
    // Saved with the Ableton session.
    {
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        CleanProcessor other;
        other.setStateInformation (mb.getData(), (int) mb.getSize());
        check (other.getNumTracks() == 3 && ! other.isAnalysing(), "the session reopens with its tracks, without analysing again");
        const auto* v2 = trackNamed (other, "VOZ");
        check (v2 != nullptr && v2->result.gain == voz->result.gain, "and exactly the same result");
    }
    // Export.
    {
        proc.exportAll();
        check (waitFor ([&] { return ! proc.isExporting(); }, 60000), "export finished");
        const auto files = proc.getExportedFiles();
        check (files.size() == 3 && proc.isExportCurrent(), "three clean WAVs written");
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        for (auto& path : files)
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (path)));
            check (r != nullptr && r->lengthInSamples == (juce::int64) session.voz.size() && r->sampleRate == sr,
                   juce::File (path).getFileName() + ": same length and rate as the original");
            if (r != nullptr && path.contains ("VOZ"))
            {
                juce::AudioBuffer<float> b (1, (int) r->lengthInSamples);
                r->read (&b, 0, b.getNumSamples(), 0, true, false);
                const float silent = b.getMagnitude (0, (int) (4.6 * sr), (int) (0.5 * sr));
                const int at = (int) (2.7 * sr);
                float maxDiff = 0.0f;
                for (int i = 0; i < 4800; ++i) maxDiff = juce::jmax (maxDiff, std::abs (b.getSample (0, at + i) - session.voz[(size_t) (at + i)]));
                check (silent == 0.0f, "VOZ export: the pause is digital silence");
                check (maxDiff < 1.0e-4f, "VOZ export: kept parts are the original audio, untouched");
            }
        }
    }
    // The audio going through the track is never changed.
    {
        juce::AudioBuffer<float> b (2, 512);
        juce::MidiBuffer m;
        for (int i = 0; i < 512; ++i) { b.setSample (0, i, 0.3f * std::sin (i * 0.1f)); b.setSample (1, i, 0.2f); }
        juce::AudioBuffer<float> copy (b);
        proc.processBlock (b, m);
        float d = 0.0f;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) d = juce::jmax (d, std::abs (b.getSample (c, i) - copy.getSample (c, i)));
        check (d == 0.0f, "audio through the plugin passes untouched");
    }

    // Pictures.
    if (argc > 1)
    {
        juce::PNGImageFormat png;
        const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        auto save = [&] (juce::Component& c, const juce::File& f)
        {
            auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f);
            f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        };
        setParam (proc, "resp", 2.0f);
        const int vi = indexNamed (proc, "VOZ");
        proc.beginEdit();
        proc.addOverride (vi, 8.6, 9.2, true);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<CleanEditor*> (ed.get());
        e->getPanel().refreshNow();
        save (*ed, out);
        std::cout << "  interface picture: " << out.getFullPathName() << std::endl;
        e->getPanel().getScreen().setView (5.0, 6.0);
        e->getPanel().refreshNow();
        save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-zoom.png"));
        CleanProcessor empty;
        std::unique_ptr<juce::AudioProcessorEditor> ed2 (empty.createEditor());
        dynamic_cast<CleanEditor*> (ed2.get())->getPanel().refreshNow();
        save (*ed2, out.getSiblingFile (out.getFileNameWithoutExtension() + "-vacio.png"));
    }

    dir.deleteRecursively();
    proc.getExportFolder().deleteRecursively();
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
