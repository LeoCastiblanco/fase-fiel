// LACH Phase Prism, FASE LINEAL mode: the same per-band fixes (ANCHO, MONO, SOLO) done with
// linear-phase FIR filters, so no frequency is shifted in time. The price is latency
// (about 85 ms, reported to the host, which compensates it).
//
// The five bands come from symmetric low-pass FIRs: band k = LP(k) - LP(k-1), so the five
// together add up to a pure delay. Mid and side each go through ONE combined filter:
// mid = sum(solo_k * band_k), side = sum(solo_k * width_k * band_k).
#pragma once

#include <juce_dsp/juce_dsp.h>
#include "PhaseAnalyzer.h"

class LinearFixer
{
public:
    void prepare (double sampleRate, int maxBlock);
    void reset();
    /** Kernel length (odd) and latency in samples. */
    int getLatency() const noexcept { return (kernelLength - 1) / 2; }

    /** Message thread: rebuilds the two filters if anything changed. True if it did. */
    bool setTargets (const float splitHz[lph::numSplits], const float midGain[lph::numBands], const float sideGain[lph::numBands]);
    bool isReady() const noexcept { return ready.load(); }

    /** Audio thread. */
    void process (float* left, float* right, int numSamples);

    /** Builds the band filters (exposed for the tests). */
    static std::vector<std::vector<float>> designBands (double sampleRate, int length, const float splitHz[lph::numSplits]);

private:
    double sr = 48000.0;
    int kernelLength = 8191, maxBlock = 512;
    std::array<float, lph::numSplits> lastSplits {};
    std::array<float, lph::numBands> lastMid {}, lastSide {};
    std::vector<std::vector<float>> bands;
    juce::dsp::Convolution midConv, sideConv;
    juce::AudioBuffer<float> mid, side;
    std::atomic<bool> ready { false };
};
