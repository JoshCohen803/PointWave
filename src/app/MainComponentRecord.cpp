// MainComponent: recording. In Waveform view a take goes into the open file: inserted at the cursor,
// or over the selection (punch-in); with no file open (or Record to New File) it is a new file.
// In Multitrack every armed track records its own input (the selected track, just for this take,
// if none are) while the other tracks play, and each take lands on its track where it started.
// There is no monitoring: the input is never played back.

#include "app/MainComponent.h"
#include "ui/RecordingSettingsPage.h"
#include "edit/EditOps.h"

namespace pointwave
{
void MainComponent::toggleRecording()
{
    if (recorder.isRecording())
        stopRecording();
    else
        startRecording();
}

void MainComponent::startRecording (bool toNewFile)
{
    if (recorder.isRecording() || rendering)
        return;
    if (playingOther())
        stopPlayback();

    auto* props = appProperties.getUserSettings();
    const auto deviceError = recorder.open (props->getValue ("recordDevice"));
    if (deviceError.isNotEmpty())
    {
        showEditError ("Couldn't open the recording input.\n\n" + deviceError
                       + "\n\nChoose the input in Settings > Recording.");
        return;
    }

    const int channels = recorder.getInputChannelNames().size();
    multitrackView.inputChannels = channels;
    auto fits = [channels] (RecordInput in) { return in.first + in.count <= channels; };
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");

    std::vector<Recorder::TakeSpec> specs;
    activeTakes.clear();

    autoArmedTrack = -1;
    if (multitrack)
    {
        // Record onto the armed tracks; with none armed, onto the selected track (or a new one).
        // That track is armed only for this take, so the next take follows the selection again.
        if (std::none_of (session.tracks.begin(), session.tracks.end(), [] (const Track& t) { return t.armed; }))
        {
            int t = multitrackView.getSelectedTrack();
            if (t < 0 || t >= (int) session.tracks.size())
            {
                pushSessionUndo ("Add Track for Recording");
                Track track;
                track.name = session.newTrackName();
                session.tracks.push_back (track);
                t = (int) session.tracks.size() - 1;
                sessionEdited();
            }
            session.tracks[(size_t) t].armed = true;
            autoArmedTrack = t;
            multitrackView.sessionChanged();
        }

        const auto folder = sessionFile != juce::File()
                                ? sessionFile.getSiblingFile (sessionFile.getFileNameWithoutExtension() + " Audio")
                                : RecordingSettingsPage::recordingsFolder (*props);
        for (int i = 0; i < (int) session.tracks.size(); ++i)
        {
            const auto& track = session.tracks[(size_t) i];
            if (! track.armed)
                continue;
            if (! fits (track.input))
            {
                recorder.close();
                showEditError ("Track \"" + track.name + "\" records " + track.input.describe() + ", but "
                               + recorder.getDeviceName() + " has " + juce::String (channels) + " input"
                               + (channels == 1 ? "" : "s") + ".\n\nRight-click the track's R button to choose another input.");
                return;
            }
            const auto file = folder.getNonexistentChildFile (juce::File::createLegalFileName (track.name) + " " + stamp, ".wav");
            specs.push_back ({ file, track.input.first, track.input.count });
            activeTakes.push_back ({ i, file });
        }
    }
    else
    {
        auto input = RecordInput::fromString (props->getValue ("recordInput", "1"));
        if (! fits (input))
            input = { 0, juce::jmin (channels, input.count) };
        // Into the open file: with a selection, punch in (the take replaces the selection);
        // without one, the take is inserted at the cursor (like ocenaudio). Record to New File,
        // or no file open, makes a new file.
        punchInsert = false;
        if (! toNewFile && canEdit())
        {
            punchDoc = docs[(size_t) active];
            punchInsert = ! punchDoc->hasSelection();
            if (punchInsert)
                punchStart = punchEnd = punchDoc->cursor;
        }
        const auto file = RecordingSettingsPage::recordingsFolder (*props).getNonexistentChildFile (
            punchDoc == nullptr ? "Recording " + stamp
                                : juce::String (punchInsert ? "Take " : "Punch-in ") + punchDoc->file.getFileNameWithoutExtension() + " " + stamp,
            ".wav");
        specs.push_back ({ file, input.first, input.count });
        activeTakes.push_back ({ -1, file });
    }

    if (const auto error = recorder.start (specs); error.isNotEmpty())
    {
        recorder.close();
        activeTakes.clear();
        punchDoc = nullptr;
        punchInsert = false;
        if (autoArmedTrack >= 0 && autoArmedTrack < (int) session.tracks.size())
            session.tracks[(size_t) autoArmedTrack].armed = false;
        autoArmedTrack = -1;
        multitrackView.sessionChanged();
        showEditError ("Couldn't start recording.\n\n" + error);
        return;
    }

    // In multitrack the other tracks play along (from the cursor).
    recordStartSeconds = multitrack ? multitrackView.getCursor() : 0.0;
    recordStartKnown = false;
    if (multitrack)
    {
        stopPlayback();
        if (session.hasClips() && multitrackView.getCursor() < session.lengthSeconds())
            startMultitrackPlayback();
    }
    else if (punchDoc != nullptr && ! punchInsert)
    {
        // Play from 2 seconds before the selection so you can come in on time; the waveform
        // stays in view and recording stops by itself at the end of the selection.
        stopPlayback();
        punchStart = punchDoc->selStart;
        punchEnd = punchDoc->selEnd;
        punchTakeStart = -1.0;
        const auto preroll = (juce::int64) (2.0 * punchDoc->getSampleRate());
        playEnd = punchDoc->getNumSamples();
        engine.setLoop (false, 0, 0);
        engine.play (juce::jmax<juce::int64> (0, punchStart - preroll), playEnd);
    }
    else
    {
        stopPlayback();
        if (punchDoc != nullptr)
            recordingPanel.setTarget (specs.front().file,
                                      "Recording into " + punchDoc->file.getFileName() + " at "
                                          + formatTimeShort ((double) punchDoc->cursor / punchDoc->getSampleRate(), 1),
                                      "Press R, Space or the Record button to stop. The take goes in at the cursor (Undo takes it out).");
        else
            recordingPanel.setTarget (specs.front().file, {},
                                      "Press R, Space or the Record button to stop. The take opens as a new file.");
        recordingPanel.setVisible (true);
        recordingPanel.toFront (false);
        resized();
    }

    toolbar.setRecording (true);
    meter.reset();
    commands.commandStatusChanged();
    updateStatus();
    updateViewButtons();
}

void MainComponent::stopRecording()
{
    if (! recorder.isRecording())
        return;

    const juce::ScopedValueSetter<bool> stopping (stoppingRecording, true);
    updateRecording();   // settle the start time
    const bool overflowed = recorder.hadOverflow();
    const auto results = recorder.stop();
    recorder.close();
    if (multitrack || (punchDoc != nullptr && ! punchInsert))
        stopPlayback();

    // A track armed only for this take is disarmed (before the take goes in, so undoing the
    // take doesn't arm it again).
    if (autoArmedTrack >= 0 && autoArmedTrack < (int) session.tracks.size())
        session.tracks[(size_t) autoArmedTrack].armed = false;
    autoArmedTrack = -1;
    multitrackView.sessionChanged();

    toolbar.setRecording (false);
    recordingPanel.setVisible (false);
    multitrackView.setLiveTakes ({});

    for (size_t i = 0; i < results.size() && i < activeTakes.size(); ++i)
    {
        const auto& result = results[i];
        if (result.numSamples == 0)
        {
            result.file.deleteFile();
            continue;
        }

        if (activeTakes[i].track < 0)
        {
            if (punchDoc != nullptr)
            {
                applyPunchIn (*punchDoc, result.file);
                continue;
            }
            openFiles ({ result.file }, true);
            continue;
        }

        // Onto its track, where it started.
        const int track = activeTakes[i].track;
        for (auto& doc : openFiles ({ result.file }, false))
        {
            if (doc->isReady())
                addClip (*doc, track, recordStartSeconds, true);
            else if (doc->loading)
                pendingClips.push_back ({ doc, track, recordStartSeconds, true });
        }
    }
    activeTakes.clear();
    punchDoc = nullptr;
    punchInsert = false;
    updateLoopRegion();

    meter.reset();
    commands.commandStatusChanged();
    updateStatus();
    updateViewButtons();

    if (overflowed)
        showEditError ("The disk couldn't keep up while recording, so some audio was lost. "
                       "Try recording to a faster drive (Settings > Recording).");
}

// Puts a punch-in take in place of the selection it was recorded over, as one undoable edit.
// The take started during the pre-roll, so the part before the selection is dropped; it is
// converted to the file's rate and channels (a mono input goes to every channel).
void MainComponent::applyPunchIn (AudioDocument& doc, const juce::File& take)
{
    if (! doc.isReady())
        return;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (take.createInputStream().release(), true));
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        showEditError ("Couldn't read the punch-in take (" + take.getFullPathName() + ").");
        return;
    }

    try
    {
        juce::AudioBuffer<float> recorded ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&recorded, 0, recorded.getNumSamples(), 0, true, true);
        const auto conformed = edit::conform (recorded, reader->sampleRate, doc.data->numChannels, doc.getSampleRate());

        if (punchInsert)
        {
            // Into the file at the cursor; the take is selected so it can be heard or removed at once.
            const auto at = juce::jlimit<juce::int64> (0, doc.getNumSamples(), punchStart);
            const auto length = (juce::int64) conformed.getNumSamples();
            applyEdit (doc, "Record", at, 0, conformed, at, at, at + length, true);
            waveform.repaint();
            return;
        }

        // Where the take's first sample falls in the file (the pre-roll start if the timing is unknown).
        const auto preroll = (juce::int64) (2.0 * doc.getSampleRate());
        const auto takeStart = punchTakeStart >= 0.0 ? (juce::int64) std::llround (punchTakeStart)
                                                     : juce::jmax<juce::int64> (0, punchStart - preroll);
        const auto insertAt = juce::jmax (punchStart, takeStart);
        const auto skip = insertAt - takeStart;
        const auto length = juce::jmin (punchEnd - insertAt, (juce::int64) conformed.getNumSamples() - skip);
        if (length <= 0)
        {
            showEditError ("The take didn't reach the selection, so nothing was replaced. It is saved as " + take.getFileName() + ".");
            return;
        }

        juce::AudioBuffer<float> insert (conformed.getNumChannels(), (int) length);
        for (int ch = 0; ch < insert.getNumChannels(); ++ch)
            insert.copyFrom (ch, 0, conformed, ch, (int) skip, (int) length);
        applyEdit (doc, "Punch-in Recording", insertAt, length, insert, insertAt, insertAt, insertAt + length, true);
        waveform.repaint();
    }
    catch (const std::bad_alloc&)
    {
        showEditError ("There isn't enough memory for the punch-in take. It is saved as " + take.getFileName() + ".");
    }
}

// Called by the timer while recording: live waveform, start time, input levels.
void MainComponent::updateRecording()
{
    if (! recorder.isRecording())
        return;

    // Line the takes up with what was heard: the session position playing when the first
    // sample was captured (allowing for both devices' latency).
    if (punchDoc != nullptr && ! punchInsert && ! recordStartKnown && recorder.getFirstSampleTimeMs() > 0.0)
    {
        if (engine.isPlaying())
        {
            const auto offsetMs = appProperties.getUserSettings()->getDoubleValue ("recordOffsetMs", 0.0);
            punchTakeStart = engine.positionHeardAt (recorder.getFirstSampleTimeMs() - offsetMs);
        }
        recordStartKnown = true;
    }

    // Punch-in stops by itself once playback has passed the end of the selection.
    if (punchDoc != nullptr && ! punchInsert && ! stoppingRecording
        && (! engine.isPlaying() || engine.positionHeardAt (juce::Time::getMillisecondCounterHiRes()) >= (double) punchEnd))
    {
        stopRecording();
        return;
    }

    if (multitrack && ! recordStartKnown && recorder.getFirstSampleTimeMs() > 0.0)
    {
        if (engine.isPlaying() && engine.hasMix())
        {
            const auto offsetMs = appProperties.getUserSettings()->getDoubleValue ("recordOffsetMs", 0.0);
            const auto heard = engine.positionHeardAt (recorder.getFirstSampleTimeMs() - offsetMs) / sessionRate();
            recordStartSeconds = juce::jmax (0.0, heard);
        }
        recordStartKnown = true;
    }

    if (multitrack)
    {
        std::vector<MultitrackView::LiveTake> live;
        const double secondsPerPeak = (double) Recorder::peakBlock / juce::jmax (1.0, recorder.getSampleRate());
        for (int i = 0; i < (int) activeTakes.size() && i < recorder.getNumTakes(); ++i)
            live.push_back ({ activeTakes[(size_t) i].track, recordStartSeconds, recorder.getRecordedSeconds(), secondsPerPeak,
                              recorder.getPeaks (i), recorder.getNumPeaks() });
        multitrackView.setLiveTakes (std::move (live));
        if (! engine.isPlaying())
            multitrackView.ensureVisible (recordStartSeconds + recorder.getRecordedSeconds());
    }
    else
    {
        recordingPanel.refresh();
    }
}
} // namespace pointwave
