# SCHLAG 0.2.0 Alpha

**Release:** `v0.2.0-alpha`

**Download:** [`SCHLAG-0.2.0-alpha-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v0.2.0-alpha/SCHLAG-0.2.0-alpha-win64.zip)

**Platform:** Windows x64 · VST3, CLAP, Standalone

## Download contents

- `SCHLAG.vst3` — VST3 plugin bundle
- `SCHLAG.clap` — CLAP plugin bundle
- `SCHLAG.exe` — Standalone application
- `README.md`
- `LICENSE` (AGPL-3.0)
- `NOTICE.md` (third-party notices; LXR-02 engine GPL-3.0)
- `engine/firmware/LICENSE` (GPL-3.0 engine licence)
- `engine/firmware/NOTICE.md` (engine copyright, licence and trademark notice)

The LXR-02 engine DLL is embedded in the plugin bundles; no separate DLL is
needed. Settings and user presets live in
`Documents/SCHLAG/ui/gui-state.json` and `Documents/SCHLAG/presets`.

## Highlights

- **AEG envelope graph** on every voice page: exact firmware `slopeEg2`
  simulation on a logarithmic 1 ms–30 s time axis, explicit Repeat cycles and
  correct Attack 0 handling. On Hi-Hat the white Decay Closed curve is drawn
  with the red Decay Open curve below it.
- **Filter frequency-response graph** matching the selected filter type,
  frequency and resonance.
- **SCOPE section below CLICK** with PRE / POST / LFO switch: PRE is amp-EG
  gated, POST shows the selected voice block, LFO is live. Display-paced via
  VBlank at ~60 fps; background AEG/filter graphs pause while LFO is shown.
- **MIDI Solo**: channel-1 keyboard plays the selected voice with keyboard
  pitch and velocity; the button shows a red dot and the active voice tab is
  highlighted red.
- **Hi-Hat two-column card**: OSC + one AEG (Attack, Dec CL, Slope, Dec OP;
  Dec OP red) in the HI-HAT card; FILTER / MIX / VOICE MIXER stay in column 3.
- **Editor 740 × 776** (resizable 555×582..1480×1552, fixed 740/776 aspect
  ratio); Copy/Paste Voice moved below the VOICE MIXER in column 3.

## Host & engine changes

- Host metadata: reported tail length **8 s**, latency **1 sample**.
- Global kit follow now runs in the processor (also headless / without an
  editor).
- State stores track mutes (`mutes`); state version and payloads are validated
  before the live state is touched (unknown versions and malformed payloads are
  rejected).
- CLAP block-split compensation keeps the sequencer and FX clock continuous
  when CLAP splits a host block at parameter events with repeated PPQ.
- Threading and preset fixes.

## Performance

- `applyKit` parameter-pointer cache.
- User-preset rescan cache and GuiState cache.
- `PatternModel` history uses `std::deque`.
- Resampler ring buffer.
- `SeqClock` micro-optimisation.
- UI caches for curve/meter paths.

## Fixes

- AEG curve display: Attack 0 starts at 0 and reaches full scale immediately;
  Repeat cycles are visible before the final decay; log time axis keeps short
  and long envelopes readable.
- Hi-Hat layout and envelope display corrected (shared OSC, single AEG with
  red Decay Open knob/curve).
- Scope capture and mode switching stabilised (PRE/POST/LFO, voice switching).

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed** (PatternModel incl. undo/redo).
- `tools/run-checks.ps1`: **23 gates** green (unit tests, 19 headless modes /
  idle scenarios, audio safety, smoke, seq).
- New harness modes: `--graphs` (AEG/filter curve math + live PRE/POST/LFO
  scope capture), `--skipbench` (SeqClock large-locate benchmark, diagnostic).
- Bit-identity checks for neutral/bypassed paths and existing regression
  renders remain unchanged.
- Verified in VST3, CLAP and Standalone builds.
- SHA-256 (`SCHLAG-0.2.0-alpha-win64.zip`, 10,764,369 bytes):
  `B6CE01A9255C9385D7BADC0A0B0B981FB0E596F489DD4B04AC075577A335F6C5`

## Credits & licence

SCHLAG is free and open source software under **AGPL-3.0** (`LICENSE`).
The LXR-02 firmware DSP engine in `engine/` is **GPL-3.0-only** with the
additional terms in `engine/firmware/NOTICE.md` and is distributed as a
modified subset; see `NOTICE.md` and the Settings → CREDITS card.

Thanks to Erica Synths — LXR-02 firmware (GPL-3.0), ELABS RLX / EntropiaLabs
(original LXR-02 port), and CLATTER (random kit archetype recipes, GPL-3.0).
Third-party components include JUCE (AGPL-3.0 or commercial), the KLANG UI kit
(AGPL-3.0) and clap-juce-extensions (MIT).
