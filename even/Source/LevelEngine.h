#pragma once

#include <juce_core/juce_core.h>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <vector>

/** Instrument leveler: the analysis and the volume curve.

    The plugin never cuts or processes the instrument: it only multiplies it by a smooth
    volume curve, like riding the fader by hand. This file decides that curve.

    1. analyse(): looks at the whole take every 5 ms: is something playing or is it a pause,
       and how loud is it (as the ear hears it). Pitch does not matter, so chords, distorted
       guitars and noisy sounds work too.
    2. computeCurve(): builds the volume curve (in dB, one value every 5 ms) that brings every
       note to one level, keeps each note's natural decay, leaves pauses as they were, and
       moves smoothly, never in jumps. */
namespace LevelEngine
{
    using CancelFlag = std::atomic<bool>;

    constexpr double hopSeconds = 0.005;

    enum Kind : std::uint8_t { silence = 0, voiced = 1, unvoiced = 2 };

    /** A run of noisy (unpitched) sound: a breath or a consonant like s, f, sh. */
    struct Segment
    {
        int start = 0, end = 0;   // frames [start, end)
        bool breath = false;      // detected (or set by hand) as a breath
        bool manual = false;      // the user changed breath/voice by hand
        float offsetDb = 0.0f;    // extra volume for this breath only (set by hand)
        bool user = false;        // a piece of the voice cut out by hand (Alt + click): its offset
                                  // goes on top of the leveling; not a breath nor a consonant
    };


    struct Analysis
    {
        double sampleRate = 0.0;
        int hop = 0;                       // samples per frame
        juce::int64 length = 0;            // samples analysed
        std::vector<float> envelope;       // dB: how loud the syllable around each frame is (AUTO speed)
        std::vector<float> loud;           // dB: loudness around each frame (~45 ms, as the ear hears it)
        std::vector<std::uint8_t> bright;  // unused here (kept so the code shared with LACH Level stays the same)
        std::vector<std::uint8_t> onset;   // 1 where a new note / strum / hit starts
        std::vector<std::uint8_t> kind;    // Kind per frame
        std::vector<std::uint8_t> peak;    // waveform overview per frame (0..255, dB scale)
        std::vector<Segment> segments;     // every unpitched run (breaths and consonants)
        float referenceDb = -20.0f;        // typical loudness of the voice in this take
        std::vector<float> handDb;         // dB drawn by hand on the white line (Cmd + drag), on top of everything; empty = none

        bool isValid() const noexcept { return hop > 0 && ! envelope.empty() && envelope.size() == kind.size(); }
        int numFrames() const noexcept { return (int) envelope.size(); }

        /** Is this frame part of a breath (with the current breath/voice choices)? */
        std::vector<std::uint8_t> breathMask() const;
        int segmentAtFrame (int frame) const;

        juce::MemoryBlock toMemory() const;
        static Analysis fromMemory (const juce::MemoryBlock&);
    };

    /** The phrase around a frame: up to a pause (60 ms of silence) or a piece already cut by
        hand. Dragging the yellow voice without cutting moves this whole stretch. */
    void phraseAround (const Analysis& a, int frame, int& start, int& end);

    struct Settings
    {
        float amount = 1.0f;       // CUANTO: 0 = untouched, 1 = totally flat
        float levelDb = 0.0f;      // NIVEL: where the instrument ends up, relative to the take's typical level
        float maxBoostDb = 18.0f;
        float maxCutDb = 18.0f;
        int speed = 1;             // VELOCIDAD: 0 = LENTO (by phrase), 1 = AUTO, 2 = RAPIDO (note by note)
    };

    enum Speed { slow = 0, autoSpeed = 1, fast = 2 };

    /** Brightness (share above 4 kHz, 0..255) from which an unpitched sound counts as an "s". */
    constexpr std::uint8_t sibilantBright = 115;

    /** Frames where a new note / strum / hit starts. */
    std::vector<std::uint8_t> findOnsets (const Analysis&);

    /** The level of the note playing at each frame, for a VELOCIDAD setting. */
    std::vector<float> syllableEnvelope (const Analysis&, int speed);

    /** Is this frame an "s"-like hiss (unpitched, bright, not a breath)? */
    bool isSibilantFrame (const Analysis&, int frame) noexcept;

    Analysis analyse (const float* mono, juce::int64 length, double sampleRate, CancelFlag* cancel = nullptr);

    /** The volume curve in dB, one value per frame (frame f is centred on sample (f + 0.5) * hop). */
    std::vector<float> computeCurve (const Analysis&, const Settings&);

    /** Peak to 0..255 for the overview, and back. */
    std::uint8_t encodePeak (float linear) noexcept;
    float decodePeak (std::uint8_t) noexcept;

    /** TRANSIENTES: a gain-only transient shaper. It compares a fast and a slow follower of
        the level; their difference is large only at the start of a note, so that moment is
        made louder (amount > 0) or softer (amount < 0). At 0 it does nothing at all. */
    struct TransientShaper
    {
        void prepare (double sr) noexcept
        {
            auto coef = [sr] (double ms) { return (float) std::exp (-1.0 / (sr * ms * 0.001)); };
            pre = coef (4.0); fastA = coef (1.0); slowA = coef (30.0); rel = coef (120.0); smooth = coef (1.0);
            e = fast = slow = 0.0f; gDb = 0.0f;
        }

        void process (float* const* ch, int numCh, int n, float amount) noexcept
        {
            if (numCh <= 0) return;
            const bool idle = std::abs (amount) < 0.005f;
            if (idle && std::abs (gDb) < 0.001f) { e = fast = slow = 0.0f; gDb = 0.0f; return; }
            for (int i = 0; i < n; ++i)
            {
                float x = ch[0][i] * ch[0][i];
                if (numCh > 1) x = juce::jmax (x, ch[1][i] * ch[1][i]);
                e = pre * e + (1.0f - pre) * x;                 // energy, without the ripple of each wave
                fast = e > fast ? fastA * fast + (1.0f - fastA) * e : rel * fast + (1.0f - rel) * e;
                slow = e > slow ? slowA * slow + (1.0f - slowA) * e : rel * slow + (1.0f - rel) * e;
                float want = 0.0f;
                if (! idle && slow > 1.0e-9f)
                {
                    const float diff = 10.0f * std::log10 ((fast + 1.0e-12f) / (slow + 1.0e-12f));
                    want = juce::jlimit (-12.0f, 12.0f, amount * juce::jmax (0.0f, diff - 1.0f));
                }
                gDb = smooth * gDb + (1.0f - smooth) * want;
                if (std::abs (gDb) > 1.0e-4f)
                {
                    const float g = std::pow (10.0f, gDb / 20.0f);
                    for (int c = 0; c < numCh; ++c) ch[c][i] *= g;
                }
            }
        }

        float pre = 0, e = 0, fastA = 0, slowA = 0, rel = 0, smooth = 0, fast = 0, slow = 0, gDb = 0;
    };

    /** Linear gain at a sample, interpolated between frames. */
    inline float gainAt (const std::vector<float>& linGain, int hop, juce::int64 sample) noexcept
    {
        const int n = (int) linGain.size();
        if (n == 0) return 1.0f;
        const double pos = (double) sample / (double) hop - 0.5;
        if (pos <= 0.0) return linGain.front();
        const int i = (int) pos;
        if (i >= n - 1) return linGain.back();
        const float t = (float) (pos - i);
        const float a = linGain[(size_t) i], b = linGain[(size_t) i + 1];
        return a == b ? a : a + t * (b - a);
    }
}
