#include "DrumSynth.h"
#include <cmath>

namespace seventy
{
namespace
{
constexpr double twoPi = 6.283185307179586;
// Zeros of the Bessel functions: how a round drum head vibrates.
constexpr float membrane[12] = { 1.0f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.600f, 3.652f, 4.060f, 4.154f };

struct Kit
{
    const char* name;
    float kickF, kickDec, beaterSoft;
    float snareF, snareDec, wires;
    float hatTop, hatDec;
    float tomScale, tomRing;
    float congaF;
};

const Kit kits[] = {
    //  name           kickF kickDec soft   snF   snDec wires  hatTop   hatDec tomSc tomRing conga
    { "Funk 70s",     62.0f, 1.00f, 0.25f, 225.0f, 1.00f, 1.00f, 13500.0f, 1.00f, 1.00f, 1.00f, 230.0f },
    { "Seco 70s",     58.0f, 0.75f, 0.45f, 195.0f, 0.70f, 0.80f,  9500.0f, 0.80f, 0.95f, 0.70f, 215.0f },
    { "Garaje 60s",   55.0f, 1.60f, 0.35f, 180.0f, 1.40f, 1.25f,  8500.0f, 1.30f, 0.90f, 1.50f, 205.0f },
    { "Disco 70s",    57.0f, 0.90f, 0.10f, 210.0f, 1.10f, 1.00f, 15000.0f, 0.90f, 1.05f, 1.00f, 240.0f },
};
constexpr int numKits = (int) (sizeof (kits) / sizeof (kits[0]));

/** Gaussian noise with a fixed seed, so a sound is the same every time it renders. */
struct Noise
{
    explicit Noise (int64_t seed) : r (seed) {}
    float next()
    {
        // sum of 4 uniforms, scaled to unit variance: close enough to Gaussian for drums
        return (r.nextFloat() + r.nextFloat() + r.nextFloat() + r.nextFloat() - 2.0f) * 1.732f;
    }
    float uniform() { return r.nextFloat(); }
    juce::Random r;
};

using Buf = std::vector<float>;

Buf makeBuf (double sr, double seconds) { return Buf ((size_t) juce::jmax (16, (int) (sr * seconds)), 0.0f); }

/** Decaying sine partials. With glide, the pitch starts higher and falls (tension of a struck head). */
void addModes (Buf& out, double sr, const float* freqs, const float* amps, const float* decs, int n,
               float glide, float glideTime, Noise& rng)
{
    const int len = (int) out.size();
    for (int m = 0; m < n; ++m)
    {
        if (freqs[m] <= 0.0f || freqs[m] > sr * 0.45) continue;
        double phase = rng.uniform() * twoPi;
        const double dec = std::exp (-1.0 / (juce::jmax (0.001f, decs[m]) * sr));
        double env = amps[m];
        const int stop = juce::jmin (len, (int) (decs[m] * sr * 9.0));   // ~ -80 dB
        for (int i = 0; i < stop; ++i)
        {
            const double t = i / sr;
            const double f = freqs[m] * (1.0 + glide * std::exp (-t / glideTime));
            phase += twoPi * f / sr;
            out[(size_t) i] += (float) (env * std::sin (phase));
            env *= dec;
        }
    }
}

/** Many inharmonic partials (cymbals, jingles), log-spaced between lo and hi. */
void addPartials (Buf& out, double sr, int n, float lo, float hi, float dec, int seed, float gain = 1.0f)
{
    Noise rng (seed);
    const int len = (int) out.size();
    for (int m = 0; m < n; ++m)
    {
        const float f = std::exp (std::log (lo) + rng.uniform() * (std::log (hi) - std::log (lo)));
        if (f > sr * 0.45) continue;
        const float a = gain * (0.3f + 0.7f * rng.uniform()) / std::sqrt (f / lo);
        const float d = dec * (0.5f + 0.8f * rng.uniform()) * std::pow (lo / f, 0.3f);
        // rotating phasor: exact decaying sine, no sin() per sample
        const double w = twoPi * f / sr, r = std::exp (-1.0 / (d * sr));
        double c = std::cos (w) * r, s = std::sin (w) * r;
        double ph = rng.uniform() * twoPi;
        double re = a * std::cos (ph), im = a * std::sin (ph);
        const int stop = juce::jmin (len, (int) (d * sr * 9.0));
        for (int i = 0; i < stop; ++i)
        {
            out[(size_t) i] += (float) im;
            const double nre = re * c - im * s;
            im = re * s + im * c;
            re = nre;
        }
    }
}

/** Stick or beater hitting the head: a short burst of noise, darker for a felt beater. */
Buf strike (double sr, double seconds, float soft, float dur, Noise& rng)
{
    Buf b = makeBuf (sr, seconds);
    for (size_t i = 0; i < b.size(); ++i)
        b[i] = rng.next() * std::exp (-(float) (i / sr) / dur);
    Biquad lp; lp.lowPass (sr, 1500.0 + 9000.0 * (1.0 - soft));
    for (auto& x : b) x = lp.process (x);
    return b;
}

void filter (Buf& b, Biquad f) { for (auto& x : b) x = f.process (x); }
Biquad lpf (double sr, double f) { Biquad q; q.lowPass (sr, f); return q; }
Biquad hpf (double sr, double f) { Biquad q; q.highPass (sr, f); return q; }
Biquad bpf (double sr, double f, double Q) { Biquad q; q.bandPass (sr, f, Q); return q; }
Biquad peq (double sr, double f, double g, double Q) { Biquad q; q.peak (sr, f, g, Q); return q; }

void mix (Buf& into, const Buf& b, float g) { for (size_t i = 0; i < into.size() && i < b.size(); ++i) into[i] += b[i] * g; }

float peakOf (const Buf& b) { float p = 0.0f; for (auto x : b) p = juce::jmax (p, std::abs (x)); return p; }
void normalise (Buf& b, float to) { const float p = peakOf (b); if (p > 1e-9f) for (auto& x : b) x *= to / p; }
void saturate (Buf& b, float drive) { const float n = std::tanh (drive); for (auto& x : b) x = std::tanh (x * drive) / n; }

/** Cuts the silent tail so buffers stay short. */
void trimTail (Buf& b, double sr)
{
    const float p = peakOf (b);
    if (p <= 0.0f) return;
    int last = (int) b.size() - 1;
    while (last > 0 && std::abs (b[(size_t) last]) < p * 0.0003f) --last;
    const int fade = (int) (0.004 * sr);
    last = juce::jmin ((int) b.size() - 1, last + fade);
    b.resize ((size_t) last + 1);
    for (int i = 0; i < fade && i < (int) b.size(); ++i)
        b[b.size() - 1 - (size_t) i] *= (float) i / (float) fade;
}

/** Envelope of a signal (rectified, smoothed): drives the snare wires from the head. */
Buf envelopeOf (const Buf& b, double sr, double hz)
{
    Buf e (b.size());
    const float k = (float) std::exp (-twoPi * hz / sr);
    float s = 0.0f;
    for (size_t i = 0; i < b.size(); ++i) { s = std::abs (b[i]) * (1.0f - k) + s * k; e[i] = s; }
    return e;
}

struct Shape { float pitch, decay, towel; bool colour; };

Shape shapeOf (const SoundSettings& s)
{
    Shape sh;
    sh.pitch = std::pow (2.0f, (s.tone - 0.5f) * 14.0f / 12.0f);
    sh.decay = std::pow (2.0f, (s.decay - 0.5f) * 3.0f);
    sh.towel = juce::jlimit (0.0f, 1.0f, s.towel);
    sh.colour = s.colour;
    return sh;
}

//==============================================================================
Buf kickSound (const Kit& k, const Shape& sh, double sr, Noise& rng)
{
    Buf out = makeBuf (sr, 1.2);
    const float f0 = k.kickF * sh.pitch;
    float freqs[12], amps[12], decs[12];
    const float a[12] = { 1, 0.4f, 0.25f, 0.2f, 0.12f, 0.1f, 0.08f, 0.06f, 0.05f, 0.04f, 0.03f, 0.02f };
    const float d[12] = { 0.11f, 0.045f, 0.035f, 0.03f, 0.025f, 0.02f, 0.02f, 0.018f, 0.015f, 0.015f, 0.012f, 0.01f };
    const float ring = sh.colour ? 1.6f : 1.0f;
    for (int m = 0; m < 12; ++m)
    {
        freqs[m] = f0 * membrane[m];
        amps[m] = a[m];
        decs[m] = d[m] * k.kickDec * sh.decay * ring * (1.0f - sh.towel * (0.35f + 0.04f * m));
        decs[m] = juce::jmax (0.006f, decs[m]);
    }
    addModes (out, sr, freqs, amps, decs, 12, 0.15f, 0.02f, rng);
    // front-head port / shell: a soft low knock
    const float sf[2] = { f0 * 1.9f, f0 * 3.3f }, sa[2] = { 0.18f, 0.08f }, sd[2] = { 0.05f * sh.decay, 0.03f };
    addModes (out, sr, sf, sa, sd, 2, 0.0f, 1.0f, rng);
    auto beat = strike (sr, 0.05, sh.colour ? 0.0f : k.beaterSoft, 0.0012f, rng);
    filter (beat, bpf (sr, 3000.0, 0.6));
    mix (out, beat, sh.colour ? 1.6f : 1.1f);
    filter (out, peq (sr, 350.0, -5.0, 1.0));
    filter (out, peq (sr, 4000.0, 3.0, 1.0));
    saturate (out, 1.15f);
    return out;
}

Buf snareSound (const Kit& k, const Shape& sh, double sr, Noise& rng)
{
    Buf out = makeBuf (sr, 1.0);
    const float f0 = k.snareF * sh.pitch;
    const float a[12] = { 1, 0.8f, 0.6f, 0.5f, 0.45f, 0.35f, 0.3f, 0.25f, 0.2f, 0.18f, 0.15f, 0.1f };
    const float d[12] = { 0.07f, 0.05f, 0.04f, 0.035f, 0.03f, 0.03f, 0.025f, 0.025f, 0.02f, 0.02f, 0.018f, 0.015f };
    float freqs[12], amps[12], decs[12];
    const float ring = sh.colour ? 1.5f : 1.0f;
    for (int m = 0; m < 12; ++m)
    {
        freqs[m] = f0 * membrane[m];
        amps[m] = a[m] * (sh.colour && m > 3 ? 1.4f : 1.0f);
        decs[m] = juce::jmax (0.005f, d[m] * k.snareDec * sh.decay * ring * (1.0f - sh.towel * (0.3f + 0.04f * m)));
    }
    Buf head = makeBuf (sr, 1.0);
    addModes (head, sr, freqs, amps, decs, 12, 0.03f, 0.008f, rng);
    auto stick = strike (sr, 0.03, 0.0f, 0.0006f, rng);
    filter (stick, bpf (sr, 3500.0, 0.5));
    // wires: noise shaped by how much the head is moving, plus their own short buzz
    auto env = envelopeOf (head, sr, 250.0);
    Buf w = makeBuf (sr, 1.0);
    const float wireDec = 0.11f * k.snareDec * sh.decay * (1.0f - 0.55f * sh.towel);
    for (size_t i = 0; i < w.size(); ++i)
        w[i] = rng.next() * (env[i] * 1.5f + 0.3f * std::exp (-(float) (i / sr) / wireDec));
    filter (w, hpf (sr, 2500.0));
    filter (w, lpf (sr, 10000.0));
    const float wires = k.wires * (sh.colour ? 0.8f : 1.0f);
    mix (out, head, 0.7f);
    mix (out, w, wires);
    mix (out, stick, sh.colour ? 2.0f : 0.9f);
    filter (out, peq (sr, 5000.0, 3.0, 0.8));
    filter (out, peq (sr, 400.0, -3.0, 1.0));
    saturate (out, sh.colour ? 1.8f : 1.3f);
    return out;
}

Buf rimSound (const Kit& k, const Shape& sh, double sr, Noise& rng)
{
    // A cross-stick is wood on metal on a drum: a dry knock with no clear pitch.
    // Pitched modes that ring make it a cowbell, so everything here dies in a few ms.
    Buf out = makeBuf (sr, 0.35);
    const float p = sh.pitch;
    const float dk = juce::jmax (0.3f, sh.decay * (1.0f - 0.5f * sh.towel));
    const float ring = sh.colour ? 1.7f : 1.0f;

    // 1) the stick hitting the rim: a short burst of noise through wooden resonances
    Buf clack = makeBuf (sr, 0.08);
    for (size_t i = 0; i < clack.size(); ++i)
        clack[i] = rng.next() * std::exp (-(float) (i / sr) / 0.0032f);
    Buf c1 = clack, c2 = clack, c3 = clack;
    filter (c1, bpf (sr, 1750.0 * p, 1.3));      // the "clack"
    filter (c2, bpf (sr, 3900.0 * p, 1.0));      // stick edge
    filter (c3, bpf (sr, 640.0 * p, 2.2));       // hollow knock of the shell
    mix (out, c1, 1.0f);
    mix (out, c2, sh.colour ? 0.8f : 0.45f);
    mix (out, c3, 1.1f);

    // 2) the shell: heavily damped modes, so it knocks instead of ringing
    const float f[4] = { 430 * p, 615 * p, 990 * p, 1380 * p }, a[4] = { 0.30f, 0.26f, 0.16f, 0.10f };
    float d[4] = { 0.011f, 0.008f, 0.0055f, 0.004f };
    for (auto& x : d) x *= dk * ring;
    addModes (out, sr, f, a, d, 4, 0.0f, 1.0f, rng);

    // 3) the head under the stick and a whisper of the wires
    const float hf[2] = { k.snareF * p * membrane[0], k.snareF * p * membrane[1] }, ha[2] = { 0.10f, 0.06f };
    const float hd[2] = { 0.035f * dk, 0.025f * dk };
    addModes (out, sr, hf, ha, hd, 2, 0.02f, 0.006f, rng);
    Buf w = makeBuf (sr, 0.35);
    const float wd = 0.045f * dk;
    for (size_t i = 0; i < w.size(); ++i) w[i] = rng.next() * std::exp (-(float) (i / sr) / wd);
    filter (w, hpf (sr, 3000.0));
    filter (w, lpf (sr, 9000.0));
    mix (out, w, 0.05f * k.wires);

    filter (out, hpf (sr, 180.0));
    saturate (out, 1.25f);
    return out;
}

Buf hatSound (const Kit& k, const Shape& sh, double sr, bool open, Noise& rng)
{
    // A hi-hat is two cymbals touching: mostly a dense, noisy "tss", not ringing tones.
    // Noise through a few broad metallic bands does the body, a thin layer of many
    // partials gives the metal, the stick tip gives the "t".
    float dec = (open ? 0.32f : 0.045f) * k.hatDec * sh.decay * (sh.colour ? (open ? 1.4f : 1.8f) : 1.0f);
    dec *= (1.0f - 0.5f * sh.towel);
    const double len = open ? 2.2 : 0.5;
    const float p = juce::jmin (1.25f, sh.pitch);

    // envelope: the first few ms are loud (the plates bounce), then a shorter tail when closed
    auto env = [&] (double t)
    {
        const float fast = std::exp (-(float) t / (open ? 0.012f : 0.006f));
        const float tail = std::exp (-(float) t / dec);
        return 0.55f * fast + 0.45f * tail;
    };

    // 1) the "tss": noise with a slow wobble (the cymbals rubbing against each other)
    Buf body = makeBuf (sr, len);
    double wob = rng.uniform() * twoPi;
    for (size_t i = 0; i < body.size(); ++i)
    {
        const double t = i / sr;
        wob += twoPi * (open ? 7.0 : 23.0) / sr;
        const float am = 1.0f + (open ? 0.18f : 0.08f) * (float) std::sin (wob);
        body[i] = rng.next() * env (t) * am;
    }
    Buf b1 = body, b2 = body, b3 = body;
    filter (b1, bpf (sr, juce::jmin (sr * 0.42, 7800.0 * p), 1.1));
    filter (b2, bpf (sr, juce::jmin (sr * 0.42, 11000.0 * p), 1.3));
    filter (b3, bpf (sr, 4600.0 * p, 1.8));
    Buf out = makeBuf (sr, len);
    mix (out, b1, 1.0f);
    mix (out, b2, 0.8f);
    mix (out, b3, sh.colour ? 0.65f : 0.4f);
    const float bodyRms = [&] { float r = 0; const size_t m = juce::jmin ((size_t) 2000, out.size()); for (size_t i = 0; i < m; ++i) r += out[i] * out[i]; return std::sqrt (r / (float) m) + 1e-6f; }();

    // 2) the metal: many quiet partials (dense, so no single pitch sticks out)
    Buf metal = makeBuf (sr, len);
    addPartials (metal, sr, 160, 3200.0f * p, 14500.0f * p, dec * 0.8f, 3);
    const float metalRms = [&] { float r = 0; const size_t m = juce::jmin ((size_t) 2000, metal.size()); for (size_t i = 0; i < m; ++i) r += metal[i] * metal[i]; return std::sqrt (r / (float) m) + 1e-6f; }();
    mix (out, metal, 0.35f * bodyRms / metalRms);

    // 3) the stick tip on the top cymbal
    auto tick = strike (sr, 0.02, 0.0f, 0.0004f, rng);
    filter (tick, bpf (sr, 5200.0, 0.9));
    mix (out, tick, bodyRms * (sh.colour ? 5.0f : 3.2f));

    filter (out, hpf (sr, open ? 2200.0 : 2800.0));
    filter (out, lpf (sr, juce::jmin (sr * 0.45, (double) k.hatTop * (1.0 - 0.45 * sh.towel))));
    return out;
}

Buf tomSound (const Kit& k, const Shape& sh, int voice, double sr, Noise& rng)
{
    const float base[3] = { 165.0f, 120.0f, 88.0f };
    const float f0 = base[juce::jlimit (0, 2, voice)] * k.tomScale * sh.pitch;
    const float a[12] = { 1, 0.45f, 0.3f, 0.25f, 0.15f, 0.12f, 0.1f, 0.08f, 0.06f, 0.05f, 0.04f, 0.03f };
    const float d[12] = { 0.32f, 0.12f, 0.09f, 0.08f, 0.06f, 0.05f, 0.04f, 0.04f, 0.03f, 0.03f, 0.025f, 0.02f };
    float freqs[12], amps[12], decs[12];
    const float ring = k.tomRing * (sh.colour ? 1.8f : 1.0f);
    for (int m = 0; m < 12; ++m)
    {
        freqs[m] = f0 * membrane[m];
        amps[m] = a[m];
        decs[m] = juce::jmax (0.006f, d[m] * ring * sh.decay * (1.0f - sh.towel * (0.45f + 0.03f * m)));
    }
    Buf out = makeBuf (sr, 2.5);
    addModes (out, sr, freqs, amps, decs, 12, 0.08f, 0.05f, rng);
    auto st = strike (sr, 0.03, 0.1f, 0.001f, rng);
    mix (out, st, 0.5f);
    filter (out, peq (sr, f0 * 4.0, -4.0, 1.0));
    saturate (out, 1.5f);
    return out;
}

Buf congaSound (const Kit& k, const Shape& sh, int voice, double sr, Noise& rng)
{
    const bool slap = voice == 1;
    float f0 = k.congaF * sh.pitch * (voice == 1 ? 1.4f : voice == 2 ? 0.75f : 1.0f) * (sh.colour ? 1.5f : 1.0f);
    const float a[12] = { 1, 0.5f, 0.4f, 0.35f, 0.2f, 0.15f, 0.1f, 0.08f, 0.06f, 0.05f, 0.04f, 0.03f };
    const float d[12] = { 0.22f, 0.08f, 0.06f, 0.05f, 0.04f, 0.03f, 0.03f, 0.025f, 0.02f, 0.02f, 0.018f, 0.015f };
    float freqs[12], amps[12], decs[12];
    const float dm = (slap ? 0.5f : 1.0f) * (sh.colour ? 0.5f : 1.0f) * sh.decay * (1.0f - 0.5f * sh.towel);
    for (int m = 0; m < 12; ++m) { freqs[m] = f0 * membrane[m]; amps[m] = a[m]; decs[m] = juce::jmax (0.005f, d[m] * dm); }
    Buf out = makeBuf (sr, 1.5);
    addModes (out, sr, freqs, amps, decs, 12, 0.03f, 0.02f, rng);
    auto st = strike (sr, 0.03, slap ? 0.0f : 0.3f, 0.0012f, rng);
    filter (st, lpf (sr, 5000.0));
    mix (out, st, slap ? 1.2f : 0.4f);
    return out;
}

Buf tambSound (const Shape& sh, double sr, Noise& rng)
{
    Buf out = makeBuf (sr, 1.0);
    const int hits = sh.colour ? 9 : 5;
    const float spacing = sh.colour ? 0.012f : 0.006f;
    for (int h = 0; h < hits; ++h)
    {
        Buf j = makeBuf (sr, 0.8);
        addPartials (j, sr, 25, 5000.0f * sh.pitch, 12000.0f * juce::jmin (1.3f, sh.pitch),
                     0.07f * sh.decay * (1.0f - 0.5f * sh.towel), 20 + h, 1.0f - 0.09f * (float) h);
        const int off = (int) ((h * spacing + rng.uniform() * 0.003f) * sr);
        for (size_t i = 0; i + (size_t) off < out.size() && i < j.size(); ++i) out[i + (size_t) off] += j[i];
    }
    float rms = 0.0f; for (size_t i = 0; i < 3000 && i < out.size(); ++i) rms += out[i] * out[i];
    rms = std::sqrt (rms / 3000.0f) + 1e-6f;
    const float f[2] = { 420 * sh.pitch, 900 * sh.pitch }, a[2] = { rms * 0.6f, rms * 0.4f }, d[2] = { 0.02f, 0.015f };
    addModes (out, sr, f, a, d, 2, 0.0f, 1.0f, rng);   // the frame being hit
    filter (out, lpf (sr, juce::jmin (sr * 0.45, 11000.0 * (1.0 - 0.4 * sh.towel))));
    return out;
}

/** Built-in balance between the instruments (so the kit sounds mixed at 0 dB). */
float trackLevel (int track)
{
    const float lv[numTracks] = { 1.0f, 0.9f, 0.6f, 0.42f, 0.38f, 0.85f, 0.6f, 0.4f };
    return lv[juce::jlimit (0, numTracks - 1, track)];
}

/** Attack: 0 softens the first milliseconds, 1 makes the hit snap. */
void applyAttack (Buf& b, double sr, float attack)
{
    const float a = (attack - 0.5f) * 2.0f;
    if (std::abs (a) < 0.01f) return;
    for (size_t i = 0; i < b.size(); ++i)
    {
        const float t = (float) (i / sr);
        float g;
        if (a > 0.0f) g = 1.0f + a * 2.5f * std::exp (-t / 0.006f);
        else
        {
            const float fadeIn = juce::jmin (1.0f, t / (0.0005f + 0.005f * -a));
            g = fadeIn * (1.0f + a * 0.75f * std::exp (-t / 0.012f));
        }
        b[i] *= g;
    }
}

/** For samples: Decay fades the tail, Towel darkens and shortens it. */
void applyDecayTowel (Buf& b, double sr, float decay, float towel)
{
    const float tau = decay >= 0.98f ? 1.0e9f : 0.03f * std::pow (60.0f, decay) * (1.0f - 0.6f * towel);
    const int hold = (int) (0.02 * sr);
    if (tau < 1.0e8f)
        for (size_t i = (size_t) hold; i < b.size(); ++i)
            b[i] *= std::exp (-(float) ((i - (size_t) hold) / sr) / tau);
    if (towel > 0.02f)
    {
        Biquad lp; lp.lowPass (sr, 18000.0 * std::pow (1.0 - 0.8 * towel, 1.6) + 1500.0);
        filter (b, lp);
    }
}
} // namespace

int voicesForTrack (int track) { return (track == toms || track == conga) ? 3 : 1; }

juce::String voiceName (int track, int voice)
{
    if (track == toms)  return voice == 0 ? "ALTO" : voice == 1 ? "MEDIO" : "BAJO";
    if (track == conga) return voice == 0 ? "ABIERTA" : voice == 1 ? "SLAP" : "BAJA";
    return {};
}

juce::StringArray kitNames()
{
    juce::StringArray s;
    for (auto& k : kits) s.add (k.name);
    return s;
}

std::vector<float> renderSynth (int track, int voice, const SoundSettings& set, double sr)
{
    const Kit& k = kits[juce::jlimit (0, numKits - 1, set.kit)];
    const Shape sh = shapeOf (set);
    Noise rng (1000 + track * 17 + voice * 5 + (set.colour ? 3 : 0));
    Buf out;
    switch (track)
    {
        case kick:    out = kickSound (k, sh, sr, rng); break;
        case snare:   out = snareSound (k, sh, sr, rng); break;
        case rim:     out = rimSound (k, sh, sr, rng); break;
        case hat:     out = hatSound (k, sh, sr, false, rng); break;
        case openHat: out = hatSound (k, sh, sr, true, rng); break;
        case toms:    out = tomSound (k, sh, voice, sr, rng); break;
        case conga:   out = congaSound (k, sh, voice, sr, rng); break;
        default:      out = tambSound (sh, sr, rng); break;
    }
    // the towel also takes a bit of top off every drum
    if (sh.towel > 0.02f && track != hat && track != openHat)
        filter (out, lpf (sr, juce::jmin (sr * 0.45, 18000.0 * std::pow (1.0 - 0.75 * sh.towel, 1.5) + 2500.0)));
    normalise (out, 0.9f);
    return out;
}

std::vector<float> renderTrack (int track, int voice, const SoundSettings& set, const SampleSettings& smp,
                                const UserSample* user, double sr)
{
    const bool hasSample = user != nullptr && ! user->empty() && smp.mode != 0;
    Buf synth, sample;
    if (! hasSample || smp.mode == 2)
        synth = renderSynth (track, voice, set, sr);

    if (hasSample)
    {
        const int n = (int) user->data.size();
        int a = juce::jlimit (0, n - 1, (int) (smp.start * n));
        int b = juce::jlimit (a + 1, n, (int) (smp.end * n));
        // tone = speed (like a sampler): +-12 semitones
        const double pitch = std::pow (2.0, (set.tone - 0.5) * 24.0 / 12.0);
        const double step = user->rate / sr * pitch;
        const int outLen = juce::jmin ((int) (sr * 10.0), (int) ((b - a) / step));
        sample.resize ((size_t) juce::jmax (1, outLen));
        for (int i = 0; i < outLen; ++i)
        {
            double pos = i * step;
            if (smp.reverse) pos = (b - a - 1) - pos;
            const int i0 = juce::jlimit (0, b - a - 1, (int) pos);
            const int i1 = juce::jmin (b - a - 1, i0 + 1);
            const float fr = (float) (pos - std::floor (pos));
            sample[(size_t) i] = user->data[(size_t) (a + i0)] * (1.0f - fr) + user->data[(size_t) (a + i1)] * fr;
        }
        // tiny fades so a cut never clicks
        const int f = juce::jmin ((int) sample.size() / 2, (int) (0.002 * sr));
        for (int i = 0; i < f; ++i)
        {
            const float g = (float) i / (float) f;
            if (smp.reverse) sample[(size_t) i] *= g;
            sample[sample.size() - 1 - (size_t) i] *= g;
        }
        applyDecayTowel (sample, sr, set.decay, set.towel);
        normalise (sample, 0.9f);
    }

    Buf out;
    if (! hasSample) out = std::move (synth);
    else if (smp.mode == 1) out = std::move (sample);
    else
    {
        out.assign (juce::jmax (synth.size(), sample.size()), 0.0f);
        mix (out, synth, 0.6f);
        mix (out, sample, 0.6f);
    }
    applyAttack (out, sr, set.attack);
    normalise (out, 0.9f * trackLevel (track));
    trimTail (out, sr);
    return out;
}

//==============================================================================
void Biquad::lowPass (double sr, double f, double q)
{
    f = juce::jlimit (10.0, sr * 0.49, f);
    const double w = twoPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    b0 = (float) ((1 - c) / 2 / a0); b1 = (float) ((1 - c) / a0); b2 = b0;
    a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
}
void Biquad::highPass (double sr, double f, double q)
{
    f = juce::jlimit (10.0, sr * 0.49, f);
    const double w = twoPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    b0 = (float) ((1 + c) / 2 / a0); b1 = (float) (-(1 + c) / a0); b2 = b0;
    a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
}
void Biquad::bandPass (double sr, double f, double q)
{
    f = juce::jlimit (10.0, sr * 0.49, f);
    const double w = twoPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w), a0 = 1 + al;
    b0 = (float) (al / a0); b1 = 0; b2 = (float) (-al / a0);
    a1 = (float) (-2 * c / a0); a2 = (float) ((1 - al) / a0);
}
void Biquad::peak (double sr, double f, double g, double q)
{
    f = juce::jlimit (10.0, sr * 0.49, f);
    const double A = std::pow (10.0, g / 40.0), w = twoPi * f / sr, al = std::sin (w) / (2 * q), c = std::cos (w);
    const double a0 = 1 + al / A;
    b0 = (float) ((1 + al * A) / a0); b1 = (float) (-2 * c / a0); b2 = (float) ((1 - al * A) / a0);
    a1 = b1; a2 = (float) ((1 - al / A) / a0);
}
void Biquad::highShelf (double sr, double f, double g)
{
    f = juce::jlimit (10.0, sr * 0.49, f);
    const double A = std::pow (10.0, g / 40.0), w = twoPi * f / sr, c = std::cos (w), s = std::sin (w);
    const double al = s / 2 * std::sqrt (2.0), sa = 2 * std::sqrt (A) * al;
    const double a0 = (A + 1) - (A - 1) * c + sa;
    b0 = (float) (A * ((A + 1) + (A - 1) * c + sa) / a0);
    b1 = (float) (-2 * A * ((A - 1) + (A + 1) * c) / a0);
    b2 = (float) (A * ((A + 1) + (A - 1) * c - sa) / a0);
    a1 = (float) (2 * ((A - 1) - (A + 1) * c) / a0);
    a2 = (float) (((A + 1) - (A - 1) * c - sa) / a0);
}
} // namespace seventy
