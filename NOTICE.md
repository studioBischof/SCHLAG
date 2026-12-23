# SCHLAG: copyright, licence and third-party notice

Copyright (C) 2026 studioBischof. All rights not expressly granted below are
reserved.

SCHLAG is free and open source software. The full licence text is in
[LICENSE](LICENSE).

## Overall licence: AGPL-3.0

Except for the components listed below, SCHLAG is licensed under the **GNU
Affero General Public License, version 3 (AGPL-3.0)**: you can redistribute
it and/or modify it under the terms of the AGPL-3.0 as published by the Free
Software Foundation.

The plugin combines code under two copyleft licences that can be combined
under AGPL-3.0 section 13 and GPL-3.0 section 13:

- SCHLAG's own code (including the shared KLANG UI kit) and the JUCE
  framework are under AGPL-3.0.
- The LXR-02 firmware DSP engine in `engine/` is under GPL-3.0-only with the
  additional permission and additional terms of
  [`engine/firmware/NOTICE.md`](engine/firmware/NOTICE.md). Those terms
  continue to apply to the engine part.

Because of the AGPL-3.0 components, the plugin is conveyed as a whole under
AGPL-3.0 (including the section 13 network clause).

## Corresponding source

Source code: <https://github.com/studioBischof/SCHLAG>

Clone with submodules (`external/KLANG` provides JUCE, the KLANG UI kit and
clap-juce-extensions):

    git clone --recursive https://github.com/studioBischof/SCHLAG.git

The corresponding source for a release is the repository state at the
matching release tag, including the pinned submodule version.

## LXR-02 firmware engine (`engine/`)

`engine/` contains a modified subset of the LXR-02 firmware sources,
copyright (C) 2012-2026 Erica Synths, licensed under **GPL-3.0-only** with
the additional permission and additional terms in
[`engine/firmware/NOTICE.md`](engine/firmware/NOTICE.md) (trademark clause
and marking of modified versions). The licence text is
[`engine/firmware/LICENSE`](engine/firmware/LICENSE); the third-party
components of the firmware tree (ST HAL, CMSIS, FatFs, ...) and their
licences are listed in `engine/firmware/NOTICE.md`.

SCHLAG is an independent project. It is not the official Erica Synths
firmware and is not affiliated with or endorsed by Erica Synths. Names such
as "Erica Synths", "LXR" and "LXR-02" are used only for truthful statements
of compatibility and origin.

## Third-party components

| Component | Location | Licence |
|---|---|---|
| LXR-02 firmware DSP engine (Erica Synths, modified) | `engine/` | GPL-3.0-only plus additional terms, see `engine/firmware/NOTICE.md` |
| JUCE 8.0.15 | `external/KLANG/vendor/JUCE` | AGPL-3.0 or commercial JUCE licence |
| KLANG UI kit (`klang_ui`, KLANG by studioBischof) | `external/KLANG/shared` | AGPL-3.0 |
| clap-juce-extensions | `external/KLANG/vendor/clap-juce-extensions` | MIT, Copyright 2019-2020 Paul Walker |
| CLATTER kit archetype recipes (adapted in `src/model/RandomKit.h`) | - | GPL-3.0, <https://github.com/clickysteve/clatter> |

The engine DLL is built from the `engine/` sources and embedded in the
plugin.

## Presets and pattern data

`presets/` (embedded as preset, pattern and sample data) includes community
content from the LXR-02 ecosystem:

- ELABS RLX / EntropiaLabs: the 11 ELABS kits, the imported ELABS RLX library
  (155 kits, 7 pattern sets) and the ELABS / ENTROPIA pattern sets.
- Björn Fogelberg (www.fogelberg.com): the TR-707/808/909 patch set for the
  LXR custom firmware 0.37 (`presets/TR-Patches/P001.SND`..`P009.SND`) and its
  16 samples (`presets/samples/TR-Patches/`), embedded as the `TR-Patches`
  factory bank and factory samples. The patches and samples are free to use
  and share for non-commercial purposes and must remain free (see
  `presets/TR-Patches/Instructions.txt`).

This content is also credited in the plugin's Settings tab (`CREDITS`). The
respective authors' terms apply to it.

## Trademarks

"Erica Synths", "LXR" and "LXR-02" are trademarks of Erica Synths. They are
not licensed under AGPL-3.0 or GPL-3.0; see `engine/firmware/NOTICE.md`.
