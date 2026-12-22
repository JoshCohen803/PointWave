#pragma once

#include "audio/Render.h"
#include <juce_data_structures/juce_data_structures.h>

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
} // namespace pointwave
