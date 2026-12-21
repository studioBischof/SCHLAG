# SCHLAG – Design-, Bedien- und Funktions-Handoff

Stand: 20.12.2026  
Projekt: `C:\Users\bjoern\Documents\OpenCode\SCHLAG` (eigenständiger JUCE-Mockup-Prototyp, getrennt vom `LXR-02`-Repo)  
Zweck: Zusammenfassung aller abgestimmten Design-, Bedien- und Funktionsentscheidungen für die nächste Session.

> Hinweis: Dieses Dokument ist der aktuelle Stand. Die `README.md` ist nur noch eine kurze Einstiegshilfe.

---

## 1. Ziel und Status

- **SCHLAG** ist ein LXR-02-inspirierter Drum-Synthesizer.
- Aktuell existiert ein **visueller JUCE-Prototyp** ohne Audio-Engine. Parameter liegen live in einem APVTS, damit die echten KLANG-Widgets (`../KLANG/shared/ui/PolyWidgets.h`) verwendet werden.
- Alle Hauptbereiche des LXR-02 sind als UI/Interaktion abgebildet:
  - 6 Stimmen-Seiten (`DRUM 1` … `HIHAT`)
  - `FX`
  - `SEQ` (Pattern-Seite)
  - `MORPH`
  - `SETTINGS`
- Themes: **Dark** (Standard) und **Cream** (intern `paper`).
- Build und Snapshots laufen über das CMake-Target `SCHLAGMockup`.

---

## 2. Fenster, Raster und Designlogik

- Fenstergröße: **740 × 696 px**.
- Raster: 3 Inhalts-Spalten à **224 px**, Spaltenabstand **16 px**, Rand **18 px** → Inhaltsbreite **704 px**.
- Kopfbereich:
  - obere Leiste **64 px**
  - Tab-Leiste **28 px**
  - Body beginnt bei **y = 94** (2 px zusätzlicher Abstand unter der Tab-Leiste)
  - Body-Höhe **584 px**
- Sektionen:
  - Titelband **32 px**, Fußband **14 px**
  - Titel links, Hairline-Rechtslauf ab Titel
  - Sektionen sind passiv, ihre Controls müssen klickbar bleiben
- Keine dauerhaften Zahlen in Reglern; die Beschriftung unter dem Regler zeigt beim Ziehen den Wert.
- Momentary-Buttons (z. B. Copy/Paste, Save, Reset) blitzen beim Klick invertiert auf (wie KLANG KILL).
- Fremde/leere Sektionen werden ausgeblendet und die Spalten fließen neu; kürzere Sektionen schrumpfen dynamisch.
- Kein äußerer Rahmen/kein Extra-Margin um die Seiten FX, Sequencer, Morph, Settings.
- Keine dauerhafte Fremd-Lizenz-/Rechtsbeilage; Credits siehe Settings.

---

## 3. Header und Navigation

### Obere Zeile
- **SCHLAG-Logo** als JUCE-Vektorlogo (`src/ui/SchlagLogo.*`):
  - Wortmarke `SCHLAG` in Roboto Black (weiß/Theme-Textfarbe), ohne Punkt
  - einfarbige rote Zackenlinie rechts neben dem `G` in der Highlight-Farbe
    (Theme-Rot, keine zweite Rotstufe, kein Drumstick mehr)
  - Details: `docs/LOGO.md`
- Untertitel: **LXR inspired Drum Synthesizer** (unter dem Logo, `y = 46`)
- **Undo / Redo** (`<` / `>`) mit Micro-Captions darunter
- **Preset-Dropdown** mit einfachen Factory-Listen und Unterordnern (`Drum Kits`, `Factory`), davor/danach Prev/Next
- **Save / Save As**
- Header-Regler in dieser Reihenfolge: **TUNE · MORPH · SMP RATE · MASTER**
  - ohne dauerhafte Zahlen, Captions zeigen beim Ziehen den Wert
- Pegel-Meter rechts; **kein Settings-Zahnrad** mehr (Settings ist ein Tab)
- Klick auf Titel/Untertitel wechselt das Theme (wie bei KLANG)

### Tab-Zeile
- Tabs: `DRUM 1`, `DRUM 2`, `DRUM 3`, `SNARE`, `CYMBAL`, `HIHAT`, `FX`, `SEQ`, `MORPH`, `SETTINGS`
- Vor `FX`, `SEQ`, `MORPH` sitzt jeweils ein kleiner **Balken-Power-Toggle** (nur Balken, kein Rahmen)
- Jede dieser Seiten hat zusätzlich einen synchronisierten **OFF/ON**-Toggle
- Hairline läuft durch die Tab-Zeile zwischen den Tabs bis zum rechten Rand

### Themes
- **Dark** (Standard): helle Texte/Akzente
- **Cream** (intern Paper): inverse Farblogik über Design-Tokens
- Wechsel per Klick auf Titel/Untertitel, per Settings-Toggle oder Start mit `--paper`
- `--snapshot <prefix>` rendert alle Seiten in Dark und Paper

---

## 4. Stimmen-Seiten

### Grundaufbau (3 Spalten, Signalfluss)
- **Spalte 1:** `OSC → FM → CLICK`
- **Spalte 2:** `AEG → MOD → LFO`
- **Spalte 3:** `FILTER → MIX → VOICE MIXER`

- Leere Sektionen (z. B. `FM` bei Snare) werden ausgeblendet.
- AEG nutzt bei 4 Reglern eine kompakte 4-Spalten-Reihe.
- MOD reserviert bei den normalen Stimmen zwei Reihen mit 16 px Zeilenabstand, damit Spalte 2 unten bündig mit Copy/Paste abschließt.
- Copy/Paste-Buttons sitzen unten links auf jeder Stimmen-Seite, über die volle Modulspaltenbreite und bündig mit der Unterkante der Module.
- Darüber steht zweizeilig:
  - „COPY / PASTE copies this voice's settings“
  - „to another voice of the same type, any preset.“
- Copy/Paste ist im Prototyp visuell/Mock (kopiert noch nicht real).

### Voice Mixer
- 6 vertikale Fader: `DR1`, `DR2`, `DR3`, `SNR`, `CYM`, `HAT`
- Fader + kleine Signal-LEDs darunter
- LEDs haben **keinen grauen Rahmen/Halo**; sie leuchten als kleine Punkte
- Klick-Ziehen über die Fader malt eine Pegelkurve (wie KLANG-Step-Lanes)
- Normaler Zeiger-Cursor (kein Crosshair)

### Hi-Hat-Sonderlayout
- `OSC` und `AEG` sind oben zu einer **Obergruppe** über Spalte 1 + 2 zusammengefasst.
- Titelzeile mit zwei Titeln:
  - links: **HI-HAT CLOSED**
  - rechts: **HI-HAT OPEN**
  - Hairline zwischen den Titeln
  - aktiver Zustand hell/weiß, inaktiver gedimmt
  - Klick auf die jeweilige Seite schaltet um
- Untertitel **OSC** und **AEG** über den jeweiligen Reglergruppen, ebenfalls weiß
- Inhalt:
  - **CLOSED:** `PWM` vorhanden, AEG-Decay = `Decay Closed`
  - **OPEN:** kein `PWM`, AEG-Decay = `Decay Open`
  - alle übrigen Parameter sind gemeinsam (gleiche Hihat-Stimme)
- Wegen der höheren Obergruppe:
  - `MOD` ist auf eine Reihe reduziert und nach unten unter die Obergruppe geschoben
  - `LFO` bleibt unten bündig mit Copy/Paste

### Weitere Stimmen-Besonderheiten
- `HIHAT` ist der einzige Tab; CL/OP wird über die Obergruppe in der Stimmen-Seite umgeschaltet.
- Der Sequencer hat trotzdem die 7 Tracks inkl. `CL HH` und `OP HH`.

---

## 5. FX-Seite

- Seitentitel und Tab heißen nur noch **FX** (nicht mehr „MASTER FX“).
- Kein äußerer Rahmen, kein Extra-Margin.
- Kartenraster 3 Spalten:
  - obere Reihe: `SENDS`, `DELAY`, `REVERB`
  - untere Reihe: `RING MOD`, `MASTER INSERTS` (umfasst `DRIVE` + `COMPRESSOR`)
- **SENDS:** Matrix für Delay / Ring / Reverb × 6 Stimmen (aktuell statisch gemalt, nicht interaktiv)
- **DELAY:** Type, Time, Range, Tone, Feedback, Return
- **REVERB:** Type, Size, Decay, Tone, Variation, Return
- **RING MOD:** Wave, LFO Wave, Sync, Freq, Return, LFO Rate, LFO Depth
  - LFO Wave: Sine / Tri / Saw / Square / Random
  - Sync: Free … 1/32
  - `LFO Phase`-Platzhalter entfernt
- **Kein Mix-Regler bei Delay/Reverb/Ring Mod:** Die Sends bzw. `Return` übernehmen die Dosierung.
- **MASTER INSERTS:** eigener Rahmen um `DRIVE` und `COMPRESSOR`, damit klar ist, dass alle Stimmen durchgehen.
  - **DRIVE:** Type, Drive, Color, Tone, Level, Bias, Mix
  - **COMPRESSOR:** Ratio, Attack, Release, Threshold, Gain, Knee, Mix
  - **Mix** steht jeweils unten rechts als Drehregler und ist standardmäßig **0 / aus**
- **Master-Filter** (Freq/Reso aus ENTROPIA MOD) ist bewusst erstmal weggelassen.

---

## 6. Sequencer / Pattern-Seite (`SEQ`)

- 7 Tracks × 64 Steps: `DRUM1`, `DRUM2`, `DRUM3`, `SNARE`, `CLP/CYM`, `CL HH`, `OP HH`
- Links pro Track:
  - Solo-Button `S` und Mute-Button `M` (S links neben M)
  - Length-Box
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
- Transport-/Edit-Buttons oben (Pattern-Navigation, Duplicate/Halve/Undo/Redo/Play/Rec) sind als Mock vorhanden.

---

## 7. Morph-Seite

- Karten: `KIT A`, `KIT B`, `MORPH`
- Dropdowns stehen oben in den Karten; das `PRESET`-Label über dem Dropdown ist entfernt
- Prev/Next-Buttons sitzen direkt nebeneinander rechts neben dem Dropdown
- Select-Regler unter dem Dropdown
- `SAVE MORPH AS NEW PRESET` sitzt in der Morph-Karte unter dem Morph-Regler
  - Klick simuliert: aktuellen Morphstand als neues Preset speichern und Morph auf 0 setzen (Morph danach aus)
- Preset-Listen sind einfache Factory-Listen mit Unterordnern; Ausbau später

---

## 8. Settings-Seite

- Erste beiden Sektionen stehen **links-rechts nebeneinander**:
  - links: `GENERAL`
  - rechts: `OUTPUT ROUTING`
- `GENERAL`:
  - `THEME` mit Segment-Toggle `DARK` / `CREAM`
  - `USER FOLDER` mit `RESCAN FOLDER` und `OPEN FOLDER` nebeneinander
  - **kein Pfad** zum User-Ordner wird angezeigt
- `OUTPUT ROUTING`:
  - `ROUTING MODE` mit Segment-Toggle `STEREO OUT` / `MULTI OUT`
  - Hinweis: „Per-voice routing is planned in each voice's MIX section.“
  - die beiden früheren Erklärtexte sind entfernt
  - tatsächliches Routing ist noch nicht implementiert, nur angedeutet
- `CREDITS`:
  - `SCHLAG v0.1.0`
  - `https://github.com/studioBischof/SCHLAG` (eigene Projektseite, kommt später)
  - `THANKS TO THE OPEN SOURCE FROM`
  - `Erica Synths - LXR-02 firmware (GPL-3.0)`
  - `ELABS RLX / EntropiaLabs - original LXR-02 port`
  - keine fremden GitHub-Links, keine weiteren rechtlichen Angaben

---

## 9. Bewusst zurückgestellt / nicht im Prototyp

- **Separate Step-Seite** (Rechtsklick/Long-Press auf einzelnen Step mit 3 Ansichten) → wird nicht gebraucht; Einzelstep-Bearbeitung läuft über die Detail-Leiste unter dem Pattern.
- **Master-Filter** (ENTROPIA MOD) → erstmal raus.
- **Per-Voice-Ausgangsrouting** → nur als Settings-Andeutung und `Output`-Dropdown im MIX vorhanden; Logik später.
- **Audio-Engine / echte Funktionen** → Prototyp ist UI-Studie:
  - Transport, Play/Rec, Undo/Redo, Preset-Laden/Speichern, Morph-Save, Copy/Paste, Rescan usw. sind Mock bzw. visuell.
- **Große Kit-/Pattern-Bibliothek** → bewusst einfache Factory-Listen.

---

## 10. Offene Punkte aus der bestehenden LXR-02-Software

1. **Sequencer-Erweiterungen:**
   - Song-Modus
   - PERF-Seite (Euclidean-Generator, Shuffle)
   - Copy/Clear-Seite für Tracks/Patterns
   - Maestro (Variationen, Fills, Moves)
   - Pattern-/Projekt-Browser mit Kit-Follow, Note Lock, Lock Kit
2. **Kit-/Pattern-Bibliothek:** Suche, Favoriten, Tags, Import der Erica-Zips, Delete, Save-Dialoge.
3. **Parameter-Locks:** vollständige Mod-Target-Zielliste statt der kurzen Mock-Auswahl.
4. **FX-Feinheiten:**
   - Sends-Matrix interaktiv machen
   - Platzhalter-Regler an echte Entropia-Parameter angleichen (z. B. `Bias`, `Knee`, `Reverb Type`)
5. **Output-Routing:** tatsächliche Verteilung auf St1/St2/L/R/FX umsetzen.
6. **Settings:** Rescan-Funktion real anbinden; User-Ordner-Inhalt auswerten.
7. **Echte Engine-Anbindung:** alle Mock-Aktionen durch LXR-02-Engine/APVTS ersetzen.

---

## 11. Wichtige Dateien

- `src/Main.cpp` – gesamter Mockup-Code (Header, Seiten, Widgets, Snapshots)
- `src/SchlagData.h` – generierte LXR-Parameter-/Voice-Page-Tabellen
- `tools/gen_mockup_data.py` – Generator für `SchlagData.h` (Caption-Mapping)
- `CMakeLists.txt` – Build-Target `SCHLAGMockup`; nutzt `../KLANG/shared` und `../KLANG/vendor/JUCE`
- `preview/` – Snapshots:
  - `mockup_drum1..3`, `mockup_snare`, `mockup_cymbal`, `mockup_hihat`
  - `mockup_fx`, `mockup_seq`, `mockup_morph`, `mockup_settings`
  - jeweils Dark und `*_paper.png`
- Referenzprojekt: `../LXR-02` (Rust-Port, u. a. `src/editor.rs`, `src/editor/*.rs`, `src/entropia.rs`, `engine/lxr_entropia.c`)
- Designbibliothek: `../KLANG/shared` (Widgets, DesignTokens, Themes)

---

## 12. Build, Run, Snapshots

```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
cd C:\Users\bjoern\Documents\OpenCode\SCHLAG
& $cmake --build build --config Release --target SCHLAGMockup -- /m:4
```

Starten:

```powershell
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --paper
```

Snapshots aller Seiten in Dark und Paper:

```powershell
.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --snapshot C:\Users\bjoern\Documents\OpenCode\SCHLAG\preview\mockup
```

Hinweise:
- Bei `LNK1104` / `MSB6003` laufen noch `SCHLAG Mockup`-/MSBuild-Prozesse; diese beenden und neu bauen.
- Keine Commits/Pushes ohne ausdrückliche Freigabe.
- `SCHLAG` ist ein separates Verzeichnis; im `LXR-02`-Repo gibt es eine vorbestehende Änderung an `.cargo/config.toml`, nicht überschreiben.
