# TrackLens

TrackLens is a free Windows and macOS VST® plugin (VST3) and standalone app that analyzes a local WAV, FLAC, or MP3 file for its dominant BPM, global major/minor scale, and beat-aligned chord progression. Analysis runs in a local Python worker and never blocks the DAW audio thread.

## Install

Download the installer, run it, then rescan plugins in your DAW.

- **[Windows](https://github.com/pluginsbydom/tracklens/releases/latest/download/TrackLens-Setup.exe)**: 64-bit Windows 10 or 11. The installer is not code-signed, so Windows may warn about an unknown publisher.
- **[macOS](https://github.com/pluginsbydom/tracklens/releases/latest/download/TrackLens-macOS.pkg)**: macOS 14 or newer on Apple Silicon. The installer is not signed with an Apple Developer ID, so macOS blocks it at first: open it once, then go to **System Settings > Privacy & Security** and click **Open Anyway**.

Older versions and SHA256 checksums are on the [Releases](https://github.com/pluginsbydom/tracklens/releases) page.

## Workflow

1. Drop a song or loop onto TrackLens.
2. Review BPM, scale, confidence, and the chord timeline.
3. Preview the source and click the timeline to seek.
4. Choose detected, half-time, or double-time BPM.
5. Export root-position chord MIDI for FL Studio.
6. Click **Find main chords** to re-analyze the source and show a compact main-chord summary above the timeline (for example, **Am F C G**).

The main-chord pass uses stronger smoothing to reduce fleeting chord changes, then searches for recurring sequences with similar timing. It returns one estimated progression of 2–8 chord positions (often 3–6), preserving repeated chord positions within a phrase. This is a chorus candidate based on harmonic repetition, not a guaranteed chorus detector: a repeated verse or backing loop can also be selected. If no reliable repeated progression is found, it lists up to eight dominant chords by prominence, drawn as separate blocks rather than joined ones; silence or weak harmony produces an unavailable result. The full timeline and MIDI export still cover the whole song. Main-chord results are cached separately and restored with the project. Cancelling or failing a re-analysis keeps the previous result visible.

Very short, silent, or weakly rhythmic material may report unavailable BPM or harmony instead of guessing. Preview transport is independent from the FL Studio timeline, and v1 assumes a single global tempo and 4/4 for MIDI export.

## Set up and build

Requires Windows 10/11 x64, Visual Studio 2022 with the C++ workload, CMake 3.24+, Python 3.11, and Git. CMake fetches JUCE 9.0.2 independently for this repository. Scripts can use the workspace's shared portable tools in `../.tools/`; the plugin's virtual environment lives in `.venv/`.

From this repository folder (`tracklens`) in PowerShell:

```powershell
./scripts/bootstrap-worker.ps1
./scripts/build.ps1
```

Artifacts are written under `build-ninja/TrackLens_artefacts/Release`.

A normal build only runs an installed worker. To run the worker script from this checkout instead, use `./scripts/build.ps1 -DevWorker`. Never share that build.

## Build the installer

Needs [Inno Setup 6](https://jrsoftware.org/isinfo.php) (`winget install JRSoftware.InnoSetup`) and a worker environment made by `bootstrap-worker.ps1`:

```powershell
./scripts/build-installer.ps1
```

The result is in `installer/build/out`.

## Release a version

Every push is built and tested, but nothing is released until someone starts it:

1. Raise the version in `CMakeLists.txt` and push it to `master`.
2. Run the **Release** workflow from the Actions tab, or `gh workflow run release.yml`. It builds both installers into a draft release.
3. Try the installers in a DAW, then publish the draft.

## Test

```powershell
./scripts/test.ps1
```

To see the window in all its states without a DAW, render it to PNG files:

```powershell
./build-ninja/TrackLensUiSnapshot_artefacts/Release/TrackLensUiSnapshot.exe snapshots
```

To exercise a licensed real audio file:

```powershell
./scripts/test.ps1 -RunAudioSmokeTest -AudioFile "C:\path\to\song.wav"
```

## Package and install

```powershell
./scripts/package-worker.ps1
./scripts/install-vst3.ps1 -InstallWorker
```

The per-user VST3 is installed below `%LOCALAPPDATA%\Programs\Common\VST3`, the worker (an `.exe` plus its `_internal` folder) below `%APPDATA%\TrackLens\worker`, and analysis caches below `%APPDATA%\TrackLens\cache`.

## macOS

Needs an Apple Silicon Mac with macOS 14 or newer, the Xcode command line tools, and `brew install cmake ninja python@3.11`. Each PowerShell script has a shell version:

```sh
./scripts/bootstrap-worker.sh
./scripts/build.sh               # add --dev-worker to run the worker from this checkout
./scripts/test.sh
./scripts/package-worker.sh
./scripts/install-vst3.sh --worker
./scripts/build-installer.sh     # makes installer/build/out/TrackLens-macOS.pkg
```

The per-user VST3 goes to `~/Library/Audio/Plug-Ins/VST3`, and the worker and cache below `~/Library/Application Support/TrackLens`. To remove what the installer added:

```sh
sudo rm -rf /Applications/TrackLens.app /Library/Audio/Plug-Ins/VST3/TrackLens.vst3 "/Library/Application Support/Plugins by Dom/TrackLens"
```

## Worker protocol

The worker accepts one newline-delimited request containing `jobId`, `inputPath`, `outputDir`, optional `force`, and optional `analysisMode` (`full` or `mainChords`). It emits `progress`, `complete`, or `error` events. Complete results point to a versioned JSON manifest containing source metadata, tempo, beats, scale, and chord segments. Main-chord mode also writes `mainChords` with its kind (`repeated`, `dominant`, or `unavailable`), chord positions, source occurrence ranges, and a heuristic confidence score. Older manifests without this optional summary remain readable.

TrackLens uses librosa 0.11 with a transparent chroma/template decoder. It does not include pretrained research chord models.

## License

TrackLens's source code is under the [MIT license](LICENSE). It builds with JUCE under the AGPLv3, so the built plugin, app and installer are distributed under the [AGPLv3](installer/AGPL-3.0.txt). If you want to ship a closed-source build, you need your own [JUCE license](https://juce.com/get-juce/).

The Gabarito typeface is built in under the [SIL Open Font License](assets/fonts/OFL.txt).

The installer includes every third-party license. VST is a registered trademark of Steinberg Media Technologies GmbH.
