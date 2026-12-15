// Checks on the multitrack mixer: clip timing, gain, pan, mute/solo and resampling.
#include "multitrack/Session.h"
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

    std::cout << (failures == 0 ? "all multitrack checks passed\n" : "SOME MULTITRACK CHECKS FAILED\n");
    return failures;
}
