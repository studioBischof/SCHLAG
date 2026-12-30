# SCHLAG

**LXR-inspired drum synthesizer** - the original LXR-02 firmware DSP engine in a
clear four-column plugin, extended with four assignable voice engines, a
64-step parameter-lock sequencer, per-slot Mod FX sends, morphing, sample
import, per-voice multi-out and a local MCP server. Ships as **VST3**, **CLAP**
and **Standalone** for Windows x64.

SCHLAG keeps the LXR sound and parameter table but goes beyond the hardware:
every slot can switch its synthesis engine, patterns are edited per step with
two parameter locks, effects are fed from a per-slot send matrix, and scope,
envelope and filter graphics make sound design visible.

![SCHLAG editor](docs/screenshot-middark.png)

## Download

Latest release: **SCHLAG 1.1.3** - [`SCHLAG-1.1.3-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1.3/SCHLAG-1.1.3-win64.zip)
contains the VST3 bundle (`SCHLAG.vst3`), the CLAP bundle (`SCHLAG.clap`) and
the Standalone (`SCHLAG.exe`); release notes in
[`docs/RELEASE-NOTES-1.1.3.md`](docs/RELEASE-NOTES-1.1.3.md). Unzip the VST3
into your VST3 folder (e.g. `C:\Program Files\Common Files\VST3`) and the CLAP
into your CLAP folder (e.g. `%LOCALAPPDATA%\Programs\Common\CLAP`); run
`SCHLAG.exe` directly for the Standalone. The engine DLL is embedded, no extra
files are needed. User presets, samples and GUI state live in
`Documents/SCHLAG`.

## Features

- **Four voice engines, assignable per slot:** each of the six slots runs
  **Drum**, **Snare**, **Cymbal** or **Hi-Hat**; multiple slots can share an
  engine. Assignments persist in kits, presets and host state, and voice
  pages, modulation destinations, FX sends, sequencer lanes, LOCK menus,
  Morph labels and mixer captions follow the selection.
- **64-step parameter-lock sequencer:** 7 tracks with per-track length 1-64
  steps, detail lanes for VELOCITY, PROB, NOTE, RATCHET, SHIFT and two
  parameter locks (`LOCK 1`/`LOCK 2`), Duplicate x2 / Halve / Reset, pattern
  copy/paste, 64 pattern slots, KIT FOLLOW, NOTE LOCK, pattern undo/redo, and
  sequencer MIDI output with host transport sync.
- **Per-slot Mod FX sends:** a 6 x 3 send matrix routes every voice into Delay
  (normal or ping-pong, tempo-synced), Ring Mod and Reverb, followed by master
  Filter, Drive and Compressor inserts. Switching FX off bypasses the chain.
- **Graphical envelope and filter display:** every voice page shows the AEG
  envelope curve with a live playhead dot, the filter response with live
  post-filter spectrum, and a SCOPE with PRE, POST and LFO modes.
- **Morph and Random per voice or for the whole kit:** Master and six per-slot
  Morph amounts blend Kit A toward a second embedded Kit B (0-100 %). `I feel
  lucky` generates random kits (CLATTER recipes) for all slots or selected
  voices, and Save Morph to Kit A bakes the blend into the kit.
- **Sample import:** drop WAV files into `Documents/SCHLAG/samples` and SCHLAG
  scans them automatically; the wave menus group `Catalyst`, `TR-Patches` and
  `Imported Samples`. Missing samples fall back to Sine with a reassignment
  overlay.
- **Factory library and hardware imports:** 134 embedded factory kits (ELABS,
  LXR01, LXR02 and TR-Patches) plus Init Kit, and 10 built-in pattern sets.
  `IMPORT PRESET` (`.xml`, `.SND`), `IMPORT FOLDER` (incl. `.PAT` projects) and
  `IMPORT LXR-01` bring in kits and patterns from both LXR generations.
- **Multi-out:** stereo main output plus six optional mono output buses
  (`Drum 1`..`Hihat`, Ch3..Ch8), selectable per voice in Settings -> OUTPUT
  ROUTING. A voice routed to its own bus leaves the stereo mix and still feeds
  the FX sends.
- **Voice workflow:** per-voice level meters and `S` solo buttons in the VOICE
  MIXER (exclusive or Shift multi-solo), MIDI SOLO (selected voice played from
  the keyboard with pitch and velocity), Load/Copy/Paste voice, and header
  Undo/Redo for parameter and pattern edits.
- **Keyboard and accessibility, including hover operation:** Tab / Shift+Tab
  traverses all visible controls in visual order, with a focus ring shown only
  for keyboard navigation; arrows edit the focused control, Enter/Space
  activates it, Esc or a mouse click clears the ring. **Hover operation:** just
  hover a dropdown, toggle/button, knob or slider and use the arrow keys to
  step/select (fine adjustment on knobs and sliders) without clicking into it
  first. Custom controls expose names, descriptions, values and actions to
  screen readers.
- **MCP server:** Settings -> MCP SERVER toggles a local Streamable-HTTP server
  at `http://127.0.0.1:61171/mcp` for AI and remote clients (info, parameter
  read/write, kits/presets, patterns, mutes, voice triggers, transport and
  notes).

## Build

Requires Visual Studio with the C++ workload and CMake, plus Zig 0.17.1 to
compile the engine C sources (default path
`../LXR-02/.toolchain/zig-x86_64-windows-0.17.1/zig.exe`, override with
`-DSCHLAG_ZIG=<path>` or put `zig` on PATH). JUCE, `clap-juce-extensions` and
the KLANG UI kit come from the `external/KLANG` submodule (pinned to KLANG
v1.7.3; override `-DKLANG_DIR=../KLANG` for local KLANG development).

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target SCHLAG_VST3
cmake --build build --config Release --target SCHLAG_Standalone
cmake --build build --config Release --target SCHLAGRender
cmake --build build --config Release --target SCHLAGTests

cmake -S . -B build-clap -G "Visual Studio 18 2026" -A x64 -DSCHLAG_CLAP=ON
cmake --build build-clap --config Release --target SCHLAG_CLAP
```

The VST3 build deploys to `../VST3/SCHLAG.vst3`, the CLAP build to
`../CLAP/SCHLAG.clap`. The standalone (`SCHLAG_Standalone`) is excluded from
default builds and is only built when that target is requested explicitly.
`SCHLAGRender` is the headless verification harness and
`SCHLAGTests` runs the PatternModel unit tests (5280 checks);
`pwsh tools/run-checks.ps1` runs all 26 gates (unit tests, audio safety,
interaction/accessibility audit, MCP, smoke and sequencer checks).

## Documentation

- [`docs/SCHLAG-Manual.md`](docs/SCHLAG-Manual.md) - full reference manual
- [`docs/index.html`](docs/index.html) - landing page
- [`docs/RELEASE-NOTES-1.1.3.md`](docs/RELEASE-NOTES-1.1.3.md) - release notes
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) - architecture and status
- [`docs/HANDOFF.md`](docs/HANDOFF.md) - design and interaction decisions
- [`docs/ROADMAP.md`](docs/ROADMAP.md) - open points and next steps

## Credits

Erica Synths LXR-02 firmware engine (GPL-3.0 with additional terms), Sonic
Potions / Julian Schmidt (original LXR), ELABS RLX / EntropiaLabs (ENTROPIA
MOD FX reference and kits), Catalyst Edition / brendanclarke (LXR-01 format
reference), CLATTER (random kit recipes), Björn Fogelberg (TR-Patches), JUCE
and the KLANG UI kit. See `NOTICE.md`, `engine/firmware/NOTICE.md` and the
Settings CREDITS card.

SCHLAG is free and open source software, released under the GNU Affero
General Public License v3.0 (AGPL-3.0) - see `LICENSE` and `NOTICE.md`. The
LXR-02 firmware engine in `engine/` is GPL-3.0-only with the additional terms
in `engine/firmware/NOTICE.md`, which continue to apply to the engine part.
