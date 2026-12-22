#pragma once

#include "ui/Theme.h"
#include "update/UpdateManager.h"
#include "plugins/PluginHost.h"
#include "platform/NativeWindow.h"
#include "ui/RecordingSettingsPage.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace pointwave
{
// Settings > Audio: the Windows output device (recording has its own tab).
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

        channel.addItem ("Stable: tested releases (for station PCs)", 1);
        channel.addItem ("Beta: every new version as soon as it's out", 2);
        channel.setSelectedId (updates.isBetaChannel() ? 2 : 1, juce::dontSendNotification);
        channel.onChange = [this]
        {
            const bool beta = channel.getSelectedId() == 2;
            props.setValue ("updateChannel", beta ? "beta" : "stable");
            props.saveIfNeeded();
            updates.setBetaChannel (beta);
            updates.checkNow();
        };

        rollback.setButtonText ("Go back to an earlier version...");
        rollback.setTooltip ("If a new version causes trouble, reinstall one of the previous versions");
        rollback.onClick = [this] { chooseEarlierVersion(); };

        notesLink.setButtonText ("What's new");
        notesLink.setFont (theme::uiFont (13.0f), false, juce::Justification::centredLeft);

        for (auto* c : std::initializer_list<juce::Component*> { &autoCheck, &channelLabel, &channel, &checkButton, &rollback, &status, &notesLink })
            addAndMakeVisible (c);

        channelLabel.setText ("Channel", juce::dontSendNotification);
        channelLabel.setFont (theme::uiFont (13.0f));
        channelLabel.setColour (juce::Label::textColourId, theme::text);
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
        r.removeFromTop (10);
        {
            auto row = r.removeFromTop (28);
            channelLabel.setBounds (row.removeFromLeft (70));
            channel.setBounds (row.removeFromLeft (360));
        }
        r.removeFromTop (12);
        {
            auto row = r.removeFromTop (28);
            checkButton.setBounds (row.removeFromLeft (150));
            row.removeFromLeft (10);
            rollback.setBounds (row.removeFromLeft (230));
        }
        r.removeFromTop (12);
        status.setBounds (r.removeFromTop (60));
        notesLink.setBounds (r.removeFromTop (22).removeFromLeft (120));
    }

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

    // Lists the previous releases (from the last check) and reinstalls the chosen one.
    void chooseEarlierVersion()
    {
        const auto& earlier = updates.getEarlierReleases();
        if (earlier.empty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Earlier versions",
                updates.getLastChecked() == juce::Time()
                    ? "Click \"Check for updates\" first, so PointWave can see which versions are available."
                    : "No earlier versions with an installer were found.", "OK", this);
            return;
        }

        juce::PopupMenu menu;
        menu.addSectionHeader ("Reinstall an earlier version");
        for (size_t i = 0; i < earlier.size(); ++i)
            menu.addItem ((int) i + 1, "PointWave " + earlier[i].version + (earlier[i].prerelease ? "  (beta)" : ""));

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&rollback),
                            [safe = juce::Component::SafePointer<UpdateSettingsPage> (this)] (int result)
        {
            if (safe == nullptr || result <= 0 || result > (int) safe->updates.getEarlierReleases().size())
                return;
            const auto chosen = safe->updates.getEarlierReleases()[(size_t) result - 1];
            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::QuestionIcon)
                .withTitle ("Go back to PointWave " + chosen.version + "?")
                .withMessage ("PointWave " + chosen.version + " will be downloaded and installed in place of " + safe->updates.getCurrentVersion()
                    + ". Your files, settings and shortcuts are kept.\n\nIt installs once playback has stopped and your changes are saved, "
                      "then PointWave restarts. Automatic checks will offer the newer version again; turn them off here to stay on "
                    + chosen.version + ".")
                .withButton ("Go Back", 1)
                .withButton ("Cancel", 0),
                [safe, chosen] (int result)
                {
                    if (safe != nullptr && result == 1)
                        safe->updates.installRelease (chosen);
                });
        });
    }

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
    juce::TextButton rollback;
    juce::Label channelLabel;
    juce::ComboBox channel;
    juce::Label status;
    juce::HyperlinkButton notesLink;
};

// Settings > Appearance: light or dark theme, and interface size.
class AppearanceSettingsPage final : public juce::Component
{
public:
    AppearanceSettingsPage (std::function<void (bool)> setDarkTheme, juce::PropertiesFile& settings)
        : setDark (std::move (setDarkTheme)), props (settings)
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

        const int current = juce::roundToInt (props.getDoubleValue ("uiScale", 1.0) * 100.0);
        int id = 1;
        for (auto percent : interfaceSizes)
        {
            size.addItem (juce::String (percent) + "%", id);
            if (percent == current)
                size.setSelectedId (id, juce::dontSendNotification);
            ++id;
        }
        if (size.getSelectedId() == 0)
            size.setSelectedId (1, juce::dontSendNotification);

        size.onChange = [this]
        {
            const auto scale = interfaceSizes[size.getSelectedItemIndex()] / 100.0;
            props.setValue ("uiScale", scale);
            props.saveIfNeeded();
            juce::Desktop::getInstance().setGlobalScaleFactor ((float) scale);
        };
        addAndMakeVisible (size);
    }

    // Applies the saved interface size; call once at startup before windows open.
    static void applySavedScale (juce::PropertiesFile& settings)
    {
        const auto scale = juce::jlimit (1.0, 2.0, settings.getDoubleValue ("uiScale", 1.0));
        juce::Desktop::getInstance().setGlobalScaleFactor ((float) scale);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        auto r = getLocalBounds().reduced (20, 16);
        g.setColour (theme::text);
        g.setFont (theme::semiboldFont (15.0f));
        g.drawText ("Theme", r.removeFromTop (22), juce::Justification::centredLeft);
        r.removeFromTop (86);
        g.drawText ("Interface size", r.removeFromTop (22), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        r.removeFromTop (50);
        g.drawText ("Makes every part of PointWave bigger or smaller.", r.removeFromTop (22), juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (20, 16).withTrimmedTop (28);
        light.setBounds (r.removeFromTop (28).removeFromLeft (200));
        r.removeFromTop (4);
        dark.setBounds (r.removeFromTop (28).removeFromLeft (200));
        r.removeFromTop (54);
        size.setBounds (r.removeFromTop (32).removeFromLeft (160));
    }

private:
    static constexpr int interfaceSizes[] = { 100, 115, 130, 150 };

    std::function<void (bool)> setDark;
    juce::PropertiesFile& props;
    juce::ToggleButton light, dark;
    juce::ComboBox size;
};

// Settings > Plugins: find VST3 plug-ins (Options > Scan).
class PluginSettingsPage final : public juce::Component
{
public:
    PluginSettingsPage (PluginHost& host, juce::PropertiesFile& props)
        : list (host.getFormats(), host.getKnownPlugins(), host.getDeadMansPedalFile(), &props, true)
    {
        addAndMakeVisible (list);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        auto r = getLocalBounds().reduced (16, 12);
        g.setColour (theme::text);
        g.setFont (theme::uiFont (14.0f, true));
        g.drawText ("VST3 plug-ins", r.removeFromTop (20), juce::Justification::centredLeft);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (12.5f));
        g.drawFittedText ("Click Options, then \"Scan for new or updated VST3 plug-ins\". Found plug-ins appear in "
                          "Effects > VST3 Plug-ins.", r.removeFromTop (36), juce::Justification::centredLeft, 2);
    }

    void resized() override
    {
        list.setBounds (getLocalBounds().reduced (12).withTrimmedTop (60));
    }

private:
    juce::PluginListComponent list;
};

// The Settings window: one tab per area.
class SettingsComponent final : public juce::Component
{
public:
    SettingsComponent (juce::AudioDeviceManager& deviceManager, UpdateManager& updates, juce::PropertiesFile& props,
                       std::function<void (bool)> setDarkTheme, PluginHost& plugins, Recorder& recorder)
    {
        tabs.setTabBarDepth (36);
        tabs.setOutline (0);
        tabs.addTab ("Audio", theme::windowBg, new AudioSettingsPage (deviceManager), true);
        tabs.addTab ("Updates", theme::windowBg, new UpdateSettingsPage (updates, props), true);
        tabs.addTab ("Appearance", theme::windowBg, new AppearanceSettingsPage (std::move (setDarkTheme), props), true);
        tabs.addTab ("Plugins", theme::windowBg, new PluginSettingsPage (plugins, props), true);
        tabs.addTab ("Recording", theme::windowBg, new RecordingSettingsPage (recorder, props), true);   // last: callers open tabs by index
        addAndMakeVisible (tabs);
        setSize (720, 520);
    }

    void resized() override { tabs.setBounds (getLocalBounds()); }

    void lookAndFeelChanged() override
    {
        for (int i = 0; i < tabs.getNumTabs(); ++i)
            tabs.setTabBackgroundColour (i, theme::windowBg);
    }

    static void show (juce::AudioDeviceManager& deviceManager, UpdateManager& updates,
                      juce::PropertiesFile& props, juce::Component* parent, int initialTab,
                      std::function<void (bool)> setDarkTheme, PluginHost& plugins, Recorder& recorder)
    {
        auto* content = new SettingsComponent (deviceManager, updates, props, std::move (setDarkTheme), plugins, recorder);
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
                platform::setDarkTitleBar (peer->getNativeHandle(), theme::isDark(), theme::windowBg.getARGB());
    }

private:
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
};
} // namespace pointwave
