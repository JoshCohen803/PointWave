// MainComponent: recording. In Waveform view a take records to a new file that opens when it
// stops. In Multitrack every armed track records its own input (the selected track is armed if
// none are) while the other tracks play, and each take lands on its track where it started.
// There is no monitoring: the input is never played back.

#include "app/MainComponent.h"
#include "ui/RecordingSettingsPage.h"

namespace pointwave
{
void MainComponent::toggleRecording()
{
    if (recorder.isRecording())
        stopRecording();
    else
        startRecording();
}

void MainComponent::startRecording()
{
    if (recorder.isRecording() || rendering)
        return;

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

    if (multitrack)
    {
        // Record onto the armed tracks; with none armed, arm the selected track (or a new one).
        if (std::none_of (session.tracks.begin(), session.tracks.end(), [] (const Track& t) { return t.armed; }))
        {
            pushSessionUndo ("Arm Track for Recording");
            int t = multitrackView.getSelectedTrack();
            if (t < 0 || t >= (int) session.tracks.size())
            {
                Track track;
                track.name = session.newTrackName();
                session.tracks.push_back (track);
                t = (int) session.tracks.size() - 1;
            }
            session.tracks[(size_t) t].armed = true;
            sessionEdited();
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
        const auto file = RecordingSettingsPage::recordingsFolder (*props).getNonexistentChildFile ("Recording " + stamp, ".wav");
        specs.push_back ({ file, input.first, input.count });
        activeTakes.push_back ({ -1, file });
    }

    if (const auto error = recorder.start (specs); error.isNotEmpty())
    {
        recorder.close();
        activeTakes.clear();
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
    else
    {
        stopPlayback();
        recordingPanel.setFile (specs.front().file);
        recordingPanel.setVisible (true);
        recordingPanel.toFront (false);
        resized();
    }

    toolbar.setRecording (true);
    meter.reset();
    commands.commandStatusChanged();
    updateStatus();
}

void MainComponent::stopRecording()
{
    if (! recorder.isRecording())
        return;

    updateRecording();   // settle the start time
    const bool overflowed = recorder.hadOverflow();
    const auto results = recorder.stop();
    recorder.close();
    if (multitrack)
        stopPlayback();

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

    meter.reset();
    commands.commandStatusChanged();
    updateStatus();

    if (overflowed)
        showEditError ("The disk couldn't keep up while recording, so some audio was lost. "
                       "Try recording to a faster drive (Settings > Recording).");
}

// Called by the timer while recording: live waveform, start time, input levels.
void MainComponent::updateRecording()
{
    if (! recorder.isRecording())
        return;

    // Line the takes up with what was heard: the session position playing when the first
    // sample was captured (allowing for both devices' latency).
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
