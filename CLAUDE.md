# PointWave

A native Windows audio editor for radio production, modeled on **ocenaudio**. Built by Josh for his own use first (radio spots, imaging, show edits, on-air playback), possibly shared with station staff later.

## Stack
- C++20, **JUCE** (fetched via CMake `FetchContent`), CMake build, Visual Studio 2022 (MSVC).
- Windows only for now. Keep platform-specific code isolated so macOS is possible later.
- Output is a normal desktop app (`PointWave.exe`), no web views.

## Roadmap (do not skip ahead)
1. **v1 – Playback** (current)
2. v2 – Editing (cut/copy/paste/delete, fades, normalize, undo/redo, save/export)
3. v3 – Built-in effects
4. v4 – VST3 plugin hosting
Later: multitrack mode, cart player (hotkey buttons for user-assigned files).

## v1 scope
- Open **WAV and MP3** (File > Open, Ctrl+O, drag-and-drop). Multiple files stay open.
- **Opened Files** sidebar (left): icon, filename, format, duration; click to switch files.
- Main view: **stereo waveform** (one lane per channel, labeled #0/#1), filled waveform style, dB scale on the right (+0, -3, -6, -12, -inf), **overview strip** across the top, time ruler along the bottom.
- **Spectrogram** view, toggled from the toolbar.
- Transport: play, stop, rewind, fast-forward, loop selection. Click in the waveform to set the playhead, drag to select a region. Space bar = play/stop.
- Zoom in/out/fit, scroll.
- **LCD-style time display** in the toolbar: position, plus **remaining time (countdown)**.
- **Peak/RMS meters** (vertical, segmented LED style) on the right.
- **LUFS loudness** (integrated, short-term, true peak) shown in the status bar.
- Status bar: playback state, sample rate/bit depth/channels/format, length, loudness, output device.
- **Settings**: Windows audio output device selector (no ASIO needed).
- **Light and dark theme** toggle.
- Keyboard shortcuts follow **ocenaudio** conventions.
- Mode switch in the toolbar ("Waveform" / "Multitrack"); Multitrack can be a placeholder in v1.

## Look and feel
PointWave has its own design, not ocenaudio's or Reaper's (Josh's request, 2026-12-15: "more modern... its own distinct UI").
- Dark-first with a light theme. The classic menu bar (File, Edit, View, Controls, Effects, Generate, Analyze, Help) stays.
- Rounded cards (radius 5/8/12) on a near-black window; Segoe UI with larger type (14 px body); roomy spacing.
- Violet accent (#7C6CFF dark, #5F4CF0 light). The waveform is a cyan-teal gradient (#1FB6C9 edges, #6FF0D6 core); the selection turns lavender.
- Toolbar: line icons; a transport capsule with a large round Play button; a time readout card (position, remaining, selection); a segmented Waveform/Spectrogram/Multitrack switch.
- Multitrack tracks each get their own colour (`theme::trackColour`).
- Settings > Appearance > Interface size (100–150%) uses the global scale factor.
- All colours and sizes live in `src/ui/Theme.h`. Standard widgets are drawn by `src/ui/PointWaveLookAndFeel.h`.
- App icon: `resources/icon.png` and `icon.ico` (a violet-to-teal tile with white waveform bars), made by `resources/make-icon.ps1` and `make-ico.ps1`.

## Priorities
- Playback must never glitch: keep the audio thread lock-free and do no allocation or file I/O on it.
- Get it working before adding features. Match ocenaudio's behavior before inventing new things.

## Workflow
- Build with CMake (`cmake -B build` then `cmake --build build --config Release`). Keep the project building after every change.
- Commit to git after each working step with a clear message.
