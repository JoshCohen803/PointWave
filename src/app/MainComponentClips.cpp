#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "multitrack/SessionFile.h"
#include "ui/ClipPropertiesDialog.h"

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

void MainComponent::editSelectedClip (const juce::String& actionName, const std::function<void (Clip&)>& change)
{
    auto* clip = selectedClip();
    if (clip == nullptr)
        return;

    const auto ref = multitrackView.getSelectedClip();
    pushSessionUndo (actionName);
    change (*clip);
    const auto changed = *clip;
    auto& track = session.tracks[(size_t) ref.track];
    sortClips (track);
    updateAutoCrossfades (track);
    reselectClip (ref.track, changed);
    sessionEdited();
}

void MainComponent::splitClipsAt (double seconds)
{
    // The selected clip if it's under the cursor; otherwise every clip there.
    std::vector<MultitrackView::ClipRef> targets;
    const auto contains = [seconds] (const Clip& c) { return seconds > c.start && seconds < c.end(); };

    if (auto* clip = selectedClip(); clip != nullptr && contains (*clip))
    {
        targets.push_back (multitrackView.getSelectedClip());
    }
    else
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
    const auto selectedRef = multitrackView.getSelectedClip();
    std::optional<std::pair<int, Clip>> select;
    for (const auto& ref : targets)
    {
        auto& track = session.tracks[(size_t) ref.track];
        if (const int right = splitClip (track, ref.clip, seconds); right >= 0)
        {
            if (ref == selectedRef)
                select = std::pair { ref.track, track.clips[(size_t) right] };
            updateAutoCrossfades (track);
        }
    }

    if (select)
        reselectClip (select->first, select->second);
    else
        multitrackView.sessionChanged();
    sessionEdited();
}

void MainComponent::trimSelectedClipToCursor (bool start)
{
    auto* clip = selectedClip();
    const auto at = multitrackView.getCursor();
    if (clip == nullptr || clip->locked || at <= clip->start || at >= clip->end())
        return;

    editSelectedClip (start ? "Trim Clip Start" : "Trim Clip End", [at, start] (Clip& c)
    {
        if (start)
            trimClipStart (c, at);
        else
            trimClipEnd (c, at);
    });
}

void MainComponent::showClipProperties()
{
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
    auto* clip = selectedClip();
    if (clip == nullptr)
        return;

    auto copy = *clip;
    copy.start = clip->end();
    copy.locked = false;
    copy.fadeInAuto = copy.fadeOutAuto = false;
    addClip (std::move (copy), multitrackView.getSelectedClip().track);
}

void MainComponent::copySelectedClip (bool cut)
{
    auto* clip = selectedClip();
    if (clip == nullptr)
        return;
    clipClipboard = *clip;
    if (cut)
        deleteSelectedClip();
    commands.commandStatusChanged();
}

void MainComponent::pasteClip()
{
    if (! clipClipboard)
        return;
    auto clip = *clipClipboard;
    clip.start = multitrackView.getCursor();
    clip.locked = false;
    clip.fadeInAuto = clip.fadeOutAuto = false;
    const int track = multitrackView.hasSelectedClip() ? multitrackView.getSelectedClip().track : multitrackView.getSelectedTrack();
    addClip (std::move (clip), track);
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
        menu.addItem (resetVolume, "Reset Volume to 0 dB", std::abs (clip.gainDb) > 0.0f);
        menu.addItem (removeFades, "Remove Fades", clip.fadeIn > 0.0 || clip.fadeOut > 0.0);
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
            case resetVolume: self->editSelectedClip ("Reset Clip Volume", [] (Clip& c) { c.gainDb = 0.0f; }); break;
            case removeFades:
                self->editSelectedClip ("Remove Fades", [] (Clip& c)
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
            editSelectedClip ("Nudge Clip", [amount] (Clip& c) { c.start = juce::jmax (0.0, c.start + amount); });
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
