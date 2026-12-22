#include "app/MainWindow.h"
#include "app/MainComponent.h"
#include "platform/NativeWindow.h"

namespace pointwave
{
MainWindow::MainWindow (const juce::String& name)
    : DocumentWindow (name, theme::windowBg, DocumentWindow::allButtons)
{
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    mainComponent = std::make_unique<MainComponent> (commandManager);

    commandManager.registerAllCommandsForTarget (mainComponent.get());
    commandManager.registerAllCommandsForTarget (juce::JUCEApplication::getInstance());
    mainComponent->restoreKeyMappings();
    addKeyListener (commandManager.getKeyMappings());

    setUsingNativeTitleBar (true);
    setMenuBar (mainComponent.get(), 24);
    setContentNonOwned (mainComponent.get(), true);
    setResizable (true, false);
    setResizeLimits (900, 520, 10000, 10000);
    centreWithSize (1360, 820);
    setBackgroundColour (theme::windowBg);
    setVisible (true);

    if (auto* peer = getPeer())
        platform::setDarkTitleBar (peer->getNativeHandle(), theme::isDark(), theme::windowBg.getARGB());
}

MainWindow::~MainWindow()
{
    mainComponent->saveSettings();
    setMenuBar (nullptr);
    clearContentComponent();
    mainComponent.reset();
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}

void MainWindow::openFiles (const juce::Array<juce::File>& files)
{
    mainComponent->openFiles (files);
    toFront (true);
}

void MainWindow::requestQuit()
{
    mainComponent->requestQuit();
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}
} // namespace pointwave
