// LACH Phase tests: known signals must read as expected in every band, the sound must pass
// untouched, and pictures of the interface are rendered (argument: path of the PNG).
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/HelpText.h"
#include <iostream>

namespace
{
int failures = 0;
void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  [OK]   " : "  [FAIL] ") << what << std::endl;
    if (! ok) ++failures;
}

constexpr double sr = 48000.0;

struct Filter
{
    juce::IIRFilter f;
    Filter (const juce::IIRCoefficients& c) { f.setCoefficients (c); }
    float operator() (float x) { return f.processSingleSampleRaw (x); }
};

/** Feeds `seconds` of a stereo signal (gen(i, l, r)) through the processor; calls tick every 1/30 s. */
template <typename Gen>
void run (PhaseProcessor& p, double seconds, Gen gen, std::function<void()> tick = {})
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    const int total = (int) (seconds * sr);
    int done = 0, sinceTick = 0;
    while (done < total)
    {
        const int n = juce::jmin (512, total - done);
        buf.setSize (2, n, false, false, true);
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0;
            gen (done + i, l, r);
            buf.setSample (0, i, l);
            buf.setSample (1, i, r);
        }
        p.processBlock (buf, midi);
        done += n;
        sinceTick += n;
        if (tick && sinceTick >= (int) (sr / 30.0)) { sinceTick = 0; tick(); }
    }
}

juce::String fmt (float v) { return juce::String (v, 3); }

std::vector<lph::Advice> adviceOf (PhaseProcessor& p, float lagMs[lph::numBands])
{
    lph::BandStats st[lph::numBands + 1];
    for (int b = 0; b <= lph::numBands; ++b) st[b] = p.analyzer.get (b);
    return lph::makeAdvice (st, lagMs, lph::defaultSplits);
}

void setParam (PhaseProcessor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

bool adviceHas (const std::vector<lph::Advice>& a, const juce::String& word)
{
    for (auto& x : a) if (x.title.containsIgnoreCase (word)) return true;
    return false;
}

std::unique_ptr<PhaseProcessor> fresh()
{
    auto p = std::make_unique<PhaseProcessor>();
    p->setRateAndBufferSizeDetails (sr, 512);
    p->prepareToPlay (sr, 512);
    return p;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (lach::helpShotRequested<PhaseProcessor>()) return 0;
    juce::Random rnd (7);
    float noLag[lph::numBands] = {};

    std::cout << "Mono signal: every band at +1" << std::endl;
    {
        auto p = fresh();
        run (*p, 3.0, [&] (int, float& l, float& r) { l = r = rnd.nextFloat() * 0.4f - 0.2f; });
        for (int b = 0; b <= lph::numBands; ++b)
            check (p->analyzer.get (b).corr > 0.98f, "band " + juce::String (b) + " corr " + fmt (p->analyzer.get (b).corr));
        check (std::abs (p->analyzer.get (lph::subs).monoLossDb) < 0.1f, "no loss in mono");
        auto a = adviceOf (*p, noLag);
        check (adviceHas (a, "mono"), "advice: mix is almost mono (" + a[0].title + ")");
    }

    std::cout << "One side flipped: every band at -1, polarity advice" << std::endl;
    {
        auto p = fresh();
        run (*p, 3.0, [&] (int, float& l, float& r) { l = rnd.nextFloat() * 0.4f - 0.2f; r = -l; });
        for (int b = 0; b <= lph::numBands; ++b)
            check (p->analyzer.get (b).corr < -0.98f, "band " + juce::String (b) + " corr " + fmt (p->analyzer.get (b).corr));
        auto a = adviceOf (*p, noLag);
        check (! a.empty() && a[0].level == lph::Advice::bad && a[0].title.containsIgnoreCase ("polaridad"), "first advice: " + a[0].title);
    }

    std::cout << "Independent noise: around 0" << std::endl;
    {
        auto p = fresh();
        run (*p, 4.0, [&] (int, float& l, float& r) { l = rnd.nextFloat() * 0.4f - 0.2f; r = rnd.nextFloat() * 0.4f - 0.2f; });
        for (int b = 0; b <= lph::numBands; ++b)
            check (std::abs (p->analyzer.get (b).corr) < 0.15f, "band " + juce::String (b) + " corr " + fmt (p->analyzer.get (b).corr));
        check (std::abs (p->analyzer.get (lph::full).monoLossDb + 3.0f) < 0.6f, "about -3 dB in mono: " + fmt (p->analyzer.get (lph::full).monoLossDb));
    }

    std::cout << "Wide subs only (everything above mono): only the low bands complain; MONO on subs fixes it" << std::endl;
    {
        auto p = fresh();
        Filter lpA (juce::IIRCoefficients::makeLowPass (sr, 70.0)), lpB (juce::IIRCoefficients::makeLowPass (sr, 70.0));
        Filter hp (juce::IIRCoefficients::makeHighPass (sr, 700.0));
        run (*p, 4.0, [&] (int, float& l, float& r)
        {
            const float common = hp (rnd.nextFloat() - 0.5f) * 0.3f;
            l = common + lpA (rnd.nextFloat() - 0.5f) * 1.5f;
            r = common + lpB (rnd.nextFloat() - 0.5f) * 1.5f;
        });
        const auto lo = p->analyzer.get (lph::subs), mi = p->analyzer.get (lph::mids), hi = p->analyzer.get (lph::highs);
        check (lo.corr < 0.3f, "subs corr " + fmt (lo.corr));
        check (mi.corr > 0.9f, "mids corr " + fmt (mi.corr));
        check (hi.corr > 0.95f, "highs corr " + fmt (hi.corr));
        auto a = adviceOf (*p, noLag);
        bool onlyLows = ! a.empty();
        for (auto& x : a) onlyLows = onlyLows && x.band >= 0 && x.band <= lph::lowMids;
        check (onlyLows, "advice only about the low bands: " + a[0].title);
        check (a[0].text.contains ("MONO"), "advice points to the MONO button");

        setParam (*p, "mono1", 1.0f);
        setParam (*p, "mono2", 1.0f);
        run (*p, 4.0, [&] (int, float& l, float& r)
        {
            const float common = hp (rnd.nextFloat() - 0.5f) * 0.3f;
            l = common + lpA (rnd.nextFloat() - 0.5f) * 1.5f;
            r = common + lpB (rnd.nextFloat() - 0.5f) * 1.5f;
        });
        check (p->analyzer.get (lph::subs).corr > 0.97f, "with MONO on subs and low mids: subs corr " + fmt (p->analyzer.get (lph::subs).corr));
        check (p->analyzer.get (lph::highs).corr > 0.95f, "highs still fine: " + fmt (p->analyzer.get (lph::highs).corr));
        check (p->isFixing(), "fix light on");
    }

    std::cout << "Width: 0 % on every band = mono, 150 % = wider" << std::endl;
    {
        auto p = fresh();
        for (int k = 1; k <= lph::numBands; ++k) setParam (*p, "w" + juce::String (k), 0.0f);
        run (*p, 3.0, [&] (int, float& l, float& r) { l = rnd.nextFloat() * 0.4f - 0.2f; r = rnd.nextFloat() * 0.4f - 0.2f; });
        check (p->analyzer.get (lph::full).corr > 0.98f, "0 %: mono, corr " + fmt (p->analyzer.get (lph::full).corr));
        for (int k = 1; k <= lph::numBands; ++k) setParam (*p, "w" + juce::String (k), 1.5f);
        Filter lp (juce::IIRCoefficients::makeLowPass (sr, 3000.0));
        run (*p, 3.0, [&] (int, float& l, float& r) { const float c = lp (rnd.nextFloat() - 0.5f); l = c + 0.3f * (rnd.nextFloat() - 0.5f) * 0.2f; r = c; });
        const float wide = p->analyzer.get (lph::full).width;
        auto q = fresh();
        run (*q, 3.0, [&] (int, float& l, float& r) { const float c = lp (rnd.nextFloat() - 0.5f); l = c + 0.3f * (rnd.nextFloat() - 0.5f) * 0.2f; r = c; });
        check (wide > q->analyzer.get (lph::full).width * 1.5f, "150 %: wider (" + fmt (wide) + " vs " + fmt (q->analyzer.get (lph::full).width) + ")");
    }

    std::cout << "SOLO on subs: only the subs are heard" << std::endl;
    {
        auto p = fresh();
        setParam (*p, "solo1", 1.0f);
        run (*p, 8.0, [&] (int, float& l, float& r) { l = r = rnd.nextFloat() * 0.4f - 0.2f; });
        check (p->analyzer.get (lph::highs).levelDb < -70.0f,
               "highs " + fmt (p->analyzer.get (lph::highs).levelDb) + " dB vs subs " + fmt (p->analyzer.get (lph::subs).levelDb) + " dB");
        check (p->isSoloing(), "solo light on");
        setParam (*p, "solo1", 0.0f);
        run (*p, 1.0, [&] (int, float& l, float& r) { l = r = rnd.nextFloat() * 0.4f - 0.2f; });
        check (p->analyzer.get (lph::highs).levelDb > p->analyzer.get (lph::subs).levelDb - 20.0f, "solo off: everything back");
    }

    std::cout << "FASE LINEAL: the five bands add up to a pure delay; MONO on subs still works" << std::endl;
    {
        float hz[lph::numSplits] = { 80.0f, 300.0f, 2000.0f, 6000.0f };
        auto bands = LinearFixer::designBands (sr, 8161, hz);
        double worst = 0.0;
        for (int n = 0; n < 8161; ++n)
        {
            double sum = 0.0;
            for (auto& b : bands) sum += b[(size_t) n];
            worst = juce::jmax (worst, std::abs (sum - (n == 4080 ? 1.0 : 0.0)));
        }
        check (worst < 1.0e-6, "bands sum to a delay (error " + juce::String (worst) + ")");

        auto p = fresh();
        setParam (*p, "linear", 1.0f);
        p->refreshLinear();
        check (p->isLinearOn() && p->getLatencySamples() == 4080, "latency reported: " + juce::String (p->getLatencySamples()) + " samples");
        // With every fix at rest it's just a delay.
        std::vector<float> in;
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        double err = 0.0;
        juce::Thread::sleep (300); // the filters load in the background
        for (int blk = 0; blk < 60; ++blk)
        {
            for (int i = 0; i < 512; ++i)
            {
                const float l = rnd.nextFloat() - 0.5f, r = rnd.nextFloat() - 0.5f;
                buf.setSample (0, i, l); buf.setSample (1, i, r);
                in.push_back (l); in.push_back (r);
            }
            p->processBlock (buf, midi);
            for (int i = 0; i < 512; ++i)
            {
                const int at = blk * 512 + i - 4080;
                if (at >= 0 && blk > 30)
                    err = juce::jmax (err, (double) std::abs (buf.getSample (0, i) - in[(size_t) at * 2]) + std::abs (buf.getSample (1, i) - in[(size_t) at * 2 + 1]));
            }
        }
        check (err < 1.0e-3, "at rest: output = input delayed (error " + juce::String (err) + ")");

        Filter lpA (juce::IIRCoefficients::makeLowPass (sr, 50.0)), lpB (juce::IIRCoefficients::makeLowPass (sr, 50.0));
        setParam (*p, "mono1", 1.0f);
        p->refreshLinear();
        run (*p, 5.0, [&] (int, float& l, float& r) { l = lpA (rnd.nextFloat() - 0.5f); r = lpB (rnd.nextFloat() - 0.5f); });
        check (p->analyzer.get (lph::subs).corr > 0.95f, "MONO on subs (linear): corr " + fmt (p->analyzer.get (lph::subs).corr));
    }

    std::cout << "Polarity button fixes a flipped side" << std::endl;
    {
        auto p = fresh();
        setParam (*p, "flipr", 1.0f);
        run (*p, 2.0, [&] (int, float& l, float& r) { l = rnd.nextFloat() * 0.4f - 0.2f; r = -l; });
        check (p->analyzer.get (lph::full).corr > 0.98f, "corr after flip " + fmt (p->analyzer.get (lph::full).corr));
    }

    std::cout << "Right side 1 ms late in the mids: the delay is found" << std::endl;
    {
        auto p = fresh();
        Filter bp (juce::IIRCoefficients::makeBandPass (sr, 1200.0, 0.8));
        std::vector<float> line (48, 0.0f);
        int w = 0;
        run (*p, 2.0, [&] (int, float& l, float& r)
        {
            const float x = bp (rnd.nextFloat() - 0.5f);
            l = x;
            r = line[(size_t) w];
            line[(size_t) w] = x;
            w = (w + 1) % 48;
        });
        const int lag = p->analyzer.estimateLag (lph::mids);
        check (std::abs (lag - 48) <= 1, "lag " + juce::String (lag) + " samples (expected 48)");
        float lagMs[lph::numBands] = {};
        lagMs[lph::mids] = (float) (lag * 1000.0 / sr);
        auto a = adviceOf (*p, lagMs);
        check (adviceHas (a, "tarde"), "advice mentions the late side");
    }

    std::cout << "Sound passes untouched" << std::endl;
    {
        auto p = fresh();
        juce::AudioBuffer<float> buf (2, 512), copy (2, 512);
        juce::MidiBuffer midi;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i) buf.setSample (c, i, rnd.nextFloat() * 2.0f - 1.0f);
        copy.makeCopyOf (buf);
        p->processBlock (buf, midi);
        bool same = true;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 512; ++i) same = same && buf.getSample (c, i) == copy.getSample (c, i);
        check (same, "bit for bit the same");
    }

    std::cout << "Help panel: mouse wheel at the very top and bottom (used to crash the host)" << std::endl;
    {
        auto p = fresh();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* help = lach::findHelpHotspot (ed.get());
        help->show();
        juce::Component* overlay = nullptr;
        for (auto* c : ed->getChildren()) if (dynamic_cast<lach::HelpOverlay*> (c)) overlay = c;
        bool ok = overlay != nullptr;
        if (ok)
        {
            juce::MouseWheelDetails w {};
            w.deltaY = 1.0f;
            auto src = juce::Desktop::getInstance().getMainMouseSource();
            juce::MouseEvent e (src, { 10.0f, 10.0f }, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, overlay, overlay, juce::Time::getCurrentTime(),
                                { 10.0f, 10.0f }, juce::Time::getCurrentTime(), 0, false);
            for (int i = 0; i < 5; ++i) overlay->mouseWheelMove (e, w);   // already at the top
            w.deltaY = -50.0f;
            for (int i = 0; i < 5; ++i) overlay->mouseWheelMove (e, w);   // all the way down and past it
        }
        help->hide();
        check (ok, "wheel past both ends doesn't loop");
    }

    std::cout << "Accents" << std::endl;
    {
        auto h = phaseHelp();
        juce::String all = h.plugin + h.summary;
        for (auto& s : h.sections) { all += s.title; for (auto& i : s.items) all += i.name + i.text; }
        float lag[lph::numBands] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
        lph::BandStats st[lph::numBands + 1];
        for (auto& s : st) { s.active = true; s.levelDb = -20; s.corr = -0.5f; s.balanceDb = 4.0f; s.monoLossDb = -6.0f; }
        for (auto& a : lph::makeAdvice (st, lag, lph::defaultSplits)) all += a.title + a.text;
        check (! all.contains (juce::String::fromUTF8 ("\xc3\x83")) && ! all.contains (juce::String::fromUTF8 ("\xc3\x82")), "no broken accents in help or advice");
    }

    // Pictures: a mix with a stereo bass whose lows fight, mono vocal-ish mids, wide guitars, airy highs.
    if (argc > 1)
    {
        auto p = fresh();
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* editor = dynamic_cast<PhaseEditor*> (ed.get());
        Filter lpA (juce::IIRCoefficients::makeLowPass (sr, 90.0)), lpB (juce::IIRCoefficients::makeLowPass (sr, 90.0));
        Filter bpV (juce::IIRCoefficients::makeBandPass (sr, 900.0, 1.2)), bpGL (juce::IIRCoefficients::makeBandPass (sr, 2000.0, 1.0)),
               bpGR (juce::IIRCoefficients::makeBandPass (sr, 2000.0, 1.0));
        Filter hpL (juce::IIRCoefficients::makeHighPass (sr, 6000.0)), hpR (juce::IIRCoefficients::makeHighPass (sr, 6000.0)),
               hpC (juce::IIRCoefficients::makeHighPass (sr, 6000.0));
        run (*p, 12.0, [&] (int i, float& l, float& r)
        {
            const double t = i / sr;
            const float kick = (float) (std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t) * 0.2);
            const float bassL = (float) std::sin (2.0 * juce::MathConstants<double>::pi * 82.0 * t) * 0.45f;
            const float bassR = (float) std::sin (2.0 * juce::MathConstants<double>::pi * 82.0 * t + 2.6 * std::pow (0.5 + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 0.35 * t), 3.0)) * 0.45f; // widened bass, now and then
            const float wideLow = lpA (rnd.nextFloat() - 0.5f) * 0.4f;
            const float voc = bpV (rnd.nextFloat() - 0.5f) * 0.5f;
            const float gL = bpGL (rnd.nextFloat() - 0.5f) * 0.35f, gR = bpGR (rnd.nextFloat() - 0.5f) * 0.35f;
            const float air = hpC (rnd.nextFloat() - 0.5f) * 0.15f;
            l = kick + bassL + wideLow + voc + gL + air + hpL (rnd.nextFloat() - 0.5f) * 0.12f;
            r = kick + bassR - wideLow * 0.3f + voc + gR + air + hpR (rnd.nextFloat() - 0.5f) * 0.12f;
            (void) lpB;
        }, [&] { editor->refreshNow(); });
        editor->refreshNow();
        for (int b = 0; b <= lph::numBands; ++b)
        {
            auto st = p->analyzer.get (b);
            std::cout << "  band " << b << " corr " << st.corr << " loss " << st.monoLossDb << " width " << st.width << std::endl;
        }
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        juce::PNGImageFormat png;
        out.deleteFile();
        juce::FileOutputStream os (out);
        check (os.openedOk() && png.writeImageToStream (img, os), "interface rendered to " + out.getFullPathName());
        ed.reset();
    }

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
