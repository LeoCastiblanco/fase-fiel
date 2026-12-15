// DrumSynth — the sounds of LACH Seventy, made from scratch (no samples).
// Every drum is a small physical model: a struck membrane (Bessel mode ratios),
// a felt or wooden beater, snare wires that rattle with the head, cymbals made of
// many inharmonic partials. A sound is rendered into a buffer whenever its knobs
// change; the audio thread only plays buffers back (cheap, and the same path
// plays the user's own samples).
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>

namespace seventy
{
constexpr int numTracks = 8;
enum Track { kick = 0, snare, rim, hat, openHat, toms, conga, tamb };

/** Variants a step can choose (toms: high / mid / low; conga: open / slap / low). */
constexpr int numVoices = 3;
int voicesForTrack (int track);                 // 3 for toms and conga, 1 otherwise
juce::String voiceName (int track, int voice);  // "ALTO", "SLAP"...

/** The factory kits: same 8 instruments, different drums and tuning. */
juce::StringArray kitNames();

/** What the knobs of one track ask for. All 0..1, 0.5 = the kit as designed. */
struct SoundSettings
{
    int   kit    = 0;
    float tone   = 0.5f;   // tuning, +-7 semitones (samples: +-12)
    float attack = 0.5f;   // transient: 0 soft, 0.5 natural, 1 hard hit
    float decay  = 0.5f;   // how long it rings
    float towel  = 0.3f;   // "toalla": a towel on the head, deadens rings and top end
    bool  colour = false;  // the alternative version of the sound (rimshot, harder beater...)
    bool operator== (const SoundSettings& o) const
    {
        return kit == o.kit && tone == o.tone && attack == o.attack && decay == o.decay
            && towel == o.towel && colour == o.colour;
    }
    bool operator!= (const SoundSettings& o) const { return ! (*this == o); }
};

/** The user's own sample on a track. Mono, at its own rate. */
struct UserSample
{
    juce::String name;
    double rate = 44100.0;
    std::vector<float> data;
    bool empty() const { return data.empty(); }
};

struct SampleSettings
{
    int   mode    = 0;      // 0 SINTE, 1 SAMPLE, 2 LOS DOS
    float start   = 0.0f;   // 0..1 of the file
    float end     = 1.0f;
    bool  reverse = false;
};

/** Renders the synthesised drum: mono, peak about 0.9. */
std::vector<float> renderSynth (int track, int voice, const SoundSettings&, double sampleRate);

/** Renders what a track should play: synth, the user's sample, or both,
    with tone / attack / decay / towel applied. */
std::vector<float> renderTrack (int track, int voice, const SoundSettings&, const SampleSettings&,
                                const UserSample*, double sampleRate);

/** Small RBJ biquad used both while rendering and in the effects. */
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void lowPass (double sr, double f, double q = 0.7071);
    void highPass (double sr, double f, double q = 0.7071);
    void bandPass (double sr, double f, double q);
    void peak (double sr, double f, double gainDb, double q);
    void highShelf (double sr, double f, double gainDb);
};
} // namespace seventy
