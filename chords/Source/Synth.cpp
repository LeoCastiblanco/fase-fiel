#include "Synth.h"
#include <cmath>

namespace Sound
{
static constexpr double twoPi = juce::MathConstants<double>::twoPi;

juce::StringArray waveNames()      { return { "Saw", "Square", "Triangle", "Sine" }; }
juce::StringArray engineNames()    { return { "ANALOG", "FM", "E-PIANO" }; }
juce::StringArray bassTypeNames()  { return { "Sub", "808", juce::String::fromUTF8 ("Sintético"), "Redondo" }; }
juce::StringArray fmRatioNames()   { return { "0.5", "1", "1.5", "2", "3", "4", "5", "7", "9", "14" }; }
float fmRatioValue (int i)
{
    static const float r[] = { 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 7.0f, 9.0f, 14.0f };
    return r[juce::jlimit (0, 9, i)];
}
juce::StringArray delayDivisionNames() { return { "1/16", "1/8", "1/8 punt.", "1/4", "1/4 punt.", "1/2" }; }
double delayDivisionBeats (int i)
{
    static const double b[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return b[juce::jlimit (0, 5, i)];
}

static inline float blep (double t, double dt)
{
    if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

static inline float osc (int wave, double t, double dt)
{
    switch (wave)
    {
        case 0: return (float) (2.0 * t - 1.0) - blep (t, dt);
        case 1:
        {
            float s = t < 0.5 ? 1.0f : -1.0f;
            s += blep (t, dt);
            double t2 = t + 0.5; if (t2 >= 1.0) t2 -= 1.0;
            s -= blep (t2, dt);
            return s;
        }
        case 2: return (float) (t < 0.5 ? 4.0 * t - 1.0 : 3.0 - 4.0 * t);
        default: return (float) std::sin (twoPi * t);
    }
}

static inline void advance (double& ph, double inc) { ph += inc; ph -= std::floor (ph); }

//==============================================================================
void Voice::prepare (double sampleRate)
{
    sr = sampleRate;
    amp.setSampleRate (sr);
    fenv.setSampleRate (sr);
    smCoef = 1.0f - (float) std::exp (-1.0 / (0.02 * sr / 5.0));   // one-pole, ~20 ms to settle
}

void Voice::snapSmoothed (const Params& p) noexcept
{
    sm.oscMix = p.oscMix; sm.sub = p.sub; sm.noise = p.noise; sm.fmIndex = p.fmIndex; sm.tremolo = p.tremolo;
    sm.logCutoff = std::log2 (juce::jmax (1.0f, p.cutoff)); sm.reso = p.reso;
}

void Voice::stepSmoothed (const Params& p) noexcept
{
    const float c = smCoef;
    sm.oscMix += c * (p.oscMix - sm.oscMix);
    sm.sub += c * (p.sub - sm.sub);
    sm.noise += c * (p.noise - sm.noise);
    sm.fmIndex += c * (p.fmIndex - sm.fmIndex);
    sm.tremolo += c * (p.tremolo - sm.tremolo);
    sm.logCutoff += c * (std::log2 (juce::jmax (1.0f, p.cutoff)) - sm.logCutoff);   // glides in octaves, like the ear hears it
    sm.reso += c * (p.reso - sm.reso);
}

void Voice::start (int n, float velocity, const Params& p, juce::Random& r, float cap, float gain)
{
    note = n;
    attackCap = cap; noteGain = gain;
    fadeGain = 1.0f; fadeStep = 0.0f;
    vel = velSm = velocity;
    ampSm = 0.0f;
    gainSm = gain;
    strikeLeft = 0;
    active = held = true;
    driftCents = (r.nextFloat() * 2.0f - 1.0f) * 6.0f * p.analogDrift;
    pan = (r.nextFloat() * 2.0f - 1.0f) * 0.6f * p.width;
    rnd.setSeed (r.nextInt64());

    if (p.engine == analog)
    {
        ph1 = r.nextDouble(); ph2 = r.nextDouble(); phSub = ph1;
    }
    else
    {
        ph1 = ph2 = phMod = phBell = 0.0; modPrev = 0.0f;
    }
    phLfo = r.nextDouble();
    phDrift = r.nextDouble();
    idxEnv = bellEnv = hammerEnv = 1.0f;
    ic1eq = ic2eq = ic1eqB = ic2eqB = 0.0f;
    coefCounter = 0;
    snapSmoothed (p);                                   // a new chord starts at the knob values

    const float a = attackCap > 0.0f ? juce::jmin (p.ampA, attackCap) : p.ampA;
    const float fa = attackCap > 0.0f ? juce::jmin (p.filA, attackCap) : p.filA;
    amp.setParameters ({ juce::jmax (0.003f, a), p.ampD, p.ampS, juce::jmax (0.012f, p.ampR) });
    fenv.setParameters ({ fa, p.filD, p.filS, p.filR });
    amp.reset(); fenv.reset();
    amp.noteOn();
    fenv.noteOn();
}

void Voice::retrigger (float velocity, const Params& p, float cap, float gain)
{
    attackCap = cap; noteGain = gain; vel = velocity;
    held = true;
    const float a = attackCap > 0.0f ? juce::jmin (p.ampA, attackCap) : p.ampA;
    const float fa = attackCap > 0.0f ? juce::jmin (p.filA, attackCap) : p.filA;
    amp.setParameters ({ juce::jmax (0.003f, a), p.ampD, p.ampS, juce::jmax (0.012f, p.ampR) });
    fenv.setParameters ({ juce::jmax (0.002f, fa), p.filD, p.filS, p.filR });
    amp.noteOn();                                       // no reset: rises from the current level
    fenv.noteOn();
    // FM index / bell strike rise again over ~2 ms instead of jumping (a jump is a click).
    strikeLeft = juce::jmax (1, (int) (0.002 * sr));
    idxInc = (1.0f - idxEnv) / (float) strikeLeft;
    bellInc = (1.0f - bellEnv) / (float) strikeLeft;
    hammerInc = (1.0f - hammerEnv) / (float) strikeLeft;
}

void Voice::release()
{
    held = false;
    amp.noteOff();
    fenv.noteOff();
}

void Voice::render (float* left, float* right, int num, const Params& p)
{
    if (! active) return;

    // Minimum attack/release so a note never starts or stops with a step (click).
    const float atk = attackCap > 0.0f ? juce::jmin (p.ampA, attackCap) : p.ampA;
    amp.setParameters ({ juce::jmax (0.003f, atk), p.ampD, p.ampS, juce::jmax (0.012f, p.ampR) });
    fenv.setParameters ({ attackCap > 0.0f ? juce::jmin (p.filA, attackCap) : p.filA, p.filD, p.filS, p.filR });

    const double baseHz = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    const double osc2Mul = std::pow (2.0, (double) (p.osc2Oct - 1)) * std::pow (2.0, p.detune / 1200.0);
    const float glide = 1.0f - (float) std::exp (-1.0 / (0.004 * sr));   // ~4 ms
    const float corner = 1.0f - (float) std::exp (-1.0 / (0.001 * sr));  // ~1 ms
    const float key = (float) (note - 60) / 12.0f * 0.5f;
    const float gl = std::sqrt (0.5f * (1.0f - pan)), gr = std::sqrt (0.5f * (1.0f + pan));
    const float idxCoef  = (float) std::exp (-1.0 / (juce::jmax (0.01, (double) (p.engine == epiano ? 0.25f + 0.7f * (1.0f - p.epHard) : p.fmDecay)) * sr));
    const float bellCoef = (float) std::exp (-1.0 / (0.06 * sr));
    const float hammerCoef = (float) std::exp (-1.0 / (0.012 * sr));
    const double nyq = 0.45 * sr;

    for (int i = 0; i < num; ++i)
    {
        advance (phLfo, p.lfoRate / sr);
        advance (phDrift, 0.27 / sr);
        if ((i & 7) == 0) stepSmoothed (p);          // every 8 samples is plenty smooth (and light on CPU)
        velSm += glide * (vel - velSm);
        gainSm += glide * (noteGain - gainSm);
        if (strikeLeft > 0)
        {
            idxEnv += idxInc; bellEnv += bellInc; hammerEnv += hammerInc;
            --strikeLeft;
        }
        const float velGain = 1.0f - p.velSens + p.velSens * velSm;
        const float velBright = 0.6f * p.velSens * (velSm - 0.7f);
        const float lfo = (float) std::sin (twoPi * phLfo);
        const float cents = p.vibrato * lfo + driftCents + 3.0f * p.analogDrift * (float) std::sin (twoPi * phDrift);
        const double f = baseHz * std::pow (2.0, cents / 1200.0);
        const double dt1 = f / sr, dt2 = juce::jmin (0.49, f * osc2Mul / sr);

        float s = 0.0f;
        switch (p.engine)
        {
            case analog:
            {
                s = (1.0f - sm.oscMix) * osc (p.wave1, ph1, dt1) + sm.oscMix * osc (p.wave2, ph2, dt2);
                if (sm.sub > 0.0001f)   s += sm.sub * (phSub < 0.5 ? 0.8f : -0.8f);
                if (sm.noise > 0.0001f) s += sm.noise * (rnd.nextFloat() * 2.0f - 1.0f) * 0.5f;
                advance (ph1, dt1); advance (ph2, dt2); advance (phSub, dt1 * 0.5);
                break;
            }
            case fm:
            {
                const double fm = f * p.fmRatio;
                const float idx = sm.fmIndex * (0.25f + 0.75f * idxEnv) * (0.6f + 0.4f * velSm);
                const float m = (fm < nyq) ? (float) std::sin (twoPi * phMod + p.fmFeedback * 2.5f * modPrev) : 0.0f;
                modPrev = m;
                const float c1 = (float) std::sin (twoPi * ph1 + idx * m);
                const float c2 = (float) std::sin (twoPi * ph2 + idx * m);
                s = (1.0f - 0.5f * sm.oscMix) * c1 + 0.5f * sm.oscMix * c2;
                advance (phMod, fm / sr); advance (ph1, dt1); advance (ph2, f * std::pow (2.0, p.detune / 1200.0) / sr);
                idxEnv *= idxCoef;
                break;
            }
            default: // electric piano: soft FM tine + bell + hammer click
            {
                const float idx = 0.2f + (0.6f + 2.2f * p.epHard) * velSm * idxEnv;
                const float m = (float) std::sin (twoPi * phMod);
                s = (float) std::sin (twoPi * ph1 + idx * m) + 0.08f * (float) std::sin (twoPi * 2.0 * ph1);
                if (f * 14.0 < nyq) s += 0.6f * p.epBell * velSm * bellEnv * (float) std::sin (twoPi * phBell);
                s += 0.25f * p.epHard * velSm * hammerEnv * (rnd.nextFloat() * 2.0f - 1.0f);
                advance (phMod, dt1); advance (ph1, dt1); advance (phBell, f * 14.0 / sr);
                idxEnv *= idxCoef; bellEnv *= bellCoef; hammerEnv *= hammerCoef;
                break;
            }
        }

        // Filter (24 dB low-pass), coefficients refreshed every 8 samples from the glided knobs.
        const float fe = fenv.getNextSample();
        if (coefCounter-- <= 0)
        {
            coefCounter = 8;
            const float oct = sm.logCutoff + p.filterEnv * fe * 5.0f + p.lfoFilter * lfo * 1.5f + key + velBright;
            const double fc = juce::jlimit (20.0, nyq, std::pow (2.0, (double) oct));
            g = (float) std::tan (juce::MathConstants<double>::pi * fc / sr);
            k = 2.0f - 1.9f * sm.reso;
        }
        auto svf = [&] (float v0, float& a, float& b, float kk)
        {
            const float a1 = 1.0f / (1.0f + g * (g + kk)), a2 = g * a1, a3 = g * a2;
            const float v3 = v0 - b;
            const float v1 = a1 * a + a2 * v3;
            const float v2 = b + a2 * a + a3 * v3;
            a = 2.0f * v1 - a; b = 2.0f * v2 - b;
            return v2;
        };
        float y = svf (s, ic1eq, ic2eq, k);
        y = svf (y, ic1eqB, ic2eqB, 1.414f);

        const float trem = 1.0f - sm.tremolo * (0.5f + 0.5f * lfo);
        ampSm += corner * (amp.getNextSample() - ampSm);   // a re-strike or attack end never has a sharp corner
        const float a = ampSm;
        y *= a * velGain * trem * 0.16f * fadeGain * gainSm;
        left[i]  += y * gl;
        right[i] += y * gr;

        if (fadeStep > 0.0f && (fadeGain -= fadeStep) <= 0.0f) { active = false; fadeStep = 0.0f; fadeGain = 1.0f; break; }
        if (! amp.isActive() && ampSm < 1.0e-4f) { active = false; break; }
    }
    if (! std::isfinite (ic1eq + ic2eq + ic1eqB + ic2eqB)) { ic1eq = ic2eq = ic1eqB = ic2eqB = 0.0f; active = false; }
}

//==============================================================================
void BassVoice::prepare (double sampleRate) { sr = sampleRate; env.setSampleRate (sr); }

void BassVoice::start (int n, float velocity, int t)
{
    note = n; vel = velocity; type = t;
    pitchEnv = 1.0f; decayEnv = 1.0f; filtEnv = 1.0f;
    fadeGain = 1.0f; fadeStep = 0.0f;
    ph = 0.0; lp = 0.0f;
    env.setParameters ({ 0.004f, 0.1f, 1.0f, type == 1 ? 0.25f : 0.08f });
    env.reset();
    env.noteOn();
}

void BassVoice::release (int n)
{
    if (n == note) env.noteOff();
}

void BassVoice::render (float* left, float* right, int num, const Params& p)
{
    if (! env.isActive()) return;
    const double base = 440.0 * std::pow (2.0, (note - 69) / 12.0);
    const float level = juce::Decibels::decibelsToGain (p.bassLevelDb);
    if (levelSm < 0.0f) levelSm = level;
    const float levelCoef = 1.0f - std::exp (-1.0f / (0.03f * (float) sr));   // level changes glide over ~30 ms
    const float velGain = 0.5f * (0.6f + 0.4f * vel);
    const float pitchCoef = (float) std::exp (-1.0 / (0.035 * sr));
    const float decayCoef = (float) std::exp (-1.0 / (1.6 * sr));
    const float filtCoef  = (float) std::exp (-1.0 / (0.15 * sr));

    for (int i = 0; i < num; ++i)
    {
        double f = base;
        if (type == 1) f *= std::pow (2.0, pitchEnv * 7.0 / 12.0);
        const double dt = f / sr;
        float s;
        switch (type)
        {
            case 0:  s = (float) (std::sin (twoPi * ph) + 0.15 * std::sin (twoPi * 2.0 * ph)); break;
            case 1:  s = std::tanh (1.8f * (float) std::sin (twoPi * ph)) * decayEnv; break;
            case 2:
            {
                const float raw = osc (0, ph, dt);
                const float fc = (float) juce::jmin (0.45 * sr, 180.0 + 1500.0 * filtEnv);
                const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * fc / (float) sr);
                lp += a * (raw - lp);
                s = lp * 1.2f;
                break;
            }
            default: s = 0.7f * osc (2, ph, dt) + 0.5f * (float) std::sin (twoPi * ph); break;
        }
        advance (ph, dt);
        pitchEnv *= pitchCoef; decayEnv *= decayCoef; filtEnv *= filtCoef;
        levelSm += levelCoef * (level - levelSm);
        const float y = s * env.getNextSample() * levelSm * velGain * fadeGain;
        left[i] += y; right[i] += y;
        if (fadeStep > 0.0f && (fadeGain -= fadeStep) <= 0.0f) { env.reset(); note = -1; fadeStep = 0.0f; fadeGain = 1.0f; break; }
        if (! env.isActive()) { note = -1; break; }
    }
}

//==============================================================================
void Synth::prepare (double sampleRate)
{
    for (auto& v : voices) v.prepare (sampleRate);
    for (auto& v : ghosts) v.prepare (sampleRate);
    bass.prepare (sampleRate);
    bassGhost.prepare (sampleRate);
    reset();
}

void Synth::reset()
{
    for (auto& v : voices) v.kill();
    for (auto& v : ghosts) v.kill();
    bass.kill();
    bassGhost.kill();
}

void Synth::ghost (const Voice& v)
{
    // Hand the sounding voice to a ghost slot that fades it out in ~8 ms,
    // so the slot can restart from silence without a hard cut.
    Voice* slot = nullptr;
    for (auto& gv : ghosts) if (! gv.active) { slot = &gv; break; }
    if (slot == nullptr)
        for (auto& gv : ghosts) if (slot == nullptr || gv.fadeGain < slot->fadeGain) slot = &gv;
    *slot = v;
    slot->beginFade();
}

void Synth::noteOn (int n, float velocity, float attackCap, float gain)
{
    Voice* target = nullptr;
    for (auto& v : voices) if (v.active && v.note == n) { target = &v; break; }
    if (target == nullptr) for (auto& v : voices) if (! v.active) { target = &v; break; }
    if (target == nullptr)
    {
        // Steal: prefer the oldest released voice, otherwise the oldest one.
        for (auto& v : voices) if (! v.held && (target == nullptr || v.age < target->age)) target = &v;
        if (target == nullptr) for (auto& v : voices) if (target == nullptr || v.age < target->age) target = &v;
    }
    target->age = ++counter;
    if (target->active && target->note == n && ! target->isFading())
    {
        target->retrigger (velocity, params, attackCap, gain);   // same note still sounding: re-strike it smoothly
        return;
    }
    if (target->active) ghost (*target);
    target->start (n, velocity, params, rnd, attackCap, gain);
}

void Synth::noteOff (int n)
{
    for (auto& v : voices) if (v.active && v.held && v.note == n) v.release();
}

void Synth::bassOn (int n, float velocity)
{
    if (bass.isActive()) { bassGhost = bass; bassGhost.beginFade(); }
    bass.start (n, velocity, params.bassType);
}
void Synth::bassOff (int n)                 { bass.release (n); }

void Synth::allNotesOff()
{
    for (auto& v : voices) if (v.active) v.release();
    if (bass.isActive()) { bassGhost = bass; bassGhost.beginFade(); }
    bass.kill();
}

void Synth::render (float* sl, float* sr_, float* bl, float* br, int num)
{
    for (auto& v : voices) v.render (sl, sr_, num, params);
    for (auto& v : ghosts) v.render (sl, sr_, num, params);
    bass.render (bl, br, num, params);
    bassGhost.render (bl, br, num, params);
}

//==============================================================================
void Effects::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, maxBlock), 2 };
    chorus.prepare (spec);
    chorus.setCentreDelay (8.0f);
    chorus.setFeedback (0.0f);
    reverb.setSampleRate (sr);
    tapeL.assign ((size_t) (sr * 0.03) + 4, 0.0f);
    tapeR.assign (tapeL.size(), 0.0f);
    dlyL.assign ((size_t) (sr * 3.0) + 4, 0.0f);
    dlyR.assign (dlyL.size(), 0.0f);
    volume.reset (sr, 0.05);
    delayTime.reset (sr, 0.2);
    for (auto* s : { &tapeDriveSm, &tapeWowSm, &toneSm, &delayMixSm, &delayFbSm, &delayIn }) s->reset (sr, 0.03);
    reset();
}

void Effects::reset()
{
    chorus.reset();
    reverb.reset();
    std::fill (tapeL.begin(), tapeL.end(), 0.0f); std::fill (tapeR.begin(), tapeR.end(), 0.0f);
    std::fill (dlyL.begin(), dlyL.end(), 0.0f);   std::fill (dlyR.begin(), dlyR.end(), 0.0f);
    tapePos = dlyPos = 0;
    toneL = toneR = fbLpL = fbLpR = 0.0f;
    delayIn.setCurrentAndTargetValue (0.0f);
    delayMixSm.setCurrentAndTargetValue (0.0f);
    delayHoldMix = 0.0f; delayTail = 0.0f;
}

void Effects::process (juce::AudioBuffer<float>& buf, const juce::AudioBuffer<float>& bassBuf,
                       int num, const FxParams& p, double bpm)
{
    auto* L = buf.getWritePointer (0);
    auto* R = buf.getWritePointer (1);

    // 1. Chorus
    if (p.chorusMix > 0.001f)
    {
        chorus.setRate (p.chorusRate);
        chorus.setDepth (p.chorusDepth);
        chorus.setMix (p.chorusMix);
        juce::dsp::AudioBlock<float> block (buf);
        auto sub = block.getSubBlock (0, (size_t) num);
        chorus.process (juce::dsp::ProcessContextReplacing<float> (sub));
    }

    // 2. Tape: wow & flutter, warm saturation, tone. All three knobs glide, and the wow and
    //    the saturation cross-fade in from zero instead of switching on (no clicks).
    tapeDriveSm.setTargetValue (p.tapeDrive);
    tapeWowSm.setTargetValue (p.tapeWow);
    toneSm.setTargetValue (p.tone);
    {
        const int size = (int) tapeL.size();
        const double wowInc = 0.55 / sr, flutInc = 6.3 / sr;
        const bool moving = tapeDriveSm.isSmoothing() || toneSm.isSmoothing();
        float drv = tapeDriveSm.getCurrentValue();
        float drive = 1.0f + drv * 4.0f, norm = 1.0f / std::tanh (drive), satWet = juce::jmin (1.0f, drv * 20.0f);
        float ta = 1.0f - (float) std::exp (-twoPi * juce::jmin (2000.0 * std::pow (10.0, (double) toneSm.getCurrentValue()), 0.45 * sr) / sr);
        for (int i = 0; i < num; ++i)
        {
            if (moving)
            {
                drv = tapeDriveSm.getNextValue();
                drive = 1.0f + drv * 4.0f; norm = 1.0f / std::tanh (drive); satWet = juce::jmin (1.0f, drv * 20.0f);
                if ((i & 15) == 0)
                    ta = 1.0f - (float) std::exp (-twoPi * juce::jmin (2000.0 * std::pow (10.0, (double) toneSm.getCurrentValue()), 0.45 * sr) / sr);
                toneSm.getNextValue();
            }
            const float wow = tapeWowSm.getNextValue();
            const float wowWet = juce::jmin (1.0f, wow * 20.0f);
            const float dryL = L[i], dryR = R[i];
            tapeL[(size_t) tapePos] = dryL;
            tapeR[(size_t) tapePos] = dryR;
            advance (wowPh, wowInc); advance (flutPh, flutInc);
            const double dMs = 4.0 + wow * (1.6 * std::sin (twoPi * wowPh) + 0.22 * std::sin (twoPi * flutPh));
            const double d = dMs * 0.001 * sr;
            double rp = tapePos - d; while (rp < 0) rp += size;
            const int i0 = (int) rp; const float fr = (float) (rp - i0);
            const int i1 = (i0 + 1) % size;
            float l = tapeL[(size_t) i0] + fr * (tapeL[(size_t) i1] - tapeL[(size_t) i0]);
            float r = tapeR[(size_t) i0] + fr * (tapeR[(size_t) i1] - tapeR[(size_t) i0]);
            l = dryL + wowWet * (l - dryL); r = dryR + wowWet * (r - dryR);
            if (satWet > 0.0f)
            {
                l += satWet * (std::tanh (drive * l) * norm - l);
                r += satWet * (std::tanh (drive * r) * norm - r);
            }
            toneL += ta * (l - toneL); toneR += ta * (r - toneR);
            L[i] = toneL; R[i] = toneR;
            if (++tapePos >= size) tapePos = 0;
        }
    }

    // 3. Ping-pong delay, synced to the song tempo. Mix and repeats glide. Turning the delay
    //    to zero stops feeding it but lets the echoes already sounding ring out (no cut).
    const double dTime = juce::jlimit (0.02, 2.9, 60.0 / juce::jmax (30.0, bpm) * delayDivisionBeats (p.delayDiv));
    const bool delayWanted = p.delayMix > 0.001f;
    if (delayWanted) delayHoldMix = p.delayMix;
    delayHoldFb = p.delayFb;
    delayMixSm.setTargetValue (delayHoldMix);
    delayFbSm.setTargetValue (delayHoldFb);
    delayIn.setTargetValue (delayWanted ? 1.0f : 0.0f);
    if (delayWanted || delayIn.getCurrentValue() > 0.0f || delayTail > 1.0e-5f)
    {
        const int size = (int) dlyL.size();
        delayTime.setTargetValue ((float) dTime);
        const float a = 1.0f - (float) std::exp (-twoPi * 4500.0 / sr);
        float peak = 0.0f;
        for (int i = 0; i < num; ++i)
        {
            const float mix = delayMixSm.getNextValue(), fb = delayFbSm.getNextValue(), in = delayIn.getNextValue();
            const double d = delayTime.getNextValue() * sr;
            double rp = dlyPos - d; while (rp < 0) rp += size;
            const int i0 = (int) rp; const float fr = (float) (rp - i0); const int i1 = (i0 + 1) % size;
            const float ol = dlyL[(size_t) i0] + fr * (dlyL[(size_t) i1] - dlyL[(size_t) i0]);
            const float orr = dlyR[(size_t) i0] + fr * (dlyR[(size_t) i1] - dlyR[(size_t) i0]);
            fbLpL += a * (ol - fbLpL); fbLpR += a * (orr - fbLpR);
            dlyL[(size_t) dlyPos] = in * 0.5f * (L[i] + R[i]) + fb * fbLpR;
            dlyR[(size_t) dlyPos] = fb * fbLpL;
            L[i] += mix * ol;
            R[i] += mix * orr;
            peak = juce::jmax (peak, std::abs (ol), std::abs (orr));
            if (++dlyPos >= size) dlyPos = 0;
        }
        delayTail = (delayWanted || delayIn.getCurrentValue() > 0.0f) ? 1.0f : peak;
        if (! delayWanted && delayIn.getCurrentValue() <= 0.0f && peak < 1.0e-5f)
        {
            std::fill (dlyL.begin(), dlyL.end(), 0.0f); std::fill (dlyR.begin(), dlyR.end(), 0.0f);
            fbLpL = fbLpR = 0.0f;
            delayTail = 0.0f;
        }
    }
    else delayTime.setCurrentAndTargetValue ((float) dTime);

    // 4. Reverb
    if (p.reverbMix > 0.001f)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = p.reverbSize;
        rp.damping = 0.45f;
        rp.wetLevel = p.reverbMix * 0.6f;
        rp.dryLevel = 1.0f - 0.4f * p.reverbMix;
        rp.width = 1.0f;
        reverb.setParameters (rp);
        reverb.processStereo (L, R, num);
    }

    // 5. Bass + volume
    const auto* bl = bassBuf.getReadPointer (0);
    const auto* br = bassBuf.getReadPointer (1);
    volume.setTargetValue (juce::Decibels::decibelsToGain (p.volumeDb));
    for (int i = 0; i < num; ++i)
    {
        const float v = volume.getNextValue();
        // Gentle safety limiter: untouched below -2 dB, rounds off peaks so it never goes past 0 dB.
        auto soft = [] (float x)
        {
            const float a = std::abs (x);
            if (a <= 0.8f) return x;
            return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
        };
        L[i] = soft ((L[i] + bl[i]) * v);
        R[i] = soft ((R[i] + br[i]) * v);
    }
}
}
