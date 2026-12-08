#pragma once

#include "LevelEngine.h"

/** LACH Clean: decides, for every track of a session, which parts sound and which are
    silenced. Nothing else is changed: the kept parts are exactly the original audio.

    For every track (analysed by the same engine as LACH Level, every 5 ms):
    1. Sound or not: the track's own level against a threshold set from its own noise floor
       and its own typical level (UMBRAL moves it).
    2. Bleed (FUGA): a short, quiet event on one track that happens at the same moment as a
       much stronger event on another track, with the same shape, is that other instrument
       leaking into this mic: it is silenced.
    3. Every entry opens a little earlier (ANTES), so the attack and the breath of air before
       a note are never cut; every end waits for the natural decay of the note to reach the
       noise, then holds a little (COLA) and fades.
    4. Pauses shorter than UNIR are left as they are, so phrases are not chopped.
    5. Breaths (voice tracks only): kept, lowered, or removed (RESPIRACIONES).
    6. Your hand edits win over everything. */
namespace CleanEngine
{
    /** Why each frame sounds or is silent (for the screen). */
    enum State : std::uint8_t
    {
        quiet = 0,     // silenced: nothing there (noise)
        sound = 1,     // sounds
        bleed = 2,     // silenced: another instrument leaking into this mic
        breath = 3,    // a breath: silenced (QUITAR) or lowered (BAJAR)
        userKeep = 4,  // sounds because you said so
        userCut = 5    // silenced because you said so
    };

    inline bool isAudible (std::uint8_t s) noexcept { return s == sound || s == userKeep; }

    struct Settings
    {
        float thresholdDb = 0.0f;  // UMBRAL: + cuts more, - keeps quieter things
        float preMs = 40.0f;       // ANTES: margin before each entry
        float tailMs = 150.0f;     // COLA: hold after the natural decay, then the fade
        float joinMs = 350.0f;     // UNIR: pauses shorter than this stay
        float bleed = 0.5f;        // FUGA: 0 = off, 1 = strongest
        int breaths = 0;           // RESPIRACIONES: 0 keep, 1 lower (-10 dB), 2 remove
    };

    /** A piece set by hand, in seconds (so it fits tracks with any sample rate). */
    struct Override
    {
        double start = 0.0, end = 0.0;
        bool keep = true;
    };

    struct TrackInput
    {
        const LevelEngine::Analysis* analysis = nullptr;
        const std::vector<Override>* overrides = nullptr;
    };

    struct Result
    {
        std::vector<float> gain;            // 0..1 per frame, with the fades
        std::vector<std::uint8_t> state;    // State per frame
        int pieces = 0, bleeds = 0, breaths = 0;
        float openDb = -60.0f;     // the threshold used (loudness dB): above it, it sounds
        float autoDb = -60.0f;     // where the automatic threshold sits (UMBRAL 0 dB)
        bool voiceLike = false;
    };

    constexpr float lowerBreathGain = 0.316f; // -10 dB

    /** Seconds per frame of a track. */
    inline double frameSeconds (const LevelEngine::Analysis& a) noexcept
    {
        return a.sampleRate > 0.0 && a.hop > 0 ? (double) a.hop / a.sampleRate : LevelEngine::hopSeconds;
    }

    /** Decide every track at once (bleed needs to look at all of them). */
    std::vector<Result> compute (const std::vector<TrackInput>& tracks, const Settings&);

    /** The run of frames around 'frame' that is all audible or all silent: [start, end). */
    void runAround (const Result&, int frame, int& start, int& end);
}
