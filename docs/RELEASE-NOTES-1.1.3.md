# SCHLAG 1.1.3

**Release:** `v1.1.3`

**Download:** [`SCHLAG-1.1.3-win64.zip`](https://github.com/studioBischof/SCHLAG/releases/download/v1.1.3/SCHLAG-1.1.3-win64.zip)

**Platform:** Windows x64 - VST3, CLAP, Standalone

SCHLAG 1.1.3 adds a local MCP server for AI control, a GitHub update notice
in the Settings CREDITS card and the same UI polish as KLANG 1.7.3. Sound,
presets and pattern behaviour are unchanged.

## Highlights

- **MCP server:** own `MCP SERVER` section below the `MIDI` card in Settings
  with **Off | On**, **Copy URL** (`http://127.0.0.1:61171/mcp`), status line
  and a short explanation text. The local Streamable-HTTP endpoint binds to
  127.0.0.1 and runs while the plugin instance runs; the switch is stored as
  `mcpEnabled` in `Documents/SCHLAG/ui/gui-state.json`. Tools cover info,
  parameter read/write (including batch), kits/presets, pattern projects,
  pattern read/edit (steps, tracks, transpose, shuffle, kit mapping), active
  pattern, mutes, voice triggers, transport/recording and MIDI notes.
- **Update notice fix:** the GitHub update check now reads the public Atom feed
  (`releases.atom`) first; the unauthenticated REST API (`releases/latest`) is
  limited to 60 requests/hour per IP and answered 403 on shared NAT addresses,
  which silently suppressed the notice. REST stays as fallback.
- **GitHub update notice:** the CREDITS card shows
  `SCHLAG v1.1.3 - an update is available on GitHub: v1.1.4` next to the
  version line when a newer release exists, as plain status text (not a link;
  the clickable GitHub URL line sits underneath).
- **Hover keyboard operation:** without clicking into a control, just hover a
  dropdown, toggle/button, knob or slider and use the arrow keys to step or
  select it directly (fine step on knobs and sliders); hovering takes the keys
  from a previously clicked control, while open popups, dialogs and text
  fields keep their keys.
- **Settings polish:** the credits heading now reads
  `THANKS TO THE OPEN SOURCES FROM`; the hidden update label is no longer a
  duplicate tab target.
- **Shared UI kit:** updated to KLANG 1.7.3 with the shared GitHub update and
  MCP server headers.
- **Tests / docs:** new `SCHLAGRender --check-mcp` gate (26 gates total);
  manual, README, landing page, roadmap and handoff updated.

## Verification

- `SCHLAGTests`: **5280 checks, 0 failed**.
- `tools/run-checks.ps1`: **26 gates, 0 failed** (including `--check-mcp` and
  audio-safety).

## Credits & licence

SCHLAG is free and open source software under **AGPL-3.0** (`LICENSE`).
The LXR-02 firmware DSP engine in `engine/` is **GPL-3.0-only** with the
additional terms in `engine/firmware/NOTICE.md` and is distributed as a
modified subset; see `NOTICE.md` and the Settings -> CREDITS card.
