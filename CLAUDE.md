# CLAUDE.md — L.U.P.P

Guide for Claude Code sessions in this repo. Read this first.

## The project

**L.U.P.P** ("Level, Unity & Precision Plugin", and a pun on *lupp* = magnifying loupe) is a JUCE 8 VST3
reference / A-B plugin for mixing and mastering, inspired by ADPTR Metric AB but meant to be nicer and better.
It goes last on the master bus. The user drags in reference tracks and switches between the mix (A) and a
reference (B) with matched loudness, plus analysis pages.

- Owner: Rasmus. The plugin company is **Little Red Cabin** (`COMPANY_NAME`, shown under the logo). **Talk to him in Swedish.** The README is in Swedish.
- Code, comments, UI text and error messages are in **English** (see "Gotchas").
- Main target: Windows + REAPER. VST3 and Standalone.
- Repo: github.com/HappyfaceZzZ/L.U.P.P, branch `main`.
- He likes it "riktigt vass": test thoroughly, no regressions, polished UI.

## Build (Windows)

Developer Command Prompt for VS, from the repo root:

```bat
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUPP_BUILD_TESTS=ON
cmake --build build --target LUPP_VST3 LoudnessTest ProcessorTest RobustnessTest LuppHostTest LuppScreenshots
```

- JUCE 8.0.18 is fetched with FetchContent. `-DJUCE_DIR=...` uses a local copy instead.
- Output: `build/LUPP_artefacts/Release/VST3/L.U.P.P.vst3`.
- CMake target `LUPP`, PRODUCT_NAME "L.U.P.P", plugin code `Lupp`, manufacturer code `Rsms`.
  **Never change the plugin/manufacturer codes**, or hosts lose saved projects.
- Fonts are embedded with `juce_add_binary_data(LuppFonts ...)` (namespace `LuppFonts`).

## Tests (run them all after every change)

```bat
build\LoudnessTest.exe
build\ProcessorTest.exe
build\RobustnessTest.exe
build\LuppHostTest_artefacts\Release\LuppHostTest.exe "build\LUPP_artefacts\Release\VST3\L.U.P.P.vst3"
pluginval.exe --strictness-level 10 --validate "build\LUPP_artefacts\Release\VST3\L.U.P.P.vst3"
```

Exact exe paths can vary with the generator, so check `build/` if a path is wrong.

- `LoudnessTest`: EBU Tech 3341/3342 cases at 44.1/48/96 kHz.
- `ProcessorTest`: the whole processor without a DAW (loading, resampling, matching, A/B, monitor modes,
  spectrum, state).
- `RobustnessTest`: the big one. It covers sample-exact sync, click-free transitions, true peak, stereo,
  streaming targets, loops/cues, blind test, compare model, odd hosts and a multithreaded stress test.
- `LuppHostTest`: loads the built .vst3 like a DAW does (sample rates x block sizes, random params,
  state round trip, bit-exact offline, 8 instances).
- Earlier, all tests were also run clean under ASan/UBSan and TSan on Linux. Keep the audio thread clean.
- New features get new tests in `RobustnessTest` (or `ProcessorTest`).

## Screenshots and promo images

```bat
build\LuppScreenshots.exe <outdir> "<mix.wav>" "<ref1.wav>" "<ref2.wav>" ...
python tools/compose.py <outdir> <promo_out>
```

- `LuppScreenshots` plays audio through the plugin and renders every page at 2x
  (`01_compare.png` .. `11_blind.png`, editor 1440x940).
- `tools/synth_songs.py` synthesizes demo songs. `tools/compose.py` builds the hero, feature and overview
  images (it needs Inter fonts; the path is set in `FONTS`).
- `docs/images/hero.png` and `overview.png` are used by the README.
- **Look at the screenshots after every UI change.** That is how layout bugs get caught.

## Architecture

```
Source/
  PluginProcessor.*     audio engine: sync to DAW transport, A/B, loudness match, monitor modes,
                        band isolation, loop/cues, blind swap, histories, state
  PluginEditor.*        main window: ABSwitch, MeterPanel x2, ReferenceList, tabs + pages, top/status bars,
                        shortcuts, blind test and help overlays, save image, window size memory
  ReferenceLibrary.*    up to 16 references; analysis and loading on a background thread, spinlock swap,
                        crossfade on switch, loop region, cues, relink, serialized profiles/histories
  dsp/LoudnessMeter.h   EBU R128 (momentary, short-term, integrated with gating, LRA), real-time safe
  dsp/TruePeak.h        4x oversampling always (16 taps/phase), dBTP
  dsp/SpectrumCore.h    8192 FFT -> 320-point log grid 20 Hz-20 kHz, long-term profiles (pan/corr/width/M/S/dyn)
  dsp/SpectrumAnalyser.h  live A/B analysis thread, lock-free FIFO (raw memory, not AudioBuffer)
  dsp/History.h         TimelineHistory: atomic slots, 10/s, 60 min (Momentary, ShortTerm, Psr, Peak)
  dsp/StreamingTargets.h  Spotify/Apple/YouTube/TIDAL/Amazon/Deezer normalization rules
  dsp/BandIsolator.h    Linkwitz-Riley 24/48 solo/mute of a band
  dsp/CompareModel.h    7 bands (Sub..Air): tone/width/dynamics/phase, score, suggestions (no GUI deps)
  ui/ViewData.*         shared data hub for all pages; ViewSettings stored in params.state; snapshots
  ui/BandController.*   band isolation gestures on every frequency graph
  ui/GraphUtils.h       graph drawing helpers (namespace graph)
  ui/Pages.*            PageTabs, Compare, Playback, Correlation, Stereo Image, Dynamics, Loudness
  ui/AnalyserPanel.*    Spectrum page (Pro-Q style: overlay/split, live/average, tilt, smoothing, corridor)
  ui/Overlays.*         BlindTestPanel, HelpOverlay
  ui/Theme.h            the look: palette, embedded fonts, drawKey(), LookAndFeel
Resources/fonts/        Inter + JetBrains Mono (SIL OFL, licenses included)
Scripts/LUPP_ToggleAB.lua  REAPER script to toggle A/B
Tests/                  see above
tools/                  synth_songs.py, compose.py
```

Parameters (APVTS, `ParamIDs`): ab, monitor, matchMode, target, offset (-600..600 s), bandOn/Mode/Low/High/Slope,
refMode (Sync/Loop), streamPreview. Page order: Compare=0, Playback, Spectrum, Correlation, Stereo, Dynamics, Loudness.

Threading rules: no locks or allocation on the audio thread. GUI <-> audio goes through atomics and lock-free FIFOs.
Reference swaps use a spinlock with a try-lock on the audio side. Non-realtime (offline render) = dry passthrough.

## The look (Little Red Cabin: warm ivory, chocolate screens)

All in `Source/ui/Theme.h`. Keep it consistent:
- **Body** (warm ivory): `body #F7EFDF`, `bodyHi`, `bodyLo`, `bodyLine`, `bodyTint` (selected row),
  text `ink #38231C` (espresso) / `inkDim`.
- **Screens** (graphs, meters, popups): `background #2E1F19`, `panel`, `panelHi`, `outline`,
  `text #F7EFDF`, `textDim`, `textFaint`.
- **A = sage `#A1C6A1`** (`mix`), **B = terracotta `#EE8468`** (`ref`, also `accent`), **`ochre #EAC364`**
  for MATCH badges, cues and solo. `good`/`warn`/`bad` for status. Extra curves: `extraCurveColours`.
- Logo: `drawLeafMark()` (three leaves: coral, sage, ochre), "L.U.P.P." spaced, "LITTLE RED CABIN" under it.
  The slogan "Level, Unity & Precision" lives in the help overlay.
- Flat: **no gradients, no glow, no shadows**, hairlines, `theme::radius` = 3 px.
- Buttons are uppercase keys (`drawKey`, `keyFont`): ivory with an ink outline when off, solid ink when on.
  Related keys are joined with `layoutSegmented()`. Text-only buttons set the `flat` property.
  Tabs are spaced caps with a coral underline. A/B is one joined bar: the active side filled in its colour.
- Fonts: `font()` Inter, `medium()`, `spaced()` letter-spaced caps for labels, `mono()` JetBrains Mono for
  **all numbers**.
- Text on the body uses `ink`/`inkDim`. Text on screens uses `text`/`textDim`. Don't mix them up.
- Don't name anything `signal` inside `lupp::theme`: it clashes with `::signal` when using `using namespace theme`.

## Gotchas learned the hard way

- JUCE asserts on non-ASCII `juce::String` from `const char*`. Keep source strings ASCII, or use
  `juce::CharPointer_UTF8("...")` with escaped bytes.
- `AudioBuffer` has a non-atomic isClear flag, so it's a data race in a FIFO. The FIFO uses raw `std::vector` memory.
- Resampled length: use `llround`, not floor.
- True peak at 96 kHz was off by -0.6 dB with 2x, so always use 4x.
- The editor must read the saved size (`editorW/H` in state) **before** `setResizeLimits`, and only save
  the size after `sizeRestored` is set.
- Slider text boxes are created before `setLookAndFeel`, so the editor calls `sendLookAndFeelChange()` at the
  end of its constructor.
- Hosts may call `getStateInformation` before any `processBlock`. Tests cover this.
- `juce::File(juce::String(argv[i]))` is a most-vexing parse. Use brace init.
- Sanitizer builds are slow, so tests use generous `waitFor` timeouts.
- Don't download and run random binaries from scripts. Rasmus runs pluginval himself if needed.

## Working style

- Commit in small, described commits (Swedish commit messages have been used so far). Push to `main` unless told otherwise.
- After a change: build, run all tests, render screenshots if the UI changed, and look at them.
- Update the README (Swedish) when features change.
