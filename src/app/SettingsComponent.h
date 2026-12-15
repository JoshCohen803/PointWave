#pragma once

#include "ui/Theme.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace pointwave
{
// Settings dialog content. For now: the Windows audio output device.
class SettingsComponent final : public juce::Component
{
public:
    explicit SettingsComponent (juce::AudioDeviceManager& deviceManager)
        : deviceSelector (deviceManager, 0, 0, 1, 2, false, false, true, false)
    {
        addAndMakeVisible (deviceSelector);
        setSize (520, 330);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (15.0f, true));
        g.drawText ("Audio Output", getLocalBounds().reduced (16, 12).removeFromTop (22), juce::Justification::centredLeft);
    }

    void resized() override
    {
        deviceSelector.setBounds (getLocalBounds().reduced (8).withTrimmedTop (34));
    }

    static void show (juce::AudioDeviceManager& deviceManager, juce::Component* parent)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new SettingsComponent (deviceManager));
        options.dialogTitle = "Settings";
        options.dialogBackgroundColour = theme::windowBg;
        options.componentToCentreAround = parent;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.escapeKeyTriggersCloseButton = true;
        options.launchAsync();
    }

private:
    juce::AudioDeviceSelectorComponent deviceSelector;
};
} // namespace pointwave
