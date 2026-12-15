#pragma once

#include "ui/Theme.h"
#include "update/UpdateManager.h"
#include "platform/NativeWindow.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace pointwave
{
// Settings > Audio: the Windows output device.
class AudioSettingsPage final : public juce::Component
{
public:
    explicit AudioSettingsPage (juce::AudioDeviceManager& deviceManager)
        : deviceSelector (deviceManager, 0, 0, 1, 2, false, false, true, false)
    {
        addAndMakeVisible (deviceSelector);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (14.0f, true));
        g.drawText ("Audio output", getLocalBounds().reduced (16, 12).removeFromTop (20), juce::Justification::centredLeft);
    }

    void resized() override
    {
        deviceSelector.setBounds (getLocalBounds().reduced (8).withTrimmedTop (30));
    }

private:
    juce::AudioDeviceSelectorComponent deviceSelector;
};

// Settings > Updates: automatic checks and a manual "Check for updates".
class UpdateSettingsPage final : public juce::Component,
                                 private juce::ChangeListener
{
public:
    UpdateSettingsPage (UpdateManager& manager, juce::PropertiesFile& settings)
        : updates (manager), props (settings)
    {
        autoCheck.setButtonText ("Check for updates automatically (on launch and every "
                                 + juce::String (UpdateManager::checkIntervalHours) + " hours)");
        autoCheck.setToggleState (updates.isAutoCheckEnabled(), juce::dontSendNotification);
        autoCheck.onClick = [this]
        {
            const bool on = autoCheck.getToggleState();
            props.setValue ("autoCheckUpdates", on);
            props.saveIfNeeded();
            updates.setAutoCheck (on);
        };

        checkButton.setButtonText ("Check for updates");
        checkButton.onClick = [this] { updates.checkNow(); };

        notesLink.setButtonText ("What's new");
        notesLink.setFont (theme::uiFont (13.0f), false, juce::Justification::centredLeft);

        for (auto* c : std::initializer_list<juce::Component*> { &autoCheck, &checkButton, &status, &notesLink })
            addAndMakeVisible (c);

        status.setFont (theme::uiFont (13.0f));
        status.setColour (juce::Label::textColourId, theme::text);
        status.setJustificationType (juce::Justification::topLeft);

        updates.addChangeListener (this);
        refresh();
    }

    ~UpdateSettingsPage() override
    {
        updates.removeChangeListener (this);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        auto r = getLocalBounds().reduced (16, 12);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (14.0f, true));
        g.drawText ("Updates", r.removeFromTop (20), juce::Justification::centredLeft);
        g.setFont (theme::uiFont (13.0f));
        g.setColour (theme::textDim);
        g.drawText ("You have PointWave " + updates.getCurrentVersion() + ".", r.removeFromTop (24),
                    juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12).withTrimmedTop (52);
        autoCheck.setBounds (r.removeFromTop (24));
        r.removeFromTop (12);
        checkButton.setBounds (r.removeFromTop (28).removeFromLeft (150));
        r.removeFromTop (12);
        status.setBounds (r.removeFromTop (60));
        notesLink.setBounds (r.removeFromTop (22).removeFromLeft (120));
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    void refresh()
    {
        using S = UpdateManager::State;
        juce::String text;
        const auto& rel = updates.getRelease();

        switch (updates.getState())
        {
            case S::idle:           text = "Not checked yet."; break;
            case S::checking:       text = "Checking for updates..."; break;
            case S::upToDate:       text = "PointWave is up to date."; break;
            case S::available:      text = "PointWave " + rel.version + " is available. Use \"Update now\" in the bar at the top of the window."; break;
            case S::downloading:    text = "Downloading PointWave " + rel.version + "..."; break;
            case S::readyToInstall: text = "PointWave " + rel.version + " is downloaded and will install when playback stops."; break;
            case S::failed:         text = "Couldn't check for updates: " + updates.getError(); break;
        }

        if (updates.getLastChecked() != juce::Time())
            text << "\nLast checked " << updates.getLastChecked().toString (true, true, false);

        status.setText (text, juce::dontSendNotification);
        checkButton.setEnabled (updates.getState() != S::checking && updates.getState() != S::downloading);

        const bool hasRelease = rel.pageUrl.isNotEmpty() && updates.getState() == S::available;
        notesLink.setVisible (hasRelease);
        if (hasRelease)
            notesLink.setURL (juce::URL (rel.pageUrl));
    }

    UpdateManager& updates;
    juce::PropertiesFile& props;
    juce::ToggleButton autoCheck;
    juce::TextButton checkButton;
    juce::Label status;
    juce::HyperlinkButton notesLink;
};

// Settings > Appearance: light or dark theme.
class AppearanceSettingsPage final : public juce::Component
{
public:
    explicit AppearanceSettingsPage (std::function<void (bool)> setDarkTheme)
        : setDark (std::move (setDarkTheme))
    {
        light.setButtonText ("Light");
        dark.setButtonText ("Dark");
        for (auto* b : { &light, &dark })
        {
            b->setRadioGroupId (1);
            addAndMakeVisible (b);
        }
        (theme::isDark() ? dark : light).setToggleState (true, juce::dontSendNotification);

        light.onClick = [this] { if (light.getToggleState() && theme::isDark()) setDark (false); };
        dark.onClick  = [this] { if (dark.getToggleState() && ! theme::isDark()) setDark (true); };
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (14.0f, true));
        g.drawText ("Theme", getLocalBounds().reduced (16, 12).removeFromTop (20), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 12).withTrimmedTop (30);
        light.setBounds (r.removeFromTop (24).removeFromLeft (200));
        r.removeFromTop (4);
        dark.setBounds (r.removeFromTop (24).removeFromLeft (200));
    }

private:
    std::function<void (bool)> setDark;
    juce::ToggleButton light, dark;
};

// The Settings window: one tab per area.
class SettingsComponent final : public juce::Component
{
public:
    SettingsComponent (juce::AudioDeviceManager& deviceManager, UpdateManager& updates, juce::PropertiesFile& props,
                       std::function<void (bool)> setDarkTheme)
    {
        tabs.setTabBarDepth (28);
        tabs.setOutline (0);
        tabs.addTab ("Audio", theme::windowBg, new AudioSettingsPage (deviceManager), true);
        tabs.addTab ("Updates", theme::windowBg, new UpdateSettingsPage (updates, props), true);
        tabs.addTab ("Appearance", theme::windowBg, new AppearanceSettingsPage (std::move (setDarkTheme)), true);
        addAndMakeVisible (tabs);
        setSize (560, 400);
    }

    void resized() override { tabs.setBounds (getLocalBounds()); }

    void lookAndFeelChanged() override
    {
        for (int i = 0; i < tabs.getNumTabs(); ++i)
            tabs.setTabBackgroundColour (i, theme::windowBg);
    }

    static void show (juce::AudioDeviceManager& deviceManager, UpdateManager& updates,
                      juce::PropertiesFile& props, juce::Component* parent, int initialTab,
                      std::function<void (bool)> setDarkTheme)
    {
        auto* content = new SettingsComponent (deviceManager, updates, props, std::move (setDarkTheme));
        content->tabs.setCurrentTabIndex (initialTab);

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (content);
        options.dialogTitle = "Settings";
        options.dialogBackgroundColour = theme::windowBg;
        options.componentToCentreAround = parent;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.escapeKeyTriggersCloseButton = true;
        if (auto* window = options.launchAsync())
            if (auto* peer = window->getPeer())
                platform::setDarkTitleBar (peer->getNativeHandle(), theme::isDark());
    }

private:
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
};
} // namespace pointwave
