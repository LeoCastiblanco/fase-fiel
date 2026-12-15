#include "Patterns.h"

namespace seventy
{
juce::String conditionName (int c)
{
    static const char* names[numConditions] = { "SIEMPRE", "1:2", "2:2", "1:3", "2:3", "3:3",
                                                "1:4", "2:4", "3:4", "4:4", "SOLO EN FILL", "NO EN FILL" };
    return names[juce::jlimit (0, numConditions - 1, c)];
}

uint32_t Step::pack() const
{
    if (vel <= 0) return 0;
    uint32_t v = (uint32_t) juce::jlimit (1, 127, vel);
    v |= (uint32_t) (juce::jlimit (1, 4, ratchet) - 1) << 7;
    v |= (uint32_t) juce::jlimit (0, 15, cond) << 9;
    v |= (uint32_t) (100 - juce::jlimit (0, 100, prob)) << 13;
    v |= ((uint32_t) juce::jlimit (-31, 31, nudge) & 0x3fu) << 20;
    v |= (flam ? 1u : 0u) << 26;
    v |= (colour ? 1u : 0u) << 27;
    v |= (uint32_t) juce::jlimit (0, 3, voice) << 28;
    return v;
}

Step Step::unpack (uint32_t v)
{
    Step s;
    s.vel = (int) (v & 0x7f);
    if (s.vel == 0) return Step {};
    s.ratchet = (int) ((v >> 7) & 3) + 1;
    s.cond = (int) ((v >> 9) & 15);
    s.prob = 100 - (int) ((v >> 13) & 127);
    int n = (int) ((v >> 20) & 0x3f);
    s.nudge = n >= 32 ? n - 64 : n;
    s.flam = ((v >> 26) & 1) != 0;
    s.colour = ((v >> 27) & 1) != 0;
    s.voice = (int) ((v >> 28) & 3);
    return s;
}

Bank::Bank() { clear(); }

void Bank::clear()
{
    for (auto& s : steps) s.store (0, std::memory_order_relaxed);
    for (auto& l : lengths) l.store (16, std::memory_order_relaxed);
}

int Bank::masterLength (int pattern, int slot) const
{
    int m = 1;
    for (int t = 0; t < numTracks; ++t)
        m = juce::jmax (m, length (pattern, slot, t));
    return m;
}

namespace
{
/** One groove written as text: per track 16 characters.
    x = strong, o = medium, g = ghost note, '.' = rest.
    Toms: 1 2 3 (alto / medio / bajo). Conga: a s b (abierta / slap / baja). */
struct Groove { const char* rows[numTracks]; };

void write (Bank& b, int pattern, int slot, const Groove& g)
{
    for (int t = 0; t < numTracks; ++t)
    {
        const char* r = g.rows[t];
        for (int i = 0; i < 16; ++i)
        {
            Step s;
            const char c = (r != nullptr && (int) strlen (r) > i) ? r[i] : '.';
            switch (c)
            {
                case 'x': s.vel = 120; break;
                case 'o': s.vel = 84; break;
                case 'g': s.vel = 38; break;
                case '1': s.vel = 104; s.voice = 0; break;
                case '2': s.vel = 104; s.voice = 1; break;
                case '3': s.vel = 108; s.voice = 2; break;
                case 'a': s.vel = 90; s.voice = 0; break;
                case 's': s.vel = 96; s.voice = 1; break;
                case 'b': s.vel = 90; s.voice = 2; break;
                default: break;
            }
            b.set (pattern, slot, t, i, s);
        }
    }
}

//                     BOMBO               REDOBLANTE          CROSS-STICK         HI-HAT              HAT ABIERTO         TOMS                CONGA               PANDERETA
const Groove grooves[] = {
    { "x.....x...x..o..", "....x..g.g..x..g", "................", "xoxoxoxoxoxoxo.o", "..............x.", "................", "...a.....a...s..", "................" }, // A funk 70s
    { "x...x...x...x...", "....x.......x...", "................", "o.o.o.o.o.o.o.o.", "..x...x...x...x.", "................", "................", "....x.......x..." }, // B disco
    { "x.....x.x.......", "....x.......x...", "..............g.", "x.o.x.o.x.o.x.o.", "................", "................", "................", "....x.......x..." }, // C garaje 60s
    { "x.......x.x.....", "........x.......", "................", "x.o.x.o.x.o.x.o.", "................", "................", "................", "................" }, // D balada seca (half-time)
    { "x.....x.x.....x.", "....x.......x...", "................", "x.x.x.x.x.x.x.x.", "................", "................", "................", "o.o.o.o.o.o.o.o." }, // E indie recto
    { "x..x..x...x..x..", "....x..g....x.g.", "................", "x.ox.ox.ox.ox.o.", "................", "................", "................", "................" }, // F shuffle funk
    { "x..o....x..o....", "................", "x..x..x...x..x..", "oooooooooooooooo", "................", "................", "a..s.a..a..s.a.b", "................" }, // G latin / bossa
    { "x.x...x...x..x..", "....x..g.g.gx..g", "................", "xoxoxoxoxoxoxoxo", ".......x........", "................", "................", "................" }, // H break 70s
};

const Groove fills[] = {
    { "x.....x...x.....", "....x..g.g..x.xx", "................", "xoxoxoxoxoxo....", "................", "............1.2.", "................", "................" },
    { "x...x...x...x...", "....x.......xoxx", "................", "o.o.o.o.o.o.....", "..x...x...x.....", "................", "................", "....x.......x..." },
    { "x.....x.........", "....x...xoxoxxxx", "................", "x.o.x.o.........", "................", "................", "................", "....x..........." },
    { "x.......x.......", "........x.......", "................", "x.o.x.o.x.......", "................", "..........1.2.33", "................", "................" },
    { "x.....x.x.......", "....x.......x...", "................", "x.x.x.x.x.x.....", "................", "............1233", "................", "o.o.o.o.o.o....." },
    { "x..x..x...x.....", "....x..g....xoxx", "................", "x.ox.ox.ox.o....", "................", "................", "................", "................" },
    { "x..o....x..o....", "................", "x..x..x...x.....", "oooooooooooo....", "................", "................", "a..s.a..a..sssss", "................" },
    { "x.x...x...x.....", "....x..g.g.gx.xx", "................", "xoxoxoxoxoxo....", "................", "..............33", "................", "................" },
};
} // namespace

void Bank::loadFactory()
{
    clear();
    const int n = (int) (sizeof (grooves) / sizeof (grooves[0]));
    for (int p = 0; p < n; ++p)
    {
        for (int slot = 0; slot < 4; ++slot)
            write (*this, p, slot, grooves[p]);
        write (*this, p, fillSlot, fills[p]);
        // VAR 2: a busier version (ghost notes and an open hat at the end)
        auto addIfEmpty = [&] (int t, int step, int vel)
        {
            if (! get (p, 1, t, step).on()) { Step s; s.vel = vel; set (p, 1, t, step, s); }
        };
        addIfEmpty (snare, 7, 34);
        addIfEmpty (snare, 10, 30);
        addIfEmpty (kick, 14, 80);
        addIfEmpty (openHat, 14, 84);
        // VAR 3: the snare on the 4 becomes a short roll
        if (get (p, 2, snare, 12).on()) { auto s = get (p, 2, snare, 12); s.ratchet = 2; set (p, 2, snare, 12, s); }
        // VAR 4: sparser hats (only the beats)
        for (int i = 0; i < 16; ++i)
            if (i % 4 != 0 && get (p, 3, hat, i).on()) set (p, 3, hat, i, Step {});
    }
}

juce::MemoryBlock Bank::toMemory() const
{
    juce::MemoryOutputStream os;
    os.writeInt (0x53455631);           // "SEV1"
    os.writeInt (totalSteps);
    for (int i = 0; i < totalSteps; ++i)
        if (const auto v = raw (i)) { os.writeInt (i); os.writeInt ((int) v); }
    os.writeInt (-1);
    for (auto& l : lengths) os.writeByte ((char) l.load());
    return os.getMemoryBlock();
}

bool Bank::fromMemory (const juce::MemoryBlock& mb)
{
    juce::MemoryInputStream is (mb, false);
    if (is.readInt() != 0x53455631 || is.readInt() != totalSteps) return false;
    for (auto& s : steps) s.store (0);
    for (;;)
    {
        const int i = is.readInt();
        if (i < 0 || i >= totalSteps || is.isExhausted()) break;
        setRaw (i, (uint32_t) is.readInt());
    }
    for (auto& l : lengths)
        l.store (juce::jlimit (1, maxSteps, (int) (uint8_t) is.readByte()));
    return true;
}

std::vector<bool> spreadHits (int hits, int n, int rotate)
{
    n = juce::jlimit (1, maxSteps, n);
    hits = juce::jlimit (0, n, hits);
    std::vector<bool> out ((size_t) n, false);
    if (hits == 0) return out;
    for (int i = 0; i < n; ++i)
    {
        if ((i * hits) % n < hits)   // first hit always on step 1 (before rotating)
            out[(size_t) (((i + rotate) % n + n) % n)] = true;
    }
    return out;
}
} // namespace seventy
