# breathline

A VST3 and standalone plugin that finds the inhalations in a vocal track and
rides their volume down, leaving everything else alone. It is not a de-esser and
not a gate: a de-esser works on frequency and a gate works on level, while an
inhale is a *noise-shaped event in a gap* and has to be recognised as one.

The whole point is confidence, so it has a **Listen** switch: play the result, or
play only what was taken away, and hear for yourself that no word lost its
consonant and no note lost its attack.

![breathline, listening to the result](docs/screenshots/breathline.png)

Built with JUCE 8.0.6, VST3 and standalone for Windows.

## The interface

- **Header.** The **Listen** switch (Result / Removed / Original), the meters,
  and **Bypass**. The meters show input and output peak level and **GR**, the
  gain being taken from the inhale you are hearing (0 to -30 dB). Bypass always
  plays the untouched input, whatever Listen is set to, still delayed so it
  stays in time. The line under the name shows the reported delay compensation
  and the sample rate.
- **Three controls.**
  - **Reduction** — how far an inhale is pulled down at its peak, -30 to 0 dB.
  - **Tolerance** — how eagerly the detector looks. It is set at 58 % by
    default, which is the point where a normal take's breaths are all found and
    consonants still are not. Turn it up for soft, breathy takes; down if a
    fricative gets caught.
  - **Smooth** — the fade at each end, 5 to 120 ms. This is what makes the
    reduction a volume ride instead of a cut.
- **Between phrases** — on by default. Only a noise event that follows a real gap
  of silence can be an inhale. Switch it off to also reduce breaths taken
  mid-phrase, between two words.
- **Inhale map.** The last six seconds of the vocal, scrolling with what you
  hear: the waveform, an amber band over every region the detector called an
  inhale, and a lane underneath showing how much gain was taken and where, in
  dB from 0 at the top to -30 at the bottom. A dashed amber line marks the
  Reduction setting; a borderline breath is cut less than that. The header of
  the map counts what it has found and how many seconds it removed.
  Drag or scroll a knob to change it; double-click (or alt-click) to return it
  to its default.

| | |
|:---:|:---:|
| ![Listening to the result](docs/screenshots/breathline.png) | ![Listening to the removed signal](docs/screenshots/breathline-removed.png) |
| **Result**: the vocal with its inhales ridden down | **Removed**: only the inhale signal, for checking nothing else went with it |

## How it decides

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

## What it does not do

- It reduces the *whole voice* during a breath, not a frequency band. That is
  deliberate: an inhale is broadband, and a high-pass or a dynamic EQ leaves the
  low half of it behind.
- It works on one vocal at a time. On a full mix it will still find noise events,
  but the gap and level rules are tuned for a vocal track or stem.
- It does not learn, and it has no presets. There is one decision to make
  (Tolerance) and one switch (Between phrases).
- A very long, perfectly steady noise — a held "shhh", a noisy costume — can read
  as one long breath. The Removed monitor makes that obvious in one listen.

## Build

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

Both binaries carry the app icon. `Source/platform/breathline.ico` is drawn from
the same bars as the editor header (`Source/ui/Logo.h`) by `Tools/IconGen.cpp` at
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
- digital silence produces nothing.

`BreathlineSmoke` runs the real processor and editor: 120 ms latency reported to
the host, a take finding four breaths, bypass equal to the delayed input, state
round-tripping, and it writes the two screenshots above.

Not checked here: a real DAW host scan/load, a live audio device, or a full
detection run at sample rates other than 48 kHz (only the voicing measurement is
checked across rates). The VST3 is unsigned, so Windows may warn on first load.

## Layout

```
Source/core/       JUCE-free engine: FFT, frame features, detector, gain ride, lookahead
Source/ui/         Theme, widgets, logo, the inhale map
Source/            Parameters, processor, editor
Tests/             main.cpp (headless DSP checks), smoke.cpp (plugin + screenshots)
```

## Licence

The plugin code is provided under the **AGPL-3.0**, matching the JUCE 8 AGPL
terms. A commercial JUCE licence can be used instead if you have one.
