# breathline

A VST3 and standalone vocal plugin with two independently switchable stages:
**Inhale** finds inhalations and smoothly rides their volume down; **Exhale** is a
stereo-linked de-esser that softens harsh sibilants with a dynamic high shelf.
Use either stage alone, both together, or turn both off.

The **Listen** switch plays the result, everything removed by both stages, or the
original signal. Inhale starts on and Exhale starts off, preserving the sound of
existing sessions. Stage switches and amounts are automatable and saved with the session.

![breathline, listening to the result](docs/screenshots/breathline.png)

Built with JUCE 8.0.6, VST3 and standalone for Windows and macOS.

## The interface

- **Header.** Result / Removed / Original listening modes, input/output peak meters,
  gain reduction, and global Bypass. Original and Bypass play the untouched input
  with the same reported latency.
- **Inhale On/Off.** Enables the existing breath reduction stage and its four controls:
  **Reduction** (-30 to 0 dB), **Tolerance** (0�100%), **Smooth** (5�120 ms), and
  **Between phrases** (only detect inhales after a silence gap).
- **Exhale On/Off.** Enables the de-esser. **De-ess** sets the maximum high-frequency
  reduction (-18 to 0 dB; default -9 dB). Its detector compares energy above roughly
  4.5 kHz with the full signal and follows sibilants with a fast attack and smooth
  release. Both channels share the same reduction to preserve the stereo image.
  It adds no latency beyond the existing Inhale lookahead.
- **Inhale map.** Shows the last six seconds of audio with detected inhale regions
  and their full-band gain reduction. The map and inhale statistics describe Inhale;
  use Removed to hear what both stages take out.

Drag or scroll a knob to change it; double-click (or alt-click) to return it
  to its default.

| | |
|:---:|:---:|
| ![Listening to the result](docs/screenshots/breathline.png) | ![Listening to the removed signal](docs/screenshots/breathline-removed.png) |
| **Result**: the vocal with the enabled stages applied | **Removed**: everything taken out by the enabled stages |

## How Exhale works

Exhale follows high-frequency energy and its share of the full signal. Only sufficiently
loud, high-frequency-dominant material triggers reduction. A dynamic high shelf reduces
sibilants while retaining low-frequency voice content. The controls fade smoothly when
a stage is switched; both stages run before the shared listening and bypass controls.

## How Inhale decides

Every 2.7 ms the engine measures the vocal; every other hop it looks at the
spectrum. An inhale has to look like one on four counts at once:

- **Noise, not tone.** Spectral flatness and, decisively, the normalised
  autocorrelation peak. A sung note repeats; breath does not. A region with a
  repeating waveform is never touched, which is what protects sustained notes
  even at the most permissive Tolerance.
- **The right spectrum.** Energy in the 500 Hz – 2 kHz body of a breath, energy
  above 2 kHz, and a centroid below about 4 kHz. A sibilant "s" is nearly all
  high frequency with no body, so it fails; the same gate keeps a de-essed
  consonant safe.
- **The right envelope and length.** The level has to rise out of the noise bed
  and stay up for at least 45–100 ms depending on Tolerance.
- **The right context.** A gap of silence before it (when Between phrases is on),
  and a level below the phrase that surrounds it.

The gain is applied as a fade in and a fade out around the region, with the
release placed so it reaches full level exactly where the region ends — the
first sample of the next word is already untouched.

### Why there is 120 ms of delay

The plugin reports 120 ms of latency, and the host compensates for it. That
delay is what makes the result safe rather than merely fast: a decision is only
final once the region has lasted its minimum length, and every sample of that
region is still inside the delay at that moment. A region that turns out to be
too short is thrown away before any of its audio is heard, so a mis-detected
consonant is never partly attenuated. The same delay lets the fade start exactly
on the detected onset instead of wherever the detector finished.

A breath that only just clears the threshold gets a shallower cut than an
obvious one, so a borderline call is a gentle ride rather than a hole.

## Processing notes

The detectors are tuned for an individual vocal track or stem. Inhale applies a
full-band volume ride to a detected breath; Exhale applies frequency-selective
reduction to sibilants. A very long, steady noise can still resemble an inhale.
Use Removed to check what the two stages are taking away.

## Build

### Windows

The project uses the same bundled toolchain as the sibling SightLine and voxline
checkouts:

- JUCE 8.0.6 at `../SightLine/.tools/JUCE-8.0.6`
- MinGW GCC 16.2 and CMake 3.31.6 under `../SightLine/.tools`

```bash
./build.sh           # configure if needed, build the VST3 and standalone
./build.sh tests     # build and run the headless DSP checks
./build.sh smoke     # build and run the processor/editor checks + screenshots
./build.sh icon      # redraw the app icon from the interface mark
./build.sh clean     # remove build/ first
```

Outputs:

```
build/Breathline_artefacts/Release/VST3/breathline.vst3
build/Breathline_artefacts/Release/Standalone/breathline.exe
```

### macOS

`build-macos.sh` builds universal Apple Silicon + Intel VST3 and standalone
bundles for macOS 11 or newer with Apple Clang. Install the Xcode Command Line
Tools and CMake 3.22 or later, then fetch the same JUCE version the Windows
build uses:

```bash
xcode-select --install   # if the developer tools are not installed yet
brew install cmake
git clone --depth 1 --branch 8.0.6 https://github.com/juce-framework/JUCE.git .tools/JUCE-8.0.6
bash ./build-macos.sh          # build the VST3 and standalone
bash ./build-macos.sh tests    # build and run the headless DSP checks
bash ./build-macos.sh smoke    # build and run the checks and screenshots
bash ./build-macos.sh clean    # remove build-macos/ before building
```

The script builds into `build-macos/`, so a Windows build tree in `build/` is
left alone. Outputs:

```text
build-macos/Breathline_artefacts/Release/VST3/breathline.vst3
build-macos/Breathline_artefacts/Release/Standalone/breathline.app
```

`build-macos.sh tests` runs without JUCE; `build` and `smoke` need it. Set
`BL_JUCE_DIR=/path/to/JUCE` to use another checkout; without it the script
tries `.tools/JUCE-8.0.6` and then the sibling
`../SightLine/.tools/JUCE-8.0.6`. Set `BL_MACOS_ARCHITECTURES=arm64` (or
`x86_64`) for a single architecture, `JOBS=4` to limit build parallelism, or
`MACOSX_DEPLOYMENT_TARGET` for a different minimum macOS version:

```bash
BL_JUCE_DIR="$HOME/JUCE" BL_MACOS_ARCHITECTURES=arm64 bash ./build-macos.sh
```

`smoke` opens the editor to draw its screenshots, so it needs a graphical macOS
session. Copy the complete `breathline.vst3` bundle to
`~/Library/Audio/Plug-Ins/VST3/` for a DAW to scan, and `breathline.app` to
`/Applications` if you want it there. The script only builds locally: the
bundles are unsigned and not notarised, so sign and notarise them with your own
Developer ID before distributing them. The rolling GitHub release still
contains Windows builds only.

Both binaries carry the app icon. `Assets/icon.svg` is the ioline brand mark, and
its teal (`#12d6c5`) is the interface accent (`Source/ui/Theme.h`);
`Source/ui/Logo.h` holds the same drawing for the editor header.
`Source/platform/breathline.ico` is rendered from it by `Tools/IconGen.cpp` at
every Windows icon size, and `win_icon.rc` / `dll_icon.rc` embed it in the
standalone and the VST3. `./build.sh icon` redraws the `.ico` and the
`docs/screenshots/icon.png` preview.

The build script sets the MinGW force-includes and the `SIGHTLINE_MANIFEST_RC`
variable the vendored JUCE checkout needs; a direct CMake configure will not.
If JUCE is elsewhere, pass `-DBL_JUCE_DIR=...`.

## Checks

`BreathlineTests` synthesises a vocal take — harmonic phrases with vibrato, three
inhales at different levels, an "s" glued to the end of a phrase, an "s" at the
start of a word after a gap, and a constant noise bed under the whole thing — and
checks that:

- exactly the three inhales are found, each within about 20 ms of its true edges;
- every sung phrase comes out **bit-identical** to the delayed input;
- both "s" cases and the noise bed are untouched;
- the gain moves in ramps, never steps (largest step between samples: 0.0008);
- tightening the Tolerance finds fewer, opening it up still leaves the phrases
  untouched;
- Between phrases off catches a breath with no gap before it, and on rejects it;
- Result + Removed equals the input sample for sample, Original and Bypass are the
  latency-matched input (Bypass even while Removed is selected), and the
  removed monitor uses the same detections;
- the voicing gate that protects sung notes works at 44.1 to 192 kHz: the
  analysis window grows with the sample rate so it always spans about 21 ms;
- digital silence produces nothing;
- the two stages work independently and together, and disabled Inhale does not
  accumulate removal statistics;
- Exhale reduces the sibilant band while preserving low-frequency voice content,
  uses linked stereo processing, and returns to dry smoothly when disabled;
- de-essing is checked at 44.1, 48, 96, and 192 kHz.

`BreathlineSmoke` runs the real processor and editor: 120 ms latency reported to
the host, a take finding four breaths, bypass equal to the delayed input, state
round-tripping (including legacy sessions), independent stage switches and host
automation, and it writes the two screenshots above.

Not checked here: a real DAW host scan/load, a live audio device, or a full
detection run at sample rates other than 48 kHz (voicing and de-essing are
checked across rates). The VST3 is unsigned, so Windows may warn on first load.

## Layout

```
Source/core/       JUCE-free engine: FFT, frame features, detector, gain ride, de-esser, lookahead
Source/ui/         Theme, widgets, logo, the inhale map
Source/            Parameters, processor, editor
Tests/             main.cpp (headless DSP checks), smoke.cpp (plugin + screenshots)
```

## Licence

The plugin code is provided under the **AGPL-3.0**, matching the JUCE 8 AGPL
terms. A commercial JUCE licence can be used instead if you have one.
