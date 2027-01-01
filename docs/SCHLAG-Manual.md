# SCHLAG - Manual

<p align="center">
  <img src="screenshot-middark.png" width="740" alt="SCHLAG drum synthesizer interface in the Mid-Dark theme">
</p>

This manual collects the reference documentation for SCHLAG, an LXR-02-inspired
drum synthesizer (VST3, CLAP and Standalone) built around the LXR-02 firmware
sound engine. It follows the instrument from the header and the preset library
through the six voice pages and their synthesis sections, the FX page, the
64-step parameter-lock sequencer, Morph, Settings, MIDI and multi-output,
and closes with engine notes and the sources for the synthesis descriptions.

## Manual Contents

- [Interface and Themes](#Interface%20and%20Themes)
- [Keyboard and Accessibility](#Keyboard%20and%20Accessibility)
- [Header and Navigation](#Header%20and%20Navigation)
- [Presets and Kits](#Presets%20and%20Kits)
- [Voice Pages](#Voice%20Pages)
- [Oscillator (OSC)](#Oscillator%20%28OSC%29)
- [Amplitude Envelope (AEG)](#Amplitude%20Envelope%20%28AEG%29)
- [Modulation (MOD)](#Modulation%20%28MOD%29)
- [Frequency Modulation (FM)](#Frequency%20Modulation%20%28FM%29)
- [Click (Transient Generator)](#Click%20%28Transient%20Generator%29)
- [Filter](#Filter)
- [LFO](#LFO)
- [Mix and Voice Mixer](#Mix%20and%20Voice%20Mixer)
- [Scope](#Scope)
- [FX Page](#FX%20Page)
- [Sequencer](#Sequencer)
- [Morph](#Morph)
- [Settings](#Settings)
- [MIDI and Multi-Output](#MIDI%20and%20Multi-Output)
- [Engine and Architecture Notes](#Engine%20and%20Architecture%20Notes)
- [Sources and Acknowledgements](#Sources%20and%20Acknowledgements)

Each reference entry follows the same structure:

- **What** - what the parameter or control changes.
- **Effect** - how the sound or the playback reacts and which section is affected.
- **Use** - musical applications and why it is useful.
- **Details** - optional notes about ranges, values, voice differences, engine
  behaviour and settings worth trying.

<a id="Interface and Themes"></a>

## Interface and Themes

SCHLAG has six voice slots (tabs `DRUM 1`, `DRUM 2`, `DRUM 3`, `SNARE`,
`CYMBAL`, `HIHAT` with their stock engines) and four utility pages (`FX`,
`SEQ`, `MORPH`, `SETTINGS`). Each slot can run one of four voice engines:
**Drum**, **Snare**, **Cymbal** or **Hi-Hat**; the tab title and all page
labels follow the assigned engine (see Voice Pages). The editor is laid out
on a four-column grid (224 px columns, 16 px gaps, 18 px outer margin) at a
base size of **980 x 624 px** and scales freely from **735 x 468** to
**1960 x 1248 px** with a fixed aspect ratio (980/624). No permanent numeric
readouts clutter the panels: knob captions show the value while dragging, and
momentary buttons flash inverted on click. Empty sections are hidden and the
columns reflow. Every voice page starts with one untitled combined tone
card spanning the two left columns; its internal sub-blocks are titled
`OSC`, `FM`, `MOD` and `CLICK` (the Hi-Hat sub-block is also titled `OSC`)
using the same title geometry as the other section cards.

Dropdowns and the two-column preset browser can be operated with the mouse or
the keyboard. In every popup list the current/selected entry is marked by a
red bar on the left and a bold label in the normal text colour; the label is
never tinted red, matching the KLANG synthesizer's list styling.

### What and Effect

Three themes are available: **Mid-Dark** (default, a mid-dark slate between
Dark and Cream), **Dark** and **Cream**. Clicking the SCHLAG title or subtitle
cycles Dark -> Mid-Dark -> Cream, and Settings -> THEME selects a theme
directly. Theme and Settings choices are stored in
`Documents/SCHLAG/ui/gui-state.json` as user-global GUI settings, not in the
sound preset; loading a preset never changes the theme.

### Use

Pick Dark or Mid-Dark for low-light studio work and Cream for bright rooms or
printed screenshots. Theme choice is aesthetic and has no effect on audio.

### Details

Theme state and the Settings-page choices (`midiStartNote`,
`midiPadKeyLayout`, `midiOut`, `voiceOut1..6`) persist in `gui-state.json`;
unknown JSON properties are preserved, and a host project state loaded later
wins over the saved UI state.

<a id="Keyboard and Accessibility"></a>

## Keyboard and Accessibility

SCHLAG is fully operable with the keyboard. The keyboard focus layer is
purely additive: moving the mouse or clicking a control behaves exactly as
before, and the focus ring is only painted while Tab navigation is active
(never in mouse or snapshot states).

### What

- **Tab / Shift+Tab** walks all visible, enabled controls on the active page
  in visual order: first the header (top row Undo/Redo, preset selector,
  Previous/Next, Save/Save As and the five master knobs; second row voice
  tabs, SOLO KEYS, FX/SEQ power toggles and the page tabs), then the active
  page from left to right through its columns and top to bottom inside each
  column. Hidden pages and empty sections are skipped.
- The focused control is highlighted with a 2 px outline in the theme's
  primary ink colour (light on Dark/Mid-Dark, dark on Cream).
- **Arrow keys** operate the focused control: knobs and sliders step their
  value, choices and toggles/segment groups step through their options,
  LFO Sync and power toggles switch, the scope and its PRE/POST/LFO switch
  cycle modes, the FX send matrix moves its cell cursor, and the sequencer
  step grid moves its track/step cursor.
- **Hover operation:** without clicking into a control, point the mouse at a
  dropdown, toggle/button, knob or slider and use the arrow keys to step or
  select it directly (knobs and sliders use their fine step). Hovering another
  control takes the keys from a previously clicked one; open popups, dialogs
  and text fields keep their own keys.
- **Enter / Space** activates the focused control: buttons click, choices
  open or step, toggles switch, the FX send matrix steps the selected send
  value, the sequencer grid toggles the current step, and the envelope or
  filter graph toggles its live animation when Settings -> ANIMATIONS is set
  to `Icon`.
- **Esc** or any mouse click clears the focus ring.
- **Focus traps:** the preset dialog (Rename, Save, Save As, Import, Save
  User Patterns), the missing-sample overlay and the two-column preset
  browser trap Tab so focus cannot wander to the page behind them. Open
  dropdown/preset browser lists keep their existing arrow/Home/End/Enter/Esc
  handling; the browser returns focus to its dropdown when closed. Text
  fields in dialogs receive real keyboard focus for typing, while all other
  controls keep the editor-level key router active. Existing keyboard
  behaviour of dropdowns, the preset browser and the preset dialog is
  preserved.

### Accessibility

Every interactive control exposes a role, title, description and - where
applicable - a current value text and a press action to assistive
technology (Windows Narrator / UI Automation). The shared KLANG UI kit
supplies this for knobs, dropdowns, toggles, push buttons and links; the
SCHLAG-specific controls add their own handlers:

- knobs and sliders report their caption and formatted value;
- choices and toggles report their option/On-Off state and a press action;
- the FX send matrix reports the selected bus/voice send value;
- the sequencer grid reports the selected transition and current step state;
- envelope/filter graphs, scope waveform, scope mode switch, power/LFO sync
  toggles and the single-button Off/On toggles report titles, descriptions,
  values and actions;
- preset dialog text fields are labelled `Preset name`, `Preset
  description` or `New folder name`, and the destination folder selector is
  labelled `Destination folder`.

### Verification

`SCHLAGRender --audit-interaction` checks the cursor/hover policy and
accessibility labels in the component tree, cycles Tab through all five
pages (checking visual order, Shift+Tab wrap and Esc), activates controls
with Enter/arrows and verifies the focus traps of the preset dialog, the
missing-sample overlay and the open preset browser. It is one of the gates
in `tools/run-checks.ps1`; `SCHLAGMockup` snapshots remain 30/30
pixel-identical because the focus ring only appears during keyboard use.

<a id="Header and Navigation"></a>

## Header and Navigation

<a id="Undo and Redo"></a>

### Undo / Redo

> **What:** The `<` and `>` buttons at the left of the top row step backwards
> and forwards through edit history.
>
> **Effect:** On the voice, FX, Morph and Settings pages they undo/redo APVTS
> parameter edits. On the **SEQ** page (page index 2) they act on the pattern
> history instead (`PatternModel` undo/redo), including pattern actions, drag
> gestures and pattern-set loads.
>
> **Use:** Compare edits quickly, recover an overwritten pattern, or step back
> after loading a different pattern set.
>
> **Details:** The APVTS uses one `UndoManager`; pattern edits use a separate
> history of up to 32 snapshots (including the full 64-slot snapshot and the
> kit map for pattern-set loads). Each gesture or pattern action is one undo
> step. Loading a host project state starts a fresh history.

<a id="Preset Dropdown and Prev Next"></a>

### Preset Dropdown, Prev / Next

> **What:** `presetBox` opens the two-column preset browser; `<` and `>` step
> through all presets in the same sorted browser order across folders and wrap
> around at the very ends.
>
> **Effect:** Choosing a preset loads its complete sound state into the
> instrument (voice parameters, faders, FX, master settings). `<` and `>`
> continue from the last entry of a folder into the first entry of the next
> folder (and backwards into the previous folder); Init Kit at the root is
> included. The folder tree starts with the four installed factory banks
> `ELABS`, `LXR01`, `LXR02` and `TR-Patches`, followed by a divider line, then every user
> folder under `Documents/SCHLAG/presets`, then presets without a folder (Init
> Kit last). `USER`, `HRTL DLC` and `UNTZKITS` are not embedded: they appear
> only when those folders/files exist in `Documents/SCHLAG/presets`. Subfolder
> columns may be taller than the root list (up to the available panel height).
>
> **Use:** Audition kits quickly across the whole library and your own presets,
> or open the browser to reach the factory banks and the user preset
> folders (Pattern Sets are only listed in the sequencer's LOAD browser, not in
> this preset dropdown).
>
> **Details:** Hovering an entry shows its description in the side card. A
> preset that belongs to one or more pattern sets also loads the matching
> Pattern Set slot over the sequencer when KIT FOLLOW is ON (see Preset ->
> Pattern under [Presets and Kits](#Presets%20and%20Kits)); with KIT FOLLOW
> OFF only the kit is loaded. Init Kit is associated with the built-in `INIT`
> pattern set (slot 0, a copy of the first ELABS factory pattern); a fresh
> instance already has this pattern in the sequencer, and selecting Init Kit
> with KIT FOLLOW ON loads it.
>
> **Keyboard:** The closed dropdowns and the open preset browser are fully
> keyboard-operable. With focus on the closed preset dropdown, Up/Left and
> Down/Right step through the preset browser order (the same order as the
> header `<`/`>` buttons, wrapping at the ends) and Return/Space opens the
> preset browser. In the open browser, Up/Down move the highlight, Left/Right
> change folder columns, Home/End jump to the first/last entry, Return loads
> the highlighted entry and Escape closes it; closing returns keyboard focus
> to the dropdown. All other dropdowns (wave/sample lists, FM Mode, filter
> type, modulation destinations, lock targets, pattern and model lists, ...)
> step with Up/Left (previous) and Down/Right (next) while closed, wrapping
> through enabled entries and skipping empty sample slots, with Home/End
> jumping to the first/last entry and Return/Space opening the list. Popup
> rows mark the current entry with a red bar on the left and bold text in the
> normal text colour (no red text). This behaviour lives in the shared KLANG
> UI kit (`PresetComboBox` / `ModelComboBox`, `BrowserPopup`), so both KLANG
> and SCHLAG use it.

<a id="Save and Save As"></a>

### Save / Save As

> **What:** `Save` stores the current sound to the selected preset in place;
> `Save As` opens the Save Preset dialog for folder, name and description.
>
> **Effect:** Save and Save As both open the KLANG-style `PresetNameDialog`.
> On a user preset, Save edits its XML file in place. On an embedded factory
> preset (Init Kit, ELABS, LXR01, LXR02, TR-Patches), Save opens the in-place
> dialog with the fixed identity (`<Factory-Ordner> / <PresetName>`, e.g.
> `ELABS / TEKKNO`) and stores the current sound as an override under
> `Documents/SCHLAG/presets/.factory_overrides/`; the preset stays in its
> factory folder/name and no new user preset entry is created. Save As always
> creates a new user preset copy in `Documents/SCHLAG/presets`.
>
> **Use:** Store tweaked sounds under `Documents/SCHLAG/presets` and organise
> them in subfolders, or tweak a factory kit without leaving its factory spot.
>
> **Details:** Names may be up to 96 characters and use letters, numbers,
> spaces and `_ - + &`; names are validated inline. The dialog includes a
> DESCRIPTION field prefilled with the current description (also stored in a
> factory override). Folders and subfolders can be chosen and created when
> saving. The saved override is loaded instead of the embedded kit; right-click
> the preset and choose **Reset to Factory** to delete the override and restore
> the embedded factory sound. See
> [Presets and Kits](#Presets%20and%20Kits).

<a id="Header Knobs"></a>

### TUNE, SMP RATE, FILTER, MASTER

> **What:** The four knobs at the right of the top row control global master
> values:
>
> - **TUNE** (`masterTune`, -24 .. +24 semitones, shown with sign): master
>   transpose applied to played MIDI/keyboard notes and sequenced notes.
> - **SMP RATE** (`p114`, Master Sample Rate, 1 .. 127): global sample-rate
>   reduction of the LXR engine.
> - **FILTER** (`fxFilter`, 0 .. 127, default 64): master filter of the
>   ENTROPIA FX chain. Left of centre is a low pass (towards 50 Hz), centre is
>   open, right of centre is a high pass (up to 8 kHz).
> - **MASTER** (`masterVolume`, 0 .. 100): output volume after the engine.
>
> **Effect:** TUNE shifts the pitch of notes played into the plugin (MIDI
> notes, keyboard/MIDI Solo and sequencer notes) without changing stored step
> notes or kit tuning. SMP RATE reduces the
> internal sample rate of all six voices for lo-fi grit; value 1 is the extreme
> left setting and remains audible, and 0 is clamped to 1. FILTER sweeps the
> whole kit through the ENTROPIA master filter (LP left, HP right); its
> resonance is set on the FX page. MASTER scales the
> summed output with a short smoothed gain.
>
> **Use:** TUNE transposes a whole kit to fit a track; SMP RATE turns clean
> drums into crunchy 8/12-bit-style material; FILTER is a quick DJ-style
> master sweep; MASTER balances the plugin inside a project. Morph is on the
> MORPH page.
>
> **Details:** Values appear in place of the captions while dragging; double-
> clicking a knob resets it to its parameter default. TUNE is applied when a
> note is triggered (`note + tune`, clamped to 0..127), for live notes and
> every sequenced step. The header output
> meter sits to the right of MASTER and shows the master output peak after
> volume with a short release. The same filter and its resonance also sit in
> the FX page's MASTER INSERTS frame (`fxFilter`, `fxFilterReso`).

<a id="Solo Keys"></a>

### SOLO KEYS (MIDI Solo)

> **What:** Header toggle (placed directly after the `HIHAT` tab, before `FX`)
> that switches channel-1 MIDI keyboard input into solo-keyboard mode.
>
> **Effect:** While active, channel-1 notes play the currently selected voice
> with keyboard pitch and velocity instead of triggering the seven pad
> mappings. The button shows a red dot and the active voice tab is highlighted
> red.
>
> **Use:** Audition or play a single voice melodically (for example a Drum
> voice as a bass/tom or the Snare as a pitched instrument) without changing
> the pattern.
>
> **Details:** The Hi-Hat tab targets the closed Hi-Hat engine voice for Solo
> Keys. SOLO KEYS does not change MIDI channels 2-8, which remain chromatic
> per voice. See [MIDI and Multi-Output](#MIDI%20and%20Multi-Output).

<a id="Tabs and Power Toggles"></a>

### Tabs and Power Toggles

> **What:** The second header row holds the voice tabs `DRUM 1` .. `HIHAT`,
> then `SOLO KEYS`, followed by the page tabs `FX`, `SEQ`, `MORPH`,
> `SETTINGS`, and a small bar-style power toggle in front of `FX` and `SEQ`.
>
> **Effect:** The power toggles are the APVTS parameters `fxOn` and `seqOn`
> and are mirrored by an OFF/ON toggle on their pages. `fxOn` enables
> the ENTROPIA MOD FX chain (ON) or bypasses the FX section (OFF) and
> also serves as the FX page enable; `seqOn` gates the internal sequencer's
> transport output. Morph has no on/off switch: it simply follows the Morph
> amounts (all amounts at 0 = un-morphed).
>
> **Use:** Compare a dry (bypassed) FX sound, stop the sequencer without leaving
> the page, or leave all Morph amounts at 0 to hear a kit without morph
> interpolation.
>
> **Details:** Voice tabs briefly glow when their voice produces signal. The
> active page tab is highlighted. Tabs 0..5 are six freely assignable slots
> that map by default to Drum 1..3, Snare, Cymbal and Hi-Hat. Clicking the
> already selected voice tab opens its voice-type menu (Drum, Snare, Cymbal,
> Hi-Hat), so several slots can run the same engine. Changing a slot's engine
> resets that slot to the new engine's defaults and clears modulation
> destinations that are not valid for it; the assignment and seven role
> parameters per slot are saved in presets and host state.

<a id="Presets and Kits"></a>

## Presets and Kits

SCHLAG separates the **sound** from the **pattern data**:

- A **preset / kit** is the complete APVTS sound state plus the chosen Kit A/B
  morph references. It is stored either embedded as factory/library data or as
  an XML file under `Documents/SCHLAG/presets`.
- **Patterns** live in the session state (host project) or in an embedded
  **Pattern Set**. With KIT FOLLOW ON, loading a preset from the main preset
  dropdown whose kit has a matching pattern set also carries its pattern(s)
  into the sequencer; with KIT FOLLOW OFF only the kit changes and the current
  pattern stays.

The preset browser is the KLANG two-column `BrowserPopup`: folder tree on the
left, entries on the right, description side card, sorted folders and entries.

<a id="Factory Kits and Pattern Sets"></a>

### Factory Kits and Pattern Sets

> **What:** Four factory banks are embedded at the root:
> **`ELABS`** (11 embedded ELABS kits), **`LXR01`** (29 kits), **`LXR02`**
> (85 kits) and **`TR-Patches`** (9 TR-707/808/909 patches by Björn Fogelberg,
> with their 16 embedded TR-Patches samples) - 134 kits plus Init Kit.
> `USER`, `HRTL DLC` and `UNTZKITS` are
> **not embedded**; they exist only as normal user preset files in
> `Documents/SCHLAG/presets/<folder>/` when present. Below the factory
> folders a divider separates every user folder under
> `Documents/SCHLAG/presets` and then the presets that live in no folder
> (including **Init Kit** at the end); there is no extra My Presets wrapper
> folder. **Pattern Sets** are the 10 built-in sets (7 imported ELABS RLX
> projects plus the built-in ELABS set with 6 kits, the ENTROPIA set and the
> INIT set with the Init Kit pattern; imported LXR project folders and saved
> user pattern sets add entries under `User Patterns`).
>
> **Effect:** Factory presets are embedded sounds by default; user-folder
> entries (including `USER`, `HRTL DLC`, `UNTZKITS` when present, and every
> import) are loaded from `Documents/SCHLAG/presets`, and each folder appears
> directly at the top level of the preset browser. All imports land in that
> user preset folder. Factory presets can be overwritten with the current sound
> via **Save** while the preset stays in its factory folder/name; the override
> XML is stored in the hidden folder
> `Documents/SCHLAG/presets/.factory_overrides/`
> (`init-kit.xml` for Init Kit, `kit-<kitIndex>.xml` for the embedded kit
> banks) and is never listed as a user preset. Right-click a factory preset and
> choose **Reset to Factory** to remove the override and restore the embedded
> sound. Pattern sets replace all 64 pattern slots in the
> `PatternModel` and mark them dirty for the engine. Pattern Sets are listed
> in the sequencer's **LOAD** browser (`Pattern Sets` folder with `Factory`
> and `User Patterns` subfolders), not in the normal preset dropdown; the
> normal dropdown lists kits/presets, and selecting a preset loads the pattern
> set associated with its kit when KIT FOLLOW is on. Loading a pattern set from
> the LOAD browser never changes the current kit.
>
> **Use:** Start from classic LXR/ELABS kits, use a full pattern set as a
> starting point, or load a clean Init Kit and build a drum kit from scratch.
>
> **Details:** 134 embedded factory kits plus Init Kit give **135** presets
> available to the Morph Kit A/B selectors (Init Kit + 134 embedded kits).
> The TR-Patches patches play their 16 embedded TR-Patches samples through the
> oscillator/FM sample waveforms (after the Catalyst samples in the wave menu).
> User-folder presets (`USER`, `HRTL DLC`, `UNTZKITS` and your own presets) are
> loaded from disk and are not part of the embedded kit table.
> Pattern-set names carry their non-empty pattern count in the name (for
> example `ELABS (6)`); no separate `N patterns` subtitle line is shown.
> The 10 built-in sets are: 7 imported ELABS RLX projects, ELABS (`TEKKNO`,
> `BOOM808`, `ELECTRO`, `LOFIDUST`, `INDUSTRL`, `MINIMAL`), ENTROPIA
> (`NTRPBT1`) and INIT (`Init Kit`; one pattern in slot 0, reused from the
> first factory pattern, already loaded in the sequencer on a fresh instance). Imported LXR
> project folders and sets saved with the SEQ `SAVE` button are stored below
> `Documents/SCHLAG/presets/.pattern_sets/` and appear in the `User Patterns`
> subfolder of `Pattern Sets` in the sequencer's LOAD browser; their kit
> presets are saved as user presets and linked by kit name.

<a id="My Presets"></a>

### User Presets (`Documents/SCHLAG/presets`)

> **What:** Every preset from the user preset folder is an XML file in
> `Documents/SCHLAG/presets` (with optional subfolders). Folder entries are
> shown directly in the preset browser's user section after the divider; root
> XML files are shown as presets without a folder. There is no extra
> `My Presets` wrapper folder. `USER`, `HRTL DLC` and `UNTZKITS` are ordinary
> user folders in this location and are never embedded or recreated by the
> plugin.
>
> **Effect:** The user preset folder is scanned recursively and cached by
> path + modification time + size; `Rescan Folder` or reopening the browser
> picks up external changes.
>
> **Use:** Archive your own kits, organise them by project or genre, and share
> XML files with other SCHLAG users.
>
> **Details:** Each preset XML carries its name, description, folder (`folderKey`)
> and the complete parameter state. Save As creates subfolders when needed;
> saving into an existing name in the same folder overwrites that preset.
> User folders that are removed or renamed on disk disappear/change in the
> browser on the next rescan; deleting a user bank does not bring it back.

<a id="Preset Context Menu"></a>

### Context Menu: Load all, Load Voice, Load Pattern, Rename, Reset to Factory, Show File, Delete

> **What:** Right-clicking an entry in the preset browser opens a context
> menu with:
>
> - **Load all** - load the complete preset (same as choosing it).
> - **Load `<slot>`** - the six slot labels follow the current engine
>   assignment (for example `Load DRUM 1`, `Load SNARE` or `Load HIHAT`) and
>   load only that slot from the preset, leaving all other slots, master/FX
>   and custom settings unchanged.
> - **Load Pattern** - load the pattern set and first pattern slot that belong
>   to this preset (disabled when no matching pattern exists).
> - **Rename** - rename a user preset (file name and `name` attribute).
> - **Reset to Factory** - for embedded factory presets with an override: delete
>   the override XML from `.factory_overrides` and restore the embedded factory
>   sound. Disabled when the factory preset has no override.
> - **Show File in OS** - reveal the user preset file in the operating
>   system's file manager.
> - **Delete Preset** - delete the user preset file from the preset folder.
>
> **Effect:** Actions that modify user files are available only for user presets
> (`Kind::UserPreset` with an existing file); embedded factory/library kits
> have Rename, Show File and Delete disabled. **Reset to Factory** applies only
> to embedded presets and creates no user file. Loading a voice or a pattern
> leaves the rest of the current sound/pattern state alone.
>
> **Use:** Pull just a kick (Drum 1) from another kit, grab a pattern from a
> known preset, or clean up and reorganise your user library.
>
> **Details:** The action order is **Rename** -> **Reset to Factory** ->
> **Show File in OS** -> **Delete Preset** after the load actions. **Load all**
> applies the preset and, when a pattern set is associated, shows the pattern
> slot in the SEQ page. The Load Voice actions restore the chosen preset
> slot's engine assignment and alternate role values as well as its sound
> parameters; embedded hardware kits keep the stock engine mapping for every
> slot. Deleting the currently
> loaded user preset clears the selection to Init Kit. The menu also serves as
> the browser context menu callback; opening it closes the browser when an
> action is chosen. To save the current sound as a new preset file, use the
> header's Save As button (see Save / Save As).

<a id="Preset Description"></a>

### Preset Descriptions

> **What:** A preset can store a free-text description as an XML attribute on
> the `<SCHLAGPRESET>` root.
>
> **Effect:** The description is shown in the browser side card and as a
> hover description on the closed preset dropdown. The Save/Save As and Rename
> dialogs include a DESCRIPTION field prefilled with the current text.
>
> **Use:** Note the kit's origin, intended genre, key/tempo or what the
> designer changed; descriptions make large libraries browsable.
>
> **Details:** The description belongs to the preset file; loading a factory
> kit shows its override description when present (else the embedded one or
> none). Editing and saving a user preset or factory override updates the
> stored description in place; **Reset to Factory** removes the override
> description too.

<a id="Preset to Pattern"></a>

### Preset -> Pattern Association

> **What:** A kit preset can be associated with one or more patterns across
> the 10 built-in pattern sets and imported user pattern sets when the kit name
> matches the pattern set's kit name (case-insensitive).
>
> **Effect:** With KIT FOLLOW ON, selecting such a preset in the main preset
> dropdown automatically loads the matching pattern set (if not already
> loaded) and shows the first matching slot. With KIT FOLLOW OFF the preset
> loads only its kit and leaves the current pattern untouched. If the preset
> has several patterns, a `PRESET PATTERN` button appears on the SEQ page and
> cycles through all of them.
>
> **Use:** Audition a kit with its original groove, or switch between multiple
> patterns written for the same kit.
>
> **Details:** Loading the preset loads the sound in the main preset dropdown
> and shows the associated pattern when KIT FOLLOW is ON. Init Kit has its own
> `INIT` factory pattern (`INIT` slot 0), which a fresh instance already has
> loaded in the sequencer. Inside the same
> pattern set, switching slots keeps your edits to other slots. Loading a
> pattern set is undoable through the header `<` on the SEQ page. Some kits
> have no pattern; the selector is cleared in that case.

<a id="Import Preset and Folder"></a>

### Import Preset / Import Folder / Import LXR-01

> **What:** Import copies preset files (and LXR project folders) into the user
> preset folder. The destination dialog shows `Presets` and its subfolders and
> can create a new subfolder.
>
> - **IMPORT PRESET** accepts native SCHLAG preset XML files (`.xml`) and LXR
>   kit files (`.SND`).
> - **IMPORT FOLDER** imports `.xml`, `.SND` and `.PAT` project folders
>   recursively from the chosen folder and preserves the relative subfolders
>   beneath the chosen destination.
> - **`.PAT` project folders:** every source folder containing `.PAT` files,
>   with at least one non-empty pattern, is imported as a user Pattern Set
>   under `Documents/SCHLAG/presets/.pattern_sets/`.
> - **IMPORT LXR-01** opens an LXR-01 (standard or Catalyst Edition) SD-card
>   folder. It imports `.SND` kits, embedded kits from `.ALL`/`.PRF` files and
>   converts every `.PAT`, `.ALL` and `.PRF` pattern set into user Pattern
>   Sets. Kits already known by name in the preset list (or with identical
>   built-in kit data) are skipped, and identical pattern sets for the same
>   kit (for example the `.PRF` copy of an `.ALL` file) are only imported
>   once.
>
> **Effect:** `.SND` kits are converted into native SCHLAG XML presets during
> import. The LXR kit name is taken from the 8 name bytes at the start of the
> file; if the name is empty, the file name (without extension) is used. The
> LXR-02 kit format stores 8 name bytes followed by 247 parameter values;
> LXR-01 files (229 bytes) are read and zero-padded to the 247-value layout.
> Importing a folder skips INIT/EMPTY kits and duplicate kit data within that
> folder import, so repeated copies of the same kit are not imported twice.
> `.PAT` files are converted to PatV03 patterns; matching `NN-*.SND` kit files
> in the same project folder are copied along so the kit names for the
> pattern-set kit assignment are preserved. The kit presets from these `.SND`
> files are imported as user presets as well and linked to the pattern set by
> kit name. Imported user Pattern Sets appear together with the built-in
> Pattern Sets in the **LOAD** browser of the sequencer (`Pattern Sets` folder
> with `Factory` and `User Patterns` subfolders; they are not
> listed in the normal preset dropdown); their kit presets appear in My
> Presets.
>
> **LXR-01 / Catalyst conversion:** an LXR-01 pattern set holds 8 patterns
> with 7 tracks and 128 sub-steps (16 main steps of 8 sub-steps). `IMPORT
> LXR-01` maps the 8 LXR-01 patterns to slots 0-7 of one user Pattern Set:
> each LXR-01 pattern becomes one LXR-02 pattern with up to 16 steps, taking
> the LXR-01 main steps and track length (0 means the default 16 steps;
> LXR-01 track rotation is baked into the step positions). Sub-steps become
> LXR-02 timing: the first active sub-step sets SHIFT (0-7), multiple active
> sub-steps become the closest RATCHET/flam value (x2/x3/x4/x6/x8). Notes are
> shifted by -3 semitones so the LXR-01 default note 63 lands on the LXR-02
> default note 60, and probability is scaled from 0-127 to 0-100. Parameter
> locks are kept only for the shared LXR-01/LXR-02 sound parameters 1-220;
> Catalyst-only locks (for example per-voice morph 230-235), the LXR-01 MIDI
> note parameters and the Catalyst per-track timing scale have no LXR-02
> equivalent and are ignored. The converted set is linked to the kit name of
> its neighbouring `Pxxx.SND` file (`.PAT`) or its embedded `.ALL`/`.PRF` kit,
> and the kits are imported as presets when they are not already available.
> Oscillator wave parameters that reference user samples are kept when the
> referenced sample slot exists in SCHLAG's current sample library; otherwise
> they are reset to the stock Sine fallback and the imported preset stores a
> warning in its description. The 9 Catalyst WAVs and the 16 TR-Patches WAVs
> are embedded as factory samples (`presets/samples/catalyst/`,
> `presets/samples/TR-Patches/`), and additional WAVs can live in
> `Documents/SCHLAG/samples`. The same Sine fallback is applied to older
> embedded library data by `tools/gen_preset_data.py`; the factory-bank kit
> `Acid` (`Drum 2 Osc Wave`, `Snare Osc Wave`, `Drum 2 FM Wave`) therefore
> uses Sine for those three parameters, while the generated `TR-Patches`
> factory bank remaps its sample waves to the embedded TR-Patches samples. The extra Catalyst firmware features themselves (one-shot LFO
> wave shapes, per-voice morph, looper, hardware MIDI CC/NRPN routing,
> background loading and similar) are not ported by the import; only the kit
> and pattern data are converted.
>
> **Use:** Bring in kits from another machine, from an LXR-01/LXR-02 library or
> from a shared folder without manually copying files into
> `Documents/SCHLAG/presets`. Importing an LXR project folder also preserves
> its patterns and kit assignments as a playable user pattern set.
>
> **Details:** In Settings -> GENERAL the import actions sit directly under the
> Rescan Folder / Open Folder row in the `IMPORT` section as `IMPORT PRESET` /
> `IMPORT FOLDER` / `IMPORT LXR-01` (hint "Import: .xml/.snd, folders, LXR-01 -
> WAVs: SCHLAG/samples"). `IMPORT LXR-01` asks for the SD-card/source folder
> first and then for the destination folder in Presets for the imported kits;
> pattern sets are always stored under `Documents/SCHLAG/presets/.pattern_sets/`
> and named `LXR-01 Pxxx EXT Kitname` (for example `LXR-01 P000 ALL Orgty`).
> Imported files appear as user presets/folders at the top level of the preset
> browser's user section after the dialog accepts and the list refreshes.
> Native preset names are preserved; converted `.SND` presets take
> the kit name from the 8 name bytes (fallback: source file name). User
> pattern sets are stored under `Documents/SCHLAG/presets/.pattern_sets/`
> (one folder per `.PAT` project folder or LXR-01 source file, with the
> converted pattern files and kit marker/copy files) and are rescanned with
> the preset library. Re-importing the same folder skips known kits and
> identical user pattern sets.

<a id="User Folder"></a>

### Rescan Folder / Open Folder

> **What:** `RESCAN FOLDER` rebuilds the preset list and re-reads the user
> folder; `OPEN FOLDER` creates and opens `Documents/SCHLAG`.
>
> **Effect:** Rescan picks up newly added/renamed/deleted XML files, folder
> changes, updated descriptions and user pattern sets under
> `presets/.pattern_sets`; it also reloads the editable user texts
> (`Tooltips.json` and `Credits.json`, see [Editable User Texts](#Editable%20User%20Texts)).
> Open Folder reveals the `presets`, `ui` and text files in Explorer.
>
> **Use:** After editing preset files externally, copying a bank into the
> user folder or changing tooltip/credit texts, rescan instead of restarting
> the plugin.
>
> **Details:** The user folder is `Documents/SCHLAG/presets` for presets;
> `Documents/SCHLAG/ui/gui-state.json` stores theme and Settings choices.
> The browser also rescans every time it opens.

<a id="Voice Pages"></a>

## Voice Pages

SCHLAG has six freely assignable voice slots. Each slot runs one of four
LXR-02 voice engines:

- **Drum**: a subtractive voice with oscillator, amplitude envelope,
  pitch/modulation envelope, FM oscillator, transient click, multimode
  filter, LFO and mix stage.
- **Snare**: a pitched oscillator plus noise source; only the noise source is
  routed through the filter (per the LXR-01/LXR-02 design). The Snare engine
  has no FM section, but has a Repeat control in the AEG and Noise Frq/Noise
  Mix in the OSC.
- **Cymbal**: a 3-operator FM voice: a main oscillator modulated by two
  modulation oscillators (`Osc1` and `Osc2`), with Repeat in the AEG.
- **Hi-Hat**: nearly identical to the Cymbal voice but with two amplitude
  decay times (`Dec Cl`, `Dec Op`). A closed hit chokes the open hat. The
  AEG card carries the white `Dec Cl` curve and the red `Dec Op` curve; the
  OSC sub-block in the combined tone card is still titled `OSC`.

Stock mapping: slots 1-3 run the Drum engine, slot 4 Snare, slot 5 Cymbal and
slot 6 Hi-Hat. Click the already selected voice tab to open the voice-type
menu and assign **Drum**, **Snare**, **Cymbal** or **Hi-Hat** to that slot;
multiple slots may run the same engine. Changing a slot's engine resets the
slot to the new engine's defaults (common sound parameters plus the engine's
seven role parameters) and clears modulation destinations that are not
available for the new engine. Engine assignments (`voiceEngine1..6`) and the
alternate role values are saved in kits, user presets and host state;
embedded hardware kits keep their original stock mapping and imported LXR
presets use their own slot types.

The six slots give **six sound voices** and **seven trigger identities**
(track 6 is slot 6's main trigger; track 7 is the closed/open second trigger
of slot 6 while the Hi-Hat engine is selected, otherwise a second trigger for
that slot's engine). The sequencer has seven matching tracks. The voice-mixer
faders are six (one per slot).

Every voice page is rebuilt from the selected engine and follows the same
four-column functional flow:

- Columns 1 + 2 (top): one combined, untitled tone card with internal
  sub-blocks `OSC`, `FM`, `MOD` and `CLICK`. Drum places OSC + FM in the left
  column and MOD + CLICK in the right; Snare has no FM and places OSC + CLICK
  left, MOD right; Cymbal and Hi-Hat swap FM and MOD (OSC + MOD left,
  FM + CLICK right). Second-row blocks align across columns (FM + CLICK on
  Drum, MOD + CLICK on Cymbal/Hi-Hat).
- Columns 1 + 2 (bottom row): `SCOPE` (left) and `LFO` (right).
- Column 3: `AEG` above `FILTER` (two separate cards).
- Column 4: one merged `<VOICE> MIX` + `VOICE MIXER` card with both headings
  inside it, plus `Load Voice`, `Copy Voice` and `Paste Voice` along the bottom.

Sub-blocks that do not exist for the selected engine (for example FM on a
Snare engine) are hidden and the layout reflows. The AEG and FILTER cards
each carry a live graph: the AEG curve simulates the firmware envelope (log
time axis 1 ms - 30 s, attack/repeat/decay cycles; the Hi-Hat engine overlays
the red Decay Open curve), and the filter graph shows the magnitude response
of the selected filter type, cutoff, resonance and drive.

<a id="Oscillator (OSC)"></a>

## Oscillator (OSC)

<a id="Osc Wave"></a>

### Osc Wave

> **What:** Selects the main oscillator waveform for the voice.
>
> **Effect:** Choices are **Sin**, **Tri**, **Saw**, **Rec**, **Noi** and
> **PWM**. The waveform sets the starting spectrum and the character of the
> FM modulation and filter processing downstream. `PWM` enables the separate
> PWM pulse-width control.
>
> **Use:** Sine for clean kicks/sub bodies, triangle for softer tom/percussive
> tones, saw and rectangle for bright/aggressive drums, noise for snares and
> hats, and PWM for hollow, modulated pulse tones.
>
> **Details:** On the Snare the waveform works together with Noise Mix/Noise
> Frq; on Cymbal and Hi-Hat the main oscillator is the carrier of the two FM
> modulation oscillators. The PWM knob is dimmed/disabled unless the displayed
> waveform is PWM. Copy/Paste Voice copies the waveform and PWM setting as
> part of the voice group. LXR user-sample waveforms (LXR values above 5) are
> not available in SCHLAG; imported presets and the embedded `Acid` kit fall
> back to Sine for such parameters.
>
> **User samples (Catalyst Edition):** When a sample from the Catalyst set or
> `Documents/SCHLAG/samples` is selected, the sample plays at its original
> speed and source sample rate when Coarse and Fine are at their centre
> positions (Coarse 0, Fine 0 = base note 60). Turning Coarse down slows the
> sample down, turning it up speeds it up (one semitone per Coarse step, two
> times speed at +12 and half speed at -12); Fine detunes around that by
> +/- 50 cents. The dropdown lists only real samples: the arrow keys and the
> mouse menu both skip the unused sample slots.

<a id="PWM"></a>

### PWM

> **What:** Pulse width of the PWM oscillator waveform.
>
> **Effect:** Changes the duty cycle of the pulse waveform, altering harmonic
> content and adding the characteristic hollow/moving pulse tone. It is only
> active while **Osc Wave** is set to PWM; otherwise the control is disabled
> and dimmed.
>
> **Use:** Fat basses/kicks and expressive drum tones with LFO or envelope
> modulation routed to PulsWdth; subtle PWM adds movement to sustained
> metallic or snare-like sounds.
>
> **Details:** The engine parameter is part of the voice group (p228..p233,
> one per voice). The LFO/Velocity target list includes `PulsWdth` so it can
> be modulated or locked. In the preset parameter table the value is 0..127.

<a id="Coarse and Fine"></a>

### Coarse and Fine

> **What:** Coarse is the main oscillator tuning in semitones relative to the
> kit's base pitch; Fine is the fine tuning around that pitch.
>
> **Effect:** Coarse moves the oscillator in semitone steps (the displayed
> value is the engine's signed offset from the base note); Fine spans roughly
> +/- one semitone expressed in cents, with 0 cents near the centre. Together
> they tune the voice's tonal body, noise frequency and modulation carrier.
>
> **Use:** Tune kicks, toms and pitched percussion by semitones, detune a
> voice against another drum, or find a sweet spot with Fine. On the Snare,
> Coarse/Fine tune the pitched part while Noise Frq tunes the noise part.
>
> **Details:** Coarse and Fine are bipolar offset parameters; double-clicking
> Coarse returns it to 0 (the centred neutral tuning). Coarse and Fine are in
> the voice group and copied by Copy/Paste Voice. Because the drum engine is
> designed for drum sounds, large tuning changes can push voices into extreme
> high/low ranges. For user-sample oscillator waves (see
> [Osc Wave](#Osc%20Wave)) Coarse and Fine control the sample playback speed:
> at the centre the sample plays at its original speed, lower values slow it
> down and higher values speed it up (Coarse in semitone steps, Fine in cents).

<a id="Noise Frq and Noise Mix"></a>

### Noise Frq and Noise Mix (Snare)

> **What:** **Noise Frq** sets the coarse frequency of the Snare's noise
> oscillator; **Noise Mix** sets the balance between the pitched oscillator
> and the noise source.
>
> **Effect:** Lower Noise Frq darkens/roughens the noise; higher values make
> it brighter and more hissy. Noise Mix moves from a tonal ("body") snare to a
> noise-only ("snare/clap") sound. Only the noise source is routed through
> the Snare filter; the pitched oscillator is not.
>
> **Use:** Start with Noise Mix around the centre for a classic snare, toward
> noise for claps/rims and toward the oscillator for pitched tom-like or
> electro snare tones. Try a bandpass or highpass filter and short noise decay
> for tight snares.
>
> **Details:** Noise Frq and Noise Mix exist only on the Snare page (p27/p28).
> There is no FM section on the Snare. AEG Repeat lets the snare retrigger
> for clap-like bursts.

<a id="Amplitude Envelope (AEG)"></a>

## Amplitude Envelope (AEG)

Every voice has an amplitude envelope with Attack, Decay and Slope. The AEG
card also draws the envelope curve. The curve is a simulation of the firmware
`slopeEg2` on a logarithmic 1 ms - 30 s time axis; Snare/Cymbal repeat cycles
are drawn explicitly, and Attack 0 starts at zero and reaches full level
immediately. On the Hi-Hat page the white Decay Closed curve is drawn with the
red Decay Open curve beneath it.

The AEG graph can also show a live **playhead dot** for the current voice's
envelope while it sounds (see **ANIMATIONS** in Settings): the dot follows the
real firmware envelope stage and sits on the drawn curve. The filter graph can
show the voice's live post-filter spectrum softly behind the response curve.
Both live animations are controlled globally by Settings → ANIMATIONS (Off /
On / Icon). In `Icon` mode each graph reveals a small hover icon in its top
right corner (playhead icon on AEG, bar-spectrum icon on FILTER); clicking it
toggles that graph's animation. The per-graph state is remembered in
`gui-state.json` (`aegAnim`, `filterAnim`).

<a id="Attack and Decay"></a>

### Attack and Decay

> **What:** **Attack** sets the rise time of the amplitude envelope; **Decay**
> sets the fall time after the attack. On the Hi-Hat **Dec Cl** (Decay Closed)
> and **Dec Op** (Decay Open) set separate decay times for closed and open
> hat triggers.
>
> **Effect:** Short attacks produce clicks/transients; long attacks swell the
> amplitude. Short decays produce tight drums, long decays let cymbals/hats
> ring. On the Hi-Hat the track/trigger type decides which decay is used:
> CL HH plays the closed decay, OP HH plays the open decay, and a closed hat
> chokes a ringing open hat.
>
> **Use:** Tighten kicks with a short decay, create claps with repeated
> envelopes, or create open/closed hat patterns that share one voice and
> pitch. Use longer decays for cymbals, toms and ambient percussion.
>
> **Details:** Attack/Decay values are 0..127 raw engine values. The Decay
> Open control on the Hi-Hat is drawn in red (knob caption and curve) to
> distinguish it from the shared closed settings. The AEG curve updates live
> from the current parameters.

<a id="Slope"></a>

### Slope

> **What:** Shapes the curvature of the amplitude envelope between attack and
> decay.
>
> **Effect:** Slope moves the decay curve from exponential through linear to
> logarithmic. A more exponential curve drops quickly at first and leaves a
> quieter tail; a linear/logarithmic curve keeps more body later in the decay.
>
> **Use:** Exponential slopes give punchy, clicky drums; less steep slopes
> make toms, percussive tails and metallic cymbals more even and sustained.
>
> **Details:** Slope is one of the most effective controls for turning a
> generic envelope into a kick, snare body or cymbal wash. The AEG graph
> visualises the result. The parameter is in each voice group and is copied by
> Copy/Paste Voice.

<a id="Repeat"></a>

### Repeat (Snare / Cymbal)

> **What:** Number of envelope retriggers within one hit.
>
> **Effect:** A Repeat value above zero restarts the amplitude envelope one
> or more times, producing flam/clap-like bursts and multi-hit rolls from a
> single trigger. Zero means a single envelope cycle.
>
> **Use:** Claps and flams on the Snare/Cymbal, rolling percussion, and
> metallic bursts on cymbals. Combine with short decay for tight bursts or
> with long decay for dense rolls.
>
> **Details:** Repeat appears on Snare, Cymbal and Hi-Hat according to the
> voice layout (on Hi-Hat the two decays carry the closed/open behaviour); on
> Drum 1-3 the card has no Repeat control. The AEG graph shows repeat cycles
> as explicit segments before the final decay. Repeat is part of the voice
> group and the preset parameter table.

<a id="Modulation (MOD)"></a>

## Modulation (MOD)

The MOD card contains the second (pitch/modulation) envelope for Drum 1-3 and
Snare, and the velocity modulation controls available on every voice. Cymbal
and Hi-Hat show only the velocity row (`Velo Dest`, `Velo Amt`, `Velo>Vol`);
the MOD sub-block is one row high on Cymbal and Hi-Hat.

<a id="Pitch Decay, Pitch Slope and Amt"></a>

### Pitch Dec, Pitch Slp, Amt (Pitch Envelope)

> **What:** The modulation envelope is a dedicated envelope hardwired to the
> voice pitch. **Pitch Dec** is its fall time, **Pitch Slp** its curve
> (exponential to linear to logarithmic) and **Amt** its modulation depth
> (the LXR manual calls this the pitch modulation amount).
>
> **Effect:** Positive amounts bend the pitch down (or up depending on
> amount/polarity) over the envelope for a classic kick pitch sweep; very
> short decay gives a clicky attack, longer decay a tom-like drop. In FM mode
> the modulation envelope is additionally hardwired to the FM amount.
>
> **Use:** The main tool for punch: a short pitch drop turns a sine into a
> kick; medium pitch decays make toms; slight amounts add attack snap to
> snares. With FM mode on, use it for dynamic FM brightness on Drum voices.
>
> **Details:** Available on Drum 1-3 and Snare (4 voices); Cymbal/Hi-Hat do
> not expose a pitch envelope. Values are 0..127 raw. The MOD card has no
> curve graph of its own (only AEG and FILTER draw graphs); the LFO or
> Velocity system can target pitch parameters further. Copy/Paste Voice
> copies these parameters with the Drum/Snare voice group.

<a id="Velo Dest"></a>

### Velo Dest

> **What:** Selects the voice parameter that note velocity modulates.
>
> **Effect:** Velocity is routed to the chosen destination; the amount is set
> by **Velo Amt**. The destination list is a grouped popup: the first level
> splits by voice and section (Oscillator, AEG, Modulation, FM, Transient,
> Filter, LFO, Mix) and lists the parameters of each voice, with global
> entries (Off, Sample Rate, etc.) alphabetically below. The selected engine
> target index is stored directly in the pattern/kit.
>
> **Use:** Route velocity to cutoff for expressive filtered drums, to decay
> for longer loud hits, to FM amount for harder accents, or to drive for more
> saturation at high velocity.
>
> **Details:** The list covers the full modulation destination table
> (including all six voices, the shared/global targets such as the master
> sample rate, and `Off`). A destination of `Off` disables routing. On
> Cymbal/Hi-Hat and on all voices, `Velo Dest` appears above `Velo Amt` and
> `Velo>Vol`. The old hardware helper "Destination voice" (`p161..p166`) is
> hidden in SCHLAG because the destination menu already offers every voice.

<a id="Velo Amt"></a>

### Velo Amt

> **What:** Depth of the velocity modulation applied to the selected
> `Velo Dest`.
>
> **Effect:** Higher amounts make the destination respond more strongly to
> differences in MIDI/step velocity (0..127). At 0 there is no velocity
> modulation even if a destination is selected.
>
> **Use:** Balance velocity response so accents are audible without turning
> soft hits off; combine with Velo>Vol for volume and timbre accents.
>
> **Details:** Velo Amt is per voice (p143..p148). Step velocity comes from
> the sequencer's VELOCITY lane; MIDI velocity comes from the keyboard/pad or
> MIDI Solo input. Because step velocity can be locked/modulated itself, it
> interacts with the pattern's dynamics.

<a id="Velo>Vol"></a>

### Velo>Vol

> **What:** On/Off switch: when On, note velocity controls the voice's volume.
>
> **Effect:** On makes softer notes quieter and harder notes louder according
> to their velocity; Off keeps the voice's level independent of velocity.
>
> **Use:** Enable for natural dynamics on pads/keyboards; keep Off for
> consistent sequenced drums where the VELOCITY lane drives another target
> or where all hits should have equal loudness.
>
> **Details:** Default is On for Drum 1 and Off for the other voices in the
> init kit. Velo>Vol works together with the voice volume (mixer fader) and
> Velo Dest/Velo Amt. In the status display the control is shown as a labeled
> toggle (`On`/`Off`).

<a id="Frequency Modulation (FM)"></a>

## Frequency Modulation (FM)

<a id="Drum FM"></a>

### Drum FM: FM Wave, FM Mode, FM Amt, FM Freq

> **What:** Adds a second FM oscillator to Drum 1-3 and controls how it
> interacts with the main oscillator.
>
> - **FM Wave**: waveform of the FM oscillator (Sin, Tri, Saw, Rec, Noi, PWM).
> - **FM Mode**: `FM` or `Mix`.
> - **FM Amt**: modulation amount in FM mode, or mix ratio of the two
>   oscillators in Mix mode.
> - **FM Freq**: coarse tuning of the FM oscillator in semitones.
>
> **Effect:** In `FM` mode the FM oscillator frequency-modulates the main
> oscillator: FM Amt sets modulation depth, FM Freq sets the ratio/offset of
> the modulator and FM Wave sets its spectrum. In `Mix` mode the two
> oscillators are simply mixed: FM Amt becomes the balance (63 is about 50/50)
> and the main oscillator and FM oscillator retain their own pitches.
>
> **Use:** Use FM for metallic kicks, claps, cowbells, cymbal-like textures
> and inharmonic percussion; use Mix mode for two-oscillator 808-style
> cowbells or layered body+attack tones. Modulate FM Amt/Dec with the pitch
> envelope (it is hardwired in FM mode) for dynamic brightness.
>
> **Details:** The FM section is hidden on the Snare (voice 4 offers no FM).
> FM Wave opens the same waveform dropdown menu as the main oscillator (no
> separate step buttons). FM Freq is bipolar/offset around the base note and FM
> Amt is 0..127; both are part of the Drum voice group and are copied by
> Copy/Paste Voice. In FM mode the modulation envelope from MOD also drives
> the FM amount.

<a id="Cymbal and HiHat FM"></a>

### Cymbal / Hi-Hat FM: Osc1/Osc2 Wave, Freq, Gain

> **What:** The Cymbal and Hi-Hat voices use a 3-operator FM structure: the
> main oscillator is modulated by two modulation oscillators, `Osc1` and
> `Osc2`. Each modulation oscillator has:
>
> - **Osc1 Wave / Osc2 Wave**: waveform of the modulation oscillator.
> - **Osc1 Freq / Osc2 Freq**: frequency/tuning of the modulation oscillator.
> - **Osc1 Gain / Osc2 Gain**: amount/gain of that modulation oscillator.
>
> **Effect:** Each modulation oscillator adds its own sideband/metallic
> ratio; gains control how strongly the carrier is modulated. Inharmonic or
> detuned frequency settings between Osc1 and Osc2 create complex metallic
> spectra; lower gains open the sound toward the raw carrier, high gains
> produce noisy/dense metallic textures.
>
> **Use:** High, detuned ratios for hats and cymbals; lower, tuned ratios for
> cowbells, bells or metallic claps. The two modulation oscillators can be
> balanced for a cleaner or denser metallic body.
>
> **Details:** The same structure is shared by Cymbal and Hi-Hat (the Hi-Hat
> differs in its dual amplitude decay times). On Cymbal/Hi-Hat the FM
> sub-block sits in the right column of the combined tone card, level with
> OSC; on Drum it sits below OSC in the left column. FM Freq controls use
> the engine's bipolar offset display (around the base note); Gain and Wave
> are part of the Cymbal/Hi-Hat voice group. There is no FM section on Snare.

<a id="Click (Transient Generator)"></a>

## Click (Transient Generator)

Every voice has a **CLICK** section that mixes an extra short transient into
the voice output to shape the first few milliseconds of the hit.

<a id="Click Wave"></a>

### Click Wave

> **What:** Selects the transient generator mode/sample. The list is
> **Snp**, **Ofs**, **Clk**, **Ck2**, **Tik**, **Kik**, **Rim**, **Drp**,
> **Hat**, **Clp**, **Kk2**, **Snr**, **Tom**, **Sp2**.
>
> **Effect:** `Snp` (Snappy) uses a very short additional pitch envelope
> instead of a sample: Click Vol sets its depth and Click Freq sets its decay
> time. `Ofs` (Offset) adjusts the oscillators' start phase: Click Vol sets
> the phase intensity (0 = zero-crossing reset, maximum = loud pop) and Click
> Freq has no effect. The remaining entries are short transient samples baked
> into the firmware: a click (`Clk`), click 2 (`Ck2`), tick (`Tik`), acoustic
> kick (`Kik`/`Kk2`), rim (`Rim`), drop (`Drp`), hat (`Hat`), clap (`Clp`),
> snare (`Snr`), tom (`Tom`) and a special/percussive variant (`Sp2`).
>
> **Use:** Add snap to kicks with `Snp` or a `Kik` sample; add rim/tick
> definition to digital percussion; use `Ofs` for a controllable pop or to
> make each hit start at a consistent phase; brighten snares/claps with
> `Clp`/`Snr`/`Hat`.
>
> **Details:** Click Wave is a choice parameter with 14 entries (0..13). The
> sample variants are firmware-baked, not user-replaceable. Click is
> independent of the main oscillator/envelope and sits in the voice's attack
> path; it is often the difference between a soft synth tone and a drum.
> Click settings are part of each voice group (Copy/Paste Voice).

<a id="Click Vol and Click Freq"></a>

### Click Vol and Click Freq

> **What:** **Click Vol** is the volume/level of the transient; **Click Freq**
> is the transient sample playback frequency (or, in `Snp` mode, the decay
> time of the snappy pitch envelope).
>
> **Effect:** Higher Click Vol adds more attack click/body; Click Freq tunes
> the sample's pitch or the speed of the snappy pitch envelope. In `Ofs`
> mode Click Vol sets start-phase offset and Click Freq has no effect.
>
> **Use:** Dial in just enough transient to cut through a mix; tune `Kik`/
> `Tom` samples to the drum's pitch; increase Click Freq in `Snp` mode for a
> tighter click and lower it for a longer snap.
>
> **Details:** Both are 0..127 raw values. On the Snare/Cymbal/Hi-Hat the
> same Click Wave/Vol/Freq controls are available. The SCOPE card sits below
> CLICK and can be used to inspect the result (see [Scope](#Scope)).

<a id="Filter"></a>

## Filter

Each voice has its own filter and filter frequency-response graph. The LXR
filter is a 2-pole (12 dB/oct) state-variable filter realised as a non-linear
zero-delay-feedback model. The FILTER card contains **Filter Type**,
**Cutoff**, **Resonance** and **Drive**.

<a id="Filter Type"></a>

### Filter Type

> **What:** Selects the filter characteristic. The engine choices are:
>
> - **LP** - low-pass (passes lows, attenuates highs).
> - **HP** - high-pass (passes highs, attenuates lows).
> - **BP** - band-pass (passes a band around Cutoff).
> - **UBP** - unity-gain band-pass (band-pass with unity pass-band gain).
> - **Nch** - notch (cuts a band around Cutoff).
> - **Pek** - peaking/peak (boost/cut around Cutoff depending on resonance).
> - **LP2** - a second low-pass variant.
> - **off** - bypasses the filter.
>
> **Effect:** Changes which part of the spectrum is passed or emphasised.
> The card's filter curve redraws immediately for the selected type, cutoff,
> resonance and drive.
>
> **Use:** LP for kicks/toms and warm bodies; HP for hats/cymbals and thin
> snare noise; BP for claps/snares and resonant metallic tones; Notch/Peak
> for phasey or nasal colour; `off` for a raw oscillator/FM sound.
>
> **Details:** Filter Type is displayed as a stepped selector (steps/buttons
> let you move through the types without opening a long list); the list is
> sorted alphabetically in the drop-down. The filter graph is computed from
> 128 points on a logarithmic 20 Hz - 20 kHz axis. With graph animations
> enabled (Settings → ANIMATIONS: On, or Icon after clicking the graph's
> spectrum icon) the live post-filter spectrum of the selected voice is drawn
> as a subtle filled backdrop behind the white response curve. Filter Type
> is part of the voice group and is copied by Copy/Paste Voice. On the Snare
> only the noise source is filtered.

<a id="Cutoff, Resonance and Drive"></a>

### Cutoff, Resonance, Drive

> **What:** **Cutoff** sets the filter frequency, **Resonance** boosts the
> response around Cutoff, and **Drive** is the input gain into the filter
> (adding nonlinear colour/saturation).
>
> **Effect:** Lowering Cutoff on an LP darkens a voice; raising it opens the
> filter. Resonance adds emphasis/ringing near the cutoff; extreme values can
> self-resonate or whistle. Drive pushes the filter harder, adding harmonics
> and a slightly compressed/saturated character. The response graph reflects
> all three; the cutoff sweep can be modulated or locked via LFO/Velocity/
> automation.
>
> **Use:** Sweep Cutoff on an LFO for movement, set a resonant BP for claps
> and metallic percussion, use HP above the fundamental to thin out hats, and
> use Drive for extra grit without changing the filter type. Try a static
> resonant peak plus velocity modulation on Cutoff for expressive hits.
>
> **Details:** Cutoff/Resonance/Drive are 0..127 raw values; double-clicking
> Drive returns it to 0 (the default). The voice's separate MIX Drive and the
> master Drive (FX page) are different stages and can be combined. The filter
> graph is UI-only (based on the current parameters); the drive value
> influences the plotted response. FILTER is the lower card in column 3 on
> every voice page, below AEG and separate from it.

<a id="LFO"></a>

## LFO

Every voice has its own LFO; the LFO can modulate one freely chosen target
parameter on any voice. Each voice's LFO card shows `Wave`, `Freq` (shown as
`Beats` while Sync is on), `Amt`, `Sync`, `Retrig`, `Phase` and `Dest`.

<a id="LFO Wave"></a>

### Wave

> **What:** Selects the LFO waveform. The eight engine shapes are **sin**
> (sine), **tri** (triangle), **sup** (saw up), **sdn** (saw down), **sqr**
> (square), **rnd** (sample-and-hold random), **xup** (exponential saw up)
> and **xdn** (exponential saw down).
>
> **Effect:** Sets the modulation contour. Sine/triangle give smooth cyclic
> movement; saw up/down give ramps (useful for pitch/decay sweeps); square
> switches between two values; random steps to a new value each cycle;
> exponential saws give curved, snappy sweeps.
>
> **Use:** Slow sine for gentle cutoff drift, saw ramps for tom/pitch
> sweeps, square for gated/trance-like modulation, random for evolving
> textures and organic hi-hat/percussion variation.
>
> **Details:** The LFO output is visualised in the SCOPE card's LFO mode.
> Wave is part of the voice group; the LFO card is not mirrored to the
> sequencer's per-step locks except through the normal lock targets.

<a id="LFO Freq and Sync"></a>

### Freq / Beats and Sync

> **What:** With **Sync** Off, **Freq** sets the free-running LFO rate. With
> **Sync** On, the same knob cell becomes **Beats** (caption `Beats`) and selects
> the clock-sync division. **Sync** itself is an `Off | On` switch; the
> underlying engine parameter is a 12-choice value: 0 = Off, 1..11 = the sync
> divisions. The Beats choices are `4/1`, `2/1`, `1/1`, `1/2`, `1/3`, `1/4`,
> `1/6`, `1/8`, `1/12`, `1/16`, `1/32`.
>
> **Effect:** With Sync Off, **Freq** controls the LFO rate manually and the
> knob is labelled `Freq`. With Sync On, the LFO cycles at the host/sequencer
> tempo selected on the **Beats** knob; the free-running Freq value is not used
> while synced (the firmware ignores the manual Freq parameter in sync mode,
> per the LXR manual). Switching Sync On starts at `1/4` (unless a division
> was already selected before); switching Sync back off shows **Freq** again
> and returns to the manual LFO rate.
>
> **Use:** Free-running modulation for organic textures and sync divisions
> for tempo-locked movement (for example a 1/4-note filter wobble or a
> 1/16-note pitch flutter). Use sync to make a pattern's modulation repeat
> with the bar/host tempo.
>
> **Details:** The **Sync** control is a dedicated Off/On switch (`Off` /
> `On`). In Sync Off the knob cell shows **Freq**; in Sync On the Freq knob is
> hidden and a separate **Beats** knob is shown in the same cell with the
> division labels. The same toggle + Beats knob pattern is used for the FX
> page Delay and Ring Mod LFO sync. The engine parameters are p179..p184 (one
> per voice). The LFO clock is driven by the host/sequencer position (the
> clock follows the host PPQ, including CLAP block splits). The old hardware
> "Voice" destination helper is hidden (see `Dest`), and the Dest dropdown
> directly selects the target voice/parameter.

<a id="LFO Amt, Retrig and Phase"></a>

### Amt, Retrig, Phase

> **What:** **Amt** is the modulation depth of the LFO; **Retrig** selects
> the sequencer track/voice that retriggers the LFO (`off` or `v1`..`v6`);
> **Phase** is the phase offset used when the LFO is retriggered.
>
> **Effect:** Amt scales how strongly the LFO moves the destination (0 = no
> modulation). Retrig `off` lets the LFO run freely; selecting `v1`..`v6`
> resets the LFO phase whenever a note is played on that voice/track and
> restarts from the Phase offset. Phase sets the starting point of the shape
> (useful to align a ramp or square with a hit).
>
> **Use:** Retrig from the kick track for a hit-synced filter sweep, or from
> the hi-hat track for per-hat modulation; set Phase so a saw ramp starts high
> or a square starts in the desired half. Free-running LFOs are good for
> continuous movement across a pattern.
>
> **Details:** Retrig values are per voice (p173..p178) and Phase is 0..127
> raw (p185..p190). The LFO phase resets to the Phase offset on retrigger.
> The LFO Amt control is p121..p126; `Amt` is also the LFO "mod" value in the
> LXR manual.

<a id="LFO Dest"></a>

### Dest

> **What:** Selects the modulation destination parameter.
>
> **Effect:** The popup lists the full destination table grouped first by
> voice and then by section (Oscillator, AEG, Modulation, FM, Transient,
> Filter, LFO, Mix), with global targets and `Off` as trailing entries. The
> LFO can therefore modulate a parameter on its own voice or on another
> voice (six freely assignable LFOs).
>
> **Use:** Cross-voice modulation (kick retriggering an LFO that sweeps a
> cymbal filter, as on the hardware), or self-modulation of cutoff, pitch,
> FM amount, pan, sample rate and so on.
>
> **Details:** The old hardware helper `Drum x LFO Dest Voice` (p161..p166)
> is hidden in SCHLAG; its index is still stored with the kit for
> compatibility, but the destination menu directly covers every voice. The
> LFO destination is an engine parameter index (0..228 in the choice list).
> Use `Off` to disable modulation without losing the LFO settings.

<a id="Mix and Voice Mixer"></a>

## Mix and Voice Mixer

On every voice page the merged MIX / VOICE MIXER card contains both the
voice's output stage (top, `<VOICE> MIX` heading) and the six voice volume
faders (below, `VOICE MIXER` heading) inside one frame.

<a id="Mix Pan, Smp Rate and Drive"></a>

### Pan

> **What:** Panorama position of the voice in the stereo mix.
>
> **Effect:** Moves the voice between left and right; centre is the default
> (displayed as 0; raw value 63 with a -63..+64 offset display). The actual
> LXR pan gain/width is applied to the voice's stereo signal. Pan is
> **disabled and dimmed** when the voice is
> routed to its own mono output (Ch3..Ch8) in Settings, because a mono output
> is centred.
>
> **Use:** Spread hats/percussion or create a wide kit; automate or LFO the
> pan for motion. Leave centred for solid kick/snare placement.
>
> **Details:** Pan is part of the voice group (p94..p101). Legacy per-voice
> `Output` routing (`p215..p220`, old Stereo 2/L/R/FX modes) is retired and
> normalized to Stereo 1; routing is now done in Settings -> OUTPUT ROUTING.

<a id="Smp Rate"></a>

### Smp Rate

> **What:** Sample-rate decimation of this voice.
>
> **Effect:** Lowers the effective sample rate, folding high frequencies back
> as aliasing and producing lo-fi, gritty, digital textures. At the default
> (maximum) the voice is clean; lower values become progressively more
> crushed.
>
> **Use:** Dirty up snares/hats, add 8-bit/12-bit character to percussion,
> or create metallic aliasing on cymbals. Combine with a high-cut filter to
> tame harshness.
>
> **Details:** Each voice has its own Smp Rate (p108..p113); the header
> SMP RATE (`p114`) is the master sample-rate control for all voices. Smp
> Rate is part of the voice group and is copied by Copy/Paste Voice.

<a id="Mix Drive"></a>

### Drive

> **What:** Soft clipping / drive amount at the voice output stage.
>
> **Effect:** Increases input gain and saturates the voice gently; louder/
> denser voices get more harmonic grit. This is a per-voice stage, distinct
> from the filter Drive and from the master Drive insert on the FX page.
>
> **Use:** Add warmth and density to kicks/toms, make snares cut through, or
> use Drive as a sound-design colour before the master chain.
>
> **Details:** Drive parameters are p102..p107 (one per voice; Snare's
> parameter is labelled "Snare Distortion" in the parameter table). It is
> part of the voice group. Increasing Drive raises level, so compensate with
> the VOICE MIXER fader (the LXR behaviour is deliberately kept).

<a id="VOICE MIXER"></a>

### Voice Mixer

> **What:** Six vertical faders with a 2-px level meter at the right of each
> fader and one `S` solo button below each channel strip. Stock slots are
> labelled `DR1`, `DR2`, `DR3`, `SNR`, `CYM`, `HAT`; a reassigned slot shows
> its engine's short name (`DRM`, `SNR`, `CYM`, `HAT`).
>
> **Effect:** The faders are the kit's per-slot volume parameters
> `p88..p93`, so they are saved in the preset and respond to automation. The
> meters show each mixer voice's peak (peak-hold with release, fast attack).
> The `S` button solos the slot: a normal click selects only that voice
> (clicking the only active solo turns it off again), while Shift-click adds
> or removes a voice from a multi-solo set. Solo is UI-only and is not saved
> in the kit: it preserves the stored volume parameters and silences
> non-soloed slots via the engine's per-voice faders (including FX sends and
> direct outputs).
>
> **Use:** Balance the kit, audition a single drum or a combination of drums,
> and confirm which voice is playing while editing. The fader changes are one
> undo step per gesture.
>
> **Details:** Click-dragging across the faders sets levels for all crossed
> faders (vertical drag = value; horizontal sweep across channels paints the
> same level). Slot 6's closed/open triggers share its fader (engine voice 5)
> and meter. Volume is part of the voice group (p88..p93), so Copy/Paste
> Voice pastes the source slot's volume into the target slot. The master
> output level is shown in the header meter after MASTER.

<a id="Load Voice, Copy Voice, Paste Voice"></a>

### Load Voice / Copy Voice / Paste Voice

> **What:** Three buttons below the VOICE MIXER:
>
> - **Load Voice** opens the preset browser in `LOAD VOICE` mode and loads
>   one voice's parameters from the chosen preset into the current voice.
> - **Copy Voice** copies the current voice's parameter group to a clipboard.
> - **Paste Voice** pastes that group into the current slot if its engine
>   matches the copied slot's engine.
>
> **Effect:** Load/Copy/Paste affect all parameters of the slot's voice group
> (oscillator, envelopes, modulation, FM, transient, filter, LFO, mix and
> volume, plus the engine role values) but not the other slots, master, FX or
> pattern. Paste is disabled when the clipboard is empty or the source and
> target slots run different engines, because role parameters are
> engine-specific. Load Voice loads one slot from a preset and also restores
> that preset slot's engine assignment and role values.
>
> **Use:** Quickly swap designs between slots running the same engine,
> duplicate a Snare or Cymbal across kits, or audition a kick from another
> preset without touching the rest of the kit.
>
> **Details:** Paste Voice is one undo transaction ("Paste Voice"). Load
> Voice opens the browser with the current slot as the target; choosing a
> preset applies `loadPresetVoice`. Loading a slot from a preset leaves
> master/FX and all other slots untouched. The same per-slot load is
> available from the preset context menu (`Load <slot>`, with the label
> following each slot's engine).

<a id="Scope"></a>

## Scope

The SCOPE card sits below CLICK in the first column on every voice page. The
title line holds the `PRE | POST | LFO` mode switch (the active mode is shown
in bold only, without an underline); clicking the waveform also cycles the
mode. The scope is live and display-paced (~60 fps via display VBlank, with a
timer fallback), and background AEG/filter graphs pause while LFO mode is
shown.

### What, Effect, Use and Details

> **What:** Three views of the selected voice:
>
> - **PRE** - the pre-filter oscillator/noise block of the voice, gated by
>   the amp envelope.
> - **POST** - the rendered voice block after the voice's filter/amp/voice
>   processing (the decimated mono voice signal).
> - **LFO** - the live LFO output of the selected voice.
>
> **Effect:** PRE helps you see the raw source/envelope while shaping the
> oscillator, FM and AEG; POST shows the processed voice (filter/envelope/
> drive result) and how it will contribute to the mix; LFO shows the
> modulation waveform and its phase/retrigger behaviour. PRE/POST are
> triggered/zoomed to the latest hit; LFO shows the continuous value trace.
>
> **Use:** Check whether a kick's click is in the oscillator or filter stage
> (PRE vs POST), confirm that an LFO is running and retriggering from the
> right track, or compare pre/post filter brightness while sweeping cutoff.
>
> **Details:** The PRE capture is taken before the filter but after the amp
> envelope gain (the gain gates the trace). POST is captured before mixer
> routing (decimated mono voice block), so it shows the voice signal even
> when the voice is routed to a separate multi-out channel. LFO trace reads
> the voice's LFO value (0..1 normalised on screen). Switching voice pages
> automatically selects that voice's scope source. On the Hi-Hat page the
> scope shows the shared hat voice.

<a id="FX Page"></a>

## FX Page

SCHLAG has two FX states, selected by **FX On** (`fxOn`, mirrored by the
header power toggle):

- **ON (default) - ENTROPIA MOD FX:** a master chain with per-voice sends to
  Delay, Ring Mod and Reverb, followed by the master Filter, Drive and
  Compressor. This is the FX page shown in the editor and the mode that all
  FX page controls drive.
- **OFF - bypass:** the ENTROPIA chain (sends, Delay/Ring/Reverb returns,
  master Filter, Drive and Compressor) is bypassed and the dry voices pass
  through unchanged. The engine
  falls back to the firmware's original single LXR FX bus, but SCHLAG retires
  the per-voice `Output` routing (`p215..p220`, formerly including `FX`) and
  normalizes it to Stereo 1, so no voice feeds that bus and it stays silent.
  Its legacy parameters (`p234..p245`, e.g. FX Type, Dry/Wet) have no editor
  in the SCHLAG FX page.

The page layout is a 3-column card grid: top row `SENDS`, `DELAY`, `REVERB`;
bottom row `RING MOD` and `MASTER INSERTS` (containing `FILTER` above `DRIVE`
and `COMPRESSOR`). A value readout appears above a send cell while dragging;
general knobs show values in their captions while dragging and reset to their
defaults on double-click. Send cells reset to 0 on double-click.

<a id="SENDS"></a>

### SENDS Matrix

> **What:** A 6 x 3 matrix of per-slot send levels: rows are `DLY` (Delay),
> `RNG` (Ring Mod) and `REV` (Reverb); the six columns follow the engine
> assignment. Stock slots are labelled `D1`, `D2`, `D3`, `SN`, `CY`, `HH`;
> a reassigned slot shows its engine's short name (`DR`, `SN`, `CY`, `HH`).
> Each cell is a horizontal level bar with a handle.
>
> **Effect:** Sets how much of each voice (after panning) is sent to the
> corresponding FX bus (18 sends `sendDelay1..6`, `sendRing1..6`,
> `sendVerb1..6`, 0..127). The sends are independent: one voice can feed all
> three buses simultaneously, and the returns are added to the master chain.
>
> **Use:** Build classic send-style drum mixes: a little snare into reverb,
> hi-hats into delay, a single tom into ring mod off-beat. Sends are per voice
> so each drum can have its own space.
>
> **Details:** Click/drag a cell horizontally to set its level; the active
> cell shows the numerical value (0..127) above the bar. A double-click resets
> that send to its default (0). Inactive sends (0) show a grey handle at the
> left. Sends use the voice's pan position (`triggeredPanL/R`), so a panned
> voice feeds the stereo bus accordingly. All sends default to 0, so the FX
> page starts effectively dry until a send or the master inserts are dialled
> in. The send parameters are stored in the preset/state.

<a id="Delay"></a>

### DELAY

> **What:** The ENTROPIA delay bus (fed by the send matrix). Controls:
>
> - **Type**: `DELAY` (normal delay) or `PING-PONG` (alternating left/right
>   repeats).
> - **Sync**: `OFF | ON` switch for tempo sync. When On, the Time knob cell
>   becomes **Beats**, selecting a fraction of a 4/4 bar: `1/32`, `1/16`,
>   `1/12`, `1/8`, `1/6`, `3/16`, `1/4`, `1/3`, `3/8`, `1/2`.
> - **Time**: delay time (free mode; hidden while Sync is On).
> - **Range**: delay time range/short-to-long scaling (free mode only; dimmed
>   while Sync is On).
> - **Tone**: filter/tone colour in the delay path.
> - **Feedback**: number of repeats/feedback amount.
> - **Return**: wet return level of the delay bus.
>
> **Effect:** Time/Range set the delay length (Range is useful for very short
> delays/flanger-like modulation on the hardware); Feedback keeps repeats
> regenerating; Tone darkens or brightens the repeats; Return sets how loud
> the wet bus is mixed back. Type switches between straight stereo delay and
> ping-pong. With Sync On the delay length is locked to the host/sequencer
> tempo (the Beats value is a bar fraction, e.g. `1/4` = one beat = 500 ms at
> 120 BPM) and Range is ignored. The delay is an algorithm from the LXR
> firmware's Delay (`Delay.c`) used as an ENTROPIA send return.
>
> **Use:** Time short for slapback/ambience or long for echoes; Sync with
> `1/4` or `1/8` for tempo-locked drums; high Feedback for dub-style trails;
> Tone darker for natural echoes; Return to balance against dry voices. Range
> low plus modulation can yield flanger/comb-like effects (an LXR manual tip).
>
> **Details:** There is no Mix knob on Delay: the sends determine how much
> signal enters and Return sets the bus level. Changing Type restarts the
> delay from silence (the FX RAM is cleared). Defaults follow the ENTROPIA
> reference (Time 62, Range 44, Tone 72, Feedback 50, Return 84; Type DELAY,
> Sync OFF). The delay is a shared bus: all voices with send > 0 are summed
> into it. Tempo sync uses the same host/sequencer tempo as the voice LFO;
> divisions longer than the delay buffer are clamped (about 0.74 s normal,
> 0.37 s ping-pong).

<a id="Reverb"></a>

### REVERB

> **What:** The ENTROPIA reverb bus (fed by the send matrix). Controls:
>
> - **Size**: room/decay size (delay time of the reverb lines).
> - **Decay**: reverb tail length/feedback.
> - **Tone**: tonal colour/composition filter.
> - **Variation**: modulation/character variation of the reverb.
> - **Return**: wet return level.
>
> **Effect:** Size/Decay shape the room and tail, Tone colours the
> reflections (darker/bright), Variation adds movement/randomness to the tail,
> and Return sets how loud the wet reverb is mixed in. There is no Type
> choice: the engine has no reverb type parameter (dead controls were removed
> from UI and APVTS).
>
> **Use:** Small Size/short Decay for a tight drum room; large Size/long
> Decay for huge snares and ambient percussion; dark Tone for vintage plates,
> bright Tone for metallic cymbals; add Variation for a more lively tail.
>
> **Details:** Like Delay, Reverb is a send return without its own Mix knob.
> Defaults are Size 82, Decay 94, Tone 66, Variation 40, Return 72. The
> reverb uses the firmware's Reverb (`Reverb.c`) as the ENTROPIA return;
> the memory is shared with the classic FX RAM, so switching FX on/off resets
> the effect buffers.

<a id="Ring Mod"></a>

### RING MOD

> **What:** The ring modulator bus, with an LFO on its carrier frequency.
> Controls:
>
> - **Wave**: carrier waveform `SIN`, `TRI`, `SAW`, `RECT`.
> - **Freq**: carrier frequency (0..127 mapped to Hz; full-scale range marks
>   880 Hz at the top parameter value and below at lower values).
> - **Return**: wet level of the ring-mod bus.
> - **LFO Wave**: `SINE`, `TRI`, `SAW`, `SQUARE`, `RANDOM`.
> - **LFO Rate**: free-running LFO rate (0.05..20 Hz across the 0..127
>   parameter range; hidden while Sync is On).
> - **LFO Depth**: modulation depth of the carrier frequency, up to three
>   octaves either way.
> - **Sync**: `OFF | ON` switch. When On, the LFO Rate knob cell becomes
>   **Beats** and selects a tempo-synchronised cycle length: `4 BARS`,
>   `2 BARS`, `1 BAR`, `1/2 .`, `1/2`, `1/4 .`, `1/2 T`, `1/4`, `1/8 .`,
>   `1/4 T`, `1/8`, `1/8 T`, `1/16`, `1/16 T`, `1/32`.
>
> **Effect:** The ring modulator multiplies the input with a second
> oscillator signal, producing metallic/clangorous sidebands; Wave selects
> the carrier shape. Freq tunes the carrier. With LFO Depth at 0 the ring
> frequency is static (classic ring modulator); increasing Depth moves the
> carrier up and down in octaves with the LFO Wave, creating sweeping
> metallic/bell-like effects. LFO Rate sets the free speed; with Sync active
> the LFO follows the host tempo and locks its phase to the host position
> (so its cycle length is one of the Beats note lengths). Return sets the
> wet bus level.
>
> **Use:** Bass/percussion robot voices, bell-like snare/cymbal sidebands,
> Dalek-style claps, slow sweeps for evolving percussion. Default: RECT
> carrier, static (Depth 0), full return and slow LFO rate ready to be dialled
> in.
>
> **Details:** Defaults follow the ENTROPIA reference: Wave RECT, Freq on the
> 0.3 setting (about 264 Hz), Return 127, LFO Rate 0.4 (about 0.33 Hz), LFO
> Depth 0, LFO Wave SINE, Sync OFF. Frequencies are clamped to 8 kHz
> maximum in the engine. The ring modulator has no feedback tail: when its
> input is silent it outputs nothing. Like the other ENTROPIA FX it is a
> send return with no separate Mix knob. Sync uses the host/sequencer beat
> clock (`lxr_fx_clock`), with the same PPQ compensation as the sequencer.

<a id="Drive"></a>

### DRIVE (Master Insert)

> **What:** A master distortion insert that processes all voices (in the
> `MASTER INSERTS` frame, together with Compressor). Controls:
>
> - **Type**: `TUBE` (tube saturation), `FOLD` (wavefolder), `RAT` (hard
>   clip pedal emulation in the spirit of a RAT).
> - **Drive**: input gain into the distortion.
> - **Color**: type-dependent colour parameter (bias/offset/feedback
>   colour; e.g. for hard clip it works as feedback and can self-oscillate
>   at high values).
> - **Tone**: tone-control filter after the clipping stage.
> - **Level**: output volume of the drive stage.
> - **Mix**: dry/wet blend; default 0 (off).
>
> **Effect:** All voices are summed through one distortion unit, creating
> intermodulation between hits (unlike the per-voice filter/mix Drive). Type
> chooses the saturation algorithm; higher Drive adds harmonics; Color changes
> the character; Tone shapes the brightness; Level compensates volume; Mix
> blends the processed signal with the dry signal.
>
> **Use:** Use TUBE for warm glue/body, FOLD for aggressive wavefolding,
> RAT for hard clipped drums; push the master chain for dense techno or
> industrial kits. Because Mix defaults to 0, the insert must be dialled in
> explicitly.
>
> **Details:** Drive parameters are `fxDriveType`, `fxDriveAmount` (UI
> caption "Drive"), `fxDriveColor`, `fxDriveTone`, `fxDriveLevel`,
> `fxDriveMix`; defaults: TUBE, Drive 52, Color 64, Tone 72, Level 92,
> Mix 0. The engine implements it with the firmware's MasterDistortion
> (`Distortion.c`); dead bias/knee controls from older versions are removed.

<a id="Compressor"></a>

### COMPRESSOR (Master Insert)

> **What:** A master dynamics processor for the whole kit. Controls:
>
> - **Ratio**: `1:1`, `2:1`, `3:1`, `4:1`, `6:1`, `8:1`.
> - **Attack**: time until gain reduction engages.
> - **Release**: time until gain recovers.
> - **Threshold**: level above which compression starts.
> - **Gain**: makeup gain.
> - **Mix**: dry/wet blend; default 0 (off).
>
> **Effect:** A compressor reduces loud peaks and can lift quiet sounds,
> reducing dynamic range and gluing the kit. Ratio sets compression strength,
> Attack/Release shape the transient handling (fast attack clamps peaks,
> slower attack lets transients through), Threshold sets the working point,
> Gain restores level, Mix blends compressed and dry sound.
>
> **Use:** Use gentle 2:1-3:1 ratios with slow attack for glue, 4:1-8:1 with
> fast attack for heavily pumped/limiting drum mixes; Mix below 100% for
> parallel compression. Combine with Drive after the sends for a dense
> master.
>
> **Details:** Parameters `fxCompRatio` (choice), `fxCompAttack`,
> `fxCompRelease`, `fxCompThresh`, `fxCompGain`, `fxCompMix`; defaults ratio
> 3:1, Attack 30, Release 52, Threshold 72, Gain 42, Mix 0. The engine uses
> the firmware's Compressor. With Mix 0 the compressor is bypassed. There is
> no separate Knee control (removed as a dead parameter).

<a id="Master Filter"></a>

### Master Filter (Master Insert)

> **What:** The ENTROPIA engine's master stereo state-variable filter. It sits
> at the top of the `MASTER INSERTS` frame (above `DRIVE` and `COMPRESSOR`)
> and is also available as the header's **FILTER** knob. The FILTER card shows
> a short description on the left (`LP left of centre (low-pass, cuts highs)`,
> `HP right of centre (high-pass, cuts lows)`) directly beside the Filter knob,
> with both Filter/Reso knobs moved left next to it.
> Controls:
>
> - **Filter** (`fxFilter`, 0..127, default 64): low pass left of centre,
>   open/off at centre 64, high pass right of centre.
> - **Reso** (`fxFilterReso`, 0..127, default 0): resonance around the filter
>   cutoff.
>
> **Effect:** The filter processes the summed kit after the Delay/Ring/Reverb
> returns and before Drive and Compressor (chain order: Filter → Drive →
> Compressor). Left of centre rolls off highs (from 20 kHz down towards 50 Hz
> LP); right of centre thins lows (from 20 Hz up towards 8 kHz HP). At the
> default centre the filter is effectively open, so existing presets sound
> unchanged.
>
> **Use:** DJ-style master low-pass/high-pass sweeps, tightening a busy kit
> with a gentle low pass, or adding resonance for a screaming master filter.
> The header knob is the fast performance control; the FX card shows/sets the
> detailed Filter and Reso values.
>
> **Details:** Engine IDs `LXR_FX_FILTER` and `LXR_FX_FILTER_RESO`
> (`lxr_entropia.c`); parameters are stored in the preset/state. The filter
> only runs in ENTROPIA MOD FX (`fxOn` ON); with FX off the chain is bypassed.

<a id="Sequencer"></a>

## Sequencer

The `SEQ` page is a 7-track, 64-step parameter-lock sequencer built from the
LXR-02 `PatV03` pattern format (see [PatternModel.h](../src/model/PatternModel.h)).
All 64 patterns live in the `PatternModel` and are saved into the host project
state; pattern edits are mirrored to the engine on the audio thread.

<a id="Pattern Selector and Transport"></a>

### Pattern Selector, Prev / Next, LOAD / SAVE, COPY / PASTE, PLAY, REC

> **What:** The first header row contains the **SEQ** title with its `OFF | ON`
> switch, followed by the **KIT FOLLOW** and **NOTE LOCK** `OFF | ON` switches.
> The second row starts at the left page edge and contains the pattern dropdown
> (`PATTERN 01` .. `PATTERN 64`), ` < ` / ` > ` buttons, `LOAD` / `SAVE`,
> `COPY` / `PASTE`, `DUPLICATE x2`, `HALVE /2`, `PLAY`, `REC` and `SYNC`;
> `RESET` sits in the left column below the detail tabs. Pattern grid, detail
> lanes and lock rows sit one row lower below the header rows.
>
> **Effect:** The dropdown or `<`/`>` selects one of the 64 pattern slots and
> requests it immediately on the engine (`requestPattern(nr, immediate=true)`),
> so a running sequence switches to the new pattern at step 0 instead of
> waiting for the pattern end. The dropdown keeps showing the chosen pattern
> until the engine confirms it (no snap-back while stopped). PLAY toggles the
> internal transport; REC arms live note capture into the playing pattern (red
> dot when active). **SYNC** (default ON) enables following the DAW timeline:
> OFF means the DAW transport does not auto-start SCHLAG and PLAY runs its own
> clock even while the DAW is playing; ON follows DAW start/stop and PPQ.
>
> **Use:** Audition patterns during playback, build variations with
> Duplicate/Halve, record a manual percussion jam into a pattern with REC.
>
> **Details:** The pattern label shows `PATTERN xx` and, when a switch is
> pending, `PATTERN xx -> yy`; the dropdown displays the pending pattern. With
> SYNC ON, the sequencer/FX clock follows the host transport even without
> pressing PLAY; with SYNC OFF the host timeline is ignored for transport
> (tempo is still taken from the host when available). Pattern switching during
> playback restarts the new pattern at step 0. REC captures incoming MIDI notes
> (velocity and note) into the active track when transport is running and REC
> is active; a recorded note uses the engine's live recording (`seqRecord`).
> Pattern edits use the pattern undo history, not the APVTS undo.

<a id="LOAD PATTERN"></a>

### LOAD / SAVE (Patterns)

> **What:** `LOAD` (between `<`/`>` and `SAVE`) opens the preset browser in
> pattern mode; the browser header reads `LOAD PATTERN`. In this mode the
> browser offers the presets that have associated patterns (presets without
> pattern locations are filtered out, and imported user presets linked to a
> pattern set are included) plus the `Pattern Sets` folder, split into
> `Factory` (the 10 built-in sets) and `User Patterns` (sets imported from LXR
> folders or saved with the `SAVE` button).
>
> **Effect:** Choosing a preset (including an imported user preset) loads its
> associated pattern(s) into the sequencer (loading the matching pattern set,
> built-in or user, if needed) and shows the first matching slot; if the
> preset has several patterns, the `PRESET PATTERN` button on the SEQ page
> cycles through them. Choosing a Pattern Set loads that set into the 64
> pattern slots. Neither action changes the current kit; pattern loading in
> SEQ never triggers kit follow. Pattern Sets are only offered in this
> browser, not in the normal preset dropdown.
>
> **SAVE:** The `SAVE` button next to `LOAD` opens the `Save User Patterns`
> dialog and stores the current 64 pattern slots (plus their kit-name mapping)
> as a named user pattern set under
> `Documents/SCHLAG/presets/.pattern_sets/`; it then appears in the
> `Pattern Sets -> User Patterns` folder. Saving with the same name overwrites
> that user pattern set. Saving an entirely empty pattern set is rejected.
>
> **Use:** Pull a groove from a kit library or an imported LXR project folder,
> save your own pattern bank next to the factory sets, or switch to another
> pattern set without leaving the SEQ page.
>
> **Details:** The browser shows only presets with pattern locations in this
> mode; the Pattern Sets folder has `Factory` and `User Patterns` subfolders.
> Pattern-set loading is undoable through the header `<` on the SEQ page.
> Closing the browser cancels pattern mode without changing anything.

<a id="Pattern Grid and Tracks"></a>

### Pattern Grid and Tracks

> **What:** Seven horizontal tracks. Track 1-6 labels follow their slot's
> engine (stock labels `DRUM1`, `DRUM2`, `DRUM3`, `SNARE`, `CYM`, `CL HH`;
> reassigned slots show `DRUM`, `SNARE`, `CYM` or `HIHAT`). Track 7 is
> `OP HH` while slot 6 runs the Hi-Hat engine, otherwise it shows the short
> name of that slot's engine followed by `2` (for example `SNR 2`). Each
> track has 64 step columns (shown as 32 columns in the 1-bar view when all
> track lengths are <= 32, otherwise 64 columns in the 4-bar view), with
> `BAR 1..4` headings, bar separators, a playhead outline, and per-track
> controls at the left: `S` (solo), `M` (mute), and a Length box (`1..64`).
>
> **Effect:** Clicking a step toggles it on/off; active steps display a flat
> face with bevel-only edges and a velocity-dependent fill intensity. In the
> 32-step (1-bar) view the step cells are square; in the 64-step (4-bar) view
> the columns become narrow, so each step uses the full lane height and may
> be taller than it is wide to stay readable. The detail/velocity area below
> is correspondingly compact. On the selected track active steps are drawn in
> the red accent colour; other tracks use the theme's ink/neutral colour. The
> selected track's lane title at the left of the grid is red as well; the
> detail title above the detail tabs stays neutral white. The upper SEQ
> highlight panel starts below the `PRESETS CHANGE KITS` / `PRESETS SET
> NOTES` option row. Muted tracks are dimmed and silent; soloing a track dims
> all non-solo tracks (and silences them). Clicking a track name/row selects
> the track for editing and for the detail lane. The playhead follows the
> selected track's current step.
>
> **Use:** Program beats step by step, use S/M to audition tracks, use the
> adaptive 32/64 column display to keep 1-2 bar patterns readable.
>
> **Details:** Steps only toggle inside the track's current length (clicking
> beyond the length does nothing). Starting a drag in the gap between the
> Length box and the grid, or from an inactive block/right edge and dragging
> into the lane, inverts each touched active step once (empty steps become
> active, existing steps are toggled off). Track solo is a UI state combined with
> user mutes into the engine's mute mask; mute bits are stored in the project
> state (`mutes`). Track 5 is the Cymbal-assigned slot and tracks 6/7 are
> slot 6's main/second trigger; while slot 6 runs the Hi-Hat engine a closed
> hit chokes the open hat.
> There is currently no pattern-level Rate/Division, shuffle, song mode or
> Euclidean/PERF page in the SCHLAG UI (these are deferred; the engine has
> song/Euclid/shuffle support, but the SEQ page exposes only per-track Length
> and the parameters below). In particular, the "Length/Rate/Division"
> controls of some LXR screens are represented here by the per-track Length
> box only; no Rate or Division control exists on this page.

<a id="Track Length"></a>

### Track Length

> **What:** The small box at the left of each track shows its length in
> steps (1..64, default 16).
>
> **Effect:** Limits how far the pattern plays on that track and how many
> step columns are interactive; steps beyond the length are ignored. Drag
> the box horizontally to change the length (2 px per step; one undo step per
> drag). Double-click the box to reset to the original track length of the
> loaded preset pattern (16 for a custom/empty pattern).
>
> **Use:** Create polyrhythms by giving tracks different lengths (e.g. 16,
> 12, 7), shorten a pattern to a one-bar fill, or extend a track to 32/64
> steps.
>
> **Details:** The displayed grid switches from 32 to 64 steps as soon as any
> track length exceeds 32. The Length box is also the drag handle; a plain
> click selects the track. Increasing the length reveals previously hidden
> steps (which may already contain stored values from editing at a longer
> length earlier). `HALVE /2` halves lengths (integer division); `DUPLICATE x2`
> copies the first half of each track into the second half and doubles the
> length when it would not exceed 64.

<a id="Detail Lanes"></a>

### Detail Lanes: VELOCITY, PROB, NOTE, RATCHET, SHIFT, LOCK 1, LOCK 2

> **What:** The detail area below the grid edits the selected track's step
> data. The tabs on the left are `VELOCITY`, `PROB`, `NOTE`, `RATCHET`,
> `SHIFT`, `LOCK 1`, `LOCK 2`. The lane shows bars only for active steps
> inside the track length; dragging anywhere in the lane (also over inactive
> steps) paints the value under the mouse across all crossed step columns
> (interpolating on fast drags), one undo step per gesture.
>
> - **VELOCITY** (1..127): step loudness. Low values still fire.
> - **PROB** (0..100%): probability that the step fires; 100% always fires.
> - **NOTE** (0..127): MIDI note/pitch of this step. The default note is 60.
>   Editing the NOTE lane automatically switches `NOTE LOCK` to OFF so the
>   step note controls pitch (the kit pitch is used only when NOTE LOCK is
>   ON).
> - **RATCHET** (0..5): flam/ratchet repeats inside the step, displayed as
>   off, x2, x3, x4, x6, x8.
> - **SHIFT** (-7..+7): micro-timing shift. Negative = earlier (into the
>   previous step), positive = later (within the step), up to 7/8 step (3
>   ticks per level at 24 ticks/step, 96 PPQ).
> - **LOCK 1 / LOCK 2** (0..127 value): per-step parameter lock. Click the
>   `Parameter` selector (visible for the active lock tab) to choose the
>   target; the full 229-entry lock target list is grouped by voice/slot and
>   section (Oscillator, Amp EG, Modulation, FM, Transient, Filter, LFO, Mix,
>   global entries, FX, the six morph targets and OFF) and its labels follow
>   each slot's engine. The lane then paints the locked value per step.
>
> **Effect:** Each lane applies to the selected track only; switching tracks
> selects that track's data. Inactive steps store painted values and use them
> when activated (the bar is drawn only for active steps within length).
>
> **Use:** Accent important hits with VELOCITY, add human variation with
> PROB, transpose individual steps with NOTE for melodies/tonal drums, create
> rolls/flams with RATCHET, swing/nudge individual hits with SHIFT, and lock
> filter/pitch/FX parameters per step with LOCK 1/2.
>
> **Details:** NOTE values are the engine note numbers; the kit's Base pitch
> is note 60 when NOTE LOCK is ON. The lock target list is generated from the
> firmware's full modulation target table (`modTargets`) and follows the
> current voice engines; the lock destination is a choice parameter
> (`lock1Dest`/`lock2Dest`) and the stored target is the firmware parameter
> number (including CC2 target 128). The two appended engine-role targets
> (slot 4 role 0 and slot 6 role 6) use pattern pseudo IDs `227` / `246`,
> which the engine bridge translates to firmware parameters `223` / `224` on
> pattern read/write. LOCK 1 and LOCK 2 share the value-painting behavior.

<a id="Pattern Copy Paste"></a>

### COPY / PASTE (Patterns)

> **What:** `COPY` and `PASTE` sit in the pattern row directly to the right of
> `LOAD` / `SAVE` (which follow the `<` / `>` buttons).
>
> **Effect:** `COPY` stores the currently selected pattern slot (all tracks,
> step data, timing, lengths and locks) in the pattern clipboard and enables
> `PASTE`. `PASTE` writes the clipboard into the currently selected pattern
> slot (select the destination slot with the dropdown or `<`/`>` first). The
> paste is one pattern undo step and marks the slot dirty for the engine.
>
> **Use:** Duplicate a whole groove into another pattern slot, build a variant
> from a copied pattern, or move patterns between slots.
>
> **Details:** `PASTE` is disabled until a pattern has been copied. Copying
> does not modify the pattern; pasting into the same slot is a no-op when the
> bytes are identical. Pattern Copy/Paste is independent of voice Copy/Paste.

<a id="Duplicate, Halve and Reset"></a>

### DUPLICATE x2, HALVE /2, RESET

> **What:** Pattern-wide editing actions in the top row / left column.
>
> **Effect:** `DUPLICATE x2` copies every track's steps from the first half
> into the second half and doubles each track length (if the doubled length
> stays <= 64; tracks that would exceed 64 are skipped). `HALVE /2` halves
> each track length above 1 (steps beyond the new length are no longer shown
> as active, but their data is kept). `RESET` clears the whole pattern: all
> seven tracks are cleared to `emptyPattern` defaults (no active steps,
> default step values, length 16). Each action is one pattern undo step.
>
> **Use:** Turn a 16-step idea into 32/64 steps, reduce a long pattern to its
> first half, or start a clean pattern in the current slot.
>
> **Details:** Duplicate copies step data including velocity/probability/
> note/ratchet/shift/parameter locks and timing. Halve is integer division
> (`length/2`, minimum 1). RESET does not reset the engine's pattern-selection
> state or kit; it only clears pattern content. These actions create pattern
> undo entries, which header `<`/`>` navigate on the SEQ page.

<a id="KIT FOLLOW and NOTE LOCK"></a>

### KIT FOLLOW and NOTE LOCK

> **What:** Two `OFF | ON` segment pairs at the top of the SEQ page:
>
> - **KIT FOLLOW** (default ON): selecting a preset from the main preset
>   dropdown also loads that preset's associated pattern.
> - **NOTE LOCK** (default OFF): every step plays at the pitch set in the
>   kit; the note stored in the pattern is ignored.
>
> **Effect:** Kit Follow applies only from the main preset dropdown. With KIT
> FOLLOW ON, choosing a preset loads its kit and, when associated patterns
> exist, loads and shows the first matching pattern slot (the `PRESET
> PATTERN` selector then cycles through all associated patterns). With KIT
> FOLLOW OFF, choosing a preset loads only its kit and leaves the current
> pattern untouched. Loading/choosing patterns in the SEQ page (pattern
> selector, `<`/`>`, `LOAD`, `PRESET PATTERN`) never changes the kit. With
> NOTE LOCK ON, the engine receives a copy of all patterns with every step
> note set to 60 (kit pitch); OFF passes step notes through so the NOTE lane
> controls pitch. Editing the NOTE lane automatically sets NOTE LOCK OFF.
>
> **Use:** Keep KIT FOLLOW ON to keep each preset paired with its intended
> groove when browsing presets; turn it OFF to audition kits over the current
> pattern without switching patterns. NOTE LOCK ON guarantees that a pattern
> always plays at the kit's designed pitch even if stray step notes exist;
> OFF enables tonal drum programming.
>
> **Details:** Changing NOTE LOCK marks all patterns dirty so the engine
> receives the locked/unlocked versions. The kit map is stored in the host
> state as `<PATTERN_KITS>` (64 preset indices) and is used by the preset ->
> pattern association when KIT FOLLOW is on. Pattern-set loads are undoable
> and restore the loaded project; loading a pattern set never changes the
> current kit.

<a id="PRESET PATTERN"></a>

### PRESET PATTERN selector

> **What:** A button that appears on the SEQ page only when the currently
> loaded preset kit has **more than one** associated pattern across the
> pattern sets.
>
> **Effect:** The button shows `PROJECT Pxx (n/total)`, for example
> `FACTORY 3  P05  (1/3)`. Clicking cycles to the next associated pattern:
> if needed, it loads that pattern set (undoable via `loadProjectPatterns`)
> and shows its slot without changing the selected preset kit. The caption
> updates to `(2/3)`, `(3/3)` and wraps.
>
> **Use:** Audition every groove written for a multi-pattern kit (for
> example Badonka, which maps to three patterns in different Factory sets)
> without leaving the current sound.
>
> **Details:** The button is hidden when <= 1 pattern exists. The preset's
> pattern choices are rebuilt whenever a preset is loaded (or cleared when
> none is available), and cleared when a pattern set is loaded manually.

<a id="Pattern Undo and Storage"></a>

### Pattern Undo / Redo and Storage

> **What:** Pattern edits are tracked in the `PatternModel` history
> independently from APVTS parameter undo. Header `<` / `>` on the SEQ page
> invoke `PatternPage::undoEdit()/redoEdit()`.
>
> **Effect:** Each step paint drag, length drag, detail-lane gesture, duplicate/
> halve/reset, pattern-set load and preset-pattern switch is one undo step.
> Undo restores the full pattern bytes (and, for pattern-set loads, the
> entire 64-slot snapshot + kit map + loaded project index). Redo reapplies
> it. Up to 32 snapshots are kept as a deque; `clearHistory` runs on host
> state restore.
>
> **Use:** Experiment freely with patterns, recover a previous variation, or
> undo a pattern-set load that replaced all slots.
>
> **Details:** Host project state stores the 64 patterns + kit map + track
> mutes + version; presets/kits do not contain patterns (pattern sets are
> embedded/loaded separately). Changing NOTE LOCK or loading a pattern set
> marks patterns dirty and updates the engine via the audio thread. A manual
> browser pattern-set load triggers `patternSetLoaded` (which resets the page
> to slot 0 and clears preset-pattern choices).

<a id="Morph"></a>

## Morph

Morph blends the current sound (Kit A) toward a second embedded kit (Kit B).
The Morph page holds the `KIT A`, `KIT B` and `RANDOM` cards plus the
full-width `VOICE MORPH` card. Its cards start directly at the top of the
page (no separate page title or on/off switch). All morph controls target the
embedded **Kit B** selected in the KIT B card; the old per-voice `KIT B` /
`PRESET` target buttons above the voice knobs are gone.

<a id="Morph Knob and Voice Morph"></a>

### Master Morph and Voice Morph

> **What:** The `VOICE MORPH` card has a leftmost **Master** rotary with a red
> `Master` caption, followed by six per-slot rotaries. Their labels follow the
> current engine assignment: stock slots show `DR1`, `DR2`, `DR3`, `SNR`,
> `CYM`, `HAT`; reassigned slots show the engine short name (`DRM`, `SNR`,
> `CYM`, `HAT`). Master also drives the global `morph` parameter. There is no
> separate Morph on/off switch: morphing is simply active whenever any Morph
> amount is above 0.
>
> **Effect:** All amounts are `0..100` and default to **0** (Master and every
> voice). Turning Master moves all six voice amounts together from 0 to 100;
> individual voice knobs can then deviate, or a single voice can be morphed on
> its own with Master left at 0. At 0 a voice/global parameter stays at its
> Kit A value; toward 100 it interpolates to the Kit B value (firmware
> interpolation: fixed-point lerp rounded up, `morphValue`). Voice parameters
> follow their `voiceMorphN` amount; non-voice/shared parameters follow Master
> (`morph`). Morphing applies to morph-eligible sound parameters, not
> modulation destination choices, the old LFO destination-voice helper values
> or legacy output parameters. With every Morph amount at 0 the engine uses
> the un-morphed parameters. After `Save Morph to Kit A`, moving Master or any
> voice knob starts morphing again from the newly baked base.
>
> **Use:** Move Master for a full kit blend, then pull individual voices back
> for a partial hybrid, or raise just one voice knob to morph only that drum.
> Automate `morph` (Master) and/or `voiceMorph1..6` in the DAW.
>
> **Details:** Morph is applied in `syncParameters` on the audio thread by
> computing each engine value from the base parameter and Kit B bytes; it
> does not alter the stored parameters themselves until `Save Morph to Kit A`.
> Defaults: `morph` 0, `voiceMorph1..6` 0. Loading a new Kit A via the Morph
> Kit A card or circulating a header preset resets Master and all voice
> amounts to 0. The RANDOM voice switches never filter morphing.

<a id="Kit A and Kit B"></a>

### Kit A and Kit B selectors

> **What:** Each card has a drop-down, `<` / `>` buttons and a `Select` knob
> listing the **135** embedded factory kits (Init Kit + 134 kits from ELABS,
> LXR01, LXR02 and TR-Patches). The Kit A
> selector also has a status overlay that can show `RANDOM` or
> `Saved Morph Kit`.
>
> **Effect:** Kit A is the base/current kit; its selector loads a kit into the
> current parameters (resets Master and voice morph amounts to 0).
> Kit B is the morph reference kit; its data is read from the embedded kit
> table, not loaded into the parameters. `<`/`>` step through the same list as
> the drop-down and are undoable ("Select Kit A"/"Select Kit B"). The
> selectors include embedded factory and ELABS/library kits, not user XML
> presets.
>
> **Use:** Pick a familiar base kit as A and a contrasting embedded kit as B;
> use the arrows to audition kit combinations over a playing sequence.
>
> **Details:** The kit list is sorted in the drop-down; the `Select` knob and
> drop-down edit the same `morphKitA`/`morphKitB` choice parameters. Loading
> a header preset also loads Kit A (and clears the Kit A overlay).

<a id="Morph Voice Selection"></a>

### RANDOM: Selected Voices (DR1..HAT switches)

> **What:** The former MORPH card is now the **RANDOM** card and contains only
> the `I FEEL LUCKY` dice and the six `Selected Voices` buttons. The labels
> follow the current engine assignment: stock slots show `DR1`, `DR2`, `DR3`,
> `SNR`, `CYM`, `HAT`; reassigned slots show the engine short name (`DRM`,
> `SNR`, `CYM`, `HAT`).
>
> **Effect:** Each button is an independent OFF/ON toggle for the dice only
> (no solo click, no Ctrl/Shift multi-select behavior). Default: all six OFF;
> click voices to include them one after another. Click-and-drag across the
> button row paints the same target state (ON when starting on an OFF button,
> OFF when starting on an ON button) over every crossed button. All six OFF
> randomizes no voice. The selection has no effect on morphing or
> `Save Morph to Kit A`.
>
> **Use:** Roll a full random kit or click/select only the drum(s) you want to
> change; drag over the row to quickly enable or disable several voices.
>
> **Details:** The selection is stored in `morphVoice1..6` (OFF/ON, default
> OFF) as part of the preset state and is read only by `randomizeVoices`.
> A click or complete paint stroke is one undo transaction ("Random Voices").

<a id="I Feel Lucky"></a>

### I FEEL LUCKY (Lucky Dice)

> **What:** The dice button in the RANDOM card generates a musically
> constrained random kit for the selected voices.
>
> **Effect:** It follows the open-source CLATTER archetype recipes
> (kick/tom/perc/snare/clap/hat/cymbal with flavours such as machine, electro,
> acoustic, industrial, glitch, dub), mapped to SCHLAG/LXR-02 parameters, and
> applies hard limits on loudness, envelope length, drive, resonance, FM and
> mix so results stay usable: calibrated decay ranges, moderate volumes,
> Velocity > Volume, `morph=0` and all voice-morph amounts reset to 0. It only
> randomises the selected voices (none when all six are OFF). The Kit A status
> overlay shows `RANDOM` after a roll.
>
> **Use:** Quickly explore new kits or generate a variation of a single drum;
> roll repeatedly and keep the best result with normal preset save.
>
> **Details:** Each roll is one undo step named "I feel lucky". A fresh seed
> is used per roll (system random + millisecond counter). The randomiser
> respects the RANDOM card voice selection and does not change the FX page or
> pattern data. In the plugin it runs through `SchlagController::randomizeKit`
> / `schlag::randomizeVoices`.

<a id="Save Morph to Kit A"></a>

### Save Morph to Kit A

> **What:** Button directly below the Master knob in the `VOICE MORPH` card;
> it bakes the currently heard morph into the base parameters.
>
> **Effect:** The current interpolated values (using Master and the individual
> per-voice amounts, all toward Kit B) are written into the `p<idx>` base
> parameters (Kit A); Master and all voice amounts reset to 0. No new user
> preset is created; the header preset name stays unchanged. The Kit A status
> overlay shows `Saved Morph Kit`. The action is its own undo transaction.
>
> **Use:** When a morph blend sounds right, freeze it as the new kit sound
> and continue editing from there; then save the kit normally with Save/Save
> As if desired.
>
> **Details:** "Save Morph as New Preset" from older prototypes is replaced by
> this in-place Save Morph to Kit A; create a new preset file with the
> header's **Save As** instead. After saving, moving Master or any voice-morph
> knob starts a fresh morph from the baked base. Because the baked values
> become normal parameters, they are covered by the APVTS undo manager and
> saved with the preset.

<a id="Settings"></a>

## Settings

The Settings page holds the global appearance and I/O configuration.
`GENERAL` runs down the left column; `IMPORT` sits next to it; `OUTPUT
ROUTING` sits top right, the single-column `MIDI` card directly below it, and
the own `MCP SERVER` section sits below `MIDI` (the `CREDITS` card spans the
bottom). The `GENERAL` card contains THEME, ANIMATIONS and USER FOLDER
(Rescan/Open), the `IMPORT` card contains the `IMPORT PRESETS` block (`IMPORT
PRESET` / `IMPORT FOLDER` / `IMPORT LXR-01`) and the `SAMPLE IMPORT` block
(`SCAN SAMPLE FOLDER`). Settings values are stored in
`Documents/SCHLAG/ui/gui-state.json` as user-global preferences (including the
`mcpEnabled` MCP-server switch).

<a id="Theme"></a>

### THEME (Dark / Mid-Dark / Cream)

> **What:** Segmented toggle `DARK | MID-DARK | CREAM`.
>
> **Effect:** Applies the colour theme immediately (also reachable by clicking
> the SCHLAG title/subtitle: Dark -> Mid-Dark -> Cream).
>
> **Use:** Choose a comfortable contrast for the room; theme has no audio
> effect.
>
> **Details:** Default is Mid-Dark. Theme is saved per user, not per preset;
> loading a preset or DAW project state never changes the theme.

<a id="Animations"></a>

### ANIMATIONS (Off / On / Icon)

> **What:** Segmented toggle `Off | On | Icon` controlling the live animations
> of the AEG and filter graphs.
>
> **Effect:** `Off` hides all graph animations completely (no live playheads,
> no spectrum, no hover icons). `On` always shows them. `Icon` keeps them off
> until you hover a graph and click its small top-right toggle icon (playhead
> icon on AEG, bar-spectrum icon on FILTER); each graph remembers its own
> on/off state.
>
> **Use:** `On` is a learning aid for seeing how the AEG playhead moves and
> how the filter shapes the live spectrum; `Icon` keeps the graphs clean and
> lets you switch an animation on only when needed; `Off` gives static graphs.
>
> **Details:** Default is `Icon` with both graph animations off. The mode is
> saved in `gui-state.json` (`animationMode`), the per-graph icon state in
> `aegAnim` and `filterAnim`. While the SCOPE shows LFO mode only the live
> graph animations pause; the static AEG/filter curves still follow every
> parameter edit.

<a id="User Folder Settings"></a>

### USER FOLDER (Rescan Folder / Open Folder)

> **What:** `RESCAN FOLDER` and `OPEN FOLDER` buttons.
>
> **Effect:** Rescan rebuilds the factory/user preset list (recursively),
> refreshes cached metadata and reloads `Tooltips.json` and `Credits.json`;
> Open creates `Documents/SCHLAG` if needed and reveals it in the OS. No
> folder path is shown in the card.
>
> **Use:** After copying/modifying preset XMLs externally, editing
> tooltip/credit texts or after an import, rescan; open the folder to manage
> files directly.
>
> **Details:** See [Import Preset / Import Folder](#Import%20Preset%20and%20Folder)
> and [Editable User Texts](#Editable%20User%20Texts).
> `IMPORT PRESETS` sits in the same `GENERAL` card directly under the RESCAN
> FOLDER / OPEN FOLDER row and holds `IMPORT PRESET` / `IMPORT FOLDER` /
> `IMPORT LXR-01`. The `SAMPLE IMPORT` heading below it sits above the single
> `SCAN SAMPLE FOLDER` button.

<a id="Editable User Texts"></a>

### EDITABLE USER TEXTS (Tooltips.json / Credits.json)

> **What:** Two editable user files in `Documents/SCHLAG/`: `Tooltips.json`
> for hover explanations and `Credits.json` for the Settings CREDITS card.
> Both templates are created automatically when missing.
>
> **Effect:** Hovering a control shows the text stored under its key.
> `Tooltips.json` is created with **every known key set to an empty string**;
> SCHLAG ships no built-in tooltip texts, and an empty or missing key means
> "no tooltip". The previous CREDITS wording stays as fallback when
> `Credits.json` is missing or empty. Existing user files are never
> overwritten: only missing tooltip keys (or a missing `Credits.json`) are
> added.
>
> **Use:** Open the folder (Settings -> OPEN FOLDER), add text to the keys you
> want (or edit `heading`, `credits`, `licenseHeading`, `license` in
> `Credits.json`) and press **RESCAN FOLDER** in Settings - no restart and no
> rebuild needed. Opening the plugin window again also reloads the files.
>
> **Details:** Keys are the APVTS parameter IDs for parameter controls (e.g.
> `p20`, `p82`, `masterVolume`, `fxDelayTime`, `lock1Dest`) and named keys
> for buttons, tabs and status controls (e.g. `copyVoice`, `seqPlay`,
> `tabSeq`, `voiceTab.0`, `presetBox`, `rescanFolder`). Keys starting with
> `_` are ignored (documentation). Dynamic keys support placeholders:
> `patternLabel` (`{active}`), `patternLabelPending` (`{active}`,
> `{pending}`) and `presetPatternInfo` / `presetPatternButton` (`{project}`,
> `{slot}`, `{count}`). In the VOICE MIXER the hover tip (`mixerFaders`)
> resolves the `p88`..`p93` text of the voice strip under the mouse and falls
> back to `mixerFaders`. Headless (`SCHLAGRender`) builds read and write no
> user files.

<a id="MCP Server"></a>

### MCP SERVER (Off / On, Copy URL)

> **What:** Own `MCP SERVER` section directly below the `MIDI` card with an
> `Off | On` switch, a `Copy URL` button, a status line and a short hint.
>
> **Effect:** Enables a local Streamable-HTTP MCP server on
> `http://127.0.0.1:61171/mcp` (127.0.0.1 only); `Copy URL` copies that
> address to the clipboard. The switch is saved as `mcpEnabled` in
> `Documents/SCHLAG/ui/gui-state.json` and runs while the plugin instance runs.
>
> **Use:** Connect a local MCP client (e.g. OpenCode) as a remote MCP server
> with type `remote` and URL `http://127.0.0.1:61171/mcp` to inspect and edit
> the plugin.
>
> **Details:** Tools: `get_info`, `list_parameters`, `get_parameter`,
> `set_parameter`, `set_parameters`, `list_presets`, `load_preset`,
> `save_preset`, `list_pattern_projects`, `load_pattern_project`,
> `list_patterns`, `get_pattern`, `set_pattern_step`, `set_pattern_track`,
> `set_pattern`, `set_active_pattern`, `get_mutes`, `set_track_mute`,
> `save_pattern_set`, `trigger_voice`, `set_transport_playing`,
> `set_recording`, `note_on`, `note_off`, `all_notes_off`.

<a id="Samples"></a>

### SCAN SAMPLE FOLDER (Samples)

> **What:** Settings -> GENERAL shows a `SCAN SAMPLE FOLDER` button under the
> `SAMPLE IMPORT` heading (no sample import dialog). SCHLAG always creates and
> scans `Documents/SCHLAG/samples` automatically at plugin start, recursively
> for `.wav` files.
>
> **Effect:** The oscillator wave menus list the stock waveforms (`Sin`, `Tri`,
> `Saw`, `Rec`, `Noi`, `PWM`) followed by three sample folders: `Catalyst`
> (the 9 embedded Catalyst samples), `TR-Patches` (the 16 embedded
> TR-Patches samples) and `Imported Samples` (every WAV found in
> `Documents/SCHLAG/samples`). Empty folders are hidden. `SCAN SAMPLE FOLDER`
> rescans that folder while the plugin is running and refreshes the wave menus.
> Sample dropdowns
> show just the sample name: no numeric slot prefix (`s0`) and no leading order
> number plus hyphen. Wave choices keep their numeric slots internally
> (6..253), but saved user presets and host
> state also store a `sampleRefs` metadata attribute with the matching
> **filename** (for example `p1 = 00-cut.wav`). Loading resolves each filename
> against the current sample folder/list order, so presets travel with their
> sample names even if the folder order changes on another machine.
>
> **Missing samples:** if a preset/state references a filename that is not in
> the sample folder, that oscillator wave falls back to stock `Sin` and an
> overlay (`MISSING SAMPLE`) reports the missing filename. The overlay lets you
> assign another available sample to that wave parameter, or cancel (leave it
> unassigned; it can be reassigned later from the oscillator wave menu).
>
> **Details:** Embedded Catalyst samples keep their fixed filenames (`00-cut.wav`,
> `01-unohit.wav`, ...) but appear in the dropdowns as `cut`, `unohit`, ...;
> the embedded TR-Patches samples follow as `01-TR-707 Kick.wav` ...
> `16-TR-707 Hat Open.wav` and appear as `TR-707 Kick` ... `TR-707 Hat Open`;
> they are grouped in their own `TR-Patches` folder in the wave menu, the
> Catalyst samples under `Catalyst`. User WAVs are ordered after them,
> sorted by path, and appear under `Imported Samples`. To keep a stable order in
> `Documents/SCHLAG/samples`, name files with a leading running number and
> hyphen (`00-kick.wav`, `01-snare.wav`, ...): the leading number and hyphen
> are not shown in the dropdown (`kick`, `snare`, ...). Importing presets or
> patterns never copies WAVs; the sample folder is the single user sample
> location. If a closed dropdown's value is too long for its box, hovering it
> shows the full value as a tooltip. The WAV's own sample rate is honoured:
> a 44.1 kHz file plays at its original speed with Coarse/Fine centred (0/0);
> higher-rate files are resampled accordingly. Arrow keys step through the same
> visible entries as the mouse menu and skip empty sample slots.
>
> **Sample limit (248 slots):** SCHLAG can load at most 248 samples in total
> (25 embedded plus 223 user sample slots). If `Documents/SCHLAG/samples`
> holds more WAV files than free slots, the extra files are skipped and the
> flat wave list stops at 248 samples. A non-blocking warning
> (`Sample Slots Full`) reports the 248 limit, occupied and free slots, the
> number of skipped files and the folder path. It appears once when the editor
> opens with an already overflowing folder, and again after every manual
> `SCAN SAMPLE FOLDER`; it is not repeated on timer ticks. Remove or rename
> unused WAVs in the folder and rescan to clear it.

<a id="Output Routing"></a>

### OUTPUT ROUTING

> **What:** Six rows `Voice 1..6` with segment toggles `Stereo` and
> `Ch3`..`Ch8` (voice 1 -> Ch3, ..., voice 6 -> Ch8). Parameters
> `voiceOut1..6`, default Stereo.
>
> **Effect:** A voice set to its own channel is written as mono to the
> corresponding host output bus (the buses are named `Drum 1`, `Drum 2`,
> `Drum 3`, `Snare`, `Cymbal`, `Hihat` in the plugin), and its dry stereo
> contribution is removed from the main mix. If the host has not enabled that
> output bus, the voice automatically falls back into the main stereo mix so
> nothing is lost. Setting the voice back to Stereo restores its pan control
> and stereo mix contribution.
>
> **Use:** Route kick/snare/hats to separate DAW channels for individual
> processing/reverb in the host, while keeping other voices in the stereo
> mix (for example only Snare on Ch6 and HiHat on Ch8). Enable the additional
> output chains in the host (e.g. Bitwig Additional Outputs/Chains).
>
> **Details:** The main output is a stereo bus (Ch1/2, always active); six
> optional mono buses make Ch3..Ch8 total. There is no 7.1/8-channel bus. The
> voice->channel routing is stored in `gui-state.json` and in the APVTS
> (`voiceOut1..6`), so it follows the project state. Sends to ENTROPIA Delay/
> Ring/Reverb remain active (the voice still feeds the send buses even when
> its dry signal goes to its own output). Per-voice PAN is disabled/dimmed
> while routed to a mono output. The voice mixer faders/meters remain on the
> main UI; `post-volume` direct outs also follow the MASTER knob. Old LXR
> legacy output parameters (`p215..p220`) are retired and normalized to
> Stereo.

<a id="MIDI"></a>

### MIDI (INPUT START NOTE, INPUT PAD LAYOUT, MIDI OUTPUT)

> **What:** The **MIDI** card is a single-column card in the right stack
> directly under OUTPUT ROUTING and contains:
>
> - **INPUT START NOTE** (`C1`, `C2`, `C3`, `C4`): base note for channel-1
>   pad mapping, corresponding to MIDI notes 36, 48, 60 and 72 (default
>   C1/36). The compact four-cell toggle sits at the top left.
> - **INPUT PAD LAYOUT**: `White + Black` or `White only`:
>   - `White + Black`: seven chromatic notes from Start Note trigger
>     `DR1, DR2, DR3, SNR, CYM, HH CL, HH OP` (offsets 0..6).
>   - `White only`: white-key offsets 0,2,4,5,7,9,11 (C D E F G A B) trigger
>     the same seven voices; non-white notes do nothing.
> - **MIDI OUTPUT** (`Off` / `On`, default **Off**): a compact single `ON`
>   latch at the top right beside the start-note toggle (lit when active).
>   When ON, the plugin sends the sequencer's notes as plugin MIDI output to
>   the host: Note On and Note Off messages with the step's note number and
>   step velocity. When OFF, no MIDI is sent to the host.
>
> **Effect:** Channel 1 pads trigger the seven LXR trigger identities at the
> kit's programmed pitch (note 60 passed to the engine), with the incoming
> velocity. Channels 2-8 trigger voices chromatically per voice (channel 2 =
> Drum 1, ..., channel 8 = Hi-Hat open; the note number sets pitch). The
> note lines explain: `Channel 1 pads: DR1 DR2 DR3 SNR CYM HH CL HH OP` and
> `White only: C D E F G A B`.
>
> **Use:** Play pads from a controller start at C1 to map to the seven drum
> voices, or remap to C4 for controllers with smaller pads; use White only
> for keyboard-style finger drumming where the seven voices sit on white
> keys. Use channels 2-8 for melodic drum voices. MIDI Output lets the
> sequencer drive external drum modules, DAW tracks or MIDI recording with
> the actual step notes and velocities.
>
> **Details:** The card is titled `MIDI`. Channel 1 is also the SOLO KEYS
> channel: with SOLO KEYS active, channel-1 notes play the selected voice with
> keyboard pitch and velocity instead of the pad map. Channels 2-8 always
> trigger voice `channel - 2` (Drum 1..Hat; channel 7 = closed hat, channel 8
> = open hat). INPUT START NOTE, INPUT PAD LAYOUT and MIDI OUTPUT are saved in
> `gui-state.json` (keys `midiStartNote`, `midiPadKeyLayout`, `midiOut`) and
> in the APVTS parameters of the same names; the MIDI OUTPUT switch is the
> `midiOut` choice parameter (`OFF`/`ON`). Turning MIDI Output off sends All
> Notes Off so no notes hang in the host. The host/DAW must be configured to
> expose the plugin's MIDI output (or route it to an external MIDI port).

<a id="Credits and GitHub"></a>

### CREDITS / GitHub

> **What:** The two-column CREDITS card lists the project and its open-source
> dependencies: SCHLAG v1.1.4, the clickable project link
> `https://github.com/studioBischof/SCHLAG` ("Open SCHLAG on GitHub"),
> "THANKS TO THE OPEN SOURCES FROM" with Erica Synths - LXR-02 firmware
> (GPL-3.0), Brendan Clarke - LXR Catalyst Edition firmware, ELABS RLX /
> EntropiaLabs - original LXR-02 port, CLATTER - random kit archetype recipes
> (GPL-3.0, https://github.com/clickysteve/clatter), and Björn Fogelberg -
> TR-707/808/909 patches + samples, plus a LICENSE column (AGPL-3.0, Engine
> GPL-3.0-only). The wording comes from `Documents/SCHLAG/Credits.json`.
>
> **Effect:** Clicking the GitHub link opens the project page in the default
> browser. If a newer release exists on GitHub (`studioBischof/SCHLAG`), a
> plain-text update hint appears next to the version line, e.g.
> `SCHLAG v1.1.4 - an update is available on GitHub: v1.1.5` (status text
> only, not clickable; the GitHub URL line below remains clickable).
>
> **Use:** Find the repository, licence texts and issue tracker; the full
> licence terms ship as `LICENSE` and `NOTICE.md` in the repository/release.
>
> **Details:** SCHLAG is AGPL-3.0; the embedded LXR-02 engine subset is
> GPL-3.0-only with Erica Synths' additional terms (see
> `engine/firmware/NOTICE.md` and `NOTICE.md`). JUCE and the KLANG UI kit are
> AGPL-3.0 (JUCE alternatively commercial).

<a id="MIDI and Multi-Output"></a>

## MIDI and Multi-Output

### MIDI Input and MIDI Solo

> **What:** The plugin is an instrument with MIDI input on VST3, CLAP and
> Standalone. MIDI handling (see [MIDI](#MIDI)):
>
> - Channel 1: pad mapping of the seven trigger voices via Start Note and
>   White+Black / White only layout; or SOLO KEYS mode for the selected voice.
> - Channels 2-8: chromatic per-voice triggering (ch2 Drum 1, ch3 Drum 2,
>   ch4 Drum 3, ch5 Snare, ch6 Cymbal, ch7 Hi-Hat closed, ch8 Hi-Hat open).
> - SOLO KEYS (MIDI Solo): selected voice played with keyboard pitch and
>   velocity; button with red dot; active voice tab highlighted red.
>
> **Effect:** Pad notes on channel 1 trigger at kit pitch with incoming
> velocity; channels 2-8 pass the note number as pitch (plus TUNE) and are
> also recorded into the pattern when REC is armed and transport is running.
> SOLO KEYS redirects channel-1 notes to the selected engine voice (Hi-Hat
> uses closed engine voice 5) and bypasses the pad mapping.
>
> **Use:** Finger-drum pads on channel 1, sequence a melodic bass/tom voice on
> channel 2, or use keyboard soloing for sound design.
>
> **Details:** Incoming note-off messages are accepted but ignored (one-shot
> drum voices). MIDI velocity is clamped to 1..127. Channel-1 pad triggers
> pass note 60 to the engine (kit pitch); channel-2-8 triggers pass the
> incoming note. The MIDI OUTPUT switch (Settings -> MIDI, default Off) sends
> sequencer Note On/Off messages with the step note and velocity from the
> plugin to the host MIDI output; turning it off sends All Notes Off so no
> notes hang (see [MIDI](#MIDI)).

### Host Sync, Transport and Latency

> **What:** The sequencer and synced FX follow the host transport and PPQ only
> when the SEQ **SYNC** button (`seqSync`) is ON (**default ON**). With SYNC
> OFF: PLAY in the SEQ page drives the internal fallback clock and the DAW
> timeline does not auto-start the plugin; with SYNC ON the sequencer follows
> the host start/stop and PPQ position.
>
> **Effect:** Host tempo (20..300 BPM) drives the 96-PPQ `SeqClock`;
> shuffle from the pattern is honoured; pattern changes request immediate or
> end-of-pattern mode on the engine. The plugin reports **latency 1 sample**
> (resampler alignment n -> n*step - 1) and a **tail length of 8 seconds** so
> the host lets reverb/delay tails ring out. CLAP block-splitting compensation
> keeps the sequencer/FX clock continuous when the host splits blocks at
> parameter events with repeated PPQ. A host project state restores APVTS,
> patterns, kit map and track mutes (state XML version 1, validated before
> touching live state); loading state starts a fresh undo history.
>
> **Use:** Sync patterns to DAW tempo, let the DAW transport start/stop the
> sequence, and rely on the reported tail/latency for offline bounce.
>
> **Details:** If the host is playing but reports no PPQ, a fallback internal
> beat is used. The synced ENTROPIA ring-mod LFO follows the host beat
> position (jumping to host phase after a start/locate, otherwise leaning
> toward it) and its tempo. The plugin is a VST3 + CLAP instrument built with
> JUCE; the standalone executable uses the same processor/editor.

### Multi-Output

> **What:** Main stereo output `Output` (Ch1/Ch2) plus six optional mono
> output buses `Drum 1`, `Drum 2`, `Drum 3`, `Snare`, `Cymbal`, `Hihat`
> (Ch3..Ch8). The Settings OUTPUT ROUTING selects, per voice, `Stereo` or its
> own channel.
>
> **Effect:** A voice routed to its own channel is removed from the stereo
> dry mix (its ENTROPIA sends still feed the FX) and written as mono to that
> bus. If the host has not enabled the bus, the voice falls back to the
> stereo mix. The main mix sums Out1 + Out2 and is scaled by MASTER.
>
> **Use:** Route individual drums to separate DAW tracks for per-voice EQ,
> compression or sends, while keeping the rest in the stereo mix. Enable
> additional outputs in the host's plugin/chain settings.
>
> **Details:** Bus layout is validated as stereo main + any subset of six
> mono buses; there is no 7.1/8-channel single bus. Pan/FX/panning details
> are in [Output Routing](#Output%20Routing). The direct voice block is
> captured before mixer routing and passes through the output safety stage
> (subsonic guard and soft ceiling).

<a id="Engine and Architecture Notes"></a>

## Engine and Architecture Notes

> **What:** SCHLAG embeds the **original Erica Synths LXR-02 firmware sound
> engine** for the six voices and the firmware's classic LXR FX bus code, plus
> **ENTROPIA MOD FX** (a port/modification of the LXR FX for delay, ring,
> reverb, master filter, drive and compressor). The classic FX bus code is
> still in the engine DLL, but SCHLAG routes every voice to the main mix (the
> legacy `p215..p220` output routing including `FX` is retired and normalized
> to Stereo 1), so only ENTROPIA MOD FX processes audio (see FX Page). The
> engine is built as a DLL
> (`lxr_engine_dll`) containing a compiled subset of the firmware C sources;
> each `LxrEngine` instance loads its own private copy from
> `%TEMP%/SCHLAG/engines/` so multiple plugin/engine instances in one process
> do not share C globals.
>
> **Effect:** The engine runs at its fixed native rate **44,140 Hz** in
> 64-frame blocks (`LXR_BLOCK_FRAMES`) and is resampled to the host rate by a
> 10-channel resampler (Out1 L/R, Out2 L/R, six decimated mono voices for
> multi-out). Signals and parameters match the LXR-02 parameter table
> (`SchlagData.h` generated from `LXR-02/src/param_table.rs`; 234 LXR
> parameters plus non-LXR parameters such as master volume/tune/morph, MIDI
> settings, sends and FX). Parameter changes reach the engine only on the
> audio thread via APVTS raw values.
>
> **Use:** Understanding this explains why SCHLAG sounds like an LXR-02, why
> drum voices are one-shot and fixed in pitch/character, why the master
> sample-rate control exists, and why the engine is resampled to 44.1/48/96
> kHz host rates. The LXR architecture is six voices/seven triggers:
> - Drum 1-3: oscillator + FM + click + pitch/mod EG + AEG + filter + LFO +
>   mix (subtractive with FM).
> - Snare: pitched oscillator + noise, noise through filter, no FM, AEG
>   repeat.
> - Cymbal: 3-operator FM (main oscillator modulated by two modulation
>   oscillators), AEG repeat.
> - Hi-Hat: same 3-operator FM family with two amplitude decay times; shared
>   voice, closed chokes open; two sequencer tracks.
>
> **Per-slot voice engines (v1.1):** the six voice slots can each run any of
> the four engines; the firmware slot role table maps seven role parameters
> per slot, stock engines use the slot's original `p<role>` parameters and
> non-stock engines use compact alternate `voiceRole<slot>...` parameters.
> The bridge replicates the engine's voice type on each slot, applies the
> mapped role values on the audio thread, sanitises modulation destinations
> per engine, and translates the two appended engine-role lock targets via
> pseudo IDs. Solo uses the engine's per-slot faders without altering the
> stored Volume parameters.
>
> Modulators: per-voice LFO (8 waves, free/sync, retrig from a chosen track,
> phase, any destination via the full modulation target table), velocity
> modulation (`Velo Dest/Amt`, `Velo>Vol`), pitch modulation envelope, and
> sequencer parameter locks/automation. Synced LFOs and the synced
> ring-mod LFO use the host/sequencer clock. The scope taps pre-filter,
> post-voice and LFO signals from the engine. MIDI input, MIDI Solo, the
> optional MIDI output and multi-out are described above.
>
> **Details:** The plugin's reported tail is 8 s and latency 1 sample. The
> engine is deterministic (fixed LFO seed/rate/block size); parameter and
> pattern edits are synchronised per audio block; track mutes are an atomic
> mask; the host state is XML version 1 with `<parameters>`, `<morph>`,
> `<patterns base64>` (dirty/active patterns, 3663 bytes each) and
> `<PATTERN_KITS>` plus `mutes`/`activePattern` attributes. Parameter IDs are
> `p<index>` raw 0..127 (with display offsets/choices for UI only), plus the
> per-slot engine choices `voiceEngine1..6` and alternate role parameters;
> master
> sample rate `p114` is ranged 1..127 and 0 is clamped to 1. Dead FX
> parameters (reverb type, drive bias, compressor knee) were removed. The
> plugin is licensed AGPL-3.0; the engine subset is GPL-3.0-only with Erica
> Synths' terms; JUCE and KLANG UI kit are AGPL-3.0. See `NOTICE.md`,
> `LICENSE`, `docs/ARCHITECTURE.md` and `docs/HANDOFF.md` for the full
> architecture and implementation history.

<a id="Sources and Acknowledgements"></a>

## Sources and Acknowledgements

The synthesis-parameter descriptions in this manual are based on the
instrument design and the original LXR documentation:

- **Erica Synths x Sonic Potions LXR-02 Owner's Manual** (Julian Schmidt;
  Erica Synths / Sonic Potions, LXR-02 User Manual, September 2021 / 2025
  revision): voice structure (Drum voices 1-3, Snare voice 4, Cymbal/Clap
  voice 5, Hi-Hat voice 6), the voice parameter pages (OSC, AEG, MOD, FM,
  CLICK, FIL, LFO, MIX), filter description (2-pole 12 dB SVF, non-linear
  zero-delay-feedback model), transient generator modes (`Snp`, offset,
  samples), LFO waveforms/sync/retrigger/phase, FX mode (Drive, Ringmodulator,
  Compressor, Delay) and sequencer notes.
  Official manual: https://ericasynths.lv/media/LXR_manual_2_2_w7qUSHI.pdf
- **Sonic Potions LXR Owners Manual (LXR-01)** (Julian Schmidt, Sonic Potions,
  Owners Manual v0.91 / 2013; original LXR-01 manual): voice types and
  synthesis structure, OSC/AEG/MOD/FM/Click/Filter/LFO/MIX descriptions, FM
  mode/mix semantics, transient generator modes, filter types and the classic
  LXR FX bus.
  Manual: https://sonic-potions.com/public/SonicPotions_LXR_OwnersManual.pdf
  (also https://www.polynominal.com/sample-packs/Sonic-potion-LXR-drum-synthesizer/SonicPotions_LXR_OwnersManual.pdf)
- **Catalyst Edition LXR-01 firmware** (brendanclarke/LXR, based on the
  Sonic Potions LXR 0.37 source; legacy file-format reference only):
  the 8-pattern/128-sub-step `.PAT` layout, Catalyst `.ALL`/`.PRF` headers
  and embedded kit layout, and the LXR-01 sound parameter numbering used by
  `IMPORT LXR-01`.
  https://github.com/brendanclarke/LXR (factory files in `SD_CARD/`)
- **SCHLAG project sources and docs** (the actual control set, ranges,
  defaults, UI labels and behaviour): `src/SchlagParameters.cpp`,
  `src/SchlagData.h`, `src/ui/*`, `src/model/*`, `src/PluginProcessor.*`,
  `engine/lxr_bridge.h`, `engine/lxr_entropia.c`, `docs/ARCHITECTURE.md`,
  `docs/HANDOFF.md`, `docs/ROADMAP.md`, `README.md`,
  `docs/RELEASE-NOTES-1.0.md` (archived: `docs/RELEASE-NOTES-0.2.0-alpha.md`).

Thanks to the open-source people and projects that make SCHLAG possible:

- **Erica Synths** - LXR-02 firmware and sound engine (GPL-3.0, with Erica
  Synths terms; see `engine/firmware/NOTICE.md` and `LICENSE`)
- **Sonic Potions / Julian Schmidt** - the original LXR design and manuals
- **Catalyst Edition (brendanclarke/LXR)** - documentation of the extended
  LXR-01 `.PAT`/`.ALL`/`.PRF` file layout used by the LXR-01 import
- **ELABS RLX / EntropiaLabs** - original LXR-02 port and the ENTROPIA MOD FX
  reference (pattern sets, library kits)
- **CLATTER** (https://github.com/clickysteve/clatter, GPL-3.0) - random kit
  archetype recipes used by "I feel lucky"
- **Björn Fogelberg** (www.fogelberg.com) - TR-707/808/909 patches for the LXR
  custom firmware 0.37 and the associated 16 samples, shipped as the factory
  bank and sample folder `TR-Patches`. The patches and samples are free to use
  and share for non-commercial purposes and must remain free (see
  `presets/TR-Patches/Instructions.txt`)
- **JUCE** (AGPL-3.0 or commercial) and the **KLANG UI kit** (AGPL-3.0)
- All LXR-02/LXR-01 manual authors and the community whose documentation
  makes the LXR synthesis and sequencer behaviour understandable.

The PDF manuals were consulted as functional references; the parameter texts
above are independent summaries written for SCHLAG's actual controls, not
verbatim extracts. If a future firmware or manual revision changes a
parameter name or range, the code and defaults in SCHLAG take precedence.
