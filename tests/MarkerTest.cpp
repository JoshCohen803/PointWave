// Checks on markers: order, following edits, WAV cue points, and sessions.
#include "edit/Markers.h"
#include "audio/AudioWriter.h"
#include "multitrack/SessionFile.h"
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
} // namespace

int runMarkerTests()
{
    using namespace pointwave;
    std::cout << "Markers\n";

    MarkerList m;
    m.add (3000, "C");
    m.add (1000, "A");
    m.add (2000, m.nextName());
    check (m.size() == 3 && m.items[0].name == "A" && m.items[1].name == "Marker 1" && m.items[2].name == "C", "markers stay in order");
    check (m.nextName() == "Marker 2", "new markers are numbered after the highest");
    check (m.nextAfter (1000) == 1 && m.nextAfter (3000) == -1 && m.lastBefore (2000) == 0 && m.lastBefore (1000) == -1,
           "next and previous marker");

    {
        auto cut = m;
        cut.replaceRange (1500, 1000, 0); // delete 1500-2500: B goes, C moves back
        check (cut.size() == 2 && cut.items[1].position == 2000, "a cut removes markers inside it and moves later ones");
        auto paste = m;
        paste.replaceRange (2000, 0, 500); // paste at 2000: the marker there stays, C moves on
        check (paste.items[1].position == 2000 && paste.items[2].position == 3500, "a paste moves later markers, not the one at the paste point");
        auto effect = m;
        effect.replaceRange (0, 5000, 5000);
        check (effect == m, "processing in place leaves markers alone");
        auto moved = m;
        const int index = moved.move (0, 2500);
        check (index == 1 && moved.items[1].name == "A", "moving a marker keeps the order");
    }

    {
        // WAV cue points with labels, as ocenaudio, Audition and Reaper read them.
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWaveMarkerTest");
        dir.createDirectory();
        const auto f = dir.getChildFile ("markers.wav");
        AudioData data;
        data.sampleRate = 48000.0;
        data.numChannels = 2;
        data.numSamples = 48000;
        data.buffer.setSize (2, 48000);
        data.buffer.clear();
        SaveOptions options;
        options.bitsPerSample = 24;
        options.markers = m;
        std::atomic<float> progress { 0.0f };
        const auto error = saveAudioFile (data, f, options, progress, [] { return false; });
        check (error.isEmpty(), "WAV with markers saves (" + error + ")");

        std::atomic<float> loadProgress { 0.0f };
        const auto loaded = loadAudioFile (f, loadProgress, [] { return false; });
        check (loaded.data != nullptr && loaded.data->numSamples == 48000, "  and loads");
        check (loaded.markers == m, "  markers come back with their names and positions (" + juce::String (loaded.markers.size()) + " markers)");
        dir.deleteRecursively();
    }

    {
        // Sessions keep their markers (in seconds, so they stay put).
        Session s;
        s.sampleRate = 48000.0;
        s.markers.add (96000, "Break");
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWaveMarkerTest2");
        dir.createDirectory();
        const auto f = dir.getChildFile ("markers.pwsession");
        const auto error = saveSessionFile (s, f);
        auto loaded = loadSessionFile (f, [] { return false; });
        check (error.isEmpty() && loaded.session.markers.size() == 1 && loaded.session.markers.items[0].position == 96000
                   && loaded.session.markers.items[0].name == "Break",
               "a session saves and loads its markers");
        dir.deleteRecursively();
    }

    {
        // Splitting a render at markers.
        MarkerList split;
        split.add (0, "Open");
        split.add (1000, "Guest: A/B");
        split.add (2500, "Close");
        split.add (9000, "Past the end");
        const auto parts = splitRender (split, 4000, juce::File ("C:\\out\\Show.mp3"));
        check (parts.size() == 3 && parts[0].start == 0 && parts[0].end == 1000 && parts[1].end == 2500 && parts[2].end == 4000,
               "split at markers: one part per marker, the last runs to the end");
        check (parts[0].file.getFileName() == "Show 01 - Open.mp3" && parts[1].file.getFileName() == "Show 02 - Guest AB.mp3",
               "  parts are numbered and named after their markers (" + parts[1].file.getFileName() + ")");

        MarkerList later;
        later.add (1000, "Intro");
        const auto two = splitRender (later, 4000, juce::File ("C:\\out\\Show.wav"));
        check (two.size() == 2 && two[0].file.getFileName() == "Show 01.wav" && two[1].file.getFileName() == "Show 02 - Intro.wav",
               "  audio before the first marker is a part of its own");

        RenderSettings s;
        s.splitAtMarkers = true;
        check (RenderSettings::fromString (s.toString()).splitAtMarkers, "  the split choice is saved with the render settings");
    }

    std::cout << (failures == 0 ? "all marker checks passed\n" : "SOME MARKER CHECKS FAILED\n");
    return failures;
}
