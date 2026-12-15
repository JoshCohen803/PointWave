# Releasing PointWave

The version lives in **one place**: the `project(PointWave VERSION x.y.z ...)` line in
`CMakeLists.txt`. The app (Help > About, the updater), the installer and the git tag all
use it.

## Cutting a release

1. Bump the version in `CMakeLists.txt`, for example `0.1.0` to `0.2.0`.
2. Build and run it locally to make sure it works:
   ```
   cmake -B build
   cmake --build build --config Release
   ```
3. Commit and push:
   ```
   git commit -am "Release 0.2.0"
   git push
   ```
4. Tag that commit with the same version, prefixed with `v`, and push the tag:
   ```
   git tag v0.2.0
   git push origin v0.2.0
   ```

Pushing the tag starts the **Release** workflow (`.github/workflows/release.yml`). It:

- checks that the tag matches the version in `CMakeLists.txt` (and fails if not),
- builds PointWave in Release mode,
- builds the Inno Setup installer `PointWave-0.2.0-Setup.exe` plus a `.sha256` checksum,
- publishes a GitHub Release with both files attached and auto-generated notes.

Watch it with `gh run watch`, or on the repo's **Actions** tab. When it's done, the release
is at `https://github.com/JoshCohen803/PointWave/releases`.

## How users get the update

The in-app updater checks the repo's **latest release** on launch and every few hours.
If the release version is newer than the running app, it shows an "update available" bar.
Updating downloads the `*-Setup.exe` asset, checks it against the `.sha256` file, waits
until playback has stopped, then runs the installer with `/VERYSILENT /RELAUNCH`, which
installs over the top and restarts PointWave.

So, for an update to reach users:

- the release must **not** be a draft or a pre-release (those aren't "latest"),
- the asset names must stay `PointWave-<version>-Setup.exe` and `.sha256`,
- the repo must be readable without logging in (public), or the update check fails.

## Building the installer locally

Install [Inno Setup 6](https://jrsoftware.org/isinfo.php) (`winget install JRSoftware.InnoSetup`),
re-run `cmake -B build` so CMake finds it, then:

```
cmake --build build --config Release --target installer
```

The installer is written to `build/installer/`.

## If something goes wrong

- **"Tag vX does not match CMakeLists.txt version Y":** you tagged without bumping (or
  bumped without tagging the right commit). Delete the tag
  (`git tag -d vX && git push origin :refs/tags/vX`), fix the version, commit, and tag again.
- **Bad release already published:** don't delete or reuse a version number, since users may
  already have it. Fix the problem and release the next patch version instead.
- **Never change `AppId`** in `installer/PointWave.iss`. Windows uses it to treat new
  installs as upgrades of the same app.
