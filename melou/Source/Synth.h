#pragma once

#include <array>
#include <vector>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

/** The sound of LACH Melou: our own synth with 3 oscillators + sub + noise, unison,
    a transistor-ladder style 24 dB low-pass filter modelled stage by stage, analog-style
    (exponential) envelopes, mono/legato with glide or 8-voice poly, and an effects chain. */
namespace Sound
{
    enum Wave : int { saw = 0, square, triangle, sine };
    enum Character : int { analog = 0, digital };

    struct OscParams
    {
        int wave = saw;
        int octave = 2;                 // 0..4 = -2..+2 octaves
        float tune = 0.0f;              // semitones, -12..+12
        float shape = 0.0f;             // 0..1 (pulse width, triangle skew, saw colour, sine fold)
        float level = 0.0f;
        float unison = 0.0f;            // 0..1: 1 to 7 detuned copies of this oscillator
    };

    struct Params
    {
        std::array<OscParams, 3> osc;
        float sub = 0.0f; int subOct = 0;            // subOct: 0 = -1 oct, 1 = -2 oct
        float noise = 0.0f, drift = 0.3f;
        bool sync = false; float fm = 0.0f;          // osc 2 synced to osc 1; osc 3 -> osc 1 FM
        int character = analog;
        float cutoff = 2000.0f, reso = 0.2f, filterEnv = 0.4f, drive = 0.3f, keyTrack = 0.5f, lfoFilter = 0.0f;
        float ampA = 0.005f, ampD = 0.3f, ampS = 0.8f, ampR = 0.3f;
        float filA = 0.005f, filD = 0.4f, filS = 0.3f, filR = 0.3f;
        float glide = 0.0f;                          // seconds
        float lfoRate = 5.0f, vibrato = 0.0f;        // vibrato in cents
        float width = 0.5f, velSens = 0.3f;
        // Live controls (not stored in presets)
        float bendSemis = 0.0f, modWheel = 0.0f;
    };

    struct FxParams
    {
        float chorus = 0.0f, delay = 0.0f, reverb = 0.0f, tape = 0.0f;
        int delayDiv = 2;
        float volumeDb = 0.0f;
    };

    juce::StringArray waveNames();
    juce::StringArray octaveNames();
    juce::StringArray delayDivisionNames();
    double delayDivisionBeats (int index);

    //==========================================================================
    /** Analog-style envelope: RC-shaped curves (attack aims past the top like a capacitor
        charging, decay and release fall exponentially). */
    class Envelope
    {
    public:
        void setSampleRate (double s) { sr = s; }
        void set (float a, float d, float s, float r) { att = a; dec = d; sus = s; rel = r; }
        void gate (bool on, bool retrigger);
        void reset() { stage = idle; value = 0.0f; }
        float next();
        bool active() const { return stage != idle; }
    private:
        enum Stage { idle, attack, decay, sustain, release } stage = idle;
        double sr = 44100.0;
        float att = 0.01f, dec = 0.3f, sus = 0.8f, rel = 0.3f, value = 0.0f;
        float coef = 0.0f; int counter = 0;
    };

    /** 4-pole transistor-ladder low-pass: four one-pole stages, each with its own tanh
        saturation, global resonance feedback (self-oscillates near the top), run twice per
        sample (2x oversampled) with the half-sample delay of the original model. */
    class Ladder
    {
    public:
        void setSampleRate (double s) { sr = s; }
        void reset();
        /** cutoff in Hz, reso 0..1 (about 1 = self-oscillation), drive 0..1, clean = no saturation. */
        void setParams (float cutoffHz, float reso, float drive, bool clean);
        float process (float in) noexcept;
    private:
        double sr = 44100.0;
        float tune = 0.1f, resQuad = 0.0f, inGain = 1.0f, outGain = 1.0f;
        bool linear = false;
        float stage[4] {}, stageTanh[3] {}, delay[6] {};
    };

    //==========================================================================
    class Voice
    {
    public:
        static constexpr int maxUnison = 7;
        void prepare (double sampleRate);
        /** legato: keep envelopes running and glide to the new note. */
        void start (int note, float velocity, bool legato, bool glide, const Params&, juce::Random&);
        void release();
        void kill();
        void render (float* left, float* right, int numSamples, const Params&);

        bool active = false, held = false;
        int note = -1;
        juce::uint32 age = 0;

    private:
        double sr = 44100.0;
        float vel = 1.0f, pan = 0.0f;
        double pitch = 60.0, targetPitch = 60.0;     // in semitones (glides)
        std::array<std::array<double, maxUnison>, 3> ph {};
        double phSub = 0.0, phLfo = 0.0;
        std::array<float, 3> drift {}, driftTarget {};
        int driftCounter = 0;
        float noiseLp = 0.0f, dcL = 0.0f, dcR = 0.0f, dcInL = 0.0f, dcInR = 0.0f;
        Envelope amp, fenv;
        Ladder filterL, filterR;
        int coefCounter = 0;
        juce::Random rnd;

        /** Knob values glided over ~20 ms so moving them never clicks or "zips".
            The filter CUTOFF is deliberately NOT smoothed (LEO likes that raw character). */
        struct Smoothed { std::array<float, 3> level {}; float sub = 0, noise = 0, fm = 0, reso = 0, drive = 0; };
        Smoothed sm;
        float smCoef = 0.0f;
        void snapSmoothed (const Params&) noexcept;
        void stepSmoothed (const Params&) noexcept;
    };

    //==========================================================================
    class Synth
    {
    public:
        static constexpr int numVoices = 8;

        void prepare (double sampleRate);
        void setParams (const Params& p) { params = p; }
        void setMono (bool m, bool leg) { if (m != mono) allNotesOff(); mono = m; legato = leg; }
        void noteOn (int note, float velocity);
        void noteOff (int note);
        void allNotesOff();
        void reset();
        void render (float* left, float* right, int numSamples);
        bool isMono() const { return mono; }

    private:
        Params params;
        std::array<Voice, numVoices> voices;
        bool mono = true, legato = true;
        std::array<int, 16> stack {};                // mono: held notes, last on top
        std::array<float, 16> stackVel {};
        int stackSize = 0;
        juce::uint32 counter = 0;
        juce::Random rnd;
    };

    //==========================================================================
    class Effects
    {
    public:
        void prepare (double sampleRate, int maxBlock);
        void reset();
        void process (juce::AudioBuffer<float>& buf, int numSamples, const FxParams&, double bpm);

    private:
        double sr = 44100.0;
        juce::dsp::Chorus<float> chorus;
        juce::Reverb reverb;
        std::vector<float> tapeL, tapeR, dlyL, dlyR;
        int tapePos = 0, dlyPos = 0;
        double wowPh = 0, flutPh = 0;
        float toneL = 0, toneR = 0, fbLpL = 0, fbLpR = 0;
        juce::SmoothedValue<float> volume, delayTime;
        juce::SmoothedValue<float> tapeAmt, delayAmt, delayIn;   // glide the TAPE / DELAY knobs, fade instead of cutting
        bool tapeOn = false;
        float tDrive = 1.0f, tNorm = 1.0f, tToneA = 1.0f, tWet = 0.0f, delayHold = 0.0f, delayTail = 0.0f;
    };
}
