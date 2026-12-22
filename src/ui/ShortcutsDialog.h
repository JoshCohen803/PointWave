#pragma once

#include "app/KeymapImport.h"
#include "app/ShortcutCard.h"
#include "ui/PointWaveLookAndFeel.h"
#include "ui/Theme.h"

namespace pointwave
{
// Help > Keyboard Shortcuts: every action in a searchable list (like Reaper's Actions), with
// its keys. Add or remove keys, reset to the defaults, export a set to share with other PCs,
// or import one (PointWave, Reaper .ReaperKeyMap, ocenaudio .ocensetting).
class ShortcutsDialog final : public juce::Component,
                              private juce::ListBoxModel
{
public:
    struct Callbacks
    {
        std::function<void()> changed;                                       // save the keys
        std::function<juce::CommandID (const juce::String& presetName)> presetCommand;   // find or make a render preset
    };

    ShortcutsDialog (juce::ApplicationCommandManager& manager, Callbacks cb) : commands (manager), callbacks (std::move (cb))
    {
        search.setTextToShowWhenEmpty ("Search actions or keys (for example \"render\" or \"F3\")", theme::textDim);
        search.setFont (theme::uiFont (15.0f));
        search.setIndents (10, 0);
        search.onTextChange = [this] { rebuild(); };
        search.onReturnKey = [this] { list.grabKeyboardFocus(); };
        addAndMakeVisible (search);

        list.setModel (this);
        list.setRowHeight (40);
        list.setColour (juce::ListBox::backgroundColourId, theme::panelBg);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);

        add.onClick = [this] { startCapture(); };
        remove.onClick = [this] { removeKeys(); };
        reset.onClick = [this] { resetAll(); };
        import.onClick = [this] { chooseImport(); };
        exportButton.onClick = [this] { chooseExport(); };
        printCard.onClick = [this] { writeShortcutCard (commands, juce::JUCEApplication::getInstance()->getApplicationVersion()).startAsProcess(); };
        printCard.setTooltip ("Open a printable card of these shortcuts in your browser");
        import.setTooltip ("Read shortcuts from a PointWave .pwkeys file, a Reaper key map or an ocenaudio settings export");
        close.onClick = [this] { if (auto* dw = findParentComponentOfClass<juce::DialogWindow>()) dw->exitModalState (0); };
        add.getProperties().set ("primary", true);
        for (auto* b : { &add, &remove, &reset, &import, &exportButton, &printCard, &close })
            addAndMakeVisible (b);

        setWantsKeyboardFocus (true);
        rebuild();
        setSize (860, 640);
    }

    static void show (juce::ApplicationCommandManager& manager, Callbacks cb, juce::Component* parent)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new ShortcutsDialog (manager, std::move (cb)));
        options.dialogTitle = "Keyboard Shortcuts";
        options.dialogBackgroundColour = theme::windowBg;
        options.componentToCentreAround = parent;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.escapeKeyTriggersCloseButton = true;
        if (auto* window = options.launchAsync())
            window->setResizeLimits (640, 420, 1600, 1400);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.5f));
        const auto row = getRowCount() == 1 ? juce::String ("1 action") : juce::String (getRowCount()) + " actions";
        g.drawText (capturing ? "Press the new key for \"" + nameOf (capturing) + "\"  (Esc cancels)"
                              : row + ". Select one and click Add Shortcut, or double-click it.",
                    statusLine, juce::Justification::centredLeft, true);
        if (capturing)
        {
            g.setColour (theme::accent);
            g.drawRoundedRectangle (list.getBounds().toFloat().expanded (2.0f), theme::radius, 2.0f);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (16, 14);
        search.setBounds (r.removeFromTop (36));
        r.removeFromTop (8);
        statusLine = r.removeFromTop (22);
        r.removeFromTop (4);

        auto buttons = r.removeFromBottom (36);
        close.setBounds (buttons.removeFromRight (80));
        buttons.removeFromRight (8);
        exportButton.setBounds (buttons.removeFromRight (84));
        buttons.removeFromRight (8);
        printCard.setBounds (buttons.removeFromRight (100));
        buttons.removeFromRight (8);
        import.setBounds (buttons.removeFromRight (84));
        add.setBounds (buttons.removeFromLeft (130));
        buttons.removeFromLeft (8);
        remove.setBounds (buttons.removeFromLeft (140));
        buttons.removeFromLeft (8);
        reset.setBounds (buttons.removeFromLeft (160));
        r.removeFromBottom (10);
        list.setBounds (r);
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (capturing == 0)
        {
            if (key == juce::KeyPress::returnKey && selectedCommand() != 0)
            {
                startCapture();
                return true;
            }
            return false;
        }

        const auto target = capturing;
        capturing = 0;
        repaint();
        if (key == juce::KeyPress::escapeKey)
            return true;
        assign (target, key);
        return true;
    }

private:
    // ListBoxModel
    int getNumRows() override { return (int) rows.size(); }
    int getRowCount() const { return (int) rows.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, (int) rows.size()))
            return;
        const auto id = rows[(size_t) row];
        const auto* info = commands.getCommandForID (id);
        if (info == nullptr)
            return;

        if (selected)
        {
            g.setColour (theme::rowSelected);
            g.fillRect (0, 0, width, height);
        }
        g.setColour (theme::border.withAlpha (0.6f));
        g.fillRect (12, height - 1, width - 24, 1);

        auto r = juce::Rectangle<int> (0, 0, width, height).reduced (14, 0);
        // Keys on the right, as pills.
        auto keysText = keysOf (id);
        int x = r.getRight();
        g.setFont (theme::semiboldFont (13.5f));
        for (int i = keysText.size(); --i >= 0;)
        {
            const auto w = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), keysText[i]) + 18;
            auto pill = juce::Rectangle<int> (x - w, height / 2 - 12, w, 24);
            g.setColour (theme::controlBg);
            g.fillRoundedRectangle (pill.toFloat(), theme::radiusSmall);
            g.setColour (theme::border);
            g.drawRoundedRectangle (pill.toFloat().reduced (0.5f), theme::radiusSmall, 1.0f);
            g.setColour (theme::text);
            g.drawText (keysText[i], pill, juce::Justification::centred, false);
            x -= w + 6;
        }
        r.setRight (x - 10);

        g.setColour (theme::text);
        g.setFont (theme::uiFont (15.0f));
        const auto name = info->shortName.trimCharactersAtEnd (".");
        const auto nameWidth = juce::jmin (r.getWidth(), juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 4);
        g.drawText (name, r.removeFromLeft (nameWidth), juce::Justification::centredLeft, true);
        r.removeFromLeft (10);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        g.drawText (info->categoryName, r, juce::Justification::centredLeft, true);
    }

    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { startCapture(); }
    void returnKeyPressed (int) override { startCapture(); }
    void selectedRowsChanged (int) override { updateButtons(); }

    juce::String nameOf (juce::CommandID id) const
    {
        const auto* info = commands.getCommandForID (id);
        return info != nullptr ? info->shortName.trimCharactersAtEnd (".") : juce::String();
    }

    juce::StringArray keysOf (juce::CommandID id) const
    {
        juce::StringArray out;
        for (auto& k : commands.getKeyMappings()->getKeyPressesAssignedToCommand (id))
            out.add (PointWaveLookAndFeel::prettyShortcut (k.getTextDescription()));
        return out;
    }

    void rebuild()
    {
        const auto previous = selectedCommand();
        rows.clear();
        const auto filter = search.getText().trim().toLowerCase();
        for (auto& category : commands.getCommandCategories())
            for (auto id : commands.getCommandsInCategory (category))
            {
                const auto* info = commands.getCommandForID (id);
                if (info == nullptr || (info->flags & juce::ApplicationCommandInfo::hiddenFromKeyEditor) != 0)
                    continue;
                if (filter.isNotEmpty())
                {
                    const auto haystack = (info->shortName + " " + info->categoryName + " " + info->description + " "
                                           + keysOf (id).joinIntoString (" ")).toLowerCase();
                    bool all = true;
                    for (auto& word : juce::StringArray::fromTokens (filter, " ", ""))
                        all = all && haystack.contains (word);
                    if (! all)
                        continue;
                }
                rows.push_back (id);
            }
        list.updateContent();
        const auto it = std::find (rows.begin(), rows.end(), previous);
        if (it != rows.end())
            list.selectRow ((int) (it - rows.begin()));
        else if (! rows.empty() && filter.isNotEmpty())
            list.selectRow (0);
        list.repaint();
        updateButtons();
        repaint();
    }

    juce::CommandID selectedCommand() const
    {
        const auto row = list.getSelectedRow();
        return juce::isPositiveAndBelow (row, (int) rows.size()) ? rows[(size_t) row] : 0;
    }

    void updateButtons()
    {
        const auto id = selectedCommand();
        add.setEnabled (id != 0);
        remove.setEnabled (id != 0 && ! commands.getKeyMappings()->getKeyPressesAssignedToCommand (id).isEmpty());
    }

    void startCapture()
    {
        capturing = selectedCommand();
        if (capturing != 0)
            grabKeyboardFocus();
        repaint();
    }

    void assign (juce::CommandID target, const juce::KeyPress& key)
    {
        auto& keys = *commands.getKeyMappings();
        const auto owner = keys.findCommandForKeyPress (key);
        if (owner == target)
            return;
        if (owner != 0)
        {
            juce::Component::SafePointer<ShortcutsDialog> safe (this);
            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                              .withTitle ("Keyboard Shortcuts")
                                              .withMessage (PointWaveLookAndFeel::prettyShortcut (key.getTextDescription()) + " is used by \""
                                                            + nameOf (owner) + "\".\n\nUse it for \"" + nameOf (target) + "\" instead?")
                                              .withButton ("Use It", 1)
                                              .withButton ("Cancel", 0)
                                              .withAssociatedComponent (this),
                                          [safe, target, key] (int result)
            {
                if (auto* self = safe.getComponent(); self != nullptr && result == 1)
                {
                    self->commands.getKeyMappings()->removeKeyPress (key);
                    self->commands.getKeyMappings()->addKeyPress (target, key);
                    self->changed();
                }
            });
            return;
        }
        keys.addKeyPress (target, key);
        changed();
    }

    void removeKeys()
    {
        if (const auto id = selectedCommand(); id != 0)
        {
            commands.getKeyMappings()->clearAllKeyPresses (id);
            changed();
        }
    }

    void resetAll()
    {
        juce::Component::SafePointer<ShortcutsDialog> safe (this);
        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Keyboard Shortcuts")
                                          .withMessage ("Put every shortcut back to PointWave's defaults? Keys you added are removed.")
                                          .withButton ("Reset", 1)
                                          .withButton ("Cancel", 0)
                                          .withAssociatedComponent (this),
                                      [safe] (int result)
        {
            if (auto* self = safe.getComponent(); self != nullptr && result == 1)
            {
                self->commands.getKeyMappings()->resetToDefaultMappings();
                self->changed();
            }
        });
    }

    void changed()
    {
        if (callbacks.changed)
            callbacks.changed();
        rebuild();
    }

    void chooseExport()
    {
        chooser = std::make_unique<juce::FileChooser> ("Export shortcuts",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                                           .getChildFile ("PointWave shortcuts.pwkeys"), "*.pwkeys");
        juce::Component::SafePointer<ShortcutsDialog> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            auto* self = safe.getComponent();
            auto f = fc.getResult();
            if (self == nullptr || f == juce::File())
                return;
            if (! f.hasFileExtension ("pwkeys"))
                f = f.withFileExtension ("pwkeys");
            if (auto xml = self->commands.getKeyMappings()->createXml (false))
                xml->writeTo (f);
        });
    }

    void chooseImport()
    {
        chooser = std::make_unique<juce::FileChooser> ("Import shortcuts (PointWave, Reaper or ocenaudio)",
                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                       "*.pwkeys;*.ReaperKeyMap;*.ocensetting;*.xml;*.json;*.txt");
        juce::Component::SafePointer<ShortcutsDialog> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
        {
            if (auto* self = safe.getComponent(); self != nullptr && fc.getResult() != juce::File())
                self->importFile (fc.getResult());
        });
    }

    void importFile (const juce::File& file)
    {
        auto& keys = *commands.getKeyMappings();

        // A PointWave export: the whole set.
        if (auto xml = juce::XmlDocument::parse (file); xml != nullptr && xml->hasTagName ("KEYMAPPINGS"))
        {
            keys.restoreFromXml (*xml);
            changed();
            report ("Imported the shortcuts from " + file.getFileName() + ".");
            return;
        }

        const auto imported = keymapimport::fromFile (file);
        if (imported.error.isNotEmpty())
        {
            report (imported.error);
            return;
        }

        juce::StringArray done;
        for (auto k : imported.keys)
        {
            if (k.command == 0 && k.presetName.isNotEmpty() && callbacks.presetCommand)
                k.command = callbacks.presetCommand (k.presetName);
            if (k.command == 0)
                continue;
            keys.removeKeyPress (k.key);
            keys.addKeyPress (k.command, k.key);
            done.add (PointWaveLookAndFeel::prettyShortcut (k.key.getTextDescription()) + "  ->  " + nameOf (k.command));
        }
        changed();

        juce::String message;
        message << "Imported " << done.size() << " shortcut" << (done.size() == 1 ? "" : "s") << " from " << file.getFileName() << ":\n\n"
                << done.joinIntoString ("\n");
        if (! imported.skipped.isEmpty())
            message << "\n\nNot imported (PointWave has no matching action):\n" << imported.skipped.joinIntoString ("\n");
        if (std::any_of (imported.keys.begin(), imported.keys.end(), [] (const ImportedKey& k) { return k.presetName.isNotEmpty(); }))
            message << "\n\nRender presets were made for the Reaper render-preset keys, from your current render settings. "
                       "Open File > Render, pick each preset, set it up and click Save as Preset to update it.";
        report (message);
    }

    void report (const juce::String& message)
    {
        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::InfoIcon)
                                          .withTitle ("Import Shortcuts")
                                          .withMessage (message)
                                          .withButton ("OK", 0)
                                          .withAssociatedComponent (this),
                                      nullptr);
    }

    juce::ApplicationCommandManager& commands;
    Callbacks callbacks;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton add { "Add Shortcut..." }, remove { "Remove Shortcuts" }, reset { "Reset All to Defaults" },
                     import { "Import..." }, exportButton { "Export..." }, printCard { "Print Card..." }, close { "Close" };
    std::unique_ptr<juce::FileChooser> chooser;
    std::vector<juce::CommandID> rows;
    juce::CommandID capturing = 0;
    juce::Rectangle<int> statusLine;
};
} // namespace pointwave
