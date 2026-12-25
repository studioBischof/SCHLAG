# SCHLAG 1.1

**Release:** `v1.1`

**Download:** [`SCHLAG-1.1-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1/SCHLAG-1.1-win64.zip)

**Platform:** Windows x64 - VST3, CLAP, Standalone

SCHLAG 1.1 is the next stable release of the clear, easy-to-use LXR-inspired
drum synthesizer. It adds freely assignable voice engines per slot, Voice
Mixer solo, a compact four-column interface and a sharper sequencer, while
keeping the LXR-02 firmware DSP engine, Morphing, sample import, multi-out and
the factory library from 1.0.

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

- **Per-slot voice engines:** each of the six voice slots can run **Drum**,
  **Snare**, **Cymbal** or **Hi-Hat**. Click the already selected voice tab to
  open its voice-type menu; multiple slots may share an engine, and changing
  an engine resets that slot to the new engine's defaults and clears
  incompatible modulation destinations. Engine assignments (`voiceEngine1..6`)
  and seven role parameters per slot persist in kits, user presets and host
  state; embedded hardware kits keep their original stock mapping and imported
  presets their own slot types. Load Voice restores the preset slot's engine
  and role values too. Voice pages, LFO/Velocity destinations, FX sends
  columns, sequencer lanes, LOCK menus, Morph labels/RANDOM toggles, Voice
  Mixer captions and the preset context menu follow the current engine.
- **Engine-aware routing and targets:** modulation targets keep the hardware
  indices `0..228` and append two engine-role targets (`229`/`230`, 231
  choices total). The sequencer lock list has **229** entries and reflects
  each slot's engine; the two engine-role locks use pattern pseudo IDs
  `227`/`246`, translated by the engine bridge to firmware `223`/`224`.
- **Voice Mixer solo:** every channel strip inside the VOICE MIXER card now
  has an `S` button. A normal click selects only that voice (or switches the
  sole active solo off); only Shift-click adds or removes voices for multiple
  active solos. Solo is UI-only (not saved in the kit), preserves the stored
  Volume parameters and silences non-soloed slots via the engine's per-voice
  faders, including FX sends and direct outputs.
- **Four-column voice layout / compact editor:** voice pages are reorganized
  into four functional columns (source/FM/scope, MOD/CLICK/LFO, FILTER/AEG,
  MIX/VOICE MIXER) at **980 x 624** (resizable 735 x 468 .. 1960 x 1248,
  fixed 980/624 aspect ratio). Load Voice / Copy Voice / Paste Voice sit at
  the bottom of the fourth column; the last visible cards of the middle
  columns stretch to the shared bottom edge; the Hi-Hat engine keeps its wide
  two-column **HI-HAT** card.
- **Sequencer refinements:** step cells are square in the 32-step (1-bar)
  view and use the full lane height in the 64-step (4-bar) view so they stay
  readable when columns get narrow. Step faces are flat with bevel-only edges;
  the detail/velocity area below is more compact; the upper SEQ highlight
  panel starts below the `PRESETS CHANGE KITS` / `PRESETS SET NOTES` option
  row. Track labels and LOCK menus follow the engine assignment.
- **Scope and UI polish:** the active `PRE` / `POST` / `LFO` scope mode is
  shown in bold only without an underline. Selected popup rows now keep the
  normal text colour (red mark bar and bold text only, no red text); popup
  menu height and recording-dot spacing were refined. The tooltip rules and
  one-button Off/On toggles from 1.0 remain in place.
- **Fixes:** keyboard/steps on morph preview no longer use a dangling slot
  definition pointer; editing while a morph preview is active commits the
  morph to Kit A as intended. Voice-engine changes and Load Voice correctly
  sanitize incompatible destinations.
- **1.0 features retained:** AEG/filter/scope graphs, MIDI Solo, Morph &
  Random, Sample Import (Catalyst, TR-Patches, user WAVs, 248-slot warning),
  factory library (134 kits + Init Kit, 10 pattern sets), preset/pattern
  import (`.xml`/`.snd`, LXR-01/Catalyst SD folders), factory overrides and
  Reset to Factory, multi-out (stereo main + 6 mono buses), host tail 8 s /
  latency 1 sample, MIDI output and full keyboard operation for dropdowns and
  the preset browser.

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed** (PatternModel incl. undo/redo).
- `tools/run-checks.ps1 -SkipBuild`: **24 gates, 0 failed** (unit tests, 20
  headless modes/idle scenarios, audio safety, smoke, seq).
- Feature test modes incl. `--engines` (per-slot engines, role defaults,
  audio, multiple same engines, preset/host-state/Load Voice round-trips,
  engine-aware labels/locks, Voice Mixer solo buttons and solo audio),
  `--seqedit` (sequencer geometry/edits/locks/pattern flows), `--morphdisplay`
  (morph preview incl. keyboard stepping), `--graphs` (AEG/filter curves and
  live PRE/POST/LFO scope), `--presets`, `--presetbrowser`, `--state`,
  `--morph`, `--voiceclip`, `--midiinput`, `--multiinstance`, `--fx`,
  `--resize`, `--meter`, `--hihat`, `--idle`.
- Editor resize verification: start 980 x 624, fixed aspect 980/624, scales
  0.75x / 1.5x / 2.0x, minimum 735 x 468, maximum 1960 x 1248.
- Built with the pinned KLANG commit `f3ea250` (v1.6.13 base + popup/rec-dot
  UI fixes) for VST3, CLAP and Standalone; verified in Release builds.
- SHA-256 (`SCHLAG-1.1-win64.zip`, 14,196,920 bytes):
  `F0C736B51ACFF05A44D42E074E58C3B0DA57F84E8DCE6B4893DC28AFC126A7FA`

## Credits & licence

SCHLAG is free and open source software under **AGPL-3.0** (`LICENSE`).
The LXR-02 firmware DSP engine in `engine/` is **GPL-3.0-only** with the
additional terms in `engine/firmware/NOTICE.md` and is distributed as a
modified subset; see `NOTICE.md` and the Settings -> CREDITS card.

Thanks to Erica Synths - LXR-02 firmware (GPL-3.0), Sonic Potions / Julian
Schmidt - original LXR design and manuals, Brendan Clarke - Catalyst Edition
LXR firmware, ELABS RLX / EntropiaLabs - original LXR-02 port and ENTROPIA
MOD FX, CLATTER - random kit archetype recipes (GPL-3.0), and Bjoern Fogelberg
- TR-707/808/909 patches and samples. Third-party components include JUCE
(AGPL-3.0 or commercial), the KLANG UI kit (AGPL-3.0) and
clap-juce-extensions (MIT).
