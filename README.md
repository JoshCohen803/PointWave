# PointWave

A Windows audio editor for radio production, modelled on ocenaudio.

**Download:** the latest installer is on the [Releases page](https://github.com/JoshCohen803/PointWave/releases/latest). PointWave checks for updates by itself and can install them in one click (Help > Check for Updates, or Settings > Updates).

## What it does

- Opens WAV and MP3 (File > Open, Ctrl+O, or drag files onto the window). Several files can be open at once.
- Stereo waveform with a dB scale, an overview strip and a time ruler, or a spectrogram.
- Playback with loop, a large time display with remaining time, and peak/RMS meters.
- Loudness: integrated and short-term LUFS and true peak in the status bar, plus Analyze > Loudness Statistics for the whole file or a selection.
- Editing: cut, copy, paste, delete and trim, with undo/redo (the last 200 edits per file).
- Effects (on the selection, or the whole file without one): Fade In/Out, Gain, Normalize, Loudness Normalize (LUFS target with a true-peak ceiling), Compressor, Limiter, Noise Gate, Filter/EQ (high-pass, low-pass, shelves, bell, notch), Reverb, Echo, Reverse, Invert Polarity, Remove DC Offset, Silence. Effects with settings have Preview, which loops up to 30 seconds of the processed audio while you adjust them. Long files are processed in the background (Esc cancels). Every effect can be undone.
- Save to WAV (16-bit, 24-bit or 32-bit float) or FLAC. MP3s open fine but are saved as WAV or FLAC; MP3 export isn't available yet. Saving writes a temporary file first, so a failed save never damages the original. PointWave asks before closing a file with unsaved changes.
- VST3 plug-ins: Settings > Plug-ins (or Effects > VST3 Plug-ins > Find Plug-ins...) scans for installed VST3 effects. They then appear under Effects > VST3 Plug-ins, grouped by maker. Each one opens in its own window with Preview (live, through the plug-in), Apply and Cancel. Plug-in settings are remembered, and applying a plug-in can be undone like any other effect.
- Light and dark theme, and a choice of audio output device (Settings).

Next: multitrack.

## Keyboard shortcuts

These follow ocenaudio where it has an equivalent.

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
| Pause (cursor stays where it stopped) | P |
| Cursor to playhead | / |
| Back / forward 5 seconds | Ctrl+Left / Ctrl+Right |
| Go to start / end | Home / End |
| Loop on/off | Ctrl+L |
| Select all / select none | Ctrl+A / Esc |
| Zoom in / out | Ctrl+= (or Ctrl+numpad +) / Ctrl+- |
| Zoom out fully | Ctrl+0 |
| Zoom to selection | Ctrl+/ |
| Scroll back / forward one screen | Page Up / Page Down |
| Waveform view / spectrogram view | Ctrl+1 / Ctrl+2 |
| Loudness statistics | Ctrl+Shift+L |
| Settings | Ctrl+, |

Mouse: click in the waveform to place the cursor, drag to select (playback then plays just the selection), use the wheel to scroll, and hold Ctrl with the wheel to zoom. Click or drag in the overview strip to jump around.

## Building

See [RELEASING.md](RELEASING.md). In short: Visual Studio 2022 and CMake, then `cmake -B build` and `cmake --build build --config Release`.

## Licence

AGPLv3 (see [LICENSE](LICENSE)).
