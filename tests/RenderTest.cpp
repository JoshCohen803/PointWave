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

    for (auto format : { RenderSettings::Format::wav, RenderSettings::Format::mp3 })
    {
        // A 1 kHz sine at 0.5 peak is about -9 LUFS; -16 LUFS brings it down by about 7 dB.
        RenderSettings s;
        s.format = format;
        s.loudness = -16.0f;
        const auto f = dir.getChildFile (format == RenderSettings::Format::mp3 ? "loud.mp3" : "loud.wav");
        const auto error = renderToFile (*source, s, f, progress, never);
        const auto d = decode (f);
        check (error.isEmpty() && d.peak > 0.15f && d.peak < 0.35f,
               juce::String (format == RenderSettings::Format::mp3 ? "MP3" : "WAV") + " with -16 LUFS loudness (" + error + ", peak "
                   + juce::String (d.peak, 3) + ")");
    }

    {
        // WO Automation: 16-bit 44.1 kHz stereo WAV laid out RIFF, fmt (18), scot (424), data, as Audition writes it.
        RenderSettings s;
        s.format = RenderSettings::Format::woAutomation;
        s.scot.title = "GYG OPEN 1";
        s.scot.artist = "Test ARTIST";
        s.scot.start = ScotDate::parse ("12/21/2026");
        s.scot.end = ScotDate::parse ("1/15/27");
        const auto f = dir.getChildFile ("spot.wav");
        const auto error = renderToFile (*source, s, f, progress, never);
        check (error.isEmpty(), "WO Automation WAV writes (" + error + ")");

        juce::MemoryBlock bytes;
        f.loadFileAsData (bytes);
        const auto* b = static_cast<const char*> (bytes.getData());
        auto u32 = [b] (int at) { return (juce::uint32) juce::ByteOrder::littleEndianInt (b + at); };
        auto u16 = [b] (int at) { return (int) juce::ByteOrder::littleEndianShort (b + at); };
        check (bytes.getSize() == 478 + 88200 * 4 && juce::String (b, 4) == "RIFF" && u32 (4) == bytes.getSize() - 8
                   && juce::String (b + 8, 8) == "WAVEfmt " && u32 (16) == 18 && u16 (20) == 1 && u16 (22) == 2
                   && u32 (24) == 44100 && u16 (34) == 16 && juce::String (b + 38, 4) == "scot" && u32 (42) == 424
                   && juce::String (b + 470, 4) == "data" && u32 (474) == 88200 * 4,
               "  layout matches Audition: fmt 18, scot 424 at byte 38, data at 470");
        const auto* scot = b + 46;
        check (juce::String (scot + 4, 10) == "GYG OPEN 1" && scot[4 + 10] == ' ' && juce::String (scot + 267, 11) == "Test ARTIST"
                   && juce::String (scot + 52, 5) == "00:02" && u16 (46 + 61) == 2 && u16 (46 + 63) == 0
                   && juce::String (scot + 65, 6) == "122126" && juce::String (scot + 71, 6) == "011527"
                   && u32 (46 + 84) == 20 && (juce::uint8) scot[138] == 0xff,
               "  scot fields: title, artist, length 00:02 (2.00 s), dates 122126-011527, EOM 20 tenths");

        const auto tags = readScotInfo (f);
        check (tags && tags->title == "GYG OPEN 1" && tags->artist == "Test ARTIST" && tags->start.toString() == "12/21/2026"
                   && tags->end.toString() == "01/15/2027",
               "  tags read back from the file");
        const auto d = decode (f);
        check (d.rate == 44100.0 && d.channels == 2 && d.length == 88200 && std::abs (d.freq - 1000.0) < 2.0,
               "  plays as normal 44.1 kHz stereo audio (" + juce::String (d.freq, 1) + " Hz)");

        s.scot.end = {};
        renderToFile (*source, s, f, progress, never);
        const auto open = readScotInfo (f);
        check (open && ! open->end.isValid(), "  no end date round-trips (written as 12/31/45, like Audition)");
        check (! ScotDate::parse ("13/40/2026").isValid() && ScotDate::parse ("2026-12-21").toString() == "12/21/2026",
               "  date parsing rejects nonsense and accepts 2026-12-21");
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

    {
        // Renders never overwrite: Report.mp3, then Report-001.mp3, Report-002.mp3 (like Reaper).
        const auto names = dir.getChildFile ("names");
        names.createDirectory();
        const auto report = names.getChildFile ("Recruiting Report 12-28.mp3");
        check (freeRenderName (report) == report, "a free name is used as it is");
        report.replaceWithText ("x");
        const auto first = freeRenderName (report);
        check (first.getFileName() == "Recruiting Report 12-28-001.mp3", "an existing file gets -001 (" + first.getFileName() + ")");
        first.replaceWithText ("x");
        check (freeRenderName (report).getFileName() == "Recruiting Report 12-28-002.mp3", "then -002");
        check (freeRenderName (first).getFileName() == "Recruiting Report 12-28-002.mp3",
               "a name ending in -001 counts on to -002, not -001-001");
        check (freeRenderName (report.withFileExtension ("wav")) == report.withFileExtension ("wav"),
               "another format's file doesn't count");
        check (freeRenderName (names.getChildFile ("Promo-2026.mp3")).getFileName() == "Promo-2026.mp3",
               "a name ending in a year is left alone");

        // A split render is numbered as a set: any existing part moves the whole set on.
        MarkerList markers;
        markers.items.push_back ({ 48000, "B" });
        const auto show = names.getChildFile ("Show.wav");
        const auto taken = [&] (const juce::File& f)
        {
            const auto parts = splitRender (markers, 96000, f);
            return std::any_of (parts.begin(), parts.end(), [] (const RenderPart& p) { return p.file.exists(); });
        };
        splitRender (markers, 96000, show)[1].file.replaceWithText ("x");
        const auto set = freeRenderName (show, taken);
        check (set.getFileName() == "Show-001.wav" && splitRender (markers, 96000, set)[0].file.getFileName() == "Show-001 01.wav",
               "a split render with a part already there becomes Show-001 01, Show-001 02... (" + set.getFileName() + ")");
    }

    dir.deleteRecursively();
    std::cout << (failures == 0 ? "all render checks passed\n" : "SOME RENDER CHECKS FAILED\n");
    return failures;
}
