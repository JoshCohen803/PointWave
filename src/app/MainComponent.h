#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace pointwave
{
// The window's content: owns the menu bar model and (later) the toolbar,
// sidebar, waveform view, meters and status bar.
class MainComponent final : public juce::Component,
                            public juce::MenuBarModel,
                            public juce::ApplicationCommandTarget
{
public:
    explicit MainComponent (juce::ApplicationCommandManager& commandManager);
    ~MainComponent() override;

    void paint (juce::Graphics&) override;

    // MenuBarModel
    juce::StringArray getMenuBarNames() override;
    juce::PopupMenu getMenuForIndex (int menuIndex, const juce::String& menuName) override;
    void menuItemSelected (int, int) override {}

    // ApplicationCommandTarget
    juce::ApplicationCommandTarget* getNextCommandTarget() override;
    void getAllCommands (juce::Array<juce::CommandID>& commands) override;
    void getCommandInfo (juce::CommandID, juce::ApplicationCommandInfo&) override;
    bool perform (const InvocationInfo&) override;

private:
    void showAbout();

    juce::ApplicationCommandManager& commands;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};
} // namespace pointwave
