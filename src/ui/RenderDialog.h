#pragma once

#include "audio/Render.h"
#include "ui/Theme.h"

namespace pointwave
{
// File > Render: choose format, quality, sample rate and where to write; then onRender runs.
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
        RenderSettings settings;
    };

    RenderDialog (Request r, std::function<void (RenderSettings, juce::File)> onRenderChosen)
        : request (std::move (r)), onRender (std::move (onRenderChosen)), settings (request.settings)
    {
        for (auto* b : { &wav, &flac, &mp3 })
        {
            b->setRadioGroupId (7);
            b->setClickingTogglesState (true);
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        wav.setConnectedEdges (juce::Button::ConnectedOnRight);
        flac.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
        mp3.setConnectedEdges (juce::Button::ConnectedOnLeft);
        wav.onClick  = [this] { setFormat (RenderSettings::Format::wav); };
        flac.onClick = [this] { setFormat (RenderSettings::Format::flac); };
        mp3.onClick  = [this] { setFormat (RenderSettings::Format::mp3); };

        addAndMakeVisible (quality);
        quality.onChange = [this] { readQuality(); };
        addAndMakeVisible (rate);
        rate.onChange = [this]
        {
            const auto id = rate.getSelectedId();
            settings.sampleRate = id == 2 ? 44100.0 : id == 3 ? 48000.0 : 0.0;
            repaint();
        };

        name.setText (request.defaultName, false);
        name.setFont (theme::uiFont (15.0f));
        name.setJustification (juce::Justification::centredLeft);
        name.setIndents (10, 0);
        name.onReturnKey = [this] { render(); };
        addAndMakeVisible (name);

        browse.onClick = [this] { chooseFile(); };
        addAndMakeVisible (browse);

        cancel.onClick = [this] { close(); };
        renderButton.getProperties().set ("primary", true);
        renderButton.onClick = [this] { render(); };
        addAndMakeVisible (cancel);
        addAndMakeVisible (renderButton);

        (settings.format == RenderSettings::Format::mp3 ? mp3 : settings.format == RenderSettings::Format::flac ? flac : wav)
            .setToggleState (true, juce::dontSendNotification);
        setFormat (settings.format);

        rate.addItem ("Same as the source (" + khz (request.sourceRate) + ")", 1);
        rate.addItem ("44.1 kHz", 2);
        rate.addItem ("48 kHz", 3);
        rate.setSelectedId (settings.sampleRate == 44100.0 ? 2 : settings.sampleRate == 48000.0 ? 3 : 1, juce::dontSendNotification);

        setSize (560, 400);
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

        for (auto [area, text] : { std::pair { formatLabel, "Format" }, std::pair { qualityLabel, "Quality" },
                                   std::pair { rateLabel, "Sample rate" }, std::pair { nameLabel, "File name" } })
        {
            g.setColour (theme::textDim);
            g.setFont (theme::semiboldFont (13.0f));
            g.drawText (text, area, juce::Justification::centredLeft);
        }

        g.setColour (theme::textDim);
        g.setFont (theme::uiFont (13.0f));
        g.drawText ("Folder: " + request.folder.getFullPathName(), folderLine, juce::Justification::centredLeft, true);

        if (settings.format == RenderSettings::Format::mp3 && settings.sampleRate == 0.0 && request.sourceRate != 44100.0
            && request.sourceRate != 48000.0 && request.sourceRate != 32000.0)
        {
            g.setColour (theme::infoGlyph);
            g.drawText ("MP3 can't carry " + khz (request.sourceRate) + ": it will be converted to 44.1 kHz.",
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

        auto f = row (formatLabel).removeFromLeft (300);
        const int w = f.getWidth() / 3;
        wav.setBounds (f.removeFromLeft (w));
        flac.setBounds (f.removeFromLeft (w));
        mp3.setBounds (f);
        quality.setBounds (row (qualityLabel).removeFromLeft (300));
        rate.setBounds (row (rateLabel).removeFromLeft (300));
        auto n = row (nameLabel);
        browse.setBounds (n.removeFromRight (96));
        n.removeFromRight (8);
        name.setBounds (n);
        folderLine = r.removeFromTop (20).withTrimmedLeft (110);
        noteLine = r.removeFromTop (22).withTrimmedLeft (110);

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

    void setFormat (RenderSettings::Format f)
    {
        settings.format = f;
        quality.clear (juce::dontSendNotification);
        if (f == RenderSettings::Format::mp3)
        {
            for (int k : { 128, 160, 192, 256, 320 })
                quality.addItem (juce::String (k) + " kbps" + (k == 192 ? "  (good for radio)" : k == 320 ? "  (best)" : ""), k);
            quality.setSelectedId (settings.mp3Kbps, juce::dontSendNotification);
            if (quality.getSelectedId() == 0)
                quality.setSelectedId (192, juce::dontSendNotification);
        }
        else
        {
            quality.addItem ("16-bit", 16);
            quality.addItem ("24-bit", 24);
            if (f == RenderSettings::Format::wav)
                quality.addItem ("32-bit float", 32);
            quality.setSelectedId (juce::jmin (settings.bitsPerSample, f == RenderSettings::Format::wav ? 32 : 24), juce::dontSendNotification);
            if (quality.getSelectedId() == 0)
                quality.setSelectedId (24, juce::dontSendNotification);
        }
        readQuality();
    }

    void readQuality()
    {
        if (settings.format == RenderSettings::Format::mp3)
            settings.mp3Kbps = quality.getSelectedId();
        else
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

    void render()
    {
        const auto file = target();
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
        const auto chosen = settings;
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

    juce::TextButton wav { "WAV" }, flac { "FLAC" }, mp3 { "MP3" };
    juce::ComboBox quality, rate;
    juce::TextEditor name;
    juce::TextButton browse { "Browse..." }, cancel { "Cancel" }, renderButton { "Render" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> formatLabel, qualityLabel, rateLabel, nameLabel, folderLine, noteLine;
};
} // namespace pointwave
