// LACH Wall: one look-ahead peak limiter stage (stereo). Used twice: the main limiter and the
// final true-peak guard. Plain C++, no JUCE.
//
// How it guarantees "nothing over the ceiling" (see ARQUITECTURA.md for the drawing):
//   1. True-peak detection (4x) per channel  -> required gain in dB:  req = min(0, ceiling - peak)
//   2. Stereo link                            -> req_c = lerp(req_c, min(reqL, reqR), link)
//   3. Running MINIMUM over the look-ahead window W (the deepest dip that is coming)
//   4. Release (adaptive, with bass hold)     -> can only make the gain LOWER, never higher
//   5. One or two moving averages (span S)    -> smooth attack curve. W = S + 2, so every value
//      inside the average already "saw" the peak: the average can never be above the requirement.
//   6. Audio delayed by S + detector latency, gain applied.
#pragma once

#include "DspBlocks.h"

namespace lwall
{
struct StageSettings
{
    float ceilingDb = -1.0f;      // target true-peak level
    int attackSamples = 240;      // total length of the attack smoothing (= effective look-ahead)
    bool twoBoxcars = true;       // two averages in a row: S-shaped attack (smoother, fewer artefacts)
    float releaseSlow = 0.15f;    // seconds: release when the limiting is steady
    float releaseFast = 0.03f;    // seconds: release right after a short peak (transient)
    float adaptivity = 1.0f;      // 0 = always slow release, 1 = fully program-dependent
    float link = 1.0f;            // 0 = each side on its own, 1 = both sides get the same gain
    float lowProtect = 0.0f;      // 0..1, how strongly bass slows down the gain changes
    float lowFreq = 100.0f;       // Hz, the bass the protection cares about
    float spread = 0.0f;          // 0..1, share of the sustained reduction kept between peaks
    float bassHold = 1.2f;        // lowest-bass cycles the gain is held after a dip (scaled by GRAVES)
    float releaseCurve = 0.0f;    // seconds: rounds the start of every recovery (0 = off)
    float tailShare = 0.0f;       // 0..1, part of each dip that comes back slowly (the "tail")
    float tailAttack = 0.005f;    // seconds: how fast the tail grabs a dip
    float tailRelease = 0.4f;     // seconds: how slowly the tail lets go
    int leanSamples = 0;          // long, gentle "lean-in" before each peak (0 = off)
    float leanShare = 0.0f;       // 0..1, how much of the dip the lean-in reaches on its own
};

class LimiterStage
{
public:
    /** detectorTaps: taps per phase of the true-peak detector (16 = light, 48 = very precise). */
    void prepare (double sampleRate, int maxAttackSamples, int detectorTaps = 16)
    {
        sr = sampleRate;
        det[0].setTaps (detectorTaps);
        det[1].setTaps (detectorTaps);
        maxAttack = std::max (2, maxAttackSamples);
        maxSpan = maxAttack - 1;
        for (int c = 0; c < 2; ++c)
        {
            det[c].reset();
            minW[c].prepare (maxAttack + 2);
            box1[c].prepare (maxAttack);
            box2[c].prepare (maxAttack);
            audio[c].prepare (latency());
            audio[c].setDelay (latency());
            gainDelay[c].prepare (maxSpan + 1);
            leanMin[c].prepare (maxAttack + 2);
            leanBox1[c].prepare (maxAttack);
            leanBox2[c].prepare (maxAttack);
            leanDelay[c].prepare (maxSpan + 1);
        }
        apply (settings);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            det[c].reset(); minW[c].reset(); box1[c].reset (0.0f); box2[c].reset (0.0f);
            audio[c].reset(); gainDelay[c].reset();
            leanMin[c].reset(); leanBox1[c].reset (0.0f); leanBox2[c].reset (0.0f); leanDelay[c].reset();
            rel[c] = 0.0f; sustained[c] = 0.0f; curve[c] = 0.0f; tail[c] = 0.0f; hold[c] = 0;
        }
        grNow = 0.0f;
    }

    /** Constant for the life of the stage: S_max + detector latency. */
    int latency() const noexcept { return maxSpan + det[0].latency(); }

    void apply (const StageSettings& s) noexcept
    {
        settings = s;
        tailAK = 1.0f - poleFor (std::max (0.0005f, s.tailAttack), sr);
        tailRK = 1.0f - poleFor (std::max (0.001f, s.tailRelease), sr);
        curveK = s.releaseCurve > 0.0f ? 1.0f - poleFor (s.releaseCurve, sr) : 1.0f;
        const int a = std::clamp (s.attackSamples, 2, maxAttack);
        int a1 = a, a2 = 1;
        if (s.twoBoxcars) { a1 = (a + 1) / 2; a2 = a - a1 + 1; }
        span = (a1 - 1) + (a2 - 1);
        for (int c = 0; c < 2; ++c)
        {
            box1[c].setLength (a1);
            box2[c].setLength (a2);
            minW[c].setWindow (span + 2);
            gainDelay[c].setDelay (maxSpan - span); // keeps the total delay constant
        }
        // Lean-in path: same idea with a longer window, so the gain starts going down a few ms
        // before a peak (like a hand on a fader) and the fast path only does the last bit.
        const int la = std::clamp (s.leanSamples, 2, maxAttack);
        const int l1 = (la + 1) / 2, l2 = la - l1 + 1;
        leanSpan = (l1 - 1) + (l2 - 1);
        for (int c = 0; c < 2; ++c)
        {
            leanBox1[c].setLength (l1);
            leanBox2[c].setLength (l2);
            leanMin[c].setWindow (leanSpan + 2);
            leanDelay[c].setDelay (maxSpan - leanSpan);
        }
    }

    /** Processes one stereo sample in place. `bassRatio` (0..1) = how much of the energy is bass,
        `correlation` (-1..1) of the material, used by the phase-aware link. */
    void process (float& l, float& r, float bassRatio, float correlation) noexcept
    {
        const float pk[2] = { det[0].process (l), det[1].process (r) };
        float req[2];
        for (int c = 0; c < 2; ++c) req[c] = std::min (0.0f, settings.ceilingDb - gainToDb (pk[c]));
        // Phase-aware link: material that is the same on both sides (high correlation) is always
        // linked, so the centre (voice, kick, bass) never moves; only wide, uncorrelated material
        // may be limited side by side when Link is turned down.
        const float linkEff = settings.link + (1.0f - settings.link) * std::max (0.0f, correlation);
        const float both = std::min (req[0], req[1]);

        // Low-end protection (GRAVES knob). If the gain moves inside one cycle of a bass note it
        // bends the waveform, so while there is bass the gain is held for part of a cycle of the
        // lowest bass (half of FREC. GRAVES) and released no faster than ~2 cycles. Square law:
        // 50 % (default) is a light touch, so kicks still get the short, quick dip that keeps them
        // punchy (measured against a reference limiter on LEO's mix, 2026-12-16); 100 % = full hold.
        const float prot = settings.lowProtect * settings.lowProtect;
        const float bassW = std::clamp (bassRatio * 2.5f, 0.0f, 1.0f) * prot;
        const float lowest = std::max (20.0f, settings.lowFreq * 0.5f);
        const float bassSecs = bassW * 2.0f / lowest;
        const int holdSamples = (int) (bassW * settings.bassHold * (float) sr / lowest);

        float gDb[2];
        for (int c = 0; c < 2; ++c)
        {
            const float rc = req[c] + (both - req[c]) * linkEff;
            const float m = minW[c].process (rc);
            // Deeper: follow at once and hold. While holding, the next peak of the same note
            // (about as deep, within 0.5 dB) re-arms the hold, so a steady bass never ripples.
            if (m <= rel[c]) { rel[c] = m; hold[c] = holdSamples; }
            else if (hold[c] > 0) { if (m <= rel[c] + 0.5f) hold[c] = holdSamples; else --hold[c]; }
            else
            {
                // Program-dependent release: if we are deeper than the "sustained" reduction, this
                // was a short peak -> come back fast; if the reduction is steady -> come back slowly.
                const float depth = sustained[c] - rel[c];                       // dB, > 0 = transient
                const float x = std::clamp (depth / 2.0f, 0.0f, 1.0f) * settings.adaptivity;
                float tau = settings.releaseSlow + (settings.releaseFast - settings.releaseSlow) * x;
                tau = std::max (tau, bassSecs);
                const float k = 1.0f - (float) std::exp (-1.0 / (std::max (0.0005f, tau) * sr));
                // Spread: between peaks keep a share of the recent reduction (it fades with the
                // sustain time), so the next peak needs a shallower, quicker dip. Only ever lowers
                // the gain, so the ceiling guarantee is untouched.
                const float target = std::min ({ m, settings.spread * sustained[c], tail[c] });
                rel[c] += k * (target - rel[c]);
            }
            sustained[c] += susK * (rel[c] - sustained[c]);
            // Two-speed recovery (the musical part): most of each dip comes back quickly, but a
            // share of it (the tail) is grabbed quickly and let go slowly. Between hits the gain
            // then floats a little under 0 dB and glides, instead of bouncing all the way up and
            // being yanked down again at every kick and snare (the "saw").
            {
                const float tt = settings.tailShare * rel[c];
                tail[c] += (tt < tail[c] ? tailAK : tailRK) * (tt - tail[c]);
            }
            // Rounded recovery: the gain goes down with `rel` at once, but starts coming back up
            // gently (zero slope at the bottom of each dip, like a ball rolling out of a bowl)
            // instead of jumping back from a sharp corner. Only ever lower than `rel`, so the
            // ceiling guarantee is untouched.
            if (rel[c] <= curve[c]) curve[c] = rel[c];
            else curve[c] += curveK * (rel[c] - curve[c]);
            gDb[c] = gainDelay[c].process (box2[c].process (box1[c].process (curve[c])));
            // Lean-in: only ever adds reduction (min), so the ceiling guarantee stays with the fast path.
            const float lean = leanDelay[c].process (leanBox2[c].process (leanBox1[c].process (leanMin[c].process (rc))));
            if (settings.leanSamples > 0) gDb[c] = std::min (gDb[c], settings.leanShare * lean);
        }
        l = audio[0].process (l) * dbToGain (gDb[0]);
        r = audio[1].process (r) * dbToGain (gDb[1]);
        grNow = std::min (gDb[0], gDb[1]);
    }

    /** Sets how fast the "sustained reduction" follows (seconds). */
    void setSustainTime (float seconds) noexcept { susK = 1.0f - poleFor (seconds, sr); }

    float gainReductionDb() const noexcept { return grNow; }

private:
    double sr = 48000.0;
    StageSettings settings;
    int maxAttack = 2, maxSpan = 1, span = 1, leanSpan = 1;
    TruePeakDetector det[2];
    SlidingMin minW[2];
    Boxcar box1[2], box2[2];
    DelayLine audio[2], gainDelay[2];
    SlidingMin leanMin[2];
    Boxcar leanBox1[2], leanBox2[2];
    DelayLine leanDelay[2];
    float rel[2] {}, sustained[2] {}, curve[2] {}, tail[2] {};
    float curveK = 1.0f, tailAK = 1.0f, tailRK = 0.0f;
    int hold[2] {};
    float susK = 0.0001f;
    float grNow = 0.0f;
};
} // namespace lwall
