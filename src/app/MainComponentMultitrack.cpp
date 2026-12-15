#include "app/MainComponent.h"
#include "app/CommandIDs.h"
#include "edit/EditOps.h"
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

    toolbar.waveformMode.onClick = [this] { setMultitrackMode (false); };
    toolbar.multitrackMode.onClick = [this] { setMultitrackMode (true); };
}

void MainComponent::setMultitrackMode (bool on)
{
    if (on != multitrack)
    {
        stopPreview();
        if (engine.isPlaying())
            stopPlayback();

        multitrack = on;

        if (on)
        {
            engine.setMix (makeMixSnapshot (session));
            multitrackView.sessionChanged();
        }
        else
        {
            engine.setMix (nullptr);
            auto* doc = activeDoc();
            engine.setSource (doc != nullptr ? doc->data : nullptr);
        }

        waveform.setVisible (! on);
        multitrackView.setVisible (on);
        meter.reset();
        resized();
    }

    toolbar.waveformMode.setToggleState (! multitrack, juce::dontSendNotification);
    toolbar.multitrackMode.setToggleState (multitrack, juce::dontSendNotification);
    toolbar.spectrogram.setEnabled (! multitrack);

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
}

void MainComponent::undoSession()
{
    if (sessionUndo.empty())
        return;

    sessionRedo.push_back ({ session, sessionUndo.back().name });
    session = std::move (sessionUndo.back().state);
    sessionUndo.pop_back();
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
    multitrackView.sessionChanged();
    sessionEdited();
}

void MainComponent::sessionEdited()
{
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

    updateLoopRegion();
    commands.commandStatusChanged();
    updateLcd();
    updateStatus();
}

void MainComponent::addClip (const AudioDocument& doc, int track, double start)
{
    if (! doc.isReady())
        return;
    addClip (doc.data, doc.file.getFileNameWithoutExtension(), track, start);
}

void MainComponent::addClip (std::shared_ptr<const AudioData> data, const juce::String& name, int track, double start)
{
    if (data == nullptr || data->numSamples <= 0)
        return;

    pushSessionUndo ("Add Clip");

    if (session.sampleRate <= 0.0 || ! session.hasClips())
        session.sampleRate = data->sampleRate;

    if (! juce::isPositiveAndBelow (track, (int) session.tracks.size()))
    {
        Track t;
        t.name = name;
        session.tracks.push_back (std::move (t));
        track = (int) session.tracks.size() - 1;
    }

    Clip clip;
    clip.data = std::move (data);
    clip.name = name;
    clip.start = juce::jmax (0.0, start);

    auto& clips = session.tracks[(size_t) track].clips;
    clips.push_back (clip);
    std::stable_sort (clips.begin(), clips.end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
    int index = 0;
    for (int c = 0; c < (int) clips.size(); ++c)
        if (clips[(size_t) c].data == clip.data && clips[(size_t) c].start == clip.start)
            index = c;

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
                addClip (*pendingDoc, pending.track, pending.start);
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

    auto name = doc->file.getFileNameWithoutExtension();
    std::shared_ptr<const AudioData> data = doc->data;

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
            name << " (part)";
        }
        catch (const std::bad_alloc&)
        {
            showEditError ("There isn't enough memory to copy the selection.");
            return;
        }
    }

    const auto at = multitrackView.getCursor();
    setMultitrackMode (true);
    addClip (std::move (data), name, -1, at);
}

void MainComponent::deleteSelectedClip()
{
    if (! multitrackView.hasSelectedClip())
        return;

    const auto ref = multitrackView.getSelectedClip();
    pushSessionUndo ("Delete Clip");
    auto& clips = session.tracks[(size_t) ref.track].clips;
    clips.erase (clips.begin() + ref.clip);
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
    sections.add (engine.isPlaying() ? (loopOn ? "Playing mix (loop)" : "Playing mix") : "Multitrack");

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
} // namespace pointwave
