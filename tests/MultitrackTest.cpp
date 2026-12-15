// Checks on the multitrack mixer: clip timing, gain, pan, mute/solo and resampling.
#include "multitrack/Session.h"
#include "multitrack/SessionFile.h"
#include "audio/AudioWriter.h"
#include <iostream>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << "\n";
    if (! ok)
        ++failures;
}

// A constant (DC) clip: makes the mix easy to predict.
std::shared_ptr<const pointwave::AudioData> constant (double rate, int channels, double seconds, float value)
{
    auto d = std::make_shared<pointwave::AudioData>();
    d->sampleRate = rate;
    d->numChannels = channels;
    d->numSamples = (juce::int64) (rate * seconds);
    d->buffer.setSize (channels, (int) d->numSamples);
    for (int ch = 0; ch < channels; ++ch)
        juce::FloatVectorOperations::fill (d->buffer.getWritePointer (ch), value, (int) d->numSamples);
    d->buildPeaks();
    return d;
}

pointwave::Track track (std::shared_ptr<const pointwave::AudioData> data, double start)
{
    pointwave::Track t;
    t.name = "t";
    pointwave::Clip c;
    c.data = std::move (data);
    c.start = start;
    t.clips.push_back (c);
    return t;
}

bool near (float a, float b) { return std::abs (a - b) < 1.0e-3f; }
} // namespace

int runMultitrackTests()
{
    using namespace pointwave;
    std::cout << "Multitrack mixer\n";

    {
        Session s;
        s.sampleRate = 44100.0;
        s.tracks.push_back (track (constant (44100.0, 2, 2.0, 0.25f), 0.0));
        s.tracks.push_back (track (constant (44100.0, 2, 1.0, 0.5f), 1.0));
        auto mix = renderMixdown (s);
        check (mix->numSamples == 88200, "length is the end of the last clip (" + juce::String (mix->numSamples) + " samples)");
        check (near (mix->buffer.getSample (0, 22050), 0.25f), "first clip alone before the second starts");
        check (near (mix->buffer.getSample (0, 66150), 0.75f), "overlapping clips add up");
        check (near (mix->buffer.getSample (1, 66150), 0.75f), "right channel too");

        s.tracks[1].gainDb = -6.0206f;
        mix = renderMixdown (s);
        check (near (mix->buffer.getSample (0, 66150), 0.5f), "track volume -6 dB halves the clip");

        s.tracks[1].mute = true;
        mix = renderMixdown (s);
        check (near (mix->buffer.getSample (0, 66150), 0.25f), "muted track is silent");

        s.tracks[1].mute = false;
        s.tracks[1].solo = true;
        mix = renderMixdown (s);
        check (near (mix->buffer.getSample (0, 66150), 0.25f) && near (mix->buffer.getSample (0, 22050), 0.0f),
               "solo plays only the soloed track");
    }

    {
        Session s;
        s.sampleRate = 44100.0;
        s.tracks.push_back (track (constant (44100.0, 1, 1.0, 0.5f), 0.0));
        auto mix = renderMixdown (s);
        check (near (mix->buffer.getSample (0, 1000), 0.5f) && near (mix->buffer.getSample (1, 1000), 0.5f),
               "centred mono clip plays at its own level on both sides");

        s.tracks[0].pan = -1.0f;
        mix = renderMixdown (s);
        check (near (mix->buffer.getSample (1, 1000), 0.0f) && mix->buffer.getSample (0, 1000) > 0.5f,
               "mono clip panned hard left is only on the left");
    }

    {
        // A 48 kHz clip in a 44.1 kHz session keeps its duration and level.
        Session s;
        s.sampleRate = 44100.0;
        s.tracks.push_back (track (constant (48000.0, 2, 1.0, 0.5f), 0.5));
        auto mix = renderMixdown (s);
        check (std::abs (mix->numSamples - 66150) <= 1, "48 kHz clip resampled to the session rate (" + juce::String (mix->numSamples) + " samples)");
        check (near (mix->buffer.getSample (0, 22050 + 10000), 0.5f), "level survives resampling");
        check (near (mix->buffer.getSample (0, 22000), 0.0f), "silence before the clip starts");
    }

    {
        // Save and reopen a session: a clip from a file, a part of that file, and audio only in memory.
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWaveSessionTest");
        dir.deleteRecursively();
        dir.createDirectory();

        auto ramp = std::make_shared<AudioData>();
        ramp->sampleRate = 44100.0;
        ramp->numChannels = 1;
        ramp->numSamples = 44100;
        ramp->buffer.setSize (1, 44100);
        for (int i = 0; i < 44100; ++i)
            ramp->buffer.setSample (0, i, (float) i / 44100.0f * 0.5f);
        ramp->buildPeaks();

        const auto source = dir.getChildFile ("ramp.wav");
        std::atomic<float> progress { 0.0f };
        SaveOptions options;
        options.bitsPerSample = 32;
        check (saveAudioFile (*ramp, source, options, progress, [] { return false; }).isEmpty(), "test source written");

        Session s;
        s.sampleRate = 44100.0;
        auto whole = track (ramp, 1.0);
        whole.clips[0].name = "whole";
        whole.clips[0].file = source;
        whole.clips[0].fileTime = source.getLastModificationTime();
        whole.gainDb = -3.0f;
        whole.pan = 0.25f;
        whole.mute = true;

        auto partData = std::make_shared<AudioData>();
        partData->sampleRate = 44100.0;
        partData->numChannels = 1;
        partData->numSamples = 1000;
        partData->buffer.setSize (1, 1000);
        partData->buffer.copyFrom (0, 0, ramp->buffer, 0, 22050, 1000);
        partData->buildPeaks();
        auto part = track (partData, 3.0);
        part.clips[0].name = "part";
        part.clips[0].file = source;
        part.clips[0].fileOffset = 22050;
        part.clips[0].fileTime = source.getLastModificationTime();

        auto memory = track (constant (48000.0, 2, 0.5, 0.125f), 0.25);
        memory.clips[0].name = "in memory";
        memory.solo = true;

        s.tracks = { whole, part, memory };
        const auto sessionFile = dir.getChildFile ("Test.pwsession");
        const auto error = saveSessionFile (s, sessionFile);
        check (error.isEmpty(), "session saved" + (error.isEmpty() ? juce::String() : ": " + error));
        check (dir.getChildFile ("Test Audio").getChildFile ("in memory.wav").existsAsFile(), "audio only in memory written next to the session");

        auto loaded = loadSessionFile (sessionFile, [] { return false; });
        check (loaded.error.isEmpty() && loaded.missing.isEmpty(), "session reopened");
        const auto& t = loaded.session.tracks;
        check (t.size() == 3, "three tracks back");
        if (t.size() == 3)
        {
            check (t[0].name == "t" && std::abs (t[0].gainDb + 3.0f) < 0.001f && std::abs (t[0].pan - 0.25f) < 0.001f && t[0].mute && ! t[0].solo && t[2].solo,
                   "track settings survive");
            check (t[0].clips.size() == 1 && t[0].clips[0].data->numSamples == 44100 && std::abs (t[0].clips[0].start - 1.0) < 1e-9,
                   "whole-file clip and its position survive");
            check (t[1].clips.size() == 1 && t[1].clips[0].data->numSamples == 1000
                       && near (t[1].clips[0].data->buffer.getSample (0, 0), ramp->buffer.getSample (0, 22050)),
                   "part of a file comes back from the right offset");
            check (t[2].clips.size() == 1 && t[2].clips[0].data->sampleRate == 48000.0 && t[2].clips[0].data->numChannels == 2
                       && near (t[2].clips[0].data->buffer.getSample (1, 100), 0.125f),
                   "in-memory audio comes back from the session's audio folder");
            check (std::abs (loaded.session.lengthSeconds() - s.lengthSeconds()) < 1e-6, "same session length");
        }

        // A missing file is reported, not fatal.
        source.deleteFile();
        auto partial = loadSessionFile (sessionFile, [] { return false; });
        check (partial.error.isEmpty() && partial.missing.size() == 1 && partial.session.tracks.size() == 3
                   && partial.session.tracks[0].clips.empty(),
               "missing audio file reported, the rest still opens");
        dir.deleteRecursively();
    }

    std::cout << (failures == 0 ? "all multitrack checks passed\n" : "SOME MULTITRACK CHECKS FAILED\n");
    return failures;
}
