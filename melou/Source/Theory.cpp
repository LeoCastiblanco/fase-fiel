#include "Theory.h"

namespace Theory
{
juce::StringArray keyNames()
{
    return { "C", "C#/Db", "D", "D#/Eb", "E", "F", "F#/Gb", "G", "G#/Ab", "A", "A#/Bb", "B" };
}

juce::StringArray scaleNames()
{
    return { "Mayor", "Menor", juce::String::fromUTF8 ("Menor armónica"), juce::String::fromUTF8 ("Dórica"),
             "Frigia", "Mixolidia", "Lidia" };
}

const std::array<int, 7>& scaleSteps (int scale)
{
    static const std::array<std::array<int, 7>, numScales> s { {
        { 0, 2, 4, 5, 7, 9, 11 },   // major
        { 0, 2, 3, 5, 7, 8, 10 },   // natural minor
        { 0, 2, 3, 5, 7, 8, 11 },   // harmonic minor
        { 0, 2, 3, 5, 7, 9, 10 },   // dorian
        { 0, 1, 3, 5, 7, 8, 10 },   // phrygian
        { 0, 2, 4, 5, 7, 9, 10 },   // mixolydian
        { 0, 2, 4, 6, 7, 9, 11 },   // lydian
    } };
    return s[(size_t) juce::jlimit (0, numScales - 1, scale)];
}

static bool useFlats (int keyPc, int scale)
{
    // Relative major decides: F, Bb, Eb, Ab, Db, Gb use flats.
    static const int offsetToMajor[numScales] = { 0, 3, 3, 10, 8, 5, 7 };
    const int major = (keyPc + offsetToMajor[juce::jlimit (0, numScales - 1, scale)]) % 12;
    return major == 5 || major == 10 || major == 3 || major == 8 || major == 1 || major == 6;
}

juce::String noteName (int pc, int keyPc, int scale)
{
    static const char* sharps[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flats[]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    pc = ((pc % 12) + 12) % 12;
    return useFlats (keyPc, scale) ? flats[pc] : sharps[pc];
}

juce::String keyDisplayName (int keyPc, int scale)
{
    static const char* sol[]   = { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
    static const char* solS[]  = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
    keyPc = ((keyPc % 12) + 12) % 12;
    const auto n = juce::String (useFlats (keyPc, scale) ? sol[keyPc] : solS[keyPc]);
    return n + " " + scaleNames()[juce::jlimit (0, numScales - 1, scale)].toLowerCase();
}

int degreeOf (int pc, int keyPc, int scale)
{
    const auto& st = scaleSteps (scale);
    const int rel = (((pc - keyPc) % 12) + 12) % 12;
    int best = 0;
    for (int d = 0; d < 7; ++d) if (st[(size_t) d] <= rel) best = d;
    return best;
}

int snapToScale (int note, int keyPc, int scale)
{
    const auto& st = scaleSteps (scale);
    const int rel = (((note - keyPc) % 12) + 12) % 12;
    const int d = degreeOf (note, keyPc, scale);
    return note - (rel - st[(size_t) d]);
}

ArpChord arpChord (int rootNote, int keyPc, int scale, int tensions)
{
    const auto& st = scaleSteps (scale);
    const int root = snapToScale (rootNote, keyPc, scale);
    const int d = degreeOf (root, keyPc, scale);
    auto up = [&] (int k) { const int a = d + k; return st[(size_t) (a % 7)] + 12 * (a / 7) - st[(size_t) d]; };

    const int third = up (2), fifth = up (4), seventh = up (6);
    const int ninth = up (8), eleventh = up (10), thirteenth = up (12);
    const bool dominant = third == 4 && fifth == 7 && seventh == 10;

    ArpChord c;
    std::array<int, 4> tones { 0, third, fifth, seventh };
    const int numTones = (tensions & t7) ? 4 : 3;
    auto clashes = [&] (int iv)
    {
        for (int i = 0; i < numTones; ++i)
            if (((iv - tones[(size_t) i]) % 12 + 12) % 12 == 1) return true;
        // An 11 with a major 3rd under it always rubs, even without the 7th (E over C).
        return iv % 12 == 5 && third == 4;
    };
    auto add = [&] (int iv) { c.notes[(size_t) c.count++] = juce::jlimit (0, 127, root + iv); };

    add (0); add (third); add (fifth);
    if (tensions & t7) add (seventh);
    auto tension = [&] (int flag, int iv, bool dominantAlteration)
    {
        if (! (tensions & flag)) return;
        if (clashes (iv) && ! (dominant && dominantAlteration)) { c.skipped |= flag; return; }
        add (iv);
    };
    tension (t9, ninth, ninth == 13);
    if (tensions & t10) add (third + 12);           // the 10th: a chord tone, never clashes
    tension (t11, eleventh, false);
    tension (t13, thirteenth, thirteenth == 20);
    return c;
}

juce::String chordName (const ArpChord& c, int keyPc, int scale)
{
    if (c.count < 3) return {};
    auto has = [&] (int iv) { for (int i = 0; i < c.count; ++i) if (c.notes[(size_t) i] - c.notes[0] == iv) return true; return false; };
    const bool min3 = has (3), dim = min3 && has (6);
    const int s7 = has (11) ? 11 : has (10) ? 10 : has (9) && dim ? 9 : 0;
    const bool n9 = has (14), b9 = has (13), s9 = has (15) && ! min3, n11 = has (17), s11 = has (18), n13 = has (21), b13 = has (20);

    juce::String q;
    if (dim)       q = s7 == 10 ? "m7b5" : s7 == 9 ? juce::String::fromUTF8 ("°7") : juce::String::fromUTF8 ("°");
    else if (min3) q = "m";
    juce::String top;
    if (s7 != 0 && ! dim)
    {
        const int highest = n13 ? 13 : n11 ? 11 : n9 ? 9 : 7;
        top = (s7 == 11 ? (min3 ? "(maj" + juce::String (highest) + ")" : "maj" + juce::String (highest)) : juce::String (highest));
    }
    juce::StringArray extra;
    if (s7 == 0 && n9) extra.add ("add9");
    if (s7 == 0 && n11) extra.add ("add11");
    if (s7 == 0 && n13) extra.add ("add13");
    if (b9) extra.add ("b9");
    if (s9) extra.add ("#9");
    if (s11) extra.add ("#11");
    if (b13) extra.add ("b13");
    juce::String n = noteName (c.notes[0] % 12, keyPc, scale) + q + top;
    if (! extra.isEmpty()) n << "(" << extra.joinIntoString (",") << ")";
    return n;
}
}
