#include "WallEngine.h"

namespace lwall
{
const ModeShape& shapeOf (Mode m) noexcept
{
    // Fitted on LEO's mix against Pro-L 2 (2026-12-18): every dip is caught fast and most of it
    // comes back within a few ms; only a share of it (tailShare) comes back slowly, at the speed of
    // the RELEASE knob. Neither a slow full recovery (= "sidechain" pumping) nor a fast full one
    // (= "saw"). The modes differ in attack, tail share and tail speed.
    //                                  attack  S-curve fast   relx  adapt knee   minAtt minFast spread  bassHold tail
    static const ModeShape shapes[] = { { 1.00f, true,  0.25f, 1.0f, 1.00f, 0.55f, 0.3f,  1.5f, 0.00f, 0.4f,    0.30f },   // Limpio
                                        { 0.50f, true,  0.25f, 0.8f, 1.00f, 0.70f, 0.3f,  1.5f, 0.00f, 0.4f,    0.22f },   // Golpe
                                        { 0.70f, true,  0.25f, 0.9f, 1.00f, 0.80f, 0.3f,  1.5f, 0.00f, 0.4f,    0.30f },   // Fuerte
                                        { 1.00f, true,  0.25f, 1.2f, 1.00f, 0.40f, 0.3f,  1.5f, 0.00f, 0.4f,    0.35f } }; // Suave
    return shapes[juce::jlimit (0, 3, (int) m)];
}

namespace
{
constexpr float mainMaxLookMs = 10.0f, lowLatMaxLookMs = 1.0f, guardLookMs = 0.5f;

void lowpass (Biquad& b, double fc, double sr)
{
    // RBJ low-pass, Q = 0.7071 (two in a row = 4th order).
    const double w = 2.0 * pi * fc / sr, cw = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678);
    const double a0 = 1.0 + al;
    b.b0 = (1.0 - cw) * 0.5 / a0; b.b1 = (1.0 - cw) / a0; b.b2 = b.b0;
    b.a1 = -2.0 * cw / a0; b.a2 = (1.0 - al) / a0;
}
} // namespace

WallEngine::WallEngine()
{
    for (size_t i = 1; i < os.size(); ++i)
        os[i] = std::make_unique<juce::dsp::Oversampling<float>> (2, i, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
                                                                   true, true); // max quality, integer latency
}

void WallEngine::prepare (double sampleRate, int block)
{
    sr = sampleRate;
    maxBlock = juce::jmax (16, block);
    work.setSize (2, maxBlock);
    for (size_t i = 1; i < os.size(); ++i) { os[i]->initProcessing ((size_t) maxBlock); os[i]->reset(); }

    mainNormal.prepare (sr, (int) std::ceil (mainMaxLookMs * 0.001 * sr) + 1, 32);
    mainLow.prepare (sr, (int) std::ceil (lowLatMaxLookMs * 0.001 * sr) + 1, 32);
    lowLatNow = pending.lowLatency;
    main = lowLatNow ? &mainLow : &mainNormal;
    guardStage.prepare (sr, (int) std::ceil (guardLookMs * 0.001 * sr) + 1, 64); // the guard sees the finest detail
    inLoud.prepare (sr);
    outLoud.prepare (sr);


    const int maxLatency = os[3]->getLatencyInSamples() > 0 ? (int) os[3]->getLatencyInSamples() : 0;
    for (auto& d : deltaDelay)
        d.prepare (maxLatency + mainNormal.latency() + guardStage.latency() + 64
                   + (int) std::ceil (mainMaxLookMs * 0.001 * sr));

    auto k = [this] (double secs) { return 1.0f - poleFor (secs, sr); };
    kBodyDet = k (0.050); kBodyRef = k (3.0); kBodyGain = k (0.080); kAna = k (0.100); kCorr = k (0.300); kMatch = k (1.5);
    histEvery = juce::jmax (1, (int) (sr / 60.0));

    drive.reset (sr, 0.05); ceilingDb.reset (sr, 0.05); clipAmt.reset (sr, 0.05); matchGain.reset (sr, 0.1); deltaMix.reset (sr, 0.02);
    osIndexNow = -1;
    configure (true);
    reset();
}

void WallEngine::reset()
{
    mainNormal.reset(); mainLow.reset(); guardStage.reset();
    for (size_t i = 1; i < os.size(); ++i) os[i]->reset();
    for (auto& d : deltaDelay) d.reset();
    for (int c = 0; c < 2; ++c) { inTpDet[c].reset(); outTpDet[c].reset(); }
    bassLp1.reset(); bassLp2.reset();
    bodyMs = 0.0f; bodyRef = -30.0f; bodyGain = 0.0f;
    inLoud.reset(); outLoud.reset();
}

void WallEngine::resetMeters() noexcept
{
    meters.grMaxDb = 0.0f; meters.inTpMax = 0.0f; meters.outTpMax = 0.0f;
    meters.clipped = false; meters.safetyHits = 0;
    grMaxLocal = 0.0f;
    inLoud.reset(); outLoud.reset();
}

void WallEngine::configure (bool force)
{
    const auto& p = pending;
    juce::ignoreUnused (force);
    if (p.lowLatency != lowLatNow)
    {
        lowLatNow = p.lowLatency;
        main = lowLatNow ? &mainLow : &mainNormal;
        main->reset();
    }
    if (p.oversampling != osIndexNow)
    {
        osIndexNow = juce::jlimit (0, 3, p.oversampling);
        if (osIndexNow > 0) os[(size_t) osIndexNow]->reset();
    }
    cur = p;
    const auto& sh = shapeOf (cur.mode);

    StageSettings s;
    s.ceilingDb = cur.ceilingDb;
    const float lookMs = juce::jlimit (0.2f, lowLatNow ? lowLatMaxLookMs : mainMaxLookMs, cur.lookaheadMs);
    const float maxAttMs = lowLatNow ? lowLatMaxLookMs : mainMaxLookMs;
    // Attack in two parts, like the reference: LOOKAHEAD sets how early the gain starts leaning
    // in (a gentle ramp that reaches ~60 % of the dip), and a very short final catch (0.3 ms at
    // the default 5 ms) does the rest exactly on the peak.
    const float attMs = juce::jmin (maxAttMs, juce::jmax (lookMs * 0.06f * sh.attackFraction, sh.minAttackMs));
    s.leanSamples = juce::jmax (2, (int) std::lround (lookMs * 0.001 * sr));
    s.leanShare = 0.6f;
    s.attackSamples = juce::jmax (2, (int) std::lround (attMs * 0.001 * sr));
    s.twoBoxcars = sh.twoBoxcars;
    // Quick part of the recovery: fixed and short (a few ms), so no dip lingers.
    s.releaseSlow = 0.006f;
    s.releaseFast = sh.minFastMs * 0.001f;
    s.adaptivity = sh.adaptivity;
    s.spread = sh.spread;
    s.bassHold = sh.bassHold;
    // Slow part: a share of each dip glides back at the RELEASE knob's speed (150 ms -> ~0.35 s).
    s.tailShare = sh.tailShare;
    s.tailAttack = 0.005f;
    s.tailRelease = juce::jlimit (0.06f, 2.5f, cur.releaseMs * 0.001f * 2.3f * sh.releaseScale);
    s.releaseCurve = 0.0004f; // rounds the corner at the bottom of each dip
    s.link = cur.link;
    s.lowProtect = cur.lowProtect;
    s.lowFreq = cur.lowFreq;
    main->apply (s);
    main->setSustainTime (0.038f);

    StageSettings g;
    // A hair under the ceiling: covers what even the 64-tap detector can't see on very bright,
    // noisy material. Without oversampling nothing removes the content right at Nyquist (where no
    // detector is exact), and CLIP adds aliasing there, so the guard keeps more room in 1x.
    g.ceilingDb = cur.ceilingDb - (osIndexNow > 0 ? 0.15f : (cur.clip > 0.001f ? 0.6f : 0.4f));
    g.attackSamples = juce::jmax (2, (int) std::lround (guardLookMs * 0.001 * sr));
    g.twoBoxcars = true;
    // The guard only shaves what slips past the main stage: tiny, quick dips that come straight back
    // (a slow guard release left long dents after every peak = the rough "saw" feel).
    g.releaseSlow = 0.005f; g.releaseFast = 0.005f; g.adaptivity = 1.0f; g.link = 1.0f;
    guardStage.apply (g);
    guardStage.setSustainTime (0.3f);

    lowpass (bassLp1, cur.lowFreq, sr);
    lowpass (bassLp2, cur.lowFreq, sr);
    clipKnee = sh.clipKnee;

    const int osLat = osIndexNow > 0 ? (int) std::lround (os[(size_t) osIndexNow]->getLatencyInSamples()) : 0;
    const int total = osLat + main->latency() + guardStage.latency();
    latency = total;
    for (auto& d : deltaDelay) d.setDelay (total);

    drive.setTargetValue (dbToGain (cur.driveDb));
    ceilingDb.setTargetValue (cur.ceilingDb);
    clipAmt.setTargetValue (cur.clip);
    deltaMix.setTargetValue (cur.delta ? 1.0f : 0.0f);
}

float WallEngine::clipSample (float x) const noexcept
{
    // Soft clipper: straight line up to knee*T, then a tanh bend that reaches T smoothly
    // (same slope at the joint, so no hard corner = far less harmonics than a hard clip).
    const float a = std::abs (x), kt = clipKnee * clipThresh;
    if (a <= kt) return x;
    const float room = clipThresh - kt;
    const float y = kt + room * std::tanh ((a - kt) / room);
    return x < 0.0f ? -y : y;
}

void WallEngine::process (float* L, float* R, int numSamples)
{
    configure (false);
    for (int start = 0; start < numSamples; start += maxBlock)
    {
        const int n = juce::jmin (maxBlock, numSamples - start);
        float* l = L + start;
        float* r = R + start;
        float* wl = work.getWritePointer (0);
        float* wr = work.getWritePointer (1);

        // ---- 1. input meters, drive, GRAVES pre-stage, CUERPO (base rate) ----
        float inTpBlock = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float xl = l[i], xr = r[i];
            inLoud.process (xl, xr);
            inTpBlock = juce::jmax (inTpBlock, inTpDet[0].process (xl), inTpDet[1].process (xr));

            const float g = drive.getNextValue();
            float dl = xl * g, dr = xr * g;
            // Kept (delayed) for DELTA: the driven signal before the wall touched it.
            wl[i] = dl; wr[i] = dr;

            // (GRAVES no longer splits the signal: it only drives the limiter's low-end protection,
            // so the sub keeps its tone and phase exactly.)

            // CUERPO: lift the quiet parts (up to +6 dB) toward the song's own level, never noise.
            const float ms = 0.5f * (dl * dl + dr * dr);
            bodyMs += kBodyDet * (ms - bodyMs);
            const float lev = 10.0f * std::log10 (bodyMs + 1.0e-12f);
            if (lev > -60.0f) bodyRef += kBodyRef * (lev - bodyRef);
            const float gate = juce::jlimit (0.0f, 1.0f, (lev + 65.0f) / 10.0f);
            const float want = juce::jlimit (0.0f, 6.0f, (bodyRef - 6.0f - lev) * 0.5f) * cur.body * gate;
            bodyGain += kBodyGain * (want - bodyGain);
            if (bodyGain > 1.0e-4f)
            {
                const float bg = dbToGain (bodyGain);
                dl *= bg; dr *= bg;
            }
            // Swap: work holds the processed signal, l/r keep the driven copy for DELTA.
            l[i] = wl[i]; r[i] = wr[i];
            wl[i] = dl; wr[i] = dr;
        }
        meters.inTp = inTpBlock;
        if (inTpBlock > meters.inTpMax.load()) meters.inTpMax = inTpBlock;
        meters.bodyDb = bodyGain;

        // ---- 2. soft CLIP, oversampled ----
        clipAmt.skip (n);
        const float c = clipAmt.getCurrentValue();
        if (c > 0.001f)
        {
            clipThresh = dbToGain (ceilingDb.getCurrentValue() + 12.0f * (1.0f - c));
            juce::dsp::AudioBlock<float> block (work.getArrayOfWritePointers(), 2, (size_t) n);
            if (osIndexNow > 0)
            {
                auto up = os[(size_t) osIndexNow]->processSamplesUp (block);
                for (size_t ch = 0; ch < 2; ++ch)
                {
                    float* d = up.getChannelPointer (ch);
                    for (size_t i = 0; i < up.getNumSamples(); ++i) d[i] = clipSample (d[i]);
                }
                os[(size_t) osIndexNow]->processSamplesDown (block);
            }
            else
            {
                for (int i = 0; i < n; ++i) { wl[i] = clipSample (wl[i]); wr[i] = clipSample (wr[i]); }
            }
        }
        else if (osIndexNow > 0)
        {
            // Clip off: same filters anyway, so the latency (and the sound) never jumps.
            juce::dsp::AudioBlock<float> block (work.getArrayOfWritePointers(), 2, (size_t) n);
            os[(size_t) osIndexNow]->processSamplesUp (block);
            os[(size_t) osIndexNow]->processSamplesDown (block);
        }

        // ---- 3. limiter, guard, safety, meters, gain match, delta ----
        float outTpBlock = 0.0f, pk[2] { 0.0f, 0.0f };
        for (int i = 0; i < n; ++i)
        {
            float xl = wl[i], xr = wr[i];
            // How much of the energy is bass, and how alike the two sides are.
            const float mono = 0.5f * (xl + xr);
            const float b = bassLp2.process (bassLp1.process (mono));
            eBass += kAna * (b * b - eBass);
            eAll += kAna * (mono * mono + 0.25f * (xl - xr) * (xl - xr) - eAll);
            sLR += kCorr * (xl * xr - sLR);
            sLL += kCorr * (xl * xl - sLL);
            sRR += kCorr * (xr * xr - sRR);
            const float bassRatio = juce::jlimit (0.0f, 1.0f, eBass / (eAll + 1.0e-12f));
            const float corr = sLR / std::sqrt (sLL * sRR + 1.0e-20f);

            const float ceil = ceilingDb.getNextValue();
            main->process (xl, xr, bassRatio, corr);
            guardStage.process (xl, xr, bassRatio, corr);

            // Last safety: a sample can never leave above the ceiling. With the guard in front it
            // should never act; the tests count it.
            const float lim = dbToGain (ceil);
            if (std::abs (xl) > lim || std::abs (xr) > lim)
            {
                xl = juce::jlimit (-lim, lim, xl); xr = juce::jlimit (-lim, lim, xr);
                meters.safetyHits.fetch_add (1, std::memory_order_relaxed);
            }

            outLoud.process (xl, xr);
            outTpBlock = juce::jmax (outTpBlock, outTpDet[0].process (xl), outTpDet[1].process (xr));
            const float gr = main->gainReductionDb() + guardStage.gainReductionDb();
            grMaxLocal = juce::jmin (grMaxLocal, gr);

            // DELTA: driven input (delayed to line up) minus the result = exactly what the wall removed.
            const float dl = deltaDelay[0].process (l[i]), dr = deltaDelay[1].process (r[i]);
            const float dm = deltaMix.getNextValue();
            float ol = xl + dm * ((dl - xl) - xl);
            float orr = xr + dm * ((dr - xr) - xr);
            const float mg = matchGain.getNextValue();
            ol *= mg; orr *= mg;
            l[i] = ol; r[i] = orr;
            pk[0] = juce::jmax (pk[0], std::abs (ol));
            pk[1] = juce::jmax (pk[1], std::abs (orr));

            // History for the display.
            histIn = juce::jmax (histIn, std::abs (dl), std::abs (dr));
            histOut = juce::jmax (histOut, std::abs (xl), std::abs (xr));
            histGr = juce::jmin (histGr, gr);
            if (++histCounter >= histEvery)
            {
                const int w = meters.histWrite.load (std::memory_order_relaxed);
                meters.histIn[(size_t) w] = histIn;
                meters.histOut[(size_t) w] = histOut;
                meters.histGr[(size_t) w] = histGr;
                meters.histWrite.store ((w + 1) % Meters::historySize, std::memory_order_release);
                histCounter = 0; histIn = histOut = 0.0f; histGr = 0.0f;
            }
        }

        // GAIN MATCH: compare the short-term loudness in and out, slowly.
        if (inLoud.shortTerm > -60.0f && outLoud.shortTerm > -60.0f)
            matchDb += (1.0f - std::pow (1.0f - kMatch, (float) n)) * (juce::jlimit (-30.0f, 6.0f, inLoud.shortTerm - outLoud.shortTerm) - matchDb);
        matchGain.setTargetValue (cur.gainMatch ? dbToGain (matchDb) : 1.0f);

        meters.grDb = main->gainReductionDb() + guardStage.gainReductionDb();
        meters.grMaxDb = grMaxLocal;
        meters.outTp = outTpBlock;
        if (outTpBlock > meters.outTpMax.load()) meters.outTpMax = outTpBlock;
        for (int ch = 0; ch < 2; ++ch)
        {
            meters.outPeak[ch] = juce::jmax (pk[ch], meters.outPeak[ch].load() * 0.9f);
            if (pk[ch] > 1.0f) meters.clipped = true;
        }
        meters.momentary = outLoud.momentary;
        meters.shortTerm = outLoud.shortTerm;
        meters.integrated = outLoud.integrated;
        meters.inShortTerm = inLoud.shortTerm;
        meters.matchDb = matchDb;
    }
}
} // namespace lwall
