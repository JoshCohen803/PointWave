#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "edit/EditOps.h"
#include "multitrack/SessionFile.h"
#include "util/TimeFormat.h"

// Multitrack mode: the session, its undo history, transport and mixdown.
namespace pointwave
{
namespace
{
constexpr size_t maxSessionUndo = 200;
}

double MainComponent::sessionRate() const
{
    return session.sampleRate > 0.0 ? session.sampleRate : 44100.0;
}

void MainComponent::setupMultitrack()
{
    addChildComponent (multitrackView);
    addChildComponent (projectTabs);
    projectTabs.onSelect = [this] (int i) { switchProject (i); };
    projectTabs.onClose = [this] (int i) { closeProject (i); };
    projectTabs.onAdd = [this] { addProject(); };
    refreshProjectTabs();

    multitrackView.onCursorSet = [this] (double seconds)
    {
        if (multitrack && engine.isPlaying())
        {
            // Clicking while playing jumps playback there, as in the waveform view.
            playEnd = session.lengthInSamples();
            updateLoopRegion();
            engine.play ((juce::int64) (seconds * sessionRate()), playEnd);
        }
        updateLcd();
    };
    multitrackView.onBeginEdit = [this] (const juce::String& name) { pushSessionUndo (name); };
    multitrackView.onEdited = [this] { sessionEdited(); };
    multitrackView.onSelectionChanged = [this] { commands.commandStatusChanged(); };

    multitrackView.onDocDropped = [this] (int docIndex, int track, double start)
    {
        if (! juce::isPositiveAndBelow (docIndex, (int) docs.size()))
            return;
        auto doc = docs[(size_t) docIndex];
        if (doc->isReady())
            addClip (*doc, track, start);
        else if (doc->loading)
            pendingClips.push_back ({ doc, track, start });
    };

    multitrackView.onFilesDropped = [this] (const juce::StringArray& files, int track, double start)
    {
        juce::Array<juce::File> list;
        for (const auto& f : files)
            list.add (juce::File (f));

        // The first file goes where it was dropped; any others each get a new track.
        int target = track;
        for (auto& doc : openFiles (list, false))
        {
            if (doc->isReady())
                addClip (*doc, target, start);
            else if (doc->loading)
                pendingClips.push_back ({ doc, target, start });
            target = -1;
        }
    };

    multitrackView.canOpenFiles = [this] (const juce::StringArray& files) { return isInterestedInFileDrag (files); };
    multitrackView.onContextMenu = [this] (MultitrackView::ClipRef clip, double seconds) { showClipMenu (clip, seconds); };
    multitrackView.onClipDoubleClicked = [this] (MultitrackView::ClipRef) { showClipProperties(); };
    multitrackView.setTrackHeight (appProperties.getUserSettings()->getIntValue ("trackHeight", MultitrackView::defaultTrackHeight));
    multitrackView.onTrackHeightChanged = [this] (int h)
    {
        appProperties.getUserSettings()->setValue ("trackHeight", h);
        commands.commandStatusChanged();
    };

}

void MainComponent::setMultitrackMode (bool on)
{
    if (on != multitrack)
    {
        stopPreview();
        if (engine.isPlaying())
            stopPlayback();

        multitrack = on;
        markerPanel.refresh();

        if (on)
        {
            engine.setMix (makeMixSnapshot (session));
            multitrackView.sessionChanged();
        }
        else
        {
            engine.setMix (nullptr);
            auto* doc = activeDoc();
            engine.setSource (doc != nullptr ? doc->data : nullptr, envelopeOf (doc));
        }

        waveform.setVisible (! on);
        multitrackView.setVisible (on);
        projectTabs.setVisible (on);
        meter.reset();
        resized();
    }

    updateViewButtons();

    updateLoopRegion();
    commands.commandStatusChanged();
    updateStatus();
    updateLcd();
}

void MainComponent::pushSessionUndo (const juce::String& name)
{
    sessionUndo.push_back ({ session, name });
    if (sessionUndo.size() > maxSessionUndo)
        sessionUndo.erase (sessionUndo.begin());
    sessionRedo.clear();
    sessionDiscardConfirmed = false;
    ++sessionVersion;
}

void MainComponent::undoSession()
{
    if (sessionUndo.empty())
        return;

    sessionRedo.push_back ({ session, sessionUndo.back().name });
    session = std::move (sessionUndo.back().state);
    sessionUndo.pop_back();
    ++sessionVersion;
    multitrackView.sessionChanged();
    sessionEdited();
}

void MainComponent::redoSession()
{
    if (sessionRedo.empty())
        return;

    sessionUndo.push_back ({ session, sessionRedo.back().name });
    session = std::move (sessionRedo.back().state);
    sessionRedo.pop_back();
    ++sessionVersion;
    multitrackView.sessionChanged();
    sessionEdited();
}

void MainComponent::sessionEdited()
{
    markerPanel.refresh();
    if (multitrack)
    {
        // A new snapshot for the audio thread; playback carries on with it.
        engine.setMix (makeMixSnapshot (session));
        if (engine.isPlaying() && ! loopOn)
        {
            playEnd = session.lengthInSamples();
            engine.setPlayEnd (playEnd);
        }
    }

    refreshProjectTabs();
    updateLoopRegion();
    commands.commandStatusChanged();
    updateLcd();
    updateStatus();
}

void MainComponent::addClip (const AudioDocument& doc, int track, double start, bool replaceUnder)
{
    if (! doc.isReady())
        return;

    Clip clip;
    clip.data = doc.data;
    clip.name = doc.file.getFileNameWithoutExtension();
    clip.start = start;
    if (! doc.untitled && ! doc.isModified() && doc.file.existsAsFile())
    {
        // Same audio as on disk: a saved session can refer to the file.
        clip.file = doc.file;
        clip.fileTime = doc.file.getLastModificationTime();
    }
    addClip (std::move (clip), track, replaceUnder);
}

void MainComponent::addClip (Clip clip, int track, bool replaceUnder)
{
    if (clip.data == nullptr || clip.data->numSamples <= 0)
        return;

    pushSessionUndo (replaceUnder ? "Record" : "Add Clip");

    if (session.sampleRate <= 0.0 || ! session.hasClips())
        session.sampleRate = clip.data->sampleRate;

    // A new project's lone empty track takes the first clip (and its name).
    if (track < 0 && session.tracks.size() == 1 && session.tracks[0].clips.empty() && ! session.hasClips())
    {
        track = 0;
        session.tracks[0].name = clip.name;
    }

    if (! juce::isPositiveAndBelow (track, (int) session.tracks.size()))
    {
        Track t;
        t.name = clip.name;
        session.tracks.push_back (std::move (t));
        track = (int) session.tracks.size() - 1;
    }

    clip.start = juce::jmax (0.0, clip.start);
    clip.renewId(); // a copy (paste, duplicate) must not share its original's id

    auto& t = session.tracks[(size_t) track];
    if (replaceUnder)
        clearRange (t, clip.start, clip.end());
    t.clips.push_back (clip);
    sortClips (t);
    updateAutoCrossfades (t);
    const int index = juce::jmax (0, findClip (t, clip));

    multitrackView.sessionChanged();
    multitrackView.selectClip ({ track, index });
    sessionEdited();
}

void MainComponent::addPendingClips (const std::shared_ptr<AudioDocument>& doc)
{
    for (auto it = pendingClips.begin(); it != pendingClips.end();)
    {
        auto pendingDoc = it->doc.lock();
        if (pendingDoc == nullptr || pendingDoc == doc)
        {
            const auto pending = *it;
            it = pendingClips.erase (it);
            if (pendingDoc != nullptr && pendingDoc->isReady())
                addClip (*pendingDoc, pending.track, pending.start, pending.replaceUnder);
        }
        else
        {
            ++it;
        }
    }
}

void MainComponent::sendToMultitrack()
{
    auto* doc = activeDoc();
    if (doc == nullptr || ! doc->isReady())
        return;

    Clip clip;
    clip.name = doc->file.getFileNameWithoutExtension();
    clip.data = doc->data;
    if (! doc->untitled && ! doc->isModified() && doc->file.existsAsFile())
    {
        clip.file = doc->file;
        clip.fileTime = doc->file.getLastModificationTime();
    }
    auto& name = clip.name;
    auto& data = clip.data;

    if (doc->hasSelection())
    {
        // Just the selection.
        try
        {
            auto part = std::make_shared<AudioData>();
            part->sampleRate = doc->data->sampleRate;
            part->numChannels = doc->data->numChannels;
            part->numSamples = doc->selEnd - doc->selStart;
            part->buffer = edit::copyRange (*doc->data, doc->selStart, part->numSamples);
            part->buildPeaks();
            data = std::move (part);
            clip.fileOffset = doc->selStart;
            name << " (part)";
        }
        catch (const std::bad_alloc&)
        {
            showEditError ("There isn't enough memory to copy the selection.");
            return;
        }
    }

    clip.start = multitrackView.getCursor();
    setMultitrackMode (true);
    addClip (std::move (clip), -1);
}

void MainComponent::deleteSelectedClip()
{
    // With a time range: just that part (of the selected clips, or of every unlocked clip).
    if (multitrackView.hasTimeRange())
    {
        clearTimeRangeOfClips ("Delete Range");
        return;
    }
    if (! multitrackView.hasSelectedClip())
        return;

    pushSessionUndo (clipAction ("Delete"));
    for (auto& track : session.tracks)
    {
        const auto before = track.clips.size();
        track.clips.erase (std::remove_if (track.clips.begin(), track.clips.end(),
                                           [this] (const Clip& c) { return multitrackView.isClipSelected (c); }),
                           track.clips.end());
        if (track.clips.size() != before)
            updateAutoCrossfades (track);
    }
    multitrackView.selectClip ({});
    multitrackView.sessionChanged();
    sessionEdited();
}

void MainComponent::exportMixdown()
{
    if (! session.hasClips())
        return;

    if (engine.isPlaying())
        stopPlayback();

    std::shared_ptr<AudioData> mixdown;
    {
        juce::MouseCursor::showWaitCursor();
        const juce::ScopeGuard hideWait { [] { juce::MouseCursor::hideWaitCursor(); } };
        try
        {
            mixdown = renderMixdown (session);
        }
        catch (const std::bad_alloc&)
        {
            showEditError ("There isn't enough memory to mix down this session.");
            return;
        }
    }

    // A new, untitled file in Opened Files; saving it asks for a name.
    const auto folder = juce::File (appProperties.getUserSettings()->getValue ("lastFolder",
                                        juce::File::getSpecialLocation (juce::File::userMusicDirectory).getFullPathName()));
    juce::File file;
    for (int n = 1;; ++n)
    {
        file = folder.getChildFile ("Mixdown " + juce::String (n) + ".wav");
        if (! file.exists() && std::none_of (docs.begin(), docs.end(), [&] (const auto& d) { return d->file == file; }))
            break;
    }

    auto doc = std::make_shared<AudioDocument> (file);
    doc->loading = false;
    doc->untitled = true;
    doc->data = std::move (mixdown);
    doc->formatName = "WAV";
    doc->bitsPerSample = 24;
    doc->processed = true;
    docs.push_back (doc);
    startLoudnessAnalysis (doc);

    fileList.refresh();
    setActive ((int) docs.size() - 1); // leaves multitrack mode and shows the mixdown
}

// --- Transport in multitrack mode ----------------------------------------------------

void MainComponent::startMultitrackPlayback()
{
    if (! session.hasClips())
        return;

    const auto n = session.lengthInSamples();
    auto from = (juce::int64) (multitrackView.getCursor() * sessionRate());
    if (from >= n)
    {
        from = 0;
        multitrackView.setCursor (0.0);
    }

    playEnd = n;
    engine.setMix (makeMixSnapshot (session));
    updateLoopRegion();
    engine.play (from, playEnd);
    multitrackView.setPlayhead ((double) from / sessionRate());
    updateStatus();
}

void MainComponent::multitrackGoTo (double seconds)
{
    seconds = juce::jlimit (0.0, session.lengthSeconds(), seconds);
    multitrackView.setCursor (seconds);
    multitrackView.ensureVisible (seconds);

    if (engine.isPlaying())
    {
        playEnd = session.lengthInSamples();
        updateLoopRegion();
        engine.play ((juce::int64) (seconds * sessionRate()), playEnd);
    }
    updateLcd();
}

void MainComponent::updateMultitrackLcd()
{
    const auto rate = sessionRate();
    const auto length = session.lengthSeconds();

    if (engine.isPlaying())
    {
        const auto pos = juce::jmin ((double) engine.getPosition() / rate, length);
        const auto end = loopOn ? length : (double) playEnd / rate;
        toolbar.lcd.setTimes (pos, juce::jmax (0.0, end - pos), -1.0);
    }
    else
    {
        const auto at = multitrackView.getCursor();
        toolbar.lcd.setTimes (at, juce::jmax (0.0, length - at), -1.0);
    }
}

void MainComponent::updateMultitrackStatus (juce::StringArray& sections)
{
    sections.add (engine.isPlaying() ? (loopOn ? "Playing mix (loop)" : "Playing mix") : juce::String ("Multitrack"));
    if (sessionFile != juce::File())
        sections.add (sessionFile.getFileNameWithoutExtension() + (isSessionModified() ? " *" : ""));

    const auto trackCount = (int) session.tracks.size();
    sections.add (juce::String (trackCount) + (trackCount == 1 ? " track" : " tracks"));

    if (session.hasClips())
    {
        const auto khz = sessionRate() / 1000.0;
        sections.add (juce::String (khz, khz == std::floor (khz) ? 0 : 1) + " kHz stereo mix");
        sections.add ("Length " + formatTimeShort (session.lengthSeconds(), 3));

        const auto shortTerm = engine.getLiveShortTerm();
        sections.add ("Short-term " + (engine.isPlaying() && shortTerm > LoudnessMeter::silence
                                           ? formatLufs (shortTerm) + " LUFS"
                                           : juce::String::fromUTF8 ("\xe2\x80\x93")));
    }
}

// --- Session files -------------------------------------------------------------------

bool MainComponent::isSessionModified() const
{
    return session.hasClips() && sessionVersion != sessionSavedVersion;
}

void MainComponent::openSession (const juce::File& file, std::function<void()> afterOpen)
{
    // Already open: go to its tab.
    if (afterOpen == nullptr)
    {
        if (sessionFile == file)
        {
            setMultitrackMode (true);
            return;
        }
        for (int i = 0; i < (int) projects.size(); ++i)
            if (i != activeProject && projects[(size_t) i].file == file)
            {
                switchProject (i);
                return;
            }
    }

    juce::Component::SafePointer<MainComponent> safeThis (this);
    auto* cancelFlag = &shuttingDown;
    statusBar.setSections ({ "Opening " + file.getFileName() + "..." });

    loader.addJob ([file, safeThis, cancelFlag, afterOpen]
    {
        auto loaded = std::make_shared<LoadedSession> (loadSessionFile (file, [cancelFlag] { return cancelFlag->load(); }));
        if (cancelFlag->load())
            return;

        juce::MessageManager::callAsync ([file, safeThis, loaded, afterOpen]
        {
            auto* self = safeThis.getComponent();
            if (self == nullptr)
                return;

            if (loaded->error.isNotEmpty())
            {
                self->showEditError (loaded->error);
                self->updateStatus();
                return;
            }

            // A project with clips stays open: this one gets a tab of its own.
            if (self->session.hasClips())
            {
                if (! self->canSwitchProject())
                    return;
                self->addProject();
            }

            if (self->engine.isPlaying())
                self->stopPlayback();

            self->pushSessionUndo ("Open Project");
            self->session = std::move (loaded->session);
            self->sessionFile = file;
            if (afterOpen == nullptr)
                self->addRecentSession (file);
            self->sessionSavedVersion = self->sessionVersion;
            self->appProperties.getUserSettings()->setValue ("lastFolder", file.getParentDirectory().getFullPathName());

            self->multitrackView.selectClip ({});
            self->multitrackView.setCursor (0.0);
            self->setMultitrackMode (true);
            self->multitrackView.sessionChanged();
            self->multitrackView.zoomToFit();
            self->sessionEdited();
            if (afterOpen)
                afterOpen();

            if (! loaded->missing.isEmpty())
                self->showEditError ("Some audio files in " + file.getFileName() + " couldn't be found or read, "
                                     "so their clips were left out:\n\n" + loaded->missing.joinIntoString ("\n"));
        });
    });
}

void MainComponent::saveSession (bool askForName, std::function<void (bool)> onDone)
{
    if (! session.hasClips())
    {
        if (onDone) onDone (false);
        return;
    }

    auto write = [this, onDone] (juce::File target)
    {
        juce::String error;
        {
            juce::MouseCursor::showWaitCursor();
            const juce::ScopeGuard hideWait { [] { juce::MouseCursor::hideWaitCursor(); } };
            error = saveSessionFile (session, target);
        }

        if (error.isNotEmpty())
        {
            showEditError ("Couldn't save the project.\n\n" + error);
            if (onDone) onDone (false);
            return;
        }

        sessionFile = target;
        sessionSavedVersion = sessionVersion;
        addRecentSession (target);
        refreshProjectTabs();
        commands.commandStatusChanged();
        updateStatus();
        refreshUpdateBar();
        if (onDone) onDone (true);
    };

    if (! askForName && sessionFile != juce::File())
    {
        write (sessionFile);
        return;
    }

    const auto lastFolder = appProperties.getUserSettings()->getValue ("lastFolder");
    const auto suggested = sessionFile != juce::File()
                               ? sessionFile
                               : (lastFolder.isNotEmpty() ? juce::File (lastFolder) : juce::File::getSpecialLocation (juce::File::userMusicDirectory))
                                     .getChildFile ("Project" + juce::String (sessionExtension));

    chooser = std::make_unique<juce::FileChooser> ("Save project", suggested, "*" + juce::String (sessionExtension));
    juce::Component::SafePointer<MainComponent> safeThis (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safeThis, write, onDone] (const juce::FileChooser& fc)
    {
        auto target = fc.getResult();
        if (safeThis.getComponent() == nullptr || target == juce::File())
        {
            if (onDone) onDone (false);
            return;
        }
        write (target.withFileExtension (sessionExtension));
    });
}
} // namespace pointwave
