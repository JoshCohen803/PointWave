#pragma once

#include "audio/Render.h"
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>

namespace pointwave
{
// A named render setup ("Spot :30", "FullShow"): format, quality, rate, loudness and folder.
// Each one is also an action (Render Preset: <name>) that can go on a key.
struct RenderPreset
{
    juce::String name;
    RenderSettings settings;
    juce::File folder;   // empty: the last folder used
};

inline std::vector<RenderPreset> loadRenderPresets (juce::PropertiesFile& props)
{
    std::vector<RenderPreset> presets;
    if (auto xml = props.getXmlValue ("renderPresets"))
        for (auto* e : xml->getChildIterator())
        {
            RenderPreset p;
            p.name = e->getStringAttribute ("name").trim();
            p.settings = RenderSettings::fromString (e->getStringAttribute ("settings"));
            p.folder = juce::File (e->getStringAttribute ("folder"));
            if (p.name.isNotEmpty())
                presets.push_back (p);
        }
    return presets;
}

inline void saveRenderPresets (juce::PropertiesFile& props, const std::vector<RenderPreset>& presets)
{
    juce::XmlElement xml ("RenderPresets");
    for (auto& p : presets)
    {
        auto* e = xml.createNewChildElement ("Preset");
        e->setAttribute ("name", p.name);
        e->setAttribute ("settings", p.settings.toString());
        e->setAttribute ("folder", p.folder.getFullPathName());
    }
    props.setValue ("renderPresets", &xml);
    props.saveIfNeeded();
}

// Josh's two presets, added once on a new install (deleting them later doesn't bring them back):
// MP3 192 kbps at the source's rate and loudness, each to its own SportsTalk folder.
inline void addDefaultRenderPresets (juce::PropertiesFile& props)
{
    if (props.getBoolValue ("defaultRenderPresetsAdded", false))
        return;

    auto presets = loadRenderPresets (props);
    RenderSettings mp3;
    mp3.format = RenderSettings::Format::mp3;
    mp3.mp3Kbps = 192;
    mp3.sampleRate = 0.0;   // same as the source
    mp3.loudness = 0.0f;    // leave the level alone

    const juce::String base ("C:\\Users\\THEPOINT-NEWINTERNET\\Desktop\\SportsTalk\\SportsTalkShows-Guests\\");
    const std::pair<const char*, const char*> defaults[] = { { "Guests", "Guests-NEW" }, { "FullShow", "SportsTalkShows-NEW" } };
    for (const auto& [name, folder] : defaults)
    {
        const bool exists = std::any_of (presets.begin(), presets.end(), [n = juce::String (name)] (const RenderPreset& p) { return p.name.equalsIgnoreCase (n); });
        if (! exists)
            presets.push_back ({ name, mp3, juce::File (base + folder) });
    }
    saveRenderPresets (props, presets);
    props.setValue ("defaultRenderPresetsAdded", true);
    props.saveIfNeeded();
}
} // namespace pointwave
