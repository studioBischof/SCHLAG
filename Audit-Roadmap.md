# SCHLAG – Audit-Roadmap

Stand: 21.12.2026

Diese Roadmap beschreibt das **Systemaudit** für SCHLAG nach Abschluss und
Abnahme der offenen Features (Stand siehe `docs/ROADMAP.md`). Sie ist die
SCHLAG-Instanz des Skills `.opencode/skills/audio-plugin-audit/` (generelle
Regeln `SKILL.md`, SCHLAG-Checks `references/schlag-checks.md`).

Ziel: reale Fehler finden und mit kleinsten, deterministischen Tests absichern –
sortiert nach Absturz-/Hänger-Wahrscheinlichkeit, danach eine kompakte
Test-Matrix (`Fundstelle | Risiko | kleinster Test | Erwartung | Status`).
Audit standardmäßig read-only; Fixes nur mit Auftrag, minimal, mit Test und
voller Verifikation über die echten CMake-Targets. Keine Commits/Pushes und
keine Referenz-/Baseline-Aktualisierung ohne Freigabe.

---

## 0. Eintrittskriterien (wann starten?)

- Die in `docs/ROADMAP.md` offenen Feature-Pakete sind fachlich abgenommen
  (insbesondere Sequencer-Detail-Lanes/Locks/Ratchet/Shift/Track-Length/
  Pattern-Undo-Redo/Kit-Follow, Master-Filter/FX-Vervollständigung,
  Settings-Routing, Multi-Instance-Isolation, Release-Verpackung).
- Platzhalter-/Mock-Zustände sind klar bekannt; sie werden nicht als „fertig“
  auditiert. Bereits fertige Pakete (FX-Sends, Morph/Voice-Solo,
  Copy/Paste-Voice, Header-Meter, UI-Skalierung, Presets/Themes) können
  vorab einzeln auditiert werden.
- Jeder Audit-Lauf braucht eine grüne Build-/Test-Basis; fehlt ein Gate (siehe
  Phase 0), wird es zuerst hergestellt statt ein Ergebnis zu erfinden.

---

## Phase 0 – Verifikations-Gate herstellen (zuerst)

Stand 21.12.2026 existiert noch kein einheitliches `run-checks.ps1` bzw.
Audio-Safety-/Nulltest-/Bench-Gate wie in KLANG. Vor dem Systemaudit:

1. **Pipeline-Skript** (z. B. `tools/run-checks.ps1`) bündeln:
   - Build `SCHLAGRender`, `SCHLAGTests`, `SCHLAGMockup` über die echten
     CMake-Targets (DAW vor Plugin-Builds schließen, da POST_BUILD deployt).
   - `SCHLAGTests.exe` (PatternModel, aktuell 5247 Checks).
   - Alle `SCHLAGRender`-Modi (`--engine`, `--smoke`, `--seq`, `--state`,
     `--idle processor`, `--idle processor-fx-sends`, `--meter`, `--hihat`,
     `--presets`, `--presetbrowser`, `--fx`, `--resize`, `--morph`,
     `--voiceclip`, `--snapshot`, `--logo`).
   - Snapshot-Gate `tools/compare_snapshots.ps1` (30 Bilder, Dark/Mid-Dark/
     Cream gegen `preview/`).
2. **Audio-Gates definieren:**
   - Idle strikt still (`--idle processor`, `--idle processor-fx-sends`:
     Ausgabe exakt 0, keine NaN/Denormals).
   - Deterministische Referenz-Renderings (Engine-Smoke, Sequencer-Smoke,
     Morph/Voice-Copy) mit festen Seeds als SHA-256-Referenz; Abweichungen nur
     bei beabsichtigter Klangänderung und mit Freigabe.
   - Kurzer Nulltest: Stufen deaktiviert/neutral müssen das Eingangssignal
     bit-identisch durchreichen (soweit vom Signalweg her anwendbar).
3. **Statische Analyse/Sanitizer-Rezepte** (analog KLANG):
   - clang-tidy / MSVC `/analyze` für `src/` (Engine-C separat betrachten).
   - ASan/UBSan für `SCHLAGRender`-Läufe; idealerweise auch TSan für
     Editor-/Audio-Thread-Kontakte.
4. **CLAP-Parität baubar machen:** `build-clap` mit `-DSCHLAG_CLAP=ON`
   reproduzierbar bauen; Deploy-Pfade und Lock-Handling prüfen.

**Exit-Kriterien Phase 0:** Ein Befehl liefert eine kompakte Zusammenfassung
(PASS/FAIL + Dauer) für Tests, Harness, Snapshots, Idle-Gate; Sanitizer-Läufe
sind dokumentiert und reproduzierbar.

---

## Phase 1 – Zustandsmaschinen & Übergänge

Implizite Zustände/Flags auflisten, unmögliche oder widersprüchliche
Kombinationen markieren:

- **Drum-Voices/Engine:** 6/7 Trigger (DRUM1–3, SNARE, CYMBAL, HIHAT),
  Closed/Open-Hi-Hat-Umschaltung, Choke/Mute/Solo, Trigger-/Decay-Kanten,
  Gate/One-Shot, Voice-Level/Meter, Engine-Trigger und -Reset.
- **MIDI/Transport:** Kanal 1 (36–42 → Voices 0–6) vs. Kanäle 2–8
  (chromatisch); Host-Transport vs. interner Transport; PLAY/REC; Song-Position/
  Loop/Reset; Start/Stop/Continue; Clock-Divisionen; Euklid/Clock-Sync.
- **Sequencer/Pattern:** Steps/Velocity/Mute/Solo, Detail-Lanes (Prob/Note/
  Ratchet/Shift/Lock1/2), Track-Length, Pattern-Wechsel, Copy/Halve/Reset,
  Pattern-Undo/Redo, Kit-Follow, 7 Pattern-Sets/64 Slots.
- **PatternModel-Persistenz:** PatV03-Serialisierung, State-XML v1 (Parameter
  + Patterns), Roundtrip, Grenzwerte/ungültige Daten.
- **Presets/Kits/Morph:** Preset-Manager (Factory/User/Pattern-Sets),
  Save/Save As/Delete/Rescan, Morph-Quellen A/B, `morphOn`, Voice-Solo-Maske,
  `SAVE MORPH AS NEW PRESET`, State-Restore ohne Reload-/Listener-Schleifen.
- **Voice-Copy/Paste:** 6 Voice-Gruppen (37/37/37/36/37/37), Typgleichheit,
  APVTS-Undo-Transaktion, Paste-Button-Zustand.
- **FX/Mix:** 18 Sends (`sendDelay/Ring/Verb1..6`), Master-Filter (falls
  umgesetzt), Bypass-Schalter, Routing-Modus/Output.
- **UI/Audio-Sync:** Editor-Timer/Meter, BrowserPopup-Zustände, Theme-/
  GUI-State-Persistenz (`Documents/SCHLAG/ui/gui-state.json`), Skalierung,
  Snapshot-Mock vs. echter Controller, Preset-Listen-Aktualisierung.
- **Multi-Instance:** getrennte APVTS-/Pattern-/Preset-/Engine-/Meter-Zustände
  pro Instanz, gemeinsame Bibliothek/Dateien ohne gegenseitige Mutation.

Typische Prüfpunkte: Flags, die bei `prepareToPlay`/Preset-/Pattern-Wechsel
nicht zurückgesetzt werden; deferred Listener/Timer mit Generation-Counter;
stale Pending-Noten/Patterns nach Transport-Stop; Undo-Snapshots, die
Soll-/Ist-Werte oder globale UI-Keys falsch mischen; Ringpuffer/Caps mit
stillem Drop.

---

## Phase 2 – VST3/CLAP-Parität

- **Parameter:** IDs/Anzahl/Reihenfolge/Ranges/Normalisierung/Defaults/
  Choice-Listen/Anzeigeformat; keine nur in einem Build vorhandenen Parameter
  oder `#if`-Zweige (CLAP-Define wirklich mitkompilieren; Shared-Code-Ziel
  reicht als Zwischenschritt, vollständiger `SCHLAG_CLAP`-Link + Smoke folgt).
- **State:** XML-v1-Roundtrip in VST3 und CLAP, Plugin-Neustart, Host-Projekt
  speichern/laden, Preset-Wechsel, Pattern-Erhalt, unbekannte/ältere Felder.
- **Events:** MIDI-Pfad vs. CLAP-Direct-Events (falls genutzt): Note-On/Off/
  Choke, Kanal-/Port-Zuordnung, Note-IDs, Transport-/Tempo-Events, CC/NRPN;
  Noten dürfen nicht hängen bleiben, jeder Start hat ein Ende.
- **Metadaten:** Latenz-/Tail-Reporting, Buses/Layouts, Standalone vs. Plugin,
  Editor-Skalierung/Größenlimits, Deploy-Pfade (`../VST3/SCHLAG.vst3`,
  `../CLAP/SCHLAG.clap`).
- **Engine-Grenze:** identisches Verhalten von VST3/CLAP/Standalone/Render-
  Harness bei gleichem State und gleichem Input (Resampler/Blockgrößen).

---

## Phase 3 – Audio-Thread-Hygiene (RT-Safety)

Aufrufpfad `processBlock` → `SchlagAudioProcessor` → `LxrEngine` →
`engine/`-C-Funktionen prüfen:

- **Allokationen/Freigaben:** `new`, `std::vector`-Wachstum, `String`-Aufbau,
  `File`, `Logger`, `AudioBuffer::setSize`/`makeCopyOf` ohne
  `avoidReallocating`, Resampler-Puffer bei Blockgrößenwechsel, Pattern-/
  Preset-Daten im Callback.
- **Locks/I/O:** Mutexe, `CriticalSection`, Datei-/Preset-Zugriffe,
  MessageManager, Logging/DBG, `callAsync` im Audio-Pfad (auch über
  APVTS-Listener/Engine-Sync).
- **Engine-Sync:** Werden Parameter-/Morph-/FX-Änderungen im Listener oder
  Callback teuer berechnet? Keine UI-Arbeit, keine Heap-Kopien von
  Pattern-/Kit-Daten im Audio-Thread; Zustands-Snapshot sicher zwischen
  Threads übergeben.
- **Numerik:** Denormals (`ScopedNoDenormals`), NaN/Inf-Guards, DC-Clamps,
  Division durch 0 (Clock/Division/Decay-Slope), Integer-Overflow bei
  Zählern/Timern/Loop-Positionen, Klick-freie Parameter-Glättung.
- **Blockgrößen/Sampleraten:** 1/16/64/512/2048 Samples, 44.1/48/96/192 kHz,
  erster Block nach `prepareToPlay`, Kaltstart/Re-Entry, Idle-Übergang.

---

## Phase 4 – Audio-Bug-Tests (Drum-spezifisch)

Deterministisch, mit festen Seeds, reproduzierbar:

- **Idle/Stille:** `--idle processor`, `--idle processor-fx-sends` exakt 0;
  langer Leerlauf + plötzlicher Trigger ohne Klick/Überschwinger.
- **Note-Replay:** Kanäle/Grenzen (Kanal 1 Noten 36–42, Kanal 2–8
  chromatisch, Noten außerhalb), wiederholte gleiche Note, Note-Off während
  Decay, Trigger-Overlap, Mute/Solo/Hihat-Toggle, All-Notes-Off.
- **Engine/DSP:** Trigger-/Decay-Ausprägung, Hüllkurven-Enden, TiltEQ/
  Compressor/Ringmod/Snare-Grenzwerte (bereits gehärtete Firmware-Fixes),
  Maximalwerte aller Parameter, Resampler-Kanten (Rate-Wechsel, Blockgröße).
- **Sequencer:** Timing/Quantisierung über 2+ Takte, Swing/Shift/Ratchet/Prob,
  Track-Length ≠ 16/64, Pattern-Wechsel im laufenden Betrieb, Host-Transport
  Start/Stop/Continue, interner Transport ohne Host, Record-Overdub,
  Pattern-Undo/Redo, Kit-Follow.
- **Presets/State:** alle Harness-Modi, Pattern-Sets, Save/Save As/Delete/
  Rescan, Morph A/B/Save, Voice-Copy/Paste + Undo, State-Roundtrip VST3/CLAP,
  Neustart mit `gui-state.json`, alte/unvollständige XMLs.
- **Fuzzing/Soak:** gesäte Zufallsfolgen aus MIDI, Parameter-Sprüngen,
  Pattern-/Preset-Wechseln, Blockgrößenwechseln mit Invarianten-Asserts;
  virtuelle Langzeitläufe für Zähler/Timer; ASan/UBSan/TSan-Läufe;
  Snapshot-Pixelvergleich nach UI-Änderungen.

---

## Phase 5 – Host-Smoke & Release-Gate

- **Host:** Bitwig (VST3 + CLAP) und ggf. Reaper/Standalone: Noten, Latch/
  Choke, Sequencer, Transport, Preset-/Pattern-Wechsel, Undo/Redo, Skalierung,
  State speichern/laden. Fenster nie in den Vordergrund holen; verdeckte
  Fenster per WGC prüfen. Plugin vor Rebuild/Deploy entfernen/schließen.
- **Release:** Version/Docs konsistent, alle Gates grün, Host-Smoke, Paket
  reproduzierbar (Größe + SHA-256 + Inhaltsliste), Deploy-Ordner nur
  Plugin-Bundles; `Documents/SCHLAG`-Userdaten wie `presets/` und `ui/` nach
  Tests wieder in den Ausgangszustand bringen.
- **Abschlussbericht:** Top-Risiken sortiert nach Absturz-/Hänger-
  Wahrscheinlichkeit, danach Test-Matrix, Fixes, Verifikationsstand und
  bewusst nicht getestete Punkte (z. B. Host-Deploy nicht ausgeführt, weil
  DAW lief).

---

## Deliverables pro Audit-Paket

1. Kurzbericht mit Top-Findings (Datei:Zeile, Schweregrad, Repro, Fixidee).
2. Kompakte Test-Matrix (`Fundstelle | Risiko | kleinster Test | Erwartung |
   Status`).
3. Umgesetzte Fixes mit Regressionstests und vollständigem Verifikationslauf
   (echte CMake-Targets; Tests/Skripte bleiben erhalten).
4. Offene Restpunkte/Risiken und Empfehlung für das nächste Paket.
