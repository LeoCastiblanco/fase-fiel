// FX — the effects of LACH Seventy (one chain per sound + one on the whole mix): Cinta (tape), Compresor 70s,
// Tape Delay and Cuarto (room). Each knob is 0..1.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include "DrumSynth.h"

namespace seventy
{
/** Needle ballistics for the VU meters (about 300 ms), read by the interface. */
struct VuFollower
{
    void prepare (double sr) { k = (float) std::exp (-1.0 / (0.3 * sr / 1.0)); }
    void push (float x) { e = x * x * (1.0f - k) + e * k; }
    float rmsDb() const { return juce::Decibels::gainToDecibels (std::sqrt (e) + 1e-9f, -90.0f); }
    float k = 0.999f, e = 0.0f;
};

class TapeStage
{
public:
    void prepare (double sr, int block);
    void reset();
    /** drive 0 clean .. 1 smashed; bright 0 dark .. 1 open; wow / noise 0..1 */
    void process (float* l, float* r, int n, float drive, float bright, float wow, float noise);
    float vuDb() const { return vu.rmsDb(); }
private:
    double sr = 48000.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    Biquad pre[2], de[2], top[2], top2[2], bump[2], dc[2];
    juce::AudioBuffer<float> wowBuf;
    int wowPos = 0;
    double ph1 = 0.0, ph2 = 0.0;
    juce::Random rng { 77 };
    juce::SmoothedValue<float> sDrive, sBright, sWow, sNoise;
    float lastBright = -1.0f;
    bool asleep = false;
    VuFollower vu;
};

class Comp70
{
public:
    void prepare (double sr);
    void reset() { envDb = 0.0f; }
    /** key = the kick track (for BOMBEO). Returns nothing; read grDb() for the meter. */
    void process (float* l, float* r, const float* key, int n, float amount, float pump, float mix, bool crush);
    float grDb() const { return shownGr; }
private:
    double sr = 48000.0;
    float envDb = 0.0f, det = 0.0f, shownGr = 0.0f;
    juce::SmoothedValue<float> sAmount, sPump, sMix;
};

class TapeDelay
{
public:
    void prepare (double sr);
    void reset();
    static juce::StringArray divisionNames();
    static double divisionBeats (int index);
    static int divisionFromKnob (float v);
    /** in = mono sum of the tracks' delay sends; adds the echoes into l / r. */
    void process (const float* in, float* l, float* r, int n, double bpm, float time, float repeats, float wear, float mix);
    float vuDb() const { return vu.rmsDb(); }
private:
    double sr = 48000.0;
    std::vector<float> buf;
    int pos = 0;
    double curDelay = -1.0, ph = 0.0;
    Biquad hp, lp;
    juce::Random rng { 5 };
    juce::SmoothedValue<float> sRep, sMix;
    float lastWear = -1.0f;
    bool asleep = false;
    VuFollower vu;
};

class Room
{
public:
    void prepare (double sr, int block);
    void reset() { verb.reset(); for (auto* f : { &lc[0], &lc[1], &hc[0], &hc[1] }) f->reset(); }
    /** inL / inR = the tracks' room sends; adds the room into l / r. */
    void process (float* inL, float* inR, float* l, float* r, int n, float size, float mix, float lowCut, float highCut);
private:
    double sr = 48000.0;
    juce::Reverb verb;
    Biquad lc[2], hc[2];
    float lastLc = -1.0f, lastHc = -1.0f, lastSize = -1.0f;
    bool asleep = false;
    juce::SmoothedValue<float> sMix;
};
} // namespace seventy
