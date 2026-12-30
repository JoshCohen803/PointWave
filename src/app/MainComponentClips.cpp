#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "multitrack/SessionFile.h"
#include "ui/ClipPropertiesDialog.h"
#include "ui/MultiClipPropertiesDialog.h"

// Multitrack clip editing (split, trim to cursor, properties, copy and paste...) and projects
// (new, recent).
namespace pointwave
{
Clip* MainComponent::selectedClip()
{
    if (! multitrackView.hasSelectedClip())
        return nullptr;
    const auto ref = multitrackView.getSelectedClip();
    return &session.tracks[(size_t) ref.track].clips[(size_t) ref.clip];
}

void MainComponent::reselectClip (int track, const Clip& clip)
{
    const int index = juce::isPositiveAndBelow (track, (int) session.tracks.size()) ? findClip (session.tracks[(size_t) track], clip) : -1;
    multitrackView.sessionChanged();
    multitrackView.selectClip (index >= 0 ? MultitrackView::ClipRef { track, index } : MultitrackView::ClipRef {});
}

void MainComponent::selectClipsById (const std::vector<std::uint64_t>& ids)
{
    // The last id becomes the main clip.
    std::vector<MultitrackView::ClipRef> refs;
    for (const auto id : ids)
        for (int t = 0; t < (int) session.tracks.size(); ++t)
            for (int c = 0; c < (int) session.tracks[(size_t) t].clips.size(); ++c)
                if (session.tracks[(size_t) t].clips[(size_t) c].id == id)
                    refs.push_back ({ t, c });
    multitrackView.sessionChanged();
    multitrackView.selectClips (refs);
}

juce::String MainComponent::clipAction (const juce::String& verb) const
{
    return verb + (multitrackView.numSelectedClips() > 1 ? " Clips" : " Clip");
}

void MainComponent::editSelectedClip (const juce::String& actionName, const std::function<void (Clip&)>& change)
{
    const auto refs = multitrackView.getSelectedClips();
    if (refs.empty())
        return;

    pushSessionUndo (actionName);
    std::vector<bool> touched (session.tracks.size(), false);
    for (const auto& ref : refs)
    {
        change (session.tracks[(size_t) ref.track].clips[(size_t) ref.clip]);
        touched[(size_t) ref.track] = true;
    }
    for (size_t t = 0; t < touched.size(); ++t)
        if (touched[t])
        {
            sortClips (session.tracks[t]);
            updateAutoCrossfades (session.tracks[t]);
        }
    multitrackView.sessionChanged(); // the selection follows the clips (by id)
    sessionEdited();
}

void MainComponent::splitClipsAt (double seconds)
{
    // The selected clips under the cursor; if none are, every clip there.
    std::vector<MultitrackView::ClipRef> targets;
    const auto contains = [seconds] (const Clip& c) { return seconds > c.start && seconds < c.end(); };

    for (const auto& ref : multitrackView.getSelectedClips())
        if (contains (session.tracks[(size_t) ref.track].clips[(size_t) ref.clip]))
            targets.push_back (ref);

    if (targets.empty())
    {
        for (int t = 0; t < (int) session.tracks.size(); ++t)
            for (int c = 0; c < (int) session.tracks[(size_t) t].clips.size(); ++c)
                if (const auto& other = session.tracks[(size_t) t].clips[(size_t) c]; contains (other) && ! other.locked)
                    targets.push_back ({ t, c });
    }

    if (targets.empty())
        return;

    pushSessionUndo ("Split");
    // Later clips first, so earlier indexes stay valid.
    std::sort (targets.begin(), targets.end(), [] (auto a, auto b) { return a.track != b.track ? a.track > b.track : a.clip > b.clip; });
    std::vector<std::uint64_t> rightParts;
    std::uint64_t mainRight = 0;
    const auto mainRef = multitrackView.getSelectedClip();
    for (const auto& ref : targets)
    {
        auto& track = session.tracks[(size_t) ref.track];
        const bool wasSelected = multitrackView.isClipSelected (track.clips[(size_t) ref.clip]);
        if (const int right = splitClip (track, ref.clip, seconds); right >= 0)
        {
            // The selection moves on to the parts after the cursor.
            if (wasSelected)
            {
                if (ref == mainRef)
                    mainRight = track.clips[(size_t) right].id;
                else
                    rightParts.push_back (track.clips[(size_t) right].id);
            }
            updateAutoCrossfades (track);
        }
    }

    if (mainRight != 0)
        rightParts.push_back (mainRight);
    if (! rightParts.empty())
        selectClipsById (rightParts);
    else
        multitrackView.sessionChanged();
    sessionEdited();
}

void MainComponent::trimSelectedClipToCursor (bool start)
{
    // Every selected clip the cursor is inside.
    const auto at = multitrackView.getCursor();
    bool any = false;
    for (const auto& ref : multitrackView.getSelectedClips())
        if (const auto& c = session.tracks[(size_t) ref.track].clips[(size_t) ref.clip]; ! c.locked && at > c.start && at < c.end())
            any = true;
    if (! any)
        return;

    editSelectedClip (start ? clipAction ("Trim Start of") : clipAction ("Trim End of"), [at, start] (Clip& c)
    {
        if (c.locked || at <= c.start || at >= c.end())
            return;
        if (start)
            trimClipStart (c, at);
        else
            trimClipEnd (c, at);
    });
}

void MainComponent::showClipProperties()
{
    if (multitrackView.numSelectedClips() > 1)
    {
        juce::Component::SafePointer<MainComponent> safeThis (this);
        MultiClipPropertiesDialog::show (multitrackView.numSelectedClips(), this, [safeThis] (const MultiClipPropertiesDialog::Changes& changes)
        {
            if (auto* self = safeThis.getComponent(); self != nullptr && self->multitrackView.hasSelectedClip())
                self->editSelectedClip ("Clip Properties", [changes] (Clip& c) { changes.applyTo (c); });
        });
        return;
    }

    auto* clip = selectedClip();
    if (clip == nullptr)
        return;

    const auto ref = multitrackView.getSelectedClip();
    auto current = std::make_shared<std::pair<int, Clip>> (ref.track, *clip);
    juce::Component::SafePointer<MainComponent> safeThis (this);

    ClipPropertiesDialog::show (*clip, session.tracks[(size_t) ref.track].name, this, [safeThis, current] (const Clip& edited)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr || ! juce::isPositiveAndBelow (current->first, (int) self->session.tracks.size()))
            return false;

        auto& track = self->session.tracks[(size_t) current->first];
        const int index = findClip (track, current->second);
        if (index < 0)
        {
            self->showEditError ("The clip has changed since its properties were opened (an undo or a move). Open them again.");
            return false;
        }

        self->pushSessionUndo ("Clip Properties");
        track.clips[(size_t) index] = edited;
        sortClips (track);
        updateAutoCrossfades (track);
        if (const int now = findClip (track, edited); now >= 0)
            current->second = track.clips[(size_t) now];
        self->reselectClip (current->first, edited);
        self->sessionEdited();
        return true;
    });
}

void MainComponent::duplicateSelectedClip()
{
    const auto refs = multitrackView.getSelectedClips();
    if (refs.empty())
        return;

    // The copies go right after the selection as a whole, each on its own clip's track.
    double first = std::numeric_limits<double>::max(), last = 0.0;
    for (const auto& r : refs)
    {
        const auto& c = session.tracks[(size_t) r.track].clips[(size_t) r.clip];
        first = juce::jmin (first, c.start);
        last = juce::jmax (last, c.end());
    }

    pushSessionUndo (clipAction ("Duplicate"));
    const auto mainId = selectedClip() != nullptr ? selectedClip()->id : 0;
    std::vector<std::uint64_t> copies;
    std::uint64_t mainCopy = 0;
    std::vector<std::pair<int, Clip>> added;
    for (const auto& r : refs)
    {
        auto copy = session.tracks[(size_t) r.track].clips[(size_t) r.clip];
        const bool isMain = copy.id == mainId;
        copy.renewId();
        copy.start += last - first;
        copy.locked = false;
        copy.fadeInAuto = copy.fadeOutAuto = false;
        (isMain ? mainCopy : copies.emplace_back()) = copy.id;
        added.emplace_back (r.track, std::move (copy));
    }
    for (auto& [t, c] : added)
        session.tracks[(size_t) t].clips.push_back (std::move (c));
    for (auto& track : session.tracks)
    {
        sortClips (track);
        updateAutoCrossfades (track);
    }
    if (mainCopy != 0)
        copies.push_back (mainCopy);
    selectClipsById (copies);
    sessionEdited();
}

void MainComponent::copyTimeRange()
{
    // The parts of the clips inside the range: of the selected clips, or of every clip.
    const auto from = multitrackView.getRangeStart(), to = multitrackView.getRangeEnd();
    const bool onlySelected = multitrackView.hasSelectedClip();
    std::vector<ClipboardClip> copied;
    int firstTrack = -1;
    for (int t = 0; t < (int) session.tracks.size(); ++t)
        for (const auto& c : session.tracks[(size_t) t].clips)
        {
            if (c.end() <= from || c.start >= to || (onlySelected && ! multitrackView.isClipSelected (c)))
                continue;
            auto part = c;
            if (part.end() > to)
                trimClipEnd (part, to);
            if (part.start < from)
                trimClipStart (part, from);
            part.start -= from; // relative to the range: a gap at its start is kept
            if (firstTrack < 0)
                firstTrack = t;
            copied.push_back ({ t - firstTrack, std::move (part) });
        }
    if (! copied.empty())
        clipClipboard = std::move (copied);
}

bool MainComponent::clearTimeRangeOfClips (const juce::String& actionName)
{
    // Takes the range out of the selected clips (all of them, locked too, since they were
    // chosen), or with none selected out of every unlocked clip. Clips are cut at the range's
    // edges; nothing after it moves.
    const auto from = multitrackView.getRangeStart(), to = multitrackView.getRangeEnd();
    const bool onlySelected = multitrackView.hasSelectedClip();
    const auto affected = [&] (const Clip& c)
    {
        return c.end() > from && c.start < to && (onlySelected ? multitrackView.isClipSelected (c) : ! c.locked);
    };

    bool any = false;
    for (const auto& track : session.tracks)
        any = any || std::any_of (track.clips.begin(), track.clips.end(), affected);
    if (! any)
        return false;

    pushSessionUndo (actionName);
    for (auto& track : session.tracks)
    {
        Track part;
        for (auto it = track.clips.begin(); it != track.clips.end();)
        {
            if (affected (*it))
            {
                part.clips.push_back (std::move (*it));
                it = track.clips.erase (it);
            }
            else
                ++it;
        }
        if (part.clips.empty())
            continue;
        clearRange (part, from, to);
        for (auto& c : part.clips)
            track.clips.push_back (std::move (c));
        sortClips (track);
        updateAutoCrossfades (track);
    }
    multitrackView.sessionChanged();
    sessionEdited();
    return true;
}

void MainComponent::copySelectedClip (bool cut)
{
    if (multitrackView.hasTimeRange())
    {
        copyTimeRange();
        if (cut)
            clearTimeRangeOfClips ("Cut");
        commands.commandStatusChanged();
        return;
    }

    const auto refs = multitrackView.getSelectedClips();
    if (refs.empty())
        return;

    double first = std::numeric_limits<double>::max();
    for (const auto& r : refs)
        first = juce::jmin (first, session.tracks[(size_t) r.track].clips[(size_t) r.clip].start);

    clipClipboard.clear();
    int firstTrack = refs.front().track;
    for (const auto& r : refs)
        firstTrack = juce::jmin (firstTrack, r.track);
    for (const auto& r : refs)
    {
        auto c = session.tracks[(size_t) r.track].clips[(size_t) r.clip];
        c.start -= first;
        clipClipboard.push_back ({ r.track - firstTrack, std::move (c) });
    }
    if (cut)
        deleteSelectedClip();
    commands.commandStatusChanged();
}

void MainComponent::pasteClip()
{
    if (clipClipboard.empty())
        return;

    // At the cursor; the first track of what was copied goes on the selected track, the
    // others below it as they were (new tracks if there aren't enough).
    const auto at = multitrackView.getCursor();
    int base = multitrackView.hasSelectedClip() ? multitrackView.getSelectedClip().track : multitrackView.getSelectedTrack();
    if (base < 0)
        base = 0;

    pushSessionUndo (clipClipboard.size() > 1 ? "Paste Clips" : "Paste Clip");
    if (session.sampleRate <= 0.0 || ! session.hasClips())
        session.sampleRate = clipClipboard.front().clip.data->sampleRate;

    std::vector<std::uint64_t> pasted;
    for (const auto& item : clipClipboard)
    {
        const int t = base + item.trackOffset;
        while ((int) session.tracks.size() <= t)
        {
            Track track;
            track.name = session.newTrackName();
            session.tracks.push_back (std::move (track));
        }
        auto clip = item.clip;
        clip.renewId();
        clip.start = juce::jmax (0.0, at + clip.start);
        clip.locked = false;
        clip.fadeInAuto = clip.fadeOutAuto = false;
        pasted.push_back (clip.id);
        session.tracks[(size_t) t].clips.push_back (std::move (clip));
    }
    for (auto& track : session.tracks)
    {
        sortClips (track);
        updateAutoCrossfades (track);
    }
    multitrackView.clearTimeRange();
    selectClipsById (pasted);
    sessionEdited();
}

void MainComponent::insertFileAtCursor()
{
    const auto lastFolder = appProperties.getUserSettings()->getValue ("lastFolder");
    chooser = std::make_unique<juce::FileChooser> ("Insert audio file",
                                                   lastFolder.isNotEmpty() ? juce::File (lastFolder) : juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                   (formatManager.getWildcardForAllFormats() + ";" + extraAudioWildcard()));
    juce::Component::SafePointer<MainComponent> safeThis (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                              | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safeThis] (const juce::FileChooser& fc)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr || fc.getResults().isEmpty())
            return;

        const auto start = self->multitrackView.getCursor();
        int target = self->multitrackView.hasSelectedClip() ? self->multitrackView.getSelectedClip().track : self->multitrackView.getSelectedTrack();
        self->setMultitrackMode (true);

        // The first file goes on the selected track; any others each get a new track.
        for (auto& doc : self->openFiles (fc.getResults(), false))
        {
            if (doc->isReady())
                self->addClip (*doc, target, start);
            else if (doc->loading)
                self->pendingClips.push_back ({ doc, target, start });
            target = -1;
        }
    });
}

void MainComponent::showClipMenu (MultitrackView::ClipRef ref, double seconds)
{
    enum { splitHere = 1, resetVolume, removeFades, unlockAll };

    juce::PopupMenu menu;
    if (ref.track >= 0)
    {
        const auto& clip = session.tracks[(size_t) ref.track].clips[(size_t) ref.clip];
        menu.addCommandItem (&commands, CommandIDs::clipProperties);
        menu.addSeparator();
        menu.addCommandItem (&commands, CommandIDs::clipSplit);
        menu.addItem (splitHere, "Split Here", ! clip.locked && seconds > clip.start && seconds < clip.end());
        menu.addCommandItem (&commands, CommandIDs::clipTrimStartToCursor);
        menu.addCommandItem (&commands, CommandIDs::clipTrimEndToCursor);
        menu.addSeparator();
        menu.addCommandItem (&commands, CommandIDs::clipMute);
        menu.addCommandItem (&commands, CommandIDs::clipLock);
        menu.addCommandItem (&commands, CommandIDs::clipNormalize);
        // On every selected clip (the right-clicked one is among them).
        bool anyVolume = false, anyFades = false;
        for (const auto& r : multitrackView.getSelectedClips())
        {
            const auto& c = session.tracks[(size_t) r.track].clips[(size_t) r.clip];
            anyVolume = anyVolume || std::abs (c.gainDb) > 0.0f;
            anyFades = anyFades || c.fadeIn > 0.0 || c.fadeOut > 0.0;
        }
        const int n = multitrackView.numSelectedClips();
        menu.addItem (resetVolume, n > 1 ? "Reset Volume of " + juce::String (n) + " Clips to 0 dB" : juce::String ("Reset Volume to 0 dB"), anyVolume);
        menu.addItem (removeFades, n > 1 ? "Remove Fades from " + juce::String (n) + " Clips" : juce::String ("Remove Fades"), anyFades);
        menu.addCommandItem (&commands, CommandIDs::viewEnvelope);
        menu.addCommandItem (&commands, CommandIDs::clipClearEnvelope);
        menu.addSeparator();
        menu.addCommandItem (&commands, CommandIDs::editCut);
        menu.addCommandItem (&commands, CommandIDs::editCopy);
        menu.addCommandItem (&commands, CommandIDs::clipDuplicate);
        menu.addCommandItem (&commands, CommandIDs::editDelete);
    }
    else
    {
        menu.addCommandItem (&commands, CommandIDs::editPaste);
        menu.addCommandItem (&commands, CommandIDs::clipInsertFile);
        menu.addSeparator();
        menu.addCommandItem (&commands, CommandIDs::clipSplit);
        menu.addCommandItem (&commands, CommandIDs::editSelectAll);
        if (multitrackView.hasTimeRange())
        {
            menu.addSeparator();
            menu.addCommandItem (&commands, CommandIDs::editCut);
            menu.addCommandItem (&commands, CommandIDs::editCopy);
            menu.addCommandItem (&commands, CommandIDs::editDelete);
        }
    }

    juce::Component::SafePointer<MainComponent> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safeThis, seconds] (int result)
    {
        auto* self = safeThis.getComponent();
        if (self == nullptr)
            return;
        switch (result)
        {
            case splitHere:   self->splitClipsAt (seconds); break;
            case resetVolume: self->editSelectedClip (self->clipAction ("Reset Volume of"), [] (Clip& c) { c.gainDb = 0.0f; }); break;
            case removeFades:
                self->editSelectedClip (self->clipAction ("Remove Fades from"), [] (Clip& c)
                {
                    c.fadeIn = c.fadeOut = 0.0;
                    c.fadeInAuto = c.fadeOutAuto = false;
                });
                break;
            default: break;
        }
    });
}

// --- Projects ------------------------------------------------------------------------

void MainComponent::newSession()
{
    // A project with clips stays open in its own tab; the new one gets a tab of its own.
    if (session.hasClips())
    {
        addProject();
        return;
    }
    resetSession();
}

void MainComponent::resetSession()
{
    if (engine.isPlaying() && multitrack)
        stopPlayback();

    session = {};
    Track first;
    first.name = session.newTrackName();
    session.tracks.push_back (std::move (first));
    sessionUndo.clear();
    sessionRedo.clear();
    pendingClips.clear();
    sessionFile = juce::File();
    ++sessionVersion;
    sessionSavedVersion = sessionVersion;
    sessionDiscardConfirmed = false;

    multitrackView.selectClip ({});
    multitrackView.setCursor (0.0);
    setMultitrackMode (true);
    multitrackView.sessionChanged();
    multitrackView.zoomToFit();
    sessionEdited();
}

// --- Project tabs --------------------------------------------------------------------

juce::String MainComponent::projectName() const
{
    return sessionFile != juce::File() ? sessionFile.getFileNameWithoutExtension() : untitledProjectName;
}

void MainComponent::stashProject (ProjectTab& tab)
{
    tab.session = std::move (session);
    tab.undo = std::move (sessionUndo);
    tab.redo = std::move (sessionRedo);
    tab.pending = std::move (pendingClips);
    tab.discardConfirmed = sessionDiscardConfirmed;
    tab.file = sessionFile;
    tab.version = sessionVersion;
    tab.savedVersion = sessionSavedVersion;
    tab.autosaved = autosavedSessionVersion;
    tab.untitledName = untitledProjectName;
    tab.view = multitrackView.getViewState();
    session = {};
    sessionUndo.clear();
    sessionRedo.clear();
    pendingClips.clear();
}

void MainComponent::restoreProject (ProjectTab& tab)
{
    session = std::move (tab.session);
    sessionUndo = std::move (tab.undo);
    sessionRedo = std::move (tab.redo);
    pendingClips = std::move (tab.pending);
    sessionDiscardConfirmed = tab.discardConfirmed;
    sessionFile = tab.file;
    sessionVersion = tab.version;
    sessionSavedVersion = tab.savedVersion;
    autosavedSessionVersion = tab.autosaved;
    untitledProjectName = tab.untitledName;
    const auto view = tab.view;
    tab = {};
    multitrackView.setViewState (view);
}

bool MainComponent::canSwitchProject()
{
    if (recorder.isRecording())
    {
        showEditError ("Stop recording before switching projects.");
        return false;
    }
    if (engine.isPlaying() && multitrack)
        stopPlayback();
    return true;
}

void MainComponent::addProject()
{
    if (! canSwitchProject())
        return;

    stashProject (projects[(size_t) activeProject]);
    ++activeProject;
    projects.insert (projects.begin() + activeProject, ProjectTab {});
    untitledProjectName = "Project " + juce::String (nextUntitledProject++);
    autosavedSessionVersion = -1;
    resetSession();
}

void MainComponent::switchProject (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) projects.size()) || index == activeProject || ! canSwitchProject())
        return;

    stashProject (projects[(size_t) activeProject]);
    activeProject = index;
    restoreProject (projects[(size_t) index]);
    setMultitrackMode (true);

    // Clips still loading when this project was put away can land now.
    const auto ready = docs;
    for (const auto& d : ready)
        if (d->isReady())
            addPendingClips (d);

    sessionEdited();
}

void MainComponent::closeProject (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) projects.size()))
        return;
    if (index != activeProject)
    {
        switchProject (index);
        if (index != activeProject)
            return;
    }

    if (isSessionModified() && ! sessionDiscardConfirmed)
    {
        juce::Component::SafePointer<MainComponent> safeThis (this);
        juce::NativeMessageBox::showForOptionsAsync (
            juce::MessageBoxOptions()
                .withIconType (juce::MessageBoxIconType::WarningIcon)
                .withTitle ("Close Project")
                .withMessage ("Save changes to " + projectName() + " first?")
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
                    self->closeProject (self->activeProject);
                    return;
                }
                self->saveSession (false, [safeThis] (bool saved)
                {
                    if (auto* me = safeThis.getComponent(); me != nullptr && saved)
                        me->closeProject (me->activeProject);
                });
            });
        return;
    }

    if (! canSwitchProject())
        return;

    if (projects.size() == 1)
    {
        // The last project: leave an empty one in its place.
        untitledProjectName = "Project " + juce::String (nextUntitledProject++);
        autosavedSessionVersion = -1;
        resetSession();
        return;
    }

    projects.erase (projects.begin() + activeProject);
    activeProject = juce::jmin (activeProject, (int) projects.size() - 1);
    restoreProject (projects[(size_t) activeProject]);
    setMultitrackMode (true);
    sessionEdited();
}

void MainComponent::refreshProjectTabs()
{
    std::vector<ProjectTabs::Tab> tabs;
    for (int i = 0; i < (int) projects.size(); ++i)
    {
        if (i == activeProject)
        {
            tabs.push_back ({ projectName(), isSessionModified() });
        }
        else
        {
            const auto& p = projects[(size_t) i];
            tabs.push_back ({ p.file != juce::File() ? p.file.getFileNameWithoutExtension() : p.untitledName, p.isModified() });
        }
    }
    projectTabs.setTabs (std::move (tabs), activeProject);
}

void MainComponent::addRecentSession (const juce::File& file)
{
    auto* settings = appProperties.getUserSettings();
    juce::RecentlyOpenedFilesList recent;
    recent.setMaxNumberOfItems (10);
    recent.restoreFromString (settings->getValue ("recentSessions"));
    recent.addFile (file);
    settings->setValue ("recentSessions", recent.toString());
}

void MainComponent::addRecentSessionsMenu (juce::PopupMenu& menu)
{
    juce::RecentlyOpenedFilesList recent;
    recent.setMaxNumberOfItems (10);
    recent.restoreFromString (appProperties.getUserSettings()->getValue ("recentSessions"));
    recent.removeNonExistentFiles();

    juce::PopupMenu sub;
    for (int i = 0; i < recent.getNumFiles(); ++i)
        sub.addItem (recentSessionBase + i, recent.getFile (i).getFileNameWithoutExtension()
                                                + "    " + recent.getFile (i).getParentDirectory().getFullPathName());
    menu.addSubMenu ("Recent Projects", sub, recent.getNumFiles() > 0);
}
} // namespace pointwave

namespace pointwave
{
// Moving around: clip edges, small cursor steps, tracks, nudging, track height.
void MainComponent::navigate (juce::CommandID command, bool bigStep)
{
    const auto now = multitrack && engine.isPlaying() ? (double) engine.getPosition() / sessionRate() : multitrackView.getCursor();

    switch (command)
    {
        case CommandIDs::navNextEdge:
            if (const auto t = multitrackView.nextEdge (now); t >= 0.0)
                multitrackGoTo (t);
            break;

        case CommandIDs::navPreviousEdge:
            // While playing, a little grace so repeated presses keep stepping back.
            if (const auto t = multitrackView.previousEdge (now - (engine.isPlaying() ? 0.25 : 0.0)); t >= 0.0)
                multitrackGoTo (t);
            else
                multitrackGoTo (0.0);
            break;

        case CommandIDs::navTrackUp:
        case CommandIDs::navTrackDown:
        {
            const int step = command == CommandIDs::navTrackUp ? -1 : 1;
            if (multitrack)
                multitrackView.selectTrack (juce::jmax (0, multitrackView.getSelectedTrack()) + (multitrackView.getSelectedTrack() < 0 ? 0 : step));
            else if (docs.size() > 1)
                setActive ((active + step + (int) docs.size()) % (int) docs.size());
            break;
        }

        case CommandIDs::navCursorLeft:
        case CommandIDs::navCursorRight:
        {
            // 10 pixels at the current zoom, so the step suits what's on screen. Shift: 1 pixel, for fine placement.
            const double pixels = (bigStep ? 1.0 : 10.0) * (command == CommandIDs::navCursorLeft ? -1.0 : 1.0);
            if (multitrack)
            {
                multitrackGoTo (juce::jmax (0.0, now + pixels * multitrackView.getSecondsPerPixel()));
            }
            else if (auto* doc = activeDoc(); doc != nullptr && doc->isReady())
            {
                const auto from = engine.isPlaying() && ! playingOther() ? engine.getPosition() : doc->cursor;
                goTo (from + (juce::int64) std::llround (pixels * doc->samplesPerPixel));
            }
            break;
        }

        case CommandIDs::clipNudgeLeft:
        case CommandIDs::clipNudgeRight:
        {
            auto* clip = selectedClip();
            if (clip == nullptr || clip->locked)
                break;
            const double amount = (bigStep ? 0.1 : 0.01) * (command == CommandIDs::clipNudgeLeft ? -1.0 : 1.0);
            editSelectedClip (clipAction ("Nudge"), [amount] (Clip& c) { if (! c.locked) c.start = juce::jmax (0.0, c.start + amount); });
            break;
        }

        case CommandIDs::viewTallerTracks:  multitrackView.setTrackHeight (multitrackView.getTrackHeight() + 16); break;
        case CommandIDs::viewShorterTracks: multitrackView.setTrackHeight (multitrackView.getTrackHeight() - 16); break;

        case CommandIDs::clipClearEnvelope:
            editSelectedClip ("Clear Volume Points", [] (Clip& c) { c.envelope.points.clear(); });
            break;

        default:
            break;
    }
    commands.commandStatusChanged();
}
} // namespace pointwave
