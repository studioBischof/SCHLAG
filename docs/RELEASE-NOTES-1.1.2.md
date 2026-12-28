# SCHLAG 1.1.2

**Release:** `v1.1.2`

**Download:** [`SCHLAG-1.1.2-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1.2/SCHLAG-1.1.2-win64.zip)

**Platform:** Windows x64 - VST3, CLAP, Standalone

SCHLAG 1.1.2 is an accessibility and interface release on top of 1.1.1. It
brings the **ALLY** keyboard/focus and screen-reader layer to every page,
dialog and overlay, switches the shared UI kit to `schlag_ui` (KLANG v1.7.2),
refines the voice-page layout (`AEG` above `FILTER`; `<VOICE> MIX` and
`VOICE MIXER` in one shared card), and keeps all sound, preset and pattern
behaviour unchanged.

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

- **ALLY keyboard control:** **Tab / Shift+Tab** walks every visible control
  on the active page and header in visual order, with a theme-appropriate 2 px
  focus ring drawn only while navigating from the keyboard. **Arrow keys**
  adjust knobs, sliders, toggles, choices, the FX send matrix, the sequencer
  step grid and graphs; **Enter/Space** activates the focused control;
  **Esc** or a mouse click clears the ring.
- **Focus traps:** `PresetNameDialog`, the missing-sample overlay and open
  `BrowserPopup` lists trap Tab; open lists keep their own arrow, Home/End,
  Enter/Space and Esc handling.
- **Accessibility:** SCHLAG-specific controls expose accessibility titles,
  descriptions, current values and press actions (`PowerToggle`,
  `SendMatrixComponent`, `CurvePlot`, `ScopeModeSwitch`, `ScopeWaveform`,
  `PatternPage`, single-button toggles, LFO sync toggles, header/voice pages
  and dialog fields); shared controls inherit handlers from the updated
  shared kit.
- **Voice-page layout:** column 3 shows `AEG` above `FILTER` as separate
  cards; column 4 merges `<VOICE> MIX` and `VOICE MIXER` into one card with
  both headings kept inside it (MIX controls above the six mixer faders,
  captions and SOLO row). The combined OSC / FM / MOD / CLICK tone card from
  1.1.1 is unchanged.
- **UX polish:** keyboard-only focus visuals, accessible dialog labels and
  controls, tooltips/titles for voice/page/header controls, and pattern
  dropdown labels; reference snapshots and landing screenshots refreshed for
  the final voice-page layout.
- **Shared UI kit:** `external/KLANG` updated to KLANG `9065e5f` (v1.7.2);
  the legacy UI target is now **`schlag_ui`** (was `klang_ui_legacy`, UI API 2
  unchanged). Obsolete `KLANG_VIDEO_THEME`/`KLANG_CUSTOM_FONT` CMake options
  were removed.
- **Tests / docs:** new headless `SCHLAGRender --audit-interaction` gate
  verifies tab order on all five pages, Shift+Tab wrap, Esc/activation,
  dialog/overlay/browser focus traps, cursor/hover policy and accessibility
  labels; `tools/run-checks.ps1` now runs **25 gates**. README, architecture,
  handoff, roadmap, manual and landing page were updated.

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed** (PatternModel incl. undo/redo).
- `tools/run-checks.ps1`: **25 gates, 0 failed** (unit tests, 21 headless
  modes including `--audit-interaction`, audio safety, smoke, seq).
- `SCHLAGMockup --snapshot`: **30/30** reference snapshots match the final
  layout (voice pages, `AEG` above `FILTER`, merged MIX / VOICE MIXER card);
  landing screenshots (`docs/screenshot-{dark,middark,cream}.png`) refreshed;
  VST3, CLAP, Standalone, Mockup, Tests and Render built.
- Audio processing and reference hashes are unchanged.
- SHA-256 (`SCHLAG-1.1.2-win64.zip`, 14,360,624):
  `1D6473FA43C322D1B7200899572C238E6EC62427F2B07901AB322FCEA6919256`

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
