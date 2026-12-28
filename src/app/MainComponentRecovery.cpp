// MainComponent: autosave and crash recovery.
//
// Every minute, each open file with unsaved changes is written (in the background) to the
// Recovery folder as a 32-bit float WAV with its markers, and the multitrack project is saved
// there too. recovery.xml lists what is there (original paths, envelopes). A lock file marks a
// running PointWave; a clean exit deletes the whole folder. If the lock is still there when
// PointWave starts, it closed unexpectedly, and it offers to bring the work back.

#include "app/MainComponent.h"
#include "audio/AudioWriter.h"
#include "multitrack/SessionFile.h"

namespace pointwave
{
namespace
{
constexpr double autosaveIntervalMs = 60.0 * 1000.0;
const char* const manifestName = "recovery.xml";
const char* const lockName = "running.lock";
const char* const sessionName = "Recovered project.pwsession";
} // namespace

juce::File MainComponent::recoveryFolder()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("PointWave").getChildFile ("Recovery");
}

// At startup: if the last run didn't exit cleanly and left work behind, offer it back.
void MainComponent::startRecovery()
{
    const auto folder = recoveryFolder();
    const auto lock = folder.getChildFile (lockName);
    const auto manifest = juce::XmlDocument::parse (folder.getChildFile (manifestName));
    const bool crashed = lock.existsAsFile();

    if (! crashed || manifest == nullptr || manifest->getNumChildElements() == 0)
    {
        folder.deleteRecursively();
        beginAutosave();
        return;
    }

    juce::StringArray names;
    for (auto* e : manifest->getChildIterator())
    {
        if (e->hasTagName ("File"))
        {
            const juce::File original (e->getStringAttribute ("original"));
            names.add (e->getBoolAttribute ("untitled") ? original.getFileNameWithoutExtension() + " (not saved yet)" : original.getFileName());
        }
        else if (e->hasTagName ("Session"))
        {
            const juce::File original (e->getStringAttribute ("original"));
            names.add (original == juce::File() ? juce::String ("Multitrack project (not saved yet)") : original.getFileName());
        }
    }

    juce::Component::SafePointer<MainComponent> safe (this);
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle ("Recover Unsaved Work")
                                      .withMessage ("PointWave didn't close properly last time. It kept your unsaved changes to:\n\n"
                                                    + names.joinIntoString ("\n")
                                                    + "\n\nRecover them? They open with their changes, ready to save.")
                                      .withButton ("Recover", 1)
                                      .withButton ("Discard", 0)
                                      .withAssociatedComponent (this),
                                  [safe] (int result)
    {
        auto* self = safe.getComponent();
        if (self == nullptr)
            return;
        if (result == 1)
            self->recoverWork();
        else
            recoveryFolder().deleteRecursively();
        self->beginAutosave();
    });
}

void MainComponent::recoverWork()
{
    const auto folder = recoveryFolder();
    const auto manifest = juce::XmlDocument::parse (folder.getChildFile (manifestName));
    if (manifest == nullptr)
        return;

    // Keep the old files apart until the recovered work has been autosaved again.
    const auto previous = folder.getSiblingFile ("Recovery (previous)");
    previous.deleteRecursively();
    if (! folder.moveFileTo (previous))
        return;

    for (auto* e : manifest->getChildIterator())
    {
        if (e->hasTagName ("File"))
        {
            const auto wav = previous.getChildFile (e->getStringAttribute ("id") + ".wav");
            auto opened = openFiles ({ wav }, true);
            if (opened.empty())
                continue;
            RecoveredFile r;
            r.original = juce::File (e->getStringAttribute ("original"));
            r.untitled = e->getBoolAttribute ("untitled");
            r.formatName = e->getStringAttribute ("format", "WAV");
            r.bitsPerSample = e->getIntAttribute ("bits", 24);
            r.cursor = e->getStringAttribute ("cursor").getLargeIntValue();
            if (auto* env = e->getChildByName ("Envelope"))
                for (auto* p : env->getChildIterator())
                    r.envelope.points.push_back ({ p->getStringAttribute ("s").getLargeIntValue(), (float) p->getDoubleAttribute ("g", 1.0) });
            recovering[opened.front().get()] = r;
            if (opened.front()->isReady())
                finishRecoveredFile (*opened.front());
        }
        else if (e->hasTagName ("Session"))
        {
            const juce::File original (e->getStringAttribute ("original"));
            openSession (previous.getChildFile (sessionName), [this, original, previous]
            {
                // The project now belongs where it came from (or is unsaved), with its changes.
                sessionFile = original;
                sessionSavedVersion = sessionVersion - 1;
                // Audio that only existed in PointWave was kept in the Recovery folder: it is in
                // memory now, so let the next save write it next to the project again.
                for (auto& track : session.tracks)
                    for (auto& clip : track.clips)
                        if (clip.file.isAChildOf (previous))
                            clip.file = juce::File();
                updateStatus();
            });
        }
    }
    autosaveNow = true;
}

// Called when a recovered file has loaded: give it back its name, envelope and unsaved state.
void MainComponent::finishRecoveredFile (AudioDocument& doc)
{
    auto it = recovering.find (&doc);
    if (it == recovering.end())
        return;
    const auto r = it->second;
    recovering.erase (it);

    doc.file = r.original;
    doc.untitled = r.untitled;
    doc.formatName = r.formatName;
    doc.bitsPerSample = r.bitsPerSample;
    doc.processed = true;
    doc.envelope = r.envelope;
    doc.cursor = juce::jlimit<juce::int64> (0, doc.getNumSamples(), r.cursor);
    doc.history.markSaved (-1); // differs from every real state: unsaved
    if (activeDoc() == &doc)
    {
        publishEnvelope();
        waveform.repaint();
    }
    fileList.refresh();
    markerPanel.refresh();
    commands.commandStatusChanged();
    updateStatus();
    autosaveNow = true;
}

void MainComponent::beginAutosave()
{
    const auto folder = recoveryFolder();
    folder.createDirectory();
    folder.getChildFile (lockName).replaceWithText (juce::String (juce::Time::getCurrentTime().toMilliseconds()));
    autosaveReady = true;
    lastAutosaveMs = juce::Time::getMillisecondCounterHiRes();
}

// From the timer: once a minute (or straight after a recovery), save what has changed.
void MainComponent::autosaveTick()
{
    if (! autosaveReady || shuttingDown)
        return;
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (! autosaveNow && now - lastAutosaveMs < autosaveIntervalMs)
        return;
    if (! recovering.empty())
        return; // wait until the recovered files have loaded
    autosaveNow = false;
    lastAutosaveMs = now;

    const auto folder = recoveryFolder();
    folder.createDirectory();
    bool manifestChanged = false;

    for (auto& doc : docs)
    {
        if (! doc->isReady() || doc->saving || ! doc->isModified())
            continue;
        const int state = doc->history.currentId();
        if (doc->recoveryId.isNotEmpty() && doc->autosavedState == state)
            continue;
        if (doc->autosaving)
            continue;
        if (doc->recoveryId.isEmpty())
            doc->recoveryId = juce::Uuid().toDashedString();

        doc->autosaving = true;
        const auto data = doc->data;
        const auto target = folder.getChildFile (doc->recoveryId + ".wav");
        SaveOptions options;
        options.bitsPerSample = 32; // float: nothing lost
        options.markers = doc->markers;
        juce::Component::SafePointer<MainComponent> safe (this);
        auto* cancelFlag = &shuttingDown;
        loader.addJob ([doc, data, target, options, state, safe, cancelFlag]
        {
            std::atomic<float> progress { 0.0f };
            const auto error = saveAudioFile (*data, target, options, progress, [cancelFlag] { return cancelFlag->load(); });
            if (cancelFlag->load())
                return;
            juce::MessageManager::callAsync ([doc, state, error, safe]
            {
                doc->autosaving = false;
                if (error.isEmpty())
                    doc->autosavedState = state;
                if (auto* self = safe.getComponent())
                    self->writeRecoveryManifest();
            });
        });
    }

    // The multitrack project (small: its audio files are referred to, not copied).
    if (isSessionModified() && autosavedSessionVersion != sessionVersion)
    {
        auto copy = session; // saving fills in file names for audio that exists only in memory
        const auto sessionTarget = folder.getChildFile (sessionName);
        folder.getChildFile (juce::File (sessionName).getFileNameWithoutExtension() + " Audio").deleteRecursively();
        if (saveSessionFile (copy, sessionTarget).isEmpty())
            autosavedSessionVersion = sessionVersion;
        manifestChanged = true;
    }
    else if (! isSessionModified() && autosavedSessionVersion != -1)
    {
        autosavedSessionVersion = -1;
        manifestChanged = true;
    }

    // Saved or closed files no longer need their recovery copy.
    for (auto& doc : docs)
        if (doc->recoveryId.isNotEmpty() && doc->autosavedState != -1 && ! doc->isModified() && ! doc->autosaving)
        {
            doc->autosavedState = -1;
            manifestChanged = true;
        }

    (void) manifestChanged;
    writeRecoveryManifest(); // also tidies away copies of files that were saved or closed
}

// Lists what the Recovery folder holds, then removes anything it no longer needs.
void MainComponent::writeRecoveryManifest()
{
    const auto folder = recoveryFolder();
    juce::XmlElement root ("PointWaveRecovery");
    juce::StringArray keep { manifestName, lockName };

    for (auto& doc : docs)
    {
        if (doc->recoveryId.isEmpty() || doc->autosavedState == -1 || ! doc->isModified())
            continue;
        const auto wav = doc->recoveryId + ".wav";
        if (! folder.getChildFile (wav).existsAsFile())
            continue;
        keep.add (wav);
        auto* e = root.createNewChildElement ("File");
        e->setAttribute ("id", doc->recoveryId);
        e->setAttribute ("original", doc->file.getFullPathName());
        e->setAttribute ("untitled", doc->untitled);
        e->setAttribute ("format", doc->formatName);
        e->setAttribute ("bits", doc->bitsPerSample);
        e->setAttribute ("cursor", juce::String (doc->cursor));
        if (! doc->envelope.isEmpty())
        {
            auto* env = e->createNewChildElement ("Envelope");
            for (const auto& p : doc->envelope.points)
            {
                auto* point = env->createNewChildElement ("Point");
                point->setAttribute ("s", juce::String (p.sample));
                point->setAttribute ("g", p.gain);
            }
        }
    }
    for (auto& doc : docs)
        if (doc->autosaving)
            keep.add (doc->recoveryId + ".wav");

    if (autosavedSessionVersion != -1 && folder.getChildFile (sessionName).existsAsFile())
    {
        auto* e = root.createNewChildElement ("Session");
        e->setAttribute ("original", sessionFile.getFullPathName());
        keep.add (sessionName);
        keep.add (juce::File (sessionName).getFileNameWithoutExtension() + " Audio");
    }

    root.writeTo (folder.getChildFile (manifestName));

    for (const auto& f : folder.findChildFiles (juce::File::findFilesAndDirectories, false))
        if (! keep.contains (f.getFileName()) && ! f.getFileName().startsWith ("~"))
            f.deleteRecursively();

    // The files kept from before a recovery can go once the recovered work is saved again.
    if (root.getNumChildElements() > 0 || std::none_of (docs.begin(), docs.end(), [] (const auto& d) { return d->isModified(); }))
        folder.getSiblingFile ("Recovery (previous)").deleteRecursively();
}

// A clean exit: nothing to recover.
void MainComponent::endAutosave()
{
    autosaveReady = false;
    recoveryFolder().deleteRecursively();
    recoveryFolder().getSiblingFile ("Recovery (previous)").deleteRecursively();
}
} // namespace pointwave

#include "app/CrashLog.h"

namespace pointwave
{
// Help > Report a Problem: copy what Josh needs to the clipboard (and show the crash reports).
void MainComponent::showReportProblem()
{
    const auto report = crashlog::latestReport();
    juce::String details;
    details << crashlog::systemSummary()
            << "Audio output: " << engine.getOutputDeviceName() << "\n"
            << "Recording input: " << appProperties.getUserSettings()->getValue ("recordDevice", "(not set)") << "\n"
            << "\nRecent actions:\n" << crashlog::recentActions();
    if (const auto log = crashlog::problemLog(); log.existsAsFile())
        details << "\nRecent problems (Problems.log):\n" << log.loadFileAsString().getLastCharacters (6000) << "\n";
    if (report.existsAsFile())
        details << "\nLast crash report (" << report.getFileName() << "):\n" << report.loadFileAsString();

    juce::String message ("Tell Josh what you were doing and what went wrong. ");
    message << (report.existsAsFile() ? "The last crash report is from " + report.getLastModificationTime().toString (true, true, false) + "."
                                      : juce::String ("There are no crash reports."))
            << "\n\nCopy Details puts the version, Windows, devices, recent actions, files that wouldn't open"
            << (report.existsAsFile() ? " and the crash report" : "") << " on the clipboard, ready to paste into an email or message.";

    juce::Component::SafePointer<MainComponent> safe (this);
    juce::NativeMessageBox::showForOptionsAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle ("Report a Problem")
                                      .withMessage (message)
                                      .withButton ("Copy Details", 1)
                                      .withButton ("Show Crash Reports", 2)
                                      .withButton ("Close", 0)
                                      .withAssociatedComponent (this),
                                  [details] (int result)
    {
        if (result == 1)
            juce::SystemClipboard::copyTextToClipboard (details);
        else if (result == 2)
        {
            crashlog::folder().createDirectory();
            crashlog::folder().startAsProcess();
        }
    });
}
} // namespace pointwave
