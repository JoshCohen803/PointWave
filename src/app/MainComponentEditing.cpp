// MainComponent: editing, undo/redo, saving and unsaved-changes prompts.
//
// Every edit replaces a range of samples with new ones (edit::replaceRange), producing a
// new immutable AudioData. The old one is handed to the playback engine's retire list,
// so the audio thread never sees a buffer change under it.

#include "app/MainComponent.h"
#include "edit/EditOps.h"
#include "platform/NativeWindow.h"
#include "ui/EffectDialog.h"
#include "ui/PluginPanel.h"
#include "util/TimeFormat.h"

namespace pointwave
{
namespace
{
juce::String lowerFirst (juce::String s)
{
    return s.substring (0, 1).toLowerCase() + s.substring (1);
}
} // namespace

std::shared_ptr<AudioDocument> MainComponent::activeDocPtr() const
{
    return juce::isPositiveAndBelow (active, (int) docs.size()) ? docs[(size_t) active] : nullptr;
}

bool MainComponent::canEdit() const
{
    auto* doc = activeDoc();
    return ! multitrack && doc != nullptr && doc->isReady() && doc->processing.isEmpty() && ! previewing && punchDoc == nullptr;
}

bool MainComponent::anyUnsaved() const
{
    return std::any_of (docs.begin(), docs.end(), [] (const auto& d) { return d->isReady() && d->isModified(); })
        || isSessionModified()
        || std::any_of (projects.begin(), projects.end(), [] (const auto& p) { return ! p.discardConfirmed && p.isModified(); });
}

void MainComponent::showEditError (const juce::String& message)
{
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle ("PointWave")
                                      .withMessage (message)
                                      .withButton ("OK", 1)
                                      .withAssociatedComponent (this),
                                  nullptr);
}

void MainComponent::setDocumentData (AudioDocument& doc, std::shared_ptr<const AudioData> newData)
{
    if (activeDoc() == &doc && engine.isPlaying())
        stopPlayback();

    doc.data = std::move (newData);
    doc.loudness.reset();

    const auto n = doc.getNumSamples();
    doc.cursor = juce::jlimit<juce::int64> (0, n, doc.cursor);
    doc.selStart = juce::jlimit<juce::int64> (0, n, doc.selStart);
    doc.selEnd = juce::jlimit<juce::int64> (doc.selStart, n, doc.selEnd);

    for (const auto& d : docs)
        if (d.get() == &doc)
            startLoudnessAnalysis (d);

    if (activeDoc() == &doc)
    {
        if (! multitrack && ! playingOther()) // the mix, or another file, is playing
            engine.setSource (doc.data, envelopeOf (&doc));
        waveform.documentChanged();
        updateLoopRegion();
    }

    fileList.refresh();
    commands.commandStatusChanged();
    updateStatus();
    updateLcd();
}

void MainComponent::applyEdit (AudioDocument& document, const juce::String& name, juce::int64 start, juce::int64 removeLength,
                               const juce::AudioBuffer<float>& insert, juce::int64 cursorAfter,
                               juce::int64 selStartAfter, juce::int64 selEndAfter, bool isProcessing,
                               const MarkerList* markersAfter, const Envelope* envelopeAfter)
{
    auto* doc = &document;
    if (! doc->isReady())
        return;

    try
    {
        EditStep step;
        step.name = name;
        step.start = start;
        step.removed = edit::copyRange (*doc->data, start, removeLength);
        step.inserted.makeCopyOf (insert);
        step.cursorBefore = doc->cursor;
        step.selStartBefore = doc->selStart;
        step.selEndBefore = doc->selEnd;
        step.cursorAfter = cursorAfter;
        step.selStartAfter = selStartAfter;
        step.selEndAfter = selEndAfter;
        step.envelopeBefore = doc->envelope;
        step.envelopeAfter = doc->envelope;
        if (envelopeAfter != nullptr)
            step.envelopeAfter = *envelopeAfter;
        else
            step.envelopeAfter.replaceRange (start, removeLength, insert.getNumSamples());
        step.markersBefore = doc->markers;
        step.markersAfter = doc->markers;
        if (markersAfter != nullptr)
            step.markersAfter = *markersAfter;
        else
            step.markersAfter.replaceRange (start, removeLength, insert.getNumSamples());

        auto newData = edit::replaceRange (*doc->data, start, removeLength, insert);
        doc->envelope = step.envelopeAfter;
        doc->markers = step.markersAfter;

        doc->history.push (std::move (step));
        doc->processed = doc->processed || isProcessing;
        doc->cursor = cursorAfter;
        doc->extraSel.clear();
        doc->selStart = selStartAfter;
        doc->selEnd = selEndAfter;
        setDocumentData (*doc, std::move (newData));
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to " + lowerFirst (name) + ".");
    }
}

void MainComponent::undo()
{
    if (! canEdit())
        return;

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->history.canUndo())
        return;

    try
    {
        const auto& step = doc->history.nextUndo();
        doc->envelope = step.envelopeBefore;
        doc->markers = step.markersBefore;
        markersChanged (*doc);
        doc->cursor = step.cursorBefore;
        doc->extraSel.clear();
        doc->selStart = step.selStartBefore;
        doc->selEnd = step.selEndBefore;
        if (step.envelopeOnly)
        {
            doc->history.undo();
            envelopeStateChanged (*doc);
            return;
        }
        auto newData = edit::replaceRange (*doc->data, step.start, step.inserted.getNumSamples(), step.removed);
        doc->history.undo();
        setDocumentData (*doc, std::move (newData));
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to undo.");
    }
}

void MainComponent::redo()
{
    if (! canEdit())
        return;

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->history.canRedo())
        return;

    try
    {
        const auto& step = doc->history.nextRedo();
        doc->envelope = step.envelopeAfter;
        doc->markers = step.markersAfter;
        markersChanged (*doc);
        doc->cursor = step.cursorAfter;
        doc->extraSel.clear();
        doc->selStart = step.selStartAfter;
        doc->selEnd = step.selEndAfter;
        if (step.envelopeOnly)
        {
            doc->history.redo();
            envelopeStateChanged (*doc);
            return;
        }
        auto newData = edit::replaceRange (*doc->data, step.start, step.removed.getNumSamples(), step.inserted);
        doc->history.redo();
        setDocumentData (*doc, std::move (newData));
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to redo.");
    }
}

// --- Clipboard edits -----------------------------------------------------------------

void MainComponent::copySelection()
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    try
    {
        clipboard = Clipboard { edit::copyRange (*doc->data, doc->selStart, doc->selEnd - doc->selStart), doc->getSampleRate() };
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to copy the selection.");
    }
    commands.commandStatusChanged();
}

void MainComponent::cutSelection()
{
    if (! canEdit())
        return;

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    copySelection();
    const auto start = doc->selStart;
    applyEdit (*doc, "Cut", start, doc->selEnd - start, juce::AudioBuffer<float> (doc->data->numChannels, 0), start, 0, 0, false);
}

void MainComponent::deleteSelection()
{
    if (! canEdit())
        return;

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    if (doc->hasMultipleSelections())
    {
        // Several parts (e.g. every silence): one undo step that replaces the span from the first part
        // to the last with the audio between the parts. Markers and envelope points between the
        // parts stay where they belong.
        const auto parts = doc->selections();
        const auto spanStart = parts.front().start, spanEnd = parts.back().end;
        try
        {
            juce::int64 kept = 0;
            for (size_t i = 0; i + 1 < parts.size(); ++i)
                kept += parts[i + 1].start - parts[i].end;

            const auto& source = doc->data->buffer;
            juce::AudioBuffer<float> keep (source.getNumChannels(), (int) kept);
            int at = 0;
            for (size_t i = 0; i + 1 < parts.size(); ++i)
            {
                const auto gap = (int) (parts[i + 1].start - parts[i].end);
                for (int ch = 0; ch < source.getNumChannels(); ++ch)
                    keep.copyFrom (ch, at, source, ch, (int) parts[i].end, gap);
                at += gap;
            }

            auto markers = doc->markers;
            auto envelope = doc->envelope;
            for (auto it = parts.rbegin(); it != parts.rend(); ++it)
            {
                markers.replaceRange (it->start, it->end - it->start, 0);
                envelope.replaceRange (it->start, it->end - it->start, 0);
            }
            applyEdit (*doc, "Delete " + juce::String ((int) parts.size()) + " Parts", spanStart, spanEnd - spanStart, keep,
                       spanStart, 0, 0, false, &markers, &envelope);
        }
        catch (const std::bad_alloc&)
        {
            showEditError ("There isn't enough memory to delete the selection.");
        }
        return;
    }

    const auto start = doc->selStart;
    applyEdit (*doc, "Delete", start, doc->selEnd - start, juce::AudioBuffer<float> (doc->data->numChannels, 0), start, 0, 0, false);
}

void MainComponent::paste()
{
    if (! canEdit())
        return;

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! clipboard.has_value())
        return;

    try
    {
        const bool converted = clipboard->audio.getNumChannels() != doc->data->numChannels
                            || std::abs (clipboard->sampleRate - doc->getSampleRate()) >= 0.5;
        auto audio = edit::conform (clipboard->audio, clipboard->sampleRate, doc->data->numChannels, doc->getSampleRate());

        // Paste replaces the selection, or inserts at the cursor; the pasted audio ends up selected.
        const auto start = doc->hasSelection() ? doc->selStart : doc->cursor;
        const auto remove = doc->hasSelection() ? doc->selEnd - doc->selStart : 0;
        const auto length = (juce::int64) audio.getNumSamples();
        applyEdit (*doc, "Paste", start, remove, audio, start, start, start + length, converted);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to paste.");
    }
}

void MainComponent::trimToSelection()
{
    if (! canEdit())
        return;

    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    try
    {
        const auto length = doc->selEnd - doc->selStart;
        auto kept = edit::copyRange (*doc->data, doc->selStart, length);
        applyEdit (*doc, "Trim", 0, doc->getNumSamples(), kept, 0, 0, length, false);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to trim.");
    }
}


// --- Effects -------------------------------------------------------------------------

ParamValues MainComponent::loadEffectValues (const Effect& fx)
{
    auto values = fx.defaults();
    auto* settings = appProperties.getUserSettings();
    for (auto& [id, v] : values)
        v = (float) settings->getDoubleValue ("fx." + fx.getId() + "." + id, v);
    return values;
}

void MainComponent::saveEffectValues (const Effect& fx, const ParamValues& values)
{
    auto* settings = appProperties.getUserSettings();
    for (const auto& [id, v] : values)
        settings->setValue ("fx." + fx.getId() + "." + id, (double) v);
}

void MainComponent::showEffect (int effectIndex)
{
    const auto& effects = builtInEffects();
    auto* doc = activeDoc();
    if (! juce::isPositiveAndBelow (effectIndex, (int) effects.size()) || effects[(size_t) effectIndex] == nullptr
        || doc == nullptr || ! canEdit())
        return;

    const auto& fx = *effects[(size_t) effectIndex];
    if (! fx.hasDialog())
    {
        runEffect (effectIndex, {});
        return;
    }

    if (engine.isPlaying())
        stopPlayback();

    const auto scope = doc->hasSelection()
                         ? "the selection (" + formatTimeShort ((double) (doc->selEnd - doc->selStart) / doc->getSampleRate(), 3) + ")"
                         : juce::String ("the whole file");

    auto* content = new EffectDialog (fx, loadEffectValues (fx), scope);
    juce::Component::SafePointer<MainComponent> safeThis (this);

    auto close = [safeThis]
    {
        if (auto* self = safeThis.getComponent())
        {
            self->stopPreview();
            if (auto* w = self->effectWindow.getComponent())
                w->exitModalState (0);
        }
    };

    content->onPreview = [safeThis, effectIndex] (const ParamValues& values, bool on)
    {
        if (auto* self = safeThis.getComponent())
        {
            if (on)
                self->startPreview (effectIndex, values);
            else
                self->stopPreview();
        }
    };
    content->onParamsChanged = [safeThis, effectIndex] (const ParamValues& values)
    {
        if (auto* self = safeThis.getComponent(); self != nullptr && self->previewing)
            self->startPreview (effectIndex, values); // re-render with the new settings
    };
    content->onApply = [safeThis, effectIndex, close] (const ParamValues& values)
    {
        close();
        if (auto* self = safeThis.getComponent())
            self->runEffect (effectIndex, values);
    };
    content->onCancel = close;

    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (content);
    options.dialogTitle = fx.getName();
    options.dialogBackgroundColour = theme::windowBg;
    options.componentToCentreAround = this;
    options.useNativeTitleBar = true;
    options.resizable = false;
    options.escapeKeyTriggersCloseButton = true;
    effectWindow = options.launchAsync();

    if (auto* w = effectWindow.getComponent())
    {
        if (auto* peer = w->getPeer())
            platform::setDarkTitleBar (peer->getNativeHandle(), theme::isDark(), theme::windowBg.getARGB());

        // The window's own close button (and Esc) also stop any preview.
        juce::ModalComponentManager::getInstance()->attachCallback (w, juce::ModalCallbackFunction::create ([safeThis] (int)
        {
            if (auto* self = safeThis.getComponent())
                self->stopPreview();
        }));
    }
}

void MainComponent::startPreview (int effectIndex, const ParamValues& values)
{
    if (playingOther())
        stopPlayback();
    auto* doc = activeDoc();
    const auto& fx = *builtInEffects()[(size_t) effectIndex];
    if (doc == nullptr || ! doc->isReady())
        return;

    // Up to 30 seconds from the start of the selection (or the cursor), processed now
    // and looped, so settings can be adjusted while listening.
    constexpr double maxSeconds = 30.0;
    const auto start = doc->hasSelection() ? doc->selStart : (doc->cursor < doc->getNumSamples() ? doc->cursor : 0);
    const auto end = doc->hasSelection() ? doc->selEnd : doc->getNumSamples();
    const auto length = juce::jmin (end - start, (juce::int64) (maxSeconds * doc->getSampleRate()));
    if (length <= 0)
        return;

    auto preview = std::make_shared<AudioData>();
    preview->sampleRate = doc->getSampleRate();
    preview->numChannels = doc->data->numChannels;
    preview->numSamples = length;
    preview->buffer = edit::copyRange (*doc->data, start, length);

    juce::String error;
    if (! fx.process (preview->buffer, preview->sampleRate, values, nullptr, error))
    {
        stopPreview();
        if (error.isNotEmpty())
            showEditError (error);
        return;
    }

    // Carry on from the same point when the settings change mid-preview.
    const auto resumeAt = previewing && engine.isPlaying() ? engine.getPosition() % length : 0;

    previewing = true;
    previewOffset = start;
    engine.setSource (preview);
    engine.setLoop (true, 0, length);
    engine.play (resumeAt, length);
    updateStatus();
}

void MainComponent::stopPreview()
{
    if (! previewing)
        return;

    previewing = false;
    engine.stop();

    if (pluginPreview)
    {
        pluginPreview = false;
        engine.clearInsertAndWait(); // the source was the file itself: nothing to swap back
    }
    else
    {
        auto* doc = activeDoc();
        engine.setSource (doc != nullptr ? doc->data : nullptr, envelopeOf (doc));
    }
    waveform.setPlayhead (-1);
    updateLoopRegion();
    updateStatus();

    if (auto* w = effectWindow.getComponent())
        if (auto* dialogContent = dynamic_cast<EffectDialog*> (w->getContentComponent()))
            dialogContent->setPreviewing (false);
        else if (auto* panel = dynamic_cast<PluginPanel*> (w->getContentComponent()))
            panel->setPreviewing (false);
}

void MainComponent::runEffect (int effectIndex, const ParamValues& values)
{
    const auto& effects = builtInEffects();
    auto doc = activeDocPtr();
    if (! juce::isPositiveAndBelow (effectIndex, (int) effects.size()) || effects[(size_t) effectIndex] == nullptr
        || doc == nullptr || ! canEdit())
        return;

    const auto& fx = *effects[(size_t) effectIndex];
    if (fx.hasDialog())
        saveEffectValues (fx, values);

    if (engine.isPlaying())
        stopPlayback();

    // Like ocenaudio: the selection (every selected part), or the whole file without one.
    const auto parts = doc->hasMultipleSelections() ? doc->selections() : std::vector<AudioDocument::Range> {};
    const auto start = ! parts.empty() ? parts.front().start : doc->hasSelection() ? doc->selStart : 0;
    const auto length = ! parts.empty() ? parts.back().end - start
                                        : doc->hasSelection() ? doc->selEnd - doc->selStart : doc->getNumSamples();
    if (length <= 0)
        return;

    const auto data = doc->data;
    doc->processing = fx.getName();
    doc->processProgress = 0.0f;
    doc->cancelProcessing = false;
    commands.commandStatusChanged();
    updateStatus();

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* shutdown = &shuttingDown;
    const auto* effect = &fx;

    loader.addJob ([doc, data, start, length, parts, values, effect, safeThis, shutdown]
    {
        juce::String error;
        juce::AudioBuffer<float> audio;
        bool ok = false;

        try
        {
            audio = edit::copyRange (*data, start, length);
            if (parts.empty())
            {
                ok = effect->process (audio, data->sampleRate, values, [doc, shutdown] (float p)
                {
                    doc->processProgress = p;
                    return ! doc->cancelProcessing.load() && ! shutdown->load();
                }, error);
            }
            else
            {
                // Each part on its own; the audio between them is left as it is.
                ok = true;
                for (size_t i = 0; i < parts.size() && ok; ++i)
                {
                    const auto partLength = parts[i].end - parts[i].start;
                    auto part = edit::copyRange (*data, parts[i].start, partLength);
                    ok = effect->process (part, data->sampleRate, values, [doc, shutdown, i, count = parts.size()] (float p)
                    {
                        doc->processProgress = ((float) i + p) / (float) count;
                        return ! doc->cancelProcessing.load() && ! shutdown->load();
                    }, error);
                    const auto offset = (int) (parts[i].start - start);
                    const auto copyLength = juce::jmin (part.getNumSamples(), audio.getNumSamples() - offset);
                    for (int ch = 0; ch < audio.getNumChannels() && ok; ++ch)
                        audio.copyFrom (ch, offset, part, ch, 0, copyLength);
                }
            }
        }
        catch (const std::bad_alloc&)
        {
            error = "There isn't enough memory to apply " + effect->getName() + ".";
        }

        if (shutdown->load())
            return;

        juce::MessageManager::callAsync ([doc, data, start, length, parts, effect, safeThis, ok, error,
                                          audio = std::move (audio)]
        {
            doc->processing.clear();
            auto* self = safeThis.getComponent();
            if (self == nullptr)
                return;

            if (ok && doc->data == data)
            {
                if (parts.empty())
                    self->applyEdit (*doc, effect->getName(), start, length, audio,
                                     doc->cursor, doc->selStart, doc->selEnd, true);
                else
                {
                    // Same length, so markers and the envelope don't move; the parts stay selected.
                    const auto markers = doc->markers;
                    const auto envelope = doc->envelope;
                    self->applyEdit (*doc, effect->getName(), start, length, audio,
                                     doc->cursor, doc->selStart, doc->selEnd, true, &markers, &envelope);
                    doc->setSelections (parts);
                    self->waveform.repaint();
                }
            }
            else if (error.isNotEmpty())
                self->showEditError (error);

            self->fileList.refresh();
            self->commands.commandStatusChanged();
            self->updateStatus();
        });
    });
}

// --- Saving --------------------------------------------------------------------------

void MainComponent::save (std::shared_ptr<AudioDocument> doc, std::function<void (bool)> onDone)
{
    if (doc == nullptr || ! doc->isReady() || doc->saving)
    {
        if (onDone) onDone (false);
        return;
    }

    // MP3s (and anything else PointWave can't write) go through Save As.
    if (doc->untitled || doc->isCompressed || ! canSaveTo (doc->file))
    {
        saveAs (doc, std::move (onDone));
        return;
    }

    SaveOptions options;
    options.bitsPerSample = (doc->bitsPerSample == 16 || doc->bitsPerSample == 24 || doc->bitsPerSample == 32) ? doc->bitsPerSample : 24;
    if (doc->file.hasFileExtension ("flac"))
        options.bitsPerSample = juce::jmin (options.bitsPerSample, 24);
    options.dither = options.bitsPerSample == 16 && doc->processed;
    startSave (doc, doc->file, options, std::move (onDone));
}

void MainComponent::saveAs (std::shared_ptr<AudioDocument> doc, std::function<void (bool)> onDone)
{
    if (doc == nullptr || ! doc->isReady() || doc->saving)
    {
        if (onDone) onDone (false);
        return;
    }

    const auto suggested = canSaveTo (doc->file) ? doc->file : doc->file.withFileExtension ("wav");
    chooser = std::make_unique<juce::FileChooser> ("Save audio as", suggested, "*.wav;*.flac");

    juce::Component::SafePointer<MainComponent> safeThis (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safeThis, doc, onDone] (const juce::FileChooser& fc)
    {
        auto* self = safeThis.getComponent();
        auto target = fc.getResult();
        if (self == nullptr || target == juce::File())
        {
            if (onDone) onDone (false);
            return;
        }
        if (! canSaveTo (target))
            target = target.withFileExtension ("wav");

        // Ask for the bit depth, starting from the file's own.
        const bool flac = target.hasFileExtension ("flac");
        self->dialog = std::make_unique<juce::AlertWindow> ("Save As",
                                                            "Save " + target.getFileName() + " as:",
                                                            juce::MessageBoxIconType::NoIcon, self);
        juce::StringArray choices { "16-bit", "24-bit" };
        if (! flac)
            choices.add ("32-bit float");
        int initial = doc->bitsPerSample == 24 ? 1 : (doc->bitsPerSample == 32 && ! flac ? 2 : 0);
        if (doc->isCompressed)
            initial = 0;
        self->dialog->addComboBox ("bits", choices, "Bit depth:");
        self->dialog->getComboBoxComponent ("bits")->setSelectedItemIndex (initial, juce::dontSendNotification);
        self->dialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        self->dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

        self->dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis, doc, target, onDone] (int result)
        {
            auto* me = safeThis.getComponent();
            if (me != nullptr && me->dialog != nullptr)
                me->dialog->setVisible (false);
            if (me == nullptr || result != 1 || me->dialog == nullptr)
            {
                if (onDone) onDone (false);
                return;
            }

            const int index = me->dialog->getComboBoxComponent ("bits")->getSelectedItemIndex();
            SaveOptions options;
            options.bitsPerSample = index == 2 ? 32 : (index == 1 ? 24 : 16);
            options.dither = options.bitsPerSample == 16 && (doc->processed || doc->bitsPerSample != 16);
            me->startSave (doc, target, options, onDone);
        }), false);
    });
}

void MainComponent::startSave (std::shared_ptr<AudioDocument> doc, juce::File target, SaveOptions options,
                               std::function<void (bool)> onDone)
{
    // Another open document on the same file would silently go stale.
    for (const auto& other : docs)
        if (other != doc && other->file == target)
        {
            showEditError (target.getFileName() + " is open in PointWave. Close it first, or save under another name.");
            if (onDone) onDone (false);
            return;
        }

    doc->saving = true;
    doc->saveProgress = 0.0f;
    const auto data = doc->data;                  // immutable snapshot: edits can carry on meanwhile
    options.markers = doc->markers;              // written as WAV cue points
    const auto envelope = envelopeOf (doc.get());  // written into the file (the open document keeps its envelope)
    const auto stateId = doc->history.currentId();
    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* cancelFlag = &shuttingDown;

    updateStatus();
    fileList.refresh();

    loader.addJob ([doc, data, envelope, target, options, stateId, safeThis, cancelFlag, onDone]
    {
        std::shared_ptr<const AudioData> toWrite = data;
        juce::String error;
        try
        {
            if (envelope != nullptr)
                toWrite = applyEnvelope (*data, *envelope);
        }
        catch (const std::bad_alloc&)
        {
            error = "There isn't enough memory to apply the volume envelope.";
        }
        if (error.isEmpty())
            error = saveAudioFile (*toWrite, target, options, doc->saveProgress,
                                          [cancelFlag] { return cancelFlag->load(); });
        if (cancelFlag->load())
            return;

        juce::MessageManager::callAsync ([doc, target, options, stateId, safeThis, error, onDone]
        {
            doc->saving = false;
            const bool ok = error.isEmpty();

            if (ok)
            {
                doc->file = target;
                doc->formatName = target.hasFileExtension ("flac") ? "FLAC" : "WAV";
                doc->bitsPerSample = options.bitsPerSample;
                doc->untitled = false;
                doc->isCompressed = false;
                doc->history.markSaved (stateId);
            }

            if (auto* self = safeThis.getComponent())
            {
                if (! ok)
                    self->showEditError ("Couldn't save " + target.getFileName() + ".\n\n" + error);
                self->fileList.refresh();
                self->commands.commandStatusChanged();
                self->updateStatus();
                self->refreshUpdateBar();
            }

            if (onDone)
                onDone (ok);
        });
    });
}

// --- Closing with unsaved changes ----------------------------------------------------

void MainComponent::confirmClose (std::shared_ptr<AudioDocument> doc, std::function<void (bool)> proceed)
{
    if (doc == nullptr || ! doc->isReady() || ! doc->isModified())
    {
        proceed (true);
        return;
    }

    juce::Component::SafePointer<MainComponent> safeThis (this);
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle ("PointWave")
                                      .withMessage ("Save changes to " + doc->file.getFileName() + "?")
                                      .withButton ("Save", 1)
                                      .withButton ("Don't Save", 2)
                                      .withButton ("Cancel", 0)
                                      .withAssociatedComponent (this),
                                  [safeThis, doc, proceed] (int result)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr)
            return;

        if (result == 1)
            self->save (doc, proceed);
        else
            proceed (result == 2);
    });
}

void MainComponent::closeDocument (const std::shared_ptr<AudioDocument>& doc)
{
    const auto it = std::find (docs.begin(), docs.end(), doc);
    if (it == docs.end())
        return;

    const auto index = (int) std::distance (docs.begin(), it);
    if (index == active || doc == playingDoc)
        stopPlayback();

    docs.erase (it);

    int next = active;
    if (index < active)
        next = active - 1;
    else if (index == active)
        next = juce::jmin (active, (int) docs.size() - 1);

    active = -1;
    fileList.refresh();
    setActive (next);
}

void MainComponent::requestQuit()
{
    if (std::any_of (docs.begin(), docs.end(), [] (const auto& d) { return d->saving; }))
    {
        showEditError ("PointWave is still saving a file. Try again when it's finished.");
        return;
    }

    // The multitrack session first.
    if (isSessionModified() && ! sessionDiscardConfirmed)
    {
        juce::Component::SafePointer<MainComponent> safeThis (this);
        const auto name = projectName();
        juce::NativeMessageBox::showForOptionsAsync (
            juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("PointWave")
                .withMessage ("Save changes to " + name + "?")
                .withButton ("Save", 1)
                .withButton ("Don't Save", 2)
                .withButton ("Cancel", 0),
            [safeThis] (int result)
            {
                auto* self = safeThis.getComponent();
                if (self == nullptr || result == 0)
                    return;

                if (result == 2)
                {
                    self->sessionDiscardConfirmed = true;
                    self->requestQuit();
                    return;
                }

                self->saveSession (false, [safeThis] (bool saved)
                {
                    if (auto* me = safeThis.getComponent(); me != nullptr && saved)
                        me->requestQuit();
                });
            });
        return;
    }

    // Project tabs in the background: bring each edited one forward to ask about it.
    for (int i = 0; i < (int) projects.size(); ++i)
        if (i != activeProject && projects[(size_t) i].isModified() && ! projects[(size_t) i].discardConfirmed)
        {
            if (! canSwitchProject())
                return;
            switchProject (i);
            requestQuit();
            return;
        }

    // Ask about each edited file in turn; any Cancel stops the quit.
    auto pending = std::make_shared<std::vector<std::shared_ptr<AudioDocument>>>();
    for (const auto& d : docs)
        if (d->isReady() && d->isModified())
            pending->push_back (d);

    auto next = std::make_shared<std::function<void (size_t)>>();
    juce::Component::SafePointer<MainComponent> safeThis (this);

    *next = [safeThis, pending, next] (size_t i)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr)
            return;

        if (i >= pending->size())
        {
            *next = nullptr; // break the reference cycle
            juce::JUCEApplication::quit();
            return;
        }

        const auto& doc = (*pending)[i];
        const auto it = std::find (self->docs.begin(), self->docs.end(), doc);
        if (it == self->docs.end())
        {
            (*next) (i + 1);
            return;
        }

        self->setActive ((int) std::distance (self->docs.begin(), it));
        self->confirmClose (doc, [next, i] (bool ok)
        {
            if (ok)
                (*next) (i + 1);
            else
                *next = nullptr;
        });
    };

    (*next) (0);
}

// --- Volume envelope -----------------------------------------------------------------

void MainComponent::publishEnvelope()
{
    if (playingOther())
        return;   // the engine is playing another file
    auto* doc = activeDoc();
    if (doc == nullptr || doc->envelope.isEmpty())
        engine.setEnvelope (nullptr);
    else
        engine.setEnvelope (std::make_shared<const Envelope> (doc->envelope));
}

void MainComponent::envelopeStateChanged (AudioDocument& doc)
{
    if (activeDoc() == &doc)
    {
        publishEnvelope();
        waveform.repaint();
    }
    fileList.refresh();
    commands.commandStatusChanged();
    updateStatus();
}

void MainComponent::pushEnvelopeEdit (AudioDocument& doc, const juce::String& name, const Envelope& before)
{
    EditStep step;
    step.name = name;
    step.envelopeOnly = true;
    step.envelopeBefore = before;
    step.envelopeAfter = doc.envelope;
    step.cursorBefore = step.cursorAfter = doc.cursor;
    step.markersBefore = step.markersAfter = doc.markers;
    step.selStartBefore = step.selStartAfter = doc.selStart;
    step.selEndBefore = step.selEndAfter = doc.selEnd;
    doc.history.push (std::move (step));
    envelopeStateChanged (doc);
}

void MainComponent::clearEnvelope()
{
    auto* doc = activeDoc();
    if (! canEdit() || doc->envelope.isEmpty())
        return;
    const auto before = doc->envelope;
    doc->envelope = {};
    pushEnvelopeEdit (*doc, "Clear Volume Envelope", before);
}

void MainComponent::applyEnvelopeToAudio()
{
    auto* doc = activeDoc();
    if (! canEdit() || doc->envelope.isEmpty())
        return;

    try
    {
        // Write the envelope into the samples as one undoable edit, then drop it.
        const auto rendered = applyEnvelope (*doc->data, doc->envelope);
        const auto n = doc->getNumSamples();
        applyEdit (*doc, "Apply Volume Envelope", 0, n, rendered->buffer, doc->cursor, doc->selStart, doc->selEnd, true);
        auto& step = const_cast<EditStep&> (doc->history.nextUndo());
        step.envelopeAfter = {};
        doc->envelope = {};
        envelopeStateChanged (*doc);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to apply the volume envelope.");
    }
}
} // namespace pointwave
