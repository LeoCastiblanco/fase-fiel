#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>
#include <vector>
#include "LevelEngine.h"

/** LACH Mirror: makes doubles of a take that sound like you sang (or played) it again,
    not like a chorus.

    Voice: the take is taken apart with the WORLD vocoder (pitch, the shape of the voice and
    its air/noise), changed a little in every syllable (timing, tuning, vibrato, level, formant)
    and put back together. The air is made new, never copied, so the doubles don't phase
    with each other or with the original.

    Guitar: chords have no single pitch, so the take is moved in time syllable by syllable
    (WSOLA, pitch kept) with a very slow tape-like tuning drift.

    Both doubles of a pair follow the same "performance plan" and stay within a few ms of
    each other, so neither side sounds louder or earlier than the other. */
namespace MirrorEngine
{
    using CancelFlag = std::atomic<bool>;

    /** The take taken apart (voice). Spectra are stored compressed (mel cepstrum) to keep
        memory small: about 6 MB per minute. */
    struct Model
    {
        double sampleRate = 0.0;
        int hop = 0, fftSize = 0, spDims = 0, apDims = 0, frames = 0;
        std::vector<float> f0;      // Hz per frame (0 = no pitch)
        std::vector<float> sp, ap;  // coded, frames * dims
        std::vector<std::uint8_t> has; // 1 where the frame was analysed (0 = silence, not stored)

        bool isValid() const noexcept { return frames > 0 && (int) f0.size() == frames && hop > 0; }
    };

    /** Takes the voice apart. Only the parts with sound are analysed, on several threads. */
    Model analyse (const float* mono, juce::int64 length, double sampleRate, int hop,
                   const std::vector<std::uint8_t>& kind, CancelFlag* cancel = nullptr,
                   std::atomic<double>* progress = nullptr);

    struct Settings
    {
        float timingMs   = 20.0f;   // TIMING: how far each syllable lands from the original
        float pitchCents = 9.0f;    // AFINACIÓN: tuning difference per note
        float vibrato    = 0.25f;   // VIBRATO: how much the vibrato depth changes (0..0.5)
        float levelDb    = 1.5f;    // NIVEL: level change per syllable
        float formant    = 0.012f;  // FORMANTE: voice shape shift (0.012 = 1.2 %)
        bool guitar      = false;   // FUENTE: GUITARRA
        int voices       = 2;       // DOBLES: 1, 2 or 4
        int seed         = 1;       // NUEVA TOMA changes it

        bool sameAs (const Settings& o) const noexcept;
    };

    struct Result
    {
        std::vector<float> left, right;       // the doubles, same length and timeline as the take
        std::vector<float> srcLeft, srcRight; // per frame: which frame of the take it sings
        int hop = 0;
        bool isValid() const noexcept { return hop > 0 && ! left.empty() && left.size() == right.size(); }
    };

    /** Makes the doubles. 'mono' is the take (used for guitar), 'model' the voice analysis. */
    Result render (const float* mono, juce::int64 length, const Model& model,
                   const LevelEngine::Analysis& analysis, const Settings&,
                   CancelFlag* cancel = nullptr, std::atomic<double>* progress = nullptr);

    /** Linear interpolation of a per-frame value at an output sample. */
    inline float frameValueAt (const std::vector<float>& perFrame, int hop, juce::int64 sample) noexcept
    {
        const int n = (int) perFrame.size();
        if (n == 0 || hop <= 0) return 0.0f;
        const double pos = (double) sample / hop;
        const int i = (int) pos;
        if (i >= n - 1) return perFrame.back();
        const float t = (float) (pos - i);
        return perFrame[(size_t) i] + t * (perFrame[(size_t) i + 1] - perFrame[(size_t) i]);
    }
}
