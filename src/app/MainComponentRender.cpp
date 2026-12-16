// MainComponent: File > Render. Writes the multitrack mix exactly as it plays (mute, solo,
// volume, pan), or the current file with its volume envelope, to WAV, FLAC or MP3.

#include "app/MainComponent.h"
#include "ui/RenderDialog.h"
#include "util/TimeFormat.h"

namespace pointwave
{
void MainComponent::showRenderDialog()
{
    if (rendering)
        return;

    RenderDialog::Request request;
    auto* settings = appProperties.getUserSettings();
    request.settings = RenderSettings::fromString (settings->getValue ("renderSettings", RenderSettings().toString()));

    juce::File defaultFolder;
    if (multitrack)
    {
        if (! session.hasClips())
            return;
        const auto name = sessionFile != juce::File() ? sessionFile.getFileNameWithoutExtension() : juce::String ("Mix");
        request.sourceTitle = "Multitrack session: " + name;
        request.sourceDetail = formatTimeShort (session.lengthSeconds(), 1) + "  \xc2\xb7  " + juce::String ((int) session.tracks.size())
                             + " tracks, rendered exactly as you hear it (mute, solo, volume, pan)";
        request.sourceDetail = juce::String::fromUTF8 (request.sourceDetail.toRawUTF8());
        request.sourceRate = session.sampleRate;
        request.defaultName = name;
        defaultFolder = sessionFile.getParentDirectory();
    }
    else
    {
        auto* doc = activeDoc();
        if (doc == nullptr || ! doc->isReady())
            return;
        request.sourceTitle = doc->file.getFileName();
        request.sourceDetail = juce::String::fromUTF8 ((formatTimeShort (doc->data->getLengthSeconds(), 1) + "  \xc2\xb7  "
                               + juce::String (doc->getSampleRate() / 1000.0, 1) + " kHz"
                               + (doc->envelope.isEmpty() ? "" : "  \xc2\xb7  with its volume envelope")).toRawUTF8());
        request.sourceRate = doc->getSampleRate();
        request.defaultName = doc->file.getFileNameWithoutExtension();
        defaultFolder = doc->untitled ? juce::File() : doc->file.getParentDirectory();
    }

    const juce::File lastFolder (settings->getValue ("renderFolder"));
    request.folder = lastFolder.isDirectory() ? lastFolder
                   : defaultFolder.isDirectory() ? defaultFolder
                   : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    RenderDialog::show (request, this, [safeThis] (RenderSettings chosen, juce::File target)
    {
        if (auto* self = safeThis.getComponent())
        {
            auto* props = self->appProperties.getUserSettings();
            props->setValue ("renderSettings", chosen.toString());
            props->setValue ("renderFolder", target.getParentDirectory().getFullPathName());
            self->startRender (chosen, target);
        }
    });
}

void MainComponent::startRender (RenderSettings settings, juce::File target)
{
    std::shared_ptr<const MixSnapshot> mix;
    std::shared_ptr<const AudioData> data;
    std::shared_ptr<const Envelope> envelope;

    if (multitrack)
        mix = makeMixSnapshot (session);
    else if (auto* doc = activeDoc(); doc != nullptr && doc->isReady())
    {
        data = doc->data;
        envelope = envelopeOf (doc);
    }
    if (mix == nullptr && data == nullptr)
        return;

    rendering = true;
    renderProgress = 0.0f;
    renderName = target.getFileName();
    commands.commandStatusChanged();

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* cancelFlag = &shuttingDown;
    auto* progress = &renderProgress;

    loader.addJob ([safeThis, mix, data, envelope, settings, target, cancelFlag, progress]
    {
        auto cancelled = [cancelFlag] { return cancelFlag->load(); };
        juce::String error;
        try
        {
            std::shared_ptr<const AudioData> audio = data;
            if (mix != nullptr)
                audio = renderSnapshot (*mix, *progress, cancelled);
            else if (envelope != nullptr)
                audio = applyEnvelope (*data, *envelope);

            if (audio == nullptr)
                error = "Cancelled";
            else
                error = renderToFile (*audio, settings, target, *progress, cancelled);
        }
        catch (const std::bad_alloc&)
        {
            error = "There isn't enough memory to render this.";
        }

        if (cancelFlag->load())
            return;

        juce::MessageManager::callAsync ([safeThis, error, target, settings]
        {
            auto* self = safeThis.getComponent();
            if (self == nullptr)
                return;

            self->rendering = false;
            self->commands.commandStatusChanged();
            self->updateStatus();

            if (error.isNotEmpty())
            {
                self->showEditError ("Couldn't render " + target.getFileName() + ".\n\n" + error);
                return;
            }

            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::InfoIcon)
                                              .withTitle ("Render")
                                              .withMessage ("Rendered " + target.getFileName() + "\n" + settings.describe()
                                                            + "\n\n" + target.getParentDirectory().getFullPathName())
                                              .withButton ("OK", 0)
                                              .withButton ("Show in Folder", 1)
                                              .withAssociatedComponent (self),
                                          [target] (int result)
            {
                if (result == 1)
                    target.revealToUser();
            });
        });
    });
}
} // namespace pointwave
