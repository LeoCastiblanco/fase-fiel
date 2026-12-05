#include "Synth.h"
#include <cmath>

namespace Sound
{
static constexpr double twoPi = juce::MathConstants<double>::twoPi;

juce::StringArray waveNames()   { return { "SAW", "SQUARE", "TRI", "SINE" }; }
juce::StringArray octaveNames() { return { "-2", "-1", "0", "+1", "+2" }; }
juce::StringArray delayDivisionNames() { return { "1/16", "1/8", "1/8 punt.", "1/4", "1/4 punt.", "1/2" }; }
double delayDivisionBeats (int i)
{
    static const double b[] = { 0.25, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return b[juce::jlimit (0, 5, i)];
}

static inline void advance (double& ph, double inc) { ph += inc; ph -= std::floor (ph); }

/** Band-limited step correction (polyBLEP) for a falling jump of 2 at phase 0. */
static inline float blep (double t, double dt)
{
    if (t < dt)       { t /= dt; return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}

static inline double wrap (double t) { return t - std::floor (t); }

/** One oscillator sample. shape changes the wave: pulse width, triangle skew, saw colour, sine fold. */
static inline float oscSample (int wave, double t, double dt, float shape)
{
    switch (wave)
    {
        case saw:
        {
            float s = (float) (2.0 * t - 1.0) - blep (t, dt);
            if (shape > 0.001f)
            {
                // A second saw slides away in phase and is added: the sound gets hollow and,
                // all the way up, jumps to the octave (the saw version of pulse width).
                const double t2 = wrap (t + 0.5 * shape);
                s = 0.5f * (s + (float) (2.0 * t2 - 1.0) - blep (t2, dt));
                s *= 1.0f + shape;                 // keep the loudness about even
            }
            return s;
        }
        case square:
        {
            const double w = 0.5 - 0.44 * shape;
            float s = t < w ? 1.0f : -1.0f;
            s += blep (t, dt);
            s -= blep (wrap (t + 1.0 - w), dt);
            return s - (float) (2.0 * w - 1.0);     // keep it centred as the width changes
        }
        case triangle:
        {
            const double a = 0.5 + 0.48 * shape;
            return (float) (t < a ? -1.0 + 2.0 * t / a : 1.0 - 2.0 * (t - a) / (1.0 - a));
        }
        default:
        {
            const float s = (float) std::sin (twoPi * t);
            if (shape < 0.001f) return s;
            return (float) std::sin (juce::MathConstants<double>::halfPi * (1.0 + 3.0 * shape) * s);
        }
    }
}

//==============================================================================
void Envelope::gate (bool on, bool retrigger)
{
    if (on)
    {
        if (retrigger || stage == idle || stage == release) { stage = attack; counter = 0; }
    }
    else if (stage != idle) { stage = release; counter = 0; }
}

float Envelope::next()
{
    // Coefficients refreshed every 32 samples (cheap, and still follows knob moves).
    auto coefFor = [this] (float seconds) { return 1.0f - (float) std::exp (-1.0 / (juce::jmax (0.0005, (double) seconds) * sr)); };
    switch (stage)
    {
        case idle: return 0.0f;
        case attack:
            if (counter-- <= 0) { counter = 32; coef = coefFor (att / 1.79f); }
            value += (1.2f - value) * coef;                // RC charge aiming past the top
            if (value >= 1.0f) { value = 1.0f; stage = decay; counter = 0; }
            return value;
        case decay:
            if (counter-- <= 0) { counter = 32; coef = coefFor (dec / 3.0f); }
            value += (sus - value) * coef;
            if (std::abs (value - sus) < 0.0005f) stage = sustain;
            return value;
        case sustain:
            value += (sus - value) * 0.002f;
            return value;
        case release:
            if (counter-- <= 0) { counter = 32; coef = coefFor (rel / 3.0f); }
            value -= value * coef;
            if (value < 0.0001f) { value = 0.0f; stage = idle; }
            return value;
    }
    return 0.0f;
}

//==============================================================================
void Ladder::reset()
{
    for (auto& s : stage) s = 0.0f;
    for (auto& s : stageTanh) s = 0.0f;
    for (auto& d : delay) d = 0.0f;
}

void Ladder::setParams (float cutoffHz, float reso, float drive, bool clean)
{
    // Tuning polynomials of the classic improved ladder model: keep cutoff and resonance
    // accurate up high, where a plain one-pole chain would drift.
    const double fc = juce::jlimit (0.0005, 0.45, (double) cutoffHz / sr);
    const double f = fc * 0.5;                                  // runs twice per sample
    const double fcr = 1.8730 * fc * fc * fc + 0.4955 * fc * fc - 0.6490 * fc + 0.9988;
    const double acr = -3.9364 * fc * fc + 1.8409 * fc + 0.9968;
    tune = (float) (1.0 - std::exp (-twoPi * f * fcr));
    resQuad = (float) (4.0 * juce::jlimit (0.0f, 1.08f, reso * 1.08f) * acr);
    linear = clean;
    inGain = clean ? 1.0f : 0.55f + 2.6f * drive * drive + 0.4f * drive;  // how hard the transistors are pushed
    outGain = 1.0f / inGain * (clean ? 1.0f : 1.0f + 0.35f * drive);
}

float Ladder::process (float in) noexcept
{
    in *= inGain;
    auto sat = [this] (float x) { return linear ? x : std::tanh (x); };
    for (int j = 0; j < 2; ++j)
    {
        const float input = in - resQuad * delay[5];
        delay[0] = stage[0] = delay[0] + tune * (sat (input) - stageTanh[0]);
        for (int k = 1; k < 4; ++k)
        {
            const float x = stage[k - 1];
            stageTanh[k - 1] = sat (x);
            stage[k] = delay[k] + tune * (stageTanh[k - 1] - (k != 3 ? stageTanh[k] : sat (delay[k])));
            delay[k] = stage[k];
        }
        delay[5] = (stage[3] + delay[4]) * 0.5f;              // half-sample phase compensation
        delay[4] = stage[3];
    }
    if (! std::isfinite (delay[5])) { reset(); return 0.0f; }
    return delay[5] * outGain;
}

//==============================================================================
void Voice::prepare (double sampleRate)
{
    sr = sampleRate;
    amp.setSampleRate (sr);
    fenv.setSampleRate (sr);
    filterL.setSampleRate (sr);
    filterR.setSampleRate (sr);
    rnd.setSeed ((juce::int64) (size_t) this);
    for (auto& o : ph) for (auto& p : o) p = rnd.nextDouble();
    smCoef = 1.0f - (float) std::exp (-1.0 / (0.02 * sr / 5.0));   // one-pole, ~20 ms to settle
}

void Voice::snapSmoothed (const Params& p) noexcept
{
    for (int o = 0; o < 3; ++o) sm.level[(size_t) o] = p.osc[(size_t) o].level;
    sm.sub = p.sub; sm.noise = p.noise; sm.fm = p.fm; sm.reso = p.reso; sm.drive = p.drive;
}

void Voice::stepSmoothed (const Params& p) noexcept
{
    const float c = smCoef;
    for (int o = 0; o < 3; ++o) sm.level[(size_t) o] += c * (p.osc[(size_t) o].level - sm.level[(size_t) o]);
    sm.sub += c * (p.sub - sm.sub);
    sm.noise += c * (p.noise - sm.noise);
    sm.fm += c * (p.fm - sm.fm);
    sm.reso += c * (p.reso - sm.reso);
    sm.drive += c * (p.drive - sm.drive);
}

void Voice::kill()
{
    active = held = false;
    amp.reset(); fenv.reset();
    filterL.reset(); filterR.reset();
    note = -1;
}

void Voice::start (int n, float velocity, bool legato, bool glide, const Params& p, juce::Random& r)
{
    const bool wasActive = active;
    note = n;
    vel = velocity;
    active = held = true;
    targetPitch = n;
    if (! (glide && wasActive && p.glide > 0.0005f)) pitch = n;

    if (! legato || ! wasActive)
    {
        if (! wasActive)
        {
            filterL.reset(); filterR.reset();
            dcL = dcR = dcInL = dcInR = 0.0f;
            snapSmoothed (p);                                     // a new note starts at the knob values
            pan = (r.nextFloat() * 2.0f - 1.0f) * 0.5f * p.width;
            if (p.character == digital)
                for (auto& o : ph) for (auto& x : o) x = 0.0;     // digital: same attack every time
            phLfo = r.nextDouble();
        }
        amp.gate (true, true);
        fenv.gate (true, true);
    }
}

void Voice::release()
{
    held = false;
    amp.gate (false, false);
    fenv.gate (false, false);
}

void Voice::render (float* left, float* right, int num, const Params& p)
{
    if (! active) return;
    amp.set (p.ampA, p.ampD, p.ampS, p.ampR);
    fenv.set (p.filA, p.filD, p.filS, p.filR);

    const bool analogChar = p.character == analog;
    // Unison per oscillator: each one can have 1 to 7 detuned copies spread across the stereo field.
    std::array<int, 3> uni {};
    std::array<std::array<double, maxUnison>, 3> uniRatio {};
    std::array<std::array<float, maxUnison>, 3> uniGl {}, uniGr {};
    std::array<float, 3> uniNorm {};
    bool stereoPath = false;
    for (int o = 0; o < 3; ++o)
    {
        const auto& op = p.osc[(size_t) o];
        const bool needed = juce::jmax (op.level, sm.level[(size_t) o]) > 0.0005f || (o == 0 && p.sync)
                            || (o == 2 && juce::jmax (p.fm, sm.fm) > 0.001f);
        const int n = (! needed || op.unison < 0.02f) ? 1 : 1 + juce::roundToInt (op.unison * (maxUnison - 1));
        const float spreadCents = 4.0f + 36.0f * op.unison;
        uni[(size_t) o] = n;
        uniNorm[(size_t) o] = 1.0f / std::sqrt ((float) n);
        for (int k = 0; k < n; ++k)
        {
            const float pos = n == 1 ? 0.0f : (float) k / (float) (n - 1) * 2.0f - 1.0f;
            uniRatio[(size_t) o][(size_t) k] = std::exp2 (pos * spreadCents * 0.5 / 1200.0);
            const float pk = pos * p.width;
            uniGl[(size_t) o][(size_t) k] = std::sqrt (0.5f * (1.0f - pk));
            uniGr[(size_t) o][(size_t) k] = std::sqrt (0.5f * (1.0f + pk));
        }
        stereoPath = stereoPath || (n > 1 && juce::jmax (op.level, sm.level[(size_t) o]) > 0.0005f);
    }
    const float velGain = 1.0f - p.velSens + p.velSens * vel;
    const double glideCoef = p.glide > 0.0005f ? 1.0 - std::exp (-1.0 / (p.glide * 0.35 * sr)) : 1.0;
    const double nyq = 0.48;
    const float driftAmt = analogChar ? p.drift : 0.0f;
    const float vibCents = p.vibrato + p.modWheel * 30.0f;
    const float gl = std::sqrt (0.5f * (1.0f - pan)), gr = std::sqrt (0.5f * (1.0f + pan));
    const float dcCoef = 1.0f - (float) (twoPi * 12.0 / sr);

    for (int i = 0; i < num; ++i)
    {
        pitch += (targetPitch - pitch) * glideCoef;
        stepSmoothed (p);
        advance (phLfo, p.lfoRate / sr);
        const float lfo = (float) std::sin (twoPi * phLfo);

        // Slow, independent drift per oscillator (analog character).
        if (driftCounter-- <= 0)
        {
            driftCounter = 2048;
            for (auto& t : driftTarget) t = (rnd.nextFloat() * 2.0f - 1.0f) * 5.0f * driftAmt;
        }
        for (int o = 0; o < 3; ++o) drift[(size_t) o] += (driftTarget[(size_t) o] - drift[(size_t) o]) * 0.0004f;

        const double basePitch = pitch + p.bendSemis + vibCents * lfo / 100.0;
        std::array<double, 3> f {};
        for (int o = 0; o < 3; ++o)
        {
            const auto& op = p.osc[(size_t) o];
            const double m = basePitch + (op.octave - 2) * 12.0 + op.tune + drift[(size_t) o] / 100.0;
            f[(size_t) o] = 440.0 * std::exp2 ((m - 69.0) / 12.0) / sr;
        }

        float outL = 0.0f, outR = 0.0f;
        auto mix = [&] (int o, int k, float v)
        {
            if (stereoPath) { outL += v * uniGl[(size_t) o][(size_t) k]; outR += v * uniGr[(size_t) o][(size_t) k]; }
            else outL += v;
        };

        // Osc 3 first (it is the FM source for osc 1).
        std::array<float, maxUnison> s3 {};
        for (int k = 0; k < uni[2]; ++k)
        {
            auto& ph3 = ph[2][(size_t) k];
            const double dt = juce::jmin (nyq, f[2] * uniRatio[2][(size_t) k]);
            s3[(size_t) k] = oscSample (p.osc[2].wave, ph3, dt, p.osc[2].shape);
            mix (2, k, sm.level[2] * s3[(size_t) k] * uniNorm[2]);
            advance (ph3, dt);
        }

        // Osc 1 (remember where each copy starts a new cycle, for sync).
        std::array<bool, maxUnison> wrapped {};
        std::array<double, maxUnison> wrapFrac {};
        for (int k = 0; k < uni[0]; ++k)
        {
            auto& ph1 = ph[0][(size_t) k];
            const double dt = juce::jmin (nyq, f[0] * uniRatio[0][(size_t) k]);
            double t1 = ph1;
            if (sm.fm > 0.0001f) t1 = wrap (ph1 + sm.fm * 0.5 * s3[(size_t) juce::jmin (k, uni[2] - 1)]);   // osc 3 bends osc 1's phase (FM)
            mix (0, k, sm.level[0] * oscSample (p.osc[0].wave, t1, dt, p.osc[0].shape) * uniNorm[0]);
            const double before = ph1;
            advance (ph1, dt);
            wrapped[(size_t) k] = ph1 < before;
            wrapFrac[(size_t) k] = dt > 0.0 ? ph1 / dt : 0.0;
        }

        // Osc 2 (hard sync: restarts when osc 1 starts a new cycle).
        for (int k = 0; k < uni[1]; ++k)
        {
            auto& ph2 = ph[1][(size_t) k];
            const double dt = juce::jmin (nyq, f[1] * uniRatio[1][(size_t) k]);
            mix (1, k, sm.level[1] * oscSample (p.osc[1].wave, ph2, dt, p.osc[1].shape) * uniNorm[1]);
            const int j = juce::jmin (k, uni[0] - 1);
            if (p.sync && wrapped[(size_t) j]) ph2 = wrapFrac[(size_t) j] * dt;
            else advance (ph2, dt);
        }

        // Sub (always centred).
        if (sm.sub > 0.0001f)
        {
            const float sv = sm.sub * (phSub < 0.5 ? 0.9f : -0.9f);
            if (stereoPath) { outL += sv * 0.707f; outR += sv * 0.707f; } else outL += sv;
        }
        advance (phSub, f[0] * (p.subOct == 0 ? 0.5 : 0.25) / std::exp2 ((p.osc[0].octave - 2) + p.osc[0].tune / 12.0));

        if (sm.noise > 0.0001f)
        {
            const float w = rnd.nextFloat() * 2.0f - 1.0f;
            noiseLp += 0.35f * (w - noiseLp);
            const float nz = sm.noise * 0.7f * (0.6f * w + 0.8f * noiseLp);
            outL += stereoPath ? nz * 0.707f : nz;
            if (stereoPath) outR += nz * 0.707f;
        }

        // Filter, with cutoff moved by envelope, keyboard, LFO and velocity.
        const float fe = fenv.next();
        if (coefCounter-- <= 0)
        {
            coefCounter = 4;
            const float oct = p.filterEnv * fe * 7.0f + p.keyTrack * (float) (pitch - 60.0) / 12.0f
                            + p.lfoFilter * lfo * 2.0f + p.velSens * (vel - 0.7f) * 1.5f;
            const float fc = juce::jlimit (16.0f, 22000.0f, p.cutoff * std::exp2 (oct));
            // fc follows p.cutoff with no smoothing on purpose (raw, slightly "dirty" sweeps).
            filterL.setParams (fc, sm.reso, sm.drive, ! analogChar);
            if (stereoPath) filterR.setParams (fc, sm.reso, sm.drive, ! analogChar);
        }
        const float a = amp.next() * velGain * 0.8f;
        float yl, yr;
        if (stereoPath)
        {
            yl = filterL.process (outL * 0.55f) * a;
            yr = filterR.process (outR * 0.55f) * a;
        }
        else
        {
            const float y = filterL.process (outL * 0.55f) * a;
            yl = y * gl * 1.414f; yr = y * gr * 1.414f;
        }
        // DC blocker (pulse widths and sync can leave a small offset).
        const float ol = yl - dcInL + dcCoef * dcL; dcInL = yl; dcL = ol;
        const float orr = yr - dcInR + dcCoef * dcR; dcInR = yr; dcR = orr;
        left[i] += ol;
        right[i] += orr;

        if (! amp.active()) { active = false; note = -1; break; }
    }
}

//==============================================================================
void Synth::prepare (double sampleRate)
{
    for (auto& v : voices) v.prepare (sampleRate);
    reset();
}

void Synth::reset()
{
    for (auto& v : voices) v.kill();
    stackSize = 0;
}

void Synth::noteOn (int n, float velocity)
{
    if (mono)
    {
        // Remember the note (last one wins) so releasing it goes back to the one still held.
        for (int i = 0; i < stackSize; ++i)
            if (stack[(size_t) i] == n) { for (int j = i; j < stackSize - 1; ++j) { stack[(size_t) j] = stack[(size_t) j + 1]; stackVel[(size_t) j] = stackVel[(size_t) j + 1]; } --stackSize; break; }
        if (stackSize >= (int) stack.size()) { for (int j = 0; j < stackSize - 1; ++j) { stack[(size_t) j] = stack[(size_t) j + 1]; stackVel[(size_t) j] = stackVel[(size_t) j + 1]; } --stackSize; }
        stack[(size_t) stackSize] = n; stackVel[(size_t) stackSize] = velocity; ++stackSize;

        auto& v = voices[0];
        const bool overlapping = v.active && v.held;
        v.start (n, velocity, legato && overlapping, ! legato || overlapping, params, rnd);
        return;
    }

    Voice* target = nullptr;
    for (auto& v : voices) if (v.active && v.note == n) { target = &v; break; }
    if (target == nullptr) for (auto& v : voices) if (! v.active) { target = &v; break; }
    if (target == nullptr)
    {
        for (auto& v : voices) if (! v.held && (target == nullptr || v.age < target->age)) target = &v;
        if (target == nullptr) for (auto& v : voices) if (target == nullptr || v.age < target->age) target = &v;
    }
    target->age = ++counter;
    target->start (n, velocity, false, false, params, rnd);
}

void Synth::noteOff (int n)
{
    if (mono)
    {
        int idx = -1;
        for (int i = 0; i < stackSize; ++i) if (stack[(size_t) i] == n) idx = i;
        if (idx < 0) return;
        const bool wasTop = idx == stackSize - 1;
        for (int j = idx; j < stackSize - 1; ++j) { stack[(size_t) j] = stack[(size_t) j + 1]; stackVel[(size_t) j] = stackVel[(size_t) j + 1]; }
        --stackSize;
        auto& v = voices[0];
        if (! wasTop || ! v.active) return;
        if (stackSize > 0) v.start (stack[(size_t) stackSize - 1], stackVel[(size_t) stackSize - 1], legato, true, params, rnd);
        else v.release();
        return;
    }
    for (auto& v : voices) if (v.active && v.held && v.note == n) v.release();
}

void Synth::allNotesOff()
{
    stackSize = 0;
    for (auto& v : voices) if (v.active) v.release();
}

void Synth::render (float* l, float* r, int num)
{
    if (mono) voices[0].render (l, r, num, params);
    else for (auto& v : voices) v.render (l, r, num, params);
}

//==============================================================================
void Effects::prepare (double sampleRate, int maxBlock)
{
    sr = sampleRate;
    juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, maxBlock), 2 };
    chorus.prepare (spec);
    chorus.setCentreDelay (7.0f);
    chorus.setFeedback (0.0f);
    chorus.setRate (0.45f);
    reverb.setSampleRate (sr);
    tapeL.assign ((size_t) (sr * 0.03) + 4, 0.0f);
    tapeR.assign (tapeL.size(), 0.0f);
    dlyL.assign ((size_t) (sr * 3.0) + 4, 0.0f);
    dlyR.assign (dlyL.size(), 0.0f);
    volume.reset (sr, 0.05);
    delayTime.reset (sr, 0.2);
    tapeAmt.reset (sr, 0.03);
    delayAmt.reset (sr, 0.03);
    delayIn.reset (sr, 0.03);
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
    tapeAmt.setCurrentAndTargetValue (0.0f);
    delayAmt.setCurrentAndTargetValue (0.0f);
    delayIn.setCurrentAndTargetValue (0.0f);
    tapeOn = false; delayHold = 0.0f; delayTail = 0.0f;
}

void Effects::process (juce::AudioBuffer<float>& buf, int num, const FxParams& p, double bpm)
{
    auto* L = buf.getWritePointer (0);
    auto* R = buf.getWritePointer (1);

    // 1. Chorus (one knob: more = wetter and deeper)
    if (p.chorus > 0.001f)
    {
        chorus.setDepth (0.2f + 0.45f * p.chorus);
        chorus.setMix (0.15f + 0.4f * p.chorus);
        juce::dsp::AudioBlock<float> block (buf);
        auto sub = block.getSubBlock (0, (size_t) num);
        chorus.process (juce::dsp::ProcessContextReplacing<float> (sub));
    }

    // 2. Tape: warm saturation, a little wow & flutter and a softer top.
    //    The TAPE knob glides (no zipper noise) and the effect cross-fades in and out
    //    instead of switching on/off at zero (no click).
    tapeAmt.setTargetValue (p.tape);
    if (p.tape > 0.001f || tapeAmt.getCurrentValue() > 0.0005f)
    {
        if (! tapeOn)
        {
            std::fill (tapeL.begin(), tapeL.end(), 0.0f); std::fill (tapeR.begin(), tapeR.end(), 0.0f);
            toneL = toneR = 0.0f;
            tapeOn = true;
        }
        const int size = (int) tapeL.size();
        for (int i = 0; i < num; ++i)
        {
            const float amt = tapeAmt.getNextValue();
            if (i == 0 || tapeAmt.isSmoothing())
            {
                tDrive = 1.0f + amt * 3.5f;
                tNorm = 1.0f / std::tanh (tDrive);
                const double toneHz = 2000.0 * std::pow (10.0, 1.0 - 0.3 * amt);
                tToneA = 1.0f - (float) std::exp (-twoPi * juce::jmin (toneHz, 0.45 * sr) / sr);
                tWet = juce::jmin (1.0f, amt * 20.0f);              // full tape from 5 % up
            }
            const float wow = amt * 0.6f;
            const float dryL = L[i], dryR = R[i];
            tapeL[(size_t) tapePos] = dryL;
            tapeR[(size_t) tapePos] = dryR;
            advance (wowPh, 0.55 / sr); advance (flutPh, 6.3 / sr);
            const double d = (4.0 + wow * (1.6 * std::sin (twoPi * wowPh) + 0.22 * std::sin (twoPi * flutPh))) * 0.001 * sr;
            double rp = tapePos - d; while (rp < 0) rp += size;
            const int i0 = (int) rp; const float fr = (float) (rp - i0); const int i1 = (i0 + 1) % size;
            float l = tapeL[(size_t) i0] + fr * (tapeL[(size_t) i1] - tapeL[(size_t) i0]);
            float r = tapeR[(size_t) i0] + fr * (tapeR[(size_t) i1] - tapeR[(size_t) i0]);
            l = std::tanh (tDrive * l) * tNorm; r = std::tanh (tDrive * r) * tNorm;
            toneL += tToneA * (l - toneL); toneR += tToneA * (r - toneR);
            L[i] = dryL + tWet * (toneL - dryL);
            R[i] = dryR + tWet * (toneR - dryR);
            if (++tapePos >= size) tapePos = 0;
        }
    }
    else
    {
        tapeOn = false;
        tapeAmt.setCurrentAndTargetValue (0.0f);
    }

    // 3. Ping-pong delay synced to the song tempo.
    //    The DELAY knob glides. Turning it to zero stops feeding the delay but lets the
    //    echoes that are already sounding ring out naturally (no cut, no click).
    const double dTime = juce::jlimit (0.02, 2.9, 60.0 / juce::jmax (30.0, bpm) * delayDivisionBeats (p.delayDiv));
    const bool delayWanted = p.delay > 0.001f;
    if (delayWanted) delayHold = p.delay;
    delayAmt.setTargetValue (delayHold);
    delayIn.setTargetValue (delayWanted ? 1.0f : 0.0f);
    if (delayWanted || delayIn.isSmoothing() || delayIn.getCurrentValue() > 0.0f || delayTail > 1.0e-5f)
    {
        const int size = (int) dlyL.size();
        delayTime.setTargetValue ((float) dTime);
        const float a = 1.0f - (float) std::exp (-twoPi * 4500.0 / sr);
        float peak = 0.0f;
        for (int i = 0; i < num; ++i)
        {
            const float amt = delayAmt.getNextValue(), in = delayIn.getNextValue();
            const float fb = 0.25f + 0.4f * amt, mix = 0.15f + 0.4f * amt;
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
        // While still fed, keep running; once unfed, stop when the last echo has died away.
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
    if (p.reverb > 0.001f)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.55f + 0.4f * p.reverb;
        rp.damping = 0.4f;
        rp.wetLevel = p.reverb * 0.55f;
        rp.dryLevel = 1.0f - 0.35f * p.reverb;
        rp.width = 1.0f;
        reverb.setParameters (rp);
        reverb.processStereo (L, R, num);
    }

    // 5. Volume and a gentle safety limiter (untouched below -2 dB, never past 0 dB).
    volume.setTargetValue (juce::Decibels::decibelsToGain (p.volumeDb));
    auto soft = [] (float x)
    {
        const float a = std::abs (x);
        if (a <= 0.8f) return x;
        return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
    };
    for (int i = 0; i < num; ++i)
    {
        const float v = volume.getNextValue();
        L[i] = soft (L[i] * v);
        R[i] = soft (R[i] * v);
    }
}
}
