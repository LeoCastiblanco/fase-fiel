#pragma once

#include <array>
#include <juce_core/juce_core.h>

/** Music theory for LACH Melou: keys, scales, snapping notes to the key and the
    arpeggio chord built on a note (stacked thirds from the song's scale, so it comes out
    major or minor by itself, with optional 7, 9, 11 and 13). Pure functions, no allocation. */
namespace Theory
{
    constexpr int numScales = 7;

    juce::StringArray keyNames();      // C, C#/Db ...
    juce::StringArray scaleNames();    // Mayor, Menor, ...
    const std::array<int, 7>& scaleSteps (int scale);

    /** "La menor", "Do mayor", "Mi frigia" ... */
    juce::String keyDisplayName (int keyPc, int scale);
    juce::String noteName (int pc, int keyPc, int scale);

    /** The note itself if it's in the key, otherwise the scale note just below. */
    int snapToScale (int note, int keyPc, int scale);
    /** Degree 0..6 of a pitch class (exact, or the scale note just below). */
    int degreeOf (int pc, int keyPc, int scale);

    /** Tension buttons (bit flags). */
    enum Tension : int { t7 = 1, t9 = 2, t11 = 4, t13 = 8, t10 = 16 };   // t10: the 3rd an octave up

    struct ArpChord
    {
        int count = 0;
        std::array<int, 8> notes {};  // MIDI notes, ascending, notes[0] = root
        int skipped = 0;              // tensions left out because they would clash (avoid notes)
    };

    /** The arpeggio chord on a note: root, 3rd and 5th from the scale, plus the chosen tensions,
        all from the scale. A tension a half step above a chord tone (an "avoid note", e.g. the 11
        over a major chord) is left out and marked in skipped, except the b9/b13 of a dominant. */
    ArpChord arpChord (int rootNote, int keyPc, int scale, int tensions);

    /** "Am7(9)", "Cmaj9", "G13" ... */
    juce::String chordName (const ArpChord&, int keyPc, int scale);
}
