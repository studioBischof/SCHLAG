# SCHLAG - Offene Punkte / Roadmap (Stand 25.12.2026)

Dieses Dokument ist die aktuelle Backlog-Liste nach Abschluss von MVP + Presets/Themes/Metering.
Es ergänzt `docs/HANDOFF.md` (Design/Interaktion) und `docs/ARCHITECTURE.md` (Architektur, Status,
Nachzügler). Für die nächste Session: unten mit **"Empfohlene Reihenfolge"** starten.

**Nachtrag 28.12.2026 (AEG/FILTER, alle Voices):** Spalte 3 zeigt AEG oben
und FILTER darunter; Tab-Reihenfolge und Landing-Screenshots angepasst,
`run-checks` 25 Gates gruen. Keine Audioaenderung.

**Nachtrag 28.12.2026 (Layout, alle Voices):** `<VOICE> MIX` und
`VOICE MIXER` sind zu einer gemeinsamen Sektion verschmolzen (zwei Titel
innerhalb der Karte: `<VOICE> MIX` oben, `VOICE MIXER` als Untertitel);
MIX-Regler oben, Voice-Mixer-Fader/Captions/SOLO direkt darunter. Keine
Audio-/Parameteraenderung; 18 Voice-Snapshots + Landing-Screenshots
aktualisiert, `run-checks` 25 Gates gruen.

**Release 1.1.4 (01.01.2027):** Maintenance-Update, gepackt als `SCHLAG-1.1.4-win64.zip` (Tag `v1.1.4`; `SCHLAG.vst3`, `SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`, `engine/firmware/LICENSE` + `NOTICE.md`, `docs/SCHLAG-Manual.md`, `presets/TR-Patches/Instructions.txt`; Release-Notes `docs/RELEASE-NOTES-1.1.4.md`; 14.622.226 Bytes, SHA-256 `3EB828BD3E1952852AB3CB7A639336B9DF25DEB26858B7B03D91C2DCA521FA1F`; veroeffentlicht unter https://github.com/studioBischof/SCHLAG/releases/tag/v1.1.4). Neu: editierbare User-Texte `Documents/SCHLAG/Tooltips.json` (Hover-Texte, standardmaessig leer, keine eingebauten Tooltips) und `Documents/SCHLAG/Credits.json` (CREDITS-Karte, Defaults als Fallback), Vorlagen werden angelegt, bestehende Dateien nie ueberschrieben; Keys = APVTS-Parameter-IDs bzw. sprechende Control-Keys, dynamische Platzhalter (`{active}`, `{pending}`, `{project}`, `{slot}`, `{count}`), Mixer-Fader loest `p88`..`p93` der gehoverten Voice auf; `RESCAN FOLDER` laedt Tooltips und Credits live neu; Standalone mit ASIO (`JUCE_ASIO=1`) und App-Icon (`icons/SCHLAG_icon.svg`), Standalone-Target opt-in; `tools/release.ps1` (reproduzierbares Release-Zip); README/Manual/Landing-Page/AGENTS.md aktualisiert. Verifikation: `SCHLAGTests` 5280 Checks, `run-checks.ps1` 26 Gates gruen.

**Release 1.1.3 (28.12.2026):** gepackt als `SCHLAG-1.1.3-win64.zip` (Tag `v1.1.3`; `SCHLAG.vst3`,
`SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`, `engine/firmware/LICENSE` +
`NOTICE.md`, `docs/SCHLAG-Manual.md`, `presets/TR-Patches/Instructions.txt`; Release-Notes
`docs/RELEASE-NOTES-1.1.3.md`; 14.568.283 Bytes, SHA-256
`33F7F42DA30D57600B46187B87E01412F52BD23903DEDD28F62C0B97353C7BAA`; Silent-Refresh mit
Atom-Update-Check-Fix, Update-Hinweis als reiner Text und Hover-Tastaturbedienung (neues
README/Manual im Zip), veroeffentlicht unter
https://github.com/studioBischof/SCHLAG/releases/tag/v1.1.3). Neu: GitHub-Update-Hinweis in CREDITS
(`SCHLAG v1.1.3 – an update is available on GitHub: v1.1.4`), lokaler MCP-Server (Settings ->
eigene Section `MCP SERVER` unter MIDI: Off/On, Copy URL `http://127.0.0.1:61171/mcp`,
Status/Hinweis; Tools fuer Info, Parameter, Presets, Pattern-Projekte/Patterns, Mutes, Trigger,
Transport/Aufnahme und Noten), Ueberschrift `THANKS TO THE OPEN SOURCES FROM`, KLANG-Submodul
auf den 1.7.3-Stand mit Shared-MCP-/Update-Check-Headern; `run-checks` **26 Gates** inkl.
`--check-mcp`. Verifikation: `SCHLAGTests` 5280 Checks, `run-checks.ps1` 26 Gates gruen.

**Release 1.1.2 (28.12.2026):** gepackt als `SCHLAG-1.1.2-win64.zip` (Tag `v1.1.2`; `SCHLAG.vst3`,
`SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`, `engine/firmware/LICENSE` +
`NOTICE.md`, `docs/SCHLAG-Manual.md`, `presets/TR-Patches/Instructions.txt`; Release-Notes
`docs/RELEASE-NOTES-1.1.2.md`). Neu: ALLY-/Keyboard-Fokus- und Accessibility-Schicht
(Tab/Shift+Tab ueber alle sichtbaren Controls, 2-px-Fokusring nur bei Tastatur, Pfeile/Enter/
Space/Esc, Fokusfallen fuer Dialog/Overlay/BrowserPopup, Screenreader-Titel/Beschreibungen/
Werte/Aktionen), KLANG-Submodul `9065e5f` (v1.7.2, Target `schlag_ui`, API 2), neuer
`--audit-interaction`-Gate (25 Gates), 30/30 Snapshots, Landing Page/Manual/Doku aktualisiert.
Verifikation: `SCHLAGTests` 5280 Checks, `run-checks.ps1` **25 Gates** gruen,
VST3/CLAP/Standalone Release-Builds.

**Release 1.1.1 (28.12.2026):** gepackt als `SCHLAG-1.1.1-win64.zip` (Tag `v1.1.1`; `SCHLAG.vst3`,
`SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`, `engine/firmware/LICENSE` +
`NOTICE.md`, `docs/SCHLAG-Manual.md`, `presets/TR-Patches/Instructions.txt`; Release-Notes
`docs/RELEASE-NOTES-1.1.1.md`). Neu: kombinierte titellose Ton-Karte auf allen Voice-Seiten
(Untertitel `OSC`/`FM`/`MOD`/`CLICK` in gleicher Titelgeometrie wie andere Sektionen, ohne
TONE-Titel/Trennlinie); engineabhängige Platzierung (Drum links OSC+FM / rechts MOD+CLICK,
Snare links OSC+CLICK / rechts MOD, Cymbal/Hi-Hat links OSC+MOD / rechts FM+CLICK) mit
ausgerichteten zweiten Zeilen (Drum FM=CLICK, Cymbal/Hi-Hat MOD=CLICK); SCOPE/LFO in der unteren
Reihe; Hi-Hat-OSC-Untertitel `OSC`; KLANG UI API 2 (`klang_ui_legacy`, Pin `5cb52f1`, historisch; aktuell `schlag_ui`, Pin `60cccb9`);
konsistente Pfeil-Cursor, gerahmte SEQ-Detailbalken, Landing Page/Screenshots v1.1.1.
Verifikation: `SCHLAGTests` 5280 Checks, `tools/run-checks.ps1 -SkipBuild` **24 Gates** grün
(historischer Stand 1.1.1; aktuell **25 Gates** inkl. `--audit-interaction`),
VST3/CLAP/Standalone Release-Builds.

**Release 1.1 (25.12.2026):** gepackt als `SCHLAG-1.1-win64.zip` (Tag `v1.1`; `SCHLAG.vst3`,
`SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`, `engine/firmware/LICENSE` +
`NOTICE.md`, `docs/SCHLAG-Manual.md`, `presets/TR-Patches/Instructions.txt`; Release-Notes
`docs/RELEASE-NOTES-1.1.md`). Neu: Per-Slot-Voice-Engines (Drum/Snare/Cymbal/Hi-Hat) mit
Engine-Default-Reset, Rollen-Mapping und Persistenz; engine-abhängige UI (Voice-Seiten,
LFO/Velo-Ziele, FX-Sends, SEQ-Lanes/LOCK, Morph, Mixer, Load Voice); Voice-Mixer-Solo
(`S`-Buttons, exklusiv/Shift-Multi, Engine-Fader-basiert); 4-Spalten-Layout/Editor 980×624;
quadratische 1-Bar-/vollhohe 4-Bar-SEQ-Steps mit flacher Fläche und Bevel-Kanten; kompakte
Detailzone; SEQ-Highlight unter der Optionszeile; 229 Lock-Ziele inkl. Engine-Rollen; Scope-Modi
nur fett; KLANG-Pin `f3ea250`; Landing Page v1.1 mit aktualisierten Screenshots und
eingearbeiteten v1.1-Features in den Feature-Boxen. Verifikation:
`SCHLAGTests` 5280 Checks, `tools/run-checks.ps1 -SkipBuild` **24 Gates** grün (Stand 1.1).

**Nachtrag 28.12.2026 (ging in Release 1.1.2 ein):** KLANG-Submodul auf `9065e5f` (v1.7.2) und
Shared-UI-Target `schlag_ui` umgestellt; Keyboard-Fokus-/Accessibility-Schicht (Tab/Shift+Tab
mit 2-px-Ring, Pfeile/Enter/Space/Esc, Fokusfallen, Custom-Control-Handler, Dialog-Labels)
portiert; neuer Gate `SCHLAGRender --audit-interaction` -> `tools/run-checks.ps1` **25 Gates**;
`SCHLAGMockup` **30/30 pixelgleich**; Version bei diesem Zwischenstand 1.1.1.

**Vorheriger Release 1.0 (23.12.2026):** gepackt als `SCHLAG-1.0-win64.zip` (Tag `v1.0`; `SCHLAG.vst3`,
`SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`,
`engine/firmware/LICENSE` + `NOTICE.md`, `docs/SCHLAG-Manual.md`; Release-Notes
`docs/RELEASE-NOTES-1.0.md`). Enthält den kompletten Stand seit 0.2.0-alpha: TR-Patches-Bank
(9 Kits) + 16 eingebettete Samples neben den 9 Catalyst-Samples, Sample-Ordner `Catalyst`/
`TR-Patches`/`Imported Samples` mit 248-Slot-Warnung, Factory-Overrides via Save und
`Reset to Factory`, Tastaturbedienung aller Dropdowns/Preset-Browser (roter Balken + fetter
Text in normaler Farbe), Coarse-/Filter-Drive-Default 0, `SAMPLE IMPORT`-Überschrift,
Preset-/Ordner-/LXR-01-Import, Factory-/User-Pattern-Sets, MIDI Output, Multi-Out,
History-/Kit-Follow-Verbesserungen, Credits-Fix und aktualisiertes Manual/README/Landing
Page mit neuem Screenshot. Verifikation: siehe `docs/RELEASE-NOTES-1.0.md`.

**Vorheriger Release 0.2.0-alpha (22.12.2026):** gepackt als
`SCHLAG-0.2.0-alpha-win64.zip` (Tag `v0.2.0-alpha`; `SCHLAG.vst3`, `SCHLAG.clap`,
`SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`; Release-Notes
`docs/RELEASE-NOTES-0.2.0-alpha.md`). Neu: AEG-/Filter-Kurvengrafiken, SCOPE (PRE/POST/LFO),
MIDI Solo, Hi-Hat zweispaltig, Editor **740×776** (Copy/Paste unter VOICE MIXER in Spalte 3);
Host Tail 8 s / Latenz 1 Sample; globales Kit Follow im Processor (auch headless);
State-Mutes/Validierung; CLAP-Block-Split-Kompensation; Threading-/Preset-Fixes;
Performance (applyKit-Cache, Rescan-/GuiState-Cache, `PatternModel`-Deque,
Resampler-Ringpuffer, `SeqClock`-Mikrooptimierung, UI-Caches); Harness `--graphs`,
`--skipbench`, **23 Gates** in `tools/run-checks.ps1`, `SCHLAGTests` 5280 Checks.

**Arbeitsstand 22.12.2026 (nach 0.2.0-alpha, in diesem Commit):** Preset-Import (`.xml`/`.snd`,
Ordner inkl. `.PAT`) und **IMPORT LXR-01** für LXR-01/Catalyst-SD-Ordner (Kits + Pattern-Sets
unter `Documents/SCHLAG/presets` / `.pattern_sets`, User-Sample-Waves → Sine + Description-
Warnung, idempotenter Re-Import); Pattern-Sets nur noch im SEQ-`LOAD`-Browser (`Pattern Sets` →
`Factory`/`User Patterns`), `LOAD`/`SAVE` für User-Pattern-Sets, Pattern-`COPY`/`PASTE`; Kit Follow
nur noch aus dem Haupt-Preset-Dropdown (Pattern-Laden im SEQ ändert nie das Kit; globaler
Processor-Kit-Follow entfernt); MIDI Output (`midiOut`, Settings-Karte `MIDI` im neuen
Input/Output-Layout, klickbarer GitHub-Link in CREDITS); FX-Sends-Handles-Doppelklick,
RING-MOD-Defaults nach ENTROPIA; User-Sample-Fallback auch für eingebettete Library-Kits
(`FACTORY/Acid` in `tools/gen_preset_data.py`); Endnutzer-Handbuch `docs/SCHLAG-Manual.md`;
VST3/CLAP/Standalone/Tests neu gebaut/deployt, 23/23 Gates grün. Ältere datierte Abschnitte
weiter unten beschreiben frühere Stände (z. B. globales Kit Follow im Processor).

---

## 0. Kurzstatus (was bereits steht)

- **Plugin:** VST3/CLAP/Standalone mit LXR-02-C-Engine (zig-cc-COFF, ABI-Shim), Resampler, Clock,
  PatternModel, APVTS-State-XML (Parameter + Patterns), MIDI (Kanal 1: 36–42 → Voices 0–6; Kanäle
  2–8 chromatisch), Transport (Host + intern), Idle exakt still (`--idle`).
- **UI:** `src/ui/*` (KLANG-Shared-Look), Themes **Dark / Mid-Dark (Default) / Cream**,
  Title-Klick wechselt durch (`nextThemeSlot`), Settings 3-Segment-Toggle; Theme- und
  Settings-Persistenz in `Documents/SCHLAG/ui/gui-state.json` (Theme + `midiStartNote` +
  `midiPadKeyLayout` + `midiOut` + `voiceOut1..6`; unbekannte JSON-Properties bleiben erhalten,
  `loadSavedSettings(apvts)` im Processor-Konstruktor, Host-Projektstate gewinnt danach).
- **Voice Mixer:** Fader = Kit-Volume `p88..p93` (Preset-Teil), 2-px-Levelmeter rechts am Fader
  (Track-aligned, Peak-Hold + Release), Voice-Tabs leuchten bei Signal kurz auf (kompakter
  Akzent-Wash, max. 18 px hoch, zentriert, ohne Rand/Outline/Unterstreichung).
- **Sequencer:** Steps, Velocity, Mute/Solo, Duplicate/Halve/Reset, Prev/Next, PLAY/REC,
  Header-Undo/Redo (Page 2 → `PatternPage::undoEdit()/redoEdit()`, sonst APVTS-Undo; die
  früheren SEQ-Undo/Redo-Buttons sind entfernt, Layout `DUPLICATE x2 / HALVE /2 / PLAY / REC`).
  Hi-Hat CLOSED/OPEN-Umschalter inkl. Klick auf Trennlinie.
  Dynamische Spaltenbreite (`PatternPage::visibleSteps()`): 32 Steps (BAR 1/2) solange alle
  Track-Längen ≤ 32, sonst 64 (BAR 1..4) – gilt für Grid, Detail-Lane, `stepAt`, Bar-Separatoren.
  Track-Length-Doppelklick setzt auf die Original-Länge des Preset-Patterns zurück
  (`PresetManager::getProjectTrackLength`, 16 bei Custom); REC-Button mit rotem Punkt
  (`setRedDotWhenActive(true)`); HALVE /2 zeichnet Steps außerhalb der Track-Länge nicht als aktiv.
  **Paket C.1–C.6 erledigt (21.12.2026):** Detail-Lanes (VELOCITY/PROB/NOTE/RATCHET/SHIFT/
  LOCK 1/2) per Drag editierbar inkl. voller Lock-Zielliste (`src/model/LockTargets.h`,
  227 Einträge inkl. OFF aus Firmware `modTargets`/`Cc2Text.c` + 6 Voice-Morph-Ziele 221–226 für Catalyst-Locks 230–235; Ziel-Param 128 CC2 in
  `PatternModel.cpp` `destFromSeq` gefixt); Track-Length per Drag (1..64, 2 px/Step, ein
  Undo-Schritt pro Drag); Pattern-Undo/Redo (Historie max. 32 `PatternBytes`-Kopien inkl.
  64-Slot-Snapshot + Kit-Map, Pattern-Aktionen/Drags = je ein Schritt, `clearHistory` bei
  State-Restore; Header-Undo/Redo nutzt auf Page 2 die Pattern-Historie); Pattern-Set-Laden
  mit `beginEditAll()` Undo-fähig; Playhead/Pattern-Anzeige mit dauerhaftem 24-Hz-Timer
  (Host-Transportstart ohne UI-PLAY wird erkannt, REC-Noten sichtbar, Pattern-Label `PATTERN 01>02`
  bei ausstehendem Wechsel, `cached` pro Tick); Kit Follow + Note Lock (`kitFollow` Default ON,
  `noteLock` Default **OFF**; Segmentpaare OFF|ON in der ersten SEQ-Kopfzeile; `kitFollow` nur
  im Haupt-Preset-Dropdown ausgewertet: ON lädt zusätzlich das zugehörige Pattern, OFF nur das
  Kit – Pattern-Laden/-Wechsel im SEQ ändert das Kit nie; globaler Kit Follow im Processor
  entfernt; Editieren der NOTE-Lane setzt `noteLock` automatisch OFF; `noteLock` ON sendet alle
  Step-Notes als 60 und markiert alle Patterns dirty; Kit-Map im Host-State `<PATTERN_KITS>` mit
  64 Indizes). SEQ-Zeile: Pattern-Dropdown, `<`/`>`, `LOAD`/`SAVE`, `COPY`/`PASTE`, `DUPLICATE x2`,
  `HALVE /2`, `PLAY`, `REC`; `SAVE` speichert User-Pattern-Set unter `.pattern_sets/<Name>/`.
  Shift-Tooltips in den Detail-Tabs (negativ = früher in vorherigen Step, positiv = später
  innerhalb des Steps, bis ±7/8 Step, 3 Ticks/Stufe bei 24 Ticks/Step, 96 PPQ).
  Detail-Lane-Malen (21.12.2026): Drag im Detail-Fenster startet überall in der Lane (auch auf
  inaktiven Steps, solange Step < Track-Länge); alle überstrichenen Spalten (inkl. Interpolation
  bei schnellem Drag) werden mit dem aktuellen Y-Wert bemalt, ein Undo-Schritt pro Geste, gilt
  für alle Detail-Lanes (VELOCITY/PROB/NOTE/RATCHET/SHIFT/LOCK); inaktive Steps speichern den
  Wert in den Pattern-Bytes und nutzen ihn beim Aktivieren, Balken nur für aktive Steps.
  Details §C.
- **Presets/Bibliothek:** `PresetManager` + KLANG-`BrowserPopup`; Init Kit, 11 ELABS-Kits
  sowie die Factory-Banken LXR02 (85), LXR01 (29) und TR-Patches (9, Björn Fogelberg)
  eingebettet (= 134 Kits; 135 Choices inkl. Init Kit). Die User-Bänke `USER` (6),
  `HRTL DLC` (16) und `UNTZKITS` (19) sind
  **nicht eingebettet** und werden nicht automatisch exportiert: Sie existieren nur als
  normale XML-Presets in `Documents/SCHLAG/presets/<ordner>/` und erscheinen nur, wenn sie
  dort liegen. Root-Reihenfolge im Browser: Factory-Ordner `ELABS`, `LXR01`, `LXR02`,
  `TR-Patches`, Trennlinie, alle User-Ordner aus `Documents/SCHLAG/presets`, dann Root-Presets ohne
  Ordner (Init Kit zuletzt); kein synthetischer "User Presets"/"My Presets"-Wrapper.
  **10 Factory-Pattern-Sets**
  (7 importierte PatV03 + ELABS + ENTROPIA + INIT mit dem Init-Kit-Pattern; 78 nicht-leere Patterns in den importierten Sätzen,
  ELABS 6, ENTROPIA 1, INIT 1) sowie importierte/gespeicherte User-Pattern-Sets in
  `presets/.pattern_sets/<Name>/` (nur im SEQ-`LOAD`-Browser unter `Pattern Sets` →
  `Factory`/`User Patterns`); Preset → Pattern: `PresetManager::getPatternLocationsForPreset` liefert
  ALLE nicht-leeren Pattern-Slots passender Kits (kein Fallback auf leere; `getPatternLocation
  ForPreset` = `locations.front()`); eingebettet sind 134 Factory-Kit-Presets (11 ELABS +
  114 Factory: LXR02 85 + LXR01 29 + 9 TR-Patches ohne Pattern-Set): LXR02 Factory
  31×1, 11×mehrere, 43×keine; LXR01 Factory (SDCARDIMAGE) 28 ohne Pattern, nur `Electro`
  matcht per Name auf ELABS ELECTRO; ELABS 7×1 + 4×keine. Die Pattern-Sets nennen zusätzlich
  Kit-Namen der User-Bänke (HRTL DLC 16×1; UNTZKITS 16×1 + 3× Inkit-Platzhalter; USER
  6×keine), die nur matchen, wenn die passenden XMLs im User-Ordner liegen.
  SEQ-Seite hat einen `PRESET PATTERN`-Button (nur sichtbar bei >1 zugeordneten Patterns;
  `PatternPage::setPresetPatternChoices/clearPresetPatternChoices`, Text z. B.
  `FACTORY 3  P05  (1/3)`), Klick zyklisiert durch alle zugeordneten Patterns (lädt bei Bedarf
  das Projektset undo-fähig via `loadProjectPatterns`, `showPattern(slot)`, gewähltes Preset-Kit
  bleibt erhalten); `loadPresetAt` setzt/leert die Choices, `patternSetLoaded` leert sie ebenfalls.
  Pattern-Sets erscheinen nur im SEQ-`LOAD`-Browser (`Pattern Sets` → `Factory`/`User Patterns`),
  nicht im Preset-Dropdown; `LOAD`/`SAVE` (User-Pattern-Set unter `.pattern_sets/<Name>/`),
  Pattern-`COPY`/`PASTE`; Kit Follow nur aus dem Haupt-Preset-Dropdown (ON lädt zusätzlich das
  zugehörige Pattern, OFF lässt es stehen; Pattern-Laden im SEQ ändert nie das Kit). Import aus
  Settings (`IMPORT PRESET`/`IMPORT FOLDER`/`IMPORT LXR-01`); User-Sample-Wave-Fallback auf Sine
  (Import + `tools/gen_preset_data.py`, inkl. `FACTORY/Acid`). Details §C. Prev/Next,
  Save/Save As, Settings-Rescan, Kontextmenü (Show in Explorer / Delete) für User-Presets.
- **FX (Paket A, 21.12.2026):** Sends-Matrix auf der FX-Seite interaktiv (Klick/Drag mit
  Parameter-Gesten); 18 Send-Parameter `sendDelay1..6` / `sendRing1..6` / `sendVerb1..6`
  (0..127, Default 0) in der APVTS → `LXR_FX_SEND + bus*6 + voice`; tote Regler
  `fxVerbType` / `fxDriveBias` / `fxCompKnee` aus UI und APVTS entfernt; `preview/mockup_fx*.png`
  aktualisiert.
- **UI-Skalierung (21.12.2026; Geometrie 0.2.0-alpha: 740×776):** Plugin-Editor proportional
  skalierbar: Designgröße **740×776** (`kEditorH = 776`), Fenster 555×582 bis 1480×1552,
  festes Seitenverhältnis 740/776, Inhalt per `AffineTransform` skaliert und zentriert;
  Test `SCHLAGRender --resize`.
- **UI 0.2.0-alpha (22.12.2026):** AEG-Envelope-Grafik (Firmware-`slopeEg2`-Simulation,
  log-Zeitachse 1 ms–30 s, Repeat-Zyklen, Attack 0; Hi-Hat weiße Decay-Closed- + rote
  Decay-Open-Kurve), Filter-Frequenzgang-Grafik, SCOPE unter CLICK mit PRE/POST/LFO
  (PRE amp-EG-gated, POST Voice-Block, LFO live; VBlank-60fps-Pacing, Hintergrundkurven im
  LFO-Modus pausiert), MIDI Solo (roter Punkt, Kanal-1-Keyboard spielt gewählte Voice mit
  Pitch+Velocity, Voice-Tab rot), Hi-Hat wieder zweispaltig (HI-HAT-Karte OSC + ein AEG
  Attack/Dec CL/Slope/Dec OP, Dec OP rot; FILTER/MIX/VOICE MIXER in Spalte 3),
  Copy/Paste unter VOICE MIXER (Spalte 3). Test `SCHLAGRender --graphs`.
- **Engine-Härtung (F1, 21.12.2026):** Firmware-Review-Fixes aus Tack/OpenElixir/AnalogModels,
  u. a. TiltEq-DC-Clamp, `clockSync`-Division durch 0, Decay-EG-NaN bei Slope 127,
  Snare-/Compressor-Sättigung, Ringmod-Mono-Fix, MIDI-CC-Bounds (`[0x100]`), NRPN-Guard,
  Euklid-Guards und Länge 16 statt 0.
- **Morph + Voice-Copy (Paket B.1/B.2, 21.12.2026):** `morphKitA/B` mit 135 eingebetteten
  PresetManager-Choices (Init Kit + 134 Factory-Kits); echte Firmware-Interpolation `morphedEngineValue` (nur bei `morphOn` ON und
  `morph > 0`, exkl. Mod-Targets/161–166/215–220); Kit-A-Auswahl lädt das Preset;
  **Voice-Solo für Morph:** `morphVoice1..6` (DR1/DR2/DR3/SNR/CYM/HAT, Default alle ON) – in der
  MORPH-Karte als Schalter `Only for selected Voice` (Klick = Solo, Ctrl/Shift-Klick =
  hinzufügen/entfernen, Klick auf bereits allein aktive Voice = alle Stimmen); alle aus = alle
  Stimmen (effektive Maske `0 || 0x3f → 0x3f`), gilt für Morph, Würfel und Save Morph to Kit A.
  **`Save Morph to Kit A`** (ersetzt `SAVE MORPH AS NEW PRESET`): `schlag::bakeMorphIntoKitA`
  backt den aktuellen Morphstand (inkl. Voice-Auswahl) in die Kit-A/p-Parameter, setzt `morph=0`
  und `morphOn=0`, erzeugt KEIN neues User-Preset, Header-Presetname bleibt unverändert;
  `PresetManager::saveMorphPreset` bleibt für bestehende Tests erhalten. `I feel lucky`-Würfel:
  `src/model/RandomKit.h` (header-only, CLATTER-Archetyp-Rezepturen Kick/Tom/Perc/Snare/Clap/Hat/
  Cymbal × Machine/Electro/Acoustic/Industrial/Glitch/Dub, `kitgen.ts` portiert) mit Decay-/
  Volume-/Drive-/Resonanz-/FM-/Transient-Limits, `Velocity > Volume`, `morph=0`; respektiert
  `morphVoice1..6`; deaktiviert/abgedimmt solange `morphOn` OFF (plus Klick-Guard). KIT-A-Overlay
  im Selektor (UI-only, klickdurchlässig) zeigt `RANDOM` nach Wurf bzw. `Saved Morph Kit` nach
  Save; wird beim Laden/Wechsel von Kit A und beim Header-Presetload entfernt. Morph-Regler
  springt bei Würfelwurf, bei Kit-A-Laden (`parameterChanged("morphKitA")`) und bei `<`/`>` der
  Kit-Karten auf 0; nach `Save Morph to Kit A` schaltet die erste Regler-Bewegung `morphOn`
  wieder ON. Layout MORPH-Karte: Regler `(20,32,72,72)`, Würfel `(139,32,58,58)`, Caption
  `I FEEL LUCKY`, Voice-Schalter y=112 (Überschrift), Save-Button y=156.
  Copy/Paste Voice kopiert die 37/36 Parameter einer Voicegruppe (`src/model/VoiceGroups.h`)
  ordnungsgemäß in eine Voice gleichen Typs, APVTS + Undo-fähig
  (`copyVoice`/`pasteVoice`/`canPasteVoice`). Buttons zeigen `Copy Voice` / `Paste Voice`;
  der Erklärungstext darüber (`CopyHintComponent`) ist entfernt; Tooltip beider Buttons:
  `Works for same Voice Type.`
- **Multi-Out (B.6 erledigt, 21.12.2026):** Kein `ROUTING MODE`-Platzhalter mehr; Settings-Karte
  `OUTPUT ROUTING` mit 6 Zeilen `Voice 1..6 [Stereo | Ch3..Ch8]` (Parameter `voiceOut1..6`,
  Choices `Stereo`/`Ch3..Ch8`, Default Stereo, in `gui-state.json` persistent). VST3/CLAP:
  Hauptbus `Output` Stereo (Ch1/2, Default aktiv) + 6 optionale Mono-Busse `Drum 1`, `Drum 2`,
  `Drum 3`, `Snare`, `Cymbal`, `Hihat` (Ch3..Ch8, Default inaktiv, in Bitwig als Additional
  Outputs/Chains aktivierbar); `isBusesLayoutSupported` = Hauptbus Stereo + Aux Mono/disabled,
  kein 7.1-Bus (erster Versuch mit 8-Kanal-Bus bzw. 3 Stereo-Bussen verworfen). Engine:
  `mixer_decimateBlock` captured pro Voice den dezimierten Mono-Block nach
  `lxr_direct_block[6][64]`; `lxr_set_direct_mask`/`lxr_direct_mask` überspringt die
  Dry-Stereosumme der direkten Voices (ENTROPIA-Sends bleiben erhalten);
  `LxrEngine::setDirectMask/getDirectBlock`; `LxrResampler` jetzt 10 Kanäle (Out1 L/R, Out2 L/R,
  6 direkte Mono-Voices). `PluginProcessor::processBlock` nutzt
  `getBusBuffer(buffer,false,busIndex)` für Bus 0 (Stereo) und Busse 1..6 (Mono): Voice v auf
  eigenem Kanal wird mono auf Bus 1+v geschrieben und aus dem Stereomix genommen, aber nur wenn
  der Zielbus im Host aktiv ist; sonst fällt sie in den Stereomix zurück (kein Stille-Verlust).
  Hauptmix summiert weiter Out1+Out2. Alte per-Voice Output-Parameter `p215..p220` aus den
  Voice-MIX-Seiten entfernt; `PresetManager`/State normalisieren Legacy-Werte (inkl. Stereo 2)
  auf Stereo 1; `syncParameters` erzwingt `p215..p220=0`. Pan-Regler
  (`p94/95/96/99/100/101`) auf der Voice-MIX-Seite deaktiviert/ausgegraut (Alpha 0.35, Slider
  disabled), solange die Voice auf Ch3..Ch8 geroutet ist; bei Stereo wieder aktiv
  (`SchlagEditorComponent::updatePanEnabledState`, Update bei Seitenwechsel + 30-Hz-Timer).
  Settings-Toggles (Theme, C1–C4, White+Black|White only, Output Routing) sind schmaler und
  belegen nicht mehr die volle Sektionsbreite; Settings-Karten passen vollständig in die
  Seitenhöhe (MIDI INPUT über CREDITS, untere Ränder sichtbar).
- **Undo-Gruppierung (21.12.2026):** Würfel-Press = ein Undo-Schritt `"I feel lucky"` (vorher
  `apvts.copyState()`, dann `beginNewTransaction`, `randomizeVoices`, `copyState`; unveränderte
  Parameter werden nicht geschrieben). Morph-Regler-Drag = ein Undo-Schritt pro Drag
  (SliderAttachment/APVTS-UndoManager). Eigene Transaktionen + sofortiger Flush für `Morph On`,
  `Morph Voices`, `Select Kit A/B` und `Save Morph to Kit A` (`MorphPage.cpp`);
  `parameterChanged("morphKitA")` flusht Kit-Load + `morph=0` sofort; Preview bleibt UI-only
  ohne Undo.
- **Credits (21.12.2026):** Settings → CREDITS enthält `CLATTER - random kit archetype recipes
  for "I feel lucky" (GPL-3.0)` + `https://github.com/clickysteve/clatter`.
- **Header-Meter live (21.12.2026):** `PluginProcessor` veröffentlicht den Master-Ausgangs-Peak
  (nach Volume, 0,25 s Release) als `getOutputLevel()`; `HeaderMeter` (14×28, Radius 4) wird im
  30-Hz-Editor-Timer live angesteuert (Attack sofort, UI-Release 0,85/Tick); Mock-Modus behält den
  statischen Designpegel. Test: `--meter` prüft Header-Output (idle 0, atHit 0.2856, Release).
- **Master Sample Rate p114 (21.12.2026):** Header-Knopf `SMP RATE` minimal 1 statt 0
  (`SchlagParameters.cpp`: Range 1..127); 0 wird auf 1 geklemmt, Wert 1 links bleibt hörbar
  (Test `--seqedit`, Peak ~0.308). Alte Presets/States mit 0 landen auf 1.
- **MIDI-Settings (21.12.2026, Karte 22.12.2026 erweitert):** Settings-Karte `MIDI`:
  links `INPUT START NOTE` (`midiStartNote`: `C1 | C2 | C3 | C4` = MIDI 36/48/60/72),
  Hinweis `Channel 1 pads: DR1 DR2 DR3 SNR CYM HH CL HH OP`, `INPUT PAD LAYOUT`
  (`midiPadKeyLayout`: `White + Black | White only`, weiße Tasten-Offsets 0,2,4,5,7,9,11 für
  Voices 0–6; Kanäle 2–8 bleiben chromatisch pro Voice), Hinweis `White only: C D E F G A B`;
  rechts `MIDI OUTPUT` (`midiOut` OFF/ON, Default OFF, in `gui-state.json` persistent) – sendet
  Sequencer-Noten als Host-MIDI-Out (`producesMidi() == true`), beim Abschalten All Notes Off.
  Test: `--midiinput`.
- **Tests/Gates:** `SCHLAGTests` (5280 Checks, PatternModel inkl. `testUndoRedo`, 0 failed);
  `SCHLAGRender` Modi `--engine`, `--engines`, `--smoke`, `--seq`, `--seqedit`, `--state`, `--idle`, `--meter`,
  `--hihat`, `--presets`, `--presetbrowser`, `--audit-interaction`, `--fx`, `--resize`, `--morph`,
  `--morphdisplay`, `--voiceclip`, `--midiinput`, `--graphs`, `--skipbench`, `--multiinstance`,
  `--logo`, `--snapshot`, `--import-lxr01 <folder> [subfolder]`; `tools/run-checks.ps1` bündelt
  **25 Gates** (21 Headless-Modi/Idle-Szenarien inkl. `--engines` und `--audit-interaction`);
  Idle zusätzlich `--idle processor-fx-sends`. `--seqedit` prüft: Lock-Liste/Mapping, kitFollow
  (Default ON) / noteLock (Default OFF, NOTE-Lane-Edit setzt noteLock=0), Kit Follow nur aus dem
  Haupt-Dropdown (ON lädt Pattern, OFF lässt es stehen), Pattern-Laden im SEQ
  (`LOAD`/Pattern-Dropdown/Preset im LOAD-Browser) ändert das Kit nie, p114 Range/Clamp und
  Hörbarkeit bei 1, Detail-Felder-Roundtrip inkl. Param 128, Track-Länge (inkl. Doppelklick =
  Original-Länge), Pattern-Undo/Redo, Pattern-Set-Load Undo/Redo, COPY/PASTE eines Pattern-Slots
  inkl. Undo + deaktiviertem PASTE, LOAD/SAVE-Buttons + SAVE-Dialog, dynamische Spaltenbreite
  (32 vs. 64 Steps, Klick bei 32-Ansicht trifft Step 10, nach Länge 33 trifft gleiche X-Position
  Step 21), REC-Capture, Copy/Paste-Voice-Buttons + Tooltips, Detail-Lane-Malen auf inaktivem
  Step 1 (Drag 1..5, Wert ~44, ein Undo), Preset → Pattern (ELABS 6/ENTROPIA 1, Browser-Callback
  Preset 1 TEKKNO → ELABS Slot 0 p50=42, Preset 2 BOOM808 → Slot 1 ohne ELABS-Edit-Verlust,
  Preset 7 NTRPBT1 → ENTROPIA Slot 0, Badonka → 3 Patterns, Selector-Button `(1/3)` → Klick
  `(2/3)` FACTORY 4 Slot 2 → `(3/3)` FACTORY 5 Slot 13 → Wrap `(1/3)`, Undo/Redo stellt Projekt +
  Patterns wieder her), Live-Patternwechsel während laufender Sequenz (TEKKNO → BOOM808
  aktiviert Slot 1 nach einem Audio-Block, Brownie aktiviert Projekt 0 Slot 0 sofort,
  `requestPattern(5,true)` schaltet laufend sofort um); `--presets` erwartet 10 Projekte und
  prüft `saveUserPatternSet` (Roundtrip, Überschreiben, leere Ablehnung), LXR-01-Import/
  Idempotenz und User-Sample-Wave-Fallback (`Acid`: p2/p4/p21 = 0, keine Kit-Waves > 5).
  Stand 21.12.2026 sind diese bestehenden Modi grün (inkl. `--state` mit
  Kit-Map-Roundtrip); `SCHLAGRender` wird mit `SCHLAG_DISABLE_SAVED_UI_SETTINGS=1` gebaut,
  damit gespeicherte Settings in `gui-state.json` die Tests nicht beeinflussen. Zwei bestehende
  `SCHLAGTests`-Erwartungen für Roh-Dest 128 wurden auf korrekt 128 (statt 127) aktualisiert.
- **Live-Patternwechsel (21.12.2026):** `PatternModel::requestPattern(nr, immediate=false)` setzt
  ein Immediate-Flag (Bit 7 im `select`-Atomic); neuer `takeRequestWithMode(bool& immediate)`
  (`takeRequest()` bleibt kompatibel). Engine-Bridge `lxr_seq_set_pattern_immediate(nr)` /
  `LxrEngine::seqSetPatternImmediate`: `seq_setNextPattern(nr)` und bei laufendem Sequencer
  zusätzlich `seq_setPendingPatternActive()` → sofortiger Wechsel + Neustart bei Step 0 statt
  Warten auf Pattern-Ende. `PluginProcessor::syncSequencer` nutzt `takeRequestWithMode` und ruft
  entsprechend `seqSetPatternImmediate` oder `seqSetPattern`. Immediate genutzt von `PatternPage`
  Prev/Next, `showPattern` (Preset→Pattern, `PRESET PATTERN`-Selector),
  `PresetManager::loadProjectPatterns` (request 0) und State-Restore (`setStateInformation`
  activePattern) — Anzeige/Grid und abgespieltes Pattern stimmen auch beim Presetwechsel während
  laufender Wiedergabe überein. Test `--seqedit`: Live-Presetwechsel TEKKNO (ELABS Slot 0) →
  BOOM808 (Slot 1) aktiviert Slot 1 nach einem Audio-Block; Wechsel auf Brownie (Projekt 0 Slot 0)
  aktiviert Slot 0 sofort; `requestPattern(5,true)` schaltet laufend sofort um.
- **Snapshot-Policy (User-Entscheidung 21.12.2026):** Für die bestehenden, vom KLANG-Design
  abgeleiteten Seiten ist kein Pixel-Snapshot-Vergleich mehr nötig (`preview/mockup_settings*.png`
  und `preview/mockup_morph*.png` dürfen veraltet bleiben). Snapshots/`--snapshot` nur noch für
  neue/zukünftige UI-Bereiche (z. B. Sequencer) zur visuellen Kontrolle nutzen.
- **Verifikation (User-Entscheidung 22.12.2026):** Dedizierte Tests für Multi-Out, Dice/Selected
  Voices, Save Morph to Kit A, Settings-Persistenz und Pan-Dimmen sind als „im Stand so ok und
  abgenommen“ akzeptiert (= erledigt, keine zusätzlichen Tests); die bestehenden `SCHLAGRender`-Modi
  (u. a. `--morph`, `--morphdisplay`, `--state`, `--fx`, `--resize`, `--midiinput`, `--presets`,
  `--presetbrowser`, `--seqedit`, `--graphs`, `--multiinstance`) laufen grün; `tools/run-checks.ps1`
  bündelt 23 Gates; `--skipbench` ist ein diagnostischer SeqClock-Benchmark.
- **Save / Save As Dialoge + Description (22.12.2026):** KLANG-`polyui::PresetNameDialog`
  (`ui/PresetDialog.h` aus KLANG shared) in `SchlagEditorComponent` eingebunden
  (`showSavePresetDialog`) und ersetzt den nativen FileChooser. Save bei User-Preset: Dialog
  `Save Preset:` mit Preset-Key + Description-Feld, überschreibt bestehende XML per
  `PresetManager::saveUserPresetToFile`; Save As (oder Save bei eingebettetem Kit): Dialog
  `Save Preset as:` mit Folder-Auswahl (Root `Presets` + Unterordner unter
  `Documents/SCHLAG/presets`, New Folder), Name und Description. Validation wie KLANG
  (`validateName`, `validateFolderName`); Ordner werden beim Speichern angelegt.
  `PresetInfo` hat `folderKey` und `description`; `PresetManager` scannt User-Presets rekursiv
  (`RangedDirectoryIterator` recursive), speichert/lädt `description` als XML-Attribut am
  `<SCHLAGPRESET>`-Root, `saveUserPreset(name, apvts, description={}, folderKey={})` +
  `saveUserPresetToFile(file, name, apvts, description)`; `sanitizeFileStem` erlaubt jetzt auch
  `+` und `&`; Folder-Key-Sanitizing. Header-Preset-Browser: User-Presets unter `My Presets` nach
  `folderKey` gruppiert; `entry.description` gesetzt, `BrowserPopup::onEntryExplanation` liefert
  Preset-Description (Side-Card), `dimBehind=true`, `explanationSectionWidth=260`.
  Preset-Dropdown-Tooltip: `polyui::HoverExplanationTipController` (`ui/ExplanationTooltip.h`) im
  Editor; Anker `presetBox`, Provider liefert `currentPresetDescription` (Fallback
  `Load preset`), Breite bis Save-As-Button; wird bei Preset-Load, Kit-Follow-Sync, Rescan und Save
  aktualisiert. Tests: `--presets` prüft Description/Folder-Roundtrip, XML-Attribut,
  In-place-Description-Update, Ordner bleibt; `--seqedit` prüft Save-As öffnet PresetNameDialog,
  Name+Description-Felder, Accept schreibt XML, Save-Dialog zeigt gespeicherte Description und
  aktualisiert in place.
- **Host/State/Performance 0.2.0-alpha (22.12.2026):** Tail **8 s** (`kTailLengthSeconds`) und
  Latenz **1 Sample** (`setLatencySamples(1)`); globales Kit Follow läuft im Processor (auch
  headless/ohne Editor); Track-Mutes werden im State (`mutes`) gespeichert, Version/Payloads
  vor dem Anwenden validiert (unbekannte Version/fehlerhafte Base64 ignorieren); CLAP-Block-
  Split-Kompensation (`hostSplitOffsetBeats`); Threading-/Preset-Fixes; Performance:
  `applyKit`-Parameter-Pointer-Cache, Rescan-/User-Preset- und GuiState-Caches,
  `PatternModel`-Deque, Resampler-Ringpuffer (`kRingSize = 4096`), `SeqClock`-
  Mikrooptimierung, UI-Caches (Kurven-/Meter-Pfade). Bewusst offen/akzeptiert (Audit):
  `SeqClock`-Shuffle/Large-Locate-Skip (`--skipbench`), `fxSetMode`-Memset, `SafetyStage`,
  MIDI-Note-Off, CLAP-Bus-Wrapper.
- **Mehrinstanz-Isolation (E.1 erledigt, 22.12.2026):** Engine nicht mehr STATIC-Lib, sondern
  `lxr_engine.dll` (`add_library(lxr_engine_dll SHARED ${SCHLAG_ENGINE_OBJS} engine/lxr_dll_anchor.c)`,
  `WINDOWS_EXPORT_ALL_SYMBOLS TRUE`; `engine/lxr_dll_anchor.c` liefert MSVC-CRT/DLL-Startup).
  `tools/embed_binary.py` erzeugt `LxrEngineDllData.cpp` (Byte-Array) im Build; CMake-Custom-Command
  embeddet die DLL in `SCHLAG` und `SCHLAGRender` (nicht Mockup) → kein separater DLL-Deploy nötig
  (`build/engine_dll/Release/lxr_engine.dll` ~254 KB). `LxrEngine` lädt pro Instanz eine private
  DLL-Kopie (wie `LXR-02/src/engine.rs`): embedded bytes nach
  `%TEMP%/SCHLAG/engines/lxr_engine_<pid>_<counter>.dll`, `LoadLibraryW`, alle Bridge-Funktionen
  per `GetProcAddress`, Destruktor `FreeLibrary` + Datei löschen, alte Kopien >24h werden
  aufgeräumt. Konstruktor/Destruktor neu, `Impl`-Pimpl, `initKitValue` entfernt (unbenutzt).
  Neuer Testmodus `SCHLAGRender --multiinstance`: zwei LxrEngine gleichzeitig (A spielt, B exakt
  still; Parameteränderung isoliert) und zwei SchlagAudioProcessor gleichzeitig (A spielt, B
  still); Temp-Kopien werden nach Destruktion entfernt. `--engine`, `--smoke`, `--seq` etc. liefern
  identische Werte; alle Tests grün.
- **Landing Page (22.12.2026):** `docs/index.html` neu (analog KLANG `docs/index.html`, gleiche
  Mid-Dark-Optik/Sections Header/Hero/Screenshot mit Theme-Switch/Features/Download & Install/Docs/
  Footer) mit SCHLAG-Inhalten (Version 0.2.0-alpha, Windows x64, VST3+CLAP+Standalone, 6 Voices/LXR-Firmware,
  7×64 Sequencer, 135 eingebettete Kits (Init + 134 Factory), 10 Pattern-Sets, Morph/I feel lucky, FX-Sends/Drive/Compressor/Multi-Out, KLANG-UI,
  Multi-Instanz); Screenshots `docs/screenshot-dark.png`, `docs/screenshot-middark.png`,
  `docs/screenshot-cream.png` (aus SCHLAGMockup Drum-1-Snapshot); `docs/.nojekyll`; Inline-Burst-SVG
  (28-Punkt-Polygon + Richtungs-Echo aus SchlagLogo) in Brand/H1/Favicon; Theme-Switch-JS Dark/Mid-Dark/Cream; Links
  auf GitHub `studioBischof/SCHLAG` (README/Releases/Architecture/Handoff/Roadmap,
  engine/firmware/LICENSE+NOTICE.md). Repo wird auf `https://github.com/studioBischof/SCHLAG`
  gepusht (erster Push).
- **Lizenz & Landing Page (22.12.2026):** Landingpage-Hero: Zeile
  `Free and open source · AGPL-3.0 · Presets and themes included` (`.license-note`) unter den
  Download-Buttons, alte Engine-Notiz-Zeile darunter entfernt; Specs-Tabelle
  `AGPL-3.0 (LXR-02 engine: GPL-3.0)`, Footer auf AGPL-3.0, Footer-Link `License` → Root-`LICENSE`,
  neuer Link `Notices` → `NOTICE.md`. Root-`LICENSE` (AGPL-3.0) und `NOTICE.md` angelegt (Engine
  GPL-3.0-only + Erica-Terms, JUCE/KLANG-UI-Kit AGPL-3.0, clap-juce-extensions MIT, CLATTER
  GPL-3.0, ELABS/ENTROPIA-Credits); `CREDITS` im Settings-Tab zweispaltig mit Lizenzspalte
  (HANDOFF §8).
- **User-Entscheidungen (22.12.2026):** Verifikationspunkt 2 (dedizierte Tests für Multi-Out/Dice/
  Save/Persistenz/Pan-Dimmen) ist als „im Stand so ok und abgenommen“ akzeptiert — keine
  zusätzlichen Tests nötig. C.7 (Song/PERF/Copy-Clear/Maestro/großer Browser) kommt evtl. später =
  zurückgestellt/optional, nicht aktuell priorisiert. Übrige Optionen (B.3 MixerCurveOverlay,
  B.4 Meter-Position, D Preset-Kuration/Verwaltung/Live-Import, E.2 Release-Paketierung/pluginval/
  Manual, FIRMWARE-IDEAS F2–F7) bleiben als optionale/spätere Punkte gemerkt.
- **Audit-Punkte bewusst offen/akzeptiert (22.12.2026):** `SeqClock`-Shuffle und
  Large-Locate-Skip (O(steps)-Fast-Forward, `--skipbench`), `fxSetMode`-Memset, `SafetyStage`,
  MIDI-Note-Off-Behandlung, CLAP-Bus-Wrapper — nicht geändert, Verhalten/Doku bleibt wie
  auditiert.
- **Deploy:** VST3/CLAP werden nach jedem Build automatisch per POST_BUILD über
  `../KLANG/cmake/deploy-vst3.ps1` nach `../VST3/SCHLAG.vst3` und `../CLAP/SCHLAG.clap`
  kopiert (Lock-Handling über `.old`); CLAP-Build in `build-clap` mit `-DSCHLAG_CLAP=ON`.

Verifikationskommandos (immer über die echten CMake-Targets):
```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
cd C:\Users\bjoern\Documents\OpenCode\SCHLAG
& $cmake --build build --config Release --target SCHLAGRender -- /m:4
& $cmake --build build --config Release --target SCHLAGMockup -- /m:4
& $cmake --build build --config Release --target SCHLAG_VST3 -- /m:4
& $cmake --build build --config Release --target SCHLAG_Standalone -- /m:4
& $cmake --build build-clap --config Release --target SCHLAG_CLAP -- /m:4
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --presets
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --presetbrowser
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --meter
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --hihat
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --fx
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --resize
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --morph
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --morphdisplay
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --voiceclip
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --state
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --smoke - 36
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --idle processor
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --idle processor-fx-sends
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --seq - 120
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --seqedit
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --multiinstance
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --snapshot <temp>\mockup
powershell -File tools\compare_snapshots.ps1 -RefDir preview -RefPrefix mockup -TestPrefix <temp>\mockup
.\build\SCHLAGTests_artefacts\Release\SCHLAGTests.exe
```

---

## A. FX-Seite (erledigt 21.12.2026; Master-Filter/Delay-Sync ergänzt 23.12.2026)

1. **Sends-Matrix interaktiv + 18 Sends in die APVTS — erledigt**
   - Engine-IDs `LXR_FX_SEND + bus*6 + voice` = 0–17 (3 Busse Delay/Ring/Reverb × 6 Voices);
     Werte 0..1 floats (`engine.fxSet(id, v)`), UI 0..127.
   - Parameter `sendDelay1..6`, `sendRing1..6`, `sendVerb1..6` (0..127, Default 0) in
     `SchlagParameters.cpp`; Mapping im `PluginProcessor.cpp` (`fxPtrs`, raw/127); Matrix in
     `src/ui/FxPage.cpp` (`SendMatrixComponent`, Klick/Drag mit Parameter-Gesten,
     `ParameterAttachment`s für Preset-/State-Updates).
   - Test: `SCHLAGRender --fx` (18 Params, Default 0; Note 38 mit `sendDelay3=127` → Tail
     0.150657 vs. 0 ohne Send; UI-Klick setzt `sendDelay1=95`), `--idle processor-fx-sends`
     bleibt 0, `--state` prüft zusätzlich `sendDelay1`/`sendVerb6` (0 Mismatches).
2. **Tote/Platzhalter-FX-Regler — erledigt (User-Entscheidung: entfernen)**
   - `fxVerbType`, `fxDriveBias`, `fxCompKnee` aus UI und APVTS entfernt; Reverb-Karte mit zwei
     Reglerreihen (y=54/122), Drive/Compressor je zwei zentrierte Regler in Reihe 2.
   - Test: `--fx` prüft `getParameter(...) == nullptr` für alle drei; Snapshots 30/30.
3. **Master-Filter — erledigt 23.12.2026:** `fxFilter`/`fxFilterReso` (`LXR_FX_FILTER`/
   `LXR_FX_FILTER_RESO`, Default 64/0); Header-Knopf `FILTER` zwischen `SMP RATE` und `MASTER`
   (ersetzt den Morph-Regler), FX-Detailkarte `FILTER` oben in `MASTER INSERTS` (Engine-Kette
   Filter → Drive → Compressor). Test `--fx`: Parameter-/State-Roundtrip, Header-/FX-Knöpfe,
   Nutzlast ändert Klang; `--state` prüft `fxFilter`/`fxFilterReso`.
4. **Delay-/Ring-/Voice-LFO Sync-Toggle + Beats — erledigt 23.12.2026:** Delay
   `fxDelaySync` (OFF + 10 Bar-Anteile 1/32..1/2, `LXR_FX_DELAY_SYNC`, `Delay.c` Sync-Pfad mit
   Host-BPM, Ping-Pong-Clamp; Range im Sync deaktiviert/gedimmt), Ring-LFO `fxRingLfoSync` und
   Voice-LFO `p179..p184` als Off/On-Toggle mit `Beats`-Divisionen (vorher LFO Rate).
   Test `--fx`: Delay-Echo landet bei 1/8 bei 0,25 s und bei 1/4 bei 0,50 s (120 BPM), UI-Toggles
   tauschen Time/LFO Rate ↔ Beats und zurück. `--seqedit` erwartet jetzt `BEATS`.

## B. Morph & Voice-Funktionen (B.1/B.2/B.5/B.6 erledigt 21.12.2026; offen B.3/B.4)

1. **Morph-Seite — erledigt**
   - `morphKitA/B` sind `AudioParameterChoice` mit 135 eingebetteten Factory-Namen
     (`morphPresetNames()`: Init Kit + `kKitName[0..133]`, Reihenfolge = `PresetManager::getPresets()`).
   - `src/model/Morph.h`: `morphValue` (exakte Firmware-Formel `a + (b-a)*x/256` mit `frac<0x7f`),
     `morphAmount255`, `embeddedPresetKitData`, `morphsParam` (ohne Mod-Targets, 161–166, 215–220),
     `morphedEngineValue`; `PluginProcessor::syncParameters` wendet Morph nur bei `morphOn` ON und
     `morph > 0` an, sonst exakt Basiswerte. Kit-A-Wechsel lädt das Preset (Listener mit
     `loadingState`-Schutz beim State-Restore).
   - **RANDOM-Auswahl:** `morphVoice1..6` (Choices OFF/ON, Default OFF), einzelne
     OFF/ON-Buttons `DR1/DR2/DR3/SNR/CYM/HAT` in der `RANDOM`-Karte (vormals MORPH),
     kein Solo/Ctrl/Shift-Toggle mehr; Click/Drag über die Reihe malt denselben Zielzustand
     (an/aus) über alle überstrichenen Buttons; gelten ausschließlich für den `I feel lucky`-Würfel
     (alle aus = keine Voice wird gewürfelt) und filtern Morph/`Save Morph to Kit A` nicht.
   - **Per-Voice-Morph + Master (23.12.2026):** Karte `VOICE MORPH` (volle Breite) mit
     Master-Regler links (rotes Label `Master`, `morph`, Default 0) und sechs Voice-Reglern
     `voiceMorph1..6` (0..100 %, Default 0). Master bewegt alle sechs Voice-Mengen gemeinsam
     0→100; individuelle Voices können danach abweichen oder bei Master 0 allein gemorpht
     werden. Alle Voice-Morphs zielen immer auf die gewählte embedded `KIT B`; frühere
     `KIT B`/`PRESET`-Buttons über den Voice-Reglern sind entfernt. `saveMorphPreset`/
     `bakeMorphIntoKitA` backen Master + Voice-Mengen und setzen `morph=0`,
     `voiceMorph1..6=0`, `morphOn=0`. `Save Morph to Kit A` sitzt unter dem Master.
   - **`I feel lucky`-Würfel + KIT-A-Overlay:** `src/model/RandomKit.h` (header-only; CLATTER-
     Archetyp-Rezepte, Limits, `Velocity > Volume`, `morph=0`) randomisiert nur die ausgewählten
     Voices (alle OFF = alle Voices). Würfel ist deaktiviert/abgedimmt, solange `morphOn` OFF ist
     (zusätzlich Klick-Guard). KIT-A-Overlay im Morph-Selektor (UI-only, klickdurchlässig) zeigt
     `RANDOM` nach Würfelwurf bzw. `Saved Morph Kit` nach Save; wird beim Laden/Wechsel von Kit A
     und beim Header-Presetload entfernt.
   - **`Save Morph to Kit A`** (Button unter dem Master in der `VOICE MORPH`-Karte; ersetzt
     `SAVE MORPH AS NEW PRESET`): `schlag::bakeMorphIntoKitA` backt den aktuellen Morphstand
     (Master + `voiceMorph1..6`, Ziel `KIT B`) in die Kit-A/p-Parameter, setzt `morph=0`,
     `voiceMorph1..6=0` und `morphOn=0`; erzeugt KEIN neues User-Preset, der
     Header-Presetname bleibt unverändert. `PresetManager::saveMorphPreset` bleibt für bestehende
     Tests erhalten. Morph-Regler springt bei Würfelwurf, beim Laden eines neuen Kit-A-Presets
     (`parameterChanged("morphKitA")`) und beim Klick auf `>`/`<` der Kit-Karten auf 0; nach
     `Save Morph to Kit A` schaltet die erste Bewegung des Morph-Reglers `morphOn` wieder ON.
   - **Undo-Gruppierung:** Würfel-Press = ein Undo-Schritt `"I feel lucky"` (vorher
     `copyState()`, dann `beginNewTransaction`, `randomizeVoices`, `copyState`; unveränderte
     Parameter werden nicht geschrieben); Morph-Regler-Drag = ein Undo-Schritt pro Drag; eigene
     Transaktionen + sofortiger Flush für `Morph On`, `Morph Voices`, `Select Kit A/B` und
     `Save Morph to Kit A`; `parameterChanged("morphKitA")` flusht Kit-Load + `morph=0` sofort;
     Preview bleibt UI-only ohne Undo.
   - Test: `SCHLAGRender --morph` (135 Choices, Defaults 0/1; Render morph=0 rms 0.0807 vs.
     morph=100 rms 0.1164, diffRms 0.1305; morphOn OFF identisch zu 0; Save/Roundtrip + morph=0;
     Kit-A-Load; State-Restore ohne Reload; Voice-Solo: nur DR1 → Drum1 diffRms 0.1305, Snare
     identisch; alle aus = wie alle an; Save nur DR1 lässt Drum2 unverändert),
     `--morphdisplay` (Voice-Page-Preview ohne APVTS-Basisänderung). Dedizierte Tests für
     Würfel/Selected Voices/Save Morph to Kit A fehlen noch (s. Offene Verifikation).
2. **Copy/Paste Voice — erledigt**
   - `src/model/VoiceGroups.h` mit den 6 LXR-Parametergruppen (37/37/37/36/37/37) und
     `voiceKind` (Drums 0–2 gemeinsam, Snare, Cymbal, Hihat je eigener Typ).
   - `SchlagController`: `copyVoice` / `canPasteVoice` / `pasteVoice`; Processor puffert
     normalisierte APVTS-Werte der Quellgruppe, prüft Typgleichheit, schreibt per Gesten in die
     Zielgruppe und nutzt `undoManager.beginNewTransaction("Paste Voice")` + `copyState()`-Flush
     (sofortiges Undo). Copy/Paste-Buttons in `SchlagEditorComponent` verbunden; Paste-Button
     disabled/gedimmt, wenn nicht passbar; Mock-Modus unverändert.
   - Test: `SCHLAGRender --voiceclip` (Gruppenlängen, Kind-Regeln, Refuse bei Snare, Paste Drum1→2
     maxDelta 0, Undo maxDelta 0).
3. **MixerCurveOverlay:** zieht Volume-Fader, malt aber noch keine Pegelkurve (kein `paint`);
   optional Kurvengefühl wie KLANG-Step-Lanes ergänzen.
4. **Levelmeter-Position:** Meter-Hook (`mixer_decimateBlock` → `lxr_meter_peak`) misst vor
   Volume/Fader; optional auf Post-Volume umstellen (Anzeige = hörbarer Pegel). Tab-Highlight
   nutzt dieselben Pegel.
5. **Header-Meter — erledigt (21.12.2026):** live an den Master-Ausgangspegel gekoppelt
   (`PluginProcessor::getOutputLevel()` nach Volume mit 0,25 s Release; Editor-Timer 30 Hz,
   UI-Release 0,85/Tick). Optik an KLANG angepasst: 14×28 px, Radius 4, geclippter Fill
   (`preview/` aktualisiert). Test in `--meter` enthalten.
6. **Settings / Output Routing (Multi-Out) — erledigt (21.12.2026, B.6):** Settings-Karte
   `OUTPUT ROUTING` mit 6 Zeilen `Voice 1..6 [Stereo | Ch3..Ch8]` (Parameter `voiceOut1..6`,
   Default Stereo, persistent in `gui-state.json`); kein `ROUTING MODE`-Platzhalter mehr.
   VST3/CLAP: Hauptbus `Output` Stereo + 6 optionale Mono-Busse `Drum 1`, `Drum 2`, `Drum 3`,
   `Snare`, `Cymbal`, `Hihat` (Ch3..Ch8, Default inaktiv; `isBusesLayoutSupported` akzeptiert
   Hauptbus Stereo + Aux Mono/disabled, kein 7.1-Bus). Engine: `lxr_direct_block[6][64]`,
   `lxr_set_direct_mask`/`lxr_direct_mask`, `LxrResampler` 10 Kanäle; `processBlock` schreibt
   Voice v mono auf Bus 1+v und nimmt sie aus dem Stereomix, nur wenn der Zielbus im Host aktiv
   ist (sonst Stereo-Fallback). Legacy `p215..p220` aus Voice-MIX entfernt, auf Stereo 1
   normalisiert und in `syncParameters` =0 gehalten; Pan-Regler der betroffenen Voice
   deaktiviert/ausgegraut (Alpha 0.35, Slider disabled). Details siehe Kurzstatus. Dedizierte
   Tests für Multi-Out/Pan-Dimmen fehlen noch (s. Offene Verifikation).

## C. Sequencer-Vollausbau (C.1–C.6 erledigt 21.12.2026; offen nur C.7)

1. **Detail-Lanes editierbar — erledigt (C.1):** `PatternPage::setDetailAt` (Drag in
   `src/ui/SeqPage.cpp`) schreibt VELOCITY, PROB (0..100), NOTE (0..127), RATCHET/Flam (0..5),
   SHIFT (−7..+7) und LOCK 1/2 (Wert 0..127) über `schlag::getStep/setStep` (`StepData::dest/value`).
   Lock-Ziele: neue generierte Datei `src/model/LockTargets.h` (221 Einträge inkl. OFF aus
   Firmware `modTargets` in `engine/firmware/Core/Src/menu/Cc2Text.c`; Mapping Choice →
   Firmware-Paramnummer); Ziel-Param 128 (CC2) in `PatternModel.cpp` `destFromSeq` korrekt
   gefixt; `lock1Dest`/`lock2Dest` nutzen die volle Liste statt Mock-Auswahl.
   **Detail-Lane-Malen (21.12.2026):** Drag im Detail-Fenster startet überall in der Lane, auch
   auf inaktiven Steps (nicht mehr nur auf `isOn`-Steps), solange Step-Spalte < Track-Länge.
   Alle überstrichenen Step-Spalten (auch per Interpolation zwischen letzter und aktueller Spalte
   bei schnellem Maus-Drag) werden mit dem aktuellen Y-Wert bemalt; ein Undo-Schritt pro Geste;
   gilt für alle Detail-Lanes. Inaktive Steps speichern den Wert in den Pattern-Bytes und nutzen
   ihn später beim Aktivieren; Balken nur für aktive Steps. Test in `--seqedit`: Start auf
   inaktivem Step 1, Drag über 1..5 (aktiv 2/4), alle erhalten ~44, ein Undo stellt 127 her.
   Detail-Tab-Tooltips für alle Lanes (bes. SHIFT: negativ = früher in den vorherigen Step hinein,
   positiv = später innerhalb des Steps, bis ±7/8 Step, 3 Ticks pro Stufe bei 24 Ticks/Step,
   96 PPQ; Firmware `getShiftValue`/`seq_getShiftFlamPattern`).
2. **Track-Length editierbar — erledigt (C.2):** Drag auf der Length-Box (1..64, 2 px pro Step),
   `schlag::setTrackLength`, markDirty, ein Undo-Schritt pro Drag. Doppelklick auf die
   Length-Box (`getNumberOfClicks() >= 2`) setzt auf die Original-Länge des geladenen
   Preset-Patterns zurück (`PresetManager::getProjectTrackLength(project, slot, track)`, 16 bei
   Custom), ein Undo-Schritt (Test `--seqedit`).
3. **Pattern-Undo/Redo — erledigt (C.3):** `PatternModel::beginEdit/beginEditAll/undo/redo/
   canUndo/canRedo/clearHistory`, Historie (max. 32) mit `PatternBytes`-Kopien, inkl. kompletter
   64-Slot-Snapshots + Kit-Map. Die SEQ-Buttons UNDO/REDO sind entfernt (Layout `DUPLICATE x2 /
   HALVE /2 / PLAY / REC`); Header-Undo/Redo (`<`/`>`) ruft auf Page 2
   `PatternPage::undoEdit()/redoEdit()` (Pattern-Historie), sonst `controller->undo()/redo()`
   (APVTS). Pattern-Aktionen (duplicate/halve/reset) und Drags erzeugen je einen Undo-Schritt;
   `clearHistory` bei State-Restore.
4. **Pattern-Set-Laden absichern — erledigt (C.4):** `PresetManager::loadProjectPatterns` ruft
   `beginEditAll()` vor dem Überschreiben aller 64 Slots; Undo/Redo stellt Patterns + Kit-Map
   wieder her.
5. **Playhead/Pattern-Anzeige — erledigt (C.5):** PatternPage-Timer läuft in Plugin-Mode
   dauerhaft mit 24 Hz (startTimerHz im Konstruktor, kein stopTimer mehr bei !playing);
   `playing` aus `controller->isTransportPlaying() || model->isRunning()`; Playhead aus
   `model->stepIndex(selectedTrack)`; `cached` wird pro Tick refresht (REC-Noten sichtbar).
   Pattern-Label zeigt das aktive Pattern und bei ausstehendem Wechsel `PATTERN 01>02`
   (active>pending; horizontaler Shrink `setMinimumHorizontalScale(0.68)`). Host-Transportstart
   wird dadurch ohne UI-PLAY erkannt. REC über `--seqedit` getestet (MIDI-Note während Aufnahme
   landet im Pattern).
6. **Kit-Follow + Note Lock — erledigt (C.6):** neue APVTS-Choices `kitFollow` (OFF/ON, Default
   ON) und `noteLock` (OFF/ON, Default **OFF** seit UI-/Seq-Fix 21.12.2026), als Segmentpaare
   OFF|ON im unteren freien Bereich der SEQ-Seite (Captions `KIT FOLLOW`, `NOTE LOCK`, Tooltips
   inkl. Abschalter). `KIT FOLLOW` bleibt Default ON; Kit-Follow-Sync (`PatternPage::
   maybeFollowKit`) lädt das Kit per Preset-Index und ruft `onPresetLoaded(index)`;
   `SchlagEditorComponent` setzt darauf `currentPresetIndex` und `presetBox` (Header-Presetname
   folgt dem per Pattern geladenen Kit, z. B. Brownie bei Pattern-Set-Load Projekt 0) und leert
   das Morph-Overlay. NOTE-Wert → Pitch: `noteLock` Default OFF, damit die Step-Note hörbar den
   Pitch steuert; Editieren der NOTE-Lane setzt `noteLock` automatisch auf OFF (`lockNotes`/NOTE
   LOCK ON bleibt Option, um Kit-Pitch zu erzwingen; alte Patterns klingen entsprechend).
   `PresetManager::loadProjectPatterns` mappt `kProjectKitNames` auf Preset-Indizes
   (`findPresetIndexByName`, case-insensitiv) in `PatternModel::kitPresets`;
   `PresetManager::loadPatternKit(patternNr, model, apvts)` lädt das gemappte Kit. PatternPage-
   Timer lädt bei aktivem Wechsel das Kit (bei aktivem `kitFollow`); `patternSetLoaded()` lädt
   das Slot-0-Kit sofort und setzt `patternIndex=0`. `noteLock` ON: `PluginProcessor::
   syncSequencer` sendet eine Kopie mit `schlag::lockNotes` (alle Step-Notes 60) an die Engine;
   Änderung von `noteLock` markiert alle Patterns dirty. Kit-Map wird im Host-State als
   `<PATTERN_KITS>` (64 kommaseparierte Indizes) gespeichert/geladen.
   Weitere UI-Fixes: dynamische Spaltenbreite (`visibleSteps()` 32/64), Track-Length-
   Doppelklick, REC-Button mit rotem Punkt (`setRedDotWhenActive(true)` wie LATCH), HALVE /2
   zeichnet nur Steps innerhalb der Track-Länge als aktiv (`on = inside && isOn`, Daten
   unverändert).
7. **Live-Patternwechsel (21.12.2026):** `PatternModel::requestPattern(nr, immediate=false)`
   (Immediate = Bit 7 im `select`-Atomic), `takeRequestWithMode(bool& immediate)`;
   `lxr_seq_set_pattern_immediate`/`LxrEngine::seqSetPatternImmediate` (`seq_setNextPattern` +
   bei laufendem Sequencer `seq_setPendingPatternActive` → sofortiger Wechsel, Neustart bei
   Step 0); `syncSequencer` wählt Immediate/Normal. Genutzt von `PatternPage` Prev/Next,
   `showPattern`, `loadProjectPatterns` (request 0) und `setStateInformation` (activePattern);
   Test `--seqedit`: TEKKNO→BOOM808 aktiviert Slot 1 nach einem Audio-Block, Brownie aktiviert
   Projekt 0 Slot 0 sofort, `requestPattern(5,true)` schaltet laufend sofort um.
8. **Automatische Preset-Patterns (Preset → Pattern, 21.12.2026):**
   - `tools/gen_preset_data.py` erzeugt zusätzlich `presets/elabs_patterns.bin` (2 Projekte:
     ELABS mit 6 Patterns/Kits TEKKNO, BOOM808, ELECTRO, LOFIDUST, INDUSTRL, MINIMAL; ENTROPIA
     mit 1 Pattern/Kit NTRPBT1) aus `../LXR-02/kits/lxr_projects.bin`; `src/PatternLibraryData.h`
     hat `kImportedProjectCount=7`, `kElabsProjectStart=7`, `kProjectCount=9`; CMake
     `SchlagPatterns` embeddet beide Bins (`patterns_bin`, `elabs_patterns_bin`). Der
     Pattern-Sets-Browser listet 9 Einträge (7 importierte + ELABS + ENTROPIA).
   - `PresetManager::getPatternLocationsForPreset(index)` liefert ALLE nicht-leeren Pattern-Slots,
     deren Kit-Name (über `kProjectKitNames`, case-insensitiv) zum Preset passt — kein Fallback
     auf leere mehr; `getPatternLocationForPreset(index)` ist nur noch `locations.front()` (bzw.
     keine Location bei leerer Liste). ELABS-Kits TEKKNO..MINIMAL → ELABS Slots 0..5, NTRPBT1 →
     ENTROPIA Slot 0; CHAPA/CONCRETO/FERRUGEM/MADRUGA haben kein Pattern. Library-Kits mit
     passendem Kit-Namen werden ebenfalls gemappt (auch mehrfach).
     **Statistik/Mehrfach-Presets:** eingebettet sind 134 Factory-Kit-Presets (11 ELABS + 114
     Library: LXR02 85 + LXR01 29 + 9 TR-Patches): LXR02 Factory 31×1, 11×mehrere, 43×keine; LXR01 Factory
     (SDCARDIMAGE) 28 ohne Pattern, nur `Electro` matcht per Name auf ELABS ELECTRO; ELABS
     7×1 + 4×keine. Die Pattern-Sets nennen zusätzlich Kit-Namen der User-Bänke (HRTL DLC 16×1;
     UNTZKITS 16×1 + 3× Inkit-Platzhalter; USER 6×keine), die nur matchen, wenn die
     passenden XMLs im User-Ordner liegen.
   - `SchlagEditorComponent::loadPresetAt()` (Header-Dropdown/Browser und `<`/`>`-Step) lädt bei
     Preset mit Pattern automatisch das zugehörige Projektset (falls `loadedProject()` abweicht;
     `loadProjectPatterns` setzt `loadedProject`, `beginEditAll` = undo-fähig inkl. `loadedProject`
     in der Historie) und zeigt den Slot via `PatternPage::showPattern(slot,
     suppressKitFollow=true)`. Innerhalb desselben Projekts (z. B. TEKKNO→BOOM808) wird nur der
     Slot gewechselt, Bearbeitungen bleiben erhalten; Kit-Follow wird für diesen einen
     Slot-Wechsel unterdrückt, damit das gewählte Preset nicht überschrieben wird.
     `loadPresetAt` setzt die Preset-Pattern-Choices bei jedem Preset-Laden bzw. leert sie, wenn
     keins vorliegt; `patternSetLoaded` leert sie ebenfalls.
   - **SEQ-Button `PRESET PATTERN` (21.12.2026):** nur sichtbar bei >1 zugeordneten Patterns;
     `PatternPage::setPresetPatternChoices/clearPresetPatternChoices`, Text z. B.
     `FACTORY 3  P05  (1/3)`. Klick zyklisiert durch alle zugeordneten Patterns: lädt bei Bedarf
     das jeweilige Projektset (undo-fähig via `loadProjectPatterns`) und zeigt den Slot mit
     `showPattern(slot, suppressKitFollow=true)`; das gewählte Preset-Kit bleibt erhalten.
   - `PatternModel` speichert `loadedProjectIndex` (Reset -1 bei State-Restore) und in
     `HistoryEntry`; `PatternPage::showPattern` setzt `patternIndex`, `requestPattern`, `cached`,
     Label.
   - Tests `--seqedit`: 10 Projekte/ELABS 6/ENTROPIA 1/INIT 1; Browser-Callback mit Preset 1 (TEKKNO)
     lädt ELABS Slot 0 (p50=42), Preset 2 (BOOM808) wechselt auf Slot 1 ohne ELABS-Pattern-0-Edit
     zu verlieren, Preset 7 (NTRPBT1) lädt ENTROPIA Slot 0; Badonka mappt auf 3 Patterns,
     Browser-Callback lädt Preset → FACTORY 3 Slot 4, Selector-Button `(1/3)` → Klick `(2/3)`
     FACTORY 4 Slot 2 → `(3/3)` FACTORY 5 Slot 13 → Wrap `(1/3)`; Undo/Redo stellt Projekt +
     Patterns wieder her. `--presets` erwartet jetzt 10 Projekte; `SCHLAGTests` (5280 Checks) und
     alle bestehenden `SCHLAGRender`-Modi grün.
9. **HANDOFF §10 — offen (C.7):** Song-Modus, PERF-Seite (Euclidean/Shuffle-UI),
   Copy/Clear-Seite, Maestro (Variationen/Fills/Moves), großer Pattern-/Projekt-Browser.

Tests Paket C: neuer `SCHLAGRender --seqedit` (Lock-Liste/Mapping, kitFollow Default ON /
noteLock Default OFF inkl. NOTE-Lane-Edit → Note ~114 und noteLock=0, p114 Range/Clamp,
Detail-Felder-Roundtrip inkl. Param 128, Track-Länge inkl. Doppelklick auf Original-Länge,
dynamische Spaltenbreite 32/64 (Step 10 ↔ nach Länge 33 Step 21), Pattern-Undo/Redo,
Pattern-Set-Load Undo/Redo, Kit-Mapping/-Follow inkl. Kit-Follow-Sync Header-Presetname
(Brownie), REC-Capture, p114=1 hörbar, Copy/Paste-Buttons + Tooltips, Detail-Lane-Malen auf
inaktivem Step, Preset → Pattern inkl. 10 Projekte/ELABS/ENTROPIA/INIT, Badonka → 3 Patterns +
`PRESET PATTERN`-Zyklus `(1/3)→(2/3)→(3/3)→(1/3)`, Undo/Redo, Live-Patternwechsel während
laufender Sequenz: TEKKNO → BOOM808 aktiviert Slot 1 nach einem Audio-Block, Brownie aktiviert
Projekt 0 Slot 0 sofort, `requestPattern(5,true)` schaltet laufend sofort um); `SCHLAGTests` um `testUndoRedo`
erweitert (5280 Checks, 0 failed); bestehende `SCHLAGRender`-Modi inkl. `--state` mit
Kit-Map-Roundtrip und `--idle` laufen grün; VST3/CLAP nach dem Fix deployt.

## D. Presets / Bibliothek

1. **Factory-Presets kuratieren (zurückgestellt, User-Entscheidung):** eingebettet sind
   derzeit `ELABS` (11), `LXR01` (29), `LXR02` (85) und `TR-Patches` (9); `USER`, `HRTL DLC` und `UNTZKITS`
   sind reine User-Ordner-Presets in `Documents/SCHLAG/presets` und werden nur auf
   ausdrückliche Ansage zur Factory übernommen (Mapping in `tools/gen_preset_data.py` /
   `PresetManager::buildList` über Bank-Metadaten).
2. **Preset-Umfang:** Presets speichern nur den Sound-State (APVTS, inkl. FX/Master); Patterns
   nicht. Bei KIT FOLLOW ON lädt der aus dem Haupt-Preset-Dropdown gewählte Kit-Preset über
   `PresetManager::getPatternLocationsForPreset` das zugehörige Projektset + Pattern
   (`getPatternLocationForPreset` = `locations.front()`; bei mehreren Patterns zyklisiert der
   SEQ-Button `PRESET PATTERN`, s. §C.7); mit KIT FOLLOW OFF lädt er nur das Kit und lässt das
   Pattern stehen. Kits ohne Pattern (z. B. CHAPA/CONCRETO/FERRUGEM/MADRUGA) lassen das aktuelle
   Pattern-Set unverändert.
3. **Preset-Verwaltung:** Save/Save As nutzen jetzt den KLANG-In-App-Dialog
   `polyui::PresetNameDialog` (Name, Description, Folder-Auswahl/New Folder unter
   `Documents/SCHLAG/presets`; Ordner werden beim Speichern angelegt; Description als XML-Attribut
   am `<SCHLAGPRESET>`-Root, im Browser/als Tooltip sichtbar; `folderKey` gruppiert My Presets;
   `sanitizeFileStem` erlaubt `+` und `&`) — erledigt 22.12.2026. Offen: Umbenennen/verschieben
   (aktuell Show in Explorer/Delete).
4. **ELABS-RLX-Userbibliothek live:** Import ist ein eingebetteter Snapshot
   (`tools/import_lxr_library.py` + `gen_preset_data.py`). Optional Live-Rescan/Import von
   `~/Music/ELABS RLX` (inkl. `favorites.tsv`) statt eingebetteter Daten.
5. **Pattern Sets — erledigt/aktuell:** laden Patterns + Kit-Map (`<PATTERN_KITS>`) und ändern
   **nie** das Kit; nur im SEQ-`LOAD`-Browser (`Pattern Sets` → `Factory`/`User Patterns`).
   `SAVE` speichert User-Pattern-Sets unter `.pattern_sets/<Name>/`, `COPY`/`PASTE` kopieren
   Pattern-Slots. Kit Follow wird ausschließlich beim Preset-Wählen aus dem Haupt-Dropdown
   ausgewertet (ON lädt das zugeordnete Pattern, OFF nicht).
6. **Catalyst-Edition-Kompatibilität (Backlog, siehe `docs/CATALYST-FEATURES.md`):** u. a.
   Morph-Zielblock aus `.ALL`/`.PRF` übernehmen, Per-Voice-Morph (Params 230–235 inkl. der
   3 HiHat-Locks in `P003.ALL`), Choice-Sanitizer sowie optional One-Shot-LFOs, Track-Scale,
   Pattern-Chain und Automation-only Steps. Analyse und Priorisierung stehen in der
   Feature-Datei `docs/CATALYST-FEATURES.md`.

## E. Technik / Release

1. **Mehr-Instanz-Isolation — erledigt (22.12.2026):** Engine als `lxr_engine.dll` gebaut
   (`add_library(lxr_engine_dll SHARED ... engine/lxr_dll_anchor.c)`, `WINDOWS_EXPORT_ALL_SYMBOLS`),
   per `tools/embed_binary.py` als Byte-Array in `SCHLAG` + `SCHLAGRender` eingebettet
   (`LxrEngineDllData.cpp`, kein separater DLL-Deploy). `LxrEngine` kopiert die bytes pro Instanz
   nach `%TEMP%/SCHLAG/engines/lxr_engine_<pid>_<counter>.dll`, `LoadLibraryW` + `GetProcAddress`,
   Destruktor `FreeLibrary` + Datei löschen (alte Kopien >24h werden aufgeräumt) — wie
   `LXR-02/src/engine.rs`. Test `SCHLAGRender --multiinstance`: zwei LxrEngine gleichzeitig
   (Parameteränderung isoliert, B still) und zwei SchlagAudioProcessor gleichzeitig; Temp-Kopien
   entfernt.
2. **Release-Paketierung (1.1.2 erledigt, 28.12.2026):** POST_BUILD-Deploy für
   VST3/CLAP vorhanden (nach `../VST3/SCHLAG.vst3` und `../CLAP/SCHLAG.clap`);
   Release-Zip `SCHLAG-1.1.2-win64.zip` enthält `SCHLAG.vst3`, `SCHLAG.clap`,
   `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`, `engine/firmware/LICENSE` +
   `NOTICE.md`, `docs/SCHLAG-Manual.md`, `presets/TR-Patches/Instructions.txt`
   (Release-Notes `docs/RELEASE-NOTES-1.1.1.md`, `docs/RELEASE-NOTES-1.1.md`;
   `1.0`/`0.2.0-alpha`-Notes archiviert);
   Endnutzer-Manual als `docs/SCHLAG-Manual.md` umgesetzt; offen/optional: `pluginval`-Lauf;
   Deploy-Skript liegt in `../KLANG/cmake/deploy-vst3.ps1` (optional ins Projekt `cmake/`
   kopieren).
3. **CLAP:** Basis-Build vorhanden; polyphone Modulation/CLAP-Parameter (wie KLANG) optional später.
4. Tests/CI-Denken: bestehende `SCHLAGRender`-Modi als Gate nutzen; neue Features mit eigenem
   Modus/Check verifizieren (Unit-Tests nicht wieder löschen).

---

## F. Offene Entscheidungen (mit dem User zu klären)

1. **Factory-Preset-Set:** welche Kits + Namen/Ordner (zurückgestellt).
2. **Soll ein Preset Patterns enthalten?** (Sound-State getrennt; Pattern Sets separat; Preset →
   Pattern lädt bei KIT FOLLOW ON und passenden Kits automatisch das zugehörige Projektset + Slot,
   s. §C.7.)
3. **Verhalten bei Drive/Volume:** bewusst wie LXR-02 (Drive = Gain + Verzerrung, Ausgleich über
   Fader/Volume) — vom User bestätigt beibehalten.
4. **Levelmeter:** pre-Volume (aktuell) oder post-Volume?
5. **Multi-Instanz-Strategie:** **entschieden und erledigt** (22.12.2026, E.1) — Engine als
   eingebettete DLL, pro Instanz private Kopie nach `%TEMP%` (LXR-02-Ansatz).
6. **Tote FX-Regler** (`fxVerbType`, `fxDriveBias`, `fxCompKnee`): **entschieden und erledigt**
   (21.12.2026) — aus UI und APVTS entfernt.
7. **Output-Routing:** **entschieden und erledigt** (21.12.2026, B.6) — Hauptbus Stereo + 6
   optionale Mono-Busse (Ch3..Ch8), per-Voice-Auswahl in Settings (`voiceOut1..6`), kein 7.1-Bus.

## G. Empfohlene Reihenfolge (nächste Session, Stand 22.12.2026)

Erledigt seit der letzten Fassung: Verifikationspunkt 2 ist vom User abgenommen; **E.1
Mehr-Instanz-Isolation** ist umgesetzt (embedded `lxr_engine.dll` pro Instanz, `--multiinstance`);
Save/Save As über KLANG-`PresetNameDialog` mit Description/Folder; Landing Page `docs/index.html`;
Repo-Push auf `https://github.com/studioBischof/SCHLAG`; Endnutzer-Manual `docs/SCHLAG-Manual.md`;
Preset-/Ordner-Import + `IMPORT LXR-01`; SEQ `LOAD`/`SAVE`/`COPY`/`PASTE`, Pattern-Sets
`Factory`/`User Patterns`, Kit Follow nur aus dem Haupt-Dropdown; MIDI Output; User-Sample-
Wave-Fallback (Import + eingebettete Kits, `FACTORY/Acid`). Übrige Punkte sind
**optional/später** (nicht aktuell priorisiert):

1. **C.7 / HANDOFF §10 (zurückgestellt, evtl. später):** Song-Modus, PERF-Seite
   (Euclidean/Shuffle-UI), Copy/Clear-Seite, Maestro (Variationen/Fills/Moves), großer
   Pattern-/Projekt-Browser; Snapshots/Renderings gezielt für die neuen Sequencer-UI-Bereiche
   nutzen. (C.1–C.6 plus Detail-Lane-Malen auf inaktiven Steps und automatische Preset-Patterns
   (Preset → Pattern, 10 Pattern-Sets inkl. INIT für Init Kit, Mehrfach-Pattern-Auswahl per `PRESET PATTERN`-Button) sowie
   die UI-/Seq-Fixes sind erledigt, s. §C.)
2. **Paket B-Rest — MixerCurveOverlay (B.3), Levelmeter-Position (B.4)** (Entscheidung mit User).
3. **Paket E.2 — Release-Paketierung** (0.2.0-alpha-Zip mit `LICENSE`/`NOTICE.md`/`README.md`
   erledigt; Endnutzer-Manual als `docs/SCHLAG-Manual.md` umgesetzt; offen/optional: `pluginval`;
   Deploy-Skript optional ins Projekt kopieren).
4. **Paket D — Factory-Presets kuratieren** (D.1) nach User-Entscheidung; Preset-Umfang (D.2)
   klären; Preset-Verwaltung (D.3 Umbenennen), ELABS-Live-Import (D.4).
5. **Optionale Erweiterungen aus `FIRMWARE-IDEAS.md`:** F2 (Reverb aktivieren `USE_REVERB`,
   Delay-Sync/Ping-Pong) und danach F3–F7 schrittweise.

Arbeitsregeln für jede Session: Builds immer über die echten CMake-Targets; Testmodi von
`SCHLAGRender`/`SCHLAGTests` laufen lassen; erzeugte Tests/Check-Skripte nicht löschen; Snapshots
nur für neue/zukünftige UI-Bereiche (z. B. Sequencer) als Sichtkontrolle verwenden, kein
Pixel-Gate für die bestehenden KLANG-basierten Seiten; Deploy nach `…\OpenCode\VST3\SCHLAG.vst3`
und `…\OpenCode\CLAP\SCHLAG.clap`; keine Commits ohne Freigabe.
