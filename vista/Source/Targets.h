// Loudness targets of the platforms (checked 2026-12). Streaming services turn louder songs down;
// TV standards must be met.
#pragma once
#include <juce_core/juce_core.h>

namespace lvis
{
struct Target
{
    const char* pill;      // short text on the button
    const char* name;      // name in sentences
    float lufs;            // integrated target
    float tolerance;       // +/- LU counted as "on target"
    float truePeakMax;     // highest true peak asked for
    bool broadcast;        // a rule that must be met (TV), not just a reference
};

inline const Target targets[] = {
    { "Spotify -14",  "Spotify",       -14.0f, 1.0f, -1.0f, false },
    { "Apple -16",    "Apple Music",   -16.0f, 1.0f, -1.0f, false },
    { "YouTube -14",  "YouTube",       -14.0f, 1.0f, -1.0f, false },
    { "Tidal -14",    "Tidal",         -14.0f, 1.0f, -1.0f, false },
    { "Amazon -14",   "Amazon Music",  -14.0f, 1.0f, -1.0f, false },
    { "Deezer -15",   "Deezer",        -15.0f, 1.0f, -1.0f, false },
    { "Club -8",      "club / DJ",      -8.0f, 1.5f, -0.3f, false },
    { "Podcast -16",  "podcast",       -16.0f, 1.0f, -1.0f, false },
    { "TV EBU -23",   "TV (EBU R128)", -23.0f, 0.5f, -1.0f, true  },
    { "TV USA -24",   "TV (ATSC A/85)", -24.0f, 2.0f, -2.0f, true },
};
constexpr int numTargets = (int) (sizeof (targets) / sizeof (targets[0]));
} // namespace lvis
