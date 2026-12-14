#include "Theory.h"
#include <algorithm>
#include <cmath>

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

juce::StringArray genreNames()
{
    return { "POP", juce::String::fromUTF8 ("REGGAETÓN"), "TRAP", "AFROBEAT", "R&B", "LO-FI", "HITS", "LATINO", "GOSPEL", "ELECTROPOP" };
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

bool isMinorLike (int scale) { return scale >= 1 && scale <= 4; }

bool Chord::has (int semis) const noexcept
{
    for (int i = 0; i < count; ++i)
        if (iv[(size_t) i] == semis) return true;
    return false;
}

Chord diatonic (int keyPc, int scale, int degree, int colours, int typeOverride)
{
    const auto& st = scaleSteps (scale);
    degree = ((degree % 7) + 7) % 7;
    auto deg = [&] (int k) { return st[(size_t) (k % 7)] + 12 * (k / 7); };
    const int r = deg (degree);

    int third = deg (degree + 2) - r;
    int fifth = deg (degree + 4) - r;
    int seventh = deg (degree + 6) - r;
    const int sixth = deg (degree + 5) - r;

    switch (typeOverride)
    {
        case typeMajor: third = 4; fifth = 7; if (seventh == 9) seventh = 10; break;
        case typeMinor: third = 3; fifth = 7; seventh = 10; break;
        case typeDim:   third = 3; fifth = 6; seventh = 9; break;
        case typeAug:   third = 4; fifth = 8; seventh = 10; break;
        default: break;
    }

    const bool sus = (colours & (sus2 | sus4)) != 0;
    const bool majorThird = ! sus && third == 4;
    const bool dominant = majorThird && fifth == 7 && seventh == 10;

    // Tensions from the scale, one octave up.
    const int ninth = deg (degree + 1) - r + 12;      // 13 = b9, 14 = 9, 15 = #9
    const int eleventh = deg (degree + 3) - r + 12;   // 17 = 11, 18 = #11
    const int thirteenth = sixth;                     // 8 = b13, 9 = 13 (kept in the low octave as a 6th)
    int dropped = 0;

    std::vector<int> iv { 0 };
    if (colours & sus2)      iv.push_back (2);
    if (colours & sus4)      iv.push_back (5);
    if (! sus) iv.push_back (third);
    iv.push_back (fifth);
    if (colours & (c7 | c9 | c11)) iv.push_back (seventh);

    if (colours & six)
    {
        if (thirteenth == 9) iv.push_back (9);
        else if (dominant)   iv.push_back (20);       // b13 on a dominant, an octave up
        else                 dropped |= six;          // b6 over a 5th is an avoid note
    }
    if (colours & (c9 | add9))
    {
        const bool ok = ninth == 14 || (dominant && (ninth == 13 || ninth == 15));
        if (ok) iv.push_back (ninth);
        else    dropped |= (colours & (c9 | add9));
    }
    if (colours & c11)
    {
        // A natural 11 clashes with a major 3rd (avoid note); #11 is fine; on minor chords the 11 is fine.
        const bool ok = eleventh == 18 ? majorThird || sus : ! majorThird;
        if (ok) iv.push_back (eleventh);
        else    dropped |= c11;
    }

    std::sort (iv.begin(), iv.end());
    iv.erase (std::unique (iv.begin(), iv.end()), iv.end());

    Chord c;
    c.root = (keyPc + r) % 12;
    c.degree = degree;
    c.dropped = dropped;
    if (colours & c10)
    {
        // The 10th: the chord's own 3rd (major or minor) an octave up, on top of the voicing.
        if (! sus) c.tenth = third;
        else       c.dropped |= c10;
    }
    c.count = (int) juce::jmin ((size_t) 8, iv.size());
    for (int i = 0; i < c.count; ++i) c.iv[(size_t) i] = iv[(size_t) i];
    return c;
}

int degreeForPitchClass (int keyPc, int scale, int pc)
{
    const auto& st = scaleSteps (scale);
    const int rel = ((pc - keyPc) % 12 + 12) % 12;
    int best = 0;
    for (int d = 0; d < 7; ++d)
    {
        if (st[(size_t) d] == rel) return d;
        if (st[(size_t) d] < rel) best = d;
    }
    return best;
}

static bool useFlats (int keyPc, int scale)
{
    int majorPc = keyPc;
    switch (scale)
    {
        case 1: case 2: majorPc = keyPc + 3; break;   // relative major
        case 3: majorPc = keyPc + 10; break;          // dorian is the 2nd degree
        case 4: majorPc = keyPc + 8; break;           // phrygian is the 3rd
        case 5: majorPc = keyPc + 5; break;           // mixolydian is the 5th
        case 6: majorPc = keyPc + 7; break;           // lydian is the 4th
        default: break;
    }
    majorPc %= 12;
    return majorPc == 5 || majorPc == 10 || majorPc == 3 || majorPc == 8 || majorPc == 1;
}

juce::String noteName (int pc, int keyPc, int scale)
{
    static const char* sharps[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flats[]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    pc = ((pc % 12) + 12) % 12;
    return useFlats (keyPc, scale) ? flats[pc] : sharps[pc];
}

juce::String chordName (const Chord& c, int keyPc, int scale)
{
    const bool maj3 = c.has (4), min3 = c.has (3);
    const bool aug = maj3 && c.has (8) && ! c.has (7);
    const bool dim = min3 && c.has (6) && ! c.has (7);
    const int s7 = c.has (11) ? 11 : c.has (10) ? 10 : 0;
    const bool dim7 = dim && c.has (9) && s7 == 0;
    const bool nine = c.has (14), eleven = c.has (17);
    const bool six = c.has (9) && ! dim;
    juce::String alt;                                    // altered tensions, written in brackets
    if (c.has (13)) alt << "b9";
    if (c.has (15)) alt << (alt.isEmpty() ? "" : ",") << "#9";
    if (c.has (18)) alt << (alt.isEmpty() ? "" : ",") << "#11";
    if (c.has (20)) alt << (alt.isEmpty() ? "" : ",") << "b13";

    juce::String n = noteName (c.root, keyPc, scale);
    if (c.suffix != nullptr)
        return n + juce::String::fromUTF8 (c.suffix) + (c.slashPc >= 0 ? "/" + noteName (c.slashPc, keyPc, scale) : juce::String());
    if (c.romanText != nullptr && (c.romanText[0] == 'b' || juce::String (c.romanText).startsWith ("subV")))
    {
        static const char* flats[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        n = flats[c.root % 12];                         // borrowed "flat" chords are spelled with flats
    }
    juce::String q;

    if (aug)       q = s7 == 10 ? "+7" : "+";
    else if (dim)  q = dim7 ? juce::String::fromUTF8 ("°7") : s7 == 10 ? "m7b5" : juce::String::fromUTF8 ("°");
    else if (maj3 || min3)
    {
        const juce::String m = min3 ? "m" : "";
        if (s7 == 11)      q = m + (min3 ? "(maj" : "maj") + (eleven ? "11" : nine ? "9" : "7") + (min3 ? ")" : "");
        else if (s7 == 10) q = m + (eleven ? "11" : nine ? "9" : "7");
        else
        {
            q = m;
            if (six && nine) q += "6/9";
            else if (six)    q += "6";
            else if (nine)   q += min3 ? "(add9)" : "add9";
            if (eleven)      q += "add11";
        }
        if (six && s7 != 0) q += "(6)";
    }
    else
    {
        const juce::String sus = c.has (2) && c.has (5) ? "sus2/4" : c.has (2) ? "sus2" : c.has (5) ? "sus4" : "5";
        q = (s7 == 10 ? "7" : s7 == 11 ? "maj7" : "") + sus;
        if (nine && s7 == 0) q += "(add9)";
    }
    if (alt.isNotEmpty()) q << "(" << alt << ")";
    return n + q;
}

juce::String roman (const Chord& c)
{
    if (c.romanText != nullptr) return juce::String::fromUTF8 (c.romanText);
    static const char* up[] = { "I", "II", "III", "IV", "V", "VI", "VII" };
    juce::String r = up[juce::jlimit (0, 6, c.degree)];
    const bool min3 = c.has (3) && ! c.has (4);
    const bool dim = min3 && c.has (6) && ! c.has (7);
    const bool aug = c.has (4) && c.has (8) && ! c.has (7);
    if (min3) r = r.toLowerCase();
    if (dim) r += juce::String::fromUTF8 ("°");
    if (aug) r += "+";
    return r;
}

//==============================================================================
static Voicing closeStack (const std::array<int, 8>& pcs, int n, int start, int lowest)
{
    Voicing v;
    int prev = lowest;
    for (int i = 0; i < n; ++i)
    {
        const int pc = pcs[(size_t) ((start + i) % n)];
        int note = prev - ((prev % 12) + 12) % 12 + pc;
        if (i == 0) { while (note < lowest) note += 12; }
        else        { while (note <= prev) note += 12; }
        v.notes[(size_t) v.count++] = note;
        prev = note;
    }
    return v;
}

static void sortV (Voicing& v) { std::sort (v.notes.begin(), v.notes.begin() + v.count); }

static Voicing applySpread (Voicing v, int spread)
{
    if (spread == spreadOpen && v.count >= 3)
    {
        v.notes[(size_t) (v.count - 2)] -= 12;           // drop-2
        sortV (v);
    }
    else if (spread == spreadWide)
    {
        if (v.count >= 4) { v.notes[(size_t) (v.count - 2)] -= 12; v.notes[(size_t) (v.count - 4)] -= 12; }
        else              { v.notes[0] -= 12; }
        sortV (v);
    }
    return v;
}

static float mean (const Voicing& v)
{
    float s = 0.0f;
    for (int i = 0; i < v.count; ++i) s += (float) v.notes[(size_t) i];
    return v.count > 0 ? s / (float) v.count : 0.0f;
}

static float movement (const Voicing& a, const Voicing& b)
{
    float cost = 0.0f;
    for (int i = 0; i < a.count; ++i)
    {
        int best = 99;
        for (int j = 0; j < b.count; ++j) best = juce::jmin (best, std::abs (a.notes[(size_t) i] - b.notes[(size_t) j]));
        cost += (float) best;
    }
    for (int j = 0; j < b.count; ++j)
    {
        int best = 99;
        for (int i = 0; i < a.count; ++i) best = juce::jmin (best, std::abs (a.notes[(size_t) i] - b.notes[(size_t) j]));
        cost += 0.5f * (float) best;
    }
    return cost;
}

Voicing voice (const Chord& c, int centre, int spread, const Voicing& previous, bool voiceLead)
{
    if (c.fixedCount > 0)
    {
        // Hand-designed voicing: played exactly as written (its voice leading is part of the design).
        juce::ignoreUnused (centre, spread, previous, voiceLead);
        Voicing v;
        for (int i = 0; i < c.fixedCount; ++i) v.notes[(size_t) v.count++] = juce::jlimit (21, 108, c.fixedNotes[(size_t) i]);
        return v;
    }
    // Pitch classes in close order (root first, then ascending within the octave).
    std::array<int, 8> pcs {};
    int n = 0;
    std::array<int, 8> rel {};
    for (int i = 0; i < c.count; ++i)
    {
        const int r = c.iv[(size_t) i] % 12;
        bool dup = false;
        for (int k = 0; k < n; ++k) dup = dup || rel[(size_t) k] == r;
        if (! dup) rel[(size_t) n++] = r;
    }
    std::sort (rel.begin(), rel.begin() + n);
    for (int i = 0; i < n; ++i) pcs[(size_t) i] = (c.root + rel[(size_t) i]) % 12;

    Voicing best;
    float bestCost = 1.0e9f;
    for (int inv = 0; inv < n; ++inv)
    {
        for (int low = centre - 19; low <= centre + 2; ++low)
        {
            if (((low % 12) + 12) % 12 != pcs[(size_t) inv]) continue;
            auto v = applySpread (closeStack (pcs, n, inv, low), spread);
            const float m = mean (v);
            float cost;
            if (voiceLead && previous.count > 0)
                cost = movement (v, previous) + 0.35f * std::abs (m - (float) centre);
            else
                cost = std::abs (m - (float) centre) + (inv == 0 ? 0.0f : 2.5f);
            if (cost < bestCost) { bestCost = cost; best = v; }
        }
    }
    if (c.tenth >= 0 && best.count > 0 && best.count < (int) best.notes.size())
    {
        // Put the 3rd again above the highest note: the "10th" on top.
        int top = best.notes[0];
        for (int i = 1; i < best.count; ++i) top = juce::jmax (top, best.notes[(size_t) i]);
        const int pc = (c.root + c.tenth) % 12;
        int n = top + 1;
        while (((n % 12) + 12) % 12 != pc) ++n;
        best.notes[(size_t) best.count++] = n;
    }
    for (int i = 0; i < best.count; ++i) best.notes[(size_t) i] = juce::jlimit (21, 108, best.notes[(size_t) i]);
    return best;
}

Voicing bass (const Chord& c, int mode, int octaveChoice)
{
    Voicing v;
    if (mode <= 0) return v;
    if (c.fixedBass >= 0)
    {
        // Designed bass line (it may walk under pedal notes); OCTAVA still moves it.
        v.notes[(size_t) v.count++] = juce::jlimit (21, 72, c.fixedBass + 12 * (juce::jlimit (0, 2, octaveChoice) - 1));
        return v;
    }
    const int root = 24 + 12 * juce::jlimit (0, 2, octaveChoice) + c.root;
    v.notes[(size_t) v.count++] = root;
    if (mode == 2) v.notes[(size_t) v.count++] = root + 12;
    if (mode == 3)
    {
        int fifth = 7;
        if (c.has (6) && ! c.has (7)) fifth = 6;
        if (c.has (8) && ! c.has (7)) fifth = 8;
        v.notes[(size_t) v.count++] = root + fifth;
    }
    return v;
}

std::vector<int> suggestions (int scale, int degree)
{
    static const std::vector<std::vector<int>> majorish { { 3, 4, 5 }, { 4, 6, 3 }, { 5, 3 }, { 4, 0, 1 }, { 0, 5 }, { 1, 3, 4 }, { 0, 2 } };
    static const std::vector<std::vector<int>> minorish { { 5, 6, 3 }, { 4, 0 }, { 5, 6 }, { 4, 0, 6 }, { 0, 5 }, { 6, 2, 3 }, { 0, 2 } };
    const auto& t = isMinorLike (scale) ? minorish : majorish;
    return t[(size_t) juce::jlimit (0, 6, degree)];
}

//==============================================================================
const std::vector<Progression>& library()
{
    using S = Step;
    constexpr int M = 0, m = 1, H = 2, D = 3, F = 4, X = 5, L = 6;
    constexpr int s7 = c7, s9 = c9;
    using Theory::add9; using Theory::sus4;
    static const std::vector<Progression> lib {
        // POP
        { "Clásica",    0, M, { {0,0},{4,0},{5,0},{3,0} } },
        { "Emotiva",    0, M, { {5,0},{3,0},{0,0},{4,0} } },
        { "Años 50",    0, M, { {0,0},{5,0},{3,0},{4,0} } },
        { "Himno",      0, M, { {3,0},{0,0},{4,0},{5,0} } },
        { "Brillante",  0, M, { {0,0},{3,0},{5,0},{4,0} } },
        { "Dulce",      0, M, { {1,0},{3,0},{0,0},{4,0} } },
        { "Canon",      0, M, { {0,0},{4,0},{5,0},{2,0},{3,0},{0,0},{3,0},{4,0} } },
        // REGGAETON
        { "Clásica",    1, m, { {0,0},{5,0},{2,0},{6,0} } },
        { "Perreo",     1, m, { {0,0},{6,0},{5,0},{6,0} } },
        { "Romántica",  1, m, { {5,0},{6,0},{0,0},{0,0} } },
        { "Oscura",     1, m, { {0,0},{3,0},{6,0},{2,0} } },
        { "Bellaqueo",  1, m, { {0,0},{5,0},{6,0},{0,0} } },
        { "Moderna",    1, m, { {3,0},{0,0},{6,0},{5,0} } },
        { "Frigia",     1, F, { {0,0},{1,0},{0,0},{1,0} } },
        // TRAP
        { "Oscura",     2, H, { {0,0},{5,0},{3,0},{4,0} } },
        { "Fría",       2, m, { {0,0},{0,0},{5,0},{5,0} } },
        { "Melódica",   2, m, { {0,0},{5,0},{2,0},{6,0} } },
        { "Siniestra",  2, H, { {0,0},{1,0},{4,0},{0,0} } },
        { "Frigia",     2, F, { {0,0},{1,0},{6,0},{0,0} } },
        { "Emo",        2, m, { {5,0},{2,0},{6,0},{0,0} } },
        // AFROBEAT
        { "Soleada",    3, M, { {0,s7},{2,s7},{5,s7},{3,s7} } },
        { "Lagos",      3, M, { {1,s7},{4,s7},{0,s7},{5,s7} } },
        { "Dórica",     3, D, { {0,s7},{3,s7},{0,s7},{3,s7} } },
        { "Amapiano",   3, m, { {0,s9},{3,s9},{5,s7},{6,0} } },
        { "Playa",      3, M, { {3,0},{4,0},{2,0},{5,0} } },
        { "Groove",     3, X, { {0,0},{6,0},{3,0},{0,0} } },
        // R&B
        { "Neo Soul",   4, M, { {3,s7},{2,s7},{5,s9},{4,s7} } },
        { "Royal",      4, M, { {3,s7},{4,s7},{2,s7},{5,s7} } },
        { "Noche",      4, M, { {1,s9},{4,s9},{0,s9},{0,s9} } },
        { "Suave",      4, m, { {0,s9},{3,s9},{0,s9},{5,s7} } },
        { "90s",        4, M, { {0,s7},{5,s7},{1,s7},{4,s7} } },
        { "Lenta",      4, D, { {0,s9},{3,s9},{0,s9},{3,s9} } },
        // LO-FI
        { "Café",       5, M, { {1,s7},{4,s7},{0,s7},{5,s7} } },
        { "Lluvia",     5, M, { {3,s7},{2,s7},{1,s7},{0,s7} } },
        { "Nostalgia",  5, m, { {0,s7},{3,s7},{6,s7},{2,s7} } },
        { "Atardecer",  5, M, { {0,s9},{3,s9},{0,s9},{3,s9} } },
        { "Vinilo",     5, D, { {0,s7},{1,s7},{2,s7},{1,s7} } },
        { "Sueño",      5, L, { {0,s7},{1,s7},{0,s7},{1,s7} } },
        // HITS: progressions taken from well-known hit songs (chord progressions aren't
        // copyrightable; the names are our own and don't mention the songs).
        { "Verano Lento",       6, m, { {0,0},{5,0},{2,0},{6,0} } },
        { "Faro",               6, m, { {0,add9},{5,c9},{6,sus4},{3,c7} } },
        { "Ironía",             6, M, { {0,0},{1,s7},{3,0},{3,0} } },
        { "Costa",              6, M, { {0,0},{5,0},{4,0},{3,0} } },
        { "Costa (verso)",      6, M, { {3,0},{0,0},{5,0},{1,0},{4,0} } },
        { "Vaivén",             6, m, { {3,0},{5,0},{0,0},{6,0} } },
        { "Amor de Barrio",     6, m, { {0,0},{2,0},{6,0},{5,0} } },
        { "Estadio",            6, m, { {0,add9},{5,0},{2,0},{6,add9} } },
        { "Brillo Etéreo",      6, X, { {0,0},{4,s7},{6,add9},{3,0} } },
        { "Autopista Nocturna", 6, D, { {0,0},{4,0},{6,0},{3,0} } },
        { "Disco Espacial",     6, m, { {0,s7},{4,s7},{3,s7},{3,s7} } },
        { "Brisa Afro",         6, M, { {3,0},{0,0},{3,0},{0,0} } },
        { "Despecho",           6, M, { {4,0},{3,0},{5,0},{0,0} } },
        { "Recuerdo de Playa",  6, m, { {5,0},{3,0},{4,0},{0,0} } },
        { "Perreo Nocturno",    6, m, { {5,0},{3,0},{0,0},{6,0} } },
        { "Andaluza",           6, m, { {0,0},{6,0},{5,0},{4,0,typeMajor} } },
        // ---- 2026-12 expansion (appended so older progressions keep their numbers) ----
        // POP
        { "Puente",             0, M, { {0,0},{2,0},{3,0},{4,0} } },
        { "Coro Grande",        0, M, { {0,0},{2,0},{5,0},{3,0} }, true },
        { "Balada 80",          0, M, { {0,0},{5,0},{1,0},{4,0} } },
        { "Adolescente",        0, M, { {0,add9},{4,0},{5,0},{3,add9} }, true },
        { "Retorno",            0, M, { {5,0},{4,0},{3,0},{4,0} } },
        { "Escalera",           0, M, { {0,0},{1,0},{2,0},{3,0} } },
        { "Prestado",           0, M, { {0,0},{3,0},{3,0,typeMinor},{0,0} }, true },
        { "Rock de Radio",      0, X, { {0,0},{6,0},{3,0},{0,0} }, true },
        { "Final Feliz",        0, M, { {1,s7},{3,0},{0,0},{4,0} } },
        // REGGAETÓN
        { "Calle",              1, m, { {0,0},{6,0},{3,0},{5,0} }, true },
        { "Mar Abierto",        1, m, { {5,0},{6,0},{0,0},{4,0} }, true },
        { "Nostalgia Urbana",   1, m, { {0,0},{5,0},{6,0},{4,0} } },
        { "Discoteca",          1, m, { {0,0},{4,0},{3,0},{6,0} } },
        { "Sensual",            1, m, { {0,s7},{3,s7},{5,0},{6,0} } },
        { "Lunes",              1, m, { {0,0},{2,0},{6,0},{3,0} } },
        { "Verano",             1, M, { {0,0},{4,0},{5,0},{3,0} }, true },
        { "Dos Acordes",        1, m, { {0,0},{3,0},{0,0},{3,0} }, true },
        { "Armónica",           1, H, { {0,0},{3,0},{4,0},{0,0} } },
        // TRAP
        { "Drill",              2, H, { {0,0},{3,0},{5,0},{4,0} } },
        { "Tensa",              2, m, { {0,0},{4,0},{5,0},{3,0} } },
        { "Fantasma",           2, m, { {0,0},{2,0},{3,0},{5,0} } },
        { "Hielo",              2, m, { {0,0},{3,0},{0,0},{5,0} } },
        { "Melancolía",         2, m, { {5,0},{0,0},{4,0},{3,0} } },
        { "Cadena",             2, H, { {0,0},{6,0},{5,0},{4,0} } },
        { "Dorado",             2, m, { {0,s9},{3,s9},{5,s7},{4,s7} } },
        { "Noche Sola",         2, m, { {0,0},{0,0},{5,0},{6,0} } },
        { "Lamento",            2, m, { {0,0},{6,0},{5,0},{5,0} } },
        { "Sirena",             2, H, { {0,0},{5,0},{1,0},{4,0} } },
        // AFROBEAT
        { "Atardecer Afro",     3, M, { {3,0},{4,0},{5,0},{5,0} }, true },
        { "Vibra",              3, M, { {3,0},{4,0},{5,0},{0,0} }, true },
        { "Noche en Lagos",     3, M, { {5,s7},{3,s7},{0,0},{4,0} }, true },
        { "Afro Jazz",          3, M, { {1,s7},{4,s7},{2,s7},{5,s7} } },
        { "Afro Love",          3, M, { {0,add9},{5,s7},{3,s7},{4,0} }, true },
        { "Afroswing",          3, M, { {5,s7},{1,s7},{4,s7},{0,s7} } },
        { "Highlife",           3, M, { {0,0},{3,0},{4,0},{3,0} } },
        { "Log Drum",           3, m, { {0,s9},{3,s9},{6,s7},{2,s7} } },
        { "Isla",               3, M, { {3,s7},{2,s7},{1,s7},{0,s7} } },
        { "Danza",              3, M, { {0,0},{4,0},{3,0},{3,0} } },
        // R&B
        { "Slow Jam",           4, M, { {1,s7},{4,s7},{0,s7},{5,s7} }, true },
        { "Terciopelo",         4, M, { {0,s7},{3,s7},{0,s7},{3,s7} } },
        { "Medianoche",         4, M, { {5,s9},{1,s9},{4,s9},{0,s9} } },
        { "Sedosa",             4, M, { {0,s9},{5,s9},{1,s9},{4,s7} }, true },
        { "Lluvia de Verano",   4, M, { {2,s7},{5,s7},{1,s7},{4,s7} } },
        { "Groove Dórico",      4, D, { {0,s9},{1,s7},{3,s7},{3,s7} } },
        { "Retro Soul",         4, X, { {0,s7},{3,s7},{0,s7},{4,s7} } },
        { "Confesión",          4, M, { {5,s7},{3,s7},{0,s7},{4,add9} }, true },
        { "Gospel R&B",         4, M, { {3,s9},{4,s9},{2,s7},{5,s9} } },
        { "Seda Menor",         4, m, { {0,s9},{3,s9},{6,s9},{2,s7} } },
        // LO-FI
        { "Estudio",            5, M, { {1,s7},{4,s7},{0,s7},{0,s7} } },
        { "Tarde Gris",         5, M, { {5,s7},{3,s7},{1,s7},{4,s7} } },
        { "Té",                 5, M, { {3,s7},{2,s7},{5,s7},{5,s7} } },
        { "Ventana",            5, m, { {0,s9},{3,s9},{0,s9},{5,s7} } },
        { "Cassette",           5, M, { {0,s9},{5,s9},{0,s9},{5,s9} } },
        { "Bus Nocturno",       5, D, { {0,s7},{3,s7},{4,s7},{0,s7} } },
        { "Polvo",              5, M, { {2,s7},{5,s7},{3,s7},{4,s7} } },
        { "Siesta",             5, L, { {0,s7},{4,s7},{1,s7},{0,s7} } },
        { "Diario",             5, M, { {0,s7},{2,s7},{3,s7},{3,s7,typeMinor} }, true },
        { "Niebla",             5, m, { {5,s7},{3,s7},{0,s7},{0,s7} } },
        // LATINO (bachata, salsa, bolero, cumbia...)
        { "Bachata Clásica",    7, H, { {0,0},{3,0},{4,0},{0,0} }, true },
        { "Amargue",            7, H, { {0,0},{6,0},{5,0},{4,0} } },
        { "Bachata Romántica",  7, M, { {0,0},{5,0},{3,0},{4,0} }, true },
        { "Merengue",           7, M, { {0,0},{4,0},{0,0},{4,0} } },
        { "Montuno",            7, M, { {0,0},{3,0},{4,0},{3,0} }, true },
        { "Cumbia",             7, m, { {0,0},{6,0},{0,0},{4,0,typeMajor} } },
        { "Vallenato",          7, M, { {0,0},{3,0},{4,0},{0,0} } },
        { "Bolero",             7, M, { {0,s7},{5,s7},{1,s7},{4,s7} }, true },
        { "Son",                7, H, { {0,0},{3,0},{4,0},{4,s7} } },
        { "Tango",              7, H, { {0,0},{5,0},{4,0},{0,0} } },
        { "Balada Latina",      7, M, { {3,0},{4,0},{2,0},{5,0} }, true },
        { "Ranchera",           7, M, { {0,0},{4,0},{4,s7},{0,0} } },
        { "Bossa",              7, M, { {1,s9},{4,s7},{0,s9},{5,s7} }, true },
        { "Flamenco",           7, F, { {0,0},{1,0},{2,0},{1,0} } },
        { "Champeta",           7, M, { {0,0},{4,0},{3,0},{4,0} } },
        { "Corrido",            7, M, { {0,0},{4,s7},{0,0},{3,0} } },
        // GOSPEL
        { "Coro",               8, M, { {0,s7},{3,s7},{0,s7},{4,s7} } },
        { "Iglesia",            8, M, { {3,s9},{4,s9},{2,s7},{5,s7} }, true },
        { "Aleluya",            8, M, { {0,0},{2,0},{3,0},{3,0} } },
        { "Vuelta 2-5-1",       8, M, { {1,s9},{4,s9},{0,s9},{0,s9} } },
        { "Ciclo",              8, M, { {2,s7},{5,s7},{1,s7},{4,s7} } },
        { "Amén",               8, M, { {3,0},{0,0},{3,0},{0,0} } },
        { "Shout",              8, M, { {0,s7},{3,s7},{4,s7},{3,s7} } },
        { "Alabanza",           8, M, { {0,add9},{4,0},{5,0},{3,add9} }, true },
        { "Adoración",          8, M, { {3,s9},{0,s9},{5,s9},{4,sus4} } },
        { "Fe",                 8, M, { {5,s9},{3,s9},{0,s9},{4,s9} } },
        { "Spiritual",          8, H, { {0,0},{3,0},{0,0},{4,s7} } },
        { "Predicador",         8, X, { {0,s7},{3,s7},{0,s7},{4,s7} } },
        { "Sus Gospel",         8, M, { {0,sus4},{3,0},{4,sus4},{4,0} } },
        { "Luz",                8, M, { {0,s9},{5,s9},{3,s9},{4,s9} } },
        { "Altar",              8, M, { {3,s7},{3,s7,typeMinor},{0,s7},{0,s7} }, true },
        { "Gracia",             8, M, { {1,s7},{2,s7},{3,s7},{4,s7} } },
        // POP ELECTRÓNICO: hand-designed voicings (pedal notes on top, walking bass)
        { "Neón",               9, M, { {3,0,0,0},{4,0,0,1},{0,0,0,2},{4,0,0,3},{5,0,0,4} } },
        { "Pedal de Cristal",   9, M, { {5,0,0,5},{3,0,0,6},{0,0,0,7},{4,0,0,8} } },
        { "Horizonte",          9, M, { {0,0,0,9},{2,0,0,10},{3,0,0,11},{4,0,0,12} } },
        { "Noche Sintética",    9, m, { {0,0,0,13},{5,0,0,14},{2,0,0,15},{6,0,0,16} } },
    };
    return lib;
}

const std::vector<FixedChord>& fixedChords()
{
    // Semitones from the tonic (0). Top notes held as pedals across each progression.
    static const std::vector<FixedChord> f {
        // 0-4: "Neón" (from LEO's capture in B major): pedals 5th + tonic on top, bass walks IV - #IV... - I - V - vi
        { 5, "add9(no3)",  "IV",     -19, { -7, 0, 7, 12 } },        // E  B  F#  B   over E
        { 7, "sus4",       "Vsus4",  -13, { 2, 7, 12, 14 } },        // C# F# B C#   over A# (F#sus4/A#)
        { 0, "",           "I",      -12, { -5, 0, 4, 7, 12 } },     // F# B D# F# B over B
        { 7, "add11",      "V",      -17, { 2, 11, 12, 14 } },       // C# A# B C# (cluster) over F#
        { 9, "m7",         "vi7",    -15, { 0, 4, 7, 12 } },         // B D# F# B over G#
        // 5-8: "Pedal de Cristal": 5th + tonic held on top
        { 9, "m7",         "vi7",    -15, { -3, 4, 7, 12 } },
        { 5, "add9",       "IV",     -19, { -7, -3, 7, 12 } },
        { 0, "",           "I",      -20, { -5, 0, 7, 12 } },        // C/E
        { 7, "sus4",       "Vsus4",  -17, { -5, 2, 7, 12 } },
        // 9-12: "Horizonte": 5th + 9th held on top, bass climbs
        { 0, "add9",       "I",      -24, { -5, 4, 7, 14 } },
        { 4, "m7",         "iii7",   -20, { -1, 4, 7, 14 } },
        { 5, "maj13",      "IV",     -19, { -3, 4, 7, 14 } },
        { 7, "",           "V",      -17, { -1, 2, 7, 14 } },
        // 13-16: "Noche Sintética" (minor): 5th + tonic + 9th cluster on top
        { 0, "m(add9)",    "i",      -24, { 3, 7, 12, 14 } },
        { 8, "maj7(#11)",  "VI",     -16, { 3, 7, 12, 14 } },
        { 3, "maj7",       "III",    -21, { 3, 7, 10, 14 } },
        { 10, "6/9",       "VII",    -14, { 5, 7, 12, 14 } },
    };
    return f;
}

Chord fixedChord (int keyPc, int scale, const FixedChord& f)
{
    Chord c;
    const int tonic = fixedTonic (keyPc);
    c.root = (keyPc + f.rootSemis) % 12;
    c.degree = degreeForPitchClass (keyPc, scale, c.root);
    c.romanText = f.roman;
    c.suffix = f.suffix;
    std::vector<int> pcs;
    for (int n : f.notes)
    {
        const int iv = ((n - f.rootSemis) % 12 + 12) % 12;
        if (std::find (pcs.begin(), pcs.end(), iv) == pcs.end()) pcs.push_back (iv);
        if (c.fixedCount < (int) c.fixedNotes.size()) c.fixedNotes[(size_t) c.fixedCount++] = tonic + n;
    }
    if (std::find (pcs.begin(), pcs.end(), 0) == pcs.end()) pcs.push_back (0);
    std::sort (pcs.begin(), pcs.end());
    c.count = juce::jmin ((int) pcs.size(), 8);
    for (int i = 0; i < c.count; ++i) c.iv[(size_t) i] = pcs[(size_t) i];
    c.fixedBass = tonic + f.bass;
    const int bassPc = ((keyPc + f.bass) % 12 + 12) % 12;
    if (bassPc != c.root) c.slashPc = bassPc;
    return c;
}

bool isHit (const Progression& p) { return p.hit || p.genre == 6; }

const std::vector<Alternative>& alternatives (int table)
{
    static const std::vector<Alternative> major {
        { "Dominantes secundarias", "V7/ii",  9, q7 },
        { "Dominantes secundarias", "V7/iii", 11, q7 },
        { "Dominantes secundarias", "V7/IV",  0, q7 },
        { "Dominantes secundarias", "V7/V",   2, q7 },
        { "Dominantes secundarias", "V7/vi",  4, q7 },
        { "Prestados", "iv",   5, qMin },
        { "Prestados", "bVI",  8, qMaj },
        { "Prestados", "bVII", 10, qMaj },
        { "Prestados", "bIII", 3, qMaj },
        { "Prestados", "v",    7, qMin },
        { "Prestados", "iiø7", 2, qHalfDim },
        { "Disminuidos de paso", "#i°7",  1, qDim7 },
        { "Disminuidos de paso", "#ii°7", 3, qDim7 },
        { "Disminuidos de paso", "#iv°7", 6, qDim7 },
        { "Disminuidos de paso", "vii°7", 11, qDim7 },
        { "Color", "V7sus4", 7, q7sus4 },
        { "Color", "subV7",  1, q7 },
        { "Color", "IVmaj7", 5, qMaj7 },
    };
    static const std::vector<Alternative> minor {
        { "Dominantes secundarias", "V7",     7, q7 },
        { "Dominantes secundarias", "V7/iv",  0, q7 },
        { "Dominantes secundarias", "V7/III", 10, q7 },
        { "Dominantes secundarias", "V7/VI",  3, q7 },
        { "Dominantes secundarias", "V7/VII", 5, q7 },
        { "Prestados", "IV",  5, qMaj },
        { "Prestados", "I",   0, qMaj },
        { "Prestados", "ii",  2, qMin },
        { "Prestados", "bII", 1, qMaj },
        { "Disminuidos de paso", "vii°7", 11, qDim7 },
        { "Disminuidos de paso", "#iv°7", 6, qDim7 },
        { "Disminuidos de paso", "ii°7",  2, qDim7 },
        { "Color", "Vsus4", 7, qSus4 },
        { "Color", "subV7", 1, q7 },
        { "Color", "i(maj7)", 0, qMaj7 },
    };
    return table == 0 ? major : minor;
}

Chord customChord (int keyPc, int scale, const Alternative& a)
{
    static const std::array<std::vector<int>, 12> shapes {{
        { 0, 4, 7 }, { 0, 3, 7 }, { 0, 3, 6 }, { 0, 4, 8 }, { 0, 4, 7, 10 }, { 0, 4, 7, 11 },
        { 0, 3, 7, 10 }, { 0, 3, 6, 10 }, { 0, 3, 6, 9 }, { 0, 5, 7 }, { 0, 2, 7 }, { 0, 5, 7, 10 } }};
    Chord c;
    // "i(maj7)" in minor: minor triad with a major 7th
    std::vector<int> iv = shapes[(size_t) juce::jlimit (0, 11, a.quality)];
    if (a.quality == qMaj7 && isMinorLike (scale) && a.semis == 0) iv = { 0, 3, 7, 11 };
    c.root = (keyPc + a.semis) % 12;
    c.count = (int) iv.size();
    for (int i = 0; i < c.count; ++i) c.iv[(size_t) i] = iv[(size_t) i];
    c.degree = degreeForPitchClass (keyPc, scale, c.root);
    c.romanText = a.roman;
    return c;
}

std::vector<int> progressionsForGenre (int genre)
{
    std::vector<int> out;
    const auto& lib = library();
    for (int i = 0; i < (int) lib.size(); ++i)
        if (lib[(size_t) i].genre == genre) out.push_back (i);
    return out;
}
}
