#include "PluginList.h"

namespace
{
    // Nice names for the middle part of common bundle ids (com.<this>.plugin).
    juce::String knownVendor (const juce::String& idPart)
    {
        static const std::pair<const char*, const char*> table[] {
            { "uaudio", "Universal Audio" }, { "universalaudio", "Universal Audio" }, { "arturia", "Arturia" },
            { "izotope", "iZotope" }, { "plugin-alliance", "Plugin Alliance" }, { "pluginalliance", "Plugin Alliance" },
            { "brainworx", "Plugin Alliance" }, { "lachmusic", "LACH" }, { "klevgrand", "Klevgrand" }, { "xfer", "Xfer Records" },
            { "xferrecords", "Xfer Records" }, { "audiomovers", "Audiomovers" }, { "timeoffaudio", "Time Off Audio" },
            { "splice", "Splice" }, { "pluginboutique", "Plugin Boutique" }, { "oeksound", "oeksound" },
            { "xlnaudio", "XLN Audio" }, { "wavealchemy", "Wave Alchemy" }, { "voxsamples", "Vox Samples" },
            { "toguaudioline", "TAL" }, { "tailorednoise", "Tailored Noise" }, { "soniccharge", "Sonic Charge" },
            { "sonarworks", "Sonarworks" }, { "softube", "Softube" }, { "output", "Output" },
            { "native-instruments", "Native Instruments" }, { "nativeinstruments", "Native Instruments" },
            { "limoseries", "Limo Series" }, { "leapwingaudio", "Leapwing Audio" }, { "fabfilter", "FabFilter" },
            { "antares", "Antares" }, { "waves", "Waves" }, { "soundtoys", "Soundtoys" }, { "valhalladsp", "Valhalla DSP" },
            { "cymatics", "Cymatics" }, { "slatedigital", "Slate Digital" }, { "eventide", "Eventide" },
            { "spectrasonics", "Spectrasonics" }, { "u-he", "u-he" }, { "kiloheartz", "Kilohearts" }, { "kilohearts", "Kilohearts" },
            { "sonible", "sonible" }, { "baby-audio", "Baby Audio" }, { "babyaudio", "Baby Audio" }, { "celemony", "Celemony" },
            { "ableton", "Ableton" }, { "apple", "Apple" }, { "futureaudioworkshop", "Future Audio Workshop" },
            { "sonicacademy", "Sonic Academy" }, { "kshmr", "KSHMR" }, { "blackboxanalogdesign", "Black Box Analog Design" },
        };
        const auto key = idPart.toLowerCase();
        for (auto& [k, v] : table)
            if (key == k) return juce::String::fromUTF8 (v);
        return {};
    }

    /** Reads <key>name</key><string>value</string> pairs from an XML Info.plist. */
    juce::String plistString (const juce::XmlElement& dict, const juce::String& key)
    {
        for (auto* e = dict.getFirstChildElement(); e != nullptr; e = e->getNextElement())
            if (e->hasTagName ("key") && e->getAllSubText().trim() == key)
                if (auto* v = e->getNextElement(); v != nullptr && v->hasTagName ("string"))
                    return v->getAllSubText().trim();
        return {};
    }

    /** "FabFilter Pro-Q 3.24, Copyright © 2002-2023 FabFilter" -> "FabFilter". */
    juce::String vendorFromCopyright (juce::String s)
    {
        int at = s.indexOf (juce::String::fromUTF8 ("©"));
        int skip = 1;
        if (at < 0) { at = s.indexOfIgnoreCase ("(c)"); skip = 3; }
        if (at < 0) return {};
        s = s.substring (at + skip).trim();
        while (s.isNotEmpty() && (juce::CharacterFunctions::isDigit (s[0]) || s[0] == '-' || s[0] == ',' || s[0] == ' '))
            s = s.substring (1);
        s = s.upToFirstOccurrenceOf (".", false, false).upToFirstOccurrenceOf (",", false, false).trim();
        for (auto* suffix : { " GmbH", " Inc", " LLC", " Ltd", " AB", " USA", " All rights reserved" })
            if (s.endsWithIgnoreCase (suffix)) s = s.dropLastCharacters ((int) strlen (suffix)).trim();
        return s.length() >= 2 && s.length() <= 40 ? s : juce::String();
    }
}

juce::String PluginList::vendorOf (const juce::File& bundle)
{
    juce::String moduleVendor, copyrightVendor, idVendor, auVendor;

    // VST3 moduleinfo.json: "Vendor": "..."
    const auto info = bundle.getChildFile ("Contents/Resources/moduleinfo.json");
    if (info.existsAsFile())
    {
        const auto text = info.loadFileAsString();
        const int at = text.indexOf ("\"Vendor\"");
        if (at >= 0)
            moduleVendor = text.substring (at + 8).fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false).trim();
    }

    if (auto xml = juce::parseXML (bundle.getChildFile ("Contents/Info.plist")))
        if (auto* dict = xml->getChildByName ("dict"))
        {
            const auto id = plistString (*dict, "CFBundleIdentifier");
            juce::StringArray parts;
            parts.addTokens (id, ".", {});
            if (parts.size() >= 3) idVendor = parts[1];
            copyrightVendor = vendorFromCopyright (plistString (*dict, "CFBundleGetInfoString"));
            if (copyrightVendor.isEmpty()) copyrightVendor = vendorFromCopyright (plistString (*dict, "NSHumanReadableCopyright"));

            // Audio Units: AudioComponents -> name = "Company: Plugin".
            for (auto* e = dict->getFirstChildElement(); e != nullptr; e = e->getNextElement())
                if (e->hasTagName ("key") && e->getAllSubText().trim() == "AudioComponents")
                    if (auto* arr = e->getNextElement())
                        if (auto* comp = arr->getChildByName ("dict"))
                        {
                            const auto n = plistString (*comp, "name");
                            if (n.contains (":")) auVendor = n.upToFirstOccurrenceOf (":", false, false).trim();
                        }
        }

    if (auto k = knownVendor (idVendor); k.isNotEmpty()) return k;
    if (moduleVendor == "LEO" || moduleVendor == "LACH Music") return "LACH";
    if (moduleVendor.isNotEmpty()) return moduleVendor;
    if (auVendor.isNotEmpty()) return auVendor;
    if (copyrightVendor.isNotEmpty()) return copyrightVendor;
    if (idVendor.isNotEmpty() && ! idVendor.equalsIgnoreCase ("vst3") && ! idVendor.containsChar (' '))
        return idVendor.substring (0, 1).toUpperCase() + idVendor.substring (1);
    if (bundle.getFileName().startsWithIgnoreCase ("LACH")) return "LACH";
    return "Otros";
}

std::vector<PluginEntry> PluginList::describe (const juce::Array<juce::File>& files)
{
    std::vector<PluginEntry> out;
    for (auto& f : files)
        out.push_back ({ f, f.getFileNameWithoutExtension(), vendorOf (f), f.hasFileExtension ("component") });
    std::sort (out.begin(), out.end(), [] (const PluginEntry& a, const PluginEntry& b)
    {
        const int c = a.name.compareNatural (b.name);
        return c != 0 ? c < 0 : (! a.isAU && b.isAU);
    });
    return out;
}

juce::StringArray PluginList::vendors (const std::vector<PluginEntry>& list)
{
    juce::StringArray v;
    for (auto& e : list) v.addIfNotAlreadyThere (e.vendor);
    v.sortNatural();
    if (v.contains ("Otros")) { v.removeString ("Otros"); v.add ("Otros"); }
    if (v.contains ("LACH")) { v.removeString ("LACH"); v.insert (0, "LACH"); }
    return v;
}
