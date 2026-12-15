// Patterns — the sequencer's data. 16 patterns (A..P), each with 4 variations and a
// fill, 8 tracks of up to 64 steps. Every step is packed in one atomic 32-bit word so
// the audio thread can read while the interface edits, without locks.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include "DrumSynth.h"

namespace seventy
{
constexpr int numPatterns = 16, numSlots = 5, fillSlot = 4, maxSteps = 64;
constexpr int numConditions = 12;
juce::String conditionName (int c);   // "SIEMPRE", "1:2", ..., "SOLO EN FILL", "NO EN FILL"

/** One step. All zeros = an empty step. */
struct Step
{
    int vel = 0;         // 0 = off, 1..127
    int ratchet = 1;     // 1..4 hits inside the step
    int cond = 0;        // see conditionName
    int prob = 100;      // 0..100 %
    int nudge = 0;       // -31..31 ms (MOVER)
    bool flam = false;
    bool colour = false; // play the COLOR version of the sound on this step
    int voice = 0;       // toms: alto/medio/bajo; conga: abierta/slap/baja

    bool on() const { return vel > 0; }
    uint32_t pack() const;
    static Step unpack (uint32_t);
    bool operator== (const Step& o) const { return pack() == o.pack(); }
};

class Bank
{
public:
    Bank();
    static int index (int pattern, int slot, int track, int step)
    {
        return ((pattern * numSlots + slot) * numTracks + track) * maxSteps + step;
    }
    static int lenIndex (int pattern, int slot, int track) { return (pattern * numSlots + slot) * numTracks + track; }

    Step get (int pattern, int slot, int track, int step) const
    {
        return Step::unpack (steps[(size_t) index (pattern, slot, track, step)].load (std::memory_order_relaxed));
    }
    uint32_t raw (int i) const { return steps[(size_t) i].load (std::memory_order_relaxed); }
    void setRaw (int i, uint32_t v) { steps[(size_t) i].store (v, std::memory_order_relaxed); }
    void set (int pattern, int slot, int track, int step, const Step& s) { setRaw (index (pattern, slot, track, step), s.pack()); }

    int length (int pattern, int slot, int track) const { return lengths[(size_t) lenIndex (pattern, slot, track)].load (std::memory_order_relaxed); }
    void setLength (int pattern, int slot, int track, int len) { lengths[(size_t) lenIndex (pattern, slot, track)].store (juce::jlimit (1, maxSteps, len)); }
    /** The longest track: when the pattern as a whole starts again. */
    int masterLength (int pattern, int slot) const;

    void clear();
    void loadFactory();

    juce::MemoryBlock toMemory() const;
    bool fromMemory (const juce::MemoryBlock&);

    static constexpr int totalSteps = numPatterns * numSlots * numTracks * maxSteps;
    static constexpr int totalLengths = numPatterns * numSlots * numTracks;

private:
    std::array<std::atomic<uint32_t>, totalSteps> steps;
    std::array<std::atomic<int>, totalLengths> lengths;
};

/** "Repartir": k hits spread as evenly as possible over n steps, rotated. */
std::vector<bool> spreadHits (int hits, int steps, int rotate);
} // namespace seventy
