// LACH Comp engine: a full compressor plus the "listen" (audífonos) system that lets you hear
// exactly what ONE control is doing. For most controls a second, identical compressor runs in
// parallel with only that control moved to a reference value; the difference between the two
// is what that control does to the sound.
#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>
#include <string_view>

namespace lcomp
{
inline float dbToGain (float db) { return std::pow (10.0f, db * 0.05f); }
inline float gainToDb (float g, float floorDb = -120.0f) { return g > 1.0e-6f ? 20.0f * std::log10 (g) : floorDb; }

enum Listen { Off = 0, Todo, Thr, Ratio, Attack, Release, Knee, Look, Mix, Output, Sc, numListen };
enum Style { Limpio = 0, Optico, Vintage, Pump };

struct Params
{
    float thresholdDb = -18.0f, ratio = 4.0f, attackMs = 10.0f, releaseMs = 120.0f, kneeDb = 6.0f,
          lookMs = 0.0f, mix = 1.0f, outDb = 0.0f, scHpf = 20.0f;
    bool autoRelease = false, autoGain = false, rms = false, scExternal = false;
    int style = Limpio, listen = Off;
};

/** ÓPTICO works like a classic optical leveler (light cell): it only has PEAK REDUCTION
    (threshold), gain and mix. Everything else is fixed by the cell itself, so those controls are
    locked and these values are used instead. The user's own values are kept for the other styles. */
namespace optico
{
    constexpr float ratio = 3.0f, attackMs = 10.0f, releaseMs = 300.0f, kneeDb = 12.0f;
}

/** VINTAGE works like a classic FET compressor (fast, aggressive, colours the sound): threshold/input,
    ratio, attack and release are yours; knee, lookahead, detector filter, PEAK/RMS and sidechain are
    fixed by the circuit. */
namespace vintage
{
    constexpr float kneeDb = 3.0f;
}

/** True when this control does nothing in the chosen style (shown greyed, locked). */
inline bool isLocked (int style, const char* key)
{
    const std::string_view k (key);
    if (style == Optico)
        for (auto* l : { "ratio", "attack", "release", "autorel", "knee", "look", "schpf", "detect", "scext" })
            if (k == l) return true;
    if (style == Vintage)
        for (auto* l : { "knee", "look", "schpf", "detect", "scext" })
            if (k == l) return true;
    return false;
}
inline bool isListenLocked (int style, int listen)
{
    if (style == Optico) return listen == Ratio || listen == Attack || listen == Release || listen == Knee || listen == Look || listen == Sc;
    if (style == Vintage) return listen == Knee || listen == Look || listen == Sc;
    return false;
}

/** The values the engine really uses (locks applied). */
inline Params effectiveParams (Params p)
{
    if (p.style == Optico)
    {
        p.ratio = optico::ratio; p.attackMs = optico::attackMs; p.releaseMs = optico::releaseMs; p.kneeDb = optico::kneeDb;
        p.autoRelease = false; p.lookMs = 0.0f; p.rms = true; p.scHpf = 20.0f; p.scExternal = false;
    }
    if (p.style == Vintage)
    {
        p.kneeDb = vintage::kneeDb; p.lookMs = 0.0f; p.rms = false; p.scHpf = 20.0f; p.scExternal = false;
    }
    if (isListenLocked (p.style, p.listen)) p.listen = Off;
    return p;
}

/** Gain change (dB, <= 0) of the static curve for a detector level x (dB). */
inline float staticGr (float x, float thr, float ratio, float knee)
{
    const float over = x - thr, slope = 1.0f / std::max (1.0f, ratio) - 1.0f;
    if (knee > 0.01f && std::abs (over) <= knee * 0.5f)
    {
        const float d = over + knee * 0.5f;
        return slope * d * d / (2.0f * knee);
    }
    return over > 0.0f ? slope * over : 0.0f;
}

/** Makeup gain used by AUTO: half of what the curve takes off a 0 dBFS signal. */
inline float autoMakeupDb (const Params& p) { return -0.5f * staticGr (0.0f, p.thresholdDb, p.ratio, p.kneeDb); }

/** Settings one gain computer needs (already turned into per-sample coefficients). */
struct PathCfg
{
    float thr = -18, ratio = 4, knee = 6, attCoef = 0, relMs = 120, sr = 48000, rmsCoef = 0, susCoef = 0, peakFall = 0;
    int holdN = 0;
    bool autoRel = false, rms = false, fet = false, linearRelease = false, optical = false;
};

/** One gain computer: detector + curve + attack/release. Its state can be copied to another. */
struct Path
{
    float env = 0.0f, rmsState = 0.0f, prevGain = 1.0f, sustained = 0.0f, lastDb = -120.0f, peak = 0.0f;
    int holdLeft = 0;

    float tick (float sc, const PathCfg& c)
    {
        const float s = sc;
        // PEAK detector: holds each peak ~20 ms (covers one cycle of a 50 Hz note) before falling, so the
        // gain doesn't wobble between waveform peaks and the ratio you set is the ratio you get.
        if (s >= peak) { peak = s; holdLeft = c.holdN; }
        else if (holdLeft > 0) --holdLeft;
        else peak = s + c.peakFall * (peak - s);
        float det = peak;
        if (c.rms)
        {
            rmsState += (1.0f - c.rmsCoef) * (s * s - rmsState);
            det = std::sqrt (std::max (0.0f, rmsState)) * 1.41421356f; // a sine reads its peak
        }
        lastDb = gainToDb (det);
        const float target = staticGr (lastDb, c.thr, c.ratio, c.knee);
        if (target < env)
            env = target + c.attCoef * (env - target);
        else
        {
            float rel = c.relMs;
            const float held = std::min (1.0f, std::max (0.0f, -sustained / 10.0f));
            if (c.autoRel) rel *= 0.3f + 2.4f * held;       // quick after a lone hit, slow when it stays down
            if (c.optical) rel *= 0.4f + 4.6f * held;       // like a light cell: ~120 ms after a short hit, ~1.5 s after a long squeeze
            if (c.fet) rel *= 0.6f + 1.4f * held;           // FET: lets go quicker after short peaks, a bit slower after long ones
            const float coef = std::exp (-1.0f / (std::max (0.5f, rel) * 0.001f * c.sr));
            if (c.linearRelease)
                env = std::min (target, env + 10.0f / (std::max (0.5f, rel) * 0.001f * c.sr)); // constant dB/s: 10 dB per release time -> audible swell (pump)
            else
                env = target + coef * (env - target);
        }
        if (env > 0.0f) env = 0.0f;
        sustained += (1.0f - c.susCoef) * (env - sustained);
        prevGain = dbToGain (env);
        return env;
    }
};

/** Simple RBJ high-pass for the sidechain. */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setHighPass (float f, float sr)
    {
        const float w = 2.0f * 3.14159265f * f / sr, cw = std::cos (w), al = std::sin (w) / (2.0f * 0.7071f), a0 = 1.0f + al;
        b0 = (1.0f + cw) * 0.5f / a0; b1 = -(1.0f + cw) / a0; b2 = b0; a1 = -2.0f * cw / a0; a2 = (1.0f - al) / a0;
    }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0.0f; }
};

/** What the interface reads (written by the audio thread, read by the screen). */
struct Meters
{
    static constexpr int historySize = 1024;
    std::array<std::atomic<float>, historySize> histIn {}, histOut {}, histGr {};
    std::atomic<int> histWrite { 0 };
    std::atomic<float> outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<bool> clipped { false };
    std::atomic<float> levelDb { -120.0f }, grDb { 0.0f }, matchDb { 0.0f };
};

class Engine
{
public:
    static constexpr float maxLookMs = 20.0f;

    void setParams (const Params& np) { p = effectiveParams (np); }
    const Params& params() const { return p; }

    void prepare (double sampleRate, int /*maxBlock*/)
    {
        sr = (float) sampleRate;
        const int size = (int) (sr * maxLookMs * 0.001f) + 8;
        for (auto* d : { &dlL, &dlR, &dlSc, &dlScAudio }) d->assign ((size_t) size, 0.0f);
        wp = 0;
        a = b = Path();
        hpL.reset(); hpR.reset(); lastHpf = -1.0f;
        mixS = p.mix; outS = dbToGain (p.outDb + (p.autoGain ? autoMakeupDb (p) : 0.0f));
        mask = 0.0f; inMs = outMs = 1.0e-6f;
        curListen = p.listen; fade = 1.0f;
        lisMs.fill (1.0e-6f); lisGain.fill (1.0f);
        histAcc = 0; hIn = hOut = 0.0f; hGr = 0.0f;
        hop = std::max (1, (int) (sr * 8.0f / 480.0f));
        latency = lookSamples();
    }

    int lookSamples() const { return std::clamp ((int) std::lround (p.lookMs * 0.001f * sr), 0, (int) dlL.size() - 4); }
    int getLatency() const { return latency; }

    /** L/R are processed in place. scL/scR: external sidechain (may be null). */
    void process (float* L, float* R, const float* scL, const float* scR, int n)
    {
        if (dlL.empty()) return;
        latency = lookSamples();
        const int D = latency, size = (int) dlL.size();
        if (std::abs (p.scHpf - lastHpf) > 0.01f) { hpL.setHighPass (p.scHpf, sr); hpR.setHighPass (p.scHpf, sr); lastHpf = p.scHpf; }
        const bool useHpf = p.scHpf > 20.5f;
        const bool ext = p.scExternal && scL != nullptr;

        PathCfg ca = makeCfg (p);
        Params pb = p;
        switch (curListen)
        {
            case Ratio:   pb.ratio = 1000.0f; break;              // a wall: nothing passes the threshold
            case Attack:  pb.attackMs = 0.01f; break;             // instant: no transient gets through
            case Release: pb.releaseMs = 2.0f; pb.autoRelease = false; break; // lets go at once
            case Knee:    pb.kneeDb = 0.0f; break;                // hard knee
            default: break;
        }
        PathCfg cb = makeCfg (pb);
        const bool needB = curListen == Ratio || curListen == Attack || curListen == Release || curListen == Knee || curListen == Look;

        const float mk = dbToGain (p.autoGain ? autoMakeupDb (p) : 0.0f);
        const float outTarget = dbToGain (p.outDb) * mk;
        const float smooth = 1.0f - std::exp (-1.0f / (0.02f * sr));
        const float maskCoef = 1.0f - std::exp (-1.0f / (0.003f * sr));
        const float matchCoef = 1.0f - std::exp (-1.0f / (1.5f * sr));
        const float fadeStep = 1.0f / (0.008f * sr);
        const float lisCoef = 1.0f - std::exp (-1.0f / (0.4f * sr));
        const float gainCoef = 1.0f - std::exp (-1.0f / (0.15f * sr));
        const bool vintage = p.style == Vintage;
        float peak[2] { 0.0f, 0.0f };
        bool clip = false;

        for (int i = 0; i < n; ++i)
        {
            const float xL = L[i], xR = R[i];
            float sL = ext ? scL[i] : xL, sR = ext ? (scR != nullptr ? scR[i] : scL[i]) : xR;
            if (useHpf) { sL = hpL.process (sL); sR = hpR.process (sR); }
            const float sc = std::max (std::abs (sL), std::abs (sR));

            dlL[(size_t) wp] = xL; dlR[(size_t) wp] = xR; dlSc[(size_t) wp] = sc; dlScAudio[(size_t) wp] = 0.5f * (sL + sR);
            const int rp = (wp - D + size) % size;
            const float dL = dlL[(size_t) rp], dR = dlR[(size_t) rp];
            wp = (wp + 1) % size;

            const float grA = a.tick (sc, ca);
            const float gA = dbToGain (grA);
            float gB = gA;
            if (needB) gB = dbToGain (b.tick (curListen == Look ? dlSc[(size_t) rp] : sc, cb));

            mixS += smooth * (p.mix - mixS);
            outS += smooth * (outTarget - outS);
            // VINTAGE colour: harmonics grow with how hard it is compressing (like a pushed FET/transformer stage).
            const float drive = vintage ? std::min (2.6f, 1.15f + 0.06f * -grA) : 1.0f;
            auto wet = [&] (float d, float g) { float w = d * g; return vintage ? std::tanh (w * drive) / drive : w; };
            const float wL = wet (dL, gA), wR = wet (dR, gA);
            float oL = (dL * (1.0f - mixS) + wL * mixS) * outS;
            float oR = (dR * (1.0f - mixS) + wR * mixS) * outS;

            inMs += matchCoef * (0.5f * (dL * dL + dR * dR) - inMs);
            outMs += matchCoef * (0.5f * (oL * oL + oR * oR) - outMs);

            if (curListen != Off)
            {
                float lL = oL, lR = oR;
                switch (curListen)
                {
                    case Todo:    lL = dL - dL * gA; lR = dR - dR * gA; break;
                    case Thr:
                    {
                        mask += maskCoef * ((a.lastDb > p.thresholdDb - p.kneeDb * 0.5f ? 1.0f : 0.0f) - mask);
                        lL = dL * mask; lR = dR * mask; break;
                    }
                    case Ratio: case Attack: case Knee: case Look:
                        lL = dL * (gA - gB); lR = dR * (gA - gB); break;
                    case Release: lL = dL * (gB - gA); lR = dR * (gB - gA); break;
                    case Mix:     lL = dL * (1.0f - mixS); lR = dR * (1.0f - mixS); break;
                    case Output:
                    {
                        const float m = std::clamp (std::sqrt (inMs / std::max (1.0e-9f, outMs)), 0.0631f, 15.85f);
                        lL = oL * m; lR = oR * m; break;
                    }
                    case Sc: lL = lR = dlScAudio[(size_t) rp]; break;
                    default: break;
                }
                if (listenAutoGain && curListen != Output)
                {
                    // Auto-gain of the audífonos, kept separately for each knob: what you hear plays as loud as
                    // the normal sound, so an extreme setting stays audible and taking the audífonos off never jumps.
                    float& ms = lisMs[(size_t) curListen];
                    float& gS = lisGain[(size_t) curListen];
                    ms += lisCoef * (0.5f * (lL * lL + lR * lR) - ms);
                    if (ms > 1.0e-8f) // below -80 dBFS: nothing to bring up (only noise), hold the gain
                    {
                        const float target = std::clamp (std::sqrt (outMs / ms), 0.25f, maxListenGain);
                        gS += gainCoef * (target - gS);
                    }
                    lL *= gS; lR *= gS;
                }
                oL = lL; oR = lR;
            }
            if (fade < 1.0f) { fade = std::min (1.0f, fade + fadeStep); }
            if (p.listen != curListen)
            {
                fade -= 2.0f * fadeStep;
                if (fade <= 0.0f) { fade = 0.0f; curListen = p.listen; b = a; }
            }
            oL *= fade; oR *= fade;

            L[i] = oL; R[i] = oR;
            peak[0] = std::max (peak[0], std::abs (oL));
            peak[1] = std::max (peak[1], std::abs (oR));
            if (std::abs (oL) > 1.0f || std::abs (oR) > 1.0f) clip = true;

            hIn = std::max (hIn, std::max (std::abs (dL), std::abs (dR)));
            hOut = std::max (hOut, std::max (std::abs (oL), std::abs (oR)));
            hGr = std::min (hGr, grA);
            if (++histAcc >= hop)
            {
                const int w = meters.histWrite.load (std::memory_order_relaxed);
                meters.histIn[(size_t) w].store (hIn); meters.histOut[(size_t) w].store (hOut); meters.histGr[(size_t) w].store (hGr);
                meters.histWrite.store ((w + 1) % Meters::historySize, std::memory_order_release);
                histAcc = 0; hIn = hOut = 0.0f; hGr = 0.0f;
            }
        }
        if (needB == false) b = a; // keep the second compressor warm for the next listen
        for (int c = 0; c < 2; ++c)
            if (peak[c] > meters.outPeak[c].load()) meters.outPeak[c].store (peak[c]);
        if (clip) meters.clipped = true;
        meters.levelDb = a.lastDb;
        meters.grDb = a.env;
        meters.matchDb = gainToDb (std::sqrt (inMs / std::max (1.0e-9f, outMs)), -60.0f);
        if (! std::isfinite (a.env)) a = b = Path();
    }

    Meters meters;
    /** Audífonos play as loud as the normal sound (tests can turn it off to measure raw levels). */
    bool listenAutoGain = true;
    static constexpr float maxListenGain = 63.1f; // +36 dB

private:
    PathCfg makeCfg (const Params& q) const
    {
        PathCfg c;
        c.sr = sr; c.thr = q.thresholdDb; c.ratio = q.ratio; c.knee = q.kneeDb; c.relMs = q.releaseMs;
        c.autoRel = q.autoRelease; c.rms = q.rms;
        float att = q.attackMs;
        if (q.style == Optico) c.optical = true;
        if (q.style == Vintage) c.fet = true;
        if (q.style == Pump) c.linearRelease = true;
        c.attCoef = att < 0.02f ? 0.0f : std::exp (-1.0f / (att * 0.001f * sr));
        c.rmsCoef = std::exp (-1.0f / (0.010f * sr));
        c.holdN = (int) (0.020f * sr);
        c.peakFall = std::exp (-1.0f / (0.010f * sr));
        c.susCoef = std::exp (-1.0f / (0.4f * sr));
        return c;
    }

    Params p;
    float sr = 48000.0f;
    std::vector<float> dlL, dlR, dlSc, dlScAudio;
    int wp = 0, latency = 0;
    Path a, b;
    Biquad hpL, hpR;
    float lastHpf = -1.0f;
    float mixS = 1.0f, outS = 1.0f, mask = 0.0f, inMs = 1.0e-6f, outMs = 1.0e-6f, fade = 1.0f;
    int curListen = Off;
    std::array<float, numListen> lisMs {}, lisGain {};
    int histAcc = 0, hop = 800;
    float hIn = 0, hOut = 0, hGr = 0;
};
} // namespace lcomp
