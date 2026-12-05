#pragma once

#include <cstdint>
#include <vector>
#include <functional>
#include <limits>
#include <cmath>
#include <map>
#include <algorithm>

/** The editing brain of Pimp My Drums, with no plugin code in it (so the tests can drive it).

    The golden rule: ONE edit map for the whole kit. Every track is cut at the same points
    and every piece is moved by exactly the same whole number of samples, so the timing
    between microphones (= the phase between them) stays exactly as it was recorded.

    How a hit is moved:
      - The cut goes a few ms BEFORE the hit (never on the attack).
      - Hit moved earlier (overlap): the piece before it is shortened.
      - Hit moved later (gap): the gap is filled with the tail of the hit before it
        (the audio just before the cut), never with silence and never with the next attack.
      - At each cut a short crossfade joins the two pieces. Its curve adapts per track to
        the sound under it (constant power on noisy tails like a crash, constant gain on
        tonal tails like a kick), so there is no click and no volume dip. The curve never
        changes timing, so phase is not affected. */
namespace DrumEngine
{
    using int64 = long long; // same type as juce::int64

    /** The song grid: tempo plus one known point (sample position <-> quarter notes). */
    struct Grid
    {
        double sampleRate = 44100.0;
        double bpm = 120.0;
        int64 anchorSample = 0;
        double anchorPpq = 0.0;
        int division = 16;          // 4 = quarter notes, 8 = eighths, 16 = sixteenths, 32 = thirty-seconds
        int feel = 0;               // 0 = straight (recto), 1 = triplets (tresillo), 2 = auto (per beat)

        double samplesPerQuarter() const { return sampleRate * 60.0 / bpm; }
        /** Grid step in quarter notes: straight, or the triplet of the same figure (3 in the time of 2). */
        double stepQuarters (bool triplet) const { return 4.0 / division * (triplet ? 2.0 / 3.0 : 1.0); }
        double samplesPerStep() const    { return samplesPerQuarter() * stepQuarters (feel == 1); }
        /** AUTO decides straight or triplet for each stretch this long (quarter notes):
            one beat, or two for quarter-note triplets. */
        double windowQuarters() const { return std::max (1.0, 2.0 * stepQuarters (false)); }
        int64 windowOf (double ppq) const { return (int64) std::floor (ppq / windowQuarters() + 1.0e-9); }
        int64 nearestOn (int64 sample, bool triplet) const;
        double ppqAt (double sample) const { return anchorPpq + (sample - (double) anchorSample) / samplesPerQuarter(); }
        double sampleAtPpq (double ppq) const { return (double) anchorSample + (ppq - anchorPpq) * samplesPerQuarter(); }
        int64 nearestStep (int64 sample) const;
    };

    struct Hit
    {
        int64 onset = 0;     // where the hit starts (earliest guide microphone)
        int64 target = 0;    // the grid line it belongs to
        int shift = 0;       // how far it actually moves (samples, + = later)
        int64 cut = 0;       // where the kit is cut (source position)
        bool moved = false;  // false = left alone (too close to the grid or would collide)
        int64 anchor = 0;    // the strongest hit of the group: the one that lands on the target
        bool manual = false; // the target was chosen by hand (dragging the arrow)
        bool first = false;  // first hit of its group (one arrow per group)
        int64 key = 0;       // the group's first onset (ManualTargets key)
    };

    /** Targets chosen by hand: first onset of a hit group -> where it should land. */
    using ManualTargets = std::map<int64, int64>;

    /** One piece of the output: from output position 'start' on, the source is read
        'shift' samples earlier (out[t] = in[t - shift]). */
    struct Segment
    {
        int64 start;
        int shift;
    };

    struct EditMap
    {
        int64 regionStart = 0, regionEnd = 0;   // the part of the song that was recorded
        std::vector<Segment> segments;          // segments[0].start is the lowest int64
        std::vector<Hit> hits;
        int crossfade = 0;                      // samples
        double sampleRate = 44100.0;
        Grid grid;
        std::vector<int64> tripletWindows;      // AUTO: the beats that were played as triplets (sorted)
        bool isTripletWindow (int64 w) const;
        float amount = 1.0f;
        int numMoved = 0;
        int manualVersion = 0;                  // which set of hand-placed targets it was built with

        bool isValid() const { return regionEnd > regionStart && ! segments.empty(); }
        /** Index of the segment that plays at output position t. */
        size_t segmentAt (int64 t) const;
        /** Output position where a source position ends up (for drawing). */
        int64 shiftAt (int64 t) const { return segments.empty() ? 0 : segments[segmentAt (t)].shift; }
    };

    //==============================================================================
    struct DetectSettings
    {
        float riseDb = 7.0f;          // how much louder than just before a hit must be
        float rangeDb = 30.0f;        // hits quieter than (loudest - this) are ignored
        double minGapSeconds = 0.035; // two hits closer than this count as one
    };

    /** A hit found in a microphone: where it starts and how loud it is compared with the
        loudest hit of that microphone (0 dB = loudest, -20 = a ghost note or bleed). */
    struct Onset
    {
        int64 pos = 0;
        float strengthDb = 0.0f;
        int64 cut = 0;   // where to cut before it (0 = a fixed 5 ms before)
        int64 lead = 0;  // earliest attack of this same hit in any microphone (0 = pos)
    };

    /** How busy the whole kit is at each moment (high frequencies, every microphone
        counted equally), so cuts can go where nothing else is starting. */
    struct Activity
    {
        int64 start = 0;
        int hop = 32;
        std::vector<float> env;
        float at (int64 pos) const
        {
            const auto f = (pos - start) / hop;
            return (f >= 0 && f < (int64) env.size()) ? env[(size_t) f] : 0.0f;
        }
    };
    Activity makeActivity (int64 start, int64 end, int hop = 32);
    void addTrackActivity (Activity&, const std::function<float (int64)>& read);

    /** Picks the cut before every hit: 2..20 ms before it, where all the microphones are
        quietest (so a hi-hat or a tom starting just before is never cut in half). */
    void chooseCuts (std::vector<Onset>& onsets, const Activity&, double sampleRate);

    /** Hits on the SIGUE microphones that start a little before a guide hit (a flam, a
        roll, a hi-hat played early) belong to it: the cut must go before them too, or
        their attack would be split off and left behind. Sets Onset::lead. */
    void addLeadingHits (std::vector<Onset>& onsets, const std::vector<std::vector<Onset>>& otherTracks,
                         double sampleRate);

    /** Finds the hits in one microphone. Positions are relative to x[0]. */
    std::vector<Onset> detectOnsets (const float* x, int64 length, double sampleRate,
                                     const DetectSettings& = {});

    /** Joins the hits of several guide microphones into one list. The same hit arriving at
        two microphones a moment apart (bleed) counts once, at the earliest arrival, with
        the strength of the microphone where it is loudest. */
    std::vector<Onset> mergeOnsets (const std::vector<std::vector<Onset>>& perTrack, double sampleRate,
                                    double windowSeconds = 0.003);

    /** Builds the one edit map for the whole kit. amount: 0 = leave as played, 1 = on the grid.
        Hits that belong to the same grid line (a flam, or a hi-hat played just before the
        kick) move together as one piece, timed by the strongest of them. */
    EditMap buildMap (const std::vector<Onset>& onsets, const Grid& grid, float amount,
                      int64 regionStart, int64 regionEnd, double sampleRate,
                      const ManualTargets* manual = nullptr);

    //==============================================================================
    /** Reads the original audio of one track channel at a song position (0 outside). */
    using Reader = std::function<float (int64)>;

    /** Per-track crossfade shape for every segment boundary: 0 = constant gain (tonal,
        correlated tails), 1 = constant power (noisy tails, cymbals). Measured on the audio
        right under each crossfade. Same length as map.segments (index 0 unused). */
    std::vector<float> measureCrossfadeShapes (const EditMap& map, const Reader& read);

    /** One output sample. 'seg' is a hint (pass segmentAt(t) or the previous value). */
    float renderSample (const EditMap& map, const std::vector<float>& shapes, size_t seg,
                        int64 t, const Reader& read);

    /** Renders n samples from output position 'start' into out. */
    void render (const EditMap& map, const std::vector<float>& shapes, int64 start, int n,
                 const Reader& read, float* out);

    /** The crossfade gains for fraction w (0..1) and shape (0..1). */
    void crossfadeGains (float w, float shape, float& outGain, float& inGain);
}
