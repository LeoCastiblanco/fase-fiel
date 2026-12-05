#pragma once

#include <vector>
#include <atomic>
#include <functional>

/** The alignment engine: no plugin code here, just audio in / audio out, so it can be tested.

    1. Features: every 5 ms, the energy of 28 frequency bands (plus how fast they rise,
       which marks the start of syllables and consonants), normalised so that a louder or
       brighter take still matches.
    2. Dynamic time warping (DTW) finds, for every moment of the guide, the moment of the
       dub that sounds the same.
    3. That path is smoothed (FLEXIBILIDAD), scaled (FUERZA) and used to time-stretch the
       dub with WSOLA, which moves audio in time without changing its pitch.
*/
namespace AlignEngine
{
    struct Settings
    {
        float strength    = 1.0f;  // 0 = untouched, 1 = fully aligned to the guide
        float flexibility = 0.6f;  // 0 = only broad moves, 1 = follows every little detail
        double maxShiftSeconds = 0.75; // how far a word may be moved
    };

    /** For each 5 ms step of the guide: which position of the dub (in steps) sounds the same. */
    struct Path
    {
        std::vector<float> dubStepForGuideStep;
        int hop = 0;           // samples per step
        double sampleRate = 0.0;
        bool isValid() const noexcept { return hop > 0 && ! dubStepForGuideStep.empty(); }
    };

    using CancelFlag = std::atomic<bool>;

    int hopFor (double sampleRate) noexcept;

    /** Analyses both takes and finds the alignment path. Returns an empty path if cancelled. */
    Path findPath (const float* guide, int guideLength, const float* dub, int dubLength,
                   double sampleRate, double maxShiftSeconds, const CancelFlag* cancel = nullptr);

    /** Turns the raw path into a smooth time map: for every output sample (guide time), the
        dub position to play, in samples. One value per step; use mapAt() to interpolate. */
    std::vector<double> buildTimeMap (const Path&, const Settings&);

    double mapAt (const std::vector<double>& mapPerStep, int hop, double outputSample) noexcept;

    /** Plays the dub following the time map, without changing pitch (WSOLA). */
    std::vector<float> render (const float* dub, int dubLength, const std::vector<double>& mapPerStep,
                               int hop, int outputLength, double sampleRate,
                               const CancelFlag* cancel = nullptr);

    /** Everything in one call (used by the tests). */
    std::vector<float> align (const float* guide, int guideLength, const float* dub, int dubLength,
                              double sampleRate, const Settings&);
}
