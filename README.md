# SCHLAG — LXR-inspired Drum Synthesizer

SCHLAG is a drum synthesizer plugin (VST3 + CLAP, plus Standalone) built with
JUCE around the LXR-02 firmware DSP engine. The UI follows the KLANG design
system (`../KLANG/shared`) and the design decisions in
[`docs/HANDOFF.md`](docs/HANDOFF.md); the port architecture is documented in
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md).

## Status

MVP (Phase 1) implemented and verified:

- **Engine:** LXR-02 firmware C sources copied from `../LXR-02/engine` into
  `engine/` and built as static lib `lxr_engine` (zig cc -> COFF objects,
  MSVC link; see `docs/ARCHITECTURE.md` §8).
- **Plugin `SCHLAG`:** `SchlagAudioProcessor` (APVTS with ~285 parameters,
  engine/parameter/FX sync, MIDI channel 1 notes 36–42 and channels 2–8,
  internal + host transport, state XML v1 with embedded patterns),
  `SchlagAudioProcessorEditor` hosting the shared `SchlagEditorComponent`.
- **UI:** `src/ui/*` extracted from the mockup; pixel-identical to the preview
  snapshots (`tools/compare_snapshots.ps1`). Sequencer page, transport
  (PLAY/REC), pattern editing (steps, velocity, mute/solo, duplicate/halve/
  reset) and header undo/redo are wired to the real processor; the mockup
  target keeps the mock behaviour when no controller is passed. The header
  logo is the vectorised SCHLAG logo (`SchlagLogo`, JUCE `Path` data traced
  from `preview/logo_vector/Schlag_Logo_Vorlage.png`; design and geometry in
  [`docs/LOGO.md`](docs/LOGO.md)).
- **Formats:** VST3, Standalone (`build/`) and CLAP (`build-clap/` with
  `-DSCHLAG_CLAP=ON`).
- **Headless harness `SCHLAGRender`:** engine smoke, MIDI smoke + WAV,
  sequencer smoke, state round-trip, editor snapshots.
- **Unit tests `SCHLAGTests`:** PatternModel port (5247 checks).

Still mock / planned (Phase 2): preset browser with factory presets
(loading LXR-02 kits), Save/Save As, Morph interpolation + Morph-Save, Copy/
Paste voice, Pattern undo/redo and the remaining step lanes (PROB/NOTE/
RATCHET/SHIFT/LOCKS editing), interactive FX sends matrix, parameter-lock
target list, output routing (multi out), Song/PERF/Maestro, settings
persistence.

## Requirements

- Windows, Visual Studio 18 (MSVC x64) with CMake.
- JUCE and `clap-juce-extensions` from `../KLANG/vendor`.
- KLANG shared UI from `../KLANG/shared`.
- Zig 0.17.1 to compile the engine C sources: by default
  `../LXR-02/.toolchain/zig-x86_64-windows-0.17.1/zig.exe`; override with
  `-DSCHLAG_ZIG=<path>` or put `zig` on PATH.

## Build

```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
cd C:\Users\bjoern\Documents\OpenCode\SCHLAG

# Plugin (VST3 + Standalone)
& $cmake --build build --config Release --target SCHLAG_VST3 -- /m:4
& $cmake --build build --config Release --target SCHLAG_Standalone -- /m:4

# Headless render harness, unit tests, mockup preview app
& $cmake --build build --config Release --target SCHLAGRender -- /m:4
& $cmake --build build --config Release --target SCHLAGTests -- /m:4
& $cmake --build build --config Release --target SCHLAGMockup -- /m:4

# CLAP in a separate build directory (first time: configure once)
& $cmake -S . -B build-clap -G "Visual Studio 18 2026" -A x64 -DSCHLAG_CLAP=ON
& $cmake --build build-clap --config Release --target SCHLAG_CLAP -- /m:4
```

Artefacts:

- `build/SCHLAG_artefacts/Release/VST3/SCHLAG.vst3`
- `build/SCHLAG_artefacts/Release/Standalone/SCHLAG.exe`
- `build-clap/SCHLAG_artefacts/Release/CLAP/SCHLAG.clap`
- `build/SCHLAGMockup_artefacts/Release/SCHLAG Mockup.exe`

## Headless checks

```powershell
$r = '.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe'
& $r --engine                 # 7 trigger voices, peaks
& $r --smoke out.wav 36       # MIDI note 36..42 through the processor (48 kHz), writes WAV
& $r --seq out.wav 120        # plays a 2-bar test pattern, checks sequencer triggers
& $r --state                  # get/setStateInformation round-trip
& $r --idle processor         # idle noise regression (engine-classic, engine-entropia, processor-fxoff too)
& $r --meter                  # voice-mixer level meters: idle = 0, each MIDI note lights its voice
& $r --hihat                  # HI-HAT CLOSED/OPEN title toggle (title click / rule click)
& $r --presets                # preset manager: kits, user preset save/load, pattern sets
& $r --presetbrowser          # preset dropdown opens the KLANG BrowserPopup
& $r --snapshot out\mockup    # editor snapshots (Dark + Mid-Dark + Cream)
& $r --logo out\logo.png 4    # vector logo on the 261x129 template canvas (4x preview)

# Editor snapshots of the mockup, compared pixel-exact with preview\mockup_*.png
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --snapshot out\mockup
powershell -NoProfile -ExecutionPolicy Bypass -File tools\compare_snapshots.ps1 -RefDir preview -RefPrefix mockup -TestPrefix out\mockup

& '.\build\SCHLAGTests_artefacts\Release\SCHLAGTests.exe'
```

## Layout

- `src/PluginProcessor.*`, `src/PluginEditor.*` — plugin processor/editor
- `src/engine/*` — C++ facade (`LxrEngine`), resampler, sequencer clock
- `src/model/PatternModel.*` — 64 patterns × 7 tracks × 64 steps (PatV03)
- `src/SchlagParameters.*` — APVTS layout (`schlag::createParameterLayout`)
- `src/ui/*` — shared editor component and pages (`SchlagEditorComponent`,
  `FxPage`, `SeqPage`, `MorphPage`, `SettingsPage`, `Snapshot`); `SchlagLogo.*`
  holds the vector logo paths (red burst outline + Roboto Black wordmark)
- `src/Main.cpp` — standalone mockup app (`MockProcessor` + `SCHLAGMockup`)
- `src/RenderTest.cpp` — `SCHLAGRender` harness
- `engine/` — LXR-02 engine copy (GPL-3.0, see `engine/firmware/LICENSE`,
  `NOTICE.md`), patches applied as in `../LXR-02`
- `tests/PatternModelTest.cpp` — unit tests for the sequencer model
- `presets/` — embedded kit/pattern data: `lxr_kits.bin` (11 ELABS kits),
  `library/` (imported ELABS RLX user library: 155 kits + 7 pattern sets,
  `patterns.bin` embedded via `SchlagPatterns`), generated `src/PresetData.h`
  and `src/PatternLibraryData.h`
- `tools/gen_mockup_data.py` (generates `src/SchlagData.h`),
  `tools/import_lxr_library.py` + `tools/gen_preset_data.py`,
  `tools/compare_snapshots.ps1`
- `preview/` — design reference snapshots; `preview/logo_vector/` holds the
  logo template, vectorised SVGs (`SCHLAG_logo_vector.svg`,
  `SCHLAG_burst_vector.svg`) and JUCE-rendered PNG previews
- `docs/HANDOFF.md` — design/interaction decisions and backlog;
  `docs/LOGO.md` — logo design, geometry and JUCE vector implementation;
  `docs/ARCHITECTURE.md` — architecture spec, decisions and status

## Licence note

The LXR-02 firmware sources in `engine/` are GPL-3.0-only (plus the terms in
`engine/firmware/NOTICE.md`); this affects distribution of the built plugin.
The credits in the Settings tab list Erica Synths and EntropiaLabs as required.
