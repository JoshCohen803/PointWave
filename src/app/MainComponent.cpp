#include "app/MainComponent.h"
#include "app/CommandIDs.h"

namespace pointwave
{
namespace
{
// A greyed-out menu entry for a feature that hasn't been built yet.
void addPlaceholder (juce::PopupMenu& menu, const juce::String& text, const juce::String& shortcut = {})
{
    juce::PopupMenu::Item item (text);
    item.isEnabled = false;
    item.shortcutKeyDescription = shortcut;
    menu.addItem (std::move (item));
}
} // namespace

MainComponent::MainComponent (juce::ApplicationCommandManager& commandManager)
    : commands (commandManager)
{
    setApplicationCommandManagerToWatch (&commands);
    setSize (1280, 800);
}

MainComponent::~MainComponent()
{
    setApplicationCommandManagerToWatch (nullptr);
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xfff0f0f0));

    auto area = getLocalBounds().reduced (8);
    g.setColour (juce::Colour (0xff0e5a5f));
    g.fillRect (area);

    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.setFont (juce::FontOptions (15.0f));
    g.drawText ("PointWave " + juce::String (POINTWAVE_VERSION), area, juce::Justification::centred);
}

// --- Menu bar ------------------------------------------------------------------

juce::StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "View", "Controls", "Effects", "Generate", "Analyze", "Help" };
}

juce::PopupMenu MainComponent::getMenuForIndex (int menuIndex, const juce::String&)
{
    juce::PopupMenu menu;

    switch (menuIndex)
    {
        case 0: // File
            menu.addCommandItem (&commands, CommandIDs::fileOpen);
            addPlaceholder (menu, "Close");
            menu.addSeparator();
            menu.addCommandItem (&commands, juce::StandardApplicationCommandIDs::quit);
            break;

        case 1: // Edit
            addPlaceholder (menu, "Undo");
            addPlaceholder (menu, "Redo");
            menu.addSeparator();
            addPlaceholder (menu, "Cut", "Ctrl+X");
            addPlaceholder (menu, "Copy", "Ctrl+C");
            addPlaceholder (menu, "Paste", "Ctrl+V");
            addPlaceholder (menu, "Delete", "Del");
            menu.addSeparator();
            addPlaceholder (menu, "Select All", "Ctrl+A");
            break;

        case 2: // View
            addPlaceholder (menu, "Zoom In");
            addPlaceholder (menu, "Zoom Out");
            addPlaceholder (menu, "Zoom to Fit");
            menu.addSeparator();
            addPlaceholder (menu, "Spectrogram");
            addPlaceholder (menu, "Dark Theme");
            break;

        case 3: // Controls
            addPlaceholder (menu, "Play / Stop", "Space");
            addPlaceholder (menu, "Rewind");
            addPlaceholder (menu, "Fast Forward");
            addPlaceholder (menu, "Loop Selection");
            break;

        case 4: addPlaceholder (menu, "(Effects arrive in v3)"); break;
        case 5: addPlaceholder (menu, "(Generators arrive in a later version)"); break;
        case 6: addPlaceholder (menu, "(Analysis tools arrive in a later version)"); break;

        case 7: // Help
            menu.addCommandItem (&commands, CommandIDs::helpAbout);
            break;

        default: break;
    }

    return menu;
}

// --- Commands --------------------------------------------------------------------

juce::ApplicationCommandTarget* MainComponent::getNextCommandTarget()
{
    return juce::JUCEApplication::getInstance();
}

void MainComponent::getAllCommands (juce::Array<juce::CommandID>& c)
{
    c.addArray ({ CommandIDs::fileOpen, CommandIDs::helpAbout });
}

void MainComponent::getCommandInfo (juce::CommandID id, juce::ApplicationCommandInfo& info)
{
    switch (id)
    {
        case CommandIDs::fileOpen:
            info.setInfo ("Open...", "Open an audio file", "File", 0);
            info.addDefaultKeypress ('o', juce::ModifierKeys::commandModifier);
            info.setActive (false); // File loading arrives in step 2.
            break;

        case CommandIDs::helpAbout:
            info.setInfo ("About PointWave", "Show version information", "Help", 0);
            break;

        default: break;
    }
}

bool MainComponent::perform (const InvocationInfo& invocation)
{
    switch (invocation.commandID)
    {
        case CommandIDs::helpAbout: showAbout(); return true;
        default: return false;
    }
}

void MainComponent::showAbout()
{
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                           .withIconType (juce::MessageBoxIconType::InfoIcon)
                                           .withTitle ("About PointWave")
                                           .withMessage ("PointWave " + juce::String (POINTWAVE_VERSION)
                                                         + "\nAudio editor for radio production.")
                                           .withButton ("OK", 1),
                                       nullptr);
}
} // namespace pointwave
