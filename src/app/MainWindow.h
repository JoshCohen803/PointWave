#pragma once

#include "ui/PointWaveLookAndFeel.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace pointwave
{
class MainComponent;

class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow (const juce::String& name);
    ~MainWindow() override;

    void openFiles (const juce::Array<juce::File>& files);
    void closeButtonPressed() override;
    void requestQuit();

private:
    PointWaveLookAndFeel lookAndFeel;
    juce::ApplicationCommandManager commandManager;
    std::unique_ptr<MainComponent> mainComponent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
};
} // namespace pointwave
