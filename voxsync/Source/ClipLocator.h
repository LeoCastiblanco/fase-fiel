#pragma once

#include <juce_core/juce_core.h>
#include <vector>

/** Finds where an audio file (a consolidated clip dragged onto the plugin) sits in the song,
    by listening to a few seconds of the track while the song plays.

    Coarse: 5 ms energy envelopes (dB), Pearson correlation at every lag.
    Fine: sample-accurate normalised cross-correlation around the coarse match. */
namespace ClipLocator
{
    constexpr double hopSeconds = 0.005;

    /** Energy per hop in dB, clamped to -80..0. */
    std::vector<float> envelope (const float* x, juce::int64 n, int hop);

    struct Result
    {
        bool found = false;
        bool ambiguous = false;     // two places in the file match about equally well
        bool silent = false;        // what was heard is too quiet to judge
        juce::int64 offset = 0;     // index in the clip of listen[0] (can be negative)
        float score = 0.0f;
    };

    /** listen[0..n) is a contiguous piece of the playing song. clipEnv = envelope (clip, hop). */
    Result locate (const float* listen, juce::int64 n, const float* clip, juce::int64 clipLength,
                   const std::vector<float>& clipEnv, int hop);
}
