# SCHLAG – Design-, Bedien- und Funktions-Handoff

Stand: 01.01.2027
Projekt: `C:\Users\bjoern\Documents\OpenCode\SCHLAG` (eigenständiges JUCE-Plugin, getrennt vom `LXR-02`-Repo)  
Zweck: Zusammenfassung aller abgestimmten Design-, Bedien- und Funktionsentscheidungen für die nächste Session.

> Hinweis: Dieses Dokument ist der aktuelle Stand. Die `README.md` ist nur noch eine kurze Einstiegshilfe.

---

## 1. Ziel und Status

- **SCHLAG** ist ein LXR-02-inspirierter Drum-Synthesizer.
- Umgesetzt ist ein **VST3/CLAP/Standalone-Plugin** mit realer LXR-02-C-Engine, APVTS, Sequencer,
  Presets, Morph, Multi-Out und Skalierung (Architektur/Status: `docs/ARCHITECTURE.md`, offene
  Punkte: `docs/ROADMAP.md`). `SCHLAGMockup` bleibt als UI-Referenz-/Snapshot-Target erhalten.
- **Editable User-Texte (01.01.2027, Release 1.1.4):** `Documents/SCHLAG/Tooltips.json`
  (Hover-Erklaerungen, alle Keys standardmaessig leer = kein Tooltip, keine eingebauten
  Texte) und `Documents/SCHLAG/Credits.json` (`heading`, `credits`, `licenseHeading`,
  `license`; eingebaute Texte bleiben Fallback) werden beim ersten Start als Vorlage
  angelegt und nie ueberschrieben (nur fehlende Keys/Datei ergaenzt). Keys = APVTS-IDs
  bzw. sprechende Control-Keys (`copyVoice`, `seqPlay`, `tabSeq`, `voiceTab.0`, ...),
  dynamische Keys mit Platzhaltern (`patternLabel`/`patternLabelPending`: `{active}`,
  `{pending}`; `presetPatternInfo`/`presetPatternButton`: `{project}`, `{slot}`,
  `{count}`). `mixerFaders` loest ueber dem Voice-Strip `p88`..`p93` der gehoverten
  Voice auf. `RESCAN FOLDER` laedt beide Dateien live neu (Hover-Texte, dynamische
  Texte, Credits). Implementierung: `src/ui/SchlagTexts.h` (in `SCHLAGRender` deaktiviert,
  keine User-Dateien im Headless-Build). Ausserdem: Standalone mit von ASIO
  (`JUCE_ASIO=1`) und App-Icon (`icons/SCHLAG_icon.svg`), Standalone-Target ist opt-in
  (`EXCLUDE_FROM_ALL`). `SCHLAGTests` 5280 Checks, `run-checks.ps1` 26 Gates gruen.
- **MCP-Server & Update-Hinweis (28.12.2026):** Settings hat unterhalb der
  `MIDI`-Karte eine eigene Section `MCP SERVER` (Off/On, `Copy URL`
  `http://127.0.0.1:61171/mcp`, Statuszeile); Schalter `mcpEnabled` in
  `Documents/SCHLAG/ui/gui-state.json`, lokaler Streamable-HTTP-Server
  (127.0.0.1:61171, Endpunkt `/mcp`) mit Tools für Info, Parameter, Presets,
  Pattern-Projekte/Patterns/Mutes, Voice-Trigger, Transport/Recording und
  Noten. `CREDITS` zeigt bei neuerer GitHub-Version
  (`studioBischof/SCHLAG`) neben der Versionszeile den Hinweis
  `SCHLAG v1.1.4 - an update is available on GitHub: v1.1.5` (reiner Text,
  nicht klickbar; die GitHub-URL-Zeile darunter bleibt klickbar).
  `tools/run-checks.ps1` hat jetzt **26 Gates** inkl. `--check-mcp`
  (Unit-Tests unverändert).
- **TR-Patches (23.12.2026):** Die Fabrik-Sample-Liste enthält zusätzlich die 16
  Samples von Björn Fogelbergs TR-707/808/909-Patchset (`presets/samples/TR-Patches/`,
  eingebettet nach den 9 Catalyst-WAVs → Sample-Indizes 9..24 bzw. Wellenwerte 15..30).
  Die 9 `.SND`-Patches liegen unter `presets/TR-Patches/` und sind als vierte
  Factory-Bank `TR-Patches` eingebettet (Sample-Wellen auf die eingebetteten Samples
  umgerechnet; LXR-01-Felder 221..242 bleiben 0). Settings-Karte `CREDITS` nennt
  Björn Fogelberg.
- **Sample-Ordner & Slot-Limit (23.12.2026):** Das Wellen-Popup gruppiert Samples
  deterministisch nach Bibliotheksordnern: `Catalyst` (Indizes 0..8),
  `TR-Patches` (Indizes 9..24) und `Imported Samples` (User-WAVs aus
  `Documents/SCHLAG/samples`, inkl. `loops/`); leere Ordner werden ausgeblendet,
  Flachindex/Choice-Werte (6..253) bleiben stabil. Die Bibliothek zählt beim
  `rescan()` WAV-Dateien, die wegen des 248-Slot-Limits (25 embedded + 223 User)
  nicht geladen werden konnten (`overflowCount()`); bei Überlauf warnt der Editor
  nicht-blockierend (`AlertWindow::showMessageBoxAsync`, Warn-Icon, Titel
  `Sample Slots Full`) einmalig beim Öffnen mit vollem Ordner und erneut nach
  `SCAN SAMPLE FOLDER` (Limit, belegte/freie Slots, übersprungene Dateien, Pfad).
- **Factory-Presets überschreibbar (23.12.2026):** Alle eingebetteten Presets
  (Init Kit, ELABS, LXR01, LXR02, TR-Patches) bleiben unter ihrem Factory-Ordner/
  Namen, können aber per `Save` (In-Place-Dialog, kein Save-As) mit den aktuellen
  Soundwerten überschrieben werden. Overrides liegen als XML unter
  `Documents/SCHLAG/presets/.factory_overrides/` (`init-kit.xml`,
  `kit-<kitIndex>.xml`), werden nicht als User-Presets gelistet und inkl.
  `sampleRefs`/`morphTarget` über die bestehende Preset-Loader-Logik geladen
  (auch `loadPresetVoice`); fehlende/ungültige Overrides fallen auf das
  Embedded-Kit zurück. Rechtsklick im Preset-Browser: **Reset to Factory**
  (nur bei vorhandenem Override aktiv) löscht die Override-XML und lädt bei
  Bedarf das aktuelle Preset sofort neu. `Save As` erzeugt weiterhin eine neue
  User-Preset-Kopie; User-Save bleibt In-Place.
- **Dropdown-Politur (23.12.2026):** Sample-Dropdowns zeigen nur den Sample-Namen
  (kein `sN`-Slot-Präfix, keine führende `NN-`-Laufnummer; empfohlene Benennung im
  Sample-Ordner bleibt `00-cut.wav` usw.); Drum 1–3: `Osc Wave` und `FM Wave` haben
  `<`/`>`-Schrittknöpfe rechts neben dem Dropdown (wie `Filter Type`); abgeschnittene
  Dropdown-Werte zeigen beim Hover den vollen Text als Tooltip;
  der aktive Listenplatz in Popups hat links einen roten Balken und fetten Text
  in normaler Schriftfarbe (keine rote Schrift; `KlangLookAndFeel` in
  `external/KLANG` / `KLANG`). Pfeiltasten: `PresetComboBox`/`ModelComboBox` und
  `BrowserPopup` im Shared-UI-Kit (KLANG `external/KLANG/shared/core/ui/PolyWidgets.h`,
  `external/KLANG/shared/core/ui/BrowserPopup.h`) schrittweise bedienbar (hoch/runter/links/rechts,
  Home/End, Return/Leertaste öffnet; Browser gibt Fokus an das Dropdown zurück);
  SCHLAG nutzt `PresetComboBox::onStepByKey` für die Browser-Reihenfolge.
  Sample-Speed: `SampleInfo.sampleRate` + `osc_calcUserSampleFreq` (Mitte 0/0 =
  Originalgeschwindigkeit, 12 Halbtöne = 2x/0.5x).
- **Catalyst-Edition (23.12.2026):** User-Samples (9 eingebettete Catalyst-WAVs +
  automatisch angelegter/gescannter Ordner `Documents/SCHLAG/samples`, Settings-Button
  `SCAN SAMPLE FOLDER` statt Import, Engine-Sample-Wiedergabe, Wave-Listen
  `p1..7/p20..26` mit 254 Einträgen), eigene Morph-Ziele pro Preset
  (`morphTarget`-Attribut, `.ALL`/`.PRF` v4/5) sowie Per-Voice-Morph
  (`voiceMorph1..6` 0–100 %, Default 0, Karte `VOICE MORPH` mit Master-Regler)
  inkl. Locks 230–235 → Slots 221–226 und Choice-Sanitizer; siehe
  `docs/CATALYST-FEATURES.md` §4a. Der Voice-Morph zielt immer auf die gewählte
  embedded `KIT B`. Presets/Host-State speichern Sample-Referenzen zusätzlich als
  Dateinamen (`sampleRefs`); fehlende Samples fallen auf Sine zurück und werden im
  Overlay `MISSING SAMPLE` gemeldet (anderes Sample zuweisen oder Cancel).
- **Per-Slot-Voice-Engines (25.12.2026):** Jede der sechs Stimmen-Slots kann
  eine von vier Engines betreiben: `Drum`, `Snare`, `Cymbal`, `Hi-Hat`
  (`voiceEngine1..6`, Choices 0..3; Stock-Slots 0-2 Drum, 3 Snare, 4 Cymbal,
  5 Hi-Hat). Klick auf den bereits aktiven Voice-Tab öffnet das Voice-Type-Menü;
  mehrere Slots dürfen dieselbe Engine nutzen. Ein Engine-Wechsel setzt den Slot
  auf die Engine-Defaults zurück (gemeinsame Slot-Parameter + sieben Rollen-
  Parameter) und leert LFO-/Velocity-Ziele, die es in der neuen Engine nicht
  gibt. Stock-Engines nutzen die ursprünglichen `p`-Rollenparameter, andere
  Engines kompakte Alternativparameter (`voiceRole<slot>Wave0/1`, `Int1..6`,
  `Mode6`), die auf dem Audio-Thread auf die Firmware-Rollentabelle
  (`kVoiceSlotRoleParams`, identisch zu `slot_rolePar`) gemappt werden.
  Engine und Rollen werden in Kits, User-Presets und Host-State gespeichert;
  eingebettete Hardware-Presets behalten ihr Stock-Mapping, importierte
  Presets ihre Slot-Typen. Load Voice übernimmt Engine + Rollen des Preset-Slots.
  UI-Labels folgen der Engine: Voice-Tabs/Seiten, LFO/Velo-Destinationen,
  FX-SENDS-Spalten, SEQ-Lanes + LOCK-Menüs, Morph-Regler/RANDOM-Toggles,
  Mixer-Captions und Preset-Kontextmenü (`Load <Slot>`).
- **Mod-/Lock-Ziellisten (25.12.2026):** Die Mod-Target-Liste behält die
  Hardware-Indizes 0..228 und hängt zwei Engine-Rollen-Ziele an (Choice 229 =
  Slot 4 Rolle 0/Firmware 223, Choice 230 = Slot 6 Rolle 6/Firmware 224;
  `kModTargetChoiceCount = 231`). Die Lock-Liste `kLockTargets` hat 229
  Einträge; die beiden neuen Engine-Rollen-Locks nutzen Pattern-Pseudo-IDs
  227/246 und werden in `lxr_bridge.c` beim Pattern-Lesen/-Schreiben auf
  Firmware 223/224 übersetzt; Morph-Pseudo-IDs 221..226 bleiben unverändert.
- **Voice-Mixer-Solo (25.12.2026):** In der `VOICE MIXER`-Karte sitzt unter
  jedem der sechs Fader ein `S`-Button. Normaler Klick = exklusives Solo
  (bzw. schaltet das einzige Solo wieder aus), nur Shift-Klick erlaubt
  mehrere aktive Solos. Solo ist reiner UI-Zustand (nicht im Kit gespeichert),
  lässt die Volume-Parameter `p88..p93` unangetastet und schaltet nicht
  soloierte Stimmen über die Engine-Fader (`engine.setFader`) inkl. FX-Sends
  und Direkt-Outs stumm. Tests in `--engines` (Buttons, Klicklogik, Audio).
- **4-Spalten-Layout / Editor 980×624 (25.12.2026):** Voice-Seiten neu in vier
  Funktionsspalten (Quelle/FM/Scope, MOD/CLICK/LFO, FILTER/AEG, MIX/VOICE
  MIXER); Editor **980×624**, skalierbar **735×468 .. 1960×1248**, festes
  Seitenverhältnis 980/624. Copy/Paste/Load Voice sitzen unten in Spalte 4;
  letzte sichtbare Karte der mittleren Spalten wird bis zur gemeinsamen
  Unterkante gestreckt. `SCOPE`-Modusumschalter PRE/POST/LFO nur noch fett,
  ohne Unterstreichung; Tooltip- und Ein-Tasten-Schalter-Regeln siehe unten.
- **Sequencer-Politur (25.12.2026):** Im 1-Bar-Layout (32 Spalten) sind die
  Steps quadratisch (`cellSide = cellW - 1`), im 4-Bar-Layout (64 Spalten)
  nutzen sie die volle Zeilenhöhe (dann höher als breit). Step-Flächen flach
  ohne Verlauf, nur Kanten/Bevel leicht plastisch; die untere Detail-/Velocity-
  Zone ist kompakter (`detailBottom` bleibt, `detailTopPx()`/`detailHeightPx()`
  werden aus der Step-Höhe berechnet). Das SEQ-Highlight-Panel beginnt unter
  der Zeile `PRESETS CHANGE KITS` / `PRESETS SET NOTES` (`rowShift - 2`).
  Lanes/LOCK-Menüs sind engine-abhängig; `--seqedit`-Geometrie wurde angepasst.
- **Kombinierte Ton-Karte / Layout 1.1.1 (28.12.2026):** Voice-Seiten oben
  links mit einer gemeinsamen, titellosen Karte über Spalten 1+2; Untertitel
  `OSC`, `FM`, `MOD`, `CLICK` in derselben Titelgeometrie wie andere Karten
  (kein TONE-Titel, keine -Trennlinie; Inhalt ab `contentTop`). Drum: links
  OSC+FM, rechts MOD+CLICK; Snare (kein FM): links OSC+CLICK, rechts MOD;
  Cymbal/Hi-Hat getauscht: links OSC+MOD, rechts FM+CLICK. Zweite Zeilen
  bündig (Drum FM+CLICK, Cymbal/Hi-Hat MOD+CLICK). SCOPE links und LFO rechts
  in der unteren Reihe; FILTER/AEG (Spalte 3) und MIX/VOICE MIXER (Spalte 4)
  unverändert. Hi-Hat-OSC-Untertitel heißt `OSC` (alte HI-HAT-Karte entfernt).
- **KLANG-Submodul 9065e5f, Fokus/A11y & UI-Polish (28.12.2026):**
  `external/KLANG` von `5cb52f1` auf KLANG `9065e5f` (v1.7.2) gehoben; das
  Shared-UI-Target heißt jetzt **`schlag_ui`** (V05 Dark/Mid-Dark/Cream, API 2
  unverändert), `klang_ui_legacy` ist entfernt. Veraltete CMake-Optionen
  `KLANG_VIDEO_THEME`/`KLANG_CUSTOM_FONT` wurden entfernt (im Shared-Kit nicht
  mehr referenziert); `KLANG_THEME_CUSTOMIZATION` bleibt, weil
  `shared/CMakeLists.txt` es weiter in `KLANG_UI_FEATURE_DEFINITIONS` liest.
  Keyboard-/Accessibility-Schicht in `SchlagEditorComponent` (portiert aus
  KLANG): Tab/Shift+Tab läuft alle sichtbaren Controls in visueller Reihenfolge
  ab (Header zeilenweise, Body spaltenweise) und zeichnet in `paintOverChildren`
  einen theme-abhängigen 2-px-Fokusring nur während Tastaturbedienung; Pfeile/
  Enter/Space bedienen das fokussierte Control, Esc/Mausklick löschen den Ring.
  Fokusfallen für `PresetNameDialog`, `MissingSamplesOverlay` und offene
  `BrowserPopup`-Listen (Listen behalten Pfeil/Home/End/Enter/Esc). Custom-
  Handler für `LabeledToggle` (Single-Toggle), `LfoSyncToggle`, `PowerToggle`,
  `SendMatrixComponent` (Zell-Cursor per Pfeil, Enter/Space inkrementiert),
  `CurvePlot`, `ScopeModeSwitch`, `ScopeWaveform`, `PatternPage`-Step-Grid
  (Pfeile bewegen Track/Step, Enter/Space toggelt) sowie Dialogfeld-Labels;
  Shared-Controls erhalten ihre Handler aus dem neuen Submodul. Tooltips/Titel
  für Header-/Tab-Buttons und Dialogfelder ergänzt (nicht-visuell). Neuer
  Headless-Gate `SCHLAGRender --audit-interaction [dump.json]` (Cursor/Hover-
  und A11y-Audit pro Seite, Tab-Reihenfolge/Shift+Tab/Esc/Aktivierung,
  Fokusfallen); `tools/run-checks.ps1` hat jetzt **25 Gates**;
  `SCHLAGMockup`-Snapshots weiter **30/30 pixelgleich**; keine Änderung an
  Audio oder Referenz-Hashes (Version war bei diesem Zwischenstand 1.1.1,
  jetzt Release 1.1.2).
- **AEG ueber FILTER (28.12.2026, alle Voices):** Spalte 3 zeigt oben die
  AEG-Karte (Haupt-Huellkurve) und darunter FILTER (Cutoff/Resonance/Drive
  plus Verlauf); beide Karten teilen sich die Resthoehe weiterhin gleichmaessig
  bis zur gemeinsamen Unterkante. Tab-Reihenfolge folgt der visuellen Ordnung
  (AEG vor FILTER). 30 Mockup-Snapshots und Landing-Screenshots neu erzeugt.
- **MIX + VOICE MIXER verschmolzen (28.12.2026, alle Voices):** Spalte 4
  zeigt `<VOICE> MIX` und `VOICE MIXER` in einer gemeinsamen Sektion
  (`ToneSectionFrame` mit zwei Innentiteln `DRUM 1 MIX`/`SNARE MIX`/... und
  `VOICE MIXER`); die MIX-Regler (PAN, SMP RATE, DRIVE) stehen oben, darunter
  folgen die sechs Voice-Mixer-Fader mit Captions und SOLO-Reihe, ohne
  Zwischenkarte. Fader-/Solo-Geometrie bleibt erhalten; 30 Mockup-Snapshots
  (18 Voice-Seiten) und `docs/screenshot-{dark,middark,cream}.png` neu
  erzeugt.
- **Aktueller Release (**1.1.4**, 01.01.2027):** Maintenance-Update:
  editierbare User-Texte (`Documents/SCHLAG/Tooltips.json` + `Credits.json`),
  Tooltips standardmaessig leer, Live-Reload per `RESCAN FOLDER`, dynamische
  Keys/Platzhalter, Per-Voice-Aufloesung im Mixer, Standalone mit ASIO und
  App-Icon (opt-in Target); siehe `docs/RELEASE-NOTES-1.1.4.md`.
  Vorheriger Release (**1.1.3**, 28.12.2026): MCP-Server, GitHub-Update-Hinweis
  (Atom-Feed zuerst), Hover-Tastaturbedienung, Settings-Polish, KLANG-Submodul
  1.7.3, Gate `--check-mcp` (26 Gates); siehe `docs/RELEASE-NOTES-1.1.3.md`.
  Vorheriger Release (**1.1.2**, 28.12.2026): ALLY-/Keyboard-Fokus- und
  Accessibility-Schicht (Tab/Shift+Tab, 2-px-Fokusring nur bei Tastatur,
  Pfeile/Enter/Space/Esc, Fokusfallen, Screenreader-Labels) auf Basis des
  KLANG-Submoduls `9065e5f` (`schlag_ui`), neuer Gate `--audit-interaction`
  (25 Gates), Snapshots 30/30; siehe `docs/RELEASE-NOTES-1.1.2.md`.
  Vorheriger Release (**1.1.1**, 28.12.2026): Kombinierte Ton-Karte (OSC /
  FM / MOD / CLICK) auf allen Voice-Seiten, ausgerichtete zweite Zeilen,
  KLANG-UI-API-2-Legacy-Theme-Familie (`external/KLANG` Pin `5cb52f1`, damals `klang_ui_legacy`),
  konsistente Pfeil-Cursor, gerahmte SEQ-Detailbalken und Landing-Page-Politur;
  siehe `docs/RELEASE-NOTES-1.1.1.md`. Vorheriger Release (**1.1**, 25.12.2026):
  Per-Slot-Voice-Engines, Voice-Mixer-Solo, 4-Spalten-Layout/Editor 980×624,
  quadratische 1-Bar-/vollhohe 4-Bar-Steps, 229 Lock-Ziele, Scope-Modus ohne
  Unterstreichung, Popup-Textfarbe/Fix und Morph-Preview-Keyboard-Fix; siehe
  `docs/RELEASE-NOTES-1.1.md`.
- Vorheriger Release (**1.0**): AEG-/Filter-/Scope-Grafiken, MIDI Solo, Hi-Hat zweispaltig,
  Editor 740×776; Host-Metadaten Tail 8 s / Latenz 1 Sample; Kit Follow über das
  Haupt-Preset-Dropdown (Pattern-Laden im SEQ ändert kein Kit); MIDI Output;
  Preset-/LXR-01-Import; TR-Patches-Factory-Bank + 16 Samples, Factory-Overrides via Save und
  `Reset to Factory`, Sample-Ordner-Gruppierung und 248-Slot-Warnung; Tastaturbedienung aller
  Dropdowns/Browser mit rotem Balken und fettem Text in normaler Farbe; State-Mutes/Validierung;
  CLAP-Block-Split-Kompensation; Threading-/Preset-Fixes und Performance-Optimierungen (siehe
  `docs/RELEASE-NOTES-1.0.md`; `docs/RELEASE-NOTES-0.2.0-alpha.md` archiviert).
- Alle Hauptbereiche des LXR-02 sind als UI/Interaktion abgebildet:
  - 6 Stimmen-Slots/Seiten (Stock-Engines: `DRUM 1` … `HIHAT`)
  - `FX`
  - `SEQ` (Pattern-Seite)
  - `MORPH`
  - `SETTINGS`
- Themes: **Dark**, **Mid-Dark (Standard)** und **Cream** (intern `paper`).
- Build und Snapshots über die CMake-Targets (`SCHLAG_VST3`, `SCHLAG_CLAP`, `SCHLAG_Standalone`,
  `SCHLAGRender`, `SCHLAGTests`, `SCHLAGMockup`), Kommandos in `docs/ROADMAP.md`.

---

## 2. Fenster, Raster und Designlogik

- Fenstergröße: **980 × 624 px** (`kEditorW = 980`, `kEditorH = 624`; vier
  Funktionsspalten für Quelle/FM/Scope, MOD/CLICK/LFO, FILTER/AEG und
  MIX/VOICE MIXER; Copy/Paste/Load Voice sitzen unten in Spalte 4);
  skalierbar **735×468 .. 1960×1248**, festes Seitenverhältnis **980/624**.
- Raster: **4** Inhalts-Spalten à **224 px**, Spaltenabstand **16 px**, Rand **18 px** → Inhaltsbreite **944 px**.
- Kopfbereich:
  - obere Leiste **64 px**
  - Tab-Leiste **28 px**
  - Body beginnt bei **y = 106** (14 px Abstand unter der Tab-Leiste)
  - Body-Höhe **500 px** (624 − 106 − 18)
- Sektionen:
  - Titelband **32 px**, Fußband **14 px**
  - Titel links, Hairline-Rechtslauf ab Titel
  - Sektionen sind passiv, ihre Controls müssen klickbar bleiben
- Keine dauerhaften Zahlen in Reglern; die Beschriftung unter dem Regler zeigt beim Ziehen den Wert.
- Momentary-Buttons (z. B. Copy/Paste, Save, Reset) blitzen beim Klick invertiert auf (wie KLANG KILL).
- Fremde/leere Sektionen werden ausgeblendet und die Spalten fließen neu; kürzere Sektionen schrumpfen dynamisch.
- Kein äußerer Rahmen/kein Extra-Margin um die Seiten FX, Sequencer, Morph, Settings.
- Keine dauerhafte Fremd-Lizenz-/Rechtsbeilage im UI; Credits/Lizenzhinweis siehe Settings (`CREDITS`).
- **Tooltip-Regel (Voice-Controls, FM + MOD):** Tooltips sind kurze englische Ein-Satz-Texte,
  die nur die Kernfunktion des Reglers nennen — **keine Klammerdetails** (keine Spezialwerte
  oder Modus-Erläuterungen in Klammern, z. B. nicht „… (63 is about 50/50)“). FM-Section
  (Drum 1–3): `FM Wave` = „Waveform of the FM oscillator.“; `FM Freq` = „Tuning of the FM
  oscillator relative to the base note.“; `FM Amt` = „Modulation depth in FM mode, or balance
  between both oscillators in Mix mode.“; `FM Mode` = „FM modulates the main oscillator; Mix
  blends both oscillators at their own pitches.“ MOD-Section: `Pitch Dec` = „Decay time of the
  pitch modulation envelope.“; `Pitch Slp` = „Curve of the pitch modulation envelope.“;
  `Pitch Amt` = „Depth of the pitch modulation envelope.“; `Velo Dest` = „Parameter that note
  velocity modulates.“; `Velo Amt` = „Depth of the velocity modulation to the selected
  destination.“; `Velo>Vol` = „Turns velocity control of the voice volume on or off.“ Gezeigt
  über `polyui::HoverExplanationTipController` (`ui/ExplanationTooltip.h`); die Control-Anker
  werden bei `rebuildVoiceControls()` neu aufgesetzt, und Combos innerhalb eines Controls mit
  Tooltip überspringen den generischen Tooltip für abgeschnittene Dropdown-Texte.
- **Sektions-Highlighting (Voice-Seite, V05):** Primär = kombinierte Ton-Karte
  (Gruppe 8 mit OSC/FM/MOD/CLICK), `AEG`, `FILTER`; nachrangig = `LFO`, `MIX`,
  `SCOPE`, `VOICE MIXER`. Dark/Mid-Dark heben
  die Primärsektionen per `klangtheme::sectionHighlight::darkTint`/`midDarkTint`-Overlay an,
  Cream nutzt `primaryPanel` und dimmt die Nebensektionen mit `creamDim`/`creamDimAlpha`
  (`paintOverChildren` in `SchlagEditorComponent`).
- **Sektionstitel MIX:** Die MIX-Karte heißt passend zur aktuellen Stimme (z. B. `DRUM 1 MIX`,
  `SNARE MIX`, `HIHAT MIX`); Aktualisierung in `rebuildVoiceControls()`.
- **Ein-Tasten-Schalter:** `LFO Sync` und `Velo>Vol` sind einfache Ein/Aus-Buttons (ein Button,
  der zwischen `Off` und `On` schaltet, aktiv = gefüllte Fläche + fetter Text) statt
  `Off | On`-Segmentschalter; `FM Mode` bleibt ein `FM | Mix`-Segmentschalter.
- **Dropdown neben Drehreglern (Designregel):** Captionlose Dropdowns, die in derselben Zeile
  wie Drehregler stehen (z. B. `CLICK WAVE`, `Osc1/Osc2 Wave` bei Cymbal/Hi-Hat, `Osc Wave` bei
  Snare), werden vertikal auf die Mitte des Drehregler-Kreises ausgerichtet
  (`(rowHeight - knobLabelHeight - choiceBoxHeight) / 2`, bei 64-px-Zeile 11 px).
- **Osc/FM-Wave-Layout Drum 1–3:** `Osc Wave` und `FM Wave` belegen mit den `<`/`>`-Buttons die
  ganze erste Zeile; `PWM` (OSC) bzw. `FM Mode` (FM) stehen als erstes in der Knopfreihe
  darunter (3 Spalten: `PWM | Coarse | Fine` bzw. `FM Mode | FM Amt | FM Freq`).

---

## 3. Header und Navigation

### Obere Zeile
- **SCHLAG-Logo** als JUCE-Vektorlogo (`src/ui/SchlagLogo.*`):
  - Wortmarke `SCHLAG` in Roboto Black (weiß/Theme-Textfarbe), ohne Punkt
  - einfarbige rote Zackenlinie rechts neben dem `G` in der Highlight-Farbe
    (Theme-Rot, keine zweite Rotstufe, kein Drumstick mehr)
  - Details: `docs/LOGO.md`
- Untertitel: **LXR inspired Drum Synthesizer** (unter dem Logo, `y = 46`)
- **Undo / Redo** (`<` / `>`) mit Micro-Captions darunter; auf der SEQ-Seite (Page 2) wirkt
  Header-Undo/Redo auf die Pattern-Historie (`PatternPage::undoEdit()/redoEdit()`), sonst APVTS
- **Preset-Dropdown** als KLANG-`BrowserPopup`: Root-Reihenfolge Factory-Ordner (`ELABS`,
  `LXR01`, `LXR02`, `TR-Patches`) → Trennlinie → User-Ordner (alle Ordner aus
  `Documents/SCHLAG/presets`; `USER`, `HRTL DLC` und `UNTZKITS` sind nicht eingebettet
  und erscheinen nur, wenn sie als Ordner im User-Preset-Ordner liegen) → Root-Presets ohne
  Ordner (`Init Kit` zuletzt). Kein
  synthetischer „My Presets“/„User Presets“-Wrapper; jeder Import landet im User-Ordner.
  Davor/danach Prev/Next (`<`/`>`) über die komplette Browser-Reihenfolge inkl.
  Ordnerwechsel (Wrap am Gesamtanfang/-ende). Pattern Sets erscheinen nur im
  SEQ-`LOAD`-Browser (`Pattern Sets` → `Factory`/`User Patterns`), nicht in diesem
  Dropdown. `kitFollow` wird nur hier beim Preset-Wählen ausgewertet (ON lädt zusätzlich
  das zugehörige Pattern, OFF lässt das aktuelle Pattern stehen).
- **Save / Save As** (seit 22.12.2026): KLANG-`polyui::PresetNameDialog` statt nativem FileChooser.
  Save bei User-Preset: Dialog `Save Preset:` (Preset-Key + Description), überschreibt bestehende
  XML in-place; Save As (oder Save bei eingebettetem Kit): Dialog `Save Preset as:` mit
  Folder-Auswahl (Root `Presets` + Unterordner unter `Documents/SCHLAG/presets`, New Folder),
  Name und Description; Validierung wie KLANG, Ordner werden beim Speichern angelegt.
  Description wird als XML-Attribut am `<SCHLAGPRESET>`-Root gespeichert; User-Presets im
  Header-Browser nach `folderKey` gruppiert; Browser-Side-Card (`onEntryExplanation`) und
  Preset-Dropdown-Tooltip (`polyui::HoverExplanationTipController`, Fallback `Load preset`) zeigen
  die Description.
- Header-Regler in dieser Reihenfolge: **TUNE · SMP RATE · FILTER · MASTER**
  - ohne dauerhafte Zahlen, Captions zeigen beim Ziehen den Wert
  - `SMP RATE` (= Master Sample Rate `p114`): Bereich jetzt **1..127** (Minimalwert 1 statt 0,
    0 wird auf 1 geklemmt); Wert 1 links bleibt hörbar; alte Presets/States mit 0 landen auf 1
  - `FILTER` (= `fxFilter`, 0..127, Default 64 = offen): Master-Filter der ENTROPIA-Kette
    (links LP, Mitte offen, rechts HP; Detail-Resonanz `fxFilterReso` auf der FX-Seite)
  - der frühere Morph-Regler in der Titelzeile ist entfernt; Morph bleibt auf der MORPH-Seite
- Pegel-Meter rechts (live: Master-Ausgangs-Peak nach Volume, `getOutputLevel()`); **kein Settings-Zahnrad** mehr (Settings ist ein Tab)
- **MIDI SOLO**-Button im Header (rote Punkt-Anzeige im aktiven Zustand,
  `setRedDotWhenActive(true)`): aktiv spielt das Kanal-1-Keyboard die aktuell
  gewählte Voice mit Keyboard-Pitch und Velocity; der aktive Voice-Tab ist rot
  hervorgehoben (`VoiceTabButton::setMidiSoloHighlight`)
- Klick auf Titel/Untertitel wechselt das Theme (Dark → Mid-Dark → Cream, wie bei KLANG)

### Tab-Zeile
- Tabs: `DRUM 1`, `DRUM 2`, `DRUM 3`, `SNARE`, `CYMBAL`, `HIHAT`, `FX`, `SEQ`, `MORPH`, `SETTINGS`
- Vor `FX`, `SEQ`, `MORPH` sitzt jeweils ein kleiner **Balken-Power-Toggle** (nur Balken, kein Rahmen)
- Jede dieser Seiten hat zusätzlich einen synchronisierten **OFF/ON**-Toggle
- Hairline läuft durch die Tab-Zeile zwischen den Tabs bis zum rechten Rand
- Voice-Tabs leuchten bei Signal kurz auf: kompakter Akzent-Wash (max. 18 px hoch, zentriert,
  gleichmäßig gerundet, kein Rand/Outline/Unterstreichung)

### Themes
- **Mid-Dark** (Standard), **Dark**, **Cream** (intern Paper): helle Texte/Akzente bzw. inverse Farblogik über Design-Tokens
- Wechsel per Klick auf Titel/Untertitel, per Settings-Toggle (`DARK | MID-DARK | CREAM`) oder Mockup-Start mit `--dark` / `--paper` (Default Mid-Dark)
- Theme + Settings-Werte persistieren in `Documents/SCHLAG/ui/gui-state.json`
- `--snapshot <prefix>` rendert alle Seiten in Dark, Mid-Dark und Paper (30 PNGs)
- **Snapshot-Policy:** kein Pixel-Snapshot-Gate/Refresh mehr für die bestehenden KLANG-basierten
  Seiten; Snapshots nur zur Sichtkontrolle neuer/zukünftiger Bereiche (z. B. Sequencer);
  `preview/mockup_settings*.png` und `preview/mockup_morph*.png` bleiben absichtlich alt

---

## 4. Stimmen-Seiten

### Grundaufbau (4 Spalten, Signalfluss)
- **Oben links (Spalten 1+2):** kombinierte, titellose Ton-Karte (Gruppe 8)
  mit Untertiteln `OSC`, `FM`, `MOD`, `CLICK` (gleiche Titelgeometrie wie
  andere Karten). Platzierung engineabhängig: Drum links `OSC`+`FM`, rechts
  `MOD`+`CLICK`; Snare links `OSC`+`CLICK`, rechts `MOD`; Cymbal/Hi-Hat links
  `OSC`+`MOD`, rechts `FM`+`CLICK`. Zweite Blöcke je Engine auf gleicher Höhe
  (Drum FM=CLICK, Cymbal/Hi-Hat MOD=CLICK).
- **Unten links:** `SCOPE` (Spalte 1) und `LFO` (Spalte 2), beide unten
  ausgerichtet; SCOPE-Größe passt sich der LFO-Höhe an.
- **Spalte 3:** `FILTER → AEG` (beide bis zur gemeinsamen Unterkante
  gestreckt, Kurven wachsen mit).
- **Spalte 4:** `<VOICE> MIX → VOICE MIXER` (mit `Load Voice`/`Copy Voice`/
  `Paste Voice` unten).
- **Voice-Engine-Menü:** Klick auf den aktiven Voice-Tab öffnet die Auswahl
  `Drum`/`Snare`/`Cymbal`/`Hi-Hat` (siehe Abschnitt 1); `rebuildVoiceControls()`
  baut die Karten danach passend zur Engine neu auf.

- Leere Sektionen (z. B. `FM` bei Snare) werden ausgeblendet.
- **AEG-Envelope-Grafik** (`CurvePlot` + `schlag::visualcurves::aegGraph`):
  exakte Simulation der Firmware `slopeEg2` auf logarithmischer Zeitachse
  1 ms–30 s, Repeat-Zyklen (Snare/Cymbal) explizit als zusätzliche
  Sample-Punkte, Attack 0 startet bei 0 und erreicht sofort Vollausschlag. Bei
  Hi-Hat: weiße Decay-Closed-Kurve mit roter Decay-Open-Kurve darunter.
- **Filter-Frequenzgang-Grafik** (`CurvePlot` + `filterMagnitude`, 128 Punkte,
  20 Hz–20 kHz logarithmisch, Typ/Freq/Reso der Voice).
- **SCOPE unten links unter der Ton-Karte:** PRE/POST/LFO-Umschalter in der Titelzeile (aktiver
  Modus nur fett, **ohne Unterstreichung**); PRE ist amp-EG-gated, POST zeigt
  den Voice-Block, LFO live; VBlank-gepacte Darstellung (~60 fps,
  120/144/240-Hz-Displays werden entsprechend übersprungen); im LFO-Modus
  sind die Hintergrund-Grafiken (AEG/Filter) pausiert.
- AEG nutzt bei 4 Reglern eine kompakte 4-Spalten-Reihe (unter der Kurve).
- MOD als Unterblock der Ton-Karte: bei Drum/Snare zwei Reihen, bei
  Cymbal/Hi-Hat eine Reihe (Zeilenabstand 6 px).
- Copy/Paste/`Load Voice`-Buttons sitzen unten unter dem `VOICE MIXER` in Spalte 4.
- Buttontexte: **`Copy Voice`** / **`Paste Voice`** (statt `Copy`/`Paste`); Tooltip beider Buttons:
  `Works for same Voice Type.`
- Copy/Paste ist real: kopiert die gemeinsamen Voice-Parameter einer Slot-Gruppe in einen Slot
  mit **derselben Engine** (die Rolle-Parameter sind engine-spezifisch), APVTS + Undo-fähig
  (`Paste Voice`); Paste ist disabled/gedimmt, wenn die Engine nicht passt oder die Ablage leer
  ist. Im Mockup-Modus unverändert visuell. `Load Voice` übernimmt zusätzlich die Engine-Zuordnung
  und Rollenwerte des Preset-Slots. Test: `SCHLAGRender --seqedit` prüft Buttontexte und
  Tooltips; `--engines` prüft Engine-/Rollen-Roundtrip und Load Voice.
- Der frühere `Output`-Parameter (`p215..p220`) ist aus der MIX-Sektion entfernt; das Routing
  läuft über Settings → OUTPUT ROUTING. Ist die Voice auf `Ch3..Ch8` geroutet, ist der Pan-Regler
  deaktiviert/ausgegraut (Alpha 0.35, Slider disabled), bei `Stereo` wieder aktiv.

### Voice Mixer
- 6 vertikale Fader; Captions folgen der Engine: Stock `DR1`, `DR2`, `DR3`, `SNR`, `CYM`,
  `HAT`, neu zugewiesene Slots zeigen den Engine-Kurznamen `DRM`, `SNR`, `CYM`, `HAT`.
- Fader sind direkt die Kit-Volume-Parameter `p88..p93` (Teil des Presets)
- Rechts am Fader (2 px Abstand) eine 2-px-Levelmeter-Linie (`VoiceLevelMeter`, Track-aligned,
  Peak-Hold + Release); die früheren LED-Punkte unter den Fadern sind entfernt
- **Solo-Reihe (25.12.2026):** unter jedem Fader ein `S`-Button (`MacroSixPushButton`, Tooltip
  `Solo voice (Shift-click: multi).`). Normaler Klick = exklusives Solo bzw. schaltet das einzige
  Solo aus; nur Shift-Klick toggelt weitere Stimmen zum Multi-Solo. Solo ist UI-only, nicht im Kit
  gespeichert, lässt Volume-Parameter unverändert und stummschaltet nicht soloierte Stimmen über
  Engine-Fader (`setFader`) inkl. FX-Sends/Direkt-Outs. Mockup-Modus spiegelt die gleiche Logik.
- Klick-Ziehen über die Fader setzt die Lautstärke (`MixerCurveOverlay`); eine gezeichnete
  Pegelkurve fehlt noch (ROADMAP B.3)
- Normaler Zeiger-Cursor (kein Crosshair)

### Hi-Hat-Layout (Hi-Hat-Engine)
- Die alte zweispaltige **HI-HAT-Karte** ist durch die gemeinsame Ton-Karte
  ersetzt: links `OSC` und `MOD` (eine Reihe), rechts `FM` und `CLICK`.
- Der OSC-Untertitel heißt auch auf der Hi-Hat-Seite `OSC` (nicht HI-HAT).
- **AEG** bleibt eine eigene Karte in Spalte 3 mit `Attack`, `Dec CL`, `Slope`,
  `Dec OP` (`Dec OP`-Regler und -Kurve rot); die weiße Decay-Closed-Kurve und
  die rote Decay-Open-Kurve liegen in dieser AEG-Karte.
- `MOD` und `CLICK` stehen auf gleicher Höhe; `SCOPE`/`LFO` in der unteren
  Reihe, `HIHAT MIX`/`VOICE MIXER` in Spalte 4.
- Der Sequencer hat weiterhin 7 Tracks: bei Hi-Hat-Engine in Slot 6 heißen sie
  `CL HH` und `OP HH` (getrennte Trigger 5/6 auf derselben `hatVoice`).

---

## 5. FX-Seite

- Seitentitel und Tab heißen nur noch **FX** (nicht mehr „MASTER FX“).
- Kein äußerer Rahmen, kein Extra-Margin.
- Kartenraster 3 Spalten:
  - obere Reihe: `SENDS`, `DELAY`, `REVERB`
  - untere Reihe: `RING MOD`, `MASTER INSERTS` (umfasst `FILTER` + `DRIVE` + `COMPRESSOR`)
- **SENDS:** Matrix für Delay / Ring / Reverb × 6 Slots (interaktiv: Klick/Drag mit Parameter-Gesten, 18 Send-Parameter `sendDelay1..6`, `sendRing1..6`, `sendVerb1..6` in der APVTS; Handle auch bei Wert 0 sichtbar, aktive Zelle zeigt den Wert, Doppelklick setzt den Default zurück). Spaltenlabels folgen der Engine-Zuordnung (`D1..HH` bei Stock-Slots, sonst `DR`/`SN`/`CY`/`HH`).
- **DELAY:** Type, Sync (Ein/Aus-Button), Time/Beats, Range, Tone, Feedback, Return
  - Sync Off: **Time** (0..127) und **Range** wie gehabt; Sync On: der Time-Platz wird zum
    **Beats**-Knopf (Bar-Anteile `1/32, 1/16, 1/12, 1/8, 1/6, 3/16, 1/4, 1/3, 3/8, 1/2`),
    Delay folgt dem Host-/Sequencer-Tempo; Range ist dabei deaktiviert/gedimmt
  - Parameter: `fxDelaySync` (Choice 0 = OFF + 10 Anteile) → Engine `LXR_FX_DELAY_SYNC`
  - Ping-Pong nutzt im Sync den halben Delay-Buffer als Obergrenze
- **REVERB:** Type, Size, Decay, Tone, Variation, Return
- **RING MOD:** Wave, LFO Wave, Sync, Freq, Return, LFO Rate/Beats, LFO Depth
  - Defaults nach ENTROPIA-Referenz: Wave `RECT` (3), Freq 38 (264 Hz), Return 127, LFO Rate 51 (0,33 Hz), LFO Depth 0 (statischer Ringmodulator)
  - LFO Wave: Sine / Tri / Saw / Square / Random
  - Sync: Ein/Aus-Button; Sync On blendet LFO Rate aus und zeigt **Beats** (dieselbe
    Noten-Divisionen-Liste wie bei `fxRingLfoSync`: 4 BARS … 1/32, inkl. punktiert/triolisch)
  - `LFO Phase`-Platzhalter entfernt
  - Auswahl-Dropdowns der FX-Seite sortieren ihre Einträge (`setSortedItems(true)`)
- **Kein Mix-Regler bei Delay/Reverb/Ring Mod:** Die Sends bzw. `Return` übernehmen die Dosierung.
- **MASTER INSERTS:** eigener Rahmen um `FILTER`, `DRIVE` und `COMPRESSOR`, damit klar ist, dass alle Stimmen durchgehen.
  - Reihenfolge der Kette (auch im Engine-Code `lxr_entropia.c`): **Filter → Drive → Compressor**
  - **FILTER:** Filter (`fxFilter`, 0..127, Default 64 = offen; links LP, rechts HP) und
    Reso (`fxFilterReso`, Default 0); oberste Karte im MASTER INSERTS-Rahmen. Links in der
    Karte steht nur die Erklärung `LP left of centre (low-pass, cuts highs) / HP right of
    centre (high-pass, cuts lows)` direkt neben dem Filter-Regler; beide Regler sitzen
    weiter links neben der Beschreibung.
  - **DRIVE:** Type, Drive, Color, Tone, Level, Mix
  - **COMPRESSOR:** Ratio, Attack, Release, Threshold, Gain, Mix
  - **Mix** steht jeweils unten rechts als Drehregler und ist standardmäßig **0 / aus**

---

## 6. Sequencer / Pattern-Seite (`SEQ`)

- 7 Tracks × 64 Steps; Lane-Labels folgen den Engines der Slots 1..6 (Stock: `DRUM1`, `DRUM2`,
  `DRUM3`, `SNARE`, `CYM`, `CL HH`; neu zugewiesene Slots `DRUM`/`SNARE`/`CYM`/`HIHAT`; Track 7
  `OP HH` bei Hi-Hat in Slot 6, sonst `<Engine-Kurzname> 2`).
- **Dynamische Spaltenbreite** (`PatternPage::visibleSteps()`): 32 Steps (BAR 1/2) solange alle
  Track-Längen ≤ 32, sonst 64 Steps (BAR 1..4); gilt für Grid, Detail-Lane, `stepAt` und
  Bar-Separatoren
- **Step-Geometrie (25.12.2026):** 1-Bar/32 Steps = quadratische Zellen
  (`cellSide = gridW/steps - 1`); 4-Bar/64 Steps = volle Zeilenhöhe (dann höher als breit).
  `laneHeightPx()` folgt der Zellbreite (min. 24), `detailTopPx()`/`detailHeightPx()` werden
  daraus berechnet; die Detail-/Velocity-Zone bleibt kompakt. Step-Flächen flach ohne Verlauf,
  nur Kanten/Bevel leicht plastisch (aktive Kante: dunkle Outline + helle Top-Bevel + dunkle
  Unterkante; inaktive Kante: inactiveBorder + dunkle Top-Kante + bevelTop-Unterkante).
- **Highlight-Panel:** beginnt unter der Optionszeile (`highlightTop = rowShift - 2`, also unter
  `PRESETS CHANGE KITS` / `PRESETS SET NOTES`) und endet oberhalb der Detailzone.
- Links pro Track:
  - Solo-Button `S` und Mute-Button `M` (S links neben M)
  - Length-Box: editierbar per Drag (1..64, 2 px pro Step), ein Undo-Schritt pro Drag;
    Doppelklick (`getNumberOfClicks() >= 2`) setzt auf die Original-Länge des geladenen
    Preset-Patterns zurück (`PresetManager::getProjectTrackLength(project, slot, track)`, 16 bei
    Custom), ein Undo-Schritt
- Solo dimmt nicht-soloierte Tracks; Mute dimmt den Track
- Aktive Steps und Velocity-Balken nutzen neutrale Theme-Farben:
  - Dark: Weiß/Grau
  - Cream: invers dunkel auf hell
  - kein Rot
- Detailbereich:
  - Detail-Tabs links untereinander: `VELOCITY`, `PROB`, `NOTE`, `RATCHET`, `SHIFT` in normaler Buttonhöhe (28 px)
  - `LOCK 1` / `LOCK 2` sitzen unter dem Velocity-Fenster, daneben die Parameter-Auswahlliste für den aktiven Lock
  - `RESET` kompakt oben rechts in der linken Spalte
  - Velocity-Fenster in der Höhe so bemessen, dass es unten bündig mit dem untersten linken Button abschließt
  - Alle Detail-Lanes sind per Drag editierbar: `VELOCITY`, `PROB` (0..100), `NOTE` (0..127),
    `RATCHET` (Flam, 0..5), `SHIFT` (−7..+7), `LOCK 1/2` (Wert 0..127)
  - **Detail-Lane-Malen:** Drag startet überall in der Lane, auch auf inaktiven Steps (solange
    Step-Spalte < Track-Länge); alle überstrichenen Spalten (auch per Interpolation bei schnellem
    Drag) erhalten den Wert an der Mausposition, ein Undo-Schritt pro Geste; inaktive Steps
    speichern den Wert in den Pattern-Bytes und nutzen ihn beim Aktivieren, Balken nur für aktive
    Steps
  - Lock-Zielliste = volle Mod-Target-Liste (229 Einträge inkl. OFF, `src/model/LockTargets.h`,
    aus Firmware `modTargets`/`Cc2Text.c`, engine-abhängige Labels/Gruppen); Ziel-Param 128 (CC2)
    wird korrekt geschrieben; die beiden angehängten Engine-Rollen-Ziele (Choice 227/228) nutzen
    Pattern-Pseudo-IDs 227/246, übersetzt in `lxr_bridge.c` auf Firmware 223/224
  - Detail-Tab-Tooltips für alle Lanes, insbesondere **SHIFT**: negativ = früher (in den
    vorherigen Step hinein), positiv = später (innerhalb des Steps), bis ±7/8 Step (3 Ticks pro
    Stufe bei 24 Ticks/Step, 96 PPQ; Firmware `getShiftValue`/`seq_getShiftFlamPattern`)
  - **NOTE-Wert → Pitch:** `noteLock` Default OFF; Editieren der NOTE-Lane setzt `noteLock`
    automatisch auf OFF, damit die Step-Note hörbar den Pitch steuert (`lockNotes`/NOTE LOCK ON
    bleibt Option, um Kit-Pitch zu erzwingen)
- Transport-/Edit-Buttons oben: Pattern-Dropdown, `<`/`>`, `LOAD`/`SAVE`, `COPY`/`PASTE`,
  `DUPLICATE x2`, `HALVE /2`, `PLAY`, `REC` und `SYNC` sind angebunden; die Pattern-Reihe
  beginnt ganz links am Seitenrand (Dropdown x=0; alle Buttons entsprechend nach links
  verschoben), `SYNC` sitzt hinter `REC`. Die SEQ-Buttons UNDO/REDO sind **entfernt**;
  `COPY`/`PASTE` kopieren den gewählten Pattern-Slot in eine page-lokale Ablage
  (`PASTE` bis zum ersten `COPY` disabled, ein Pattern-Undo-Schritt), `LOAD` öffnet den
  Pattern-Browser (`LOAD PATTERN`-Titel), `SAVE` speichert die aktuellen 64 Slots + Kit-Map als
  User Pattern Set unter `presets/.pattern_sets/` (gleicher Name überschreibt, komplett leeres
  Set wird abgelehnt);
  Pattern-Undo/Redo (Historie max. 32 inkl. 64-Slot-Snapshot + Kit-Map) läuft über Header-Undo/Redo
  (`<`/`>`) auf Page 2 (`PatternPage::undoEdit()/redoEdit()`), sonst APVTS;
  Pattern-Aktionen und Drags erzeugen je einen Undo-Schritt
- **HALVE /2:** Steps außerhalb der Track-Länge werden nicht mehr als aktive Steps gezeichnet
  (`on = inside && isOn`); Daten bleiben wie in `halvePattern` (nur die Anzeige blendet sie aus)
- **SYNC (`seqSync`, Choice OFF/ON, Default ON):** steuert die DAW-Transport-Synchronisation.
  OFF: Host-Playhead/Timeline startet den Sequencer nicht automatisch; `PLAY` läuft mit
  internem Clock auch während die DAW läuft (BPM vom Host wird weiter genutzt); `fxClock`
  folgt nicht dem Host-Transport. ON (Default): Sequencer und FX folgen DAW-Start/Stop und
  PPQ wie zuvor; `internalPlaying` wird verdrängt solange der Host läuft.
- **Preset-Browser / Factory- & User-Bänke:** Eingebettet sind die vier Factory-Bänke
  `ELABS` (11 Kits), `LXR01` (29, ehemals `LXR01 Factory`), `LXR02` (85, ehemals `LXR02
  Factory`) und `TR-Patches` (9, Björn Fogelberg; Sample-Wellen 15..30) = 134 Kits plus
  Init Kit. `USER` (6), `HRTL DLC` (16) und `UNTZKITS` (19) sind
  **nicht** eingebettet (auch nicht in `presets/library/kits.*`) und werden nicht
  automatisch exportiert: Sie sind ausschließlich normale User-Presets aus
  `Documents/SCHLAG/presets/<ordner>/*.xml` und erscheinen nur, wenn sie dort liegen.
  Unter den Factory-Ordnern folgt eine Trennlinie, dann alle User-Ordner aus
  `Documents/SCHLAG/presets` direkt als Root-Ordner (kein „My Presets“-Wrapper) und
  danach die Root-Presets ohne Ordner (Init Kit bleibt letzter Root-Eintrag). Alle Importe
  landen im User-Preset-Ordner `Documents/SCHLAG/presets` und erscheinen dort. Die Slots
  0..134 (`Init Kit` + `kKitData`) bleiben in `PresetManager::getPresets()` stabil;
  `findPresetIndexForEmbeddedKit()` löst Morph-Kit-Indizes auf, `morphKitA`/`morphKitB`
  haben 135 Choices.
- **Hierarchische Unterlisten-Höhe:** Jede geöffnete Ordner-Spalte darf bis zur verfügbaren
  Panelhöhe (nicht nur bis zur Höhe der Root-Liste) wachsen; lange Unterordnerlisten werden
  entsprechend höher dargestellt/gescrollt.
- **Prev/Next im Header:** `<`/`>` laufen über die komplette Browser-Reihenfolge
  (Factory-Ordner `ELABS`/`LXR01`/`LXR02`/`TR-Patches`, User-Ordner, Root-Einträge mit Init Kit) und
  springen am Ordnerende in den nächsten/vorherigen Ordner; am Gesamtanfang/-ende wrappen
  sie.
- **Header-Regel:** `SOLO KEYS` sitzt jetzt direkt hinter dem `HIHAT`-Tab und vor den
  Seiten-Tabs (`FX`, `SEQ`, `MORPH`, `SETTINGS`), alle Tabs rücken entsprechend nach rechts.
- **Pattern-Dropdown:** Auswahl setzt `patternIndex` + `requestPattern(..., true)` sofort;
  `pendingPatternSelection` hält die Auswahl sichtbar, bis die Engine den aktiven Pattern
  meldet (kein Zurückspringen bei stehendem Transport). Prev/Next und `showPattern` nutzen
  denselben Pending-Pfad.
- **REC-Button:** roter Punkt links im aktiven Zustand (`setRedDotWhenActive(true)`, wie LATCH)
- Anzeige: Timer läuft in Plugin-Mode dauerhaft mit 24 Hz; Playhead folgt dem laufenden Transport
  (bei SYNC ON auch bei Host-Transportstart ohne UI-`PLAY`); REC-Noten werden pro Tick sichtbar
  (`cached`-Refresh).
  Pattern-Label zeigt das aktive Pattern, bei ausstehendem Wechsel z. B. `PATTERN 01>02`
  (active>pending, horizontaler Shrink `setMinimumHorizontalScale(0.68)`)
- **Live-Patternwechsel während die Sequenz läuft:** `PatternModel::requestPattern(nr,
  immediate=false)` mit Immediate-Flag (Bit 7 im `select`-Atomic), `takeRequestWithMode` (Audio-
  Thread) und Engine-Aufruf `lxr_seq_set_pattern_immediate`/`LxrEngine::seqSetPatternImmediate`
  (`seq_setNextPattern` + bei laufendem Sequencer `seq_setPendingPatternActive` → sofortiger
  Wechsel + Neustart bei Step 0 statt Warten auf Pattern-Ende). Immediate genutzt von Prev/Next,
  `showPattern` (Preset→Pattern, `PRESET PATTERN`-Selector), `loadProjectPatterns` (request 0) und
  State-Restore (`activePattern`), damit Grid/Anzeige und abgespieltes Pattern auch beim
  Presetwechsel während laufender Wiedergabe übereinstimmen (Test `--seqedit`: TEKKNO → BOOM808
  aktiviert Slot 1 nach einem Audio-Block, Brownie aktiviert Projekt 0 Slot 0 sofort,
  `requestPattern(5,true)` schaltet laufend sofort um)
- **KIT FOLLOW / NOTE LOCK:** zwei Segmentpaare `OFF | ON` in der ersten Kopfzeile der
  SEQ-Seite (Captions `KIT FOLLOW`, `NOTE LOCK`, Tooltips), **Default `KIT FOLLOW` ON,
  `NOTE LOCK` OFF**.
  - `KIT FOLLOW` wird nur in `SchlagEditorComponent::loadPresetAt` (Haupt-Preset-Dropdown/
    Prev-Next/Browser) ausgewertet: ON lädt zusätzlich das dem Preset zugeordnete Pattern
    (`getPatternLocationsForPreset`/`getPatternLocationForPreset`, bei Bedarf `loadProjectPatterns`),
    OFF lädt nur das Kit und lässt das aktuelle Pattern stehen. Der frühere globale Kit-Follow im
    Audio-Thread ist entfernt.
  - Pattern-Laden/-Wechsel im SEQ (`LOAD`, Pattern-Dropdown, `<`/`>`, `PRESET PATTERN`,
    `patternSetLoaded`) ändert **nie** das Kit; `showPattern(slot)` hat keinen Kit-Follow-Schalter
    mehr, `requestPattern(nr, immediate)` keinen Suppress-Parameter.
  - `NOTE LOCK` (OFF): Step-Notes steuern den Pitch; NOTE-Lane-Edit setzt `noteLock` automatisch
    OFF. Nur bei ON gehen alle Step-Notes als 60 an die Engine (`schlag::lockNotes`); Ändern der
    Option markiert alle Patterns dirty.
  - Kit-Map wird im Host-State als `<PATTERN_KITS>` (64 Indizes) gespeichert/geladen.
  - Pattern-Set-Laden ist undo-fähig (`beginEditAll()`); Undo per Header-`<` auf Page 2 stellt
    Patterns + Kit-Map + `loadedProject` wieder her.
- **LOAD-Browser:** öffnet im Pattern-Modus (`LOAD PATTERN`-Titel) Presets mit zugeordneten
  Patterns (inkl. importierter User-Presets) und den Ordner `Pattern Sets` mit Unterordnern
  `Factory` (die 10 eingebauten Sets) und `User Patterns` (importierte LXR-01-Sets + per `SAVE`
  gespeicherte Sets). Set-Namen tragen die Pattern-Anzahl im Namen, kein Untertitel `N patterns`
  mehr. `SAVE` schreibt die aktuellen 64 Slots + Kit-Zuordnung als User Pattern Set unter
  `Documents/SCHLAG/presets/.pattern_sets/<Name>/` (Name.txt + `NN-.PAT`/`NN-.SND`-Kitmarker;
  gleicher Name überschreibt; komplett leeres Set wird abgelehnt).
- **Preset → Pattern:** Pattern-Sets gibt es 10 Mal als Factory-Sets (7 importierte ELABS-RLX-Projekte +
  ELABS mit 6 Kits TEKKNO/BOOM808/ELECTRO/LOFIDUST/INDUSTRL/MINIMAL + ENTROPIA mit NTRPBT1 +
  INIT mit dem Init-Kit-Pattern in Slot 0) sowie
  importierte/gespeicherte User Pattern Sets. Kit-Presets mit passendem Pattern (über
  `kProjectKitNames`, case-insensitiv) laden bei KIT FOLLOW ON über das Haupt-Preset-Dropdown
  (oder `<`/`>`) automatisch das zugehörige Set und zeigen den Slot
  (`PresetManager::getPatternLocationsForPreset` liefert ALLE nicht-leeren passenden Slots, kein
  Fallback auf leere; `getPatternLocationForPreset` = `locations.front()`);
  `CHAPA/CONCRETO/FERRUGEM/MADRUGA` haben kein Pattern (die 9 TR-Patches-Kits haben
  keine Pattern-Set-Zuordnung). Statistik der 125 ELABS/Factory-Kits: 39× genau 1 Pattern,
  11 Einträge (6 Kit-Namen: Badonka, Dubees, Faxmach, Loadin, Robowasp, VHS; teils doppelte
  Preset-Namen) → 2-3 Patterns, 75 → keins; Badonka: 3 Patterns (FACTORY 3 Slot 4,
  FACTORY 4 Slot 2, FACTORY 5 Slot 13), die anderen 5 je 2; LXR01 Factory (SDCARDIMAGE):
  28 ohne Pattern, nur `Electro` matcht auf ELABS ELECTRO; LXR02 Factory: 31×1, 11×mehrere,
  43×keine; ELABS 7×1 + 4×keine. Die Pattern-Sets enthalten zusätzlich Kit-Namen der
  User-Bänke (HRTL DLC 16×1; UNTZKITS 16×1 + 3× Inkit-Platzhalter; USER 6×keine);
  Pattern-Kit-Follow greift dafür nur, wenn die passenden XML-Presets im User-Ordner
  liegen. Innerhalb desselben Projekts wird nur der Slot gewechselt
  (Bearbeitungen bleiben erhalten); Set-Load und `loadedProject` sind undo-fähig.
- **`PRESET PATTERN`-Button (SEQ-Seite):** nur sichtbar, wenn dem Preset >1 Pattern zugeordnet ist
  (`PatternPage::setPresetPatternChoices/clearPresetPatternChoices`, Text z. B.
  `FACTORY 3  P05  (1/3)`). Klick zyklisiert durch alle zugeordneten Patterns: lädt bei Bedarf
  das jeweilige Projektset (undo-fähig via `loadProjectPatterns`) und zeigt den Slot, ohne das
  gewählte Preset-Kit zu ändern. `loadPresetAt` setzt die Choices bei jedem Preset-Laden bzw.
  leert sie, wenn keins vorliegt; `patternSetLoaded` leert sie ebenfalls.
- Tests: `SCHLAGRender --seqedit` (Detail-Roundtrip, Detail-Lane-Malen auf inaktivem Step, volle
  Lock-Liste, Track-Länge inkl. Doppelklick auf Original-Länge, dynamische Spaltenbreite 32/64
  (Step 10 ↔ nach Länge 33 Step 21), Pattern-Undo/Redo, Pattern-Set-Load Undo/Redo,
  NOTE-Lane-Edit → Note ~114/noteLock=0, REC-Capture, Preset → Pattern inkl. ELABS/ENTROPIA,
  Badonka → 3 Patterns, Browser-Callback Preset → FACTORY 3 Slot 4, Selector-Button
  `(1/3)` → `(2/3)` FACTORY 4 Slot 2 → `(3/3)` FACTORY 5 Slot 13 → Wrap `(1/3)`, Kit Follow nur
  aus dem Haupt-Dropdown: ON lädt Pattern, OFF lässt das Pattern stehen; Pattern-Laden im SEQ
  (`LOAD`/Pattern-Dropdown/Preset im LOAD-Browser) ändert das Kit nicht; COPY/PASTE eines
  Pattern-Slots inkl. Undo und deaktiviertem PASTE; LOAD/SAVE-Buttons und SAVE-Dialog; Live-
  Patternwechsel während laufender Sequenz: TEKKNO → BOOM808 aktiviert Slot 1 nach einem
  Audio-Block, Brownie aktiviert Projekt 0 Slot 0 sofort, `requestPattern(5,true)` schaltet
  laufend sofort um); `--presets` erwartet 10 Projekte und prüft `saveUserPatternSet`
  (User-Pattern-Set-Roundtrip, gleicher Name überschreibt, leeres Set abgelehnt) sowie den
  User-Sample-Fallback (`Acid`: p2/p4/p21 = 0, keine eingebetteten Kits mit Wave > 5).

---

## 7. Morph-Seite

- Karten: `KIT A`, `KIT B`, `RANDOM` (alte MORPH-Karte umbenannt) + volle Breite
  `VOICE MORPH`
- Dropdowns stehen oben in den Karten; das `PRESET`-Label über dem Dropdown ist entfernt
- `<` / `>`-Buttons sitzen direkt nebeneinander rechts neben dem Dropdown; Klick setzt den
  Morph-Regler auf 0 (wie auch ein Wechsel von Kit A über den Regler bzw. das Laden eines neuen
  Kit-A-Presets)
- Kit-A/B-Auswahl enthält 135 eingebettete Kits (Init Kit + 134 Factory-Kits aus ELABS/LXR01/LXR02/TR-Patches); eigener
  Browser nur im Header
- Select-Regler unter dem Dropdown
- **Kit-A-Overlay** (UI-only, klickdurchlässig, über dem Kit-A-Dropdown): zeigt `RANDOM` nach
  einem Würfelwurf bzw. `Saved Morph Kit` nach `Save Morph to Kit A`; verschwindet beim
  Laden/Wechsel von Kit A und beim Header-Presetload
- **RANDOM-Karte:** enthält nur den mittig sitzenden Würfel-Button mit Caption `I FEEL LUCKY`
  und darunter die Voice-Schalter-Reihe (`Selected Voices`; Labels folgen der Engine-Zuordnung:
  Stock `DR1`, `DR2`, `DR3`, `SNR`, `CYM`, `HAT`, neu zugewiesene Slots `DRM`/`SNR`/`CYM`/`HAT`).
  Die Schalter sind einzelne OFF/ON-Buttons (Default alle OFF), kein Solo/Ctrl/Shift-Toggle
  mehr, und filtern ausschließlich den Würfel (`morphVoice1..6`); alle aus = keine Voice wird
  gewürfelt. Klick-Drag über die Reihe malt denselben Zielzustand (an bzw. aus) über alle
  überstrichenen Buttons; ein Klick/Zug = ein Undo-Schritt `"Random Voices"`. Sie haben keinen
  Einfluss auf Morph oder `Save Morph to Kit A`.
- **VOICE MORPH-Karte (volle Breite):** links der Master-Regler mit rotem
  Label `Master`, daneben die 6 Voice-Regler (Labels engine-abhängig, Stock `DR1..HAT`);
  die früheren Ziel-Buttons `KIT B`/`PRESET` über den
  Voice-Reglern sind entfernt (alle Regler zielen immer auf die gewählte embedded `KIT B`).
  Unter dem Master steht `Save Morph to Kit A` (`(12,150,112,28)`).
- **Master + Voice-Morph:** Master (`morph`, Default 0) bewegt alle sechs `voiceMorph1..6`
  (0..100 %, Default 0) gemeinsam 0→100; einzelne Voices können danach abweichen oder bei
  Master 0 allein gemorpht werden. Non-voice/shared Parameter folgen Master, Voice-Parameter
  ihrem `voiceMorphN`. `morphOn` schaltet Morph global ein/aus; die erste Bewegung von Master
  oder einem Voice-Regler nach `Save Morph to Kit A` schaltet `morphOn` wieder ON.
- **`I feel lucky` (Würfel):** generiert nach CLATTER-Archetyp-Rezepturen einen musikalisch
  begrenzten Zufalls-Kit (Decay-/Volume-/Drive-/Resonanz-/FM-/Transient-Limits, `Velocity >
  Volume`, `morph=0`, `voiceMorph1..6=0`) für die in der RANDOM-Karte ausgewählten Voices;
  nur aktiv, wenn `morphOn` ON ist (sonst deaktiviert/abgedimmt), ein Undo-Schritt
  `"I feel lucky"`
- **`Save Morph to Kit A`** (ersetzt `SAVE MORPH AS NEW PRESET`): backt den aktuellen Morphstand
  (Master + `voiceMorphN`, alle nach `KIT B`) in die Kit-A/p-Parameter, setzt Master und
  `voiceMorph1..6` auf 0 und `morphOn=0`, erzeugt **kein** neues User-Preset und lässt den
  Header-Presetnamen unverändert; eigene Undo-Transaktion. Nach dem Save schaltet die erste
  Bewegung von Master oder einem Voice-Regler `morphOn` automatisch wieder ON
- **Morph springt auf 0:** bei Würfelwurf (`morph` + `voiceMorph1..6`), beim Laden eines neuen
  Kit-A-Presets (`morph` + `voiceMorph1..6`) und bei `<` / `>` der Kit-Karten

---

## 8. Settings-Seite

- Erste beiden Sektionen stehen **links-rechts nebeneinander** (Settings-Karten passen vollständig
  in die Seitenhöhe, untere Ränder sichtbar; Toggles sind schmaler als die volle Sektionsbreite):
  - links: `GENERAL`
  - rechts: `OUTPUT ROUTING`
- `GENERAL` (344×232):
  - `THEME` mit Segment-Toggle `DARK` / `MID-DARK` / `CREAM`
  - `USER FOLDER` mit `RESCAN FOLDER` und `OPEN FOLDER` nebeneinander
  - `IMPORT PRESETS` direkt darunter: `IMPORT PRESET` / `IMPORT FOLDER` / `IMPORT LXR-01` (Auswahl
    Preset-XML/.SND, Ordner inkl. `.PAT`-Projekte, LXR-01/Catalyst-SD-Ordner) und Hinweiszeile
    `Import: .xml/.snd, folders, LXR-01 - WAVs: SCHLAG/samples`
  - `SAMPLE IMPORT` darunter mit `SCAN SAMPLE FOLDER` (kein Sample-Import mehr): `Documents/SCHLAG/samples` wird
    automatisch angelegt und beim Pluginstart auf WAV-Änderungen gescannt; der Button rescannt
    den Ordner manuell. Sample-Referenzen in Presets/State stehen zusätzlich als Dateiname
    (`sampleRefs`), fehlende Samples zeigen das Overlay `MISSING SAMPLE` (Ersatzsample wählen
    oder Cancel = unzugewiesen).
  - **kein Pfad** zum User-Ordner wird angezeigt
- `OUTPUT ROUTING`:
  - 6 Zeilen `Voice 1..6` mit Segment-Toggle `Stereo` / `Ch3..Ch8` (Parameter `voiceOut1..6`,
    Default Stereo)
  - tatsächliches Multi-Out: Hauptbus `Output` Stereo (Ch1/2) + 6 optionale Mono-Busse
    `Drum 1`, `Drum 2`, `Drum 3`, `Snare`, `Cymbal`, `Hihat` (Ch3..Ch8, Default inaktiv; im Host
    z. B. Bitwig als Additional Outputs/Chains aktivierbar); ist der Zielbus im Host inaktiv,
    fällt die Voice in den Stereomix zurück
  - kein `ROUTING MODE`-Platzhalter und keine Erklärtexte mehr
- `MIDI` (volle Breite, unter den beiden Karten, 704×180):
  - linke Spalte: `INPUT START NOTE` mit Segment-Toggle `C1` / `C2` / `C3` / `C4` (MIDI
    36/48/60/72, Default C1); Hinweis `Channel 1 pads: DR1 DR2 DR3 SNR CYM HH CL HH OP`;
    `INPUT PAD LAYOUT` mit Segment-Toggle `White + Black` / `White only` (White only: weiße
    Tasten-Offsets 0,2,4,5,7,9,11 für Voices 0–6; Kanäle 2–8 bleiben chromatisch pro Voice);
    Hinweis `White only: C D E F G A B`
  - rechte Spalte: `MIDI OUTPUT` mit Toggle `OFF | ON` (Parameter `midiOut`, Default OFF, in
    `gui-state.json` persistiert); sendet die Sequencer-Noten (Note On/Off mit Step-Note und
    -Velocity) als Host-MIDI-Output, beim Abschalten All Notes Off
- `CREDITS` (zweispaltig, 680 px breit):
  - linke Spalte:
    - `SCHLAG v1.1.2`
    - klickbarer Projekt-Link `https://github.com/studioBischof/SCHLAG` (eigene Projektseite;
      öffnet GitHub im Standardbrowser, Tooltip `Open SCHLAG on GitHub`; Landing Page `docs/index.html`)
    - `THANKS TO THE OPEN SOURCES FROM`
    - `Erica Synths - LXR-02 firmware (GPL-3.0)`
    - `Brendan Clarke - LXR Catalyst Edition firmware`
    - `ELABS RLX / EntropiaLabs - original LXR-02 port`
    - `CLATTER - random kit archetype recipes (GPL-3.0)`
    - `Björn Fogelberg - TR-707/808/909 patches + samples`
    - `https://github.com/clickysteve/clatter`
  - rechte Spalte (`LICENSE`-Überschrift):
    - `AGPL-3.0 - free and open source`
    - `Engine: GPL-3.0-only (Erica Synths terms)`
    - `JUCE: AGPL-3.0 or commercial`
    - `KLANG UI kit: AGPL-3.0`
    - `Full terms: LICENSE + NOTICE.md in the repository`
- Theme + Settings-Auswahl (`midiStartNote`, `midiPadKeyLayout`, `midiOut`, `voiceOut1..6`;
  9 Einträge) persistieren in
  `Documents/SCHLAG/ui/gui-state.json` (unbekannte JSON-Properties bleiben erhalten); ein vom Host
  geladener Projekt-State gewinnt danach
- Hinweis: `preview/mockup_settings*.png` bleiben gemäß Snapshot-Policy bewusst alt (kein
  Pixel-Gate/Refresh für Bestandsseiten); Sichtkontrolle nur für neue Bereiche

---

## 9. Bewusst zurückgestellt / nicht im aktuellen Stand

- **Separate Step-Seite** (Rechtsklick/Long-Press auf einzelnen Step mit 3 Ansichten) → wird nicht gebraucht; Einzelstep-Bearbeitung läuft über die Detail-Leiste unter dem Pattern.
- **Offene Pakete** (Details/Reihenfolge in `docs/ROADMAP.md`):
  - B.3 `MixerCurveOverlay` (Pegelkurve zeichnen), B.4 Levelmeter-Entscheidung (pre-/post-Volume)
  - C Sequencer-Vollausbau: C.1–C.6 erledigt 21.12.2026 (Detail-Lanes inkl. voller Lock-Liste
    und Detail-Lane-Malen auf inaktiven Steps, Track-Length inkl. Doppelklick auf Original-Länge,
    Pattern-Undo/Redo, Pattern-Set-Laden undo-fähig, Playhead/Pattern-Anzeige inkl.
    Host-Transportstart und REC, Kit Follow nur aus dem Haupt-Preset-Dropdown (ON lädt das
    zugehörige Pattern, OFF lässt es stehen; Pattern-Laden im SEQ ändert das Kit nie) + Note Lock
    (Default `noteLock` OFF), automatische Preset-Patterns/10 Factory-Pattern-Sets + importierte/
    gespeicherte User-Pattern-Sets inkl. Mehrfach-Pattern-Zyklus per SEQ-Button
    `PRESET PATTERN`, `LOAD`-Browser (`Factory`/`User Patterns`), `SAVE` für User-Pattern-Sets,
    Pattern-`COPY`/`PASTE`; UI-/Seq-Fixes: dynamische Spaltenbreite 32/64, Header-Undo/Redo
    auf Pattern-Historie, Shift-Tooltips, HALVE-/2-Anzeige, REC-Rotpunkt); **C.7 evtl. später =
    zurückgestellt/optional, nicht aktuell priorisiert** (User-Entscheidung 22.12.2026): Song-Modus,
    PERF-Seite (Euclidean/Shuffle-UI), Copy/Clear-Seite, Maestro (Variationen/Fills/Moves),
    großer Pattern-/Projekt-Browser
  - D Presets: Factory-Preset-Kuration, Preset-Umfang (Patterns?), Umbenennen, ELABS-Live-Rescan
    (Save/Save As mit KLANG-`PresetNameDialog`, Description und Folder-Auswahl ist umgesetzt,
    22.12.2026; Preset-/Ordner-Import, `IMPORT LXR-01` und Re-Import-Idempotenz umgesetzt)
  - E Release/Mehrinstanz: **Mehrinstanz-Isolation ist umgesetzt (E.1, 22.12.2026: Engine als
    eingebettete `lxr_engine.dll`, private DLL-Kopie pro Instanz unter `%TEMP%/SCHLAG/engines/`,
    Test `--multiinstance`)**; **Release-Zip 0.2.0-alpha enthält `LICENSE` + `NOTICE.md`
    (Version 0.2.0-alpha)**; Endnutzer-Manual als `docs/SCHLAG-Manual.md` umgesetzt; offen/optional
    bleibt `pluginval` (E.2).
    Dedizierte Tests für Multi-Out/Dice/Save/Persistenz/Pan-Dimmen sind
    vom User als „im Stand so ok und abgenommen“ akzeptiert (22.12.2026).
  - **Bewusst offen/akzeptiert (Audit-Punkte, nicht geändert):** `SeqClock`-Shuffle und
    Large-Locate-Skip (O(steps)-Fast-Forward, Messung `--skipbench`), `fxSetMode`-Memset,
    `SafetyStage`, fehlende MIDI-Note-Off-Behandlung (One-Shot-Drums), CLAP-Bus-Wrapper.
    Doku-/Verhaltensstand bleibt wie im Audit vermerkt; keine Korrektur eingeplant.
- **Landing Page:** `docs/index.html` (Mid-Dark-Optik wie KLANG, Theme-Switch Dark/Mid-Dark/Cream,
  Screenshots `docs/screenshot-{dark,middark,cream}.png`, v1.1.2-Stand mit kombinierter
  Ton-Karte in Screenshot/Feature-Boxen, `.nojekyll`, Links auf
  `https://github.com/studioBischof/SCHLAG`); Repo wird dorthin gepusht.
- **Große Kit-/Pattern-Bibliothek:** umgesetzt als KLANG-`BrowserPopup` mit 134 eingebetteten
  Factory-Kits (135 inkl. Init Kit), 10 Factory-Pattern-Sets (7 importierte + ELABS + ENTROPIA +
  INIT mit dem Init-Kit-Pattern, das beim Start bereits im Sequencer liegt) und
  importierten/gespeicherten User-Pattern-Sets (`Pattern Sets` → `Factory`/`User Patterns`);
  Suche/Favoriten/Tags/Import bleiben offen (ROADMAP D).
- **Init-Kit-Pattern (24.12.2026):** Eingebettetes Factory-Projekt `INIT` (Slot 0 = Kopie des
  ersten ELABS-Patterns, übrige Slots leer; Kit-Zuordnung `Init Kit`, `presets/elabs_patterns.bin`
  + `PatternLibraryData.h` neu erzeugt, `kProjectCount=10`). `Init Kit` ist über
  `getPatternLocationsForPreset` mit `INIT` Slot 0 verknüpft; `SchlagAudioProcessor` lädt es beim
  Konstruktor in den Sequencer (`clearHistory()`), Host-State-Restore überschreibt es. `--seqedit`
  prüft Start-Pattern, Init-Kit-Zuordnung und 10 Factory-Sets; 25 Gates grün.
- **User-Sample-Oszillatorwellen:** inzwischen als Catalyst-Edition umgesetzt (9 eingebettete
  Catalyst-WAVs + 16 eingebettete TR-Patches-WAVs, Sample-Wiedergabe im Engine-Oszillator,
  `Documents/SCHLAG/samples` für eigene WAVs; Details `docs/CATALYST-FEATURES.md` §4a und
  TR-Patches-Bullet oben). Importierte/gespeicherte Kits und Presets tragen Sample-Referenzen
  zusätzlich als Dateinamen (`sampleRefs`).

---

## 10. Offene Punkte aus der bestehenden LXR-02-Software

1. **Sequencer-Erweiterungen** (C.1–C.6 erledigt 21.12.2026: Detail-Lanes inkl. Malen auf
   inaktiven Steps, Track-Length inkl. Doppelklick auf Original-Länge, Pattern-Undo/Redo,
   Pattern-Set-Laden undo-fähig, Playhead/Pattern-Anzeige, Kit Follow nur aus dem
   Haupt-Preset-Dropdown (Default ON; Pattern-Laden im SEQ ändert das Kit nie), Note Lock
   (Default OFF; NOTE-Lane-Edit setzt OFF) inkl. `<PATTERN_KITS>`,
   Preset → Pattern mit Pattern-Sets inkl. Mehrfach-Pattern-Auswahl `PRESET PATTERN` und
   User-Pattern-Sets (`LOAD`/`SAVE`/`COPY`/`PASTE`);
   dynamische Spaltenbreite 32/64, Header-Undo/Redo auf Pattern-Historie, Shift-Tooltips,
   HALVE-/2-Anzeige, REC-Rotpunkt; C.7 / ROADMAP C ist zurückgestellt/optional, evtl. später):
   Song-Modus, PERF-Seite (Euclidean/Shuffle), Copy/Clear-Seite für Tracks/Patterns, Maestro
   (Variationen, Fills, Moves), großer Pattern-/Projekt-Browser inkl. Lock Kit.
2. **Kit-/Pattern-Bibliothek:** Suche, Favoriten, Tags, Live-Import (ROADMAP D).
3. **Parameter-Locks:** vollständige Mod-Target-Zielliste umgesetzt (C.1: `src/model/LockTargets.h`,
   229 Einträge inkl. OFF aus Firmware `modTargets`/`Cc2Text.c` + Engine-Rollen-Ziele); Lock-Edit im Seq per Drag.
4. **FX:** Sends-Matrix ist interaktiv umgesetzt; tote Regler (`fxVerbType`, `fxDriveBias`,
   `fxCompKnee`) wurden entfernt; Master-Filter (`fxFilter`/`fxFilterReso`) und Delay-Sync
   sind umgesetzt (Header/FX-Seite, Sync-Toggle + Beats auch für Ring-LFO und Voice-LFO).
5. **Output-Routing:** Multi-Out ist umgesetzt (Hauptbus Stereo + 6 optionale Mono-Busse
   Ch3..Ch8, Settings → OUTPUT ROUTING); Legacy `p215..p220` auf Stereo 1 normalisiert.
6. **Settings:** Rescan-Funktion real angebunden; Output Routing + MIDI INPUT + Theme in
   `gui-state.json` persistent.
7. **Engine-Anbindung:** umgesetzt (VST3/CLAP/Standalone mit LXR-02-C-Engine, APVTS, Sequencer);
   **Mehr-Instanz-Isolation ist umgesetzt (E.1, 22.12.2026: Engine als eingebettete
   `lxr_engine.dll`, pro Instanz private Kopie nach `%TEMP%/SCHLAG/engines/`, Test
   `--multiinstance`)**; **Release 0.2.0-alpha ist gepackt (`LICENSE`/`NOTICE.md` im ZIP)**;
   Endnutzer-Manual `docs/SCHLAG-Manual.md` umgesetzt; offen/optional bleibt `pluginval` (E.2).

---

## 11. Wichtige Dateien

- `src/Main.cpp` – nur noch `SCHLAGMockup`-App (UI-Referenz/Snapshots)
- `src/PluginProcessor.h/.cpp` – Processor, APVTS, Multi-Out-Busse, State; MIDI Output
  (`producesMidi() == true`, Sequencer-Noten aus der Engine-Queue als Host-MIDI-Out, All Notes
  Off beim Abschalten); Kit Follow wird nicht mehr im Processor ausgewertet (nur Editor)
- `src/PluginEditor.h/.cpp` – Editor, Skalierung, Theme-Persistenz
- `src/SchlagParameters.*`, `src/SchlagData.h`, `src/PresetData.h`, `src/PatternLibraryData.h`
- `src/engine/*` – `LxrEngine` (inkl. `seqSetPatternImmediate`/`lxr_seq_set_pattern_immediate`,
  MIDI-Out-Queue `resetMidiOut`/`popMidiOut` via `lxr_midi_out_*`/`usb_sendMidi`, Per-Slot-
  Engines `setVoiceEngine`/`getVoiceEngine` und Fader; lädt pro Instanz eine private Kopie der
  eingebetteten `lxr_engine.dll` aus `%TEMP%/SCHLAG/engines/`), `LxrResampler` (10 Kanäle),
  `SeqClock`; `engine/**` C-Engine (**49** Quellen, inkl. `VoiceSlot.c`/`VoiceCommon.h`/
  `VoiceSlot.h`; als `lxr_engine_dll` SHARED gebaut, `engine/lxr_dll_anchor.c`, per
  `tools/embed_binary.py` als `LxrEngineDllData.cpp` eingebettet)
- `src/model/*` – `PatternModel` (inkl. Pattern-Undo/Redo, `kitPresets`, `loadedProjectIndex`,
  `requestPattern(nr, immediate)`, `takeRequestWithMode`), `LockTargets.h` (229
  Lock-Ziele aus Firmware `modTargets` inkl. zwei angehängter Engine-Rollen-Ziele),
  `VoiceEngines.h` (Engine-IDs, Rollentabelle, Labels, Defaults/Reset), `VoiceDestinations.h`
  (engine-abhängige Ziel-/Label-/Sanitize-Logik), `PresetManager` (inkl. `loadProjectPatterns`,
  `loadPatternKit`, `findPresetIndexByName`, `getProjectTrackLength` (Original-Track-Länge des
  Preset-Patterns, 16 bei Custom), `getPatternLocationsForPreset` (alle nicht-leeren
  passenden Slots) / `getPatternLocationForPreset` (`locations.front()`)/ `PatternLocation`,
  `saveUserPreset(name, apvts, description={}, folderKey={})`,
  `saveUserPresetToFile(file, name, apvts, description)`, `saveUserPatternSet(name, model)`,
  `importPresetFile`, `importFolder`, `importLxr01Folder`, `makeImportedPresetXmlFromLxrKit`
  (User-Sample-Wave-Fallback auf Sine + Description-Warnung), `getUserFolder()/.pattern_sets`
  als User-Pattern-Set-Ablage (`name.txt` + `NN-.PAT` + `NN-.SND`-Kitmarker), `PresetInfo` mit
  `folderKey` + `description` (XML-Attribut am `<SCHLAGPRESET>`-Root), rekursiver
  User-Preset-Scan), `Morph`, `VoiceGroups`, `Routing`, `GuiState` (inkl. `midiOut`),
  `RandomKit`
- `src/ui/*` – `SchlagEditorComponent`, `HeaderBar`, `VoicePage`, `MixerSection`, `FxPage`,
  `SeqPage`, `MorphPage`, `SettingsPage`, `Snapshot`, `SchlagLogo`,
  `SchlagGraphWidgets.*` (AEG-/Filter-`CurvePlot`, `ScopeSection`, `ScopeWaveform`,
  `ScopeVBlankPacer`), `src/model/VisualCurves.h` (reine Kurvenmathematik);
  Save-Dialoge via
  `polyui::PresetNameDialog` (`external/KLANG/shared/core/ui/PresetDialog.h`), Preset-Tooltip via
  `polyui::HoverExplanationTipController` (`ui/ExplanationTooltip.h`)
- `tools/gen_mockup_data.py`, `tools/gen_preset_data.py` (erzeugt `PresetData.h` inkl.
  User-Sample-Wave-Fallback auf Sine, `PatternLibraryData.h`, `presets/library/patterns.bin`,
  `presets/elabs_patterns.bin`),
  `tools/import_lxr_library.py`, `tools/embed_binary.py` (erzeugt `LxrEngineDllData.cpp` aus
  `lxr_engine.dll`), `tools/compare_snapshots.ps1` – Generatoren/Snapshot-Gate
- `CMakeLists.txt` – Targets `lxr_engine_dll` (SHARED, eingebettet), `SCHLAG_VST3`,
  `SCHLAG_Standalone`, `SCHLAG_CLAP` (Option `SCHLAG_CLAP`), `SCHLAGRender`, `SCHLAGTests`,
  `SCHLAGMockup`; Projektversion 1.1.4; nutzt den gepinnten KLANG-Submodul
  `external/KLANG` (`60cccb9`, KLANG v1.7.3, UI API 2 / `schlag_ui`; `-DKLANG_DIR=../KLANG` für lokale Entwicklung)
- `docs/index.html` + `docs/screenshot-{dark,middark,cream}.png` +
  `docs/.nojekyll` - Landing Page
  (GitHub Pages, Mid-Dark-Optik wie KLANG, Theme-Switch, v1.1.4-Features in den Feature-Boxen inkl. ALLY/MCP/User-Texte)
- `docs/SCHLAG-Manual.md` – vollständiges Referenzhandbuch (Oberfläche, Voices, Sequencer, FX,
  Morph, Settings, MIDI/Multi-Out, Import, Engine-Hinweise, Quellen)
- `preview/` – Snapshots:
  - `mockup_drum1..3`, `mockup_snare`, `mockup_cymbal`, `mockup_hihat`
  - `mockup_fx`, `mockup_seq`, `mockup_morph`, `mockup_settings`
  - jeweils Dark, `*_middark.png` und `*_paper.png` (30 PNGs);
    `mockup_settings*.png` und `mockup_morph*.png` bleiben bewusst alt (Snapshot-Policy, ROADMAP §0)
- `src/RenderTest.cpp` – `SCHLAGRender`-Testmodi, u. a. `--engines` (Per-Slot-Engines,
  Rollen-Mapping, Audio, Mehrfach-Engines, Preset-/State-/Load-Voice-Roundtrip,
  engine-abhängige Labels/Locks, Solo-Buttons + Solo-Audio), `--graphs` (AEG-/Filter-Kurvenmathematik
  inkl. Attack 0, Repeat-Zyklen, log-Zeitachse; Live-PRE/POST/LFO-Scope-Capture),
  `--skipbench` (SeqClock-Large-Locate-Benchmark, diagnostisch), `--seqedit` (Paket C.1–C.6, Detail-Lane-
  Malen auf inaktivem Step, Preset → Pattern inkl. Badonka 3 Patterns + `PRESET
  PATTERN`-Zyklus `(1/3)→(2/3)→(3/3)→(1/3)`, p114, Copy/Paste-Voice-Buttontexte/-Tooltips,
  `noteLock` Default OFF + NOTE-Lane-Edit, Track-Length-Doppelklick, dynamische Spaltenbreite
  32/64, Kit Follow nur aus dem Haupt-Dropdown (ON lädt Pattern, OFF lässt es stehen),
  Pattern-Laden im SEQ (`LOAD`/Pattern-Dropdown/Preset im LOAD-Browser) ändert das Kit nie,
  COPY/PASTE eines Pattern-Slots inkl. Undo/deaktiviertem PASTE, LOAD/SAVE-Buttons + SAVE-Dialog,
  Live-Patternwechsel während laufender Sequenz: TEKKNO → BOOM808 Slot 1 nach einem Audio-Block,
  Brownie Projekt 0 Slot 0 sofort, `requestPattern(5,true)`, Save-As öffnet `PresetNameDialog`,
  Name+Description-Felder, Accept schreibt XML, Save-Dialog zeigt gespeicherte Description und
  aktualisiert in place), `--multiinstance` (zwei LxrEngine + zwei SchlagAudioProcessor
  gleichzeitig isoliert, Temp-Kopien entfernt), `--state` (inkl. `<PATTERN_KITS>`-Roundtrip),
  `--morph`, `--voiceclip`, `--seq`, `--fx`, `--midiinput`, `--presets` (10 Projekte,
  Description/Folder-Roundtrip, XML-Attribut, In-place-Description-Update, Ordner bleibt,
  `saveUserPatternSet`-Roundtrip/Überschreiben/leere Ablehnung, LXR-01-Import/Idempotenz,
  User-Sample-Wave-Fallback inkl. `Acid`), `--presetbrowser`; `--import-lxr01 <folder> [subfolder]`
  importiert einen echten LXR-01/Catalyst-SD-Ordner
- `tests/PatternModelTest.cpp` – `SCHLAGTests` (5280 Checks, 0 failed, inkl. `testUndoRedo`)
- `docs/RELEASE-NOTES-1.1.2.md` – Release Notes 1.1.2; `docs/RELEASE-NOTES-1.1.1.md` – Release Notes 1.1.1; `docs/RELEASE-NOTES-1.1.md` – 1.1; `docs/RELEASE-NOTES-1.0.md` und
  `docs/RELEASE-NOTES-0.2.0-alpha.md` archiviert
- Referenzprojekt: `../LXR-02` (Rust-Port, u. a. `src/editor.rs`, `src/editor/*.rs`, `src/entropia.rs`, `engine/lxr_entropia.c`)
- Designbibliothek: `external/KLANG/shared` (Widgets, DesignTokens, Themes); der
  Submodul-Pin ist `60cccb9` (KLANG v1.7.3, UI API 2 / `schlag_ui`)

---

## 12. Build, Run, Snapshots

Haupt-Build-/Verifikationskommandos (VST3/CLAP/Standalone/`SCHLAGRender`/`SCHLAGTests`) stehen in
`docs/ROADMAP.md`; Snapshot-Referenz ist `SCHLAGMockup`:

```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
cd C:\Users\bjoern\Documents\OpenCode\SCHLAG
& $cmake --build build --config Release --target SCHLAGMockup -- /m:4
```

Starten (Default-Theme Mid-Dark; `--dark` / `--paper` erzwingen die anderen Slots):

```powershell
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --paper
```

Snapshots aller Seiten in Dark, Mid-Dark und Paper (30 PNGs):

```powershell
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --snapshot C:\Users\bjoern\Documents\OpenCode\SCHLAG\preview\mockup
```

Hinweise:
- Testmodi: `SCHLAGRender --seqedit`, `--engines`, `--presets`, `--multiinstance`, `--graphs`,
  `--skipbench`, `--import-lxr01 <folder> [subfolder]` sowie die übrigen `SCHLAGRender`-Modi inkl.
  `--idle` (Liste in `docs/ROADMAP.md` §0) und `SCHLAGTests` (5280 Checks);
  `tools/run-checks.ps1` bündelt **26 Gates** (21 Headless-Modi/Idle-Szenarien inkl. `--audit-interaction` sowie `--check-mcp`); Editor
  **980×624** (`--resize`: 735×468..1960×1248, Aspect 980/624); VST3/CLAP/Standalone nach den
  v1.1.2-Änderungen neu gebaut/deployt; Snapshots: kombinierte Ton-Karte, 1-Bar-SEQ quadratisch, 4-Bar volle Zeilenhöhe,
  keine Undo/Redo-Buttons, NOTE LOCK OFF; Snapshots nur zur Sichtkontrolle neuer UI-Bereiche
  (Snapshot-Policy). Referenzhandbuch: `docs/SCHLAG-Manual.md`.
- Engine-Build (Stand 25.12.2026): `build/engine_dll/Release/lxr_engine.dll` (49 C-Quellen,
  inkl. Voice-Slot-Unterstützung) wird in `SCHLAG` und `SCHLAGRender` eingebettet (nicht Mockup);
  kein separater DLL-Deploy nötig.
- Bei `LNK1104` / `MSB6003` laufen noch `SCHLAG Mockup`-/MSBuild-Prozesse; diese beenden und neu bauen.
- Keine Commits/Pushes ohne ausdrückliche Freigabe. Repo: `https://github.com/studioBischof/SCHLAG`
  (erster Push 22.12.2026, Landing Page `docs/index.html`).
- `SCHLAG` ist ein separates Verzeichnis; im `LXR-02`-Repo gibt es eine vorbestehende Änderung an `.cargo/config.toml`, nicht überschreiben.
