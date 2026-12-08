#include "ToneEngine.h"
#include <algorithm>
#include <complex>

namespace tone
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;

        inline float dbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
        inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
        inline float clamp01 (float v) noexcept   { return std::min (1.0f, std::max (0.0f, v)); }

        /** log(cosh(x)), safe for big x: the antiderivative of tanh, for alias-free saturation. */
        inline float logCosh (float x) noexcept
        {
            const float a = std::fabs (x);
            return a + std::log1p (std::exp (-2.0f * a)) - 0.69314718f;
        }

        struct Orders
        {
            std::array<std::array<int, numModules>, 24> list {};
            Orders()
            {
                std::array<int, numModules> p { 0, 1, 2, 3 };
                int i = 0;
                do list[(size_t) i++] = p; while (std::next_permutation (p.begin(), p.end()));
            }
        };
        const Orders& orders() { static const Orders o; return o; }

        // Room shapes: early reflections of a live room (ms, gain) for each side.
        constexpr float erMsL[9] = { 3.1f, 5.9f, 9.4f, 12.7f, 16.3f, 20.8f, 25.1f, 31.6f, 38.2f };
        constexpr float erGL[9]  = { 0.82f, -0.68f, 0.61f, 0.55f, -0.47f, 0.42f, -0.36f, 0.31f, 0.26f };
        constexpr float erMsR[9] = { 3.8f, 6.7f, 10.2f, 13.9f, 17.5f, 22.4f, 27.3f, 33.1f, 40.5f };
        constexpr float erGR[9]  = { 0.79f, 0.66f, -0.60f, 0.52f, 0.46f, -0.40f, 0.35f, -0.30f, 0.25f };
        constexpr float lineMs[8] = { 29.3f, 33.7f, 37.1f, 41.9f, 45.3f, 49.7f, 53.1f, 58.9f };

        const Room rooms[numRooms] = {
            { "ESTUDIO A", 1.00f, 0.55f, 6000.0f, 1.00f },  // big wooden live room
            { "ESTUDIO B", 0.70f, 0.40f, 7500.0f, 0.95f },  // smaller wooden room
            { "CABINA",    0.40f, 0.18f, 4500.0f, 0.80f },  // dead vocal booth
            { "PIEDRA",    1.20f, 0.90f, 9000.0f, 1.05f },  // stone room, brighter and longer
        };
    }

    const std::array<int, numModules>& orderOf (int index)
    {
        return orders().list[(size_t) std::min (23, std::max (0, index))];
    }

    int indexOfOrder (const std::array<int, numModules>& o)
    {
        for (int i = 0; i < 24; ++i)
            if (orders().list[(size_t) i] == o) return i;
        return 0;
    }

    const Room& roomInfo (int index) { return rooms[std::min (numRooms - 1, std::max (0, index))]; }

    //==============================================================================
    void Svf::setG (double fs, double f, double k)
    {
        f = std::min (f, fs * 0.49);
        const double g = std::tan (pi * f / fs);
        const double A1 = 1.0 / (1.0 + g * (g + k));
        a1 = (float) A1;
        a2 = (float) (g * A1);
        a3 = (float) (g * g * A1);
    }

    void Svf::setBell (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0);
        const double k = 1.0 / (q * A);
        setG (fs, f, k);
        m0 = 1.0f; m1 = (float) (k * (A * A - 1.0)); m2 = 0.0f;
    }

    void Svf::setHighShelf (double fs, double f, double q, double db)
    {
        const double A = std::pow (10.0, db / 40.0);
        const double k = 1.0 / q;
        f = std::min (f, fs * 0.49);
        const double g = std::tan (pi * f / fs) * std::sqrt (A);
        const double A1 = 1.0 / (1.0 + g * (g + k));
        a1 = (float) A1; a2 = (float) (g * A1); a3 = (float) (g * g * A1);
        m0 = (float) (A * A); m1 = (float) (k * (1.0 - A) * A); m2 = (float) (1.0 - A * A);
    }

    void Svf::setLowpass (double fs, double f, double q)  { setG (fs, f, 1.0 / q); m0 = 0.0f; m1 = 0.0f; m2 = 1.0f; }
    void Svf::setHighpass (double fs, double f, double q) { const double k = 1.0 / q; setG (fs, f, k); m0 = 1.0f; m1 = (float) -k; m2 = -1.0f; }
    void Svf::setBandpass (double fs, double f, double q) { const double k = 1.0 / q; setG (fs, f, k); m0 = 0.0f; m1 = (float) k; m2 = 0.0f; }

    double Svf::magnitude (double fs, double f) const
    {
        // Rebuild g and k from the coefficients: a2/a1 = g, 1/a1 = 1 + g(g+k).
        if (a2 == 0.0f) return std::abs ((double) m0 + m1 * 0.0 + m2 * 0.0);
        const double g = (double) a2 / a1;
        const double k = (1.0 / a1 - 1.0 - g * g) / g;
        // Analog prototype with prewarping: s = j * tan(pi f / fs) / g (normalised).
        const double w = std::tan (pi * std::min (f, fs * 0.4999) / fs) / g;
        const std::complex<double> s (0.0, w);
        const std::complex<double> den = s * s + k * s + 1.0;
        const std::complex<double> hlp = 1.0 / den, hbp = s / den, hhp = s * s / den;
        // v1 ~ band-pass (without k), v2 ~ low-pass; v0 = input.
        const std::complex<double> h = (double) m0 + (double) m1 * hbp + (double) m2 * hlp;
        (void) hhp;
        return std::abs (h);
    }

    //==============================================================================
    void Engine::prepare (double sampleRate)
    {
        sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        ctlCoef = 1.0f - std::exp (-(float) sub / (float) (0.03 * sr)); // ~30 ms smoothing

        int size = 1;
        while (size < (int) (0.04 * sr) + 8) size <<= 1;
        for (auto& b : tapeBuf) b.assign ((size_t) size, 0.0f);
        tapeMask = size - 1;

        size = 1;
        while (size < (int) (0.12 * sr) + 8) size <<= 1;
        erBuf.assign ((size_t) size, 0.0f);
        erMask = size - 1;

        for (int i = 0; i < numLines; ++i)
            lines[(size_t) i].assign ((size_t) (lineMs[i] * 0.001 * 1.25 * sr) + 4, 0.0f);

        for (int i = 0; i < numCuts; ++i)
            side[(size_t) i].setBandpass (sr, cutHz[i], cutQ[i] * 1.5);
        roomHp.setHighpass (sr, 140.0, 0.707);
        roomLp.setLowpass (sr, 9000.0, 0.707);
        for (auto& f : wetLp) f.setLowpass (sr, 8000.0, 0.707);
        roomNow = -1;
        reset();
    }

    void Engine::reset()
    {
        for (auto& ch : cuts) for (auto& f : ch) f.reset();
        for (auto& f : lift) f.reset();
        for (auto& f : shelf) f.reset();
        for (auto& f : lowCut) f.reset();
        for (auto& f : highCut) f.reset();
        for (auto& f : side) f.reset();
        sideEnv.fill (0.0f); sideAvgDb.fill (-12.0f); extraDb.fill (0.0f);
        allEnv = 0.0f;
        compEnv = 0.0f; compGrDb = 0.0f; compGainDb = 0.0f;
        for (auto& b : tapeBuf) std::fill (b.begin(), b.end(), 0.0f);
        tapeWrite = 0;
        for (int c = 0; c < 2; ++c) { tapePrevX[c] = tapeDcX[c] = tapeDcY[c] = 0.0f; tapeBump[(size_t) c].reset(); tapeTop[(size_t) c].reset(); }
        std::fill (erBuf.begin(), erBuf.end(), 0.0f);
        erWrite = 0;
        for (auto& l : lines) std::fill (l.begin(), l.end(), 0.0f);
        linePos.fill (0); lineLp.fill (0.0f);
        roomHp.reset(); roomLp.reset();
        for (auto& f : wetLp) f.reset();
        first = true;
    }

    //==============================================================================
    void Engine::controlEq()
    {
        const float knob[numCuts] = { cur.cuerpo, cur.medios, cur.filo, cur.filo };
        for (int b = 0; b < numCuts; ++b)
        {
            const float depth = 2.0f * knob[b];                 // 1 = LEO's curve
            const float total = cutDb[b] * depth - extraDb[(size_t) b] * std::min (1.0f, depth);
            cutNowDb[(size_t) b] = total;
            for (int c = 0; c < 2; ++c)
                cuts[(size_t) c][(size_t) b].setBell (sr, cutHz[b], cutQ[b], total);
        }

        const float s = 2.0f * cur.brillo - 1.0f;               // -1 dark .. 0 LEO .. +1 bright
        liftNowDb = liftDb + 3.0f * s;
        shelfNowDb = 3.0f * s;                                  // the top above 10 kHz follows BRILLO too
        for (int c = 0; c < 2; ++c)
        {
            lift[(size_t) c].setBell (sr, liftHz, liftQ, liftNowDb);
            shelf[(size_t) c].setHighShelf (sr, shelfHz, 0.707, shelfNowDb);
        }
    }

    void Engine::controlCuts()
    {
        lowCutOn = cur.lowCutHz > 20.5f;
        highCutOn = cur.highCutHz < 19900.0f && cur.highCutHz < 0.45 * sr;
        for (int c = 0; c < 2; ++c)
        {
            if (lowCutOn) lowCut[(size_t) c].setHighpass (sr, cur.lowCutHz, 0.707); else lowCut[(size_t) c].setThrough();
            if (highCutOn) highCut[(size_t) c].setLowpass (sr, cur.highCutHz, 0.707); else highCut[(size_t) c].setThrough();
        }
    }

    void Engine::runCuts (int n) noexcept
    {
        controlCuts();
        if (! lowCutOn && ! highCutOn) return;
        for (int i = 0; i < n; ++i)
        {
            subL[i] = highCut[0].process (lowCut[0].process (subL[i]));
            subR[i] = highCut[1].process (lowCut[1].process (subR[i]));
        }
    }

    double Engine::eqResponseDb (double f) const
    {
        // Built from copies of the current settings, so the screen never touches the audio filters.
        double db = 0.0;
        Svf t;
        for (int b = 0; b < numCuts; ++b)
        {
            t.setBell (sr, cutHz[b], cutQ[b], cutNowDb[(size_t) b]);
            db += gainToDb ((float) t.magnitude (sr, f));
        }
        t.setBell (sr, liftHz, liftQ, liftNowDb);
        db += gainToDb ((float) t.magnitude (sr, f));
        t.setHighShelf (sr, shelfHz, 0.707, shelfNowDb);
        db += gainToDb ((float) t.magnitude (sr, f));
        // The LOW CUT / HIGH CUT show on the same screen.
        const float lc = cutsLow.load(), hc = cutsHigh.load();
        if (lc > 20.5f) { t.setHighpass (sr, lc, 0.707); db += gainToDb ((float) t.magnitude (sr, f)); }
        if (hc < 19900.0f && hc < 0.45 * sr) { t.setLowpass (sr, hc, 0.707); db += gainToDb ((float) t.magnitude (sr, f)); }
        return db;
    }

    void Engine::runEq (int n) noexcept
    {
        // Sidechain: how loud each cut zone is compared with the whole guitar.
        const float att = 1.0f - std::exp (-1.0f / (float) (0.008 * sr));
        const float rel = 1.0f - std::exp (-1.0f / (float) (0.060 * sr));
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (subL[i] + subR[i]);
            const float m2 = m * m;
            allEnv += (m2 > allEnv ? att : rel) * (m2 - allEnv);
            for (int b = 0; b < numCuts; ++b)
            {
                const float v = side[(size_t) b].process (m);
                const float v2 = v * v;
                auto& e = sideEnv[(size_t) b];
                e += (v2 > e ? att : rel) * (v2 - e);
            }
        }

        // Smart part: when a zone sticks out of its own usual level, cut it a bit more for that moment.
        const float slow = 1.0f - std::exp (-(float) n / (float) (1.5 * sr));
        const float exAtt = 1.0f - std::exp (-(float) n / (float) (0.008 * sr));
        const float exRel = 1.0f - std::exp (-(float) n / (float) (0.120 * sr));
        const bool sound = allEnv > 1.0e-7f; // about -70 dBFS
        for (int b = 0; b < numCuts; ++b)
        {
            float want = 0.0f;
            if (sound)
            {
                const float rDb = 10.0f * std::log10 ((sideEnv[(size_t) b] + 1.0e-12f) / (allEnv + 1.0e-12f));
                auto& avg = sideAvgDb[(size_t) b];
                avg += slow * (std::min (rDb, avg + 12.0f) - avg);
                want = std::min (6.0f, std::max (0.0f, (rDb - avg - 3.0f) * 0.8f));
            }
            auto& ex = extraDb[(size_t) b];
            ex += (want > ex ? exAtt : exRel) * (want - ex);
        }

        controlEq();

        for (int i = 0; i < n; ++i)
        {
            float l = subL[i], r = subR[i];
            for (int b = 0; b < numCuts; ++b)
            {
                l = cuts[0][(size_t) b].process (l);
                r = cuts[1][(size_t) b].process (r);
            }
            l = shelf[0].process (lift[0].process (l));
            r = shelf[1].process (lift[1].process (r));
            subL[i] = l; subR[i] = r;
        }
    }

    //==============================================================================
    void Engine::runComp (int n) noexcept
    {
        const float amount = clamp01 (cur.comp);
        const float threshold = -10.0f - 25.0f * amount;
        const float ratio = 1.0f + 19.0f * amount;   // up to 20:1: the squared, squashed funk sound
        const float knee = 8.0f;
        const float makeup = -threshold * (1.0f - 1.0f / ratio) * 0.5f + cur.compLevelDb;
        const float attMs = 0.5f * std::pow (40.0f, clamp01 (cur.attack));
        const float relMs = 50.0f * std::pow (16.0f, clamp01 (cur.release));
        const float att = 1.0f - std::exp (-1.0f / (float) (attMs * 0.001 * sr));
        const float rel = 1.0f - std::exp (-1.0f / (float) (relMs * 0.001 * sr));
        const float gainSmooth = 1.0f - std::exp (-1.0f / (float) (0.0015 * sr));

        float grSum = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float det = std::max (std::fabs (subL[i]), std::fabs (subR[i]));
            compEnv += (det > compEnv ? att : rel) * (det - compEnv);
            const float lv = gainToDb (compEnv);
            const float over = lv - threshold;
            float gr = 0.0f;
            if (over > knee * 0.5f)       gr = over * (1.0f / ratio - 1.0f);
            else if (over > -knee * 0.5f) gr = (1.0f / ratio - 1.0f) * (over + knee * 0.5f) * (over + knee * 0.5f) / (2.0f * knee);
            compGainDb += gainSmooth * ((gr + makeup) - compGainDb);
            const float g = dbToGain (compGainDb);
            // Stomp-box colour: the gain stage rounds the peaks off a little (more with more COMP).
            const float sq = 1.0f + 1.5f * amount;
            const float l = subL[i] * g, r = subR[i] * g;
            subL[i] = l + amount * (std::tanh (sq * l) / sq - l);
            subR[i] = r + amount * (std::tanh (sq * r) / sq - r);
            grSum += gr;
        }
        compGrDb = n > 0 ? grSum / (float) n : 0.0f;
    }

    //==============================================================================
    void Engine::controlTape()
    {
        const float c = clamp01 (cur.cinta);
        for (int ch = 0; ch < 2; ++ch)
        {
            tapeBump[(size_t) ch].setBell (sr, 95.0, 0.8, 3.0 * c);
            const double top = 20000.0 * std::pow (2.0, -1.2 * c);
            tapeTopOn = top < 0.45 * sr;
            if (tapeTopOn) tapeTop[(size_t) ch].setLowpass (sr, top, 0.6);
            else           tapeTop[(size_t) ch].setThrough();
        }
    }

    void Engine::runTape (int n) noexcept
    {
        controlTape();
        const float c = clamp01 (cur.cinta);
        // WOW works on its own (even with CINTA at 0): up to about +-30 cents of slow wow + flutter.
        const float wobble = clamp01 (cur.wow);
        // CINTA: up to +30 dB into the tape, so it really saturates; an automatic gain keeps the volume.
        const float drive = std::pow (10.0f, 1.5f * c);
        const float bias = 0.25f * c;
        const float biasOut = std::tanh (bias);
        const float wowHz = std::clamp (cur.wowHz, 0.1f, 8.0f);
        const double wowInc = 2.0 * pi * wowHz / sr, flutInc = 2.0 * pi * 6.3 / sr;
        // Same amount of detune at any speed: slower wow needs a longer delay swing (capped at 4x).
        const float wowSwing = 0.0031f * std::min (4.0f, 0.9f / wowHz);
        const float powA = 1.0f - std::exp (-1.0f / (float) (0.3 * sr));
        const float dcA = 1.0f - std::exp (-2.0f * (float) pi * 5.0f / (float) sr);

        for (int i = 0; i < n; ++i)
        {
            // Slowly wandering speed (a real machine never runs perfectly even).
            if (--driftCount <= 0) { driftCount = (int) (sr * 0.25); driftTarget = nextRandom(); }
            driftNow += (driftTarget - driftNow) * 0.00005f;
            wowPhase += wowInc; flutterPhase += flutInc;
            if (wowPhase > 2.0 * pi) wowPhase -= 2.0 * pi;
            if (flutterPhase > 2.0 * pi) flutterPhase -= 2.0 * pi;
            const float delay = (float) sr * wobble
                              * (wowSwing * (1.0f + (float) std::sin (wowPhase))
                               + 0.00008f * (1.0f + (float) std::sin (flutterPhase))
                               + 0.0005f * (1.0f + driftNow));

            float in[2] = { subL[i], subR[i] };
            float out[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                auto& buf = tapeBuf[ch];
                buf[(size_t) tapeWrite] = in[ch];
                // Read 'delay' samples back (linear interpolation; 0 = the sample just written).
                const float pos = (float) tapeWrite - delay;
                const int i0 = (int) std::floor (pos);
                const float frac = pos - (float) i0;
                const float a = buf[(size_t) (i0 & tapeMask)], b = buf[(size_t) ((i0 + 1) & tapeMask)];
                float x = delay <= 0.0f ? in[ch] : a + frac * (b - a);

                // Saturation (tanh with anti-aliasing), slightly asymmetric like tape.
                if (c > 0.0f)
                {
                    const float xd = x * drive + bias;
                    const float dx = xd - tapePrevX[ch];
                    float y = std::fabs (dx) > 1.0e-4f ? (logCosh (xd) - logCosh (tapePrevX[ch])) / dx
                                                       : std::tanh (0.5f * (xd + tapePrevX[ch]));
                    tapePrevX[ch] = xd;
                    y = (y - biasOut) / drive;
                    // Remove the DC the asymmetry leaves.
                    const float hp = y - tapeDcX[ch] + (1.0f - dcA) * tapeDcY[ch];
                    tapeDcX[ch] = y; tapeDcY[ch] = hp;
                    // Same loudness in and out (slow, so the saturation itself is heard, not undone).
                    tapePowIn += powA * (x * x - tapePowIn);
                    tapePowOut += powA * (hp * hp - tapePowOut);
                    const float makeup = std::clamp (std::sqrt ((tapePowIn + 1.0e-12f) / (tapePowOut + 1.0e-12f)), 0.5f, 16.0f);
                    tapeMakeup += 0.001f * (makeup - tapeMakeup);
                    x = tapeTop[(size_t) ch].process (tapeBump[(size_t) ch].process (hp * tapeMakeup));
                }
                else
                {
                    tapePrevX[ch] = x * drive + bias;
                    tapeDcX[ch] = tapeDcY[ch] = 0.0f;
                    tapePowIn = tapePowOut = 0.0f; tapeMakeup = 1.0f;
                }
                out[ch] = x;
            }
            tapeWrite = (tapeWrite + 1) & tapeMask;
            subL[i] = out[0]; subR[i] = out[1];
        }
        tapeTravel += (double) n / sr;
    }

    //==============================================================================
    void Engine::setRoom (int type)
    {
        const Room& r = roomInfo (type);
        roomNow = type;
        for (int t = 0; t < 9; ++t)
        {
            erTapL[t] = erMsL[t] * r.size; erTapR[t] = erMsR[t] * r.size;
            erGl[t] = erGL[t]; erGr[t] = erGR[t];
        }
        for (int i = 0; i < numLines; ++i)
        {
            auto& l = lines[(size_t) i];
            std::fill (l.begin(), l.end(), 0.0f);
            const float scale = 0.55f + 0.5f * std::min (1.2f, r.size);
            lineLen[(size_t) i] = std::min ((int) l.size() - 1, std::max (8, (int) (lineMs[i] * 0.001 * scale * sr)));
            linePos[(size_t) i] = 0;
            lineLp[(size_t) i] = 0.0f;
        }
        lineDampA = 1.0f - std::exp (-2.0f * (float) pi * r.dampHz / (float) sr);
    }

    void Engine::controlRoom()
    {
        if (roomNow < 0) setRoom (cur.roomType);
        if (cur.roomType != roomNow && roomPending < 0) roomPending = cur.roomType;

        const Room& r = roomInfo (roomNow);
        const float d = clamp01 (cur.distancia);
        const float rt = r.rt60 * std::pow (2.0f, 2.0f * clamp01 (cur.cola) - 1.0f) * (1.0f + 0.4f * d);
        for (int i = 0; i < numLines; ++i)
            lineGain[(size_t) i] = std::pow (10.0f, -3.0f * (float) lineLen[(size_t) i] / (rt * (float) sr));
        erGainNow = r.erGain * (0.6f + 0.5f * d);
        tailGainNow = 0.25f + 0.8f * d;
    }

    void Engine::runRoom (int n) noexcept
    {
        controlRoom();
        const float d = clamp01 (cur.distancia);
        const float mix = clamp01 (cur.cuarto);
        const float dryG = std::cos (mix * 0.5f * (float) pi) * (1.0f - 0.3f * d * mix);
        const float wetG = std::sin (mix * 0.5f * (float) pi) * 0.9f;
        const float preMs = 5.0f * (1.0f - d) + 0.5f;
        const float swapStep = (float) (1.0 / (0.02 * sr));

        for (int i = 0; i < n; ++i)
        {
            // Room type change: fade the room out, swap, fade it back in.
            if (roomPending >= 0)
            {
                roomSwapGain -= swapStep;
                if (roomSwapGain <= 0.0f) { roomSwapGain = 0.0f; setRoom (roomPending); roomPending = -1; controlRoom(); }
            }
            else if (roomSwapGain < 1.0f) roomSwapGain = std::min (1.0f, roomSwapGain + swapStep);

            const float dl = subL[i], dr = subR[i];
            const float in = roomLp.process (roomHp.process (0.5f * (dl + dr)));
            erBuf[(size_t) erWrite] = in;

            float erL = 0.0f, erR = 0.0f;
            for (int t = 0; t < 9; ++t)
            {
                const int ol = (int) ((preMs + erTapL[t]) * 0.001f * (float) sr);
                const int orr = (int) ((preMs + erTapR[t]) * 0.001f * (float) sr);
                erL += erGl[t] * erBuf[(size_t) ((erWrite - ol) & erMask)];
                erR += erGr[t] * erBuf[(size_t) ((erWrite - orr) & erMask)];
            }
            erWrite = (erWrite + 1) & erMask;

            // Short tail: 8 delay lines mixed by a Householder matrix, darker every trip (wood).
            float outs[numLines];
            float sum = 0.0f;
            for (int k = 0; k < numLines; ++k)
            {
                const auto& l = lines[(size_t) k];
                const int rp = linePos[(size_t) k] - lineLen[(size_t) k];
                float v = l[(size_t) (rp < 0 ? rp + (int) l.size() : rp)];
                lineLp[(size_t) k] += lineDampA * (v - lineLp[(size_t) k]);
                outs[k] = lineLp[(size_t) k] * lineGain[(size_t) k];
                sum += outs[k];
            }
            const float feed = 0.35f * (erL + erR);
            const float h = sum * (2.0f / (float) numLines);
            float tailL = 0.0f, tailR = 0.0f;
            for (int k = 0; k < numLines; ++k)
            {
                auto& l = lines[(size_t) k];
                l[(size_t) linePos[(size_t) k]] = outs[k] - h + feed * ((k & 1) ? -1.0f : 1.0f);
                linePos[(size_t) k] = (linePos[(size_t) k] + 1) % (int) l.size();
                tailL += (k < 4 ? 1.0f : -0.5f) * outs[k] * ((k & 1) ? -1.0f : 1.0f);
                tailR += (k >= 4 ? 1.0f : -0.5f) * outs[k] * ((k & 2) ? -1.0f : 1.0f);
            }

            float wl = wetLp[0].process (erGainNow * erL * 0.45f + tailGainNow * tailL * 0.5f);
            float wr = wetLp[1].process (erGainNow * erR * 0.45f + tailGainNow * tailR * 0.5f);
            wl *= roomSwapGain; wr *= roomSwapGain;
            subL[i] = dl * dryG + wl * wetG;
            subR[i] = dr * dryG + wr * wetG;
        }
    }

    //==============================================================================
    void Engine::process (float* left, float* right, int numSamples) noexcept
    {
        if (first)
        {
            cur = target;
            for (int m = 0; m < numModules; ++m) onAmt[m] = target.on[m] ? 1.0f : 0.0f;
            first = false;
        }

        for (int start = 0; start < numSamples; start += sub)
        {
            const int n = std::min (sub, numSamples - start);

            // Smooth every knob (control rate).
            const float k = ctlCoef;
            cur.cuerpo = smooth (cur.cuerpo, target.cuerpo, k);
            cur.medios = smooth (cur.medios, target.medios, k);
            cur.filo = smooth (cur.filo, target.filo, k);
            cur.brillo = smooth (cur.brillo, target.brillo, k);
            cur.comp = smooth (cur.comp, target.comp, k);
            cur.attack = target.attack;
            cur.release = target.release;
            cur.compLevelDb = smooth (cur.compLevelDb, target.compLevelDb, k);
            cur.cinta = smooth (cur.cinta, target.cinta, k);
            cur.wow = smooth (cur.wow, target.wow, k);
            cur.wowHz = smooth (cur.wowHz, target.wowHz, k);
            cur.cuarto = smooth (cur.cuarto, target.cuarto, k);
            cur.distancia = smooth (cur.distancia, target.distancia, k);
            cur.cola = smooth (cur.cola, target.cola, k);
            cur.entradaDb = smooth (cur.entradaDb, target.entradaDb, k);
            cur.salidaDb = smooth (cur.salidaDb, target.salidaDb, k);
            cur.lowCutHz = smooth (cur.lowCutHz, target.lowCutHz, k);
            cur.highCutHz = smooth (cur.highCutHz, target.highCutHz, k);
            cutsLow = cur.lowCutHz; cutsHigh = cur.highCutHz;
            cur.roomType = target.roomType;
            if (target.order != cur.order) { cur.order = target.order; chain = orderOf (cur.order); }
            for (int m = 0; m < numModules; ++m)
            {
                cur.on[m] = target.on[m];
                onAmt[m] = smooth (onAmt[m], target.on[m] ? 1.0f : 0.0f, k);
                if (onAmt[m] < 1.0e-4f) onAmt[m] = 0.0f;
                if (onAmt[m] > 0.9999f) onAmt[m] = 1.0f;
            }

            const float inG = dbToGain (cur.entradaDb);
            for (int i = 0; i < n; ++i) { subL[i] = left[start + i] * inG; subR[i] = right[start + i] * inG; }

            for (int m : chain)
            {
                // Modules always run (so turning one on never clicks); OFF fades to the input.
                std::copy (subL, subL + n, dryL);
                std::copy (subR, subR + n, dryR);
                switch (m)
                {
                    case modEq:   runEq (n); break;
                    case modComp: runComp (n); break;
                    case modTape: runTape (n); break;
                    default:
                        runCuts (n);   // LOW CUT / HIGH CUT: always right before the room
                        std::copy (subL, subL + n, dryL);
                        std::copy (subR, subR + n, dryR);
                        runRoom (n);
                        break;
                }
                const float a = onAmt[m];
                if (a < 1.0f)
                    for (int i = 0; i < n; ++i)
                    {
                        subL[i] = dryL[i] + a * (subL[i] - dryL[i]);
                        subR[i] = dryR[i] + a * (subR[i] - dryR[i]);
                    }
            }

            const float outG = dbToGain (cur.salidaDb);
            for (int i = 0; i < n; ++i) { left[start + i] = subL[i] * outG; right[start + i] = subR[i] * outG; }
        }
    }
}
