// Test program for LACH Mirror (realistic doubles).
//  1. Engine: a synthetic vocal (legato syllables, vibrato, breaths, "s" sounds) is analysed
//     and doubled. Checks: the doubles are not copies (low correlation with the take and with
//     each other: mono-safe), both sides are equally loud, every syllable lands 5-40 ms away,
//     nothing explodes (no NaN, no clipping), guitar mode works too.
//  2. Plugin: simulated host: capture with the transport, stop, the doubles are made, play back
//     (nothing in the centre, breaths removed), save/restore.
//  3. Renders a picture of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/LevelEngine.h"
#include "../Source/MirrorEngine.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    const double formants[5][3] = { { 800, 1200, 2500 }, { 450, 1900, 2600 }, { 300, 2300, 3000 },
                                    { 500, 850, 2500 }, { 330, 800, 2300 } };

    struct Part { enum Type { vowel, sibilant, breath } type; double start, length; float gain; double pitch; int vowelIdx; };

    struct Song
    {
        std::vector<Part> parts;
        std::vector<float> audio;
        double sr = 48000.0;
    };

    struct Filter
    {
        double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
        static Filter make (double sr, double fc, bool high)
        {
            const double w = juce::MathConstants<double>::twoPi * fc / sr, c = std::cos (w), s = std::sin (w);
            const double al = s / (2.0 * 0.7071), a0 = 1.0 + al;
            Filter f;
            if (high) { f.b0 = (1 + c) / 2 / a0; f.b1 = -(1 + c) / a0; f.b2 = (1 + c) / 2 / a0; }
            else      { f.b0 = (1 - c) / 2 / a0; f.b1 = (1 - c) / a0;  f.b2 = (1 - c) / 2 / a0; }
            f.a1 = -2 * c / a0; f.a2 = (1 - al) / a0;
            return f;
        }
        float operator() (float x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return (float) y; }
    };

    void render (Song& s, juce::Random& rng)
    {
        const double sr = s.sr;
        for (const auto& p : s.parts)
        {
            const int start = (int) (p.start * sr), len = (int) (p.length * sr);
            const int fade = (int) ((p.type == Part::breath ? 0.06 : p.type == Part::sibilant ? 0.012 : 0.02) * sr);
            auto hp1 = Filter::make (sr, p.type == Part::sibilant ? 5000.0 : 500.0, true);
            auto hp2 = Filter::make (sr, p.type == Part::sibilant ? 5000.0 : 500.0, true);
            auto lp = Filter::make (sr, p.type == Part::sibilant ? 11000.0 : 2800.0, false);
            double phase = 0.0;
            for (int n = 0; n < len; ++n)
            {
                const int k = start + n;
                if (k < 0 || k >= (int) s.audio.size()) continue;
                const float env = juce::jmin (1.0f, (float) juce::jmin (n, len - 1 - n) / (float) fade);
                float v = 0.0f;
                if (p.type == Part::vowel)
                {
                    const double t = n / sr;
                    const double f0 = p.pitch * (1.0 + 0.012 * std::sin (juce::MathConstants<double>::twoPi * 5.5 * t));
                    phase += juce::MathConstants<double>::twoPi * f0 / sr;
                    for (int h = 1; h <= 30; ++h)
                    {
                        const double fh = f0 * h;
                        if (fh > sr * 0.45) break;
                        double a = 1.0 / h;
                        for (int f = 0; f < 3; ++f)
                        {
                            const double d = (fh - formants[p.vowelIdx][f]) / (90.0 + 40.0 * f);
                            a *= 1.0 + (f == 0 ? 6.0 : 3.0) / (1.0 + d * d);
                        }
                        v += (float) (0.06 * a * std::sin (phase * h));
                    }
                }
                else
                {
                    const float w = rng.nextFloat() * 2.0f - 1.0f;
                    v = lp (hp2 (hp1 (w))) * (p.type == Part::sibilant ? 0.9f : 0.5f);
                }
                s.audio[(size_t) k] += p.gain * env * v;
            }
        }
        for (auto& v : s.audio) v += 0.00005f * (rng.nextFloat() * 2.0f - 1.0f); // quiet room
    }

    /** Phrases of legato syllables from very soft to loud, breaths before phrases (some with
        a pause, some glued to the first syllable) and "s" sounds at word starts and ends. */
    Song makeSong (double sr, double seconds, juce::int64 seed)
    {
        Song s;
        s.sr = sr;
        juce::Random rng (seed);
        double pos = 0.4;
        int phrase = 0;
        while (pos < seconds - 3.0)
        {
            const bool glued = phrase % 3 == 1;
            s.parts.push_back ({ Part::breath, pos, 0.28 + 0.12 * rng.nextDouble(), 0.056f, 0, 0 });
            pos += s.parts.back().length + (glued ? -0.01 : 0.10 + 0.1 * rng.nextDouble());
            const int syllables = 3 + rng.nextInt (4);
            for (int i = 0; i < syllables; ++i)
            {
                if (rng.nextFloat() < 0.3f && i > 0)
                {
                    s.parts.push_back ({ Part::sibilant, pos, 0.09, 0.18f, 0, 0 });
                    pos += 0.08;
                }
                const float db = -20.0f + 20.0f * rng.nextFloat();
                const double len = 0.22 + 0.25 * rng.nextDouble();
                s.parts.push_back ({ Part::vowel, pos, len, juce::Decibels::decibelsToGain (db),
                                     160.0 + 140.0 * rng.nextDouble(), rng.nextInt (5) });
                pos += len - 0.02; // legato: the next syllable starts while this one ends
            }
            if (phrase % 2 == 0)
            {
                s.parts.push_back ({ Part::sibilant, pos + 0.01, 0.12, 0.18f, 0, 0 }); // a final "s"
                pos += 0.13;
            }
            pos += 0.5 + 0.6 * rng.nextDouble();
            ++phrase;
        }
        s.audio.assign ((size_t) (seconds * sr), 0.0f);
        render (s, rng);
        return s;
    }

    double rmsDb (const std::vector<float>& x, double from, double to, double sr)
    {
        const auto a = (size_t) juce::jmax (0.0, from * sr), b = (size_t) juce::jmin ((double) x.size(), to * sr);
        double e = 0;
        for (auto i = a; i < b; ++i) e += (double) x[i] * x[i];
        return 10.0 * std::log10 (e / (double) juce::jmax ((size_t) 1, b - a) + 1e-20);
    }


    double corr (const std::vector<float>& a, const std::vector<float>& b)
    {
        double sab = 0, saa = 0, sbb = 0;
        for (size_t i = 0; i < juce::jmin (a.size(), b.size()); ++i) { sab += (double) a[i] * b[i]; saa += (double) a[i] * a[i]; sbb += (double) b[i] * b[i]; }
        return sab / std::sqrt (saa * sbb + 1e-30);
    }

    bool finiteAndSafe (const std::vector<float>& x, float limit)
    {
        for (auto v : x) if (! std::isfinite (v) || std::abs (v) > limit) return false;
        return true;
    }

    /** L-R loudness difference (dB) over 200 ms windows where both sides sound. */
    double balanceP95 (const std::vector<float>& l, const std::vector<float>& r, double sr)
    {
        const int w = (int) (0.2 * sr);
        std::vector<double> diffs;
        double maxE = 0;
        std::vector<std::pair<double, double>> e;
        for (size_t i = 0; i + (size_t) w < l.size(); i += (size_t) w / 2)
        {
            double el = 0, er = 0;
            for (int k = 0; k < w; ++k) { el += (double) l[i + (size_t) k] * l[i + (size_t) k]; er += (double) r[i + (size_t) k] * r[i + (size_t) k]; }
            e.push_back ({ el, er });
            maxE = juce::jmax (maxE, juce::jmax (el, er));
        }
        for (auto& p : e)
            if (p.first > maxE * 1e-3 && p.second > maxE * 1e-3)
                diffs.push_back (std::abs (10.0 * std::log10 (p.first / p.second)));
        if (diffs.empty()) return 99.0;
        std::sort (diffs.begin(), diffs.end());
        return diffs[(size_t) (diffs.size() * 95 / 100)];
    }

    void testEngine (double sr, bool guitar)
    {
        std::cout << "Engine at " << sr << " Hz" << (guitar ? " (GUITARRA)" : " (VOZ)") << std::endl;
        const auto song = makeSong (sr, 16.0, 7);
        const auto len = (juce::int64) song.audio.size();
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto a = LevelEngine::analyse (song.audio.data(), len, sr);
        check (a.isValid(), "take analysed");
        MirrorEngine::Model m;
        if (! guitar)
        {
            m = MirrorEngine::analyse (song.audio.data(), len, sr, a.hop, a.kind);
            check (m.isValid(), "voice taken apart (WORLD)");
            int voiced = 0;
            for (auto f : m.f0) if (f > 0.0f) ++voiced;
            check (voiced > m.frames / 4, "pitch found in the sung parts (" + juce::String (voiced) + " of " + juce::String (m.frames) + " frames)");
        }
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        MirrorEngine::Settings s;
        s.guitar = guitar;
        auto r = MirrorEngine::render (song.audio.data(), len, m, a, s);
        const auto t2 = juce::Time::getMillisecondCounterHiRes();
        std::cout << "  analysis " << juce::String ((t1 - t0) / 1000.0, 2) << " s, doubles " << juce::String ((t2 - t1) / 1000.0, 2) << " s for 16 s" << std::endl;
        check (r.isValid() && (juce::int64) r.left.size() == len, "doubles made, same length as the take");
        if (! r.isValid()) return;
        check (finiteAndSafe (r.left, 1.2f) && finiteAndSafe (r.right, 1.2f), "no NaN, no clipping");
        const double cLR = corr (r.left, r.right), cL = corr (r.left, song.audio);
        check (std::abs (cLR) < 0.35, "the two doubles are different takes (L/R correlation " + juce::String (cLR, 3) + ")");
        check (std::abs (cL) < 0.6, "the double is not a copy of the take (correlation " + juce::String (cL, 3) + ")");
        const double bal = balanceP95 (r.left, r.right, sr);
        check (bal < 2.0, "both sides equally loud (95 % within " + juce::String (bal, 2) + " dB)");
        double sum = 0; int cnt = 0;
        double maxOff = 0;
        for (int f = 0; f < (int) r.srcLeft.size() && f < (int) a.kind.size(); ++f)
            if (a.kind[(size_t) f] == LevelEngine::voiced)
            {
                const double off = std::abs (r.srcLeft[(size_t) f] - f) * r.hop / sr * 1000.0;
                sum += off; ++cnt; maxOff = juce::jmax (maxOff, off);
            }
        const double mean = cnt > 0 ? sum / cnt : 0.0;
        check (mean > 5.0 && mean < 40.0 && maxOff < 70.0, "syllables land a little off (mean " + juce::String (mean, 1) + " ms, max " + juce::String (maxOff, 1) + " ms)");
        const double eT = rmsDb (song.audio, 0, 16, sr), eL = rmsDb (r.left, 0, 16, sr);
        check (std::abs (eT - eL) < 6.0, "doubles about as loud as the take (" + juce::String (eL - eT, 1) + " dB)");
        // A new take gives a different performance.
        s.seed = 2;
        auto r2 = MirrorEngine::render (song.audio.data(), len, m, a, s);
        check (r2.isValid() && std::abs (corr (r.left, r2.left)) < 0.9, "NUEVA TOMA changes the doubles");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<MirrorProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    if (argc >= 3 && juce::String (argv[1]) == "--render")
    {
        // LACHMirrorTests --render take.wav out.wav [guitar]: doubles of a real take, for listening.
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[2])));
        if (rd == nullptr) return 2;
        juce::AudioBuffer<float> b ((int) rd->numChannels, (int) rd->lengthInSamples);
        rd->read (&b, 0, b.getNumSamples(), 0, true, true);
        std::vector<float> mono ((size_t) b.getNumSamples());
        for (int i = 0; i < b.getNumSamples(); ++i) mono[(size_t) i] = b.getSample (0, i);
        const double sr = rd->sampleRate;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto a = LevelEngine::analyse (mono.data(), (juce::int64) mono.size(), sr);
        MirrorEngine::Settings st;
        st.guitar = argc > 4;
        MirrorEngine::Model m;
        if (! st.guitar) m = MirrorEngine::analyse (mono.data(), (juce::int64) mono.size(), sr, a.hop, a.kind);
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        auto r = MirrorEngine::render (mono.data(), (juce::int64) mono.size(), m, a, st);
        const auto t2 = juce::Time::getMillisecondCounterHiRes();
        auto cdb = LevelEngine::computeCurve (a, { 0.0f, 0.0f, -60.0f, 18.0f, 18.0f, 1, -7.0f });
        std::vector<float> lin (cdb.size());
        for (size_t i = 0; i < lin.size(); ++i) lin[i] = cdb[i] <= -79.9f ? 0.0f : std::pow (10.0f, cdb[i] / 20.0f);
        juce::AudioBuffer<float> o (2, (int) r.left.size());
        for (int i = 0; i < o.getNumSamples(); ++i)
        {
            o.setSample (0, i, r.left[(size_t) i] * LevelEngine::gainAt (lin, a.hop, (juce::int64) (MirrorEngine::frameValueAt (r.srcLeft, r.hop, i) * r.hop)));
            o.setSample (1, i, r.right[(size_t) i] * LevelEngine::gainAt (lin, a.hop, (juce::int64) (MirrorEngine::frameValueAt (r.srcRight, r.hop, i) * r.hop)));
        }
        juce::WavAudioFormat wav;
        juce::File (argv[3]).deleteFile();
        std::unique_ptr<juce::OutputStream> os (juce::File (argv[3]).createOutputStream().release());
        std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        os.release();
        wr->writeFromAudioSampleBuffer (o, 0, o.getNumSamples());
        std::cout << "analysis " << (t1 - t0) / 1000.0 << " s, render " << (t2 - t1) / 1000.0 << " s, length " << mono.size() / sr << " s" << std::endl;
        return 0;
    }
    testEngine (48000.0, false);
    testEngine (44100.0, false);
    testEngine (44100.0, true);
    void testPlugin (const juce::String&);
    testPlugin (argc > 1 ? juce::String (argv[1]) : juce::String());
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}

void testPlugin (const juce::String& screenshot)
{
    std::cout << "Plugin (simulated Ableton)" << std::endl;
    const double sr = 48000.0;
    const int block = 512;
    const auto song = makeSong (sr, 16.0, 11);
    const int length = (int) song.audio.size();

    struct Head : juce::AudioPlayHead
    {
        juce::int64 pos = 0; bool playing = false;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (playing);
            p.setTimeInSamples (pos);
            p.setBpm (120.0);
            return p;
        }
    } head;

    MirrorProcessor proc;
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    check (proc.setBusesLayout (layout), "accepts stereo in/out");
    proc.setPlayHead (&head);
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);

    const juce::int64 songOffset = (juce::int64) (2.0 * sr);
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    std::vector<float> outL ((size_t) length), outR ((size_t) length);
    auto runPass = [&] (MirrorProcessor& p, bool tick)
    {
        head.playing = true;
        for (int s = 0; s < length; s += block)
        {
            head.pos = songOffset + s;
            const int n = juce::jmin (block, length - s);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, song.audio[(size_t) (s + i)]); buf.setSample (1, i, song.audio[(size_t) (s + i)]); }
            p.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) { outL[(size_t) (s + i)] = buf.getSample (0, i); outR[(size_t) (s + i)] = buf.getSample (1, i); }
            if (tick && (s / block) % 16 == 0) p.runBackgroundNow();
        }
        head.playing = false;
        buf.setSize (2, block, false, false, true);
        buf.clear();
        p.processBlock (buf, midi);
    };

    proc.startCapture();
    runPass (proc, true);
    bool passthrough = true;
    for (int i = 0; i < length && passthrough; ++i) passthrough = outL[(size_t) i] == song.audio[(size_t) i];
    check (passthrough, "while capturing the track sounds as it is");
    check (proc.waitUntilIdle (180000), "analysis and doubles finish");
    check (proc.getStage() == MirrorProcessor::Stage::ready && proc.hasDubs(), "doubles ready");

    runPass (proc, false);
    const double cOut = corr (outL, outR);
    check (std::abs (cOut) < 0.35, "playback: different doubles left and right, nothing in the centre (correlation " + juce::String (cOut, 3) + ")");
    check (rmsDb (outL, 0, 16, sr) > -40.0, "playback: the doubles sound");
    // Breaths are removed (RESPIRACIONES at QUITAR by default): quiet in the middle of each breath.
    int breathsQuiet = 0, breaths = 0;
    for (const auto& prt : song.parts)
        if (prt.type == Part::breath && prt.length > 0.25)
        {
            // the breath moves with the double's timing (<= 40 ms): measure its core
            const double a = prt.start + 0.08, b = prt.start + prt.length - 0.08;
            ++breaths;
            if (rmsDb (outL, a, b, sr) < rmsDb (song.audio, a, b, sr) - 15.0) ++breathsQuiet;
        }
    check (breaths > 0 && breathsQuiet >= breaths * 3 / 4, "breaths taken out of the doubles (" + juce::String (breathsQuiet) + " of " + juce::String (breaths) + ")");

    // Mixer: S on DOBLE L = only the left double; unmuting the original brings it back in the centre.
    {
        auto set = [&] (const char* id, float v) { auto* prm = proc.apvts.getParameter (id); prm->setValueNotifyingHost (prm->convertTo0to1 (v)); };
        set ("dublsolo", 1.0f);
        runPass (proc, false);
        check (rmsDb (outR, 0, 16, sr) < -80.0 && rmsDb (outL, 0, 16, sr) > -40.0, "S on DOBLE L: only the left double sounds");
        set ("dublsolo", 0.0f);
        set ("origmute", 0.0f);
        set ("dublmute", 1.0f);
        set ("dubrmute", 1.0f);
        runPass (proc, false);
        check (corr (outL, song.audio) > 0.99, "ORIGINAL unmuted, doubles muted: the original voice comes through");
        set ("origvol", -6.0f);
        runPass (proc, false);
        check (std::abs ((rmsDb (outL, 0, 16, sr) - rmsDb (song.audio, 0, 16, sr)) + 6.0) < 0.3, "ORIGINAL fader at -6 dB");
        set ("origvol", 0.0f); set ("origmute", 1.0f); set ("dublmute", 0.0f); set ("dubrmute", 0.0f);
    }

    // Save / restore (a reopened song): the doubles come back.
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    {
        MirrorProcessor other;
        other.setBusesLayout (layout);
        other.setPlayHead (&head);
        other.setRateAndBufferSizeDetails (sr, block);
        other.prepareToPlay (sr, block);
        other.setStateInformation (state.getData(), (int) state.getSize());
        check (other.waitUntilIdle (180000) && other.hasDubs(), "reopened song: doubles made again from the saved take");
    }

    // Undo / redo a knob.
    {
        auto* p = proc.apvts.getParameter ("timing");
        p->setValueNotifyingHost (p->convertTo0to1 (35.0f));
        proc.runBackgroundNow();
        juce::Thread::sleep (400);
        proc.runBackgroundNow();
        proc.undo();
        check (std::abs (proc.apvts.getRawParameterValue ("timing")->load() - 20.0f) < 0.01f, "DESHACER brings the knob back");
        proc.redo();
        check (std::abs (proc.apvts.getRawParameterValue ("timing")->load() - 35.0f) < 0.01f, "REHACER moves it again");
        proc.waitUntilIdle (180000);
    }

    if (screenshot.isNotEmpty())
    {
        head.playing = true;
        head.pos = songOffset + (juce::int64) (6.3 * sr);
        buf.setSize (2, block, false, false, true);
        buf.clear();
        proc.processBlock (buf, midi);
        MirrorEditor ed (proc);
        ed.setSize (MirrorEditor::baseWidth, MirrorEditor::baseHeight);
        ed.refreshNow();
        juce::PNGImageFormat png;
        const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
        auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f);
        out.deleteFile();
        if (auto os = out.createOutputStream()) png.writeImageToStream (img, *os);
        check (out.existsAsFile(), "interface picture written");
    }
    proc.clearAll();
}
