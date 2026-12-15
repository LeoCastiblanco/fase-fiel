#include "FX.h"
#include <cmath>

namespace seventy
{
namespace
{
constexpr double twoPi = 6.283185307179586;
float softClip (float x) { return std::tanh (x); }
}

//==============================================================================
void TapeStage::prepare (double rate, int block)
{
    sr = rate;
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true);
    os->initProcessing ((size_t) juce::jmax (1, block));
    wowBuf.setSize (2, (int) (sr * 0.05) + 8);
    for (int c = 0; c < 2; ++c)
    {
        pre[c].highShelf (sr, 3000.0, 4.0);
        de[c].highShelf (sr, 3000.0, -4.0);
        bump[c].peak (sr, 90.0, 2.0, 0.9);
        dc[c].highPass (sr, 12.0);
    }
    for (auto* s : { &sDrive, &sBright, &sWow, &sNoise }) s->reset (sr, 0.03);
    vu.prepare (sr);
    lastBright = -1.0f;
    reset();
}

void TapeStage::reset()
{
    if (os) os->reset();
    wowBuf.clear();
    wowPos = 0;
    for (int c = 0; c < 2; ++c) for (auto* f : { &pre[c], &de[c], &top[c], &top2[c], &bump[c], &dc[c] }) f->reset();
}

void TapeStage::process (float* l, float* r, int n, float drive, float bright, float wow, float noise)
{
    sDrive.setTargetValue (drive); sBright.setTargetValue (bright); sWow.setTargetValue (wow); sNoise.setTargetValue (noise);
    // all at zero (brightness open) = the tape is off: the sound passes untouched
    const bool off = drive < 0.0005f && wow < 0.0005f && noise < 0.0005f && bright > 0.9995f;
    if (off && ! sDrive.isSmoothing() && ! sWow.isSmoothing() && ! sNoise.isSmoothing() && ! sBright.isSmoothing())
    {
        if (! asleep) { reset(); asleep = true; }
        for (int i = 0; i < n; ++i) vu.push (0.5f * (l[i] + r[i]));
        return;
    }
    asleep = false;

    // 1) wow & flutter: a short modulated delay
    const int wl = wowBuf.getNumSamples();
    auto* wb0 = wowBuf.getWritePointer (0);
    auto* wb1 = wowBuf.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        const float w = sWow.getNextValue();
        wb0[wowPos] = l[i]; wb1[wowPos] = r[i];
        ph1 += twoPi * 0.55 / sr; ph2 += twoPi * 6.3 / sr;
        if (ph1 > twoPi) ph1 -= twoPi;
        if (ph2 > twoPi) ph2 -= twoPi;
        if (w > 0.0005f)
        {
            const double d = (0.0006 + w * (0.0024 * (0.5 + 0.5 * std::sin (ph1)) + 0.00015 * std::sin (ph2))) * sr;
            double rp = wowPos - d;
            while (rp < 0) rp += wl;
            const int i0 = (int) rp, i1 = (i0 + 1) % wl;
            const float fr = (float) (rp - i0);
            l[i] = wb0[i0] * (1 - fr) + wb0[i1] * fr;
            r[i] = wb1[i0] * (1 - fr) + wb1[i1] * fr;
        }
        wowPos = (wowPos + 1) % wl;
    }

    // 2) saturation (oversampled 2x so it does not alias)
    float* chans[2] = { l, r };
    juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
    auto up = os->processSamplesUp (block);
    const float d0 = sDrive.getCurrentValue();
    sDrive.skip (n);
    const float d1 = sDrive.getCurrentValue();
    const int un = (int) up.getNumSamples();
    for (int c = 0; c < 2; ++c)
    {
        auto* x = up.getChannelPointer ((size_t) c);
        for (int i = 0; i < un; ++i)
        {
            const float d = d0 + (d1 - d0) * (float) i / (float) un;
            const float g = juce::Decibels::decibelsToGain (d * 26.0f);
            const float y = softClip (x[i] * g);
            x[i] = (y + 0.06f * d * y * y) / std::pow (g, 0.62f);   // even harmonics, roughly level-matched
        }
    }
    os->processSamplesDown (block);

    // 3) tape tone: pre/de-emphasis around the saturation, head bump, brightness
    const float b = sBright.getCurrentValue();
    sBright.skip (n);
    if (std::abs (b - lastBright) > 0.002f)
    {
        lastBright = b;
        const double f = juce::jmin (sr * 0.45, 2800.0 * std::pow (2.0, b * 3.0));
        for (int c = 0; c < 2; ++c) { top[c].lowPass (sr, f, 0.6); top2[c].lowPass (sr, juce::jmin (sr * 0.45, f * 1.6), 0.7); }
    }
    for (int i = 0; i < n; ++i)
    {
        const float nz = sNoise.getNextValue();
        for (int c = 0; c < 2; ++c)
        {
            float v = chans[c][i];
            v = bump[c].process (v);
            v = top[c].process (v);
            v = top2[c].process (v);
            v = dc[c].process (v);
            if (nz > 0.0005f) v += (rng.nextFloat() - 0.5f) * nz * 0.02f;
            chans[c][i] = v;
        }
        vu.push (0.5f * (l[i] + r[i]));
    }
}

//==============================================================================
void Comp70::prepare (double rate)
{
    sr = rate;
    for (auto* s : { &sAmount, &sPump, &sMix }) s->reset (sr, 0.03);
    reset();
}

void Comp70::process (float* l, float* r, const float* key, int n, float amount, float pump, float mix, bool crush)
{
    sAmount.setTargetValue (amount); sPump.setTargetValue (pump); sMix.setTargetValue (mix);
    // CANTIDAD and BOMBEO at zero (and not APLASTAR) = the compressor is off
    if (amount < 0.0005f && pump < 0.0005f && ! crush && ! sAmount.isSmoothing() && ! sPump.isSmoothing())
    {
        envDb = 0.0f; det = 0.0f;
        shownGr *= 0.88f;
        return;
    }
    float maxGr = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float a = sAmount.getNextValue(), p = sPump.getNextValue(), m = sMix.getNextValue();
        const float thr = -4.0f - 26.0f * a;
        const float ratio = crush ? 20.0f : 3.0f + 9.0f * a;
        const float attMs = crush ? 0.08f : 0.4f + 1.5f * (1.0f - a);
        const float relMs = (crush ? 45.0f : 70.0f) + p * 330.0f;
        // detector: the whole mix, or more and more the kick when BOMBEO goes up
        const float in = juce::jmax (std::abs (l[i]), std::abs (r[i]));
        const float k = key != nullptr ? std::abs (key[i]) * 2.0f : 0.0f;
        const float x = in * (1.0f - p) + k * p;
        const float dt = (x > det) ? 1.0f - std::exp (-1.0f / (0.0002f * (float) sr)) : 1.0f - std::exp (-1.0f / (0.02f * (float) sr));
        det += (x - det) * dt;
        const float lev = juce::Decibels::gainToDecibels (det + 1e-9f, -120.0f);
        // soft knee
        const float over = lev - thr, knee = 6.0f;
        float target = 0.0f;
        if (over > knee * 0.5f) target = over * (1.0f - 1.0f / ratio);
        else if (over > -knee * 0.5f) { const float o = over + knee * 0.5f; target = (1.0f - 1.0f / ratio) * o * o / (2.0f * knee); }
        const float coef = target > envDb ? 1.0f - std::exp (-1.0f / (attMs * 0.001f * (float) sr))
                                          : 1.0f - std::exp (-1.0f / (relMs * 0.001f * (float) sr));
        envDb += (target - envDb) * coef;
        maxGr = juce::jmax (maxGr, envDb);
        const float makeup = (-thr) * (1.0f - 1.0f / ratio) * 0.45f;
        const float g = juce::Decibels::decibelsToGain (makeup - envDb);
        float yl = l[i] * g, yr = r[i] * g;
        if (crush) { yl = std::tanh (yl * 1.5f) / 1.2f; yr = std::tanh (yr * 1.5f) / 1.2f; }
        l[i] = l[i] * (1.0f - m) + yl * m;
        r[i] = r[i] * (1.0f - m) + yr * m;
    }
    // needle ballistics for the GR meter
    shownGr += (maxGr - shownGr) * (maxGr > shownGr ? 0.5f : 0.12f);
}

//==============================================================================
void TapeDelay::prepare (double rate)
{
    sr = rate;
    buf.assign ((size_t) (sr * 4.5) + 16, 0.0f);
    hp.highPass (sr, 140.0);
    for (auto* s : { &sRep, &sMix }) s->reset (sr, 0.05);
    vu.prepare (sr);
    lastWear = -1.0f;
    reset();
}

void TapeDelay::reset()
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    pos = 0;
    curDelay = -1.0;
    hp.reset(); lp.reset();
}

juce::StringArray TapeDelay::divisionNames() { return { "1/16", "1/8", "1/8 .", "1/4", "1/4 .", "1/2", "1 compás" }; }

double TapeDelay::divisionBeats (int i)
{
    const double b[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 4.0 };
    return b[juce::jlimit (0, 6, i)];
}

int TapeDelay::divisionFromKnob (float v) { return juce::jlimit (0, 6, (int) std::floor (v * 6.999f)); }

void TapeDelay::process (const float* in, float* l, float* r, int n, double bpm, float time, float repeats, float wear, float mix)
{
    sRep.setTargetValue (repeats); sMix.setTargetValue (mix);
    if (mix < 0.0005f && ! sMix.isSmoothing())
    {
        if (! asleep) { std::fill (buf.begin(), buf.end(), 0.0f); asleep = true; vu = {}; vu.prepare (sr); }
        return;   // MEZCLA at zero: no echoes, no CPU
    }
    asleep = false;
    if (std::abs (wear - lastWear) > 0.002f)
    {
        lastWear = wear;
        lp.lowPass (sr, 7500.0 * (1.0 - 0.75 * wear) + 900.0, 0.6);
    }
    const double target = juce::jlimit (16.0, (double) buf.size() - 8.0,
                                        divisionBeats (divisionFromKnob (time)) * 60.0 / juce::jmax (30.0, bpm) * sr);
    if (curDelay < 0) curDelay = target;
    const int len = (int) buf.size();
    for (int i = 0; i < n; ++i)
    {
        // a tape machine changes speed smoothly, so time changes glide (and pitch a bit)
        curDelay += (target - curDelay) * 0.0004;
        ph += twoPi * 0.7 / sr; if (ph > twoPi) ph -= twoPi;
        const double d = curDelay + (0.0004 + 0.0014 * wear) * sr * std::sin (ph);
        double rp = pos - d;
        while (rp < 0) rp += len;
        const int i0 = (int) rp, i1 = (i0 + 1) % len;
        const float fr = (float) (rp - i0);
        float echo = buf[(size_t) i0] * (1 - fr) + buf[(size_t) i1] * fr;
        const float fb = sRep.getNextValue() * 1.12f;          // above ~0.9 it runs away, like a real one
        float w = hp.process (lp.process (echo));
        w = std::tanh (w * (1.0f + wear)) / (1.0f + 0.5f * wear);
        if (wear > 0.01f) w += (rng.nextFloat() - 0.5f) * 0.0015f * wear;
        buf[(size_t) pos] = in[i] + w * fb;
        pos = (pos + 1) % len;
        const float out = echo * sMix.getNextValue() * 1.4f;
        l[i] += out;
        r[i] += out;
        vu.push (out);
    }
}

//==============================================================================
void Room::prepare (double rate, int)
{
    sr = rate;
    verb.setSampleRate (sr);
    sMix.reset (sr, 0.03);
    lastLc = lastHc = lastSize = -1.0f;
    reset();
}

void Room::process (float* inL, float* inR, float* l, float* r, int n, float size, float mix, float lowCut, float highCut)
{
    if (std::abs (size - lastSize) > 0.003f)
    {
        lastSize = size;
        juce::Reverb::Parameters p;
        p.roomSize = 0.12f + 0.62f * size;
        p.damping = 0.55f;
        p.wetLevel = 1.0f;
        p.dryLevel = 0.0f;
        p.width = 0.8f;
        verb.setParameters (p);
    }
    if (std::abs (lowCut - lastLc) > 0.002f || std::abs (highCut - lastHc) > 0.002f)
    {
        lastLc = lowCut; lastHc = highCut;
        const double fl = 20.0 * std::pow (40.0, (double) lowCut);           // 20 Hz .. 800 Hz
        const double fh = 1500.0 * std::pow (13.0, (double) highCut);       // 1.5 kHz .. 19.5 kHz
        for (int c = 0; c < 2; ++c) { lc[c].highPass (sr, fl); hc[c].lowPass (sr, juce::jmin (sr * 0.45, fh)); }
    }
    sMix.setTargetValue (mix * mix);   // squared: fine control at the low end, where a drum room lives
    if (mix < 0.0005f && ! sMix.isSmoothing())
    {
        if (! asleep) { verb.reset(); asleep = true; }
        return;   // nothing to hear: no CPU
    }
    asleep = false;
    verb.processStereo (inL, inR, n);
    for (int i = 0; i < n; ++i)
    {
        const float m = sMix.getNextValue() * 1.6f;
        l[i] += hc[0].process (lc[0].process (inL[i])) * m;
        r[i] += hc[1].process (lc[1].process (inR[i])) * m;
    }
}
} // namespace seventy
