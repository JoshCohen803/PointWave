#include "plugins/PluginHost.h"

namespace pointwave
{
PluginHost::PluginHost (juce::PropertiesFile& settings) : props (settings)
{
    formats.addFormat (std::make_unique<juce::VST3PluginFormat>());

    if (auto xml = props.getXmlValue ("knownPlugins"))
        known.recreateFromXml (*xml);

    known.addChangeListener (this);
}

PluginHost::~PluginHost()
{
    known.removeChangeListener (this);
}

void PluginHost::changeListenerCallback (juce::ChangeBroadcaster*)
{
    if (auto xml = known.createXml())
    {
        props.setValue ("knownPlugins", xml.get());
        props.saveIfNeeded();
    }
}

juce::Array<juce::PluginDescription> PluginHost::getEffects() const
{
    juce::Array<juce::PluginDescription> result;
    for (const auto& d : known.getTypes())
        if (! d.isInstrument)
            result.add (d);

    std::sort (result.begin(), result.end(), [] (const auto& a, const auto& b)
    {
        const auto byMaker = a.manufacturerName.compareIgnoreCase (b.manufacturerName);
        return byMaker != 0 ? byMaker < 0 : a.name.compareIgnoreCase (b.name) < 0;
    });
    return result;
}

std::unique_ptr<juce::AudioPluginInstance> PluginHost::create (const juce::PluginDescription& description,
                                                               double sampleRate, int blockSize, juce::String& error)
{
    auto instance = formats.createPluginInstance (description, sampleRate, blockSize, error);
    if (instance == nullptr)
    {
        if (error.isEmpty())
            error = "Couldn't load " + description.name + ".";
        return nullptr;
    }

    // Prefer stereo in, stereo out; otherwise keep whatever the plug-in chose.
    juce::AudioProcessor::BusesLayout stereo;
    stereo.inputBuses.add (juce::AudioChannelSet::stereo());
    stereo.outputBuses.add (juce::AudioChannelSet::stereo());
    if (instance->checkBusesLayoutSupported (stereo))
        instance->setBusesLayout (stereo);
    instance->enableAllBuses();

    if (instance->getTotalNumOutputChannels() == 0)
    {
        error = description.name + " has no audio outputs.";
        return nullptr;
    }
    return instance;
}

juce::File PluginHost::getDeadMansPedalFile() const
{
    return props.getFile().getSiblingFile ("PluginScanCrash.txt");
}

void PluginHost::saveState (const juce::PluginDescription& description, juce::AudioPluginInstance& instance)
{
    juce::MemoryBlock state;
    instance.getStateInformation (state);
    props.setValue ("pluginState." + description.createIdentifierString(), state.toBase64Encoding());
    props.saveIfNeeded();
}

void PluginHost::restoreState (const juce::PluginDescription& description, juce::AudioPluginInstance& instance)
{
    const auto encoded = props.getValue ("pluginState." + description.createIdentifierString());
    juce::MemoryBlock state;
    if (encoded.isNotEmpty() && state.fromBase64Encoding (encoded) && state.getSize() > 0)
        instance.setStateInformation (state.getData(), (int) state.getSize());
}
} // namespace pointwave
