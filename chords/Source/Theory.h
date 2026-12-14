#pragma once

#include <array>
#include <vector>
#include <juce_core/juce_core.h>

/** Music theory for LACH Chords: scales, chords that fit a key, chord names, voicing
    with smooth voice leading, next-chord suggestions and the progression library.
    Everything here is plain data and pure functions (no allocation in the audio path). */
namespace Theory
{
    constexpr int numScales = 7;
    constexpr int numGenres = 10;

    juce::StringArray keyNames();      // C, C#/Db ...
    juce::StringArray scaleNames();    // Mayor, Menor, ...
    juce::StringArray genreNames();    // POP, REGGAETÓN, ...

    /** Semitone offsets of the 7 notes of a scale. */
    const std::array<int, 7>& scaleSteps (int scale);
    bool isMinorLike (int scale);

    /** Chord colours (bit flags) and chord-type overrides. */
    enum Colour : int { c7 = 1, c9 = 2, c11 = 4, sus2 = 8, sus4 = 16, add9 = 32, six = 64, c10 = 128 };
    constexpr int numColours = 7;
    enum TypeOverride : int { typeAuto = 0, typeMajor, typeMinor, typeDim, typeAug };

    struct Chord
    {
        int root = 0;                 // pitch class 0..11
        int count = 0;                // number of intervals
        std::array<int, 8> iv {};     // semitones above the root, ascending, iv[0] == 0
        int degree = 0;               // 0..6 in the key
        int dropped = 0;              // colours left out because they'd be "avoid notes" in this scale
        const char* romanText = nullptr;   // custom roman numeral (chords from outside the key)
        int tenth = -1;               // "10": the chord's 3rd (semitones above root) doubled as the top voice
        // Fixed, hand-designed voicing (POP ELECTRÓNICO): exact MIDI notes, already transposed to the key.
        int fixedCount = 0;
        std::array<int, 8> fixedNotes {};
        int fixedBass = -1;           // MIDI note of the designed bass (-1 = none)
        const char* suffix = nullptr; // chord symbol after the root, e.g. "add9(no3)"
        int slashPc = -1;             // bass pitch class written after "/" when it isn't the root
        bool has (int semis) const noexcept;
    };

    /** The chord built on a degree (0..6) of the key, with colours and an optional type override.
        Tensions (9, 11, 13/6) come from the scale. A tension that would be an "avoid note"
        (a half step above a chord tone) is left out and marked in Chord::dropped, except
        b9 and b13 on dominant chords (e.g. E7b9 in A harmonic minor), which are allowed. */
    Chord diatonic (int keyPc, int scale, int degree, int colours, int typeOverride = typeAuto);

    /** Nearest scale degree for a pitch class (exact if in the scale, otherwise the one just below). */
    int degreeForPitchClass (int keyPc, int scale, int pc);

    /** "Am7", "Cmaj9", "F#°" ... (uses flats in flat keys). */
    juce::String chordName (const Chord&, int keyPc, int scale);
    /** Roman numeral relative to the key: I, ii, iii°, VI ... */
    juce::String roman (const Chord&);
    juce::String noteName (int pc, int keyPc, int scale);

    /** A voiced chord: MIDI notes, ascending. */
    struct Voicing
    {
        int count = 0;
        std::array<int, 10> notes {};
    };

    enum Spread : int { spreadClose = 0, spreadOpen, spreadWide };

    /** Picks notes for a chord around a centre note. With voiceLead, chooses the inversion that
        moves least from the previous chord (the way a pianist would play it). */
    Voicing voice (const Chord&, int centreNote, int spread, const Voicing& previous, bool voiceLead);

    /** Bass notes for a chord. mode: 0 off, 1 root, 2 root + octave, 3 root + fifth. */
    Voicing bass (const Chord&, int mode, int octaveChoice);

    /** Degrees that usually sound good after this one (best first), up to 3. */
    std::vector<int> suggestions (int scale, int degree);

    /** A progression from the library. */
    struct Step { int degree; int colours; int type = 0; int fixed = -1; };   // fixed: index into fixedChords()

    /** A hand-designed voicing, written as semitones from the key's tonic (tonic = C4..F4 or F#3..B3). */
    struct FixedChord { int rootSemis; const char* suffix; const char* roman; int bass; std::vector<int> notes; };
    const std::vector<FixedChord>& fixedChords();
    Chord fixedChord (int keyPc, int scale, const FixedChord&);
    inline int fixedTonic (int keyPc) { return keyPc < 6 ? 60 + keyPc : 48 + keyPc; }   // type: TypeOverride for borrowed chords
    struct Progression
    {
        const char* name;
        int genre;
        int scale;                    // scale it is written in
        std::vector<Step> steps;
        bool hit = false;             // the progression of a well-known hit (own name, never the song's)
    };
    bool isHit (const Progression&);

    /** Replacement chords for a progression card (right click): chords from outside the key that work.
        Secondary dominants, borrowed chords, passing diminished chords and colour chords. */
    enum Quality : int { qMaj = 0, qMin, qDim, qAug, q7, qMaj7, qMin7, qHalfDim, qDim7, qSus4, qSus2, q7sus4 };
    struct Alternative { const char* group; const char* roman; int semis; int quality; };
    /** table 0 = major-like keys, 1 = minor-like keys. */
    const std::vector<Alternative>& alternatives (int table);
    inline int alternativeTable (int scale) { return isMinorLike (scale) ? 1 : 0; }
    Chord customChord (int keyPc, int scale, const Alternative&);
    const std::vector<Progression>& library();
    /** Indexes into library() for one genre. */
    std::vector<int> progressionsForGenre (int genre);
}
