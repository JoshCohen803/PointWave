#pragma once

#include <juce_gui_extra/juce_gui_extra.h>

namespace pointwave
{
class MainComponent;

class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow (const juce::String& name);
    ~MainWindow() override;

    void closeButtonPressed() override;

private:
    juce::ApplicationCommandManager commandManager;
    std::unique_ptr<MainComponent> mainComponent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};
} // namespace pointwave
