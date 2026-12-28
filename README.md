# SCHLAG - LXR-inspired Drum Synthesizer

<p align="center">
  <img src="docs/screenshot-middark.png" width="740" alt="SCHLAG drum synthesizer interface in the Mid-Dark theme, showing the Drum 1 voice page with the combined OSC / FM / MOD / CLICK tone card, AEG above filter, scope, LFO, and the combined mix and voice mixer card.">
</p>

SCHLAG is a drum synthesizer plugin (VST3 + CLAP, plus Standalone) built with
JUCE around the LXR-02 firmware DSP engine. The UI follows the KLANG design
system (`external/KLANG/shared`) and the design decisions in
[`docs/HANDOFF.md`](docs/HANDOFF.md); the port architecture is documented in
[`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md). The full reference manual is
[`docs/SCHLAG-Manual.md`](docs/SCHLAG-Manual.md).

Current release: **v1.1.3** - Windows x64 download
[`SCHLAG-1.1.3-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1.3/SCHLAG-1.1.3-win64.zip)
(VST3, CLAP, Standalone; release notes in
[`docs/RELEASE-NOTES-1.1.3.md`](docs/RELEASE-NOTES-1.1.3.md)).

## Status

v1.1.3 is the current stable release. Core features implemented and verified:

- **Per-slot voice engines:** each of the six voice slots can run **Drum**,
  **Snare**, **Cymbal** or **Hi-Hat**, with multiple slots sharing the same
  engine. Click the selected voice tab again to open the voice-type menu.
  Changing a slot's engine resets that slot to the new engine's defaults and
  clears incompatible modulation destinations. Engine assignments and the
  seven role parameters per slot are stored in kits, user presets and host
  state; embedded hardware presets keep their original slot mapping. Every
  voice control, LFO/Velocity destination, FX send column, sequencer lane,
  LOCK menu, Morph label/RANDOM toggle, mixer caption and Load Voice menu
  follows the current engine assignment.
- **Engine:** LXR-02 firmware C sources copied from `../LXR-02/engine` into
  `engine/` (49 C sources), built as the shared library `lxr_engine_dll`
  (zig cc -> COFF objects, MSVC link; see `docs/ARCHITECTURE.md` section 8)
  and embedded into `SCHLAG`/`SCHLAGRender` as a byte array
  (`tools/embed_binary.py` -> `LxrEngineDllData.cpp`). The bridge adds the
  per-slot engine API, role-parameter mapping, solo faders and lock-target
  translations. `LxrEngine` loads a private copy per instance from
  `%TEMP%/SCHLAG/engines/` and removes it in its destructor, so multiple
  plugin/engine instances in one process are isolated (test
  `SCHLAGRender --multiinstance`).
- **Plugin `SCHLAG`:** `SchlagAudioProcessor` (APVTS with engine and
  alternate role parameters, engine/parameter/FX sync, MIDI channel 1 notes
  36-42 and channels 2-8, internal + host transport, state XML v1 with
  embedded patterns), `SchlagAudioProcessorEditor` hosting the shared
  `SchlagEditorComponent`.
- **UI:** `src/ui/*` extracted from the mockup; four-column editor geometry
  **980 x 624** (`kEditorW = 980`, `kEditorH = 624`; resizable
  **735 x 468 .. 1960 x 1248** with fixed aspect ratio 980/624; see
  [`docs/HANDOFF.md`](docs/HANDOFF.md)). Each voice page opens with one
  untitled two-column tone card combining the **OSC**, **FM**, **MOD** and
  **CLICK** sub-blocks; their placement follows the engine (Drum: OSC+FM left /
  MOD+CLICK right; Snare: OSC+CLICK left / MOD right; Cymbal/Hi-Hat:
  OSC+MOD left / FM+CLICK right, with second-row blocks aligned). Below it
  sit SCOPE and LFO; column 3 stacks `AEG` above `FILTER`, and column 4
  combines `<VOICE> MIX` with the `VOICE MIXER` in one card. Pages reflow
  dynamically for the selected engine. Sequencer page,
  transport (PLAY/REC), pattern editing (steps, velocity, mute/solo,
  duplicate/halve/reset) and header undo/redo are wired to the real
  processor; the mockup target keeps the mock behaviour when no controller is
  passed. The header logo is the
  vectorised SCHLAG logo (`SchlagLogo`, JUCE `Path` data traced from
  `preview/logo_vector/Schlag_Logo_Vorlage.png`; design and geometry in
  [`docs/LOGO.md`](docs/LOGO.md)).
  Voice pages include the **AEG envelope graphic** (firmware `slopeEg2`
  simulation on a 1 ms-30 s logarithmic time axis, explicit Repeat cycles,
  Attack 0 handled correctly; Hi-Hat shows the white Decay Closed curve with
  the red Decay Open curve below it), the **filter frequency-response
  graphic**, and the **SCOPE section** in the bottom-left row with a PRE/POST/LFO switch
  (PRE amp-EG-gated, POST voice block, LFO live; VBlank-paced at ~60 fps; only
  live graph animations pause in LFO mode, static curves still follow edits;
  the active mode is shown in bold without an underline). Both graphs support
  live animations: a white AEG playhead dot following the real firmware
  envelope and a subtle live post-filter spectrum behind the filter curve.
  Settings -> `GENERAL` -> `ANIMATIONS` selects `Off | On | Icon`; in `Icon`
  mode each graph shows a hover toggle in its top-right corner. **Voice Mixer
  solo:** each of the six faders has an `S` button inside the VOICE MIXER
  card; a normal click selects only that voice (or turns the sole solo off),
  Shift-click toggles additional voices for multi-solo. Solo is UI-only,
  preserves the stored Volume parameters and silences non-solo voices via the
  engine's per-voice faders. **MIDI Solo** (red dot on the active button;
  channel-1 keyboard plays the selected voice with keyboard pitch + velocity;
  the active voice tab is highlighted red).
- **Keyboard & accessibility:** **Tab / Shift+Tab** walks all visible controls
  on the active page and header in visual order and paints a theme-appropriate
  2 px focus ring over the controls; **arrow keys** adjust focused knobs,
  sliders, toggles, choices, page/power switches, the FX send matrix, the
  sequencer step grid, scope and graphs; **Enter / Space** activates the
  focused control; **Esc** or any mouse click clears the ring. Dialogs
  (`PresetNameDialog`), the missing-sample overlay and open `BrowserPopup`
  lists trap Tab, while open lists keep their own arrow / Enter / Esc
  handling. Custom SCHLAG controls expose accessibility titles, descriptions,
  values and press actions; shared kit controls receive them from the KLANG
  submodule (`SCHLAGRender --audit-interaction`).
- **Host metadata & robustness:** reported tail length **8 s** and latency
  **1 sample**; Kit Follow is evaluated on the main preset dropdown only
  (ON also loads the preset's associated pattern, OFF keeps the current
  pattern; pattern loads/switches in the SEQ never change the kit);
  reported MIDI output for the sequencer; track mutes are stored in the state
  with payload validation (unknown state versions and malformed payloads are
  rejected before touching live state); CLAP block-split compensation for
  repeated PPQ positions; threading/preset fixes and performance
  optimisations (applyKit cache, rescan/user-preset and GuiState caches,
  `PatternModel` deque, resampler ring buffer, `SeqClock` micro-optimisation,
  UI caches).
- **Formats:** VST3, Standalone (`build/`) and CLAP (`build-clap/` with
  `-DSCHLAG_CLAP=ON`).
- **Headless harness `SCHLAGRender`:** engine smoke, MIDI smoke + WAV,
  sequencer smoke, state round-trip, editor snapshots, plus feature test modes
  `--engine --engines --smoke --seq --seqedit --state --idle --meter --hihat
  --presets --presetbrowser --audit-interaction --fx --resize --morph
  --morphdisplay --voiceclip --midiinput --graphs --skipbench --multiinstance
  --logo --snapshot`.
  `tools/run-checks.ps1` runs **25 gates** (unit tests, 21 headless modes /
  idle scenarios, audio safety, smoke and seq).
- **Unit tests `SCHLAGTests`:** PatternModel port (5280 checks incl.
  `testUndoRedo`).

Since v1.0: per-slot voice engines (Drum/Snare/Cymbal/Hi-Hat) with
engine-aware voice pages, destinations, FX sends, LOCK menus, Morph labels,
mixer captions and Load Voice; Voice Mixer `S` solo buttons; four-column
voice layout at 980 x 624 (1.1.1: combined OSC / FM / MOD / CLICK tone card
with aligned second-row blocks, OSC label on Hi-Hat, plus KLANG UI API 2 and
consistent arrow cursors; 1.1.2: full keyboard/focus accessibility layer,
screen-reader labels, `schlag_ui` shared kit, merged MIX + VOICE MIXER card
and AEG above FILTER); square step cells in the 1-bar (32-step) sequencer
view and full lane height in 4-bar (64-step) view, flat step faces with
bevelled edges only, compact detail area and SEQ highlight panel below the
option row; 229-entry engine-aware lock target list; scope modes shown in bold
only (no underline); selected popup rows use the normal text colour (red bar
only); recording-dot spacing refinement; and fixes for morph-preview keyboard
editing. Earlier v1.0 features - idle-noise fix (half-float ABI shim), metering
hook + voice-mixer level meters (faders = kit voice volume p88..p93), voice-tab
signal flashes, Hi-Hat CLOSED/OPEN toggle (title + rule line), preset library
(Init Kit, 11 ELABS kits + 104 factory library kits in LXR02/LXR01 + 9
TR-Patches kits embedded, **10 pattern sets**: 7 imported + ELABS + ENTROPIA +
INIT (Init Kit pattern), KLANG BrowserPopup menu; `USER`, `HRTL DLC` and
`UNTZKITS` are user-folder-only presets and never embedded; 9 embedded
Catalyst samples + 16 embedded TR-Patches samples, grouped in the wave menu
under `Catalyst` / `TR-Patches` / `Imported Samples`; 248-sample slot limit
with a non-blocking `Sample Slots Full` warning when user WAVs do not fit;
factory presets can be overwritten in place via **Save** (stored under
`Documents/SCHLAG/presets/.factory_overrides/`) and restored with **Reset to
Factory**), full keyboard operation for dropdowns and the preset browser
(arrows, Home/End, Return/Space, Escape; focus returns to the dropdown;
shared KLANG UI kit) with the current list entry marked by a red bar and bold
text in the normal text colour (no red text), Save/Save As via the KLANG
`PresetNameDialog` with **description and folder selection** (user presets
grouped in folders under `Documents/SCHLAG/presets`, no separate My Presets
wrapper; description shown in browser side-card and as preset-dropdown
tooltip; `description` stored as XML attribute), Settings rescan, theme
persistence, KLANG theme update (Dark, Mid-Dark default, Cream), graph
animations (Settings ANIMATIONS Off/On/Icon with per-graph hover toggles,
live AEG playhead and filter spectrum; persisted in `gui-state.json`), FX
sends matrix + dead FX knobs removed, Morph page (I feel lucky / selected
voices / Save Morph to Kit A), Copy/Paste voice, sequencer detail lanes/locks/
undo/note-lock (10 factory pattern sets plus imported and saved User Patterns
in the SEQ `LOAD` browser, `SAVE` for user pattern sets, pattern
`COPY`/`PASTE`, `PRESET PATTERN` selector, live pattern switching), multi-out
(6 optional mono buses + stereo main), editor scaling, MIDI INPUT settings
and MIDI output, preset import (`.xml`/`.snd`, folder import incl. `.pat`
projects, and **IMPORT LXR-01** for LXR-01/Catalyst SD folders with kit import
and converted `.PAT`/`.ALL`/`.PRF` pattern sets; LXR user-sample oscillator
waves fall back to Sine), multi-instance isolation (embedded
`lxr_engine.dll`, one private copy per instance) and the landing page
(`docs/index.html`). See [`docs/ROADMAP.md`](docs/ROADMAP.md) and
[`docs/HANDOFF.md`](docs/HANDOFF.md).

**Still open (optional / later): see
[`docs/ROADMAP.md`](docs/ROADMAP.md)** - C.7 song/PERF/copy-clear/Maestro/large
browser (deferred), MixerCurveOverlay, meter position, factory preset curation /
preset management / live import, release packaging (`pluginval`, manual;
`LICENSE`/`NOTICE.md` ship in the release zip), firmware ideas F2-F7.
Dedicated tests for multi-out/dice/save/persistence/pan-dimming are accepted
as-is by the user. Audit points intentionally left unchanged/accepted:
SeqClock shuffle/large-locate skip, `fxSetMode` memset, SafetyStage, MIDI
Note-Off handling, CLAP bus wrapper.

## Requirements

- Windows, Visual Studio 18 (MSVC x64) with CMake.
- JUCE and `clap-juce-extensions` from `external/KLANG/vendor` (pinned KLANG
  submodule at `0f66aba` (KLANG v1.7.3, UI API 2, `schlag_ui`); override
  `-DKLANG_DIR=../KLANG` for local
  KLANG development).
- KLANG shared UI from `external/KLANG/shared`.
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
& $r --check-audio-safety   # extreme-parameter audio-safety matrix (quick: add "quick")
& $r --engine                 # 7 trigger voices, peaks
& $r --engines                # per-slot engines, roles, presets/state, labels, solo
& $r --smoke out.wav 36       # MIDI note 36..42 through the processor (48 kHz), writes WAV
& $r --seq out.wav 120        # plays a 2-bar test pattern, checks sequencer triggers
& $r --state                  # get/setStateInformation round-trip
& $r --idle processor         # idle noise regression (engine-classic, engine-entropia, processor-fxoff too)
& $r --meter                  # voice-mixer level meters: idle = 0, each MIDI note lights its voice
& $r --hihat                  # Hi-Hat voice page: combined tone card and AEG layout
& $r --presets                # preset manager: kits, user preset save/load + description/folder round-trip, 10 pattern sets
& $r --import-lxr01 <folder> [subfolder]  # import an LXR-01/Catalyst SD folder into Documents/SCHLAG/presets
& $r --presetbrowser          # preset dropdown opens the KLANG BrowserPopup
& $r --audit-interaction       # cursor/a11y audit + tab order/focus traps across pages/dialogs
& $r --seqedit                # sequencer edits/locks/undo/kit-follow/preset patterns + PresetNameDialog save flow
& $r --multiinstance          # two LxrEngine + two processors isolated in one process
& $r --graphs                 # AEG/filter curve math + live PRE/POST/LFO scope capture
& $r --skipbench              # SeqClock large-locate fast-forward benchmark (diagnostic)
& $r --snapshot out\mockup    # editor snapshots (Dark + Mid-Dark + Cream)
& $r --logo out\logo.png 4    # vector logo on the 261x129 template canvas (4x preview)

# Editor snapshots of the mockup, compared pixel-exact with preview\mockup_*.png
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --snapshot out\mockup
powershell -NoProfile -ExecutionPolicy Bypass -File tools\compare_snapshots.ps1 -RefDir preview -RefPrefix mockup -TestPrefix out\mockup

& '.\build\SCHLAGTests_artefacts\Release\SCHLAGTests.exe'

# Full verification pipeline: 25 gates (builds tests + SCHLAGRender, unit
# tests, 21 headless modes/idle scenarios, audio safety, smoke/seq;
# -SkipBuild / -Quick / -SafetyOnly)
pwsh -NoProfile -ExecutionPolicy Bypass -File tools\run-checks.ps1
```

## Layout

- `src/PluginProcessor.*`, `src/PluginEditor.*` - plugin processor/editor; `src/SafetyStage.h` holds the zero-latency output safety stage (gated 20 Hz DC/subsonic guard + soft ceiling)
- `tools/run-checks.ps1` - local/CI verification pipeline (units, headless gates, audio safety); limits live in `tools/audio-safety-limits.json`
- `src/engine/*` - C++ facade (`LxrEngine`), resampler, sequencer clock
- `src/model/PatternModel.*` - 64 patterns x 7 tracks x 64 steps (PatV03)
- `src/model/VoiceEngines.h` - per-slot voice engine IDs, role table, labels, engine-aware defaults and reset helpers
- `src/model/VoiceDestinations.h` - engine-aware modulation/LFO/lock destination lists, labels and sanitising
- `src/model/LockTargets.h` - 229 lock targets incl. the two appended engine-role pseudo targets
- `src/SchlagParameters.*` - APVTS layout (`schlag::createParameterLayout`)
- `src/ui/*` - shared editor component and pages (`SchlagEditorComponent`,
  `FxPage`, `SeqPage`, `MorphPage`, `SettingsPage`, `Snapshot`);
  `SchlagGraphWidgets.*` holds the AEG/filter `CurvePlot` widgets and the
  PRE/POST/LFO `ScopeSection` (`src/model/VisualCurves.h` holds the pure curve
  math); `SchlagLogo.*` holds the vector logo paths (red burst outline +
  Roboto Black wordmark)
- `src/Main.cpp` - standalone mockup app (`MockProcessor` + `SCHLAGMockup`)
- `src/RenderTest.cpp` - `SCHLAGRender` harness
- `LICENSE`, `NOTICE.md` - overall licence (AGPL-3.0) and third-party notices
- `engine/` - LXR-02 engine copy (GPL-3.0, see `engine/firmware/LICENSE`,
  `NOTICE.md`), patches applied as in `../LXR-02`; includes the per-slot voice
  engine support (`VoiceSlot.c`, `VoiceCommon.h`, `VoiceSlot.h`) and bridge
  updates
- `tests/PatternModelTest.cpp` - unit tests for the sequencer model
- `presets/` - embedded factory kit/pattern/sample data: `lxr_kits.bin`
  (11 ELABS kits), `library/` (factory library snapshot for LXR02 + LXR01:
  104 kits + 7 pattern sets; USER, HRTL DLC and UNTZKITS are user-folder
  presets only and excluded; 10 sets total with ELABS + ENTROPIA + INIT;
  `patterns.bin` + `elabs_patterns.bin` embedded via `SchlagPatterns`),
  `TR-Patches/` (9 TR-707/808/909 `.SND` patches by Bjoern Fogelberg; user
  terms in `Instructions.txt`), `samples/catalyst/` (9 WAVs) and
  `samples/TR-Patches/` (16 WAVs, embedded via `SchlagSamples`), generated
  `src/PresetData.h` and `src/PatternLibraryData.h`
- `tools/gen_mockup_data.py` (generates `src/SchlagData.h`),
  `tools/import_lxr_library.py` + `tools/gen_preset_data.py`,
  `tools/embed_binary.py` (embeds `lxr_engine.dll` as `LxrEngineDllData.cpp`),
  `tools/compare_snapshots.ps1`
- `preview/` - design reference snapshots; `preview/logo_vector/` holds the
  logo template, vectorised SVGs (`SCHLAG_logo_vector.svg`,
  `SCHLAG_burst_vector.svg`) and JUCE-rendered PNG previews
- `docs/index.html` - landing page (GitHub Pages, Mid-Dark look, theme switch,
  screenshots `docs/screenshot-{dark,middark,cream}.png`)
- `docs/SCHLAG-Manual.md` - full reference manual (voices, voice engines,
  sequencer, FX, morph, settings, MIDI, engine notes and sources)
- `docs/HANDOFF.md` - design/interaction decisions and backlog;
  `docs/LOGO.md` - logo design, geometry and JUCE vector implementation;
  `docs/ARCHITECTURE.md` - architecture spec, decisions and status;
  `docs/ROADMAP.md` - current open points / next-session plan;
  `docs/RELEASE-NOTES-1.1.3.md` - release notes for 1.1.3;
  `docs/RELEASE-NOTES-1.1.2.md` - release notes for 1.1.2;
  `docs/RELEASE-NOTES-1.1.1.md` - release notes for 1.1.1;
  `docs/RELEASE-NOTES-1.1.md` - release notes for 1.1;
  `docs/RELEASE-NOTES-1.0.md` - release notes for 1.0;
  `docs/RELEASE-NOTES-0.2.0-alpha.md` - archived 0.2.0-alpha release notes;
  `docs/FIRMWARE-IDEAS.md` - notes on firmware-side ideas

## Licence

SCHLAG is free and open source software, released under the GNU Affero General
Public License v3.0 (AGPL-3.0) - see `LICENSE` and `NOTICE.md`. The plugin
links JUCE and the KLANG UI kit (`external/KLANG`, both AGPL-3.0); the LXR-02
firmware engine in `engine/` is GPL-3.0-only with the additional terms in
`engine/firmware/NOTICE.md`, which continue to apply to the engine part.
Third-party components, preset credits and trademarks are listed in
`NOTICE.md` and in the Settings tab's CREDITS card.
