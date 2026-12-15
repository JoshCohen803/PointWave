#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace pointwave
{
// The VST3 plug-ins PointWave knows about (found by Settings > Plugins > scan),
// and creating instances of them. Message thread only.
class PluginHost final : private juce::ChangeListener
{
public:
    explicit PluginHost (juce::PropertiesFile& settings);
    ~PluginHost() override;

    juce::AudioPluginFormatManager& getFormats() noexcept { return formats; }
    juce::KnownPluginList& getKnownPlugins() noexcept     { return known; }

    // Effect plug-ins (instruments excluded), sorted by manufacturer then name.
    juce::Array<juce::PluginDescription> getEffects() const;

    // Creates an instance with a stereo layout where the plug-in allows one.
    std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription& description,
                                                       double sampleRate, int blockSize, juce::String& error);

    // Where a crashing scan is recorded, so that plug-in is skipped next time.
    juce::File getDeadMansPedalFile() const;

    // The plug-in's last settings, restored when it's opened again.
    void saveState (const juce::PluginDescription& description, juce::AudioPluginInstance& instance);
    void restoreState (const juce::PluginDescription& description, juce::AudioPluginInstance& instance);

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    juce::PropertiesFile& props;
    juce::AudioPluginFormatManager formats;
    juce::KnownPluginList known;
};
} // namespace pointwave
