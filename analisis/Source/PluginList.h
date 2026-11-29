#pragma once

#include <juce_core/juce_core.h>
#include <vector>

/** One plugin file found on disk, with the company that makes it (for the CARGAR PLUGIN menu). */
struct PluginEntry
{
    juce::File file;
    juce::String name, vendor;
    bool isAU = false;
};

namespace PluginList
{
    /** Company name for a .vst3 / .component bundle, read from the files inside it
        (moduleinfo.json, Info.plist bundle id / copyright, AU component name). "Otros" if unknown. */
    juce::String vendorOf (const juce::File& bundle);

    /** All plugins in these files, sorted A-Z by name (vendor filled in). */
    std::vector<PluginEntry> describe (const juce::Array<juce::File>& files);

    /** Companies in A-Z order, LACH first. */
    juce::StringArray vendors (const std::vector<PluginEntry>&);
}
