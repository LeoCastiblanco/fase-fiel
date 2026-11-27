#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

/** Built-in sounds, generated in code, so the plugin works before you load your own. */
namespace DefaultSamples
{
    juce::AudioBuffer<float> makeKick  (double sampleRate);
    juce::AudioBuffer<float> makeSnare (double sampleRate);
}
