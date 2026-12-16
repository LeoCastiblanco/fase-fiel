// Test program for LACH Even (natural instrument leveler).
//  1. Engine: synthetic instrument takes (plucked notes with a natural decay, held horn-like
//     notes, chords), from soft to loud, with pauses. Checks: every note ends up at the same
//     level, each note keeps its own decay, pauses stay untouched, CUANTO 0 % = same audio,
//     and the TRANSIENTES shaper changes the attacks only.
//  2. Plugin: simulated host: capture with the transport, stop, play back, save/restore.
//  3. Renders pictures of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/LevelEngine.h"
#ifndef PML_ENGINE_ONLY
 #include "../Source/PluginProcessor.h"
 #include "../Source/PluginEditor.h"
#endif

namespace
{
    int failures = 0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    struct Note { enum Type { pluck, held, chord } type; double start, length; float gainDb; double pitch; };

    struct Song
    {
        std::vector<Note> parts;
        std::vector<float> audio;
        double sr = 48000.0;
    };

    /** A take: phrases of notes from soft to loud with pauses between phrases. */
    Song makeSong (double sr, double seconds, int seed)
    {
        Song s;
        s.sr = sr;
        juce::Random rng (seed);
        double t = 0.5;
        int phrase = 0;
        while (t < seconds - 2.0)
        {
            const auto type = (Note::Type) (phrase % 3);
            const int count = 4 + rng.nextInt (4);
            for (int i = 0; i < count && t < seconds - 1.5; ++i)
            {
                Note n;
                n.type = type;
                n.start = t;
                n.length = type == Note::held ? 0.45 + 0.3 * rng.nextDouble() : 0.9 + 0.5 * rng.nextDouble();
                n.gainDb = -20.0f + 18.0f * rng.nextFloat();
                n.pitch = 110.0 * std::pow (2.0, rng.nextInt (24) / 12.0);
                s.parts.push_back (n);
                t += n.length;
            }
            t += 1.0 + rng.nextDouble(); // pause
            ++phrase;
        }
        s.audio.assign ((size_t) (seconds * sr), 0.0f);
        for (const auto& n : s.parts)
        {
            const int st = (int) (n.start * sr), len = (int) (n.length * sr);
            const float g = juce::Decibels::decibelsToGain (n.gainDb);
            const double pitches[3] = { n.pitch, n.pitch * 1.26, n.pitch * 1.5 };
            const int voices = n.type == Note::chord ? 3 : 1;
            for (int i = 0; i < len && st + i < (int) s.audio.size(); ++i)
            {
                const double tt = i / sr;
                double env = juce::jmin (1.0, tt / (n.type == Note::held ? 0.03 : 0.003));
                if (n.type == Note::held) env *= 0.85 + 0.15 * (1.0 - juce::jmin (1.0, tt / 0.1));
                else env *= std::exp (-tt * 2.3); // ~20 dB per second decay
                const double release = juce::jmin (1.0, (len - i) / (0.01 * sr));
                double v = 0;
                for (int k = 0; k < voices; ++k)
                    for (int h = 1; h <= 6; ++h)
                        v += std::sin (juce::MathConstants<double>::twoPi * pitches[k] * h * tt) / (h * voices);
                s.audio[(size_t) (st + i)] += (float) (0.3 * g * env * release * v);
            }
        }
        // a little noise floor (amp hiss)
        for (auto& v : s.audio) v += 1.0e-5f * (rng.nextFloat() - 0.5f);
        return s;
    }

    double rmsDb (const std::vector<float>& x, double t0, double t1, double sr)
    {
        const int a = juce::jmax (0, (int) (t0 * sr)), b = juce::jmin ((int) x.size(), (int) (t1 * sr));
        double e = 0;
        for (int i = a; i < b; ++i) e += (double) x[(size_t) i] * x[(size_t) i];
        return 10.0 * std::log10 (e / juce::jmax (1, b - a) + 1.0e-20);
    }

    std::vector<float> applyCurve (const std::vector<float>& x, const std::vector<float>& db, int hop)
    {
        std::vector<float> lin (db.size());
        for (size_t i = 0; i < db.size(); ++i)
            lin[i] = db[i] == 0.0f ? 1.0f : (db[i] <= -79.9f ? 0.0f : juce::Decibels::decibelsToGain (db[i], -200.0f));
        std::vector<float> y (x.size());
        for (size_t i = 0; i < x.size(); ++i)
        {
            const float g = LevelEngine::gainAt (lin, hop, (juce::int64) i);
            y[i] = g == 1.0f ? x[i] : x[i] * g;
        }
        return y;
    }

    double spread (const std::vector<double>& v)
    {
        double m = 0; for (auto x : v) m += x; m /= (double) v.size();
        double sd = 0; for (auto x : v) sd += (x - m) * (x - m);
        return std::sqrt (sd / (double) v.size());
    }

    void testEngine (double sr)
    {
        std::cout << "Engine at " << sr << " Hz" << std::endl;
        const auto song = makeSong (sr, 30.0, 7);
        const auto a = LevelEngine::analyse (song.audio.data(), (juce::int64) song.audio.size(), sr);
        check (a.isValid(), "analysis works");
        const auto on = LevelEngine::findOnsets (a);
        int found = 0;
        for (const auto& n : song.parts)
        {
            const int f = (int) (n.start * sr / a.hop);
            bool hit = false;
            for (int j = juce::jmax (0, f - 3); j <= juce::jmin ((int) on.size() - 1, f + 8); ++j) hit = hit || on[(size_t) j];
            found += hit ? 1 : 0;
        }
        int total = 0; for (auto o : on) total += o;
        std::cout << "         notes found: " << found << " of " << song.parts.size() << " (onsets marked: " << total << ")" << std::endl;
        if (std::getenv ("EVEN_DEBUG"))
        {
            for (const auto& nn : song.parts) std::cout << "  note " << nn.start << " type " << nn.type << " gain " << nn.gainDb << std::endl;
            for (size_t f = 0; f < on.size(); ++f) if (on[f]) std::cout << "  onset " << f * a.hop / sr << std::endl;
        }
        check (found >= (int) song.parts.size() * 9 / 10, "finds the start of (nearly) every note, chords included");

        for (int speed = 0; speed < 3; ++speed)
        {
            LevelEngine::Settings s;
            s.speed = speed;
            const auto curve = LevelEngine::computeCurve (a, s);
            const auto out = applyCurve (song.audio, curve, a.hop);
            std::vector<double> before, after, decayIn, decayOut;
            for (const auto& n : song.parts)
            {
                before.push_back (rmsDb (song.audio, n.start + 0.01, n.start + 0.08, sr));
                after.push_back (rmsDb (out, n.start + 0.01, n.start + 0.08, sr));
                if (n.type != Note::held && n.length > 0.8)
                {
                    decayIn.push_back (rmsDb (song.audio, n.start + 0.05, n.start + 0.15, sr) - rmsDb (song.audio, n.start + 0.6, n.start + 0.7, sr));
                    decayOut.push_back (rmsDb (out, n.start + 0.05, n.start + 0.15, sr) - rmsDb (out, n.start + 0.6, n.start + 0.7, sr));
                }
            }
            double decayErr = 0;
            for (size_t i = 0; i < decayIn.size(); ++i) decayErr += std::abs (decayIn[i] - decayOut[i]);
            decayErr /= (double) juce::jmax ((size_t) 1, decayIn.size());
            const char* names[] = { "LENTO", "AUTO", "RAPIDO" };
            std::cout << "         " << names[speed] << ": note spread " << spread (before) << " -> " << spread (after)
                      << " dB, decay kept within " << decayErr << " dB (natural decay " << (decayIn.empty() ? 0.0 : decayIn[0]) << " dB)" << std::endl;
            if (speed == 1)
            {
                check (spread (after) < 1.5 && spread (before) > 4.0, "AUTO: soft and loud notes end up at the same level");
                check (decayErr < 3.0, "AUTO: each note keeps its natural decay (no pumping)");
            }
            if (speed == 0) check (spread (after) < spread (before) * 0.6, "LENTO levels more gently");
            if (speed == 2) check (spread (after) < 1.5, "RAPIDO levels note by note");

            if (speed == 1)
            {
                // pauses untouched
                double worst = 0;
                for (size_t i = 0; i + 1 < song.parts.size(); ++i)
                {
                    const double endT = song.parts[i].start + song.parts[i].length, next = song.parts[i + 1].start;
                    if (next - endT < 0.9) continue;
                    const int f = (int) ((0.5 * (endT + next)) * sr / a.hop);
                    if (f < (int) curve.size()) worst = juce::jmax (worst, (double) std::abs (curve[(size_t) f]));
                }
                check (worst < 0.5, "pauses stay as recorded (no hiss pumped up)");
                double jump = 0;
                for (size_t f = 1; f < curve.size(); ++f) jump = juce::jmax (jump, (double) std::abs (curve[f] - curve[f - 1]));
                std::cout << "         biggest move in 5 ms: " << jump << " dB" << std::endl;
                check (jump < 6.0, "the volume moves smoothly (no jumps, no clicks)");
            }
        }
        LevelEngine::Settings zero;
        zero.amount = 0.0f;
        const auto c0 = LevelEngine::computeCurve (a, zero);
        bool flat = true;
        for (auto v : c0) flat = flat && v == 0.0f;
        check (flat, "CUANTO 0 %: the curve is exactly 0 dB everywhere");
    }

    void testTransients()
    {
        std::cout << "TRANSIENTES" << std::endl;
        const double sr = 48000.0;
        const auto song = makeSong (sr, 12.0, 3);
        auto run = [&] (float amount)
        {
            std::vector<float> l (song.audio), r (song.audio);
            LevelEngine::TransientShaper ts;
            ts.prepare (sr);
            for (size_t s = 0; s < l.size(); s += 512)
            {
                float* ch[2] = { l.data() + s, r.data() + s };
                ts.process (ch, 2, (int) juce::jmin ((size_t) 512, l.size() - s), amount);
            }
            return l;
        };
        const auto off = run (0.0f);
        check (off == song.audio, "0 %: exactly the original");
        const auto up = run (1.0f), down = run (-1.0f);
        double atkUp = 0, atkDown = 0, susUp = 0;
        int c = 0;
        for (const auto& n : song.parts)
        {
            if (n.type == Note::held) continue;
            const double a0 = rmsDb (song.audio, n.start, n.start + 0.008, sr);
            atkUp += rmsDb (up, n.start, n.start + 0.008, sr) - a0;
            atkDown += rmsDb (down, n.start, n.start + 0.008, sr) - a0;
            susUp += rmsDb (up, n.start + 0.3, n.start + 0.4, sr) - rmsDb (song.audio, n.start + 0.3, n.start + 0.4, sr);
            ++c;
        }
        atkUp /= c; atkDown /= c; susUp /= c;
        std::cout << "         +100 %: attack " << atkUp << " dB, body " << susUp << " dB;  -100 %: attack " << atkDown << " dB" << std::endl;
        check (atkUp > 3.0 && atkDown < -3.0 && std::abs (susUp) < 1.0, "it makes attacks stronger or softer and leaves the body of the note alone");
    }
}

#ifndef PML_ENGINE_ONLY
void testPlugin (const juce::String& screenshot);
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<LevelProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    testEngine (48000.0);
    testEngine (44100.0);
    testTransients();
#ifndef PML_ENGINE_ONLY
    testPlugin (argc > 1 ? juce::String (argv[1]) : juce::String());
#else
    juce::ignoreUnused (argc, argv);
#endif
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}

#ifndef PML_ENGINE_ONLY
//==============================================================================
void testPlugin (const juce::String& screenshot)
{
    std::cout << "Plugin (simulated Ableton)" << std::endl;
    const double sr = 48000.0;
    const int block = 512;
    const auto song = makeSong (sr, 24.0, 11);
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

    LevelProcessor proc;
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (juce::AudioChannelSet::stereo());
    layout.outputBuses.add (juce::AudioChannelSet::stereo());
    check (proc.setBusesLayout (layout), "accepts stereo in/out");
    proc.setPlayHead (&head);
    proc.setRateAndBufferSizeDetails (sr, block);
    proc.prepareToPlay (sr, block);

    const juce::int64 songOffset = (juce::int64) (2.0 * sr); // the vocal starts 2 s into the song
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    std::vector<float> outL ((size_t) length), outR ((size_t) length);
    auto inL = [&] (int i) { return song.audio[(size_t) i]; };
    auto inR = [&] (int i) { return 0.8f * song.audio[(size_t) i]; };

    auto runPass = [&] (LevelProcessor& p, bool tick)
    {
        head.playing = true;
        for (int s = 0; s < length; s += block)
        {
            head.pos = songOffset + s;
            const int n = juce::jmin (block, length - s);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, inL (s + i)); buf.setSample (1, i, inR (s + i)); }
            p.processBlock (buf, midi);
            for (int i = 0; i < n; ++i) { outL[(size_t) (s + i)] = buf.getSample (0, i); outR[(size_t) (s + i)] = buf.getSample (1, i); }
            if (tick && (s / block) % 16 == 0) p.runBackgroundNow(); // the message thread keeps up
        }
        head.playing = false;
        buf.setSize (2, block, false, false, true);
        buf.clear();
        p.processBlock (buf, midi); // the host stops
    };
    auto untouched = [&]
    {
        for (int i = 0; i < length; ++i)
            if (outL[(size_t) i] != inL (i) || outR[(size_t) i] != inR (i)) return false;
        return true;
    };

    proc.startCapture();
    check (proc.getStage() == LevelProcessor::Stage::armed, "CAPTURAR arms the capture");
    runPass (proc, true);
    check (untouched(), "while recording, the track sounds exactly as it is");
    check (proc.getStage() == LevelProcessor::Stage::analysing, "STOP starts the analysis");
    check (proc.getCaptureOrigin() == songOffset && proc.getCaptureLength() == length, "the capture knows where it sits in the song");
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    check (proc.waitUntilIdle (60000) && proc.getStage() == LevelProcessor::Stage::ready, "analysis finishes");
    std::cout << "         24 s analysed in " << (int) (juce::Time::getMillisecondCounterHiRes() - t0) << " ms" << std::endl;

    // Playback = the input times the engine's curve.
    runPass (proc, false);
    std::vector<float> mono ((size_t) length);
    for (int i = 0; i < length; ++i) mono[(size_t) i] = 0.5f * (inL (i) + inR (i));
    const auto a = LevelEngine::analyse (mono.data(), length, sr);
    const auto expect = applyCurve (song.audio, LevelEngine::computeCurve (a, {}), a.hop);
    double maxErr = 0, ratioErr = 0;
    for (int i = 0; i < length; ++i)
    {
        maxErr = juce::jmax (maxErr, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        ratioErr = juce::jmax (ratioErr, (double) std::abs (outR[(size_t) i] - 0.8f * outL[(size_t) i]));
    }
    check (maxErr < 1.0e-5, "playback applies the leveling curve at the right spot of the song");
    check (ratioErr < 1.0e-6, "left and right get the same volume (stereo image untouched)");
    {
        std::vector<double> lv;
        for (const auto& p : song.parts)
        {
            std::vector<float> o (outL.begin(), outL.end());
            lv.push_back (rmsDb (o, p.start + 0.01, p.start + 0.08, sr));
        }
        double mean = 0; for (auto v : lv) mean += v; mean /= (double) lv.size();
        double sd = 0; for (auto v : lv) sd += (v - mean) * (v - mean);
        sd = std::sqrt (sd / (double) lv.size());
        std::cout << "         note spread in the plugin's output: " << sd << " dB" << std::endl;
        check (sd < 1.5, "in the song, every note comes out at the same level");
    }

    // ESCUCHAR NIVELADA off, and CUANTO 0 %: bit for bit the original.
    proc.apvts.getParameter ("listen")->setValueNotifyingHost (0.0f);
    runPass (proc, false); // (the switch fades over 30 ms)
    runPass (proc, false);
    check (untouched(), "ESCUCHAR NIVELADA off: exactly the original");
    proc.apvts.getParameter ("listen")->setValueNotifyingHost (1.0f);
    proc.apvts.getParameter ("amount")->setValueNotifyingHost (0.0f);
    proc.waitUntilIdle (5000);
    runPass (proc, false);
    check (untouched(), "CUANTO 0 %: exactly the original, bit for bit");
    proc.apvts.getParameter ("amount")->setValueNotifyingHost (1.0f);
    proc.waitUntilIdle (5000);

    // Outside the captured part, untouched.
    {
        head.playing = true;
        head.pos = 0; // before the vocal starts
        buf.setSize (2, block, false, false, true);
        for (int i = 0; i < block; ++i) { buf.setSample (0, i, 0.3f); buf.setSample (1, i, 0.3f); }
        proc.processBlock (buf, midi);
        bool same = true;
        for (int i = 0; i < block; ++i) same = same && buf.getSample (0, i) == 0.3f;
        head.playing = false;
        check (same, "before the captured part, the track is untouched");
    }

    // DESHACER / REHACER on a knob.
    {
        auto* prm = proc.apvts.getParameter ("level");
        proc.runBackgroundNow();
        for (int i = 0; i < 5; ++i) { proc.runBackgroundNow(); juce::Thread::sleep (100); }
        prm->setValueNotifyingHost (prm->convertTo0to1 (4.0f));
        for (int i = 0; i < 5; ++i) { proc.runBackgroundNow(); juce::Thread::sleep (100); }
        proc.undo();
        const bool back = std::abs (prm->convertFrom0to1 (prm->getValue())) < 0.05f;
        proc.redo();
        const bool again = std::abs (prm->convertFrom0to1 (prm->getValue()) - 4.0f) < 0.05f;
        proc.undo();
        proc.waitUntilIdle (5000);
        proc.runBackgroundNow();
        check (back && again, "DESHACER and REHACER step back and forth through knob moves");
    }

    // TRANSIENTES at 0 % is off; moved, it changes only the attacks.
    {
        auto* prm = proc.apvts.getParameter ("trans");
        prm->setValueNotifyingHost (prm->convertTo0to1 (60.0f));
        runPass (proc, false);
        double diff = 0;
        for (int i = 0; i < length; ++i) diff = juce::jmax (diff, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        prm->setValueNotifyingHost (prm->convertTo0to1 (0.0f));
        runPass (proc, false);
        double same = 0;
        for (int i = 0; i < length; ++i) same = juce::jmax (same, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        check (diff > 1.0e-3 && same < 1.0e-5, "TRANSIENTES changes the sound when moved and nothing at 0 %");
        proc.waitUntilIdle (5000);
    }

    // Pieces moved by hand and listening inside the plugin.
    {
        LevelProcessor::Display d;
        int gen = -1;
        // The yellow voice: drag a whole phrase, cut a piece out of it and move only that.
        {
            proc.getDisplay (d, gen);
            const int count = (int) d.segments.size();
            int f = -1;
            for (int i = (int) d.kind.size() / 3; i < (int) d.kind.size(); ++i)
                if (d.kind[(size_t) i] == LevelEngine::voiced) { bool ok = true; for (int j = i; j < i + 60 && ok; ++j) ok = j < (int) d.kind.size() && d.kind[(size_t) j] == LevelEngine::voiced; if (ok) { f = i + 30; break; } }
            const auto before = d.curveDb;
            const int v = proc.voicePieceAt (f, true);
            proc.setBreathOffset (v, 4.0f);
            proc.getDisplay (d, gen);
            const auto& ph = d.segments[(size_t) v];
            const bool phraseUp = ph.user && ph.start < f - 20 && ph.end > f + 20 && std::abs (d.curveDb[(size_t) f] - before[(size_t) f] - 4.0f) < 0.2f;
            const bool cut = proc.cutVoice (f + 10);
            proc.getDisplay (d, gen);
            const int right = proc.voicePieceAt (f + 15, false);
            proc.setBreathOffset (right, -3.0f);
            proc.getDisplay (d, gen);
            const float leftNow = d.curveDb[(size_t) f] - before[(size_t) f], rightNow = d.curveDb[(size_t) f + 20] - before[(size_t) f + 20];
            float worstStep = 0.0f;
            for (int i = f - 5; i < f + 30; ++i) worstStep = juce::jmax (worstStep, std::abs ((d.curveDb[(size_t) i + 1] - before[(size_t) i + 1]) - (d.curveDb[(size_t) i] - before[(size_t) i])));
            std::cout << "         voice piece: phrase +4 " << phraseUp << ", after the cut left " << leftNow << " dB, right " << rightNow
                      << " dB, biggest step " << worstStep << " dB per 5 ms" << std::endl;
            check (phraseUp && cut && std::abs (leftNow - 4.0f) < 0.3f && std::abs (rightNow + 3.0f) < 0.3f && worstStep < 2.0f,
                   "dragging the wave moves its phrase; Alt + click cuts the voice so one piece moves alone, with no jump");
            proc.removeSegment (right);
            proc.removeSegment (v);
            proc.getDisplay (d, gen);
            check ((int) d.segments.size() == count && std::abs (d.curveDb[(size_t) f] - before[(size_t) f]) < 0.01f, "right-click removes the pieces again");
        }

        // Cmd + drag: drawing the white line by hand, millimetric, with undo and saving.
        {
            proc.getDisplay (d, gen);
            const int f0 = (int) d.curveDb.size() / 2;
            const auto before = d.curveDb;
            proc.beginHandStroke();
            proc.drawHand (f0, 6.0f, f0 + 20, 6.0f);
            proc.drawHand (f0 + 20, 6.0f, f0 + 40, -6.0f);
            proc.endHandStroke();
            proc.getDisplay (d, gen);
            const bool flat = std::abs (d.curveDb[(size_t) f0 + 10] - 6.0f) < 0.1f;
            const bool slope = std::abs (d.curveDb[(size_t) f0 + 30] - 0.0f) < 0.4f;
            const bool outside = std::abs (d.curveDb[(size_t) f0 - 20] - before[(size_t) f0 - 20]) < 0.01f;
            juce::MemoryBlock state;
            proc.getStateInformation (state);
            LevelProcessor again;
            again.setStateInformation (state.getData(), (int) state.getSize());
            LevelProcessor::Display d2; int g2 = -1;
            again.getDisplay (d2, g2);
            const bool saved = d2.curveDb.size() == d.curveDb.size() && std::abs (d2.curveDb[(size_t) f0 + 10] - 6.0f) < 0.1f;
            proc.undo();
            proc.getDisplay (d, gen);
            const bool undone = std::abs (d.curveDb[(size_t) f0 + 10] - before[(size_t) f0 + 10]) < 0.01f;
            proc.redo();
            proc.getDisplay (d, gen);
            const bool redone = std::abs (d.curveDb[(size_t) f0 + 10] - 6.0f) < 0.1f;
            proc.clearHand (0, (int) d.curveDb.size());
            proc.getDisplay (d, gen);
            const bool cleared = std::abs (d.curveDb[(size_t) f0 + 10] - before[(size_t) f0 + 10]) < 0.01f;
            std::cout << "         drawn: flat " << flat << " slope " << slope << " outside untouched " << outside << " saved " << saved
                      << " undo " << undone << " redo " << redone << " rubbed out " << cleared << std::endl;
            check (flat && slope && outside && saved && undone && redone && cleared,
                   "Cmd + drag draws the white line exactly where the mouse goes; saved with the song; DESHACER/REHACER; Cmd + right-click rubs it out");
        }

        // Cmd + click: listening inside the plugin while the song is stopped.
        {
            head.playing = false;
            proc.getDisplay (d, gen);
            int f = -1;
            for (int i = 0; i < (int) d.curveDb.size(); ++i) if (d.kind[(size_t) i] == LevelEngine::voiced && std::abs (d.curveDb[(size_t) i]) > 2.0f) { f = i; break; }
            proc.startPreview (f);
            const auto end = juce::Time::getMillisecondCounter() + 10000;
            while (! proc.isPreviewing() && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (10);
            while (proc.getPreviewPosition() < 0 && juce::Time::getMillisecondCounter() < end) juce::Thread::sleep (10);
            juce::AudioBuffer<float> b (2, 4800);
            juce::MidiBuffer m;
            for (int k = 0; k < 3; ++k) { b.clear(); proc.processBlock (b, m); }
            const auto pos = proc.getPreviewPosition();
            // compare with the take at that spot times the curve
            const auto& take = song.audio;
            const int at = (int) (pos - 1);
            const float g = juce::Decibels::decibelsToGain (d.curveDb[(size_t) juce::jlimit (0, (int) d.curveDb.size() - 1, at / d.hop)]);
            double err = 0, ref = 0;
            for (int i = 0; i < 480; ++i)
            {
                const int si = at - 479 + i;
                const float want = take[(size_t) si] * g;
                err += std::pow (b.getSample (0, 4800 - 480 + i) - want, 2.0); ref += want * want;
            }
            const bool moving = pos > (juce::int64) f * d.hop + 3 * 4800 - 10;
            proc.stopPreview();
            for (int k = 0; k < 2; ++k) { b.clear(); proc.processBlock (b, m); }
            const bool stopped = proc.getPreviewPosition() < 0 && b.getMagnitude (0, 2400, 2400) < 1.0e-6f;
            std::cout << "         preview from frame " << f << ": position " << pos << ", error " << 10 * std::log10 ((err + 1e-20) / (ref + 1e-20)) << " dB, stopped " << stopped << std::endl;
            check (moving && err < ref * 0.01 && stopped, "Cmd + click plays the leveled take from that point with the song stopped, and stops again");
            head.playing = false;
        }
    }

    // Leveled WAV for drag and drop.
    {
        const auto end = juce::Time::getMillisecondCounter() + 20000;
        while (! proc.isExportReady() && juce::Time::getMillisecondCounter() < end) { proc.runBackgroundNow(); juce::Thread::sleep (50); }
        proc.waitUntilIdle (10000);
        bool ok = proc.isExportReady();
        if (ok)
        {
            runPass (proc, false);
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (proc.getExportFile()));
            ok = r != nullptr && r->numChannels == 2 && r->lengthInSamples == songOffset + length && r->bitsPerSample == 32;
            if (ok)
            {
                juce::AudioBuffer<float> f (2, length);
                r->read (&f, 0, length, songOffset, true, true);
                double err = 0;
                for (int i = 0; i < length; ++i)
                    err = juce::jmax (err, (double) std::abs (f.getSample (0, i) - outL[(size_t) i]) + std::abs (f.getSample (1, i) - outR[(size_t) i]));
                ok = err < 1.0e-6;
            }
        }
        check (ok, "the leveled WAV (32-bit, stereo, starts at bar 1) matches what you hear");
    }

    // Saved with the song and brought back.
    {
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        std::cout << "         saved state: " << state.getSize() / 1024 << " KB for 24 s" << std::endl;
        LevelProcessor restored;
        restored.setBusesLayout (layout);
        restored.setPlayHead (&head);
        restored.setRateAndBufferSizeDetails (sr, block);
        restored.prepareToPlay (sr, block);
        restored.setStateInformation (state.getData(), (int) state.getSize());
        const auto before = outL;
        runPass (restored, false);
        double err = 0;
        for (size_t i = 0; i < before.size(); ++i) err = juce::jmax (err, (double) std::abs (outL[i] - before[i]));
        std::cout << "         after reopening, biggest difference: " << err << std::endl;
        check (restored.getStage() == LevelProcessor::Stage::ready && err < 1.0e-3, "reopening the song brings the leveling back");
    }

    // Freeze in Ableton: rendered faster than real time, with no time for the message thread.
    {
        LevelProcessor frozen;
        frozen.setBusesLayout (layout);
        frozen.setPlayHead (&head);
        frozen.setRateAndBufferSizeDetails (sr, block);
        frozen.setNonRealtime (true);
        frozen.prepareToPlay (sr, block);
        frozen.startCapture();
        runPass (frozen, false); // no timer ticks at all
        const bool full = frozen.getCaptureLength() == length;
        frozen.waitUntilIdle (60000);
        frozen.setNonRealtime (false);
        const auto before = outL;
        runPass (frozen, false);
        double err = 0;
        for (int i = 0; i < length; ++i) err = juce::jmax (err, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        std::cout << "         freeze capture: " << frozen.getCaptureLength() << " of " << length << " samples, difference " << err << std::endl;
        check (full && frozen.getStage() == LevelProcessor::Stage::ready && err < 1.0e-4, "Freeze (faster than real time) captures the whole take with no gaps");
    }

    // Drag the vocal file in: analysed at once, then it finds its own place in the song.
    {
        const auto wavFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lach-even-test.wav");
        wavFile.deleteFile();
        {
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (wavFile.createOutputStream().release());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 32, {}, 0));
            os.release();
            juce::AudioBuffer<float> b (2, length);
            for (int i = 0; i < length; ++i) { b.setSample (0, i, inL (i)); b.setSample (1, i, inR (i)); }
            w->writeFromAudioSampleBuffer (b, 0, length);
        }
        LevelProcessor dropped;
        dropped.setBusesLayout (layout);
        dropped.setPlayHead (&head);
        dropped.setRateAndBufferSizeDetails (sr, block);
        dropped.prepareToPlay (sr, block);
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        dropped.loadFile (wavFile);
        dropped.waitUntilIdle (60000);
        const auto loadMs = juce::Time::getMillisecondCounterHiRes() - t1;
        check (dropped.getStage() == LevelProcessor::Stage::locating, "a dropped file is analysed and waits for PLAY");
        std::cout << "         24 s file loaded and analysed in " << (int) loadMs << " ms" << std::endl;

        // Press play 8 s into the vocal, like jumping into the middle of the song.
        head.playing = true;
        const int from = (int) (8.0 * sr);
        double heard = 0.0;
        for (int s = from; s < length && dropped.getStage() == LevelProcessor::Stage::locating; s += block)
        {
            head.pos = songOffset + s;
            const int nn = juce::jmin (block, length - s);
            buf.setSize (2, nn, false, false, true);
            for (int i = 0; i < nn; ++i) { buf.setSample (0, i, inL (s + i)); buf.setSample (1, i, inR (s + i)); }
            dropped.processBlock (buf, midi);
            if ((s / block) % 4 == 0) { dropped.runBackgroundNow(); juce::Thread::sleep (2); }
            heard = (s - from) / sr;
        }
        head.playing = false;
        dropped.waitUntilIdle (10000);
        const auto origin = dropped.getCaptureOrigin();
        std::cout << "         found its place after " << heard << " s of playing; start " << origin << " (real " << songOffset << ")" << std::endl;
        check (dropped.getStage() == LevelProcessor::Stage::ready && std::abs (origin - songOffset) <= 120,
               "it finds where the take sits in the song by itself (within 2.5 ms)");

        runPass (dropped, false);
        double err = 0;
        for (int i = 0; i < length; ++i) err = juce::jmax (err, (double) std::abs (outL[(size_t) i] - expect[(size_t) i]));
        std::cout << "         biggest difference vs capturing: " << err << std::endl;
        check (err < 0.01, "a dropped file levels the same as a capture");

        // The clip placed off the 5 ms grid (any spot in the song), started near the end.
        {
            dropped.loadFile (wavFile);
            dropped.waitUntilIdle (60000);
            const juce::int64 off2 = (juce::int64) (31.7 * sr) + 77;
            head.playing = true;
            for (int s2 = (int) (15.0 * sr); s2 < length && dropped.getStage() == LevelProcessor::Stage::locating; s2 += block)
            {
                head.pos = off2 + s2;
                const int nn = juce::jmin (block, length - s2);
                buf.setSize (2, nn, false, false, true);
                for (int i = 0; i < nn; ++i) { buf.setSample (0, i, inL (s2 + i)); buf.setSample (1, i, inR (s2 + i)); }
                dropped.processBlock (buf, midi);
                if ((s2 / block) % 4 == 0) { dropped.runBackgroundNow(); juce::Thread::sleep (2); }
            }
            head.playing = false;
            dropped.waitUntilIdle (10000);
            std::cout << "         off-grid clip: found start " << dropped.getCaptureOrigin() << " (real " << off2 << ")" << std::endl;
            check (dropped.getStage() == LevelProcessor::Stage::ready && std::abs (dropped.getCaptureOrigin() - off2) <= 120,
                   "it also finds a clip placed anywhere, starting play near the end");
        }
        // Regression (LEO 2026-12-16: a dropped file stayed "listening" forever and could not be edited).
        {
            // 1) It can be edited right away, while it still looks for its place.
            dropped.loadFile (wavFile);
            dropped.waitUntilIdle (60000);
            LevelProcessor::Display d0; int g0 = -1;
            dropped.getDisplay (d0, g0);
            const bool editable = dropped.getStage() == LevelProcessor::Stage::locating && dropped.canEdit();
            const int mid = (int) d0.curveDb.size() / 2;
            const int piece = dropped.cutRange (mid - 40, mid + 40);
            if (piece >= 0) dropped.setBreathOffset (piece, 5.0f);
            dropped.runBackgroundNow();
            LevelProcessor::Display d1; int g1 = -1;
            dropped.getDisplay (d1, g1);
            const bool edited = piece >= 0 && d1.curveDb.size() == d0.curveDb.size()
                                && std::abs (d1.curveDb[(size_t) mid] - d0.curveDb[(size_t) mid] - 5.0f) < 0.5f;
            std::cout << "         dropped file: editable while locating " << editable << ", edit applied " << edited << std::endl;
            check (editable && edited, "a dropped file can be edited at once, before PLAY finds its place");

            // 2) TRANSIENTES turned up does not stop it from finding its place (edit is kept).
            dropped.apvts.getParameter ("trans")->setValueNotifyingHost (1.0f);
            head.playing = true;
            for (int s2 = (int) (5.0 * sr); s2 < length && dropped.getStage() == LevelProcessor::Stage::locating; s2 += block)
            {
                head.pos = songOffset + s2;
                const int nn = juce::jmin (block, length - s2);
                buf.setSize (2, nn, false, false, true);
                for (int i = 0; i < nn; ++i) { buf.setSample (0, i, inL (s2 + i)); buf.setSample (1, i, inR (s2 + i)); }
                dropped.processBlock (buf, midi);
                if ((s2 / block) % 4 == 0) { dropped.runBackgroundNow(); juce::Thread::sleep (2); }
            }
            head.playing = false;
            dropped.waitUntilIdle (10000);
            dropped.apvts.getParameter ("trans")->setValueNotifyingHost (0.5f);
            dropped.runBackgroundNow();
            LevelProcessor::Display d2; int g2 = -1;
            dropped.getDisplay (d2, g2);
            const bool kept = d2.curveDb.size() == d0.curveDb.size() && std::abs (d2.curveDb[(size_t) mid] - d0.curveDb[(size_t) mid] - 5.0f) < 0.5f;
            check (dropped.getStage() == LevelProcessor::Stage::ready && std::abs (dropped.getCaptureOrigin() - songOffset) <= 120 && kept,
                   "with TRANSIENTES at +100 it still finds its place, and the edit made before is kept");
        }
        {
            // 3) A dense instrument (strummed chords, only a few dB of rise and fall) is found too.
            juce::Random rng (5);
            const int len3 = (int) (20.0 * sr);
            std::vector<float> dense ((size_t) len3);
            double ph[3] = { 0, 0, 0 };
            float lp = 0.0f;
            for (int i = 0; i < len3; ++i)
            {
                const int chord = (int) (i / (0.5 * sr));
                const double t = std::fmod (i / sr, 0.5);
                const double lvl = 0.25 * (1.0 + 0.35 * std::sin (chord * 1.7)) * (0.75 + 0.25 * std::exp (-t * 6.0));
                const double base = 110.0 * std::pow (2.0, ((chord * 5) % 12) / 12.0);
                double v = 0;
                for (int k = 0; k < 3; ++k)
                {
                    ph[k] += base * (k == 0 ? 1.0 : (k == 1 ? 1.26 : 1.5)) / sr;
                    v += 2.0 * (ph[k] - std::floor (ph[k])) - 1.0;
                }
                lp = 0.85f * lp + 0.15f * (float) v;
                dense[(size_t) i] = (float) (lvl * lp / 3.0) + 0.002f * (rng.nextFloat() * 2 - 1);
            }
            auto denseFile = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("lach-even-dense.wav");
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os (denseFile.createOutputStream().release());
                std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), sr, 2, 32, {}, 0));
                os.release();
                juce::AudioBuffer<float> b (2, len3);
                for (int i = 0; i < len3; ++i) { b.setSample (0, i, dense[(size_t) i]); b.setSample (1, i, dense[(size_t) i]); }
                w->writeFromAudioSampleBuffer (b, 0, len3);
            }
            dropped.loadFile (denseFile);
            dropped.waitUntilIdle (60000);
            const juce::int64 off3 = (juce::int64) (10.0 * sr) + 33;
            head.playing = true;
            double heard3 = 0;
            for (int s3 = (int) (4.0 * sr); s3 < len3 && dropped.getStage() == LevelProcessor::Stage::locating; s3 += block)
            {
                head.pos = off3 + s3;
                const int nn = juce::jmin (block, len3 - s3);
                buf.setSize (2, nn, false, false, true);
                for (int i = 0; i < nn; ++i) { buf.setSample (0, i, dense[(size_t) (s3 + i)]); buf.setSample (1, i, dense[(size_t) (s3 + i)]); }
                dropped.processBlock (buf, midi);
                if ((s3 / block) % 4 == 0) { dropped.runBackgroundNow(); juce::Thread::sleep (2); }
                heard3 = (s3 - 4.0 * sr) / sr;
            }
            head.playing = false;
            dropped.waitUntilIdle (10000);
            std::cout << "         dense instrument: found start " << dropped.getCaptureOrigin() << " (real " << off3 << ") after " << heard3 << " s" << std::endl;
            check (dropped.getStage() == LevelProcessor::Stage::ready && std::abs (dropped.getCaptureOrigin() - off3) <= 120,
                   "a dense instrument (little rise and fall) also finds its place");
            denseFile.deleteFile();
        }
        wavFile.deleteFile();
    }

    // BORRAR: back to the original.
    {
        LevelProcessor other;
        other.setBusesLayout (layout);
        other.setPlayHead (&head);
        other.setRateAndBufferSizeDetails (sr, block);
        other.prepareToPlay (sr, block);
        other.startCapture();
        runPass (other, true);
        other.waitUntilIdle (60000);
        other.clearAll();
        runPass (other, false);
        check (untouched(), "BORRAR: the track sounds as recorded again");
    }

    if (screenshot.isNotEmpty())
    {
        juce::PNGImageFormat png;
        const juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (screenshot));
        auto save = [&] (juce::Component& c, const juce::File& f, float scale)
        {
            auto img = c.createComponentSnapshot (c.getLocalBounds(), true, scale);
            f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
        };
        // Playing, somewhere in the middle.
        head.playing = true;
        head.pos = songOffset + (juce::int64) (9.3 * sr);
        buf.setSize (2, block, false, false, true);
        for (int i = 0; i < block; ++i) { buf.setSample (0, i, inL ((int) (9.3 * sr) + i)); buf.setSample (1, i, inR ((int) (9.3 * sr) + i)); }
        proc.processBlock (buf, midi);
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        auto* e = dynamic_cast<LevelEditor*> (ed.get());
        e->refreshNow();
        save (*ed, out, 2.0f);
        std::cout << "  interface picture: " << out.getFullPathName() << std::endl;

        // A piece picked with Alt + drag and lowered by hand.
        {
            LevelProcessor::Display d;
            int gen = -1;
            proc.getDisplay (d, gen);
            const int nf = (int) d.peak.size();
            const int v = proc.cutRange (nf * 55 / 100, nf * 60 / 100);
            proc.setBreathOffset (v, -8.0f);
            e->getPanel().getScreen().selectSegment (v);
            e->refreshNow();
            check (v >= 0, "Alt + drag picks a piece of exactly that size");
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-pedazo.png"), 2.0f);
            proc.undo(); proc.undo();
            e->getPanel().getScreen().selectSegment (-1);
            e->refreshNow();
        }
        // Cmd + drag: a hand-drawn dip and bump on the white line.
        {
            LevelProcessor::Display d;
            int gen = -1;
            proc.getDisplay (d, gen);
            const double n = (double) d.peak.size();
            const int f0 = (int) (n * 0.30);
            proc.beginHandStroke();
            proc.drawHand (f0, -2.0f, f0 + 60, -9.0f);
            proc.drawHand (f0 + 60, -9.0f, f0 + 120, -9.0f);
            proc.drawHand (f0 + 120, -9.0f, f0 + 180, 4.0f);
            proc.drawHand (f0 + 180, 4.0f, f0 + 260, 2.0f);
            proc.endHandStroke();
            e->getPanel().getScreen().setView ((f0 - 200) / n, 700.0 / n);
            e->refreshNow();
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-dibujo.png"), 2.0f);
            proc.clearHand (0, (int) n);
            e->getPanel().getScreen().setView (0.0, 1.0);
        }
        // Cmd + Option + drag with a shaky hand: the line stays totally flat.
        {
            LevelProcessor::Display d;
            int gen = -1;
            proc.getDisplay (d, gen);
            const auto before = d.curveDb;
            auto& sc = e->getPanel().getScreen();
            sc.setView (0.3, 0.2);
            const auto b = sc.getLocalBounds().toFloat();
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            const auto mods = juce::ModifierKeys (juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier
                                                  | juce::ModifierKeys::leftButtonModifier);
            const juce::Point<float> down (b.getX() + b.getWidth() * 0.3f, b.getCentreY() - 25.0f);
            auto ev = [&] (juce::Point<float> p)
            {
                return juce::MouseEvent (src, p, mods, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &sc, &sc, juce::Time::getCurrentTime(),
                                         down, juce::Time::getCurrentTime(), 1, p != down);
            };
            sc.mouseDown (ev (down));
            for (int i = 1; i <= 40; ++i)
                sc.mouseDrag (ev ({ down.x + i * b.getWidth() * 0.01f, down.y + (i % 3 - 1) * 30.0f + (i % 7) * 4.0f }));
            sc.mouseUp (ev ({ down.x + 40 * b.getWidth() * 0.01f, down.y + 20.0f }));
            proc.getDisplay (d, gen);
            int changed = 0; float lo = 1e9f, hi = -1e9f;
            for (size_t f = 0; f < d.curveDb.size(); ++f)
                if (std::abs (d.curveDb[f] - before[f]) > 0.05f) { ++changed; }
            // inside the stroke (away from its two soft edges) the gain must be one single value
            int first = -1, last = -1;
            for (size_t f = 0; f < d.curveDb.size(); ++f)
                if (std::abs (d.curveDb[f] - before[f]) > 0.05f) { if (first < 0) first = (int) f; last = (int) f; }
            for (int f = first + 4; f <= last - 4 && first >= 0; ++f) { lo = juce::jmin (lo, d.curveDb[(size_t) f]); hi = juce::jmax (hi, d.curveDb[(size_t) f]); }
            std::cout << "         flat stroke: " << changed << " frames, spread " << (hi - lo) << " dB" << std::endl;
            check (changed > 50 && hi - lo < 0.05f, "Cmd + Option + drag draws a totally flat line, even with a shaky hand");
            proc.clearHand (0, (int) d.curveDb.size());
            sc.setView (0.0, 1.0);
        }
        head.playing = false;

        // Resizing: corner drag keeps the shape, everything scales, and the size is remembered.
        {
            const bool resizable = ed->isResizable();
            ed->setSize (1620, 900);
            const auto t = e->getPanel().getTransform();
            const bool scaled = std::abs (t.mat00 - 1.5f) < 0.01f;
            save (*ed, out.getSiblingFile (out.getFileNameWithoutExtension() + "-grande.png"), 1.0f);
            ed.reset();
            std::unique_ptr<juce::AudioProcessorEditor> again (proc.createEditor());
            const bool remembered = again->getWidth() == 1620 && again->getHeight() == 900;
            again->setSize (540, 300);
            const bool small = again->getWidth() == 540;
            again.reset();
            check (resizable && scaled && remembered && small, "plugin window resizes (50-200 %) and remembers its size");
            proc.apvts.state.setProperty ("uiWidth", LevelEditor::baseWidth, nullptr);
        }

        // Empty.
        proc.clearAll();
        std::unique_ptr<juce::AudioProcessorEditor> empty (proc.createEditor());
        dynamic_cast<LevelEditor*> (empty.get())->refreshNow();
        save (*empty, out.getSiblingFile (out.getFileNameWithoutExtension() + "-vacio.png"), 2.0f);
    }
}
#endif
