#pragma once

#include <juce_core/juce_core.h>
#include <atomic>
#include <cstdint>
#include <vector>

/** Pimp My Level: the analysis and the volume curve.

    The plugin never cuts or processes the voice: it only multiplies it by a smooth volume
    curve, like riding the fader by hand. This file decides that curve.

    1. analyse(): looks at the whole take every 5 ms and decides for each moment whether it
       is voice, a breath, or silence, and how loud the voice is there (as the ear hears it).
    2. computeCurve(): builds the volume curve (in dB, one value every 5 ms) that brings the
       voice to one level, leaves breaths and silences as they were (or moves breaths by the
       RESPIRACIONES amount), and moves smoothly, never in jumps. */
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
    };

    struct Analysis
    {
        double sampleRate = 0.0;
        int hop = 0;                       // samples per frame
        juce::int64 length = 0;            // samples analysed
        std::vector<float> envelope;       // dB: how loud the syllable around each frame is
        std::vector<std::uint8_t> kind;    // Kind per frame
        std::vector<std::uint8_t> peak;    // waveform overview per frame (0..255, dB scale)
        std::vector<Segment> segments;     // every unpitched run (breaths and consonants)
        float referenceDb = -20.0f;        // typical loudness of the voice in this take

        bool isValid() const noexcept { return hop > 0 && ! envelope.empty() && envelope.size() == kind.size(); }
        int numFrames() const noexcept { return (int) envelope.size(); }

        /** Is this frame part of a breath (with the current breath/voice choices)? */
        std::vector<std::uint8_t> breathMask() const;
        int segmentAtFrame (int frame) const;

        juce::MemoryBlock toMemory() const;
        static Analysis fromMemory (const juce::MemoryBlock&);
    };

    struct Settings
    {
        float amount = 1.0f;       // CUANTO: 0 = untouched, 1 = totally flat
        float levelDb = 0.0f;      // NIVEL: where the voice ends up, relative to the take's typical level
        float breathDb = 0.0f;     // RESPIRACIONES: change for every breath (<= -60 means mute)
        float maxBoostDb = 18.0f;
        float maxCutDb = 18.0f;
        float smoothMs = 25.0f;    // how fast the curve may move inside a phrase
    };

    Analysis analyse (const float* mono, juce::int64 length, double sampleRate, CancelFlag* cancel = nullptr);

    /** The volume curve in dB, one value per frame (frame f is centred on sample (f + 0.5) * hop). */
    std::vector<float> computeCurve (const Analysis&, const Settings&);

    /** Peak to 0..255 for the overview, and back. */
    std::uint8_t encodePeak (float linear) noexcept;
    float decodePeak (std::uint8_t) noexcept;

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
