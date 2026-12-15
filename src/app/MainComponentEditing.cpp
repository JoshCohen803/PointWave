// MainComponent: editing, undo/redo, saving and unsaved-changes prompts.
//
// Every edit replaces a range of samples with new ones (edit::replaceRange), producing a
// new immutable AudioData. The old one is handed to the playback engine's retire list,
// so the audio thread never sees a buffer change under it.

#include "app/MainComponent.h"
#include "edit/EditOps.h"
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
    return hasReadyDoc();
}

bool MainComponent::anyUnsaved() const
{
    return std::any_of (docs.begin(), docs.end(), [] (const auto& d) { return d->isReady() && d->isModified(); });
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
        engine.setSource (doc.data);
        waveform.documentChanged();
        updateLoopRegion();
    }

    fileList.refresh();
    commands.commandStatusChanged();
    updateStatus();
    updateLcd();
}

void MainComponent::applyEdit (const juce::String& name, juce::int64 start, juce::int64 removeLength,
                               const juce::AudioBuffer<float>& insert, juce::int64 cursorAfter,
                               juce::int64 selStartAfter, juce::int64 selEndAfter, bool isProcessing)
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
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

        auto newData = edit::replaceRange (*doc->data, start, removeLength, insert);

        doc->history.push (std::move (step));
        doc->processed = doc->processed || isProcessing;
        doc->cursor = cursorAfter;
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
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->history.canUndo())
        return;

    try
    {
        const auto& step = doc->history.nextUndo();
        auto newData = edit::replaceRange (*doc->data, step.start, step.inserted.getNumSamples(), step.removed);
        doc->cursor = step.cursorBefore;
        doc->selStart = step.selStartBefore;
        doc->selEnd = step.selEndBefore;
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
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->history.canRedo())
        return;

    try
    {
        const auto& step = doc->history.nextRedo();
        auto newData = edit::replaceRange (*doc->data, step.start, step.removed.getNumSamples(), step.inserted);
        doc->cursor = step.cursorAfter;
        doc->selStart = step.selStartAfter;
        doc->selEnd = step.selEndAfter;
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
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    copySelection();
    const auto start = doc->selStart;
    applyEdit ("Cut", start, doc->selEnd - start, juce::AudioBuffer<float> (doc->data->numChannels, 0), start, 0, 0, false);
}

void MainComponent::deleteSelection()
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    const auto start = doc->selStart;
    applyEdit ("Delete", start, doc->selEnd - start, juce::AudioBuffer<float> (doc->data->numChannels, 0), start, 0, 0, false);
}

void MainComponent::paste()
{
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
        applyEdit ("Paste", start, remove, audio, start, start, start + length, converted);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to paste.");
    }
}

void MainComponent::trimToSelection()
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady() || ! doc->hasSelection())
        return;

    try
    {
        const auto length = doc->selEnd - doc->selStart;
        auto kept = edit::copyRange (*doc->data, doc->selStart, length);
        applyEdit ("Trim", 0, doc->getNumSamples(), kept, 0, 0, length, false);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to trim.");
    }
}

// --- Processing ----------------------------------------------------------------------

void MainComponent::fadeSelection (bool fadeIn)
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    // Like ocenaudio's effects: the selection, or the whole file without one.
    const auto start = doc->hasSelection() ? doc->selStart : 0;
    const auto length = doc->hasSelection() ? doc->selEnd - doc->selStart : doc->getNumSamples();

    try
    {
        auto audio = edit::copyRange (*doc->data, start, length);
        edit::fade (audio, fadeIn);
        applyEdit (fadeIn ? "Fade In" : "Fade Out", start, length, audio, doc->cursor, doc->selStart, doc->selEnd, true);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to fade.");
    }
}

void MainComponent::showNormalizeDialog()
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto previous = appProperties.getUserSettings()->getDoubleValue ("normalizePeakDb", -1.0);

    dialog = std::make_unique<juce::AlertWindow> ("Normalize",
                                                  juce::String ("Raise or lower the ") + (doc->hasSelection() ? "selection" : "whole file")
                                                      + " so its highest peak reaches this level.",
                                                  juce::MessageBoxIconType::NoIcon, this);
    dialog->addTextEditor ("level", juce::String (previous, 1), "Peak level (dBFS):");
    dialog->addButton ("Normalize", 1, juce::KeyPress (juce::KeyPress::returnKey));
    dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<MainComponent> safeThis (this);
    dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis] (int result)
    {
        auto* self = safeThis.getComponent();
        if (self != nullptr && self->dialog != nullptr)
            self->dialog->setVisible (false);
        if (self == nullptr || result != 1 || self->dialog == nullptr)
            return;

        const auto text = self->dialog->getTextEditorContents ("level").trim();
        const auto db = juce::jlimit (-60.0f, 0.0f, text.isEmpty() ? -1.0f : text.getFloatValue());
        self->appProperties.getUserSettings()->setValue ("normalizePeakDb", (double) db);
        self->normalize (db);
    }), false);
}

void MainComponent::normalize (float targetDb)
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    const auto start = doc->hasSelection() ? doc->selStart : 0;
    const auto length = doc->hasSelection() ? doc->selEnd - doc->selStart : doc->getNumSamples();

    try
    {
        auto audio = edit::copyRange (*doc->data, start, length);
        const auto currentPeak = edit::peak (audio);
        if (currentPeak <= 0.0f)
        {
            showEditError ("There's nothing to normalize: the audio is silent.");
            return;
        }

        audio.applyGain (std::pow (10.0f, targetDb / 20.0f) / currentPeak);
        applyEdit ("Normalize", start, length, audio, doc->cursor, doc->selStart, doc->selEnd, true);
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory to normalize.");
    }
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
    if (doc->isCompressed || ! canSaveTo (doc->file))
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
    const auto stateId = doc->history.currentId();
    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* cancelFlag = &shuttingDown;

    updateStatus();
    fileList.refresh();

    loader.addJob ([doc, data, target, options, stateId, safeThis, cancelFlag, onDone]
    {
        const auto error = saveAudioFile (*data, target, options, doc->saveProgress,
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
    if (index == active)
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
} // namespace pointwave
