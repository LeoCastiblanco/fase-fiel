#include "DrumSlot.h"

//==============================================================================
void Biquad::setLowpass (double sampleRate, double freq, double q) noexcept
{
    const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, sampleRate * 0.45, freq) / sampleRate;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = (float) (((1.0 - cw) * 0.5) / a0);
    b1 = (float) ((1.0 - cw) / a0);
    b2 = b0;
    a1 = (float) ((-2.0 * cw) / a0);
    a2 = (float) ((1.0 - alpha) / a0);
}

void Biquad::setHighpass (double sampleRate, double freq, double q) noexcept
{
    const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, sampleRate * 0.45, freq) / sampleRate;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = (float) (((1.0 + cw) * 0.5) / a0);
    b1 = (float) (-(1.0 + cw) / a0);
    b2 = b0;
    a1 = (float) ((-2.0 * cw) / a0);
    a2 = (float) ((1.0 - alpha) / a0);
}

void Biquad::setBandpass (double sampleRate, double freq, double q) noexcept
{
    const double w0 = juce::MathConstants<double>::twoPi * juce::jlimit (10.0, sampleRate * 0.45, freq) / sampleRate;
    const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
    const double a0 = 1.0 + alpha;
    b0 = (float) (alpha / a0);
    b1 = 0.0f;
    b2 = (float) (-alpha / a0);
    a1 = (float) ((-2.0 * cw) / a0);
    a2 = (float) ((1.0 - alpha) / a0);
}

//==============================================================================
namespace
{
    // Timing of the alignment window (milliseconds).
    constexpr double kSearchBeforeMs = 20.0; // how far before the detection we look for the true start
    constexpr double kSearchAfterMs  = 2.0;  // how far after the detection
    constexpr double kMatchMs        = 10.0; // length of waveform compared
    constexpr double kMarginMs       = 3.0;  // room for the negative manual offset
    constexpr double kFadeMs         = 4.0;  // fade when a hit cuts the previous one

    int msToSamples (double ms, double sr) { return juce::roundToInt (ms * 0.001 * sr); }
}

int DrumSlot::latencyFor (double sampleRate) noexcept
{
    return msToSamples (kSearchBeforeMs, sampleRate) + msToSamples (kSearchAfterMs, sampleRate)
         + msToSamples (kMatchMs, sampleRate) + msToSamples (kMarginMs, sampleRate);
}

DrumSlot::DrumSlot (Kind k) : kind (k)
{
    if (kind == Kind::snare)
    {
        settings.focusHz = 220.0f;
        settings.holdMs  = 50.0f;
    }
}

void DrumSlot::prepare (double sampleRate)
{
    sr = sampleRate;
    searchBefore = msToSamples (kSearchBeforeMs, sr);
    searchAfter  = msToSamples (kSearchAfterMs, sr);
    matchLength  = juce::jmax (16, msToSamples (kMatchMs, sr));
    latency      = latencyFor (sr);
    fadeLength   = juce::jmax (1, msToSamples (kFadeMs, sr));

    int size = 1;
    while (size < (latency + matchLength) * 2 + 64)
        size <<= 1;
    ring.assign ((size_t) size, 0.0f);
    ringMask = size - 1;

    envRelease  = (float) std::exp (-1.0 / (0.04 * sr)); // ~40 ms release
    envHold     = msToSamples (12.0, sr);                 // longer than half a cycle at 42 Hz
    riseWindow  = juce::jmax (1, msToSamples (6.0, sr));
    energyCoef  = (float) std::exp (-1.0 / (0.03 * sr));
    weightSpeed = (float) (1.0 - std::exp (-1.0 / (0.02 * sr)));
    settleTime  = msToSamples (40.0, sr);
    {
        int es = 1;
        while (es <= riseWindow + 1) es <<= 1;
        envRing.assign ((size_t) es, 0.0f);
        envMask = es - 1;
    }

    const auto lags = (size_t) (searchBefore + searchAfter + 3);
    scratchAttack.assign ((size_t) matchLength, 0.0f);
    scratchDot.assign (lags, 0.0f);
    scratchEnergy.assign (lags, 0.0f);

    lastFocus = lastLowCut = -1.0f;
    updateFilters();
    reset();
}

void DrumSlot::reset()
{
    std::fill (ring.begin(), ring.end(), 0.0f);
    for (auto& f : filters) f.reset();
    envelope = 0.0f;
    envHoldLeft = 0;
    std::fill (envRing.begin(), envRing.end(), 0.0f);
    energyRaw = energyRes = 0.0f;
    cleanWeight = 1.0f;
    lastHitTime = -1000000;
    for (auto& p : pending) p.active = false;
    for (auto& v : voices)  v.active = false;
    for (auto& m : models)  m.active = false;
}

void DrumSlot::setSample (juce::AudioBuffer<float>&& newSample, const juce::String& name)
{
    auto incoming = std::make_unique<juce::AudioBuffer<float>> (std::move (newSample));

    // Does the sample stop while still loud (no fade-out)? Then the detector's
    // copy of it is faded out gently, see modelValue().
    bool abrupt = false;
    if (const int len = incoming->getNumSamples(); len > 0)
    {
        const float peak = incoming->getMagnitude (0, len);
        const int tail = juce::jmin (len, juce::jmax (1, (int) (0.002 * sr)));
        abrupt = incoming->getMagnitude (len - tail, tail) > 0.01f * peak;
    }

    {
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        std::swap (sample, incoming);
        sampleName = name;
        sampleEndsAbruptly = abrupt;
        ++sampleGeneration;
    }
    // 'incoming' now holds the old sample and is freed here, outside the lock.
}

juce::String DrumSlot::getSampleName() const
{
    const juce::SpinLock::ScopedLockType sl (const_cast<juce::SpinLock&> (sampleLock));
    return sampleName;
}

std::vector<DrumSlot::HitInfo> DrumSlot::takeHitLog()
{
    const juce::SpinLock::ScopedLockType sl (logLock);
    auto out = std::move (hitLog);
    hitLog.clear();
    return out;
}

//==============================================================================
void DrumSlot::updateFilters()
{
    if (juce::exactlyEqual (settings.focusHz, lastFocus) && juce::exactlyEqual (settings.lowCutHz, lastLowCut))
        return;

    lastFocus = settings.focusHz;
    lastLowCut = settings.lowCutHz;

    for (auto* bank : { &filters, &analysisFilters })
        for (auto& f : *bank)
        {
            if (kind == Kind::kick) f.setLowpass  (sr, settings.focusHz, 0.707);
            else                    f.setBandpass (sr, settings.focusHz, 0.9);
        }

    // Kick: HIGH CUT is a single 12 dB/oct stage, so the attack (which starts higher
    // in pitch) still reaches the detector quickly. The second stage is the LOW CUT
    // (kept at least an octave under the HIGH CUT). The sample's attack goes through
    // the very same filters, so the alignment stays exact whatever the settings.
    if (kind == Kind::kick)
    {
        const double lowCut = juce::jmin ((double) settings.lowCutHz, settings.focusHz * 0.5);
        for (auto* bank : { &filters, &analysisFilters })
        {
            auto& second = (*bank)[1];
            if (lowCut <= 20.5)
            {
                second.b0 = 1.0f; second.b1 = second.b2 = second.a1 = second.a2 = 0.0f; // off
            }
            else
            {
                second.setHighpass (sr, lowCut, 0.707);
            }
        }
    }
}

float DrumSlot::filterSample (float x) noexcept
{
    return filters[1].process (filters[0].process (x));
}

//==============================================================================
void DrumSlot::process (const float* monoIn, float* outL, float* outR, int numSamples, juce::int64 blockStart,
                        juce::uint8* hitMarks, juce::uint8 markBit, float* detectorOut) noexcept
{
    updateFilters();

    const juce::SpinLock::ScopedTryLockType tl (sampleLock);
    const juce::AudioBuffer<float>* smp = (tl.isLocked() && sample != nullptr && sample->getNumSamples() > 0)
                                              ? sample.get() : nullptr;

    if (tl.isLocked() && seenGeneration != sampleGeneration)
    {
        seenGeneration = sampleGeneration;
        for (auto& v : voices) v.active = false;
        for (auto& m : models) m.active = false;
    }

    const float thr      = juce::Decibels::decibelsToGain (settings.thresholdDb);
    const auto  hold     = (juce::int64) msToSamples (settings.holdMs, sr);
    const auto  analysisDelay = (juce::int64) (searchAfter + matchLength);

    const int smpLen = smp != nullptr ? smp->getNumSamples() : 0;
    const float* sL = smp != nullptr ? smp->getReadPointer (0) : nullptr;
    const float* sR = smp != nullptr ? smp->getReadPointer (smp->getNumChannels() > 1 ? 1 : 0) : nullptr;

    for (int i = 0; i < numSamples; ++i)
    {
        const juce::int64 t = blockStart + i;

        // 1. Focus filter + envelope follower. The envelope holds its peak for a
        //    few ms so the low cycles of a kick don't make it ripple.
        float f = filterSample (monoIn[i]);
        if (smp != nullptr)
        {
            float mval = 0.0f;
            for (auto& m : models)
                if (m.active)
                    mval += modelValue (m, t, *smp);

            // Check that removing the old tails really helps. If your sample's tail is
            // different from the original's, the cleaning is turned down automatically.
            // (Not updated right after a hit, so the new hit doesn't confuse the check.)
            const float res = f - mval;
            energyRaw = energyCoef * energyRaw + (1.0f - energyCoef) * f * f;
            energyRes = energyCoef * energyRes + (1.0f - energyCoef) * res * res;
            if (t - lastHitTime > settleTime)
            {
                const float q = energyRes / (energyRaw + 1.0e-12f);
                const float target = q < 0.5f ? 1.0f : (q > 1.0f ? 0.0f : 2.0f * (1.0f - q));
                cleanWeight += (target - cleanWeight) * weightSpeed;
            }
            f -= cleanWeight * mval;
        }
        ring[(size_t) (t & ringMask)] = f;

        const float a = std::abs (f);
        if (a >= envelope)        { envelope = a; envHoldLeft = envHold; }
        else if (envHoldLeft > 0) { --envHoldLeft; }
        else                      { envelope = juce::jmax (a, envelope * envRelease); }

        const float past = envRing[(size_t) ((t - riseWindow) & envMask)];
        envRing[(size_t) (t & envMask)] = envelope;
        if (detectorOut != nullptr)
            detectorOut[i] = juce::jmax (detectorOut[i], envelope);

        // 2. Detection: a hit is a fast rise of the envelope (+3.5 dB within a few ms)
        //    that goes above the threshold, at least 'hold' after the previous hit.
        //    This also catches a new hit while the previous one is still ringing.
        //    The rise must also be big in absolute terms, so slow drifts never count.
        if (settings.enabled && envelope > thr && envelope > past * 1.5f && envelope - past > 0.5f * thr
            && t - lastHitTime >= hold)
        {
            lastHitTime = t;
            for (auto& p : pending)
                if (! p.active) { p.active = true; p.detectTime = t; break; }
        }

        // 3. Alignment, once enough audio after the hit is available.
        for (auto& p : pending)
            if (p.active && t >= p.detectTime + analysisDelay)
            {
                p.active = false;
                analyse (p.detectTime, t, smp);
            }

        // 4. Play the voices.
        if (smp != nullptr)
        {
            for (auto& v : voices)
            {
                if (! v.active || t < v.startTime)
                    continue;

                if (t == v.startTime && hitMarks != nullptr)
                    hitMarks[i] |= markBit;

                const double pos = (double) (t - v.startTime) - v.frac;
                const auto idx = (int) std::floor (pos);
                const float mu = (float) (pos - idx);

                if (idx >= smpLen - 1) { v.active = false; continue; }

                const float l0 = idx >= 0 ? sL[idx] : 0.0f, l1 = sL[idx + 1];
                const float r0 = idx >= 0 ? sR[idx] : 0.0f, r1 = sR[idx + 1];

                float g = v.gain;
                if (t >= v.fadeStart)
                {
                    const auto into = t - v.fadeStart;
                    if (into >= fadeLength) { v.active = false; continue; }
                    g *= 1.0f - (float) into / (float) fadeLength;
                }

                outL[i] += g * (l0 + mu * (l1 - l0));
                outR[i] += g * (r0 + mu * (r1 - r0));
            }
        }
    }
}

//==============================================================================
void DrumSlot::analyse (juce::int64 detectTime, juce::int64 now, const juce::AudioBuffer<float>* smp) noexcept
{
    const juce::int64 lo = detectTime - searchBefore;
    const int numLags = searchBefore + searchAfter + 1;
    const auto at = [this] (juce::int64 time) { return ring[(size_t) (time & ringMask)]; };

    double bestPos = (double) detectTime; // fallback: the detection point
    float  match = 0.0f, fittedAmp = 0.0f;
    int    polarity = 1;

    // --- Prepare the filtered attack of the replacement sample.
    double attackEnergy = 0.0;
    float samplePeak = 0.0f;
    if (smp != nullptr)
    {
        for (auto& af : analysisFilters) af.reset();
        const int n = juce::jmin (matchLength, smp->getNumSamples());
        const float* l = smp->getReadPointer (0);
        const float* r = smp->getReadPointer (smp->getNumChannels() > 1 ? 1 : 0);
        for (int k = 0; k < matchLength; ++k)
        {
            const float x = k < n ? 0.5f * (l[k] + r[k]) : 0.0f;
            const float y = analysisFilters[1].process (analysisFilters[0].process (x));
            scratchAttack[(size_t) k] = y;
            attackEnergy += (double) y * y;
            samplePeak = juce::jmax (samplePeak, std::abs (y));
        }
    }

    if (attackEnergy > 1.0e-12)
    {
        // --- Coarse search (decimated at high sample rates), then fine search.
        const int step = juce::jmax (1, juce::roundToInt (sr / 48000.0));

        auto evalLag = [&] (int lag, int stride, double& dot, double& energy)
        {
            dot = 0.0; energy = 0.0;
            const juce::int64 base = lo + lag;
            for (int k = 0; k < matchLength; k += stride)
            {
                const double x = at (base + k);
                dot    += x * scratchAttack[(size_t) k];
                energy += x * x;
            }
        };

        double maxEnergy = 0.0;
        for (int lag = 0; lag < numLags; lag += step)
        {
            double d, e;
            evalLag (lag, step, d, e);
            scratchDot[(size_t) lag] = (float) d;
            scratchEnergy[(size_t) lag] = (float) e;
            maxEnergy = juce::jmax (maxEnergy, e);
        }

        // Normalised match, with an energy floor so quiet pre-hit noise can't win.
        const double floorE = juce::jmax (1.0e-12, 0.3 * maxEnergy);
        auto score = [&] (double d, double e, double attackE)
        {
            return d / std::sqrt (attackE * juce::jmax (e, floorE));
        };

        double attackEnergyCoarse = 0.0;
        for (int k = 0; k < matchLength; k += step)
            attackEnergyCoarse += (double) scratchAttack[(size_t) k] * scratchAttack[(size_t) k];

        int bestLag = 0;
        double bestScore = -1.0e9;
        for (int lag = 0; lag < numLags; lag += step)
        {
            double s = score (scratchDot[(size_t) lag], scratchEnergy[(size_t) lag], attackEnergyCoarse);
            if (settings.autoPolarity) s = std::abs (s);
            if (s > bestScore) { bestScore = s; bestLag = lag; }
        }

        // Polarity decided on the coarse winner.
        if (settings.autoPolarity
            && score (scratchDot[(size_t) bestLag], scratchEnergy[(size_t) bestLag], attackEnergyCoarse) < 0.0)
            polarity = -1;

        // Fine search around the coarse winner at full resolution.
        auto fineScore = [&] (int lag)
        {
            if (lag < 0 || lag >= numLags) return -1.0e9;
            double d, e;
            evalLag (lag, 1, d, e);
            return polarity * score (d, e, attackEnergy);
        };

        int fineBest = bestLag;
        double fineBestScore = fineScore (bestLag);
        for (int lag = bestLag - step + 1; lag <= bestLag + step - 1; ++lag)
        {
            const double s = fineScore (lag);
            if (s > fineBestScore) { fineBestScore = s; fineBest = lag; }
        }

        // Sub-sample refinement (parabola through the three best points).
        double frac = 0.0;
        const double sm = fineScore (fineBest - 1), s0 = fineBestScore, sp = fineScore (fineBest + 1);
        if (sm > -1.0e8 && sp > -1.0e8)
        {
            const double denom = sm - 2.0 * s0 + sp;
            if (denom < -1.0e-12)
                frac = juce::jlimit (-0.5, 0.5, 0.5 * (sm - sp) / denom);
        }

        bestPos = (double) (lo + fineBest) + frac;
        match = (float) juce::jlimit (0.0, 1.0, fineBestScore);

        // Least-squares amplitude of the sample in the original, used to remove
        // this hit's tail from the detector while the next hits come in.
        double d, e;
        evalLag (fineBest, 1, d, e);
        fittedAmp = (float) (d / attackEnergy);
    }

    // --- Dynamics: compare the original hit's attack with the sample's attack, both seen
    //     through the same filter (and with earlier tails removed from the original).
    //     At 100 % the sample comes out exactly as loud as each original hit, so soft
    //     hits stay soft and crescendos stay crescendos. Lower values pull every hit
    //     toward the sample's full level.
    float peak = 0.0f;
    for (int k = 0; k < matchLength; ++k)
        peak = juce::jmax (peak, std::abs (at ((juce::int64) std::floor (bestPos) + k)));

    const float relDb = samplePeak > 1.0e-6f
                          ? juce::jlimit (-60.0f, 12.0f, juce::Decibels::gainToDecibels (peak / samplePeak, -100.0f))
                          : 0.0f;
    const float dynGain = juce::Decibels::decibelsToGain (settings.dynamics * relDb);
    const float gain = (float) polarity * dynGain * juce::Decibels::decibelsToGain (settings.levelDb);

    // --- Schedule the sample: input time p is heard at output time p + latency.
    double outStart = bestPos + settings.offsetMs * 0.001 * sr + latency;
    outStart = juce::jmax (outStart, (double) now + 1.0);

    if (smp != nullptr)
    {
        startVoice (outStart, gain);
        if (match > 0.5f)
            startModel (bestPos, fittedAmp, now, *smp);
    }

    hitFlag.store (true);

    if (keepLog)
    {
        const juce::SpinLock::ScopedTryLockType tl (logLock);
        if (tl.isLocked() && hitLog.size() < 4096)
            hitLog.push_back ({ bestPos, match, polarity, gain, (double) detectTime });
    }
}

void DrumSlot::startVoice (double outputStart, float gain) noexcept
{
    const auto startInt = (juce::int64) std::floor (outputStart);

    // A new hit cuts the previous one with a short fade, like a real drum.
    // The fade starts exactly when the new hit sounds.
    for (auto& v : voices)
        if (v.active && v.fadeStart > startInt)
            v.fadeStart = startInt;

    Voice* target = nullptr;
    for (auto& v : voices)
        if (! v.active) { target = &v; break; }

    if (target == nullptr)
    {
        target = &voices[0];
        for (auto& v : voices)
            if (v.startTime < target->startTime) target = &v;
    }

    target->active    = true;
    target->startTime = startInt;
    target->frac      = outputStart - (double) startInt;
    target->gain      = gain;
    target->fadeStart = std::numeric_limits<juce::int64>::max();
}

//==============================================================================
float DrumSlot::modelValue (Model& m, juce::int64 t, const juce::AudioBuffer<float>& smp) noexcept
{
    // We need g(t - pos) = (1 - frac) * g(k) + frac * g(k - 1), with k = t - startInt.
    const auto k = t - m.startInt;
    const int len = smp.getNumSamples();
    const float* l = smp.getReadPointer (0);
    const float* r = smp.getReadPointer (smp.getNumChannels() > 1 ? 1 : 0);

    while (m.nextIndex <= k)
    {
        const int n = m.nextIndex++;
        const float x = n < len ? 0.5f * (l[n] + r[n]) : 0.0f;
        m.g1 = m.g0;
        m.g0 = m.f[1].process (m.f[0].process (x));
    }

    if (k > len + (juce::int64) (0.05 * sr)) // sample finished and the filter has rung out
        m.active = false;

    // If the sample stops abruptly, the model fades out over its last part instead,
    // otherwise the cleaned signal would jump and look like a new hit.
    const auto fadeLen = juce::jmax<juce::int64> (1, juce::jmin<juce::int64> ((juce::int64) (0.25 * sr), len / 4));
    const float fade = sampleEndsAbruptly
                         ? (float) juce::jlimit<juce::int64> (0, fadeLen, (juce::int64) len - k) / (float) fadeLen
                         : 1.0f;

    return fade * m.amp * ((float) (1.0 - m.frac) * m.g0 + (float) m.frac * m.g1);
}

void DrumSlot::startModel (double pos, float amp, juce::int64 now, const juce::AudioBuffer<float>& smp) noexcept
{
    Model* target = nullptr;
    for (auto& m : models)
        if (! m.active) { target = &m; break; }
    if (target == nullptr)
    {
        target = &models[0];
        for (auto& m : models)
            if (m.startInt < target->startInt) target = &m;
    }

    auto& m = *target;
    m.active = true;
    m.startInt = (juce::int64) std::floor (pos);
    m.frac = pos - (double) m.startInt;
    m.amp = amp;
    m.nextIndex = 0;
    m.g0 = m.g1 = 0.0f;
    m.f = analysisFilters;
    for (auto& f : m.f) f.reset();

    // Catch up to the present: the hit started a little before 'now'. The part
    // already in the history buffer is corrected too, so the next analysis sees
    // a clean signal.
    for (juce::int64 t = m.startInt; t <= now; ++t)
        ring[(size_t) (t & ringMask)] -= cleanWeight * modelValue (m, t, smp);
}
