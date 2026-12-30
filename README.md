# PointWave

A Windows audio editor for radio production.

**Download:** the latest installer is on the [Releases page](https://github.com/JoshCohen803/PointWave/releases/latest). PointWave checks for updates by itself and can install them in one click (Help > Check for Updates, or Settings > Updates). Settings > Updates also has "Go back to an earlier version" if a new version causes trouble. The installer makes .pwsession projects open in PointWave on double-click and adds PointWave to "Open with" for WAV, MP3 and FLAC.

## What it does

- Opens WAV and MP3 (File > Open, Ctrl+O, or drag files onto the window). Several files can be open at once; hover a file in Files and click its X to close it. To close several at once, Ctrl+click (or Shift+click for a run) to select them in Files, then press Ctrl+W or right-click > Close Selected Files (right-click also has Close Other Files and Select All Files). Switching to another file while one plays keeps it playing (it gets a play badge in Files, and the time display and ENDS AT follow it), so you can look at or edit the next file while this one is on air; Space stops it, and the next Space plays the file on screen.
- Stereo waveform with a dB scale, an overview strip and a time ruler, or a spectrogram.
- Playback with loop, a large time display with remaining time and the clock time it ends (ENDS AT, with seconds, from the PC's clock and allowing for the playback speed; in a narrow window a selection's length takes its place while stopped), and peak/RMS meters.
- Always-visible Volume and Speed controls beside the meters. Volume changes only what you hear (not the file or the meters) and is remembered. Speed plays from 0.5x to 3x without changing the pitch (quick buttons for 1x, 1.25x, 1.5x and 2x; double-click the slider for 1x). Both work while audio plays, in waveform and multitrack.
- Loudness: integrated and short-term LUFS and true peak in the status bar, plus Analyze > Loudness Statistics for the whole file or a selection.
- Editing: cut, copy, paste, delete and trim, with undo/redo (the last 200 edits per file).
- Markers: press M to add one at the cursor (or, while playing, where you are listening). Markers show as mint flags across the top of the waveform (on the ruler in multitrack); click a flag to put the cursor there, drag it to move the marker, double-click it to rename it, right-click it to rename or delete it. Keys 1 to 9 jump to markers 1 to 9 (as in Reaper), Ctrl+Shift+Left / Right jump to the previous / next marker, and Shift+M renames the marker at the cursor. View > Markers List (Ctrl+Alt+M) shows them all under Files: click one to go there, double-click to rename. Markers move with cuts and pastes, can be undone, and are saved in WAV files as cue points with names (which ocenaudio, Audition and Reaper read, and PointWave reads back from their files). A multitrack project keeps its own markers in the .pwsession. In Render, tick "One file per part, split at the markers" to write one file per part: "<name> 01", then "<name> 02 - <marker name>" and so on (each part gets the loudness setting on its own; presets remember the choice).
- Selection volume (like ocenaudio): select part of a file and a small volume bar appears over it. Drag the slider (-30 to +12 dB, double-click for 0) and you hear and see the change at once, even while playing; click the check to apply it (one undo step, the same as Effects > Gain) or the X to put it back. Selecting something else drops an unapplied change, and it is never saved or rendered until applied.
- Volume envelope (the envelope button, or E): an orange line over the waveform on its own dB scale. Click the line to add a point, drag points to ramp the level down and back up (Shift+drag changes only the level), double-click or right-click a point to remove it. You hear it straight away, even while playing; it moves with cuts and pastes, can be undone, and is written into the file when you save. Edit > Apply Volume Envelope writes it in now; Edit > Clear Volume Envelope removes it.
- Effects (on the selection, or the whole file without one): Fade In/Out, Gain, Normalize, Loudness Normalize (LUFS target with a true-peak ceiling), Even Out Volume, Compressor, Limiter, Noise Gate, Reduce Noise (removes steady hiss, hum or room tone; it learns the noise from the quietest parts by itself, so you only choose Light, Medium or Strong), Filter/EQ (high-pass, low-pass, shelves, bell, notch), Reverb, Echo, Reverse, Invert Polarity, Remove DC Offset, Silence. Effects with settings have Preview, which loops up to 30 seconds of the processed audio while you adjust them. Long files are processed in the background (Esc cancels). Every effect can be undone.
- Save to WAV (16-bit, 24-bit or 32-bit float) or FLAC. Saving to MP3 is done with Render. Saving writes a temporary file first, so a failed save never damages the original. PointWave asks before closing a file with unsaved changes.
- Recording (R, the red button, or Controls > Record): records from the input chosen in Settings > Recording (Settings > Recording > Check input shows its level). Takes are written to disk as they record, as 24-bit WAV. In Waveform view with a file open, R records into that file: the take goes in at the cursor when you stop (like ocenaudio; it is selected, and Ctrl+Z takes it out). With no file open, or with Controls > Record to New File (Shift+R), the take records to a new file (in Documents\PointWave Recordings, or the folder you choose) that opens when you stop. With a selection in Waveform view, R punches in: it plays from 2 seconds before the selection, records over it, stops by itself at the end of the selection, and puts the take in place of the selection (converted to the file's rate and channels; Ctrl+Z undoes it). The take is also kept in the recordings folder. In Multitrack, click a track's R button to arm it and right-click R to choose its input (Input 1, Input 2, or Inputs 1 + 2 in stereo); every armed track records its own input at once while the other tracks play from the cursor, and each take lands on its track where it started, replacing what was under it (Ctrl+Z brings it back). With no track armed, the selected track records (click a track or one of its clips to select it), or a new track if none is selected; that track is armed only for the take, so the next take follows the selection. Takes in a saved project go in its "<project> Audio" folder. There is no monitoring: the input is never played back. Space or R stops.
- Opening files: besides WAV, MP3 and FLAC, PointWave opens compressed WAVs (IMA and Microsoft ADPCM, A-law, mu-law, MPEG layer II or III inside a WAV, as broadcast systems write), WAVs that are damaged or unfinished (a recorder that crashed, a copy cut short, chunks in an odd order), files with the wrong extension (an MP3 named .wav), and through Windows' own decoders AAC/M4A and WMA. If a file still won't open, the reason shows in the window and the details (what the file looks like and what was tried) go in Problems.log: Help > Report a Problem > Copy Details puts them on the clipboard to send.
- Render (File > Render, Ctrl+Alt+R, or the toolbar button): writes WAV (16/24/32-bit float), FLAC (16/24-bit) or MP3 (128-320 kbps, with the LAME encoder built in, split across all the processor cores), at the source rate, 44.1 kHz or 48 kHz, optionally set to a loudness (-16, -14, -23 or -24 LUFS) with true peaks under -1 dBTP. In multitrack it renders the session exactly as you hear it (mute, solo, volume and pan), with no mixdown step; otherwise it renders the current file, including its volume envelope. The last format and folder are remembered, and so are the file name and tags for each project or file. WO Automation writes the WAV WideOrbit imports (like Audition's "WO Automation for Radio": 16-bit, 44.1 kHz stereo with a Scott/WideOrbit scot chunk), with a title, artist, and the dates it may play (leave the end date blank for no end date). Opening one of these files and rendering it again keeps its tags. The file name box has the cursor as soon as Render opens (the name is selected, so just type the new one and press Enter). While it renders, the Render window shows the progress, the time left and the clock time it will be done (a first guess from the length and format, then measured as it goes), with Cancel; when it finishes it says where the file went, with Show in Folder. A render never replaces a file: if the name is taken it saves as "<name>-001", then "-002" and so on (like Reaper), and the Render window says which name it will use before you click Render. A split render moves the whole set on, so "<name>-001 01", "<name>-001 02"... Rendering reads the audio as it writes instead of building the whole mix in memory first, so a long show needs little extra memory; an hour of MP3 takes a few seconds on a fast PC (well under a minute on an office one), and setting a loudness adds about 15 seconds an hour.
- Render presets: in the Render window, set it up and click Save as Preset (for example "Guests" or "FullShow"); a preset keeps the format, quality, rate, loudness and folder. Pick a preset from the list to use it, or from File > Render Preset. Each preset is also a shortcut action, so you can put it on a key (F3, F4...): the key opens Render with that preset ready. A new install comes with Josh's two: Guests (F3) and FullShow (F4), both MP3 192 kbps at the source's rate and loudness, to the SportsTalk Guests-NEW and SportsTalkShows-NEW folders.
- VST3 plug-ins: Settings > Plug-ins (or Effects > VST3 Plug-ins > Find Plug-ins...) scans for installed VST3 effects. They then appear under Effects > VST3 Plug-ins, grouped by maker. Each one opens in its own window with Preview (live, through the plug-in), Apply and Cancel. Plug-in settings are remembered, and applying a plug-in can be undone like any other effect.
- Multitrack (the Multitrack button, or Ctrl+3): drag files from Opened Files or Explorer onto the tracks, or use File > Send to Multitrack (Ctrl+Shift+M) to add the current file, or just its selection, as a new track. The ruler labels every 10 or 15 minutes on an hour or two (finer as you zoom in), with ticks in between, and shows the time under the mouse. Stepping the cursor with the arrow keys slides the view along with it. Drag clips to move them along a track or onto another one (a clip only changes track once the mouse is well into the other lane). They snap gently to other clip edges, the cursor, markers and the start, and a white line shows the edge they caught; hold Alt to move freely, or Shift to keep them on their tracks. Dragging near the edge of the view scrolls it along. While playing, the view scrolls smoothly with the playhead, which stays in the middle (scroll away by hand and it leaves you there until the playhead comes back into view). Each track has mute, solo, volume and pan. Changes are heard straight away, even during playback. File > Export Mixdown (Ctrl+Shift+E) mixes the session into a new stereo file in Opened Files, ready to edit and save. Multitrack changes can be undone. Projects: several can be open at once, each in its own tab above the tracks (with its own undo, cursor and zoom). File > New Project (Ctrl+N) or the + button opens an empty project in a new tab (the current one stays open); Ctrl+Tab and Ctrl+Shift+Tab switch tabs; the X on a tab or File > Close Project (Ctrl+F4) closes it, asking to save first. Copy a clip in one tab and paste it in another. Opening a project opens it in a new tab (or goes to its tab if it is already open). Playback stops when you switch tabs. Crash recovery keeps the project in the current tab; in multitrack, Save (Ctrl+S) and Save As save the project as a .pwsession file that refers to your audio files. Audio that exists only in PointWave (an unsaved edit, a mixdown) is saved into a "<project> Audio" folder beside it. Open it again with File > Open Project, File > Recent Projects, File > Open, or by dropping it on the window.
- Clip editing in multitrack, as in Reaper:
  - Trim: drag a clip's left or right edge. Nothing is cut from the file, so a trimmed clip can be pulled back out again.
  - Fades: drag the round handles at a clip's top corners. Five curves are available: linear, fast, slow, S-curve and equal power. Clips that overlap on a track crossfade automatically.
  - Split at the cursor with S. Trim the selected clip's start or end to the cursor with [ and ].
  - Clip Properties (F2, or double-click a clip): type the exact position, length, start in source, fade lengths and curves, and volume. Normalize, mute and lock are there too.
  - Right-click a clip for all of these. Ctrl+C / Ctrl+X / Ctrl+V copy, cut and paste clips at the cursor, Ctrl+D duplicates, and Insert adds an audio file at the cursor.
  - Several clips at once: Ctrl+click clips to add them to the selection (Ctrl+click again takes one out), Shift+click adds, or drag a box over empty space to select every clip it touches (with Ctrl or Shift it adds to the selection). Ctrl+A selects every clip and Esc clears. Drag any selected clip and they all move together, keeping their spacing and their tracks relative to each other; Ctrl+drag moves copies and leaves the originals. Copy, cut, paste (onto the selected track, the others below it as they were), duplicate, delete, nudge, mute, lock, normalize and the right-click menu work on all of them. Clip Properties (F2) with several selected changes their volume together by so many dB, sets their fades and curves, and mutes or locks them; anything left as "Leave as is" stays as each clip has it.
  - Part of the mix: drag along the ruler to select a time range (shown as a band through the tracks). Delete, Ctrl+X and Ctrl+C then work on just that part: of the selected clips, or of every unlocked clip if none is selected. The clips are cut at the edges of the range and nothing after it moves. Ctrl+V pastes the copied part at the cursor. Ctrl+/ zooms to the range. A click on the ruler, or a plain click on a clip or on empty space, clears the range.
  - Clip volume points (E in multitrack): click a clip to add a point on its amber line, then drag points to ramp or duck it. Shift+drag changes only the level; double-click or right-click a point to remove it. The points stay on the audio when you trim or split.
  - While you drag, the exact times show beside the mouse. While you hover, the time under the mouse shows on the ruler.
  - Moving around: Tab / Shift+Tab jump between clip edges. Left / Right move the cursor; hold Shift for a fine step. Up / Down select the track above or below, and its clip at the cursor. Alt+Left / Right nudge the selected clip by 10 ms (add Shift for 100 ms). Ctrl+Up / Down or Alt+wheel make tracks taller or shorter. Ctrl+/ zooms to the selected clips. The wheel scrolls in time and Ctrl+wheel zooms around the mouse, both gliding smoothly; Shift+wheel or the wheel over the track names scrolls the tracks up and down. Click the ruler to place the cursor, and drag with the middle button to pan.
- Several parts at once, like ocenaudio: hold Ctrl and drag to add another part to the selection. Edit > Select > Select Silences selects every pause at once, and Edit > Select > Invert Selection (Ctrl+Shift+I) flips it (for example to select all the talking). Delete removes every selected part in one step (one Ctrl+Z brings them all back), and effects apply to each part. Other edits (cut, copy, trim) use the part you selected first.
- Silences: Edit > Select > Select Next Silence (Alt+S) selects the next pause after the cursor (half a second or longer, keeping 0.15 s next to the speech), so Delete removes it and Alt+S goes on to the next. Edit > Markers > Add Markers at Silences puts a marker in every pause at least 0.5-5 s long (for example between the questions of a press conference), so Render can split the file at them. What counts as silence adapts to the recording, so it works in a noisy room too.
- Even Out Volume (Effects menu, Ctrl+Alt+L): for long talk recordings where some parts are much quieter than others. It brings quiet parts up and loud parts down so the whole recording sits at one level, without bringing up pauses or room noise. It then sets the final loudness (-16 LUFS by default) with peaks under -1 dBTP. Choose Gentle, Medium or Strong; Strong is for very uneven recordings.
- Autosave and crash recovery: every minute, files and projects with unsaved changes are copied to a recovery folder (in the background). If PointWave closes unexpectedly (a crash or power cut), the next launch offers to bring them back, with their edits, markers and envelope, ready to save. A normal exit clears the copies.
- Audio output device: if the chosen output (Settings) is unplugged or missing, PointWave keeps playing through another device, says so in the status bar ("... is not connected"), keeps your choice, and switches back by itself when the device is connected again. If the output stops answering (after sleep, or a driver problem), playback stops where it was and PointWave reopens the device by itself; if the input dies while recording, the take stops and is kept.
- Crash reports: if PointWave crashes, it writes a report (version, Windows, recent actions, where it crashed) to %APPDATA%\PointWave\Crash Reports. Help > Report a Problem copies those details to the clipboard to send to Josh, or shows the reports folder. (PointWave.exe --test-crash crashes on purpose, to check this works.)
- Resizable panels: drag the gaps between the Files list, the workspace, the meters and the Volume/Speed panel. Sizes are remembered; double-click a gap to reset it.
- A modern dark interface (with a light theme), an interface size setting (100–150%) and a choice of audio output device (Settings).

## Keyboard shortcuts

These follow ocenaudio where it has an equivalent. Help > Keyboard Shortcuts (or Edit > Keyboard Shortcuts) lists every action: search by name or key, select one and click Add Shortcut (or double-click it) and press the keys, or remove them. If a key is already in use it asks first. Export saves your set as a .pwkeys file to share with another PC; Import reads a .pwkeys file, a Reaper key map (.ReaperKeyMap, from Reaper's Actions > Key map > Export) or an ocenaudio settings export (.ocensetting), and maps what PointWave has an equivalent for (Reaper render-preset scripts become render presets on the same keys). Reset All to Defaults puts back the keys below. Print Card (or Help > Print Shortcut Card) opens a one-page card of your current keys in the browser, ready to print and pin up by the board. Help > User Guide opens a short guide (open, edit, markers, record, render, multitrack, what to do when something goes wrong) with the keys as they are set on that PC.

| Action | Keys |
|---|---|
| Open | Ctrl+O |
| Close file | Ctrl+W |
| Save / Save As | Ctrl+S / Ctrl+Shift+S |
| Undo / redo | Ctrl+Z / Ctrl+Y (or Ctrl+Shift+Z) |
| Cut / copy / paste | Ctrl+X / Ctrl+C / Ctrl+V |
| Delete selection | Delete or Backspace |
| Trim to selection | Ctrl+T |
| Previous / next open file | Ctrl+Shift+[ / Ctrl+Shift+] |
| Play / stop | Space |
| Record / stop recording | R |
| Record to a new file | Shift+R |
| Pause (cursor stays where it stopped) | P |
| Cursor to playhead | / |
| Back / forward 5 seconds | Ctrl+Left / Ctrl+Right |
| Go to start / end | Home / End |
| Loop on/off | Ctrl+L |
| Select all / select none | Ctrl+A / Esc |
| Zoom in / out | Ctrl+= (or Ctrl+numpad +) / Ctrl+- |
| Zoom out fully | Ctrl+0 |
| Zoom to selection | Ctrl+/ |
| Add marker / rename marker at the cursor | M / Shift+M |
| Go to marker 1-9 | 1 ... 9 |
| Previous / next marker | Ctrl+Shift+Left / Ctrl+Shift+Right |
| Markers list | Ctrl+Alt+M |
| Scroll back / forward one screen | Page Up / Page Down |
| Volume envelope on/off | E |
| Waveform view / spectrogram view / multitrack | Ctrl+1 / Ctrl+2 / Ctrl+3 |
| Send to Multitrack | Ctrl+Shift+M |
| Render to WAV/FLAC/MP3/WO Automation | Ctrl+Alt+R |
| Export Mixdown | Ctrl+Shift+E |
| New project (in a new tab) | Ctrl+N |
| Next / previous project tab | Ctrl+Tab / Ctrl+Shift+Tab |
| Close project tab | Ctrl+F4 |
| Save project (in multitrack) | Ctrl+S / Ctrl+Shift+S |
| Delete the selected clip (multitrack) | Delete or Backspace |
| Split clips at the cursor | S |
| Trim clip start / end to the cursor | [ / ] |
| Clip properties | F2 (or Alt+Enter, or double-click) |
| Copy / cut / paste clip | Ctrl+C / Ctrl+X / Ctrl+V |
| Duplicate clip | Ctrl+D |
| Insert audio file at the cursor | Insert |
| Mute / lock clip | Alt+M / Alt+L |
| Normalize clip | Ctrl+Shift+N |
| Clip volume points on/off (multitrack) | E |
| Next / previous clip edge | Tab / Shift+Tab |
| Cursor left / right (Shift: fine step) | Left / Right |
| Track above / below (waveform: previous / next file) | Up / Down |
| Nudge clip 10 ms (Shift: 100 ms) | Alt+Left / Alt+Right |
| Taller / shorter tracks | Ctrl+Up / Ctrl+Down (or Alt+wheel) |
| Zoom to the selected clip | Ctrl+/ |
| Even Out Volume | Ctrl+Alt+L |
| Loudness statistics | Ctrl+Shift+L |
| Settings | Ctrl+, |

Mouse: click in the waveform to place the cursor, drag to select (playback then plays just the selection). The wheel zooms in and out around the mouse; Shift+wheel (or a sideways touchpad swipe) scrolls. Click or drag in the overview strip to jump around. In multitrack the wheel scrolls in time and Ctrl+wheel zooms; Shift+wheel or the wheel over the track names scrolls the tracks up and down.

## Building

See [RELEASING.md](RELEASING.md). In short: Visual Studio 2022 and CMake, then `cmake -B build` and `cmake --build build --config Release`.

## Licence

AGPLv3 (see [LICENSE](LICENSE)). MP3 encoding uses LAME 3.100 (LGPL, in third_party/lame with its licence).
