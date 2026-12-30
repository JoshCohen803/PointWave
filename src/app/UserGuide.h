#pragma once

#include "app/CommandIDs.h"
#include "ui/PointWaveLookAndFeel.h"

namespace pointwave
{
// Help > User Guide: a short guide for station staff, as an HTML page that opens in the browser.
// Keys are written as they are set on this PC now ({fileOpen} becomes the key for File > Open),
// so the guide stays right when someone changes their shortcuts.
inline juce::File writeUserGuide (juce::ApplicationCommandManager& commands, const juce::String& version)
{
    const std::pair<const char*, juce::CommandID> keys[] = {
        { "fileOpen", CommandIDs::fileOpen }, { "fileClose", CommandIDs::fileClose }, { "fileSave", CommandIDs::fileSave }, { "fileSaveAs", CommandIDs::fileSaveAs },
        { "fileRender", CommandIDs::fileRender }, { "fileNewSession", CommandIDs::fileNewSession },
        { "viewNextProject", CommandIDs::viewNextProject }, { "fileCloseProject", CommandIDs::fileCloseProject },
        { "editUndo", CommandIDs::editUndo }, { "editRedo", CommandIDs::editRedo }, { "editCut", CommandIDs::editCut },
        { "editCopy", CommandIDs::editCopy }, { "editPaste", CommandIDs::editPaste }, { "editDelete", CommandIDs::editDelete },
        { "editTrim", CommandIDs::editTrim }, { "editSelectAll", CommandIDs::editSelectAll },
        { "viewZoomIn", CommandIDs::viewZoomIn }, { "viewZoomOut", CommandIDs::viewZoomOut }, { "viewZoomFit", CommandIDs::viewZoomFit },
        { "viewMultitrack", CommandIDs::viewMultitrack }, { "viewWaveform", CommandIDs::viewWaveform },
        { "viewEnvelope", CommandIDs::viewEnvelope }, { "viewMarkers", CommandIDs::viewMarkers },
        { "multitrackSend", CommandIDs::multitrackSend }, { "fileExportMixdown", CommandIDs::fileExportMixdown },
        { "transportPlayStop", CommandIDs::transportPlayStop }, { "transportPause", CommandIDs::transportPause },
        { "transportGoToStart", CommandIDs::transportGoToStart }, { "transportGoToEnd", CommandIDs::transportGoToEnd },
        { "transportLoop", CommandIDs::transportLoop }, { "transportRecord", CommandIDs::transportRecord }, { "transportRecordNewFile", CommandIDs::transportRecordNewFile },
        { "clipSplit", CommandIDs::clipSplit }, { "clipProperties", CommandIDs::clipProperties },
        { "clipTrimStartToCursor", CommandIDs::clipTrimStartToCursor }, { "clipTrimEndToCursor", CommandIDs::clipTrimEndToCursor },
        { "navNextEdge", CommandIDs::navNextEdge },
        { "markerAdd", CommandIDs::markerAdd }, { "markerNext", CommandIDs::markerNext }, { "markerPrevious", CommandIDs::markerPrevious },
        { "markerRename", CommandIDs::markerRename },
        { "editSelectNextSilence", CommandIDs::editSelectNextSilence },
    };

    auto keyFor = [&commands] (juce::CommandID id) -> juce::String
    {
        const auto presses = commands.getKeyMappings()->getKeyPressesAssignedToCommand (id);
        if (presses.isEmpty())
            return "<span class=\"nokey\">(no key set)</span>";
        const auto text = PointWaveLookAndFeel::prettyShortcut (presses.getFirst().getTextDescription());
        return "<kbd>" + text.replace ("&", "&amp;").replace ("<", "&lt;").replace (">", "&gt;") + "</kbd>";
    };

    juce::String body = R"HTML(
<h2>1. Open and play</h2>
<ul>
<li><b>Open</b> WAV, MP3 or FLAC files with {fileOpen}, or drag them onto the window. Every open file is listed under <b>Files</b> on the left: click one to switch to it. Ctrl+click several (Shift+click for a run) and press {fileClose} to close them all at once, or right-click them for Close Selected Files.</li>
<li><b>Play / stop</b> with {transportPlayStop}. {transportPause} pauses and leaves the cursor where you stopped. {transportGoToStart} and {transportGoToEnd} go to the start and end.</li>
<li><b>Click</b> in the waveform to put the cursor there (while playing, playback jumps there). <b>Drag</b> to select a part; Play then plays just the selection, and {transportLoop} loops it.</li>
<li><b>Zoom</b> with {viewZoomIn} and {viewZoomOut}, or {viewZoomFit} to see the whole file. The strip across the top shows the whole file: drag in it to move around.</li>
<li>The time display shows the position, the time <b>remaining</b>, and <b>ENDS AT</b>: the clock time playback will finish.</li>
<li>The status bar along the bottom shows the format, length and loudness (LUFS and true peak). The Volume slider on the right changes only what you hear, never the file.</li>
</ul>

<h2>2. Edit a file</h2>
<ul>
<li>Select a part, then {editDelete} removes it, {editTrim} keeps only the selection, and {editCut} / {editCopy} / {editPaste} work as usual (paste goes in at the cursor).</li>
<li><b>Undo</b> with {editUndo} and <b>redo</b> with {editRedo}. Every edit and effect can be undone.</li>
<li><b>Selection volume</b>: select a part and a volume bar appears over it. Drag it to hear the part louder or quieter, then click the check to keep it (or the X to put it back).</li>
<li><b>Effects</b> menu: fades, gain, normalize, Loudness Normalize, compressor, limiter, EQ and more. They work on the selection, or on the whole file if nothing is selected. Most have <b>Preview</b> so you can hear them first.</li>
<li><b>Reduce Noise</b> (Effects) removes steady hiss, hum or room tone: choose Light, Medium or Strong and it does the rest.</li>
<li><b>Several parts:</b> hold Ctrl and drag to add another part to the selection. Edit &gt; Select &gt; Select Silences selects every pause at once; {editDelete} then removes them all (one {editUndo} brings them back), and effects apply to each part.</li>
<li><b>Pauses:</b> {editSelectNextSilence} selects the next pause after the cursor; press {editDelete} to remove it, then {editSelectNextSilence} again for the next one. Edit &gt; Markers &gt; Add Markers at Silences marks every long pause (for example between press conference questions).</li>
<li><b>Even Out Volume</b> (Effects) is for long talk recordings where some voices are much quieter: it levels the whole thing and sets the loudness.</li>
<li><b>Volume envelope</b> ({viewEnvelope}): click the orange line to add a point and drag points to duck the level, for example under a voice.</li>
<li><b>Save</b> with {fileSave} (WAV or FLAC). For MP3 or for the station's playout system, use <b>Render</b> (section 5).</li>
</ul>

<h2>3. Markers</h2>
<ul>
<li>{markerAdd} adds a marker at the cursor, or where you are listening while it plays. Markers show as green flags along the top.</li>
<li>Keys 1 to 9 jump to markers 1 to 9; {markerPrevious} and {markerNext} jump to the previous and next one. {markerRename} renames the marker at the cursor, or double-click its flag.</li>
<li>Drag a flag to move it; right-click it to rename or delete it. {viewMarkers} shows the list of markers.</li>
<li>Markers are saved inside WAV files, and Render can split a show into one file per part at the markers.</li>
</ul>

<h2>4. Record</h2>
<ul>
<li>Choose the microphone or input once in <b>Settings &gt; Recording</b> (Check input shows its level).</li>
<li>Press {transportRecord} or the red button to record; press it again (or {transportPlayStop}) to stop. In Waveform view it records into the open file at the cursor ({transportRecordNewFile} records to a new file instead). Takes are also kept in Documents\PointWave Recordings.</li>
<li><b>Punch-in:</b> select the part to replace and press {transportRecord}. It plays from 2 seconds before, records over the selection and stops by itself at its end. {editUndo} brings the old audio back.</li>
<li>In Multitrack, click a track's <b>R</b> button to arm it (right-click R to choose its input). Every armed track records at once while the other tracks play.</li>
<li>There is no monitoring: you don't hear the input through PointWave.</li>
</ul>

<h2>5. Render (export)</h2>
<ul>
<li>{fileRender} opens Render: choose WAV, FLAC or MP3, the quality, and optionally a <b>loudness</b> target such as -16 LUFS (peaks are kept under -1 dBTP).</li>
<li><b>WO Automation</b> writes the WAV that WideOrbit imports, with a title, artist and play dates.</li>
<li><b>Presets</b>: set it up once and click Save as Preset. Presets are listed in Render and under File &gt; Render Preset, and can have their own key.</li>
<li>Tick "One file per part, split at the markers" to render a long show as one file per part.</li>
<li>Render never replaces an old file: if the name is already there, the new one is saved as <i>name</i>-001, then -002 and so on, so every year's version is kept.</li>
</ul>

<h2>6. Multitrack</h2>
<ul>
<li>{viewMultitrack} switches to Multitrack ({viewWaveform} goes back). Drag files from the Files list onto the tracks, or use {multitrackSend} to add the current file.</li>
<li>Drag clips to move them (hold Alt to stop snapping, Shift to keep them on their tracks). Drag a clip's edges to trim it and the round corner handles to fade it; overlapping clips crossfade.</li>
<li><b>Several clips:</b> Ctrl+click clips to add or remove them, or drag a box over empty space; {editSelectAll} selects every clip. Drag one of them and they all move; Ctrl+drag moves copies. {editCopy}, {editCut}, {editPaste}, {editDelete}, mute, lock and {clipProperties} work on all of them.</li>
<li><b>Part of the mix:</b> drag along the ruler to select a time range. {editDelete}, {editCut} and {editCopy} then work on just that part of the selected clips (or of every clip if none is selected).</li>
<li>The wheel scrolls in time and Ctrl+wheel zooms around the mouse. During playback the view scrolls smoothly with the playhead.</li>
<li>{clipSplit} splits the clip at the cursor; {clipTrimStartToCursor} and {clipTrimEndToCursor} trim it to the cursor. {clipProperties} (or double-click) sets exact times, fades and volume.</li>
<li>Each track has mute, solo, volume and pan. {navNextEdge} jumps between clip edges.</li>
<li>Save the project with {fileSave} (a .pwsession file; it refers to your audio files). Render writes the mix exactly as you hear it.</li>
<li>Several projects can be open at once, each in a tab above the tracks: {fileNewSession} or + opens a new one, {viewNextProject} switches tabs and {fileCloseProject} closes one. Copy a clip in one tab and paste it in another.</li>
</ul>

<h2>7. If something goes wrong</h2>
<ul>
<li><b>Autosave:</b> unsaved work is copied every minute. If PointWave or the PC crashes, the next launch offers to bring it back.</li>
<li><b>No sound?</b> Check the output in Settings &gt; Audio. If the device is unplugged, the status bar says so and PointWave switches back when it returns.</li>
<li><b>Report a problem:</b> Help &gt; Report a Problem copies the details (and any crash report) to send to Josh.</li>
<li><b>Updates:</b> a bar appears under the toolbar when a new version is out. Click <b>Update now</b>; it installs once playback stops and your changes are saved, then PointWave restarts.</li>
<li><b>Shortcuts</b> can be changed in Help &gt; Keyboard Shortcuts; Help &gt; Print Shortcut Card prints them all.</li>
</ul>
)HTML";

    for (const auto& [name, id] : keys)
        body = body.replace ("{" + juce::String (name) + "}", keyFor (id));

    juce::String html;
    html << "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>PointWave user guide</title><style>\n"
         << "body{font-family:'Segoe UI',sans-serif;font-size:11pt;line-height:1.45;color:#1d2330;max-width:860px;margin:24px auto;padding:0 24px}\n"
         << "header{display:flex;justify-content:space-between;align-items:baseline;border-bottom:3px solid #1E5BA8;margin-bottom:6px}\n"
         << "h1{font-size:20pt;margin:0 0 4px;color:#1E5BA8} h1 span{color:#C8202E}\n"
         << ".meta{color:#5a6372;font-size:9.5pt}\n"
         << "h2{font-size:13pt;color:#1E5BA8;margin:18px 0 4px;border-bottom:1px solid #c9d3e3;break-after:avoid}\n"
         << "ul{margin:4px 0;padding-left:20px} li{margin:3px 0}\n"
         << "kbd{font-family:'Segoe UI',sans-serif;font-size:9.5pt;font-weight:600;background:#eef2f8;border:1px solid #c3cddd;border-radius:4px;padding:0 5px;white-space:nowrap}\n"
         << ".nokey{color:#7a8392;font-style:italic}\n"
         << "@media print{body{margin:0;max-width:none;font-size:10pt} .noprint{display:none} ul{break-inside:avoid}}\n"
         << "</style></head><body>\n"
         << "<header><h1>Point<span>Wave</span> user guide</h1><div class=\"meta\">PointWave " << version
         << " &middot; keys as set on this PC <button class=\"noprint\" onclick=\"window.print()\">Print</button></div></header>\n"
         << body << "</body></html>\n";

    auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("PointWave User Guide.html");
    file.replaceWithText (html);
    return file;
}
} // namespace pointwave
