#pragma once

#include "audio/Render.h"
#include "audio/RenderPresets.h"
#include "ui/Theme.h"

#include <tuple>

namespace pointwave
{
// File > Render: choose format, quality, sample rate and where to write; then onRender runs.
// The WO Automation format adds the tags WideOrbit reads (title, artist, dates it may play).
class RenderDialog final : public juce::Component
{
public:
    struct Request
    {
        juce::String sourceTitle;      // "Multitrack session: Promo" or the file name
        juce::String sourceDetail;     // length, rate
        double sourceRate = 44100.0;
        juce::String defaultName;      // without extension
        juce::File folder;
        RenderSettings settings;       // settings.scot: the tags to start from
        std::vector<RenderPreset> presets;
        int presetIndex = -1;          // start from this preset (File > Render Preset: ...)
        std::function<void (const std::vector<RenderPreset>&)> onPresetsChanged;
        MarkerList markers;            // the source's markers (for Split at markers)
        juce::int64 sourceLength = 0;  // in samples at sourceRate
    };

    RenderDialog (Request r, std::function<void (RenderSettings, juce::File)> onRenderChosen)
        : request (std::move (r)), onRender (std::move (onRenderChosen)), settings (request.settings)
    {
        for (auto* b : { &wav, &flac, &mp3, &wo })
        {
            b->setRadioGroupId (7);
            b->setClickingTogglesState (true);
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        wav.setConnectedEdges (juce::Button::ConnectedOnRight);
        flac.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        mp3.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        wo.setConnectedEdges (juce::Button::ConnectedOnLeft);
        wo.setTooltip ("WAV with the tags WideOrbit reads on import (same as Audition's \"WO Automation for Radio\")");
        wav.onClick  = [this] { setFormat (RenderSettings::Format::wav); };
        flac.onClick = [this] { setFormat (RenderSettings::Format::flac); };
        mp3.onClick  = [this] { setFormat (RenderSettings::Format::mp3); };
        wo.onClick   = [this] { setFormat (RenderSettings::Format::woAutomation); };

        addAndMakeVisible (quality);
        quality.onChange = [this] { readQuality(); };
        addAndMakeVisible (rate);
        rate.onChange = [this]
        {
            if (settings.format == RenderSettings::Format::woAutomation)
                return;
            const auto id = rate.getSelectedId();
            settings.sampleRate = id == 2 ? 44100.0 : id == 3 ? 48000.0 : 0.0;
            repaint();
        };

        setupEditor (name, request.defaultName);
        setupEditor (title, settings.scot.title.isNotEmpty() ? settings.scot.title : request.defaultName);
        title.setInputRestrictions (ScotInfo::maxTitle);
        setupEditor (artist, settings.scot.artist);
        artist.setInputRestrictions (ScotInfo::maxArtist);
        setupEditor (startDate, (settings.scot.start.isValid() ? settings.scot.start : ScotDate::today()).toString());
        setupEditor (endDate, settings.scot.end.toString());
        endDate.setTextToShowWhenEmpty ("Never", theme::textDim);
        startDate.setTooltip ("First day it may play (MM/DD/YYYY)");
        endDate.setTooltip ("Last day it may play (MM/DD/YYYY). Leave blank to run with no end date.");

        static constexpr float levels[] = { 0.0f, -16.0f, -14.0f, -23.0f, -24.0f };
        loudness.addItem ("Leave the level as it is", 1);
        loudness.addItem ("-16 LUFS  (radio, podcasts)", 2);
        loudness.addItem ("-14 LUFS  (streaming)", 3);
        loudness.addItem ("-23 LUFS  (EBU R128)", 4);
        loudness.addItem ("-24 LUFS  (ATSC A/85)", 5);
        loudness.onChange = [this] { settings.loudness = levels[juce::jmax (0, loudness.getSelectedItemIndex())]; };
        addAndMakeVisible (loudness);
        loudness.setTooltip ("Normalise the render to this loudness, with true peaks kept under -1 dBTP");

        preset.onChange = [this] { if (preset.getSelectedId() > 1) applyPreset (preset.getSelectedId() - 2); };
        addAndMakeVisible (preset);
        savePreset.onClick = [this] { askPresetName(); };
        savePreset.setTooltip ("Save these settings and the folder as a preset; each preset can go on a key (Help > Keyboard Shortcuts)");
        addAndMakeVisible (savePreset);
        deletePreset.onClick = [this] { removePreset(); };
        deletePreset.setTooltip ("Delete the chosen preset");
        addAndMakeVisible (deletePreset);
        refreshPresets();

        split.setButtonText ("One file per part, split at the " + juce::String (request.markers.size()) + (request.markers.size() == 1 ? " marker" : " markers"));
        split.setToggleState (settings.splitAtMarkers && hasMarkers(), juce::dontSendNotification);
        split.onClick = [this] { settings.splitAtMarkers = split.getToggleState(); repaint(); };
        split.setTooltip ("Files are named <name> 01, <name> 02 - <marker name>... Each part gets the loudness on its own.");
        addChildComponent (split);
        split.setVisible (hasMarkers());

        browse.onClick = [this] { chooseFile(); };
        addAndMakeVisible (browse);

        cancel.onClick = [this] { close(); };
        renderButton.getProperties().set ("primary", true);
        renderButton.onClick = [this] { render(); };
        addAndMakeVisible (cancel);
        addAndMakeVisible (renderButton);

        (settings.format == RenderSettings::Format::mp3 ? mp3 : settings.format == RenderSettings::Format::flac ? flac
         : settings.format == RenderSettings::Format::woAutomation ? wo : wav)
            .setToggleState (true, juce::dontSendNotification);
        setFormat (settings.format);
        showLoudness();
        if (juce::isPositiveAndBelow (request.presetIndex, (int) request.presets.size()))
        {
            preset.setSelectedId (request.presetIndex + 2, juce::dontSendNotification);
            applyPreset (request.presetIndex);
        }
    }

    static void show (Request request, juce::Component* parent, std::function<void (RenderSettings, juce::File)> onRender)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new RenderDialog (std::move (request), std::move (onRender)));
        options.dialogTitle = "Render";
        options.dialogBackgroundColour = theme::windowBg;
        options.componentToCentreAround = parent;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.escapeKeyTriggersCloseButton = true;
        options.launchAsync();
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::windowBg);
        auto r = getLocalBounds().reduced (24, 20);

        g.setColour (theme::text);
        g.setFont (theme::semiboldFont (18.0f));
        g.drawText (request.sourceTitle, r.removeFromTop (26), juce::Justification::centredLeft, true);
        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.5f));
        g.drawText (request.sourceDetail, r.removeFromTop (20), juce::Justification::centredLeft, true);

        std::vector<std::pair<juce::Rectangle<int>, const char*>> labels { { presetLabel, "Preset" }, { loudnessLabel, "Loudness" }, { formatLabel, "Format" }, { qualityLabel, "Quality" },
                                                                           { rateLabel, "Sample rate" }, { nameLabel, "File name" } };
        if (hasMarkers())
            labels.push_back ({ splitLabel, "Markers" });
        if (isWo())
            labels.insert (labels.end(), { { titleLabel, "Title" }, { artistLabel, "Artist" }, { datesLabel, "Plays from" } });
        for (auto [area, text] : labels)
        {
            g.setColour (theme::textDim);
            g.setFont (theme::semiboldFont (13.0f));
            g.drawText (text, area, juce::Justification::centredLeft);
        }

        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        g.drawText ("Folder: " + request.folder.getFullPathName(), folderLine, juce::Justification::centredLeft, true);

        if (isWo())
        {
            g.setColour (theme::text);
            g.setFont (theme::semiboldFont (14.0f));
            g.drawText ("WideOrbit tags", woHeading, juce::Justification::centredLeft);
            g.setColour (theme::border);
            g.fillRect (woHeading.withTrimmedLeft (120).withSizeKeepingCentre (woHeading.getWidth() - 120, 1));
            g.setColour (theme::textDim);
            g.setFont (theme::uiFont (13.0f));
            g.drawText ("to", datesTo, juce::Justification::centred);
            g.drawText ("Blank end date = no end date", datesNote, juce::Justification::centredLeft, true);
        }

        if (settings.format == RenderSettings::Format::mp3 && settings.sampleRate == 0.0 && request.sourceRate != 44100.0
            && request.sourceRate != 48000.0 && request.sourceRate != 32000.0)
        {
            g.setColour (theme::infoGlyph);
            g.drawText ("MP3 can't carry " + khz (request.sourceRate) + ": it will be converted to 44.1 kHz.",
                        noteLine, juce::Justification::centredLeft, true);
        }
        else if (isWo())
        {
            g.setColour (theme::textDim);
            g.drawText ("16-bit, 44.1 kHz stereo WAV with Scott/WideOrbit tags, like Audition's \"WO Automation for Radio\".",
                        noteLine, juce::Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (24, 20);
        r.removeFromTop (58);

        auto row = [&r] (juce::Rectangle<int>& label)
        {
            auto line = r.removeFromTop (34);
            r.removeFromTop (10);
            label = line.removeFromLeft (110);
            return line;
        };

        auto p = row (presetLabel);
        deletePreset.setBounds (p.removeFromRight (80));
        p.removeFromRight (8);
        savePreset.setBounds (p.removeFromRight (130));
        p.removeFromRight (8);
        preset.setBounds (p);

        auto f = row (formatLabel).removeFromLeft (420);
        const int w = f.getWidth() / 4;
        wav.setBounds (f.removeFromLeft (w - 10));
        flac.setBounds (f.removeFromLeft (w - 10));
        mp3.setBounds (f.removeFromLeft (w - 10));
        wo.setBounds (f);
        quality.setBounds (row (qualityLabel).removeFromLeft (300));
        rate.setBounds (row (rateLabel).removeFromLeft (300));
        loudness.setBounds (row (loudnessLabel).removeFromLeft (300));
        if (hasMarkers())
            split.setBounds (row (splitLabel));
        auto n = row (nameLabel);
        browse.setBounds (n.removeFromRight (96));
        n.removeFromRight (8);
        name.setBounds (n);
        folderLine = r.removeFromTop (20).withTrimmedLeft (110);
        noteLine = r.removeFromTop (22).withTrimmedLeft (110);

        if (isWo())
        {
            r.removeFromTop (8);
            woHeading = r.removeFromTop (24);
            r.removeFromTop (8);
            title.setBounds (row (titleLabel));
            artist.setBounds (row (artistLabel));
            auto d = row (datesLabel);
            startDate.setBounds (d.removeFromLeft (130));
            datesTo = d.removeFromLeft (36);
            endDate.setBounds (d.removeFromLeft (130));
            datesNote = d.withTrimmedLeft (12);
        }

        auto buttons = getLocalBounds().reduced (24, 20).removeFromBottom (38);
        renderButton.setBounds (buttons.removeFromRight (130));
        buttons.removeFromRight (10);
        cancel.setBounds (buttons.removeFromRight (110));
    }

private:
    static juce::String khz (double rate)
    {
        return juce::String (rate / 1000.0, std::fmod (rate, 1000.0) == 0.0 ? 0 : 1) + " kHz";
    }

    bool isWo() const { return settings.format == RenderSettings::Format::woAutomation; }
    bool hasMarkers() const { return ! request.markers.isEmpty(); }
    int extraHeight() const { return hasMarkers() ? 44 : 0; }

    void showLoudness()
    {
        const auto l = settings.loudness;
        loudness.setSelectedId (l == -16.0f ? 2 : l == -14.0f ? 3 : l == -23.0f ? 4 : l == -24.0f ? 5 : 1, juce::dontSendNotification);
        if (l < 0.0f && loudness.getSelectedId() == 1)
        {
            loudness.addItem (juce::String (l, 1) + " LUFS", 6);
            loudness.setSelectedId (6, juce::dontSendNotification);
        }
    }

    void refreshPresets (int select = 1)
    {
        preset.clear (juce::dontSendNotification);
        preset.addItem ("No preset", 1);
        for (int i = 0; i < (int) request.presets.size(); ++i)
            preset.addItem (request.presets[(size_t) i].name, i + 2);
        preset.setSelectedId (select, juce::dontSendNotification);
        deletePreset.setEnabled (select > 1);
    }

    void applyPreset (int index)
    {
        if (! juce::isPositiveAndBelow (index, (int) request.presets.size()))
            return;
        const auto& p = request.presets[(size_t) index];
        const auto tags = settings.scot;
        settings = p.settings;
        settings.scot = tags;
        for (auto [button, f] : { std::pair { &wav, RenderSettings::Format::wav }, std::pair { &flac, RenderSettings::Format::flac },
                                  std::pair { &mp3, RenderSettings::Format::mp3 }, std::pair { &wo, RenderSettings::Format::woAutomation } })
            button->setToggleState (settings.format == f, juce::dontSendNotification);
        setFormat (settings.format);
        showLoudness();
        split.setToggleState (settings.splitAtMarkers && hasMarkers(), juce::dontSendNotification);
        if (p.folder.isDirectory())
            request.folder = p.folder;
        deletePreset.setEnabled (true);
        repaint();
    }

    void askPresetName()
    {
        auto* window = new juce::AlertWindow ("Save Render Preset", "Name this preset (for example \"Spot :30\" or \"FullShow\"). "
                                              "It keeps the format, quality, loudness and folder.", juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("name", preset.getSelectedId() > 1 ? preset.getText() : juce::String());
        window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<RenderDialog> safe (this);
        window->enterModalState (true, juce::ModalCallbackFunction::create ([safe, window] (int result)
        {
            auto* self = safe.getComponent();
            const auto name = window->getTextEditorContents ("name").trim();
            if (self == nullptr || result != 1 || name.isEmpty())
                return;
            auto settingsToSave = self->settings;
            settingsToSave.scot = {};
            RenderPreset p { name, settingsToSave, self->request.folder };
            auto& list = self->request.presets;
            auto existing = std::find_if (list.begin(), list.end(), [&] (const RenderPreset& q) { return q.name.equalsIgnoreCase (name); });
            int index = (int) (existing - list.begin());
            if (existing != list.end())
                *existing = p;
            else
                list.push_back (p);
            if (self->request.onPresetsChanged)
                self->request.onPresetsChanged (list);
            self->refreshPresets (index + 2);
        }), true);
        if (auto* editor = window->getTextEditor ("name"))
        {
            editor->grabKeyboardFocus();
            editor->selectAll();
        }
    }

    void removePreset()
    {
        const int index = preset.getSelectedId() - 2;
        if (! juce::isPositiveAndBelow (index, (int) request.presets.size()))
            return;
        request.presets.erase (request.presets.begin() + index);
        if (request.onPresetsChanged)
            request.onPresetsChanged (request.presets);
        refreshPresets();
    }

    void setupEditor (juce::TextEditor& e, const juce::String& text)
    {
        e.setText (text, false);
        e.setFont (theme::uiFont (15.0f));
        e.setJustification (juce::Justification::centredLeft);
        e.setIndents (10, 0);
        e.onReturnKey = [this] { render(); };
        addAndMakeVisible (e);
    }

    void setFormat (RenderSettings::Format f)
    {
        settings.format = f;
        quality.clear (juce::dontSendNotification);
        rate.clear (juce::dontSendNotification);
        const bool woFormat = f == RenderSettings::Format::woAutomation;
        quality.setEnabled (! woFormat);
        rate.setEnabled (! woFormat);

        if (woFormat)
        {
            quality.addItem ("16-bit", 16);
            quality.setSelectedId (16, juce::dontSendNotification);
            rate.addItem ("44.1 kHz", 2);
            rate.setSelectedId (2, juce::dontSendNotification);
        }
        else
        {
            rate.addItem ("Same as the source (" + khz (request.sourceRate) + ")", 1);
            rate.addItem ("44.1 kHz", 2);
            rate.addItem ("48 kHz", 3);
            rate.setSelectedId (settings.sampleRate == 44100.0 ? 2 : settings.sampleRate == 48000.0 ? 3 : 1, juce::dontSendNotification);
        }

        if (f == RenderSettings::Format::mp3)
        {
            for (int k : { 128, 160, 192, 256, 320 })
                quality.addItem (juce::String (k) + " kbps" + (k == 192 ? "  (good for radio)" : k == 320 ? "  (best)" : ""), k);
            quality.setSelectedId (settings.mp3Kbps, juce::dontSendNotification);
            if (quality.getSelectedId() == 0)
                quality.setSelectedId (192, juce::dontSendNotification);
        }
        else if (! woFormat)
        {
            quality.addItem ("16-bit", 16);
            quality.addItem ("24-bit", 24);
            if (f == RenderSettings::Format::wav)
                quality.addItem ("32-bit float", 32);
            quality.setSelectedId (juce::jmin (settings.bitsPerSample, f == RenderSettings::Format::wav ? 32 : 24), juce::dontSendNotification);
            if (quality.getSelectedId() == 0)
                quality.setSelectedId (24, juce::dontSendNotification);
        }

        for (auto* e : { &title, &artist, &startDate, &endDate })
            e->setVisible (woFormat);
        setSize (620, (woFormat ? 658 : 488) + extraHeight());
        readQuality();
        resized();
        repaint();
    }

    void readQuality()
    {
        if (settings.format == RenderSettings::Format::mp3)
            settings.mp3Kbps = quality.getSelectedId();
        else if (! isWo())
            settings.bitsPerSample = quality.getSelectedId();
        repaint();
    }

    juce::File target() const
    {
        auto fileName = juce::File::createLegalFileName (name.getText().trim());
        if (fileName.isEmpty())
            fileName = request.defaultName;
        // Replace any audio extension typed with the chosen format's.
        for (auto ext : { ".wav", ".flac", ".mp3" })
            if (fileName.endsWithIgnoreCase (ext))
                fileName = fileName.dropLastCharacters ((int) std::strlen (ext));
        return request.folder.getChildFile (fileName + settings.extension());
    }

    void chooseFile()
    {
        chooser = std::make_unique<juce::FileChooser> ("Render to", target(), "*" + settings.extension());
        juce::Component::SafePointer<RenderDialog> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [safe] (const juce::FileChooser& fc)
        {
            auto* self = safe.getComponent();
            const auto f = fc.getResult();
            if (self == nullptr || f == juce::File())
                return;
            self->request.folder = f.getParentDirectory();
            self->name.setText (f.getFileNameWithoutExtension(), false);
            self->repaint();
        });
    }

    void showProblem (const juce::String& message, juce::Component& field)
    {
        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::WarningIcon)
                                          .withTitle ("Render")
                                          .withMessage (message)
                                          .withButton ("OK", 0)
                                          .withAssociatedComponent (this),
                                      nullptr);
        field.grabKeyboardFocus();
    }

    // Reads the WideOrbit tags into settings.scot; false (after saying why) if a date is wrong.
    bool readTags()
    {
        auto& tags = settings.scot;
        tags.title = title.getText().trim();
        if (tags.title.isEmpty())
            tags.title = target().getFileNameWithoutExtension().substring (0, ScotInfo::maxTitle);
        tags.artist = artist.getText().trim();

        tags.start = ScotDate::parse (startDate.getText());
        if (startDate.getText().trim().isEmpty())
            tags.start = ScotDate::today();
        else if (! tags.start.isValid())
        {
            showProblem ("The start date should look like 12/21/2026.", startDate);
            return false;
        }

        tags.end = ScotDate::parse (endDate.getText());
        if (endDate.getText().trim().isNotEmpty() && ! tags.end.isValid())
        {
            showProblem ("The end date should look like 12/31/2026, or be left blank for no end date.", endDate);
            return false;
        }
        if (tags.end.isValid()
            && std::tuple (tags.end.year, tags.end.month, tags.end.day) < std::tuple (tags.start.year, tags.start.month, tags.start.day))
        {
            showProblem ("The end date is before the start date.", endDate);
            return false;
        }
        return true;
    }

    void render()
    {
        if (isWo() && ! readTags())
            return;

        const auto file = target();
        if (settings.splitAtMarkers && hasMarkers())
        {
            const auto parts = splitRender (request.markers, request.sourceLength, file);
            const auto existing = std::count_if (parts.begin(), parts.end(), [] (const RenderPart& p) { return p.file.exists(); });
            if (existing == 0)
            {
                finish (file);
                return;
            }
            juce::Component::SafePointer<RenderDialog> safe (this);
            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                              .withTitle ("Render")
                                              .withMessage (juce::String ((int) existing) + " of the " + juce::String ((int) parts.size())
                                                            + " files already exist (" + parts.front().file.getFileName() + "...). Replace them?")
                                              .withButton ("Replace", 1)
                                              .withButton ("Cancel", 0)
                                              .withAssociatedComponent (this),
                                          [safe, file] (int result)
            {
                if (auto* self = safe.getComponent(); self != nullptr && result == 1)
                    self->finish (file);
            });
            return;
        }
        if (! file.exists())
        {
            finish (file);
            return;
        }

        juce::Component::SafePointer<RenderDialog> safe (this);
        juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Render")
                                          .withMessage (file.getFileName() + " already exists. Replace it?")
                                          .withButton ("Replace", 1)
                                          .withButton ("Cancel", 0)
                                          .withAssociatedComponent (this),
                                      [safe, file] (int result)
        {
            if (auto* self = safe.getComponent(); self != nullptr && result == 1)
                self->finish (file);
        });
    }

    void finish (const juce::File& file)
    {
        auto callback = onRender;
        auto chosen = settings;
        chosen.splitAtMarkers = settings.splitAtMarkers && hasMarkers();
        close();
        if (callback)
            callback (chosen, file);
    }

    void close()
    {
        if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
            dw->exitModalState (0);
    }

    Request request;
    std::function<void (RenderSettings, juce::File)> onRender;
    RenderSettings settings;

    juce::TextButton wav { "WAV" }, flac { "FLAC" }, mp3 { "MP3" }, wo { "WO Automation" };
    juce::ComboBox quality, rate, loudness, preset;
    juce::TextButton savePreset { "Save as Preset..." }, deletePreset { "Delete" };
    juce::TextEditor name, title, artist, startDate, endDate;
    juce::TextButton browse { "Browse..." }, cancel { "Cancel" }, renderButton { "Render" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> presetLabel, loudnessLabel, formatLabel, qualityLabel, rateLabel, nameLabel, folderLine, noteLine,
                         woHeading, titleLabel, artistLabel, datesLabel, datesTo, datesNote, splitLabel;
    juce::ToggleButton split;
};
} // namespace pointwave
