# PointWave

A native Windows audio editor for radio production, modeled on **ocenaudio**. Built by Josh for his own use (radio spots, imaging, show edits, on-air playback). Internal and just for Josh (2026-12-22): no staff rollout, no beta channel, no code signing.

## Stack
- C++20, **JUCE** (fetched via CMake `FetchContent`), CMake build, Visual Studio 2022 (MSVC).
- Windows only for now. Keep platform-specific code isolated so macOS is possible later.
- Output is a normal desktop app (`PointWave.exe`), no web views.

## Roadmap
The original v1–v4 plan (playback, editing, effects, VST3) and multitrack are done (6.3.0, Dec 2026).
The plan to production (PointWave 7.0, target 9 Mar 2027) is in **docs/ROADMAP.md**: follow its phases in order and don't skip the hardening phase.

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
- Rounded cards (radius 5/8/12) on a neutral gray window (#2B2D31, panels #36393E; Josh 2026-12-21: "use a gray rather than black", readable for everyday use). Segoe UI, 14 px body, nothing under 12.5 px (`theme::minFontSize`); secondary text stays bright (#C4C8CE); roomy spacing.
- Colours from The Point's logo: blue accent (#2F74C9 dark, #1E5BA8 light) and red for the cursor and record (#FF5A5F dark, #C8202E light). The waveform is light blue (#4AA3F0 edges, #A8D5FF core) on a deep navy card (#1C2836); the selection is a lighter blue band with a white waveform.
- Toolbar: line icons; a transport capsule with a large round Play button; a time readout card (position, remaining, selection); a segmented Waveform/Spectrogram/Multitrack switch.
- Multitrack tracks each get their own colour (`theme::trackColour`).
- Settings > Appearance > Interface size (100–150%) uses the global scale factor.
- All colours and sizes live in `src/ui/Theme.h`. Standard widgets are drawn by `src/ui/PointWaveLookAndFeel.h`.
- App icon: `resources/icon.png` and `icon.ico` (a logo-blue-to-navy tile with white waveform bars, the tallest one logo red), made by `resources/make-icon.ps1` and `make-ico.ps1`.

## Priorities
- Playback must never glitch: keep the audio thread lock-free and do no allocation or file I/O on it.
- Get it working before adding features. Match ocenaudio's behavior before inventing new things.

## Workflow
- Build with CMake (`cmake -B build` then `cmake --build build --config Release`). Keep the project building after every change.
- Commit to git after each working step with a clear message.
