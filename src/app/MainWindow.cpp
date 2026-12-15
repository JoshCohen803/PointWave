#include "app/MainWindow.h"
#include "app/MainComponent.h"

namespace pointwave
{
MainWindow::MainWindow (const juce::String& name)
    : DocumentWindow (name, juce::Colour (0xfff0f0f0), DocumentWindow::allButtons)
{
    if (auto* lnf = dynamic_cast<juce::LookAndFeel_V4*> (&juce::LookAndFeel::getDefaultLookAndFeel()))
        lnf->setColourScheme (juce::LookAndFeel_V4::getLightColourScheme());
    juce::LookAndFeel::getDefaultLookAndFeel().setDefaultSansSerifTypefaceName ("Segoe UI");

    mainComponent = std::make_unique<MainComponent> (commandManager);

    commandManager.registerAllCommandsForTarget (mainComponent.get());
    commandManager.registerAllCommandsForTarget (juce::JUCEApplication::getInstance());
    addKeyListener (commandManager.getKeyMappings());

    setUsingNativeTitleBar (true);
    setMenuBar (mainComponent.get(), 22);
    setContentNonOwned (mainComponent.get(), true);
    setResizable (true, false);
    setResizeLimits (800, 500, 10000, 10000);
    centreWithSize (1280, 800);
    setVisible (true);
}

MainWindow::~MainWindow()
{
    setMenuBar (nullptr);
    clearContentComponent();
}

void MainWindow::closeButtonPressed()
{
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
}
} // namespace pointwave
