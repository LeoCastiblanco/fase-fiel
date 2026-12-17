#pragma once

#include <vector>
#include <atomic>
#include <functional>
#include <utility>
#include <cstdint>

/** The alignment engine: no plugin code here, just audio in / audio out, so it can be tested.

    1. Features: every 5 ms, the energy of 28 frequency bands (plus how fast they rise,
       which marks the start of syllables and consonants), normalised so that a louder or
       brighter take still matches.
    2. Syllable anchors: the start of each syllable (a jump in loudness after a dip) is found
       in both takes and paired up. This works even when the double sings another note
       (harmony), and the time map is built from these pairs: the double slides so each
       syllable starts with the guide, and speed changes go into the quiet gaps.
    3. Fallback when there are too few anchors: dynamic time warping (DTW) finds, for every
       moment of the guide, the moment of the dub that sounds the same. That path is smoothed (FLEXIBILIDAD), scaled (FUERZA), pinned at the start and end of
       every syllable with even speed in between (like warp markers), and used to time-stretch
       the dub without changing its pitch.
*/
namespace AlignEngine
{
    struct Settings
    {
        float strength    = 1.0f;  // 0 = untouched, 1 = fully aligned to the guide
        float flexibility = 0.6f;  // 0 = only broad moves, 1 = follows every little detail
        double maxShiftSeconds = 0.25; // how far the analysis looks for the matching word
        double maxMoveSeconds  = 0.12; // the most a double is ever moved (real doubles are never further off)
        bool smoothStretch = false;    // ESTIRADO: false = VOZ (grain method, sharpest consonants),
                                       // true = SUAVE (spectral, like Ableton's Complex Pro)
    };

    /** For each 5 ms step of the guide: which position of the dub (in steps) sounds the same. */
    struct Path
    {
        std::vector<float> dubStepForGuideStep;
        std::vector<float> dubLoudness;   // per dub step: 0 silence (or breath) .. 1 singing
        std::vector<uint8_t> dubAudible;  // per dub step: 0 silence, 1 air (breath, "s"), 2 voice
        std::vector<float> guideLoudness; // per guide step, like dubLoudness
        /** Syllable anchors: (guide step, dub step) of each syllable start heard in both takes. */
        std::vector<std::pair<float, float>> anchors;
        std::vector<uint8_t> dubQuiet;    // per dub step: 1 = quiet (30 dB under the loud parts)
        /** Every syllable start of the dub (in dub steps): where the warp markers go. */
        std::vector<float> dubOnsets;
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

    /** A piece moved by hand: everything between start and end (seconds of the take) plays
        'shift' seconds later (negative = earlier). */
    struct ManualMove { double start = 0.0, end = 0.0, shift = 0.0; };

    /** Applies the hand moves to a time map. Each move glides in and out over a short ramp
        just outside the piece, so there is no jump or click. */
    void applyMoves (std::vector<double>& mapPerStep, int hop, double sampleRate, const std::vector<ManualMove>& moves);

    /** A warp marker pinned by hand (like Ableton's warp markers): the moment 'dubSec' of the
        original take plays at 'outSec' of the song (both in seconds from the take's start). */
    struct WarpPin { double dubSec = 0.0, outSec = 0.0; };

    /** A warp marker as shown on screen: where it sits now, and whether it was set by hand. */
    struct WarpMarker { double dubSec = 0.0, outSec = 0.0; bool pinned = false; };

    /** The markers of a finished time map: one on every syllable start of the dub, plus the
        hand pins. Sorted by time. */
    std::vector<WarpMarker> warpMarkers (const std::vector<double>& mapPerStep, int hop, double sampleRate,
                                         const std::vector<double>& onsetDubSecs, const std::vector<WarpPin>& pins);

    /** Applies the hand pins: each pinned marker plays at its new time, and the audio
        between it and the markers on each side is stretched or squeezed evenly to fit
        (the markers next to it stay where they are), like dragging a warp marker in Ableton. */
    void applyWarps (std::vector<double>& mapPerStep, int hop, double sampleRate,
                     const std::vector<double>& onsetDubSecs, const std::vector<WarpPin>& pins);

    /** Where in the song (output samples) the dub sample 'dubPos' is played. */
    double outputAt (const std::vector<double>& mapPerStep, int hop, double dubPos) noexcept;

    /** Plays the dub following the time map, without changing pitch: WSOLA (VOZ), or a
        spectral stretch (SUAVE) where the speed changes. Where it only moves in time, the
        original audio is played untouched in both modes. */
    std::vector<float> render (const float* dub, int dubLength, const std::vector<double>& mapPerStep,
                               int hop, int outputLength, double sampleRate,
                               const CancelFlag* cancel = nullptr, bool smooth = false);

    /** Everything in one call (used by the tests). */
    std::vector<float> align (const float* guide, int guideLength, const float* dub, int dubLength,
                              double sampleRate, const Settings&);
}
