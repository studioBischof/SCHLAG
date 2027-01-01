# SCHLAG 1.1.4

**Release:** `v1.1.4`

**Download:** [`SCHLAG-1.1.4-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1.4/SCHLAG-1.1.4-win64.zip)

**Platform:** Windows x64 - VST3, CLAP, Standalone

SCHLAG 1.1.4 is a maintenance release: tooltip texts and the Settings
credits are editable user files in `Documents/SCHLAG`, **Rescan Folder**
reloads them live, and the Standalone adds ASIO support and the SCHLAG app
icon. Sound, presets and pattern behaviour are unchanged.

## Highlights

- **Editable user texts:** two new files in the SCHLAG user folder:
  - `Documents/SCHLAG/Tooltips.json` - hover explanations for controls and
    parameters. The template is created on first start with **all keys empty**;
    SCHLAG ships no built-in tooltip texts, an empty key simply shows no
    tooltip.
  - `Documents/SCHLAG/Credits.json` - the Settings CREDITS card (`heading`,
    `credits` list, `licenseHeading`, `license` list); the previous built-in
    wording stays as fallback when the file is missing.
  - Existing user files are never overwritten: only missing keys (tooltips) or
    a missing file (credits) are added.
- **Tooltip keys:** parameter controls use the APVTS parameter ID (`p20`,
  `p82`, `masterVolume`, `fxDelayTime`, `lock1Dest`, ...); buttons, tabs and
  status controls use named keys (`copyVoice`, `seqPlay`, `tabSeq`,
  `voiceTab.0`, `presetBox`, `rescanFolder`, ...). Dynamic keys support
  placeholders: `patternLabel` / `patternLabelPending` (`{active}`,
  `{pending}`) and `presetPatternInfo` / `presetPatternButton` (`{project}`,
  `{slot}`, `{count}`). In the VOICE MIXER the hover tip resolves the
  `p88`..`p93` text of the voice strip under the mouse, falling back to
  `mixerFaders`.
- **Live reload:** Settings -> **Rescan Folder** re-reads `Tooltips.json` and
  `Credits.json` and updates hover tips, dynamic pattern/preset-pattern texts
  and the credits block without restarting the plugin or rebuilding it.
- **Standalone:** ASIO support (`JUCE_ASIO=1`) and the SCHLAG app icon
  (`icons/SCHLAG_icon.svg`, also the favicon motif). The Standalone target is
  opt-in and no longer part of default builds.
- **Docs:** README rewritten in KLANG style, manual, landing page, roadmap and
  handoff updated; `AGENTS.md` describes the text/tooltip rules (text-only
  changes need no build).

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed**.
- `tools/run-checks.ps1`: **26 gates, 0 failed** (unit tests, audio safety,
  interaction audit, MCP, smoke and sequencer checks).
- SHA-256 (`SCHLAG-1.1.4-win64.zip`, 14,622,226 bytes):
  `3EB828BD3E1952852AB3CB7A639336B9DF25DEB26858B7B03D91C2DCA521FA1F`

## Credits & licence

SCHLAG is free and open source software under **AGPL-3.0** (`LICENSE`).
The LXR-02 firmware DSP engine in `engine/` is **GPL-3.0-only** with the
additional terms in `engine/firmware/NOTICE.md` and is distributed as a
modified subset; see `NOTICE.md` and the Settings -> CREDITS card.
