// Offline test bench for LACH Background with real vocals.
//
//   VoxSyncAlignFiles guide.wav dub.wav out.wav [voz|suave] [strength] [flexibility]
//
// Aligns the dub to the guide with the plugin's own engine, writes the result (mono, same
// sample rate), and prints objective measurements before vs after:
//   - syllable starts: for every syllable start (onset) of the guide, the distance to the
//     nearest onset of the take (ms) - mean, median, share within 10 / 20 ms
//   - envelope similarity: correlation of the 10 ms loudness curves while the guide sings
//   - silence: level of the take where the guide is silent (lower = cleaner)
//   - clicks: sudden jumps in the waveform compared with its local level
// Both takes are folded to mono. Files must have the same sample rate.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include "../Source/AlignEngine.h"

namespace
{
    bool load (const juce::File& f, std::vector<float>& out, double& sr)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return false;
        sr = r->sampleRate;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        out.assign ((size_t) b.getNumSamples(), 0.0f);
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                out[(size_t) i] += b.getSample (c, i) / (float) b.getNumChannels();
        return true;
    }

    /** Band loudness every 5 ms (8 log bands 150 Hz - 8 kHz), in dB. */
    std::vector<std::array<float, 8>> bands (const std::vector<float>& x, double sr, int hop)
    {
        const int order = 10, n = 1 << order;
        juce::dsp::FFT fft (order);
        std::vector<float> win ((size_t) n), buf ((size_t) n * 2);
        for (int i = 0; i < n; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
        const int frames = (int) x.size() / hop;
        std::vector<std::array<float, 8>> out ((size_t) frames);
        int edge[9];
        for (int b = 0; b <= 8; ++b) edge[b] = juce::jlimit (1, n / 2 - 1, (int) (150.0 * std::pow (8000.0 / 150.0, b / 8.0) * n / sr));
        for (int t = 0; t < frames; ++t)
        {
            std::fill (buf.begin(), buf.end(), 0.0f);
            for (int i = 0; i < n; ++i)
            {
                const int k = t * hop - n / 2 + i;
                if (k >= 0 && k < (int) x.size()) buf[(size_t) i] = x[(size_t) k] * win[(size_t) i];
            }
            fft.performFrequencyOnlyForwardTransform (buf.data(), true);
            for (int b = 0; b < 8; ++b)
            {
                double e = 0.0;
                for (int k = edge[b]; k < juce::jmax (edge[b] + 1, edge[b + 1]); ++k) e += (double) buf[(size_t) k] * buf[(size_t) k];
                out[(size_t) t][(size_t) b] = 10.0f * (float) std::log10 (e + 1.0e-10);
            }
        }
        return out;
    }

    std::vector<float> level (const std::vector<std::array<float, 8>>& bd)
    {
        std::vector<float> l (bd.size());
        for (size_t t = 0; t < bd.size(); ++t)
        {
            double s = 0.0;
            for (float v : bd[t]) s += std::pow (10.0, v / 10.0);
            l[t] = 10.0f * (float) std::log10 (s + 1.0e-10);
        }
        return l;
    }

    float percentile (std::vector<float> v, double p)
    {
        if (v.empty()) return 0.0f;
        auto it = v.begin() + (std::ptrdiff_t) ((double) (v.size() - 1) * p);
        std::nth_element (v.begin(), it, v.end());
        return *it;
    }

    /** Syllable starts (frame numbers): peaks of spectral rise while the take is audible. */
    std::vector<int> onsets (const std::vector<float>& x, double sr, int hop)
    {
        const auto bd = bands (x, sr, hop);
        const auto lv = level (bd);
        const float top = percentile (lv, 0.95);
        std::vector<float> flux (bd.size(), 0.0f);
        for (size_t t = 3; t < bd.size(); ++t)
        {
            if (lv[t] < top - 30.0f) continue;
            float f = 0.0f;
            for (size_t b = 0; b < 8; ++b) f += juce::jmax (0.0f, bd[t][b] - juce::jmax (bd[t - 3][b], top - 50.0f));
            flux[t] = f;
        }
        std::vector<int> on;
        const int spacing = (int) std::lround (0.08 * sr / hop);
        for (int t = 1; t + 1 < (int) flux.size(); ++t)
        {
            if (flux[(size_t) t] < 24.0f) continue;   // about 3 dB rise in every band
            bool peak = true;
            for (int d = -spacing / 2; d <= spacing / 2 && peak; ++d)
                if (d != 0 && t + d >= 0 && t + d < (int) flux.size() && flux[(size_t) (t + d)] > flux[(size_t) t]) peak = false;
            if (peak && (on.empty() || t - on.back() >= spacing)) on.push_back (t);
        }
        return on;
    }

    struct Report { double meanMs, medianMs, within10, within20, envCorr, silenceDb, clicks; int count; };

    Report measure (const std::vector<float>& guide, const std::vector<float>& take, double sr)
    {
        const int hop = juce::jmax (1, (int) std::lround (sr * 0.005));
        Report r {};
        const auto og = onsets (guide, sr, hop), ot = onsets (take, sr, hop);
        std::vector<double> err;
        const int reach = (int) std::lround (0.15 * sr / hop);
        size_t j = 0;
        for (int g : og)
        {
            while (j + 1 < ot.size() && ot[j + 1] <= g) ++j;
            int best = reach + 1;
            for (size_t k = (j > 2 ? j - 2 : 0); k < juce::jmin (ot.size(), j + 3); ++k)
                if (std::abs (ot[k] - g) < std::abs (best)) best = ot[k] - g;
            if (std::abs (best) <= reach) err.push_back (std::abs (best) * hop * 1000.0 / sr);
        }
        r.count = (int) err.size();
        if (! err.empty())
        {
            double s = 0.0; int w10 = 0, w20 = 0;
            for (auto e : err) { s += e; w10 += e <= 10.0; w20 += e <= 20.0; }
            r.meanMs = s / (double) err.size();
            std::vector<double> e2 = err;
            std::nth_element (e2.begin(), e2.begin() + (std::ptrdiff_t) (e2.size() / 2), e2.end());
            r.medianMs = e2[e2.size() / 2];
            r.within10 = 100.0 * w10 / (double) err.size();
            r.within20 = 100.0 * w20 / (double) err.size();
        }
        // Envelopes (10 ms) while the guide sings; silence level where it does not.
        const int h2 = hop * 2;
        const int n = (int) juce::jmin (guide.size(), take.size()) / h2;
        std::vector<float> eg ((size_t) n), et ((size_t) n);
        for (int t = 0; t < n; ++t)
        {
            double a = 0.0, b = 0.0;
            for (int i = 0; i < h2; ++i) { const float g = guide[(size_t) (t * h2 + i)], d = take[(size_t) (t * h2 + i)]; a += g * g; b += d * d; }
            eg[(size_t) t] = 10.0f * (float) std::log10 (a / h2 + 1.0e-12);
            et[(size_t) t] = 10.0f * (float) std::log10 (b / h2 + 1.0e-12);
        }
        const float gTop = percentile (eg, 0.95), tTop = percentile (et, 0.95);
        double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0; int cnt = 0;
        double silence = 0.0; int sc = 0;
        for (int t = 0; t < n; ++t)
        {
            const double x = juce::jmax (eg[(size_t) t], gTop - 40.0f), y = juce::jmax (et[(size_t) t], tTop - 40.0f);
            if (eg[(size_t) t] > gTop - 30.0f) { sx += x; sy += y; sxx += x * x; syy += y * y; sxy += x * y; ++cnt; }
            else if (eg[(size_t) t] < gTop - 45.0f) { silence += std::pow (10.0, (et[(size_t) t] - tTop) / 10.0); ++sc; }
        }
        if (cnt > 1)
        {
            const double cov = sxy / cnt - (sx / cnt) * (sy / cnt);
            const double vx = sxx / cnt - (sx / cnt) * (sx / cnt), vy = syy / cnt - (sy / cnt) * (sy / cnt);
            r.envCorr = cov / std::sqrt (juce::jmax (1.0e-12, vx * vy));
        }
        r.silenceDb = sc > 0 ? 10.0 * std::log10 (silence / sc + 1.0e-12) : -120.0;
        // Clicks: second difference far above the local level (per 10 ms block).
        int clicks = 0;
        for (int t = 0; t < n; ++t)
        {
            const double rms = std::sqrt (std::pow (10.0, et[(size_t) t] / 10.0)) + 1.0e-4;
            float mx = 0.0f;
            for (int i = 2; i < h2; ++i)
            {
                const size_t k = (size_t) (t * h2 + i);
                mx = juce::jmax (mx, std::abs (take[k] - 2.0f * take[k - 1] + take[k - 2]));
            }
            if (mx / rms > 6.0 && et[(size_t) t] > tTop - 50.0f) ++clicks;
        }
        r.clicks = clicks;
        return r;
    }

    void print (const char* name, const Report& r)
    {
        std::printf ("  %-8s syllable starts: %5.1f ms avg, %5.1f ms median, %3.0f%% within 10 ms, %3.0f%% within 20 ms (%d matched) | envelope corr %.3f | silence %6.1f dB | clicks %d\n",
                     name, r.meanMs, r.medianMs, r.within10, r.within20, r.count, r.envCorr, r.silenceDb, (int) r.clicks);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3)
    {
        std::printf ("usage: VoxSyncAlignFiles guide.wav dub.wav [out.wav] [voz|suave] [strength 0-1] [flexibility 0-1]\n");
        return 2;
    }
    std::vector<float> guide, dub;
    double srg = 0.0, srd = 0.0;
    if (! load (juce::File (argv[1]), guide, srg) || ! load (juce::File (argv[2]), dub, srd)) { std::printf ("cannot read input\n"); return 1; }
    if (std::abs (srg - srd) > 0.5) { std::printf ("sample rates differ (%g vs %g)\n", srg, srd); return 1; }

    AlignEngine::Settings s;
    s.smoothStretch = argc > 4 && juce::String (argv[4]).equalsIgnoreCase ("suave");
    if (argc > 5) s.strength = (float) std::atof (argv[5]);
    if (argc > 6) s.flexibility = (float) std::atof (argv[6]);
    if (argc > 7) s.maxMoveSeconds = std::atof (argv[7]);
    if (argc > 8) s.maxShiftSeconds = std::atof (argv[8]);

    if (const char* dump = std::getenv ("MAPDUMP"))   // MAPDUMP=from,to (seconds): how far the double moves there
    {
        double a = 0, b = 0;
        std::sscanf (dump, "%lf,%lf", &a, &b);
        const auto path = AlignEngine::findPath (guide.data(), (int) guide.size(), dub.data(), (int) dub.size(), srg, s.maxShiftSeconds);
        const auto map = AlignEngine::buildTimeMap (path, s);
        for (double t = a; t < b; t += 0.02)
        {
            const int k = (int) (t * srg / path.hop);
            if (k < 0 || k >= (int) map.size()) continue;
            const int dk = juce::jlimit (0, (int) path.dubLoudness.size() - 1, (int) (map[(size_t) k] / path.hop));
            std::printf ("%8.2f s  raw %+6.0f ms  final %+6.0f ms  guideLoud %.2f dubLoud %.2f dubAir %d\n", t,
                         (path.dubStepForGuideStep[(size_t) k] - k) * path.hop * 1000.0 / srg,
                         (map[(size_t) k] / srg - t) * 1000.0, path.guideLoudness[(size_t) k], path.dubLoudness[(size_t) dk],
                         (int) path.dubAudible[(size_t) dk]);
        }
        return 0;
    }
    {
        // How the double is warped: speed changes at word starts (bad: squashes the attack) and
        // how much of the singing is stretched.
        const auto path = AlignEngine::findPath (guide.data(), (int) guide.size(), dub.data(), (int) dub.size(), srg, s.maxShiftSeconds);
        const auto map = AlignEngine::buildTimeMap (path, s);
        const int n = (int) map.size(), hop = path.hop;
        const auto& dl = path.dubLoudness;
        auto loudAt = [&] (double samples) { return dl[(size_t) juce::jlimit (0, (int) dl.size() - 1, (int) (samples / hop))]; };
        int onsetCount = 0, squashed = 0, singing = 0, stretched = 0;
        double maxMove = 0.0;
        int below = 0;
        for (int i = 1; i + 8 < n; ++i)
        {
            const float l = loudAt (map[(size_t) i]);
            const double slope = (map[(size_t) i] - map[(size_t) i - 1]) / hop;
            maxMove = juce::jmax (maxMove, std::abs (map[(size_t) i] / srg - (double) i * hop / srg));
            if (l > 0.15f)
            {
                ++singing;
                if (std::abs (slope - 1.0) > 0.25) ++stretched;
                if (below >= 10)
                {
                    ++onsetCount;
                    double worst = 0.0;
                    for (int k = i + 1; k <= i + 8; ++k)
                        worst = juce::jmax (worst, std::abs ((map[(size_t) k] - map[(size_t) k - 1]) / hop - 1.0));
                    if (worst > 0.5) ++squashed;
                }
                below = 0;
            }
            else ++below;
        }
        std::printf ("  warp: %d word starts after a pause, %d with a speed jump in the first 40 ms | %.1f%% of singing stretched >25%% | largest move %.0f ms\n",
                     onsetCount, squashed, singing > 0 ? 100.0 * stretched / singing : 0.0, maxMove * 1000.0);
    }
    if (const char* mf = std::getenv ("MAPFILE"))   // render a time map made elsewhere (one dub position in samples per 5 ms step)
    {
        std::vector<double> map;
        if (FILE* fp = std::fopen (mf, "r")) { double v; while (std::fscanf (fp, "%lf", &v) == 1) map.push_back (v); std::fclose (fp); }
        const auto out = AlignEngine::render (dub.data(), (int) dub.size(), map, AlignEngine::hopFor (srg), (int) guide.size(), srg, nullptr, s.smoothStretch);
        print ("before", measure (guide, dub, srg));
        print ("after", measure (guide, out, srg));
        if (argc > 3)
        {
            juce::File f (argv[3]); f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), srg, 1, 24, {}, 0));
            if (w != nullptr) { os.release(); const float* ch[] = { out.data() }; w->writeFromFloatArrays (ch, 1, (int) out.size()); }
        }
        return 0;
    }
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto out = AlignEngine::align (guide.data(), (int) guide.size(), dub.data(), (int) dub.size(), srg, s);
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;

    std::printf ("%s vs %s (%.1f s, %s, %.0f ms to align)\n", juce::File (argv[2]).getFileName().toRawUTF8(),
                 juce::File (argv[1]).getFileName().toRawUTF8(), (double) guide.size() / srg, s.smoothStretch ? "SUAVE" : "VOZ", ms);
    print ("before", measure (guide, dub, srg));
    print ("after", measure (guide, out, srg));

    if (argc > 3)
    {
        juce::File f (argv[3]);
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), srg, 1, 24, {}, 0));
        if (w != nullptr)
        {
            os.release();
            const float* ch[] = { out.data() };
            w->writeFromFloatArrays (ch, 1, (int) out.size());
        }
    }
    return 0;
}
