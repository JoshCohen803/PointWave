# PointWave: road to production

Goal: PointWave installed on the station's production computers, used daily by Josh and staff
for spots, imaging and show edits, without anyone needing to call Josh.

Target: **PointWave 7.0, the first production release, on Tuesday 9 March 2027.**

Current state (18 Dec 2026): version 6.3.0. Playback, editing, effects, VST3, multitrack with
sessions, volume envelope, playback speed and render to WAV/FLAC/MP3 all work and are released
through the in-app updater. Automated checks cover loudness, effects, multitrack, time
stretching, envelopes and rendering.

## What "production-ready" means here

A release is ready for station PCs when all of these are true:

1. **It installs cleanly** on a fresh Windows 10 and Windows 11 PC, with no SmartScreen
   "unknown publisher" block, and without needing Josh there.
2. **It doesn't lose work.** A crash or power cut costs at most a minute of edits; there is
   autosave and recovery on the next launch.
3. **It handles real show files.** A 4-hour stereo show opens, edits, plays and renders on an
   8 GB PC without running out of memory.
4. **Playback never glitches**, including when the audio device changes or disappears
   (USB interface unplugged, Bluetooth, sample-rate change).
5. **Updates can't break the station.** Staff get only tested releases; Josh can test new
   versions first.
6. **Staff can learn it alone**: a short guide and a shortcut card.
7. **Two weeks of real use by 2-3 staff** with no data loss and no open "can't work" bugs.

## Phases and schedule

Weeks start on Mondays. Each phase ends with a release through the updater, so Josh can try
each piece on real work as it lands.

### Phase 1: finish the features Josh asked for (21 Dec - 3 Jan)

The holiday fortnight. Smaller releases, one feature at a time.

| Feature | Notes |
|---|---|
| Multitrack clip editing | **Done in 6.4 (21 Dec):** trim by dragging clip edges, fade handles with five curves, automatic crossfades where clips overlap, clip volume, mute and lock, split (S), trim to cursor ([ ]), Clip Properties (F2), clip copy/paste/duplicate, Insert file at cursor, times shown while dragging and hovering. Also New Project, Recent Projects, Ctrl+S saves the project, and resizable panels (Josh's requests that day). **Done in 6.5 (21 Dec):** clip volume points for ducking, track heights, keyboard navigation (clip edges, tracks, nudge), ruler scrub, middle-drag pan, and Effects > Even Out Volume (an automatic leveler for long, uneven talk recordings). |
| Markers | **Done in 6.10 (22 Dec):** M adds, flags to click/drag/rename, 1-9 and Ctrl+Shift+Left/Right jump, Markers list (Ctrl+Alt+M), undo, WAV cue points (read and written), session markers. Split a render at markers done in 6.11. Planned: Add (M), name, jump between (shortcuts), list panel; saved alongside the file and in sessions; can split a long show at markers when rendering. |
| Recording | **Done in 6.8 (22 Dec):** input device and level check in Settings > Recording, R and the red button, live waveform and input meters, multitrack recording onto armed tracks (each with its own input, several at once) while the others play, takes replace what was under them, written to disk as it records, no monitoring (Josh: not needed). Punch-in over a selection in Waveform view done in 6.12 (2 s pre-roll, stops at the selection end). Was: punch-in over a selection in Waveform view. Planned: Input device and channel choice in Settings, record button and R shortcut, live waveform and meters while recording, record into a new file or punch in over a selection. Written to disk as it records (a crash keeps the take). |

Release: **6.4 (fades), 6.5 (markers), 6.6 (recording)**.

### Phase 2: workflow and polish (4 Jan - 17 Jan)

| Item | Notes |
|---|---|
| Shortcuts panel | **Done in 6.9 (22 Dec):** Help > Keyboard Shortcuts, with search, add/remove keys, conflict check, reset, export/import (.pwkeys), and import from Reaper and ocenaudio exports. Planned: Settings > Shortcuts: every action in a filterable list (like Reaper's Actions), assign or clear any key, reset to defaults, export/import so every station PC can share one set. |
| Render presets | **Done in 6.9 (22 Dec):** Save as Preset in Render, File > Render Preset, each preset an action for a key; loudness target in Render (true peak -1 dBTP). Planned: Named presets ("FullShow", "Guests", "Spot :30") with format, bitrate, rate, loudness target (e.g. -16 LUFS), true-peak ceiling and folder. Each preset is an action you can put on a key (F3, F4...). |
| UI overhaul | Josh (18 Dec): "the UI still needs some MAJOR work". Start with his list of what feels wrong, then a full pass: layout, sizes, readability, what's always visible, how editing feels. Also the windows still in the old styling (effect dialogs, VST3 plug-in window, update bar, Settings tabs), the light theme and 115/130% sizes. May need more than this fortnight; if so it takes time from Phase 1, not from hardening. |
| Cart player (decide) | Soundboard of hotkey buttons. Only if staff need it before rollout; otherwise it moves after 7.0. |

Release: **6.7 (shortcuts and presets), 6.8 (polish)**.

### Phase 3: make it solid (18 Jan - 31 Jan)

No new features. This is the work that makes it safe on other people's PCs.

| Item | Why |
|---|---|
| Autosave and crash recovery | **Done in 6.13 (22 Dec):** changed files (32-bit float WAV with markers) and the project copied to %APPDATA%\PointWave\Recovery every minute in the background; recover or discard on the next launch after a crash. Long files: each autosave writes the whole file, so revisit with the disk-backed cache. Planned: Edits (undo history and envelope) and sessions saved to a recovery folder every minute; on the next launch after a crash, offer to restore. |
| Crash reports | **Done in 6.14 (22 Dec):** crash report file (version, Windows, CPU, memory, last 30 actions, exception, stack) and Help > Report a Problem (copy details, show reports). Planned: Write a crash log (version, Windows build, last actions) to a file the user can send Josh; Help > Report a Problem opens it. |
| Long files | Today the whole file is held in memory as 32-bit float: a 4-hour stereo show at 48 kHz needs about 5.5 GB, plus undo copies. Keep audio in a disk-backed cache and load on demand, so memory stays flat whatever the length. Test with 1, 4 and 8-hour files. |
| Audio device robustness | **Started in 6.15 (22 Dec):** the chosen output is kept while it is unplugged (JUCE plays through a stand-in), the status bar says so, and PointWave switches back when it returns; switching back is untested with real hardware. **6.17 (22 Dec):** a watchdog notices when the output stops answering (sleep/wake, driver hiccup) or there is none: playback stops where it was, the status bar says so, and the device is reopened every 3 s until it answers (checked with --test-device-loss). A take stops (and is kept) if the input dies or restarts mid-recording (not yet tried with a real unplug). Rate changes were already handled (playback resamples to the device rate). Still to do: try it on real hardware, Windows switching the default device. Planned: Survive unplugging the interface, the device's rate changing, Windows switching default device, and sleep/wake, without crashing or stuck playback; show the problem in the status bar and recover. |
| Performance pass | **Measured 22 Dec (6.18)** with a 1-hour stereo file (`PointWaveTests bench <file>`): startup 0.8 s to the window; opening a WAV 0.8 s, an MP3 5.5 s (JUCE's single-threaded decoder); loudness and true peak 7.1 s, now 1.1 s (true peak split across cores, results identical to the serial meter); memory 1.2 GB per hour (see Long files). Spectrogram and waveform drawing don't grow with length (one FFT per pixel column; mipmapped peaks). Still to do: multitrack with 20+ clips. Planned: startup time, opening long MP3s, waveform drawing at full zoom-out, multitrack with 20+ clips. |

Release: **6.9**.

### Phase 4: ready to deploy (1 Feb - 14 Feb)

| Item | Notes |
|---|---|
| Code signing | Sign the app and installer so Windows shows "PointWave" as a known publisher instead of a SmartScreen warning. Cheapest route for one person: Azure Trusted Signing (about $10/month), wired into the release workflow. **Needs Josh: an Azure account and identity check, about a week to approve.** Start this in January. |
| Stable and beta update channels | **App side done in 6.20 (22 Dec):** Settings > Updates > Channel (Stable / Beta); Stable ignores releases marked pre-release on GitHub. Releases are still all published as stable, so nothing changes until Josh decides how betas get marked. Station PCs follow "stable"; Josh's PC follows "beta" (GitHub pre-releases). A release goes to stable only after Josh has used it. Settings > Updates gets the choice. |
| Release safety | **Partly done (22 Dec):** the tag check was already there; releases now run every test suite before publishing. **Rollback done in 6.20:** Settings > Updates > Go back to an earlier version lists the last 10 releases and reinstalls the chosen one (download, checksum, silent install). Planned: CI refuses a tag that doesn't match the version in CMakeLists.txt (what went wrong with 6.1.0), runs every test suite before publishing, and keeps the previous installer for rollback. |
| Installer | **Started in 6.22 (22 Dec):** .pwsession opens in PointWave on double-click and PointWave is under "Open with" for WAV/MP3/FLAC (per-user registry, no admin); the installer refreshes the icon cache. Silent install (`/VERYSILENT`) already works (the updater uses it). Still to do: test an all-users install, clean uninstall check. Planned: Option to install for all users (per-machine, for IT); file associations for .pwsession and "Open with PointWave" for WAV/MP3/FLAC; silent install switch for IT (`/VERYSILENT`); clean uninstall. |
| Clean-machine testing | Fresh Windows 10 22H2 and Windows 11 VMs (or spare PCs): install, open, edit, record, render, update, uninstall. Checklist in docs/TESTING.md. |
| Help | **User guide done in 6.19 (22 Dec):** Help > User Guide opens a 2-page guide for staff (open and play, edit, markers, record, render, multitrack, if something goes wrong) with the keys as set on that PC. Planned: a 2-3 page guide (Help > User Guide). **Shortcut card done in 6.16 (22 Dec):** Help > Print Shortcut Card (and Print Card in the shortcuts window) opens a one-page card of the current keys, grouped by menu. |

Release: **7.0 beta 1** (beta channel only).

### Phase 5: station beta (15 Feb - 7 Mar)

- Install on 2-3 production PCs for staff who volunteer, on the beta channel.
- Feature freeze: only bug fixes.
- A simple way to report problems: Help > Report a Problem, plus a shared list Josh reviews weekly.
- Weekly beta releases with fixes.
- Exit criteria: two weeks with no data loss, no crash without recovery, and no open bug that stops someone working.

### Phase 6: production release (9 Mar 2027)

- **PointWave 7.0** published to the stable channel.
- Installed on all production PCs (by IT with the silent installer, or by hand).
- Afterwards: monthly stable releases; beta channel for anything new.

## After 7.0

In rough order, depending on what staff ask for: cart player (if not done earlier), batch
processing (loudness-normalise a folder of spots), MP3 tag editing, CD/ISRC metadata,
noise reduction, macOS build.

## Decisions Josh needs to make

| Decision | By | Why it matters |
|---|---|---|
| Buy code signing (Azure Trusted Signing, about $10/month) | Mid January | Without it, every station PC shows a SmartScreen warning and IT may block the install. Approval takes about a week. |
| How many PCs, which Windows versions, and do users have admin rights? | End of January | Decides per-user vs per-machine install and whether IT does the rollout. |
| Longest file staff edit (full shows?) | Before Phase 3 | Sets the long-file target (4 h assumed). |
| Is the cart player needed for rollout? | Mid January | It's about a week of work. It goes in Phase 2 if needed, otherwise after 7.0. |
| Who are the 2-3 beta users? | Early February | Phase 5 needs them. |
| Licence for station use | Before rollout | PointWave is AGPLv3 (as JUCE requires for free use). Internal station use is fine; if it is ever given to other stations, they get the source too. A commercial JUCE licence would be needed to change that. |

## Risks

- **Long-file memory** is the biggest technical change left (Phase 3). If it slips, 7.0 ships with
  a documented file-length limit rather than late.
- **Recording** touches the audio thread; it gets its own release and a week of Josh's use before
  Phase 3 starts.
- **Holidays and station schedule** can move dates; phases keep their order, and the date
  moves rather than skipping hardening.
