// Test program for LACH Guitar Polish.
//  1. Engine: LEO's EQ curve, smart cuts, nothing changes when everything is off, zero
//     latency, funk compressor, tape, room, no clicks, stability with random knobs, CPU.
//  2. Plugin: undo/redo, presets, chain order, save/restore.
//  3. Renders a picture of the interface (optional argument: output PNG path).

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include "../Source/ToneEngine.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"

namespace
{
    int failures = 0;
    constexpr double sr = 48000.0;

    void check (bool ok, const juce::String& what)
    {
        std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
        if (! ok) ++failures;
    }

    tone::Params allOff()
    {
        tone::Params p;
        for (auto& o : p.on) o = false;
        p.lowCutHz = 20.0f; p.highCutHz = 20000.0f;
        return p;
    }

    std::vector<float> noise (int n, int seed, float gain = 0.1f)
    {
        juce::Random r (seed);
        std::vector<float> v ((size_t) n);
        for (auto& x : v) x = gain * (r.nextFloat() * 2.0f - 1.0f);
        return v;
    }

    struct Stereo { std::vector<float> l, r; };

    Stereo run (const tone::Params& p, const std::vector<float>& in, std::function<void (int, tone::Params&)> change = {})
    {
        tone::Engine e;
        e.prepare (sr);
        auto q = p;
        e.setParams (q);
        Stereo s { in, in };
        const int block = 512;
        for (int i = 0; i < (int) in.size(); i += block)
        {
            if (change) { change (i, q); e.setParams (q); }
            const int n = std::min (block, (int) in.size() - i);
            e.process (s.l.data() + i, s.r.data() + i, n);
        }
        return s;
    }

    /** Transfer (dB) out/in at frequency f, from long noise (Welch, cross spectrum). */
    double transferDb (const std::vector<float>& x, const std::vector<float>& y, double f, int skip)
    {
        constexpr int order = 13, N = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<std::complex<double>> sxy (N / 2), sxx (N / 2);
        std::vector<float> bx (2 * N), by (2 * N);
        for (int start = skip; start + N <= (int) x.size(); start += N / 2)
        {
            std::fill (bx.begin(), bx.end(), 0.0f);
            std::fill (by.begin(), by.end(), 0.0f);
            for (int i = 0; i < N; ++i)
            {
                const float w = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * i / N);
                bx[(size_t) i] = x[(size_t) (start + i)] * w;
                by[(size_t) i] = y[(size_t) (start + i)] * w;
            }
            fft.performRealOnlyForwardTransform (bx.data());
            fft.performRealOnlyForwardTransform (by.data());
            for (int k = 0; k < N / 2; ++k)
            {
                const std::complex<double> X (bx[(size_t) (2 * k)], bx[(size_t) (2 * k + 1)]), Y (by[(size_t) (2 * k)], by[(size_t) (2 * k + 1)]);
                sxy[(size_t) k] += Y * std::conj (X);
                sxx[(size_t) k] += X * std::conj (X);
            }
        }
        const int k0 = (int) std::round (f / sr * N);
        std::complex<double> a; double b = 0;
        for (int k = std::max (1, k0 - 2); k <= k0 + 2; ++k) { a += sxy[(size_t) k]; b += sxx[(size_t) k].real(); }
        return 20.0 * std::log10 (std::abs (a) / b);
    }

    double rmsDb (const std::vector<float>& v, int a, int b)
    {
        double s = 0;
        for (int i = a; i < b; ++i) s += (double) v[(size_t) i] * v[(size_t) i];
        return 10.0 * std::log10 (s / std::max (1, b - a) + 1e-30);
    }

    std::vector<float> sine (int n, double f, float gain)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i) v[(size_t) i] = gain * (float) std::sin (2.0 * juce::MathConstants<double>::pi * f * i / sr);
        return v;
    }

    /** Something like a strummed guitar: decaying harmonic chords every half second. */
    std::vector<float> guitar (int n, int seed)
    {
        std::vector<float> v ((size_t) n, 0.0f);
        juce::Random r (seed);
        const double roots[] = { 82.4, 110.0, 146.8, 196.0 };
        for (int t = 0; t < n; t += (int) (sr * 0.5))
        {
            const double root = roots[r.nextInt (4)];
            const float g = 0.15f + 0.25f * r.nextFloat();
            for (int i = 0; i < (int) (sr * 0.5) && t + i < n; ++i)
            {
                const double tt = i / sr;
                double s = 0;
                for (double mul : { 1.0, 1.5, 2.0, 2.52 })
                    for (int h = 1; h <= 8; ++h)
                        s += std::sin (2.0 * juce::MathConstants<double>::pi * root * mul * h * tt) / (h * 1.3);
                v[(size_t) (t + i)] += (float) (g * 0.12 * std::exp (-tt * 5.0) * std::min (1.0, tt / 0.002) * s);
            }
        }
        return v;
    }

    //==============================================================================
    void engineTests()
    {
        std::cout << "Engine" << std::endl;
        const int n = (int) (sr * 8);
        const auto in = noise (n, 1);

        // 1. LEO's curve (EQ only, default knobs).
        {
            auto p = allOff();
            p.on[tone::modEq] = true;
            p.lowCutHz = 90.0f; p.highCutHz = 10000.0f;   // factory LOW CUT / HIGH CUT
            const auto out = run (p, in);
            const int skip = (int) (sr * 3); // let the smart part settle on steady noise
            const double d250 = transferDb (in, out.l, 250, skip), d700 = transferDb (in, out.l, 700, skip),
                         d1k = transferDb (in, out.l, 1150, skip), d2k5 = transferDb (in, out.l, 2500, skip),
                         d4k = transferDb (in, out.l, 4250, skip), d7k = transferDb (in, out.l, 7000, skip),
                         d14k = transferDb (in, out.l, 14000, skip), d100 = transferDb (in, out.l, 100, skip),
                         d40 = transferDb (in, out.l, 40, skip);
            std::cout << "    curve dB: 40 " << d40 << ", 100 " << d100 << ", 250 " << d250 << ", 700 " << d700 << ", 1150 " << d1k << ", 2500 " << d2k5
                      << ", 4250 " << d4k << ", 7000 " << d7k << ", 14000 " << d14k << std::endl;
            check (d250 < -2.0 && d250 > -5.5, "cut at 250 Hz (about -3 dB)");
            check (d700 < -1.5 && d700 > -5.0, "cut at 700 Hz");
            check (d2k5 < -1.0, "cut at 2.5 kHz");
            check (d4k < -1.0, "cut at 4.25 kHz");
            check (d7k > d4k + 1.5, "lift around 7 kHz above the 4.25 kHz cut");
            check (d14k < -4.0, "HIGH CUT 10 kHz: cuts above 10 kHz");
            check (d40 < -8.0 && d100 > -4.0, "LOW CUT 90 Hz: cuts the rumble, keeps the body");
            check (std::abs (d1k) < 1.5, "1.1 kHz almost untouched");
        }

        // 2. Smart cuts: a harsh ringing note at 2.5 kHz gets an extra cut, steady noise does not.
        {
            auto p = allOff();
            p.on[tone::modEq] = true;
            tone::Engine e;
            e.prepare (sr);
            e.setParams (p);
            auto sig = noise ((int) (sr * 4), 2, 0.05f);
            const auto ring = sine ((int) (sr * 4), 2500.0, 0.25f);
            for (int i = (int) (sr * 3); i < (int) (sr * 3.4); ++i) sig[(size_t) i] += ring[(size_t) i];
            auto r = sig;
            float extraQuiet = 0, extraRing = 0;
            for (int i = 0; i < (int) sig.size(); i += 256)
            {
                e.process (sig.data() + i, r.data() + i, 256);
                if (i > sr * 2.5 && i < sr * 2.9) extraQuiet = std::max (extraQuiet, e.getExtraCutDb (2));
                if (i > sr * 3.1 && i < sr * 3.35) extraRing = std::max (extraRing, e.getExtraCutDb (2));
            }
            std::cout << "    extra cut at 2.5 kHz: steady " << extraQuiet << " dB, ringing note " << extraRing << " dB" << std::endl;
            check (extraQuiet < 1.0, "smart cut stays quiet on steady sound");
            check (extraRing > 2.5, "smart cut digs in when 2.5 kHz rings too much");
        }

        // 3. Nothing on = exactly the same audio; modules on with amount 0 = same audio too.
        {
            const auto g = guitar ((int) sr * 2, 3);
            auto out = run (allOff(), g);
            float diff = 0;
            for (size_t i = 0; i < g.size(); ++i) diff = std::max (diff, std::abs (out.l[i] - g[i]) + std::abs (out.r[i] - g[i]));
            check (diff == 0.0f, "all modules off: identical audio");

            tone::Params p;
            p.on[tone::modEq] = false;
            p.comp = 0; p.cinta = 0; p.wow = 0; p.cuarto = 0;
            p.lowCutHz = 20.0f; p.highCutHz = 20000.0f;
            out = run (p, g);
            diff = 0;
            for (size_t i = 0; i < g.size(); ++i) diff = std::max (diff, std::abs (out.l[i] - g[i]));
            check (diff < 1.0e-6f, "COMP, CINTA, WOW, CUARTO at 0: identical audio");
        }

        // 4. Zero latency (you can record through it).
        {
            std::vector<float> imp ((size_t) sr, 0.0f);
            imp[1000] = 0.5f;
            auto p = tone::Params();
            p.on[tone::modTape] = false; p.on[tone::modRoom] = false;
            auto out = run (p, imp);
            int peak = 0;
            for (int i = 0; i < (int) imp.size(); ++i) if (std::abs (out.l[(size_t) i]) > std::abs (out.l[(size_t) peak])) peak = i;
            check (peak - 1000 >= 0 && peak - 1000 <= 2, "EQ + COMP: zero latency (peak at +" + juce::String (peak - 1000) + " samples)");

            p = tone::Params(); // defaults, with tape and room
            out = run (p, imp);
            peak = 0;
            for (int i = 0; i < 4000; ++i) if (std::abs (out.l[(size_t) i]) > std::abs (out.l[(size_t) peak])) peak = i;
            check (peak - 1000 < (int) (sr * 0.0015), "defaults (with tape wobble): under 1.5 ms (" + juce::String ((peak - 1000) / sr * 1000.0, 2) + " ms)");
        }

        // 5. Funk compressor: loud and soft parts end up much closer.
        {
            std::vector<float> sig;
            const auto soft = sine ((int) sr, 220.0, 0.03f), loud = sine ((int) sr, 220.0, 0.5f);
            for (int k = 0; k < 3; ++k) { sig.insert (sig.end(), soft.begin(), soft.end()); sig.insert (sig.end(), loud.begin(), loud.end()); }
            auto p = allOff();
            p.on[tone::modComp] = true;
            p.comp = 0.7f;
            const auto out = run (p, sig);
            const double inDiff = rmsDb (sig, (int) (sr * 5.5), (int) (sr * 6)) - rmsDb (sig, (int) (sr * 4.5), (int) (sr * 5));
            const double outDiff = rmsDb (out.l, (int) (sr * 5.5), (int) (sr * 6)) - rmsDb (out.l, (int) (sr * 4.5), (int) (sr * 5));
            std::cout << "    loud vs soft: in " << inDiff << " dB, out " << outDiff << " dB" << std::endl;
            check (outDiff < inDiff - 10.0, "COMP 70 %: squeezes the difference by more than 10 dB");
        }

        // 6. Tape: adds harmonics, keeps the level.
        {
            const auto s = sine ((int) sr * 2, 1000.0, 0.2f);
            auto p = allOff();
            p.on[tone::modTape] = true;
            p.cinta = 1.0f; p.wow = 0.0f;
            const auto out = run (p, s);
            const double h3 = transferDb (s, out.l, 1000, (int) (sr / 2)); // fundamental level change
            // Harmonic energy: remove the fundamental by comparing with a pure sine fit.
            double num = 0, den = 0;
            for (int i = (int) sr; i < (int) sr * 2; ++i) { num += out.l[(size_t) i] * s[(size_t) i]; den += s[(size_t) i] * s[(size_t) i]; }
            const double a = num / den;
            double resid = 0, tot = 0;
            for (int i = (int) sr; i < (int) sr * 2; ++i) { const double r = out.l[(size_t) i] - a * s[(size_t) i]; resid += r * r; tot += out.l[(size_t) i] * out.l[(size_t) i]; }
            const double thdDb = 10.0 * std::log10 (resid / tot);
            std::cout << "    tape: fundamental " << h3 << " dB, harmonics+change " << thdDb << " dB" << std::endl;
            check (std::abs (h3) < 3.0, "CINTA 100 %: level stays about the same");
            check (thdDb > -20.0 && thdDb < -2.0, "CINTA 100 %: clearly saturated");

            p.wow = 1.0f;
            p.cinta = 0.0f;   // WOW works on its own
            const auto w = run (p, sine ((int) sr * 4, 1000.0, 0.1f));
            // Wow: the zero crossings drift compared with a steady sine.
            int crossings[2] = { 0, 0 };
            for (int half = 0; half < 2; ++half)
                for (int i = (int) sr * (1 + half) ; i < (int) sr * (1 + half) + (int) (sr * 0.25); ++i)
                    if (w.l[(size_t) i - 1] < 0 && w.l[(size_t) i] >= 0) ++crossings[half];
            double maxDev = 0;
            {
                // instantaneous period spread
                std::vector<double> zc;
                for (int i = (int) sr; i < (int) sr * 4; ++i)
                    if (w.l[(size_t) i - 1] < 0 && w.l[(size_t) i] >= 0)
                        zc.push_back (i - 1 + w.l[(size_t) i - 1] / (w.l[(size_t) i - 1] - w.l[(size_t) i]));
                for (size_t k = 1; k < zc.size(); ++k) maxDev = std::max (maxDev, std::abs ((zc[k] - zc[k - 1]) - sr / 1000.0));
            }
            const double cents = 1200.0 * std::log2 (1.0 + maxDev / (sr / 1000.0));
            std::cout << "    wow: max pitch wobble " << cents << " cents" << std::endl;
            check (cents > 15.0 && cents < 90.0, "WOW 100 %: clearly out of tune, like an old tape (even with CINTA at 0)");

            // VELOCIDAD: a fast wow still detunes about as much (no clicks, finite).
            p.wowHz = 6.0f;
            const auto fast = run (p, sine ((int) sr * 3, 1000.0, 0.1f));
            double fastDev = 0;
            {
                std::vector<double> zc;
                for (int i = (int) sr; i < (int) sr * 3; ++i)
                    if (fast.l[(size_t) i - 1] < 0 && fast.l[(size_t) i] >= 0)
                        zc.push_back (i - 1 + fast.l[(size_t) i - 1] / (fast.l[(size_t) i - 1] - fast.l[(size_t) i]));
                for (size_t k = 1; k < zc.size(); ++k) fastDev = std::max (fastDev, std::abs ((zc[k] - zc[k - 1]) - sr / 1000.0));
            }
            const double fastCents = 1200.0 * std::log2 (1.0 + fastDev / (sr / 1000.0));
            std::cout << "    wow at 6 Hz: " << fastCents << " cents" << std::endl;
            check (fastCents > 15.0 && fastCents < 90.0, "WOW VELOCIDAD 6 Hz: fast wobble, same depth");
        }

        // 7. Room: early reflections + a short tail that dies away, wide stereo.
        {
            std::vector<float> imp ((size_t) (sr * 4), 0.0f);
            imp[100] = 0.8f;
            auto p = allOff();
            p.on[tone::modRoom] = true;
            p.cuarto = 0.6f;
            for (int type = 0; type < tone::numRooms; ++type)
            {
                p.roomType = type;
                const auto out = run (p, imp);
                const double early = rmsDb (out.l, (int) (sr * 0.004), (int) (sr * 0.06));
                const double mid = rmsDb (out.l, (int) (sr * 0.1), (int) (sr * 0.3));
                const double late = rmsDb (out.l, (int) (sr * 3.0), (int) (sr * 3.9));
                double lr = 0, ll = 0, rr = 0;
                for (int i = (int) (sr * 0.01); i < (int) (sr * 0.4); ++i) { lr += out.l[(size_t) i] * out.r[(size_t) i]; ll += out.l[(size_t) i] * out.l[(size_t) i]; rr += out.r[(size_t) i] * out.r[(size_t) i]; }
                const double corr = lr / std::sqrt (ll * rr + 1e-30);
                bool finite = true;
                for (float v : out.l) finite = finite && std::isfinite (v);
                std::cout << "    room " << tone::roomInfo (type).name << ": early " << early << " dB, tail " << mid << " dB, 3 s " << late << " dB, L/R corr " << corr << std::endl;
                check (finite && early > -60.0 && mid > -100.0 && late < mid - 30.0 && std::abs (corr) < 0.8,
                       juce::String ("room ") + tone::roomInfo (type).name + ": reflections, tail that dies, wide");
            }
        }

        // 8. No clicks when turning modules on/off or changing room.
        {
            const auto s = sine ((int) sr * 3, 330.0, 0.4f);
            const auto out = run (tone::Params(), s, [] (int i, tone::Params& q)
            {
                const int step = i / (int) (sr * 0.25);
                for (int m = 0; m < tone::numModules; ++m) q.on[m] = ((step + m) % 3) != 0;
                q.roomType = (step / 2) % tone::numRooms;
            });
            float maxJump = 0;
            for (size_t i = 1; i < out.l.size(); ++i) maxJump = std::max (maxJump, std::abs (out.l[i] - out.l[i - 1]));
            const float sineJump = 0.4f * 2.0f * (float) juce::MathConstants<double>::pi * 330.0f / (float) sr;
            std::cout << "    biggest sample jump " << maxJump << " (sine alone " << sineJump << ")" << std::endl;
            check (maxJump < sineJump * 3.0f, "power buttons and room changes: no clicks");
        }

        // 9. Random knobs, loud noise: always finite and sane.
        {
            juce::Random r (9);
            const auto sig = noise ((int) sr * 20, 4, 0.8f);
            const auto out = run (tone::Params(), sig, [&r] (int, tone::Params& q)
            {
                if (r.nextInt (8) != 0) return;
                q.cuerpo = r.nextFloat(); q.medios = r.nextFloat(); q.filo = r.nextFloat(); q.brillo = r.nextFloat();
                q.comp = r.nextFloat(); q.attack = r.nextFloat(); q.release = r.nextFloat(); q.compLevelDb = r.nextFloat() * 24 - 12;
                q.cinta = r.nextFloat(); q.wow = r.nextFloat(); q.roomType = r.nextInt (tone::numRooms);
                q.cuarto = r.nextFloat(); q.distancia = r.nextFloat(); q.cola = r.nextFloat();
                q.entradaDb = r.nextFloat() * 24 - 12; q.order = r.nextInt (24);
                for (auto& o : q.on) o = r.nextBool();
            });
            float peak = 0; bool finite = true;
            for (size_t i = 0; i < out.l.size(); ++i) { finite = finite && std::isfinite (out.l[i]) && std::isfinite (out.r[i]); peak = std::max (peak, std::abs (out.l[i])); }
            check (finite && peak < 30.0f, "random knobs for 20 s: stable (peak " + juce::String (peak, 2) + ")");
        }

        // 10. CPU.
        {
            const auto g = guitar ((int) sr * 30, 5);
            tone::Params p; p.cinta = 0.6f; p.cuarto = 0.4f; p.comp = 0.6f;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            run (p, g);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            const double x = 30000.0 / ms;
            std::cout << "    30 s of stereo guitar in " << ms << " ms (" << x << "x real time)" << std::endl;
            check (x > 15.0, "light on CPU (more than 15x real time, even on slow test machines)");
        }
    }

    //==============================================================================
    void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

    void pluginTests (const juce::String& pngPath)
    {
        std::cout << "Plugin" << std::endl;
        PolishProcessor proc;
        proc.setPlayConfigDetails (2, 2, sr, 512);
        proc.prepareToPlay (sr, 512);
        check (proc.getLatencySamples() == 0, "reports zero latency to the DAW");

        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        const auto g = guitar ((int) sr * 2, 6);
        auto play = [&] (int seconds)
        {
            for (int i = 0; i + 512 <= (int) sr * seconds; i += 512)
            {
                for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, g.data() + (i % ((int) g.size() - 512)), 512);
                proc.processBlock (buf, midi);
            }
        };
        play (1);
        bool finite = true;
        for (int i = 0; i < 512; ++i) finite = finite && std::isfinite (buf.getSample (0, i));
        check (finite, "processes audio");

        // Mono track.
        {
            PolishProcessor mono;
            juce::AudioProcessor::BusesLayout l;
            l.inputBuses.add (juce::AudioChannelSet::mono());
            l.outputBuses.add (juce::AudioChannelSet::mono());
            check (mono.setBusesLayout (l), "works on a mono track");
            mono.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> mb (1, 512);
            mb.copyFrom (0, 0, g.data(), 512);
            mono.processBlock (mb, midi);
            check (std::isfinite (mb.getSample (0, 100)), "mono processes audio");
        }

        // Undo / redo.
        auto* comp = proc.apvts.getParameter ("comp");
        const float before = proc.apvts.getRawParameterValue ("comp")->load();
        pump (100);
        proc.beginEdit();
        comp->beginChangeGesture();
        comp->setValueNotifyingHost (comp->convertTo0to1 (80.0f));
        comp->endChangeGesture();
        pump (200);
        proc.undo();
        pump (200);
        const float afterUndo = proc.apvts.getRawParameterValue ("comp")->load();
        proc.redo();
        pump (200);
        const float afterRedo = proc.apvts.getRawParameterValue ("comp")->load();
        check (std::abs (afterUndo - before) < 0.01f && std::abs (afterRedo - 80.0f) < 0.01f,
               "undo / redo (" + juce::String (before) + " -> 80 -> " + juce::String (afterUndo) + " -> " + juce::String (afterRedo) + ")");

        // Presets.
        const auto presets = proc.getPresets();
        check (presets.size() >= 9, "factory presets: " + juce::String (presets.size()));
        proc.loadPreset (2);
        check (std::abs (proc.apvts.getRawParameterValue ("comp")->load() - 85.0f) < 0.01f && proc.getPresetName() == "Funk Strat", "load preset Funk Strat");
        proc.stepPreset (1);
        check (proc.getPresetName() == presets[3].name, "next preset: " + proc.getPresetName());
        proc.loadPreset (0);
        check (std::abs (proc.apvts.getRawParameterValue ("comp")->load() - 60.0f) < 0.01f, "LEO preset = defaults");
        {
            const auto name = "zz-test-" + juce::String (juce::Random::getSystemRandom().nextInt (100000));
            check (proc.saveUserPreset (name), "save your own preset");
            const auto f = PolishProcessor::getUserPresetFolder().getChildFile (name + ".lachpreset");
            bool found = false;
            for (auto& pr : proc.getPresets()) found = found || pr.name == name;
            check (found && f.existsAsFile(), "your preset shows in the list");
            f.deleteFile();
        }

        // Chain order.
        auto o = proc.getOrder();
        std::swap (o[0], o[3]);
        proc.setOrder (o);
        check (proc.getOrder()[0] == tone::modRoom && proc.getOrder()[3] == tone::modEq, "chain order: swap EQ and CUARTO");
        proc.setOrder ({ 0, 1, 2, 3 });

        // Save / restore.
        proc.apvts.getParameter ("cinta")->setValueNotifyingHost (0.77f);
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        PolishProcessor other;
        other.setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (other.apvts.getRawParameterValue ("cinta")->load() - 77.0f) < 0.1f, "save / restore in the session");
        proc.apvts.getParameter ("cinta")->setValueNotifyingHost (0.25f);

        // Interface picture.
        proc.loadPreset (0);
        proc.apvts.getParameter ("comp")->setValueNotifyingHost (0.55f);
        proc.apvts.getParameter ("cuarto")->setValueNotifyingHost (0.25f);
        play (2);
        {
            std::unique_ptr<PolishEditor> ed (dynamic_cast<PolishEditor*> (proc.createEditor()));
            ed->setSize (polish::Panel::W, polish::Panel::H);
            for (int k = 0; k < 25; ++k) { play (0); for (int i = 0; i < 4; ++i) { buf.copyFrom (0, 0, g.data() + i * 512, 512); buf.copyFrom (1, 0, g.data() + i * 512, 512); proc.processBlock (buf, midi); } ed->getPanel().refreshNow(); }
            check (ed->getWidth() == polish::Panel::W, "interface opens at its size");
            if (pngPath.isNotEmpty())
            {
                auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
                juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (pngPath));
                out.deleteFile();
                juce::FileOutputStream os (out);
                juce::PNGImageFormat png;
                check (os.openedOk() && png.writeImageToStream (img, os), "picture saved: " + out.getFullPathName());
            }
            if (pngPath.isNotEmpty())
            {
                // The four rooms side by side (cuartos.png next to the main picture).
                juce::Image rooms (juce::Image::ARGB, 4 * 2 * 250, 2 * 140, true);
                {
                    juce::Graphics rg (rooms);
                    for (int t = 0; t < tone::numRooms; ++t)
                    {
                        auto* rt = proc.apvts.getParameter ("roomType");
                        rt->setValueNotifyingHost (rt->convertTo0to1 ((float) t));
                        ed->getPanel().refreshNow();
                        auto shot = ed->createComponentSnapshot ({ 931, 116, 250, 140 }, true, 2.0f);
                        rg.drawImageAt (shot, t * 500, 0);
                    }
                }
                juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (pngPath).getSiblingFile ("cuartos.png"));
                out.deleteFile();
                juce::FileOutputStream os (out);
                juce::PNGImageFormat png;
                png.writeImageToStream (rooms, os);
                auto* rt = proc.apvts.getParameter ("roomType");
                rt->setValueNotifyingHost (0.0f);

                // DISTANCIA 0 / 50 / 100 %: the amp comes close or goes back (distancia.png).
                juce::Image dists (juce::Image::ARGB, 3 * 2 * 250, 2 * 140, true);
                {
                    juce::Graphics dg (dists);
                    auto* dp = proc.apvts.getParameter ("distancia");
                    for (int k = 0; k < 3; ++k)
                    {
                        dp->setValueNotifyingHost (k * 0.5f);
                        for (int i = 0; i < 40; ++i) ed->getPanel().refreshNow();
                        dg.drawImageAt (ed->createComponentSnapshot ({ 931, 116, 250, 140 }, true, 2.0f), k * 500, 0);
                    }
                    dp->setValueNotifyingHost (0.3f);
                }
                juce::File dout (juce::File::getCurrentWorkingDirectory().getChildFile (pngPath).getSiblingFile ("distancia.png"));
                dout.deleteFile();
                juce::FileOutputStream dos (dout);
                juce::PNGImageFormat dpng;
                dpng.writeImageToStream (dists, dos);
            }
            ed->setSize (polish::Panel::W * 3 / 4, polish::Panel::H * 3 / 4);
            check (ed->getWidth() == polish::Panel::W * 3 / 4, "resizable (75 %)");
        }
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<PolishProcessor>()) return 0; // LACH_HELP_SHOT=picture.png: just the help panel
    engineTests();
    pluginTests (argc > 1 ? juce::String (argv[1]) : juce::String());
    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " TEST(S) FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
