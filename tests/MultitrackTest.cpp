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
            check (t[1].clips.size() == 1 && t[1].clips[0].playSamples() == 1000 && t[1].clips[0].sourceStart == 22050
                       && near (t[1].clips[0].data->buffer.getSample (0, (int) t[1].clips[0].sourceStart), ramp->buffer.getSample (0, 22050)),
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

    {
        // Clip editing: trim, fades, clip volume, mute, split, auto crossfade.
        std::cout << "Clip editing\n";
        auto ramp = std::make_shared<AudioData>();
        ramp->sampleRate = 44100.0;
        ramp->numChannels = 1;
        ramp->numSamples = 88200;
        ramp->buffer.setSize (1, 88200);
        for (int i = 0; i < 88200; ++i)
            ramp->buffer.setSample (0, i, (float) i / 88200.0f);
        ramp->buildPeaks();

        Session s;
        s.sampleRate = 44100.0;
        s.tracks.push_back (track (ramp, 1.0));
        auto& clip = s.tracks[0].clips[0];

        trimClipStart (clip, 1.5);
        check (std::abs (clip.start - 1.5) < 1e-9 && clip.sourceStart == 22050 && clip.playSamples() == 66150,
               "trimming the start moves it and skips the audio before");
        trimClipEnd (clip, 2.5);
        check (clip.playSamples() == 44100 && std::abs (clip.end() - 2.5) < 1e-9, "trimming the end shortens it");
        trimClipEnd (clip, 10.0);
        check (clip.playSamples() == 66150, "the end can't go past the audio it has");
        trimClipStart (clip, 0.0);
        check (clip.sourceStart == 0 && std::abs (clip.start - 1.0) < 1e-9, "the start can be pulled back out to the file's start");
        trimClipStart (clip, 1.5);
        trimClipEnd (clip, 2.5);

        auto mix = renderMixdown (s);
        // Timeline 2.0 s is 0.5 s into the trimmed clip, i.e. source sample 22050 + 22050.
        check (near (mix->buffer.getSample (0, 88200), 44100.0f / 88200.0f), "the mix plays the trimmed part at the right place");
        check (near (mix->buffer.getSample (0, 22050), 0.0f), "silence where the trimmed-off part was");

        clip.gainDb = -6.0206f;
        mix = renderMixdown (s);
        check (near (mix->buffer.getSample (0, 88200), 0.25f), "clip volume -6 dB halves it");
        clip.gainDb = 0.0f;

        clip.fadeIn = 0.5;   // over 1.5 .. 2.0 s
        clip.fadeOut = 0.25; // over 2.25 .. 2.5 s
        mix = renderMixdown (s);
        const auto at = [&] (double seconds) { return mix->buffer.getSample (0, (int) std::llround (seconds * 44100.0)); };
        const auto raw = [&] (double seconds) { return ramp->buffer.getSample (0, (int) std::llround ((seconds - 1.0) * 44100.0)); };
        check (near (at (1.5), 0.0f), "fade-in starts silent");
        check (near (at (1.75), raw (1.75) * 0.5f), "linear fade-in is at half way through");
        check (near (at (2.1), raw (2.1)), "full level between the fades");
        check (near (at (2.375), raw (2.375) * 0.5f), "fade-out is at half way through");

        clip.fadeInShape = FadeShape::equalPower;
        mix = renderMixdown (s);
        check (std::abs (at (1.75) - raw (1.75) * std::sin (juce::MathConstants<float>::pi * 0.25f)) < 1.0e-3f, "equal-power fade-in curve");
        clip.fadeIn = clip.fadeOut = 0.0;

        clip.mute = true;
        mix = renderMixdown (s);
        check (near (at (2.0), 0.0f), "muted clip is silent");
        clip.mute = false;

        // Split: two clips that together play exactly what the one did.
        const auto before = renderMixdown (s);
        const int right = splitClip (s.tracks[0], 0, 2.0);
        check (right == 1 && s.tracks[0].clips.size() == 2, "split makes two clips");
        if (s.tracks[0].clips.size() == 2)
        {
            const auto& a = s.tracks[0].clips[0];
            const auto& b = s.tracks[0].clips[1];
            check (std::abs (a.end() - 2.0) < 1e-9 && std::abs (b.start - 2.0) < 1e-9 && b.sourceStart == a.sourceStart + a.playSamples(),
                   "the parts meet at the split");
            check (a.id != b.id, "the right part gets a new id");
            auto copy = a;
            copy.renewId();
            check (copy.id != a.id && copy.id != b.id, "a renewed copy has an id of its own");
            mix = renderMixdown (s);
            float worst = 0.0f;
            for (int i = 0; i < (int) before->numSamples; ++i)
                worst = juce::jmax (worst, std::abs (mix->buffer.getSample (0, i) - before->buffer.getSample (0, i)));
            check (worst < 1.0e-4f, "split clips sound the same as the whole (max diff " + juce::String (worst) + ")");
        }
        check (splitClip (s.tracks[0], 0, 0.5) < 0, "splitting outside the clip does nothing");

        // Overlap makes a crossfade; moving apart removes it again.
        auto& clips = s.tracks[0].clips;
        clips[1].start = 1.8; // overlaps the first clip (ends at 2.0) by 0.2 s
        sortClips (s.tracks[0]);
        updateAutoCrossfades (s.tracks[0]);
        check (std::abs (clips[0].fadeOut - 0.2) < 1e-9 && std::abs (clips[1].fadeIn - 0.2) < 1e-9 && clips[0].fadeOutAuto && clips[1].fadeInAuto,
               "overlapping clips crossfade over the overlap");
        clips[1].start = 3.0;
        updateAutoCrossfades (s.tracks[0]);
        check (clips[0].fadeOut == 0.0 && clips[1].fadeIn == 0.0, "the crossfade goes when the overlap does");
        clips[1].fadeIn = 0.1; // by hand
        clips[1].start = 2.5;
        updateAutoCrossfades (s.tracks[0]);
        check (std::abs (clips[1].fadeIn - 0.1) < 1e-9 && ! clips[1].fadeInAuto, "fades set by hand are left alone");

        // Saved and reopened with the new settings.
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWaveClipTest");
        dir.deleteRecursively();
        dir.createDirectory();
        clips[0].fadeIn = 0.125;
        clips[0].fadeInShape = FadeShape::sCurve;
        clips[0].gainDb = -4.5f;
        clips[0].locked = true;
        clips[1].mute = true;
        const auto file = dir.getChildFile ("Clips.pwsession");
        check (saveSessionFile (s, file).isEmpty(), "project with edited clips saved");
        auto loaded = loadSessionFile (file, [] { return false; });
        if (loaded.session.tracks.size() == 1 && loaded.session.tracks[0].clips.size() == 2)
        {
            const auto& a = loaded.session.tracks[0].clips[0];
            const auto& b = loaded.session.tracks[0].clips[1];
            check (a.sourceStart == clips[0].sourceStart && a.playSamples() == clips[0].playSamples()
                       && b.sourceStart == clips[1].sourceStart && b.playSamples() == clips[1].playSamples(),
                   "trims survive");
            check (std::abs (a.fadeIn - 0.125) < 1e-9 && a.fadeInShape == FadeShape::sCurve && std::abs (a.gainDb + 4.5f) < 1e-4f && a.locked && b.mute
                       && std::abs (b.fadeIn - 0.1) < 1e-9,
                   "fades, volume, lock and mute survive");
            check (a.data == b.data, "both parts share one copy of the audio");
            float worst = 0.0f;
            auto m1 = renderMixdown (s), m2 = renderMixdown (loaded.session);
            for (int i = 0; i < (int) juce::jmin (m1->numSamples, m2->numSamples); ++i)
                worst = juce::jmax (worst, std::abs (m1->buffer.getSample (0, i) - m2->buffer.getSample (0, i)));
            check (m1->numSamples == m2->numSamples && worst < 1.0e-5f, "reopened project sounds the same");
        }
        else
        {
            check (false, "project with edited clips reopened");
        }
        dir.deleteRecursively();
    }

    {
        // Clip volume points: a ramp from full level down to half, placed on the audio.
        std::cout << "Clip volume points\n";
        Session s;
        s.sampleRate = 44100.0;
        s.tracks.push_back (track (constant (44100.0, 1, 4.0, 0.5f), 1.0));
        auto& clip = s.tracks[0].clips[0];
        clip.envelope.add (44100, 1.0f);   // 1 s into the audio (timeline 2 s)
        clip.envelope.add (88200, 0.5f);   // 2 s into the audio (timeline 3 s)

        auto mix = renderMixdown (s);
        const auto at = [&] (double seconds) { return mix->buffer.getSample (0, (int) std::llround (seconds * 44100.0)); };
        check (near (at (1.5), 0.5f), "before the first point: its level (full)");
        check (near (at (2.5), 0.5f * 0.75f), "half way along the ramp: three quarters");
        check (near (at (4.0), 0.25f), "after the last point: its level (half)");

        // Trimming the start leaves the points on the same audio.
        trimClipStart (clip, 2.5);
        mix = renderMixdown (s);
        check (near (at (2.5), 0.5f * 0.75f), "after trimming, the ramp is still on the same audio");

        // Saved and reopened.
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWaveEnvelopeTest");
        dir.deleteRecursively();
        dir.createDirectory();
        const auto file = dir.getChildFile ("Points.pwsession");
        check (saveSessionFile (s, file).isEmpty(), "project with volume points saved");
        auto loaded = loadSessionFile (file, [] { return false; });
        const bool ok = loaded.session.tracks.size() == 1 && loaded.session.tracks[0].clips.size() == 1
                        && loaded.session.tracks[0].clips[0].envelope == clip.envelope;
        check (ok, "volume points survive saving");
        if (ok)
        {
            auto again = renderMixdown (loaded.session);
            check (near (again->buffer.getSample (0, (int) (2.5 * 44100)), 0.5f * 0.75f), "reopened project plays the ramp");
        }
        dir.deleteRecursively();
    }

    {
        std::cout << "Recording over clips (punch-in)\n";
        // One long clip 0-10 s: recording 3-5 s splits it around the take.
        auto t = track (constant (44100.0, 1, 10.0, 0.5f), 0.0);
        clearRange (t, 3.0, 5.0);
        check (t.clips.size() == 2 && near ((float) t.clips[0].end(), 3.0f) && near ((float) t.clips[1].start, 5.0f)
                   && near ((float) t.clips[1].end(), 10.0f),
               "a take inside a clip splits it (0-3 and 5-10 left)");
        check (t.clips.size() == 2 && t.clips[0].id != t.clips[1].id, "the two parts have their own ids (selection tells them apart)");

        // Clips across the edges are trimmed; one inside goes.
        auto u = track (constant (44100.0, 1, 2.0, 0.5f), 0.0);     // 0-2
        u.clips.push_back (track (constant (44100.0, 1, 1.0, 0.5f), 2.5).clips[0]);   // 2.5-3.5, inside
        u.clips.push_back (track (constant (44100.0, 1, 3.0, 0.5f), 3.8).clips[0]);   // 3.8-6.8
        clearRange (u, 1.0, 4.0);
        check (u.clips.size() == 2 && near ((float) u.clips[0].end(), 1.0f) && near ((float) u.clips[1].start, 4.0f)
                   && near ((float) u.clips[1].end(), 6.8f),
               "edges trimmed (0-1, 4-6.8), the clip inside removed");
    }

    std::cout << (failures == 0 ? "all multitrack checks passed\n" : "SOME MULTITRACK CHECKS FAILED\n");
    return failures;
}
