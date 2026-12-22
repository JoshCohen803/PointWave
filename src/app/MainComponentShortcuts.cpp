// MainComponent: Help > Keyboard Shortcuts, and keeping the user's keys between runs.

#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "ui/ShortcutsDialog.h"

namespace pointwave
{
void MainComponent::showKeyboardShortcuts()
{
    juce::Component::SafePointer<MainComponent> safe (this);
    ShortcutsDialog::Callbacks callbacks;
    callbacks.changed = [safe] { if (auto* self = safe.getComponent()) self->saveKeyMappings(); };
    callbacks.presetCommand = [safe] (const juce::String& name) -> juce::CommandID
    {
        auto* self = safe.getComponent();
        if (self == nullptr)
            return 0;
        auto* props = self->appProperties.getUserSettings();
        auto presets = loadRenderPresets (*props);
        for (int i = 0; i < (int) presets.size(); ++i)
            if (presets[(size_t) i].name.equalsIgnoreCase (name))
                return renderPresetBase + i;
        if ((int) presets.size() >= maxRenderPresets)
            return 0;

        // A new preset from the current render settings; Josh sets it up in the Render window.
        RenderPreset preset;
        preset.name = name;
        preset.settings = RenderSettings::fromString (props->getValue ("renderSettings", RenderSettings().toString()));
        preset.folder = juce::File (props->getValue ("renderFolder"));
        presets.push_back (preset);
        self->renderPresetsChanged (presets);
        return renderPresetBase + (int) presets.size() - 1;
    };
    ShortcutsDialog::show (commands, std::move (callbacks), this);
}

void MainComponent::saveKeyMappings()
{
    auto* props = appProperties.getUserSettings();
    if (auto xml = commands.getKeyMappings()->createXml (true))
        props->setValue ("keyMappings", xml.get());
    props->saveIfNeeded();
}

void MainComponent::restoreKeyMappings()
{
    if (auto xml = appProperties.getUserSettings()->getXmlValue ("keyMappings"))
        commands.getKeyMappings()->restoreFromXml (*xml);
}
} // namespace pointwave
