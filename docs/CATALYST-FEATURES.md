# SCHLAG – Catalyst-Edition-Kompatibilität (Feature-/Backlog-Datei)

**Stand:** 23.12.2026 (nach Commit `d3f3093`)
**Zweck:** Analyse der Catalyst-Edition-Firmware (LXR-01 Catalyst,
`brendanclarke/LXR`) gegenüber SCHLAG/LXR-02 und Backlog für die nächste Session,
damit die importierten LXR-01/Catalyst-Presets vollständig wie im Original laufen.
**Status:** Analyse + Priorisierung. **Umgesetzt am 23.12.2026:** User-Samples
(9 Catalyst-WAVs + 16 TR-Patches-WAVs eingebettet, Factory-Bank `TR-Patches` +
automatischer Sample-Ordner/`SCAN SAMPLE FOLDER` statt Import), Sample-Wiedergabe in der
Engine, eigene Morph-Ziele pro Preset (`.ALL`/`.PRF` v4/5; Block wird
importiert/gespeichert), Per-Voice-Morph-Regler inkl. Master (zielt immer auf
die gewählte embedded `KIT B`) inkl. Locks 230–235 und
Choice-Sanitizer. Offen: One-Shot-LFOs, Track-Timing-Scale, Pattern-Chain,
Automation-only Steps, `.PRF`-Metadaten (P2/P3). Details unten in §4a.

> Begriff: „Clark“/„Catalyst“ = Catalyst Edition von `brendanclarke/LXR` (LXR-01
> mit Catalyst-Erweiterungen), nicht das LXR-02-Repo.

---

## 1. Ausgangslage (bereits umgesetzt)

- Settings → `IMPORT LXR-01` (`PresetManager::importLxr01Folder` in
  `src/model/PresetManager.cpp`) importiert `.SND`-Kits sowie `.PAT`/`.ALL`/`.PRF`-
  Pattern-Sets aus einem LXR-01/Catalyst-SD-Ordner.
- 6 Kits liegen als User-XML unter `Documents/SCHLAG/presets/LXR-01/` (`Autom`,
  `AutomAll`, `Ogit3`, `Orgty`, `VolFill`, `Volum`), 10 Pattern-Sets unter
  `Documents/SCHLAG/presets/.pattern_sets/`.
- User-Sample-Wellen (LXR-Wellenwerte > 5) setzt der Import beim Erzeugen des XML
  auf Sine (0) und schreibt eine Warnung in die Preset-`description`
  (`makeImportedPresetXmlFromLxrKit`). `Ogit3` war betroffen
  (`Drum 1 Osc Wave = 66`, User-Sample 61).
- Der Generator (`tools/gen_preset_data.py`) wendet dieselbe Sine-Regel auf die
  eingebetteten Kits an (`FACTORY/Acid`).
- Import ist idempotent; Originaldaten der SD-Karte lagen unter
  `C:\Users\bjoern\AppData\Local\Temp\lxr01_catalyst_import_src` (Temp-Ordner –
  ggf. vom User erneut bereitstellen lassen).

---

## 2. Was die Catalyst-Firmware zusätzlich kann (Vergleich)

Quellen: `Parameters.h`, `ParameterArray.c`, `presetManager.c`, `file_decode.py`
aus `https://github.com/brendanclarke/LXR`; `docs/FIRMWARE-IDEAS.md` §1.1.

| Bereich | Catalyst | SCHLAG/LXR-02 heute | Relevanz für importierte Presets |
|---|---|---|---|
| Sound-Parameter 1–220 | Kits/Sound-Params | identisch als `p1..p220` importiert | Basis funktioniert |
| User-Samples | bis 248 Samples, 1-Shot (`SAMPLES/`) oder Loop (`LOOPS/`), Wellenwerte > 5, FM mit Samples, globale Osc-Wave-Interpolation | nicht vorhanden (`Oscillator.c` Sample-Wiedergabe `#if 0`) | nur `Ogit3` betroffen; die 9 WAVs sind nicht importiert |
| **Morph-Endpunkte pro Preset** | zweiter 512-Byte-Block in `.ALL`/`.PRF` Version 4/5 (`parameters2[]`) | Import kopiert nur den Kit-Block (221 Bytes), verwirft den Morph-Block | **alle 6 importierten Kits** betroffen |
| **Per-Voice-Morph** | eigener Morphwert 0..255 je Stimme (Params 230–235: `PAR_MORPH_DRUM1..HIHAT`), setzbar per PERF, Step-Lock, Velocity-Mod, LFO-Mod, CC1 | globaler Morph A→B über die 135 eingebetteten Kits (Init + 134 Factory), per-Voice-Morph auf der `VOICE MORPH`-Karte (Ziel immer `KIT B`) | 3 Locks in `P003.ALL` betroffen |
| One-Shot-LFOs | `si1`, `tr1`, `sq1`, `rmp1`, `rnd1`, `xtr`/`xt1`; Offset als Pre-Trigger-Delay; Rect invertiert; Noise hält Wert | 8 kontinuierliche Wellen (`sin, tri, sup, sdn, sqr, rnd, xup, xdn`) | in den vorhandenen Kits nicht genutzt (Werte ≤ 7) |
| Track-Timing-Scale | 56-Byte-Scale-Block (8 Patterns × 7 Tracks) in `.ALL`/`.PRF`/`.PAT` | Offset wird gelesen, aber ignoriert | in den 9 Sets alles 0/Default |
| Pattern-Chain | 16 Bytes `next/repeat` je Pattern | Import ignoriert Chain | in den 9 Sets Default (`(i, 0)`) |
| Automation-only Steps | Velocity 0 triggert nicht, spielt aber Locks ab | Verhalten im LXR-02-Engine nicht abgebildet/ungeprüft | in den 9 Sets keine Treffer |
| MIDI/Performance | Per-Voice-CC, CC1 global + pro Voice als Morph, Multi-Voice-Recording auf Global, Channel-0-Mute, Bankwechsel lädt Kit/PRF, Background-Load, Reload-Snapshot, Instant Pattern Switch, Per-Track-Pattern, Roll-Modi/-Rate, Looper, Track-Transpose | nicht vorhanden | Live-/Workflow-Features, stehen nicht in `.PAT`/`.SND` |
| Kit-Version/Altlasten | `PAR_KIT_VERSION` (228) + Migrationen; ungültige Transient-Wave wird im Engine auf 0 zurückgesetzt | Import kopiert 0..220; Choice-Werte werden auf Max geklemmt | siehe §3.5 |

### Parameter-/Dateiformat (Referenz)

- LXR-01/Catalyst-Kit-Parameter (Kit-Block): 1..220 = Sound-Parameter
  (identisch mit LXR-02 `p1..p220`); 221..226 = `PAR_ENVELOPE_POSITION_1..6`;
  227 = unused; 228 = `PAR_KIT_VERSION`; 229 = unused; 230..235 =
  `PAR_MORPH_DRUM1..PAR_MORPH_HIHAT` (nicht in `.SND`-Kits gespeichert, nur
  Performance/Endpunkt-Nähe); 236 = `END_OF_SOUND_PARAMETERS`.
- Pattern-Layout (128 Sub-Steps = 16 Main-Steps × 8):
  - `.PAT`: ab Offset 8 — Step-Daten 50.176 B, Main-Step-Masken 112 B,
    Pattern-Chain 16 B (`next`, `repeat` je Pattern), Shuffle 1 B, Längen 56 B
    (8 Patterns × 7 Tracks), optional Scales 56 B.
  - `.ALL`: Offset 1097 (v4/5), `.PRF`: Offset 1098; davor Name (8) + Version (1)
    + 64-Byte-Metadatenblock + Kit-Block (512) + Morph-Block (512).
  - Step: 7 Bytes `[volume(bit7 active), probability, note, p1Dest, p1Val,
    p2Dest, p2Val]`; Note-Default LXR-01 = 63 (LXR-02 = 60 → Import verschiebt −3).

---

## 3. Befunde in den tatsächlich importierten Daten (22.12.2026)

Geprüft: 6 importierte User-XML-Kits, 9 importierte Pattern-Sets (Quellen
`P000.ALL/.PAT/.PRF`, `P001.ALL/.PAT/.PRF`, `P002.ALL/.PRF`, `P003.ALL`,
`P005.ALL/.PRF`), alle 39 Quellkits im Temp-Ordner.

1. **Morph-Endpunkte:** Alle 6 importierten Kits stammen aus `.ALL`/`.PRF` v5 mit
   Morph-Block; die Zielwerte weichen deutlich vom Kit ab
   (Anzahl geänderter Sound-Parameter 1..220):
   - `Orgty` (P000.ALL): ~130
   - `Volum` (P001.ALL): ~114
   - `VolFill` (P002.ALL): ~114
   - `Ogit3` (P003.ALL): ~134
   - `AutomAll`/`Autom` (P005.ALL/PRF): ~122
   Der Morph-Block wird aktuell verworfen; Morph läuft bei diesen Presets gegen
   das gerade gewählte eingebettete Kit B.
2. **Pattern-Locks:** Insgesamt nur **3 Locks** in allen 9 Sets, alle in
   `P003.ALL` (Pattern 0, Track-Index 5 = CL HH, Substeps 16/64/104):
   Ziel `235` (`PAR_MORPH_HIHAT`), Werte `79/39/0`. Werden aktuell verworfen.
   Ansonsten keine Locks → Lock-Mapping 1..220 ist für die vorhandenen Sets
   unauffällig.
3. **Sample-Referenzen:** nur `Ogit3` (`Drum 1 Osc Wave = 66`), bereits auf Sine
   umgestellt. Die 9 Catalyst-WAVs sind nicht übernommen.
4. **One-Shot-LFO / Scale / Chain / Velocity-0:** keine Werte > 7 in Params
   155–160, Scales alle 0, Chain Default, keine Velocity-0-Automation-Steps in
   den vorhandenen Sets → aktuell nicht blockierend, aber für fremde SD-Karten
   relevant.
5. **Ungültige Choice-Werte:** In Quellkits `P000.PRF` (Orgty-PRF), `P018.SND`
   (`Organity`) und `P025.SND` (`808cb!`) steht `p208` (`Hihat Transient Wave`)
   auf 48/48/89 (gültig ist 0..13). Catalyst setzt im Engine auf 0 zurück;
   `makePresetXmlFromLxrKit` klemmt dagegen auf 13. Die 6 importierten XMLs sind
   nicht betroffen (alle `p208 = 3`, weil aus `.ALL` bzw. bekannte Namen
   übersprungen wurden), das Verhalten ist aber latent falsch.

---

## 4. Backlog (Priorität)

### P1 – nötig, damit die importierten Presets originalgetreu laufen

1. **Morph-Zielblock übernehmen (`<MORPH_TARGET>`)**
   - Beim LXR-01-Import den zweiten 512-Byte-Block (`parameters2[]`, Params
     1..220 ggf. inkl. Spezialwerte) aus `.ALL`/`.PRF` v4/v5 lesen und im User-
     Preset-XML ablegen (z. B. `<MORPH_TARGET p1=".." .../>` oder kompakter
     Block; Round-Trip in `PresetManager::saveUserPresetToFile`/`loadUserFile`).
   - Morph-Modus um „eigenen Endpunkt“ erweitern: statt nur eingebettete
     `morphKitB`-Presets kann ein User-Preset seinen gespeicherten Endpunkt als
     Kit B verwenden (`Morph.h`/`bakeMorphIntoKitA`, `PluginProcessor`,
     `MorphPage`/`MorphModel`-Auswahl; ggf. Auswahl-Eintrag „Preset Morph
     Target“).
   - Akzeptanz: `Orgty`/`Ogit3`/`AutomAll` laden, `morph=100` liefert die Werte
     des Morph-Blocks (mindestens stichprobenartig p-Werte + klanglich); Save/
     Load-Roundtrip erhält das Ziel; bestehende 135-Kit-Morph-Tests bleiben grün.
2. **Per-Voice-Morph (Params 230–235)**
   - 6 neue Morphwerte je Stimme (0..255 bzw. APVTS-äquivalent) + Engine-Layer:
     jede Stimme interpoliert zwischen `p`-Wert und ihrem Morph-Endpunktwert mit
     ihrem eigenen Morphwert; globaler Morph überschreibt weiterhin alle (wie
     Catalyst).
   - Locks 230–235 in `convertLxr01Pattern` zulassen (Zuordnung zu den
     Per-Voice-Morph-Zielen), Velocity-/LFO-Mod-Ziele ergänzen; `P003.ALL`-
     HiHat-Locks (Werte 79/39/0) müssen im importierten Pattern erhalten bleiben.
   - Akzeptanz: Import-Test prüft die 3 Locks; Per-Voice-Morph einzeln
     steuerbar, globaler Morph überschreibt; `Save Morph to Kit A` backt beides
     korrekt.
3. **Choice-Sanitizer für den Import**
   - Ungültige Choice-Werte (z. B. `p208 = 48/89`) beim LXR-01-Import auf 0
     (Default) statt auf `maxValue` setzen – konsistent mit Catalyst
     (`transient_setWaveform`: `waveform >= NUM_TRANSIENTS+2 → 0`). Test mit
     synthetischem SND/ALL.

### P2 – für beliebige Catalyst-SD-Karten

4. **One-Shot-LFO-Wellen** (`si1`, `tr1`, `sq1`, `rmp1`, `rnd1`, `xtr`/`xt1`)
   inkl. Offset als Pre-Trigger-Delay in Params 155–160/Engine; Choice-Liste
   erweitern und Mapping alter Werte erhalten.
5. **Track-Timing-Scale** aus dem 56-Byte-Block in Pattern-Modell/Clock
   (Format-Erweiterung mit Versionierung) sowie **Pattern-Chain** (`next`,
   `repeat`) z. B. für Ketten-/Song-Wiedergabe.
6. **Automation-only Steps (Velocity 0)** mit LXR-02-Engine abgleichen und im
   Sequencer abbilden (Trigger aus, Locks aktiv).
7. Optional **`.PRF`/`.ALL`-Metadaten** (BPM, Bar-Reset, Pattern-Wechsel-Timing,
   MIDI-Kanäle/-Noten) beim Import in passende globale Einstellungen/Pattern-Set-
   Metadaten übernehmen.

### P3 – Performance/Workflow (nicht Teil der Preset-Dateien)

8. Per-Voice-MIDI-CC, CC1 als globaler/individueller Morph, Channel-0-Mute,
   Multi-Voice-Recording auf Global, Bank-Select (Kit/PRF), Background-Load,
   Reload-Kit-Snapshot, Instant Pattern Switch, Per-Track-Pattern-Zuordnung,
   Roll-Modi/-Rate, Looper, Track-Transpose.
9. Globale Oscillator-Wave-Interpolation (sauberer Übergang bei Modulator-
   Wechsel der Hauptoszillator-Welle).

---

## 4a. Umsetzungsstand (23.12.2026)

- **User-Samples:** 9 Catalyst-WAVs aus dem Referenz-SD-Kartenordner liegen unter
  `presets/samples/catalyst/`, die 16 TR-Patches-WAVs (Björn Fogelberg) unter
  `presets/samples/TR-Patches/`; alle 25 sind als `SchlagSamples` BinaryData
  eingebettet (`src/model/SampleLibrary.*`, Indizes 0..24; die 9 TR-Patches-
  Factory-Kits in `presets/TR-Patches/` nutzen Wellenwerte 15..30). SCHLAG legt
  `Documents/SCHLAG/samples` beim Start
  automatisch an und scannt es rekursiv auf `.wav`-Änderungen; Settings →
  `SCAN SAMPLE FOLDER` scannt den Ordner erneut (kein Sample-Externimport mehr).
  Osc-Wave-Parameter `p1,2,3,4,6,7` und Mod-Wave `p20..26` haben 6 Stock-Wellen +
  248 Sample-Slots (`waveform 6..253`, `OSC_SAMPLE_START = 6`). Presets und
  Host-State speichern Sample-Referenzen zusätzlich als Dateinamen (`sampleRefs`-
  Attribut auf `<PARAMETERS>`); beim Laden wird der Name gegen den aktuellen
  Sample-Ordner aufgelöst. Fehlt ein Sample, fällt die Wave auf Sine (0) zurück
  und das Overlay `MISSING SAMPLE` meldet den Dateinamen mit Auswahl eines
  Ersatzsamples oder Cancel (bleibt unzugewiesen). Engine: Catalyst-Sample-
  Wiedergabe portiert (`Oscillator.c`: One-Shot/Loop, FM mit Samples, 32-Bit-
  Position/17-Bit-Fraktion, Trigger-Reset; Speicherpool in `engine/lxr_bridge.c`;
  Facade `LxrEngine::clearSamples/addSample/sampleCount`). Import behält
  Sample-Wellen bei, wenn die Referenz vorhanden ist, sonst Sine-Fallback mit
  Beschreibung. Dropdown-Anzeige: nur der Sample-Name (kein `sN`-Slot-Präfix
  und keine führende Laufnummer samt Bindestrich). Empfohlene Benennung im
  Sample-Ordner ist `NN-name.wav` (`00-cut.wav`, `01-unohit.wav`, ...); die
  Laufnummer sortiert, wird aber nicht angezeigt. FM-Wave nutzt das normale
  Dropdown ohne `<`/`>`-Schrittknöpfe; zu lange Dropdown-Werte zeigen beim
  Hover den vollen Text als Tooltip; der aktive Listenplatz trägt links einen
  roten Balken und fetten Text in normaler Schriftfarbe (keine rote Schrift).
  Sample-Wiedergabe: Coarse/Fine-Mitte (0/0 = MIDI-Note 60)
  spielt das Sample mit Originalgeschwindigkeit und Quell-Samplerate ab;
  niedrigere Werte verlangsamen, höhere beschleunigen (12 Halbtöne = 2x bzw.
  0.5x, Fine ±50 Cent). Pfeiltasten bedienen alle Dropdowns (auch Preset-
  Dropdown/Browser) und überspringen leere Sample-Slots wie das Mausmenü.
- **Morph-Ziele pro Preset:** Import liest den zweiten 512-Byte-Block
  (`parameters2[]`) aus `.ALL`/`.PRF` v4/5 und speichert ihn als
  `morphTarget`-Attribut (Base64, 220 Bytes) am `<PARAMETERS>`-Knoten; Round-Trip
  über `saveUserPresetToFile`/`loadUserFile`, Host-State und `applyKit`-Reset.
  Der Voice-Morph auf der `VOICE MORPH`-Karte zielt immer auf die gewählte embedded
  `KIT B`; die früheren Ziel-Buttons `KIT B`/`PRESET` sind entfernt (der
  Morph-Block bleibt importiert/gespeichert, wird aber nicht als Voice-Ziel
  verwendet). `MorphContext`/`morphContextValue` in `src/model/Morph.h` werten
  `voiceMorphN` (0..100 %, Default 0) als eigenständige Voice-Mengen und `morph`
  (Master, Default 0) für non-voice/shared Parameter aus; `morphVoiceN` filtert
  nur noch den Würfel. `Orgty`/`Volum`/`VolFill`/`Ogit3`/`Autom`/`AutomAll` tragen
  ihre Ziele; bestehende importierte XMLs wurden beim Re-Import um `morphTarget`
  ergänzt.
- **Per-Voice-Morph:** 6 Regler auf der Morph-Seite (Karte `VOICE MORPH`,
  Master-Regler links mit rotem Label `Master` setzt alle sechs `voiceMorphN`
  gemeinsam 0→100; einzelne Voices können abweichen). Locks 230–235 werden auf die
  freien Firmware-Slots 221–226 (`PAR_UNUSED_1..6`, LockTargets `D1..Hat Morph`)
  gemappt und in `MidiParser.c` auf `lxr_voice_morph` umgeleitet
  (`LxrEngine::setVoiceMorphBase/voiceMorph`); `P003.ALL`-HiHat-Locks bleiben
  erhalten.
- **Choice-Sanitizer:** Ungültige Choice-Werte (z. B. `p208`) werden beim
  Import/Anwenden auf 0 statt auf Max geklemmt.

## 5. Relevante Dateien / Stellen

- Import/Converter: `src/model/PresetManager.cpp` (`readLxr01PatternSource`,
  `convertLxr01Pattern`, `importLxr01Folder`, `makeImportedPresetXmlFromLxrKit`,
  `makePresetXmlFromLxrKit`, `saveUserPatternSet`), `PresetManager.h`.
- Morph/Morphing: `src/model/Morph.h`, `src/PluginProcessor.cpp/.h`,
  `src/model/PresetManager.cpp` (Morph-Endpunkte, `bakeMorphIntoKitA`,
  `morphKitA/B`), `src/model/SchlagController.h`, `src/ui/MorphPage.*`.
- Parameter neu (Per-Voice-Morph/Choice-Ranges): `src/SchlagParameters.cpp`,
  `src/SchlagData.h`, `src/model/GuiState.h`.
- Pattern/Locks: `src/model/PatternModel.*`, `src/model/LockTargets.h`,
  `src/ui/SeqPage.*`.
- Engine-Bridge: `engine/lxr_bridge.c/.h`, `engine/lxr_stubs.c`,
  `src/engine/LxrEngine.*`; Firmware-DSP in
  `engine/firmware/Core/Src/Soundengine/*`.
- Tests: `src/RenderTest.cpp` (`--presets`, `--seqedit`),
  `tests/PatternModelTest.cpp`; Gates `tools/run-checks.ps1` (23 Gates).

### Test-/Verifikationsvorschlag

- `SCHLAGRender --presets`: LXR-01-Import in Temp-User-Ordner mit `.ALL`/`.PRF` v5,
  Morph-Block in XML, Round-Trip, Out-of-Range-Choice → 0, vorhandene 23 Gates.
- `SCHLAGRender --seqedit` bzw. neuer Testmodus: Per-Voice-Morph-Locks
  (P003.ALL, Ziel 235) importieren, anwenden, Undo/Redo; Morph-Endpunkt testen.
- Alle Targets bauen (`SCHLAG_VST3`, `SCHLAG_Standalone`, `SCHLAGRender`,
  `SCHLAGTests`, `SCHLAGMockup`, `SCHLAG_CLAP`) und `run-checks.ps1` grün halten.

---

## 6. Quellen

- Catalyst-Firmware: <https://github.com/brendanclarke/LXR> (Parameter-Enum,
  `ParameterArray.c`, `presetManager.c`, `file_decode.py`, `transientGenerator.c`).
- Lokale Analyse-Tools/Referenzkopien (temporär):
  `C:\Users\bjoern\AppData\Local\Temp\lxr_catalyst_ref`,
  Quell-SD-Daten `C:\Users\bjoern\AppData\Local\Temp\lxr01_catalyst_import_src`.
- Importierte Presets: `C:\Users\bjoern\Documents\SCHLAG\presets\LXR-01\*.xml`,
  `C:\Users\bjoern\Documents\SCHLAG\presets\.pattern_sets\`.
- Projekt-Doku: `docs/SCHLAG-Manual.md` (Abschnitt „Import LXR-01“),
  `docs/HANDOFF.md`, `docs/ARCHITECTURE.md` §10, `docs/FIRMWARE-IDEAS.md`.
