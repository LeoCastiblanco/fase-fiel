#pragma once

#include <vector>
#include <juce_core/juce_core.h>

/** The factory sounds of LACH Melou (all made from scratch, own names), plus user presets.
    A preset holds the sound and the arpeggiator pattern; the song's key, the scale mode of
    the keys and the tension buttons stay as they are when you change sound. */
namespace Presets
{
    struct Preset
    {
        juce::String name, category;
        std::vector<std::pair<juce::String, float>> values;   // param id -> real value (not 0..1)
    };

    const juce::StringArray& soundParamIds();
    const std::vector<Preset>& factory();
    juce::StringArray categories();

    /** ~/Music/LACH Melou/Presets */
    juce::File userFolder();
}
