// StrumEngine.h — strum engine (from LACH Strummer), used by LACH Mellow to strum chords.
// Notes that arrive together (a chord) are collected for a few milliseconds,
// sorted by pitch and sent out one after another, like a hand strumming.
// Note lengths are kept: every note-off is moved by the same delay as its note-on.
// Everything else (CC, pitch bend, sustain...) passes straight through.
// Chords whose notes all arrive at the same sample (MIDI clips) start right away; notes played by
// hand are gathered for a few ms first, so a single played note starts up to 12 ms later.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>

namespace strum
{
enum Direction { Up = 0, Down, Alternate, Groove, Random };

struct Settings
{
    bool   active     = true;
    double totalMs    = 40.0;  // time from the first to the last note of the chord
    int    direction  = Up;
    float  curve      = 0.0f;  // -1..1: negative = starts fast and slows down, positive = speeds up
    float  velocity   = 0.0f;  // -1..1: later notes softer (negative) or louder (positive)
    float  humanize   = 0.0f;  // 0..1
    bool   chordsOnly = true;  // a single note passes untouched
};

/** Position (0..1 of the total time) of note i of n, with the curve applied. */
inline double onsetFraction (int i, int n, float curve)
{
    if (n <= 1) return 0.0;
    const double x = (double) i / (double) (n - 1);
    const double p = std::pow (3.0, -(double) curve);   // curve +1 -> p = 1/3 (big gaps first, then faster)
    return std::pow (x, p);
}

/** What the screen shows: the last chord that was strummed. */
struct Snapshot
{
    static constexpr int maxNotes = 16;
    int count = 0;
    std::array<int, maxNotes> notes {};       // sorted low -> high
    std::array<float, maxNotes> velocity {};  // 0..1, input velocity
    bool up = true;
    int serial = 0;
};

class Engine
{
public:
    static constexpr double groupWindowMs = 12.0; // notes this close together are one chord

    void prepare (double sampleRate);
    void reset();

    /** Processes one block in place. ppq/bpm come from the DAW (hasPpq false when unknown). */
    void process (juce::MidiBuffer& midi, int numSamples, const Settings& s,
                  double ppqAtBlockStart, double bpm, bool hasPpq);

    /** Copy of the last strummed chord (thread safe, for the screen). */
    Snapshot snapshot() const;

    // For the output meter (read and reset by the editor).
    std::atomic<float> lastVelocity { 0.0f };
    std::atomic<bool>  hit127 { false };

private:
    struct Ev { juce::int64 time; bool on; int ch, note; juce::uint8 vel; juce::uint32 seq; };
    struct Entry { int ch, note; juce::uint8 vel; juce::int64 arrival, offArrival; };

    void push (juce::int64 time, bool on, int ch, int note, juce::uint8 vel);
    void closeGroup (juce::int64 at, const Settings& s);
    void handleNoteOff (juce::int64 t, int ch, int note);
    void panic (juce::int64 t);
    bool sameInstant() const;      // every note of the group arrived at the same sample (a DAW clip chord)

    double sr = 48000.0;
    juce::int64 clock = 0;
    juce::uint32 seqCounter = 0;

    std::array<Ev, 2048> queue {};
    int queued = 0;

    std::array<Entry, 32> group {};
    int groupCount = 0;
    juce::int64 groupStart = 0;

    std::array<std::array<juce::int64, 128>, 16> scheduledOn {};   // -1 = none
    std::array<std::array<juce::int64, 128>, 16> arrivalAt {};

    bool nextUp = true;      // for ALTERNATE
    double blockPpq = 0.0, blockBpm = 120.0; bool blockHasPpq = false;
    juce::Random rng { 1234 };

    juce::MidiBuffer passThrough;
    mutable juce::SpinLock snapLock;
    Snapshot snap;
};
} // namespace strum
