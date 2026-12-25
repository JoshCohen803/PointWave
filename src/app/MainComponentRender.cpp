// MainComponent: File > Render. Writes the multitrack mix exactly as it plays (mute, solo,
// volume, pan), or the current file with its volume envelope, to WAV, FLAC, MP3 or a WO Automation WAV (with WideOrbit tags).

#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "edit/EditOps.h"
#include "ui/RenderDialog.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
// What was last rendered from each project or file (file name and WideOrbit tags), so the
// next render of the same thing starts from it. Kept in the settings, newest last.
constexpr int maxRememberedRenders = 100;

std::unique_ptr<juce::XmlElement> rememberedRender (juce::PropertiesFile& props, const juce::String& key)
{
    if (auto xml = props.getXmlValue ("renderMemory"))
        for (auto* e : xml->getChildIterator())
            if (e->getStringAttribute ("key") == key)
                return std::make_unique<juce::XmlElement> (*e);
    return nullptr;
}

void rememberRender (juce::PropertiesFile& props, const juce::String& key, const juce::File& target, const ScotInfo& tags)
{
    auto xml = props.getXmlValue ("renderMemory");
    if (xml == nullptr)
        xml = std::make_unique<juce::XmlElement> ("RenderMemory");

    for (auto* e = xml->getFirstChildElement(); e != nullptr;)
    {
        auto* next = e->getNextElement();
        if (e->getStringAttribute ("key") == key)
            xml->removeChildElement (e, true);
        e = next;
    }
    while (xml->getNumChildElements() >= maxRememberedRenders)
        xml->removeChildElement (xml->getFirstChildElement(), true);

    auto* e = xml->createNewChildElement ("Render");
    e->setAttribute ("key", key);
    e->setAttribute ("name", target.getFileNameWithoutExtension());
    e->setAttribute ("title", tags.title);
    e->setAttribute ("artist", tags.artist);
    e->setAttribute ("start", tags.start.toString());
    e->setAttribute ("end", tags.end.toString());
    props.setValue ("renderMemory", xml.get());
}
} // namespace

void MainComponent::showRenderDialog (int presetIndex)
{
    if (rendering)
        return;

    RenderDialog::Request request;
    auto* settings = appProperties.getUserSettings();
    request.settings = RenderSettings::fromString (settings->getValue ("renderSettings", RenderSettings().toString()));
    request.presets = loadRenderPresets (*settings);
    request.presetIndex = presetIndex;
    {
        juce::Component::SafePointer<MainComponent> safe (this);
        request.onPresetsChanged = [safe] (const std::vector<RenderPreset>& presets)
        {
            if (auto* self = safe.getComponent())
                self->renderPresetsChanged (presets);
        };
    }

    juce::File defaultFolder;
    juce::String renderKey;
    if (multitrack)
    {
        if (! session.hasClips())
            return;
        const auto name = sessionFile != juce::File() ? sessionFile.getFileNameWithoutExtension() : juce::String ("Mix");
        request.sourceTitle = "Multitrack session: " + name;
        request.sourceDetail = formatTimeShort (session.lengthSeconds(), 1) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  ")) + juce::String ((int) session.tracks.size())
                             + " tracks, rendered exactly as you hear it (mute, solo, volume, pan)";
        request.sourceDetail = juce::String::fromUTF8 (request.sourceDetail.toRawUTF8());
        request.sourceRate = session.sampleRate;
        request.markers = session.markers;
        request.sourceLength = session.lengthInSamples();
        request.defaultName = name;
        defaultFolder = sessionFile.getParentDirectory();
        renderKey = "project:" + (sessionFile != juce::File() ? sessionFile.getFullPathName() : juce::String ("untitled"));
    }
    else
    {
        auto* doc = activeDoc();
        if (doc == nullptr || ! doc->isReady())
            return;
        request.sourceTitle = doc->file.getFileName();
        request.sourceDetail = juce::String::fromUTF8 ((formatTimeShort (doc->data->getLengthSeconds(), 1) + juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  "))
                               + juce::String (doc->getSampleRate() / 1000.0, 1) + " kHz"
                               + (doc->envelope.isEmpty() ? "" : juce::String (juce::CharPointer_UTF8 ("  \xc2\xb7  with its volume envelope")))).toRawUTF8());
        request.sourceRate = doc->getSampleRate();
        request.markers = doc->markers;
        request.sourceLength = doc->getNumSamples();
        request.defaultName = doc->file.getFileNameWithoutExtension();
        defaultFolder = doc->untitled ? juce::File() : doc->file.getParentDirectory();
        renderKey = "file:" + doc->file.getFullPathName();
        if (! doc->untitled && doc->file.hasFileExtension ("wav"))
            if (auto tags = readScotInfo (doc->file))
                request.settings.scot = *tags;
    }

    // The same project or file again: start from its last file name and tags.
    if (auto last = rememberedRender (*settings, renderKey))
    {
        request.defaultName = last->getStringAttribute ("name", request.defaultName);
        request.settings.scot.title = last->getStringAttribute ("title");
        request.settings.scot.artist = last->getStringAttribute ("artist");
        request.settings.scot.start = ScotDate::parse (last->getStringAttribute ("start"));
        request.settings.scot.end = ScotDate::parse (last->getStringAttribute ("end"));
    }

    const juce::File lastFolder (settings->getValue ("renderFolder"));
    request.folder = lastFolder.isDirectory() ? lastFolder
                   : defaultFolder.isDirectory() ? defaultFolder
                   : juce::File::getSpecialLocation (juce::File::userMusicDirectory);

    juce::Component::SafePointer<MainComponent> safeThis (this);
    RenderDialog::show (request, this, [safeThis, renderKey] (RenderSettings chosen, juce::File target, RenderDialog& dialog)
    {
        if (auto* self = safeThis.getComponent())
        {
            auto* props = self->appProperties.getUserSettings();
            props->setValue ("renderSettings", chosen.toString());
            props->setValue ("renderFolder", target.getParentDirectory().getFullPathName());
            rememberRender (*props, renderKey, target, chosen.scot);
            self->startRender (chosen, target, &dialog);
        }
    });
}

void MainComponent::startRender (RenderSettings settings, juce::File target, RenderDialog* dialog)
{
    std::shared_ptr<const MixSnapshot> mix;
    std::shared_ptr<const AudioData> data;
    std::shared_ptr<const Envelope> envelope;
    MarkerList markers;

    if (multitrack)
    {
        mix = makeMixSnapshot (session);
        markers = session.markers;
    }
    else if (auto* doc = activeDoc(); doc != nullptr && doc->isReady())
    {
        data = doc->data;
        envelope = envelopeOf (doc);
        markers = doc->markers;
    }
    if (mix == nullptr && data == nullptr)
    {
        if (dialog != nullptr)
            dialog->showResult (false, "Nothing to render", "The file or project is no longer open.", {});
        return;
    }

    rendering = true;
    renderCancelled = false;
    renderName = target.getFileName();
    commands.commandStatusChanged();

    // Share the progress bar between mixing and writing by how long each usually takes, so the
    // time left is honest; and make a first guess at the time from the length.
    const double hours = (mix != nullptr ? (double) mix->numSamples / mix->sampleRate : data->getLengthSeconds()) / 3600.0;
    const float mixCost = mix != nullptr ? renderMixCost : 0.0f;
    const float fileCost = renderFileCost (settings);
    const float mixShare = mixCost / (mixCost + fileCost);
    renderSteps.begin (0.0f, mixShare);
    renderSteps.part = 0;
    renderSteps.parts = 0;

    renderDialog = dialog;
    if (dialog != nullptr)
    {
        juce::Component::SafePointer<MainComponent> safeCancel (this);
        dialog->showProgress (target.getFileName(), renderSteps, hours * (mixCost + fileCost), [safeCancel]
        {
            if (auto* self = safeCancel.getComponent())
                self->renderCancelled = true;
        });
    }

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* cancelFlag = &shuttingDown;
    auto* userCancel = &renderCancelled;
    auto* progress = &renderSteps;

    loader.addJob ([safeThis, mix, data, envelope, markers, settings, target, cancelFlag, userCancel, progress, mixShare]
    {
        auto cancelled = [cancelFlag, userCancel] { return cancelFlag->load() || userCancel->load(); };
        juce::String error;
        juce::StringArray written;
        try
        {
            std::shared_ptr<const AudioData> audio = data;
            if (mix != nullptr)
                audio = renderSnapshot (*mix, *progress, cancelled);
            else if (envelope != nullptr)
                audio = applyEnvelope (*data, *envelope);

            if (audio == nullptr)
                error = "Cancelled";
            else if (settings.splitAtMarkers && ! markers.isEmpty())
            {
                // One file per part. Each gets the loudness (and the WO title) on its own.
                const auto parts = splitRender (markers, audio->numSamples, target);
                progress->parts = (int) parts.size();
                for (size_t i = 0; i < parts.size() && ! cancelled(); ++i)
                {
                    const auto& part = parts[i];
                    progress->part = (int) i + 1;
                    // Each part's share of the writing, by its length.
                    const float before = (float) part.start / (float) juce::jmax<juce::int64> (1, audio->numSamples);
                    const float length = (float) (part.end - part.start) / (float) juce::jmax<juce::int64> (1, audio->numSamples);
                    progress->begin (mixShare + (1.0f - mixShare) * before, (1.0f - mixShare) * length);

                    AudioData piece;
                    piece.buffer = edit::copyRange (*audio, part.start, part.end - part.start);
                    piece.sampleRate = audio->sampleRate;
                    piece.numChannels = audio->numChannels;
                    piece.numSamples = piece.buffer.getNumSamples();
                    auto partSettings = settings;
                    if (partSettings.format == RenderSettings::Format::woAutomation)
                        partSettings.scot.title = part.title.substring (0, ScotInfo::maxTitle);
                    error = renderToFile (piece, partSettings, part.file, *progress, cancelled);
                    if (error.isNotEmpty())
                    {
                        error = part.file.getFileName() + ": " + error;
                        break;
                    }
                    written.add (part.file.getFileName());
                }
            }
            else
            {
                progress->begin (mixShare, 1.0f - mixShare);
                error = renderToFile (*audio, settings, target, *progress, cancelled);
            }
        }
        catch (const std::bad_alloc&)
        {
            error = "There isn't enough memory to render this.";
        }

        if (cancelFlag->load())
            return;
        const bool wasCancelled = userCancel->load();

        juce::MessageManager::callAsync ([safeThis, error, target, settings, written, wasCancelled]
        {
            auto* self = safeThis.getComponent();
            if (self == nullptr)
                return;

            self->rendering = false;
            self->commands.commandStatusChanged();
            self->updateStatus();
            auto* dialog = self->renderDialog.getComponent();
            self->renderDialog = nullptr;

            if (wasCancelled)
                return; // the window closed when Cancel was clicked

            if (error.isNotEmpty())
            {
                if (dialog != nullptr)
                    dialog->showResult (false, "Couldn't render " + target.getFileName(), error, {});
                else
                    self->showEditError ("Couldn't render " + target.getFileName() + ".\n\n" + error);
                return;
            }

            const auto heading = written.isEmpty() ? "Rendered " + target.getFileName()
                                                   : "Rendered " + juce::String (written.size()) + " files: " + written[0]
                                                         + (written.size() > 1 ? " ... " + written[written.size() - 1] : juce::String());
            const auto detail = settings.describe() + "\n" + target.getParentDirectory().getFullPathName();
            if (dialog != nullptr)
            {
                dialog->showResult (true, heading, detail, target.existsAsFile() ? target : target.getParentDirectory());
                return;
            }
            juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::InfoIcon)
                                              .withTitle ("Render")
                                              .withMessage (heading + "\n" + detail)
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

namespace pointwave
{
// Presets were saved or deleted in the Render window: store them, register their actions, and
// keep each preset's keys with it even when its position in the list changes.
void MainComponent::renderPresetsChanged (const std::vector<RenderPreset>& presets)
{
    auto* props = appProperties.getUserSettings();
    const auto before = loadRenderPresets (*props);
    auto& keys = *commands.getKeyMappings();

    std::map<juce::String, juce::Array<juce::KeyPress>> keysByName;
    for (int i = 0; i < (int) before.size() && i < maxRenderPresets; ++i)
    {
        keysByName[before[(size_t) i].name.toLowerCase()] = keys.getKeyPressesAssignedToCommand (renderPresetBase + i);
        keys.clearAllKeyPresses (renderPresetBase + i);
    }

    saveRenderPresets (*props, presets);
    commands.registerAllCommandsForTarget (this);

    for (int i = 0; i < (int) presets.size() && i < maxRenderPresets; ++i)
        if (auto it = keysByName.find (presets[(size_t) i].name.toLowerCase()); it != keysByName.end())
            for (auto& k : it->second)
                keys.addKeyPress (renderPresetBase + i, k);
    saveKeyMappings();
}
} // namespace pointwave
