# SCHLAG 1.1.1

**Release:** `v1.1.1`

**Download:** [`SCHLAG-1.1.1-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1.1/SCHLAG-1.1.1-win64.zip)

**Platform:** Windows x64 - VST3, CLAP, Standalone

SCHLAG 1.1.1 is a focused interface release on top of 1.1. Every voice page
now groups the tone-shaping controls before filter and envelope into one
combined card, with engine-aware placement and aligned rows. All 1.1 features,
the LXR-02 firmware DSP engine, presets and patterns are unchanged.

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

## Highlights

- **Combined voice tone card:** the former separate `OSC`, `FM`, `MOD` and
  `CLICK` cards are now one untitled card spanning the two left columns of
  every voice page. Its internal sub-blocks carry the headings `OSC`, `FM`,
  `MOD` and `CLICK` in the same title geometry (font, tracking, inset and rule
  line) as the other section cards. There is no outer title row or divider.
- **Engine-aware placement:** Drum 1-3 show `OSC` + `FM` on the left and
  `MOD` + `CLICK` on the right; Snare (no FM) shows `OSC` + `CLICK` on the left
  and `MOD` on the right; Cymbal and Hi-Hat swap FM/MOD (`OSC` + `MOD` left,
  `FM` + `CLICK` right) so both columns stay balanced.
- **Aligned second rows:** on Cymbal/Hi-Hat, `MOD` and `CLICK` share the same
  height; on Drum 1-3, `FM` and `CLICK` share the same height.
- **Hi-Hat:** the OSC sub-block is consistently titled `OSC` (the old HI-HAT
  card and title toggle are gone). The AEG card keeps the white Decay Closed
  curve and red Decay Open curve.
- **Layout:** `SCOPE` and `LFO` share the bottom row below the tone card;
  `FILTER`/`AEG` remain in column 3 and `<VOICE> MIX`/`VOICE MIXER` in column 4
  at the established 980 x 624 base size.
- **Under the hood / polish since 1.1:** KLANG UI API 2 with the explicit
  `klang_ui_legacy` theme family (submodule pin `5cb52f1`, including the
  physically separated `shared/core`, `shared/film` and `shared/legacy` UI
  kit), consistent arrow cursors across editor controls, aligned Drum click
  dropdown / Velo>Vol toggle rows, rimmed sequencer detail bars, and updated
  landing-page/screenshot copy. The `--hihat` regression test now checks the
  combined tone card and AEG geometry.

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed** (PatternModel incl. undo/redo).
- `tools/run-checks.ps1 -SkipBuild`: **24 gates, 0 failed** (unit tests, 20
  headless modes/idle scenarios, audio safety, smoke, seq), including the
  updated `--hihat` voice-page layout test.
- Release builds: VST3, CLAP and Standalone built with the pinned KLANG commit
  `5cb52f1` (UI API 2 / `klang_ui_legacy`); 30 mockup snapshots and the three
  landing-page screenshots refreshed.
- SHA-256 (`SCHLAG-1.1.1-win64.zip`, 14,289,487 bytes):
  `921C0EE511022DDB108A850EEFF661315580D33E26C196797441A76712338548`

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
