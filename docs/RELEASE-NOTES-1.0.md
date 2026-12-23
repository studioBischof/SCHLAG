# SCHLAG 1.0

**Release:** `v1.0`

**Download:** [`SCHLAG-1.0-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.0/SCHLAG-1.0-win64.zip)

**Platform:** Windows x64 — VST3, CLAP, Standalone

SCHLAG 1.0 is the first stable release: a clear, easy-to-use software version
of the LXR hardware, built on the LXR-02 firmware engine, with convenient
Morphing, Sample Import, Multi Out and a factory library of collected presets
and patterns.

## Download contents

- `SCHLAG.vst3` - VST3 plugin bundle
- `SCHLAG.clap` - CLAP plugin bundle
- `SCHLAG.exe` - Standalone application
- `README.md`
- `LICENSE` (AGPL-3.0)
- `NOTICE.md` (third-party notices; LXR-02 engine GPL-3.0)
- `engine/firmware/LICENSE` (GPL-3.0 engine licence)
- `engine/firmware/NOTICE.md` (engine copyright, licence and trademark notice)
- `docs/SCHLAG-Manual.md` (full reference manual)
- `presets/TR-Patches/Instructions.txt` (TR-Patches terms)

The LXR-02 engine DLL is embedded in the plugin bundles; no separate DLL is
needed. Settings and user presets live in
`Documents/SCHLAG/ui/gui-state.json` and `Documents/SCHLAG/presets`; user WAV
samples are scanned from `Documents/SCHLAG/samples`.

## Highlights

- **Clear, easy-to-use LXR interface:** overview-friendly three-column layout
  (740 x 776, resizable 555 x 582 .. 1480 x 1552 with fixed aspect ratio),
  labelled controls, live value readouts, Dark / Mid-Dark (default) / Cream
  themes and full keyboard operation for dropdowns and the preset browser
  (arrows, Home/End, Return/Space, Escape; focus returns to the dropdown).
- **LXR-02 firmware DSP engine:** six voices — Drum 1-3, Snare, Cymbal and
  Hi-Hat — running the original LXR-02 firmware engine at its native 44.14 kHz
  rate, windowed-sinc resampled to the host rate. Embedded per-instance engine
  DLL isolation allows multiple instances in one process.
- **Graphical feedback:**
  - **Scope** below CLICK with PRE / POST / LFO switch: PRE is amp-EG gated,
    POST shows the voice block, LFO is live; VBlank-paced at ~60 fps and
    background curves pause while LFO is shown.
  - **AEG envelope curves** on every voice page: exact firmware `slopeEg2`
    simulation on a logarithmic 1 ms–30 s time axis, explicit Repeat cycles and
    Attack 0 handling; Hi-Hat shows Decay Closed (white) with Decay Open (red).
  - **Filter response graph:** 128 points across 20 Hz–20 kHz, immediately
    reflecting filter type, cutoff, resonance and drive.
- **Factory library:** 134 embedded factory kits across `ELABS` (11), `LXR01`
  (29), `LXR02` (85) and `TR-Patches` (9, Björn Fogelberg), plus Init Kit
  (135 presets available to the Morph Kit A/B selectors); 9 factory pattern
  sets (7 imported ELABS RLX projects + ELABS + ENTROPIA), preset → pattern
  association, `PRESET PATTERN` selector and multi-pattern support.
- **Sample import:** 9 embedded Catalyst samples and 16 embedded TR-Patches
  samples, plus automatic scanning of `Documents/SCHLAG/samples` for user WAVs.
  Wave menus group entries under `Catalyst`, `TR-Patches` and `Imported
  Samples`; oscillator and FM sample waves play at the source sample rate with
  Coarse/Fine sample speed (centre 0/0 = original speed); missing samples fall
  back to Sine with a `MISSING SAMPLE` reassignment overlay; 248-slot limit
  with a non-blocking `Sample Slots Full` warning.
- **Comfortable morphing:** global Master and per-voice `VOICE MORPH` controls
  (0–100 %), always targeting the selected embedded `KIT B`, plus the RANDOM
  card with selected-voice switches (`DR1..HAT`), `I feel lucky` CLATTER-based
  kit generation and `Save Morph to Kit A`.
- **Multi-out:** main stereo output plus six optional mono outputs (`Drum 1`,
  `Drum 2`, `Drum 3`, `Snare`, `Cymbal`, `Hihat` on Ch3..Ch8) selectable per
  voice in Settings → OUTPUT ROUTING.
- **Presets, patterns and import:** Save / Save As via the KLANG
  `PresetNameDialog` with description and folder selection; folders and user
  presets under `Documents/SCHLAG/presets`; factory presets can be overwritten
  in place via Save (`.factory_overrides`) and restored with **Reset to
  Factory**; `IMPORT PRESET`, `IMPORT FOLDER` and `IMPORT LXR-01` (standard and
  Catalyst SD-card folders, `.SND`/`.PAT`/`.ALL`/`.PRF`); user pattern sets
  (`LOAD`/`SAVE`/`COPY`/`PASTE`), Kit Follow and Note Lock; two-column browser
  with context menu and keyboard navigation.
- **Sequencer:** 7 tracks x 64 steps (32/64-step dynamic grid), per-step
  velocity, probability, note, ratchet/flam, shift and two parameter locks,
  pattern undo/redo, live REC capture, instant pattern switching while playing,
  track length drag with reset to original length.
- **Host & engine:** reported tail length 8 s, latency 1 sample; state stores
  mutes/kit map with payload validation; CLAP block-split compensation;
  sequencer MIDI output; settings and theme persistence in
  `Documents/SCHLAG/ui/gui-state.json`.
- **Fixes and polish:** dropdown labels show only the sample name (no `sN`
  slot prefix or leading `NN-` order number); clipped dropdown values show a
  full-text hover tooltip; active list entry uses a red bar and bold text in
  the normal text colour (no red text); Coarse and Filter Drive double-click
  defaults are 0; Settings uses separate `IMPORT PRESETS` and `SAMPLE IMPORT`
  headings; context menu order is Rename → Reset to Factory → Show File in OS →
  Delete Preset; credits spelling/UTF-8 and spacing fixed.

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed** (PatternModel incl. undo/redo).
- `tools/run-checks.ps1 -SkipBuild`: **23 gates, 0 failed** (unit tests, 19
  headless modes/idle scenarios, audio safety, smoke, seq).
- Feature test modes: `--presets` (factory library, TR-Patches samples,
  overrides/reset, import/round-trips), `--presetbrowser`, `--seqedit`,
  `--state`, `--morph`, `--voiceclip`, `--midiinput`, `--graphs`
  (AEG/filter curves and live PRE/POST/LFO scope), `--multiinstance`, `--fx`,
  `--resize`, `--meter`, `--hihat`, `--idle`.
- Built with the pinned KLANG v1.6.10 shared UI kit (`external/KLANG`
  `3e1f942`) for VST3, CLAP and Standalone; verified in Release builds.
- SHA-256 (`SCHLAG-1.0-win64.zip`, 13,184,374 bytes):
  `75D14FEA0D2409C77D801C326F980B6B3DD600756C3F0A78C62F6AC7AF87298F`

## Credits & licence

SCHLAG is free and open source software under **AGPL-3.0** (`LICENSE`).
The LXR-02 firmware DSP engine in `engine/` is **GPL-3.0-only** with the
additional terms in `engine/firmware/NOTICE.md` and is distributed as a
modified subset; see `NOTICE.md` and the Settings → CREDITS card.

Thanks to Erica Synths — LXR-02 firmware (GPL-3.0), Sonic Potions / Julian
Schmidt — original LXR design and manuals, Brendan Clarke — Catalyst Edition
LXR firmware, ELABS RLX / EntropiaLabs — original LXR-02 port and ENTROPIA
MOD FX, CLATTER — random kit archetype recipes (GPL-3.0), and Björn Fogelberg
— TR-707/808/909 patches and samples. Third-party components include JUCE
(AGPL-3.0 or commercial), the KLANG UI kit (AGPL-3.0) and
clap-juce-extensions (MIT).
