#pragma once

#include <array>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

/** The sound of LACH Chords: our own polyphonic synth with three engines (analog-style,
    FM and electric piano), a mono bass voice, and a warm effects chain
    (chorus, tape, delay, reverb). */
namespace Sound
{
    enum Engine : int { analog = 0, fm, epiano };

    struct Params
    {
        int engine = analog;
        int wave1 = 0, wave2 = 0, osc2Oct = 1;           // waves: saw, square, triangle, sine; oct: -1/0/+1 -> 0/1/2
        float detune = 7.0f, oscMix = 0.5f, sub = 0.0f, noise = 0.0f;
        float fmRatio = 1.0f, fmIndex = 2.0f, fmDecay = 0.8f, fmFeedback = 0.0f;
        float epHard = 0.5f, epBell = 0.3f;
        float cutoff = 4000.0f, reso = 0.2f, filterEnv = 0.3f;
        float ampA = 0.01f, ampD = 0.3f, ampS = 0.8f, ampR = 0.4f;
        float filA = 0.01f, filD = 0.4f, filS = 0.3f, filR = 0.4f;
        float lfoRate = 4.0f, vibrato = 0.0f, lfoFilter = 0.0f, tremolo = 0.0f;
        float analogDrift = 0.3f, velSens = 0.5f, width = 0.5f;
        int bassType = 0;
        float bassLevelDb = -6.0f;
    };

    struct FxParams
    {
        float chorusMix = 0.2f, chorusRate = 0.6f, chorusDepth = 0.3f;
        float tapeDrive = 0.2f, tapeWow = 0.2f, tone = 0.8f;
        float delayMix = 0.0f, delayFb = 0.3f;
        int delayDiv = 3;                                  // index into delayDivisions()
        float reverbMix = 0.2f, reverbSize = 0.5f;
        float volumeDb = 0.0f;
    };

    juce::StringArray waveNames();
    juce::StringArray engineNames();
    juce::StringArray bassTypeNames();
    juce::StringArray fmRatioNames();
    float fmRatioValue (int index);
    juce::StringArray delayDivisionNames();
    double delayDivisionBeats (int index);

    //==========================================================================
    class Voice
    {
    public:
        void prepare (double sampleRate);
        void start (int note, float velocity, const Params&, juce::Random&, float attackCap = -1.0f, float gain = 1.0f);
        /** Plays the same note again on a voice that is still sounding: oscillators, filter and pan keep
            going and the envelopes rise again from where they are, so a repeated note (RITMO, arpeggio)
            never clicks. */
        void retrigger (float velocity, const Params&, float attackCap = -1.0f, float gain = 1.0f);
        void release();
        void kill() { active = false; }
        /** Quick (~8 ms) fade to silence, used when this voice is stolen or retriggered. */
        void beginFade() { fadeStep = (float) (1.0 / (0.008 * sr)); held = false; }
        bool isFading() const { return fadeStep > 0.0f; }
        void render (float* left, float* right, int numSamples, const Params&);

        bool active = false, held = false;
        float fadeGain = 1.0f, fadeStep = 0.0f;
        float attackCap = -1.0f, noteGain = 1.0f;   // arpeggio notes: attack that fits the note, level boost
        int note = -1;
        juce::uint32 age = 0;

    private:
        double sr = 44100.0;
        float vel = 1.0f, pan = 0.0f, driftCents = 0.0f;
        double ph1 = 0, ph2 = 0, phSub = 0, phMod = 0, phBell = 0, phLfo = 0, phDrift = 0;
        float modPrev = 0.0f, idxEnv = 1.0f, bellEnv = 1.0f, hammerEnv = 1.0f;
        float velSm = 1.0f, gainSm = 1.0f, ampSm = 0.0f;   // ampSm: envelope with rounded corners (~1 ms)          // glide to a new velocity / level on a re-strike
        float idxInc = 0.0f, bellInc = 0.0f, hammerInc = 0.0f; int strikeLeft = 0;   // 2 ms rise of the FM / bell strike
        float ic1eq = 0, ic2eq = 0, ic1eqB = 0, ic2eqB = 0;    // filter state (2 x 12 dB)
        float g = 0.1f, k = 1.0f;
        int coefCounter = 0;
        juce::ADSR amp, fenv;
        juce::Random rnd;

        /** Knob values glided over ~20 ms so moving them never clicks or "zips". */
        struct Smoothed { float oscMix = 0, sub = 0, noise = 0, fmIndex = 0, tremolo = 0, logCutoff = 0, reso = 0; };
        Smoothed sm;
        float smCoef = 0.0f;
        void snapSmoothed (const Params&) noexcept;
        void stepSmoothed (const Params&) noexcept;
    };

    class BassVoice
    {
    public:
        void prepare (double sampleRate);
        void start (int note, float velocity, int type);
        void release (int note);
        void kill() { env.reset(); note = -1; fadeStep = 0.0f; fadeGain = 1.0f; }
        void beginFade() { fadeStep = (float) (1.0 / (0.008 * sr)); }
        bool isActive() const { return env.isActive(); }
        void render (float* left, float* right, int numSamples, const Params&);
        float fadeGain = 1.0f, fadeStep = 0.0f;

    private:
        double sr = 44100.0, ph = 0;
        int note = -1, type = 0;
        float vel = 1.0f, pitchEnv = 0.0f, decayEnv = 1.0f, lp = 0.0f, filtEnv = 0.0f, levelSm = -1.0f;
        juce::ADSR env;
    };

    //==========================================================================
    class Synth
    {
    public:
        static constexpr int numVoices = 16;

        void prepare (double sampleRate);
        void setParams (const Params& p) { params = p; }
        /** attackCap (seconds, < 0 = none) keeps short arpeggio notes from ending inside a slow attack;
            gain lifts single arpeggio notes to the level of a full chord. */
        void noteOn (int note, float velocity, float attackCap = -1.0f, float gain = 1.0f);
        void noteOff (int note);
        void bassOn (int note, float velocity);
        void bassOff (int note);
        void allNotesOff();
        void reset();
        /** Adds synth (chords) to synthL/R and bass to bassL/R. */
        void render (float* synthL, float* synthR, float* bassL, float* bassR, int numSamples);

    private:
        Params params;
        std::array<Voice, numVoices> voices;
        std::array<Voice, numVoices> ghosts;   // stolen voices fading out (no clicks)
        BassVoice bass, bassGhost;
        void ghost (const Voice&);
        juce::uint32 counter = 0;
        juce::Random rnd;
    };

    //==========================================================================
    class Effects
    {
    public:
        void prepare (double sampleRate, int maxBlock);
        void reset();
        /** Processes the chord synth in place, then mixes in the bass and applies volume. */
        void process (juce::AudioBuffer<float>& synth, const juce::AudioBuffer<float>& bassBuf,
                      int numSamples, const FxParams&, double bpm);

    private:
        double sr = 44100.0;
        juce::dsp::Chorus<float> chorus;
        juce::Reverb reverb;
        std::vector<float> tapeL, tapeR, dlyL, dlyR;
        int tapePos = 0, dlyPos = 0;
        double wowPh = 0, flutPh = 0;
        float toneL = 0, toneR = 0, fbLpL = 0, fbLpR = 0;
        juce::SmoothedValue<float> volume, delayTime;
        // Glided effect knobs (no zipper noise) + delay that rings out when turned off.
        juce::SmoothedValue<float> tapeDriveSm, tapeWowSm, toneSm, delayMixSm, delayFbSm, delayIn;
        float delayHoldMix = 0.0f, delayHoldFb = 0.3f, delayTail = 0.0f;
    };
}
