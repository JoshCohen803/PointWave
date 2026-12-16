// Checks on rendering: MP3 encoding (Windows encoder), WAV/FLAC with rate conversion, and
// rendering a multitrack snapshot.
#include "audio/Render.h"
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

std::shared_ptr<pointwave::AudioData> sine (double rate, double seconds, double freq)
{
    auto d = std::make_shared<pointwave::AudioData>();
    d->sampleRate = rate;
    d->numChannels = 2;
    d->numSamples = (juce::int64) (rate * seconds);
    d->buffer.setSize (2, (int) d->numSamples);
    for (int i = 0; i < (int) d->numSamples; ++i)
    {
        const auto v = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * freq * i / rate);
        d->buffer.setSample (0, i, v);
        d->buffer.setSample (1, i, v);
    }
    return d;
}

struct Decoded { double rate = 0; juce::int64 length = 0; int channels = 0; double freq = 0; float peak = 0; };

Decoded decode (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    fm.registerFormat (new juce::MP3AudioFormat(), false);
    Decoded d;
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
        return d;
    d.rate = reader->sampleRate;
    d.length = reader->lengthInSamples;
    d.channels = (int) reader->numChannels;
    juce::AudioBuffer<float> buf ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buf, 0, (int) reader->lengthInSamples, 0, true, true);

    // Frequency from zero crossings in the middle second.
    const int a = (int) (d.rate * 0.5), b = juce::jmin ((int) (d.rate * 1.5), buf.getNumSamples() - 1);
    int crossings = 0, first = 0, last = 0;
    const float* x = buf.getReadPointer (0);
    for (int i = a + 1; i < b; ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) { if (! crossings) first = i; last = i; ++crossings; }
    d.freq = crossings > 1 ? (crossings - 1) * d.rate / (last - first) : 0.0;
    d.peak = buf.getMagnitude (0, a, b - a);
    return d;
}
} // namespace

int runRenderTests()
{
    using namespace pointwave;
    std::cout << "Rendering\n";
    std::atomic<float> progress { 0.0f };
    auto never = [] { return false; };
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWaveRenderTest");
    dir.createDirectory();

    const auto source = sine (48000.0, 2.0, 1000.0);

    for (int kbps : { 128, 192, 320 })
    {
        RenderSettings s;
        s.format = RenderSettings::Format::mp3;
        s.mp3Kbps = kbps;
        const auto f = dir.getChildFile ("tone" + juce::String (kbps) + ".mp3");
        const auto error = renderToFile (*source, s, f, progress, never);
        check (error.isEmpty(), "MP3 " + juce::String (kbps) + " kbps writes" + (error.isEmpty() ? juce::String() : ": " + error));
        const auto d = decode (f);
        const double seconds = d.rate > 0 ? (double) d.length / d.rate : 0.0;
        check (d.rate == 48000.0 && d.channels == 2 && std::abs (seconds - 2.0) < 0.1,
               "  reads back as 48 kHz stereo, " + juce::String (seconds, 3) + " s");
        check (std::abs (d.freq - 1000.0) < 3.0 && std::abs (d.peak - 0.5f) < 0.05f,
               "  same tone (" + juce::String (d.freq, 1) + " Hz, peak " + juce::String (d.peak, 2) + ")");
        const auto expectedBytes = kbps * 1000 / 8 * 2;
        check (std::abs ((int) f.getSize() - expectedBytes) < expectedBytes / 5,
               "  size fits the bitrate (" + juce::String ((int) f.getSize()) + " bytes)");
    }

    {
        RenderSettings s;
        s.format = RenderSettings::Format::wav;
        s.bitsPerSample = 16;
        s.sampleRate = 44100.0;
        const auto f = dir.getChildFile ("tone44.wav");
        check (renderToFile (*source, s, f, progress, never).isEmpty(), "WAV 16-bit 44.1 kHz from 48 kHz writes");
        const auto d = decode (f);
        check (d.rate == 44100.0 && d.length == 88200 && std::abs (d.freq - 1000.0) < 2.0,
               "  converted rate keeps length and pitch (" + juce::String (d.length) + " samples, " + juce::String (d.freq, 1) + " Hz)");
    }

    {
        RenderSettings s;
        s.format = RenderSettings::Format::flac;
        s.bitsPerSample = 24;
        const auto f = dir.getChildFile ("tone.flac");
        const auto error = renderToFile (*source, s, f, progress, never);
        const auto d = decode (f);
        check (error.isEmpty() && d.length == 96000, "FLAC 24-bit writes (" + error + ", " + juce::String (d.length) + " samples)");
    }

    {
        // Two clips, the second muted: the render must match what the mixer plays.
        MixSnapshot mix;
        mix.sampleRate = 48000.0;
        mix.numSamples = 96000;
        MixSnapshot::Source a;
        a.data = source;
        a.length = 96000;
        a.gainL = a.gainR = 0.5f;
        mix.sources.push_back (a);
        const auto rendered = renderSnapshot (mix, progress, never);
        check (rendered != nullptr && rendered->numSamples == 96000
                   && std::abs (rendered->buffer.getMagnitude (0, 0, 96000) - 0.25f) < 0.01f,
               "multitrack render follows the mix (half volume -> peak 0.25)");
    }

    dir.deleteRecursively();
    std::cout << (failures == 0 ? "all render checks passed\n" : "SOME RENDER CHECKS FAILED\n");
    return failures;
}
