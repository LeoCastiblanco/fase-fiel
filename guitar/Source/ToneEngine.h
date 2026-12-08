#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <vector>

/** The sound of LACH Guitar Polish: polish for a guitar that already went through its amp.

    Four modules, each with its power button, in the order chosen at the bottom of the
    plugin (default EQ -> COMP -> CINTA -> CUARTO). Everything is zero latency, so you can
    record through it.

      EQ:     LEO's own guitar curve: cuts at 250 Hz (CUERPO), 700 Hz (MEDIOS),
              2.5 kHz + 4.25 kHz (FILO), a lift around 7 kHz and nothing above 10 kHz
              (BRILLO). Each knob at 12 o'clock = LEO's curve. On top of the fixed curve,
              each cut gets deeper by itself for a moment when that zone rings too much
              (a boomy note, a harsh pick attack), like a guitarist riding the EQ.
      COMP:   funk compressor with the squish of the classic stomp boxes: fast attack that
              still lets the pick click through, slow release, high ratio.
      CINTA:  tape: soft saturation, a little bump in the lows, a softer top, and (WOW)
              a slow wow + fast flutter pitch wobble.
      CUARTO: small studio rooms: early reflections + a short tail. DISTANCIA moves the
              microphone from close to far, COLA makes the tail shorter or longer.

    No JUCE in here, so it can be tested on its own. */
namespace tone
{
    enum Module { modEq = 0, modComp, modTape, modRoom, numModules };

    struct Params
    {
        bool on[numModules] { true, true, true, true };

        // EQ (0..1, 0.5 = LEO's curve)
        float cuerpo = 0.5f, medios = 0.5f, filo = 0.5f, brillo = 0.5f;
        // COMP
        float comp = 0.6f;       // 0 = does nothing
        float attack = 0.3f;     // 0..1 -> 0.5..20 ms
        float release = 0.4f;    // 0..1 -> 50..800 ms
        float compLevelDb = 0.0f;
        // CINTA
        float cinta = 0.25f;     // 0 = does nothing
        float wow = 0.2f;        // pitch wobble, works on its own (0 = none)
        float wowHz = 0.9f;      // VELOCIDAD of the wow (0.1 .. 8 Hz)
        // CUARTO
        int roomType = 0;
        float cuarto = 0.15f;    // dry/wet, 0 = does nothing
        float distancia = 0.3f, cola = 0.5f;
        // Global
        // Clean-up filters after the tape, right before the room (20 Hz / 20 kHz = off).
        float lowCutHz = 90.0f, highCutHz = 10000.0f;
        float entradaDb = 0.0f, salidaDb = 0.0f;
        int order = 0;           // which of the 24 orders of the 4 modules (0 = EQ COMP CINTA CUARTO)
    };

    /** The 24 possible orders, as module lists. */
    const std::array<int, numModules>& orderOf (int index);
    int indexOfOrder (const std::array<int, numModules>&);

    struct Room { const char* name; float size, rt60, dampHz, erGain; };
    constexpr int numRooms = 4;
    const Room& roomInfo (int index);

    /** State-variable filter (trapezoidal, safe to change while it plays). */
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f;
        float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, m0 = 1.0f, m1 = 0.0f, m2 = 0.0f;

        void setBell (double fs, double f, double q, double db);
        void setLowpass (double fs, double f, double q);
        void setHighpass (double fs, double f, double q);
        void setBandpass (double fs, double f, double q);  // peak gain 1
        void setHighShelf (double fs, double f, double q, double db);
        void setThrough() { m0 = 1.0f; m1 = m2 = 0.0f; a1 = 1.0f; a2 = a3 = 0.0f; }
        void reset() { ic1 = ic2 = 0.0f; }
        /** Gain (linear) of the filter at frequency f, for drawing the curve. */
        double magnitude (double fs, double f) const;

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
        /** LEO's curve: these depths at 12 o'clock, double at the end of the knob. */
        static constexpr float cutHz[numCuts] = { 250.0f, 700.0f, 2500.0f, 4250.0f };
        static constexpr float cutQ[numCuts]  = { 1.0f, 1.4f, 2.0f, 2.5f };
        static constexpr float cutDb[numCuts] = { -3.0f, -2.5f, -2.0f, -2.5f };
        static constexpr float liftHz = 7000.0f, liftQ = 0.9f, liftDb = 2.0f;
        static constexpr float shelfHz = 10000.0f;
        static constexpr int sub = 16; // control rate: filters and smoothing update every 16 samples

        void prepare (double sampleRate);
        void reset();
        void setParams (const Params& p) noexcept { target = p; }
        /** In place. Both channels must hold audio (for a mono track pass the same signal twice). */
        void process (float* left, float* right, int numSamples) noexcept;

        // For the screen and the tests (read from any thread; approximate is fine).
        float getExtraCutDb (int band) const noexcept { return extraDb[(size_t) band]; }
        float getCompReductionDb() const noexcept { return compGrDb; }
        double getTapeTravel() const noexcept { return tapeTravel; }
        /** EQ curve right now (dB) at frequency f: fixed curve + the automatic extra cuts. */
        double eqResponseDb (double f) const;

    private:
        double sr = 48000.0;
        Params target, cur;
        float onAmt[numModules] { 1.0f, 1.0f, 1.0f, 1.0f };
        bool first = true;
        std::array<int, numModules> chain { 0, 1, 2, 3 };
        float subL[sub] {}, subR[sub] {}, dryL[sub] {}, dryR[sub] {};
        float smooth (float now, float to, float coef) const noexcept
        {
            const float v = now + coef * (to - now);
            return std::fabs (v - to) < 1.0e-5f ? to : v;
        }
        float ctlCoef = 0.0f;

        // ---- EQ
        std::array<std::array<Svf, numCuts>, 2> cuts;
        std::array<Svf, 2> lift, shelf;
        std::array<Svf, 2> lowCut, highCut;
        bool lowCutOn = true, highCutOn = true;
        void controlCuts();
        void runCuts (int n) noexcept;
        std::array<Svf, numCuts> side;           // sidechain band-pass per cut (mono)
        std::array<float, numCuts> sideEnv {}, sideAvgDb {}, extraDb {};
        float allEnv = 0.0f;
        float liftNowDb = 0.0f, shelfNowDb = 0.0f;
        std::atomic<float> cutsLow { 90.0f }, cutsHigh { 10000.0f };
        std::array<float, numCuts> cutNowDb {};
        void controlEq();
        void runEq (int n) noexcept;

        // ---- Comp
        float compEnv = 0.0f, compGrDb = 0.0f, compGainDb = 0.0f;
        void runComp (int n) noexcept;

        // ---- Tape
        std::vector<float> tapeBuf[2];
        int tapeWrite = 0, tapeMask = 0;
        double wowPhase = 0.0, flutterPhase = 0.0, tapeTravel = 0.0;
        float driftNow = 0.0f, driftTarget = 0.0f;
        int driftCount = 0;
        unsigned int rng = 0x1234567u;
        float tapePrevX[2] {}, tapeDcX[2] {}, tapeDcY[2] {};
        float tapePowIn = 0.0f, tapePowOut = 0.0f, tapeMakeup = 1.0f;
        std::array<Svf, 2> tapeBump, tapeTop;
        bool tapeTopOn = false;
        void controlTape();
        void runTape (int n) noexcept;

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
        int roomNow = -1;
        float roomSwapGain = 1.0f; // fades the room out and in when the room type changes
        int roomPending = -1;
        float erTapL[9] {}, erTapR[9] {}, erGl[9] {}, erGr[9] {};
        float erGainNow = 0.0f, tailGainNow = 0.0f;
        void setRoom (int type);
        void controlRoom();
        void runRoom (int n) noexcept;

        float nextRandom() noexcept
        {
            rng = rng * 1664525u + 1013904223u;
            return (float) ((rng >> 8) & 0xffffff) / 8388608.0f - 1.0f;
        }
    };
}
