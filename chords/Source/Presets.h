#pragma once

#include <vector>
#include <juce_core/juce_core.h>

/** The 50 factory sounds of LACH Chords, plus helpers for user presets.
    A preset only holds sound settings (engine, filter, envelopes, effects, bass sound);
    the chord settings (key, scale, colours ...) stay as they are when you change sound. */
namespace Presets
{
    struct Preset
    {
        juce::String name, category;
        std::vector<std::pair<juce::String, float>> values;   // param id -> real value (not 0..1)
    };

    /** Parameter ids that belong to a sound (everything a preset stores). */
    const juce::StringArray& soundParamIds();

    const std::vector<Preset>& factory();

    /** ~/Music/LACH Chords/Presets */
    juce::File userFolder();
}
