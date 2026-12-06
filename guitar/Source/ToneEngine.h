#pragma once

#include <array>
#include <cmath>
#include <vector>

/** The sound of LACH Guitar: polish for a guitar that already went through its amp.

    Chain (everything zero latency, so you can record through it):
      1. EQ:      LEO's own guitar curve (cuts at 250 Hz, 700 Hz, 2.5 kHz and 4-4.5 kHz,
                  a lift around 7 kHz and nothing above 10 kHz). On top of the fixed curve,
                  each cut gets deeper by itself for a moment when that zone rings too much
                  (a boomy note, a harsh pick attack), like a guitarist riding the EQ.
      2. COMP:    funk compressor with the squish of the classic orange stomp box: fast
                  attack that still lets the pick click through, slow release, high ratio.
      3. CINTA:   tape: slow wow + fast flutter (a little pitch wobble), soft saturation,
                  a little bump in the lows and a softer top.
      4. CUARTO:  a small wooden studio room: early reflections + a short tail.
                  DISTANCIA moves the microphone from close to far.

    No JUCE in here, so it can be tested on its own. */
namespace tone
{
    struct Params
    {
        float cuanto = 0.5f;     // 0..1   how much of LEO's curve (0 = flat)
        float brillo = 0.0f;     // -1..1  darker / brighter
        float comp = 0.0f;       // 0..1   funk compressor amount (0 = off)
        float mezcla = 1.0f;     // 0..1   compressed vs. original (parallel)
        float cinta = 0.0f;      // 0..1   tape amount (0 = off)
        float cuarto = 0.0f;     // 0..1   room dry/wet (0 = off)
        float distancia = 0.3f;  // 0..1   mic close..far
        float salidaDb = 0.0f;   // output gain
    };

    /** State-variable filter (trapezoidal, safe to change while it plays). */
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;

        void setBell (double fs, double f, double q, double db);
        void setLowpass (double fs, double f, double q);
        void setHighpass (double fs, double f, double q);
        void setBandpass (double fs, double f, double q);  // peak gain 1
        void setThrough() { m0 = 1.0f; m1 = m2 = 0.0f; a1 = 1.0f; a2 = a3 = 0.0f; }
        void reset() { ic1 = ic2 = 0.0f; }

        inline float process (float v0) noexcept
        {
            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;
            return m0 * v0 + m1 * v1 + m2 * v2;
        }

    private:
        void setG (double fs, double f, double k);
    };

    class Engine
    {
    public:
        static constexpr int numCuts = 4;
        /** LEO's curve at CUÁNTO 100 % (the default 50 % is half of it). */
        static constexpr float cutHz[numCuts]   = { 250.0f, 700.0f, 2500.0f, 4250.0f };
        static constexpr float cutQ[numCuts]    = { 1.0f, 1.4f, 2.0f, 2.5f };
        static constexpr float cutDb[numCuts]   = { -6.0f, -5.0f, -4.0f, -5.0f };
        static constexpr float liftHz = 7000.0f, liftQ = 0.9f, liftDb = 4.0f;
        static constexpr float lowpassHz = 10000.0f;
        static constexpr int sub = 16; // control rate: filters and smoothing update every 16 samples

        void prepare (double sampleRate);
        void reset();
        void setParams (const Params& p) noexcept { target = p; }
        /** In place. Both channels must hold audio (for a mono track pass the same signal twice). */
        void process (float* left, float* right, int numSamples) noexcept;

        // For the screen and the tests.
        float getExtraCutDb (int band) const noexcept { return extraDb[(size_t) band]; }
        float getCompReductionDb() const noexcept { return compGrShown; }
        /** Total EQ gain (dB) of each cut right now: fixed curve + the automatic extra. */
        float getCutGainDb (int band) const noexcept { return appliedCutDb[(size_t) band]; }

    private:
        double sr = 48000.0;
        Params target, cur;
        bool first = true;
        int subCount = 0;

        // ---- EQ
        std::array<std::array<Svf, numCuts>, 2> cuts;
        std::array<Svf, 2> lift, lowpass;
        std::array<Svf, numCuts> side;           // sidechain band-pass per cut (mono)
        std::array<float, numCuts> sideEnv {}, sideAvgDb {}, extraDb {}, appliedCutDb {};
        float allEnv = 0.0f;
        bool eqActive = false;
        void updateEq();

        // ---- Comp
        float compEnv = 0.0f, compGrShown = 0.0f;

        // ---- Tape
        std::vector<float> tapeBuf[2];
        int tapeWrite = 0, tapeMask = 0;
        double wowPhase = 0.0, flutterPhase = 0.0;
        float driftNow = 0.0f, driftTarget = 0.0f;
        unsigned int rng = 0x1234567u;
        float tapePrev[2] {}, tapeDc[2] {}, tapeDcIn[2] {};
        std::array<Svf, 2> tapeBump, tapeTop;
        bool tapeTopOn = false;
        float tapeDelay = 0.0f;
        void updateTape();

        // ---- Room
        std::vector<float> erBuf;
        int erWrite = 0, erMask = 0;
        static constexpr int numLines = 8;
        std::array<std::vector<float>, numLines> lines;
        std::array<int, numLines> lineLen {}, linePos {};
        std::array<float, numLines> lineGain {}, lineLp {};
        float lineDampA = 0.0f;
        Svf roomHp, roomLp;
        std::array<Svf, 2> wetLp;
        void updateRoom();

        float nextRandom() noexcept
        {
            rng = rng * 1664525u + 1013904223u;
            return (float) ((rng >> 8) & 0xffffff) / 8388608.0f - 1.0f;
        }
    };
}
