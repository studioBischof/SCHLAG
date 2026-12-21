---
name: Audio Plugin Bug Audit
description: Audit und Bug-Testing für Audio-Plugins (JUCE, VST3, CLAP, C++/DSP): implizite Zustandsmaschinen, VST3/CLAP-Parität, Audio-Thread-Hygiene, Preset-/Undo-/UI-Audio-Sync, Note-/Event-Lifecycle sowie konkrete Audio-Regressionstests (Nulltest, Fades, Blockgrößen, Sampleraten, Sanitizer). Verwenden für Code-Audits, Bug-Hunting, Härtung oder "finde Fehler in unserem Audio-Plugin".
---

# Audio Plugin Bug Audit

Systematisches Audit und Bug-Testing für C++-Audio-Plugins (JUCE, VST3/CLAP,
DSP-Code, Offline-Render-Harness). Liefere zuerst die **Top-Risiken sortiert
nach Absturz-/Hänger-Wahrscheinlichkeit**, danach eine **kompakte Test-Matrix**
mit Datei:Zeile, Repro/Erwartung und kleinstem passenden Test.

## Arbeitsweise

- Standardmäßig **read-only auditieren**. Fixes nur, wenn der Auftrag sie
  einschließt; dann minimal-invasiv, mit Regressionstest und voller
  Projekt-Verifikation (echtes CMake-Target + Pipeline).
- Vor dem Audit: Build-/Test-Kommandos, Sanitizer-Setups, Referenz-Hashes und
  bekannte Gates aus README/AGENTS/CI/Tools ermitteln. Keine Test-Skripte oder
  Unit-Tests nach dem Lauf löschen.
- Keine Commits/Pushes, keine Referenz-Hashes/Baselines ohne ausdrückliche
  Freigabe aktualisieren oder Schwellen aufweichen, um Fehler zu verstecken.
- Befunde nur mit konkreter Codezeile und Repro-Pfad melden; Vermutungen
  ausdrücklich als offen markieren. Parallelisieren: Zustandsmaschinen,
  RT-Hygiene und Format-Parität eignen sich für getrennte read-only Recherchen.
- **Kein flächendeckendes TLA+.** Formale Modelle nur für kleine, klar
  umrissene Async-/Flag-Protokolle (z. B. Generation-/Timer-Races), wenn ein
  explizites Modell schneller einen Counterexample liefert als Code-Review.
- Der Report endet mit dem Verifikationsstand und den bewusst nicht getesteten
  Punkten (z. B. Host-Test/Deploy nicht ausgeführt, weil die DAW läuft).

## Projekt-Referenzen

- Repository-spezifische Kommandos, Release-Gate und Host-Regeln nicht raten,
  sondern aus `README`, `AGENTS.md`, `NEXT-SESSION.md` und vorhandenen Tools
  ableiten. Fertige Referenzen: `references/schlag-checks.md` für SCHLAG und
  `references/klang-checks.md` für KLANG (Builds, Checks, Sanitizer,
  Release-Gate, Host-Workflow, Diagnose-Env-Variablen).
- Allgemeine Regeln bleiben in dieser Datei; projektspezifische Details nur in
  Referenzdateien, damit der Skill auch für andere Plugins passt.

## 1. Zustände & Übergänge

Liste alle impliziten Zustandsmaschinen, Flags und nicht-atomaren Übergänge
auf – inklusive unmöglicher/widersprüchlicher Kombinationen:

- **Voice-Lifecycle:** idle/active/releasing/stealing; `pendingNote`,
  `pendingVelocity`, Steal-Fade, Retrigger vs. Current Steal; Unison-Gruppen;
  Voice-Count-/Unison-Änderung bei laufenden Noten; Envelope-Ende vs. Steal.
- **Modell-/Engine-Wechsel:** Family-Switch (Braids↔Plaits), Shape-Wechsel
  während Fade-out/Fade-in, `pendingFamily` vs. `shape`, Filter-Oversampling-
  und Filtertyp-Wechsel, Filterzustand/`filterNeedsCoeffs`.
- **Note-/Event-Zustände:** Sustain-Pedal, Latch/Latch-Kill (Parameter-Flanke
  + async Request), All-Notes-Off/All-Sound-Off, MIDI vs. CLAP Note-On/Off/
  Choke, Key-FIFO, `clapNoteId`, `pendingClap*`, Param-Mod-Tabellen/Ringpuffer.
- **Preset-/State-Lebenszyklus:** Preset-Laden (sync/async Timer/Fade),
  Host-State-Restore, Init/Startup, Undo/Redo (Parameter- vs. Preset-Snapshot),
  Save/Save As, Read-only-/Tutorial-Guards, und/oder globale UI-Properties.
  Prüfe Timer + Generation-Counter auf stale Callbacks, Deadlocks, hängende
  `pending`-Flags, falsche Generationen und Überschreiben neuerer Zustände.
- **Reset/Power-Cycle:** `prepareToPlay`, `releaseResources`, Sample-Rate-/
  Blockgrößenwechsel. Welche Flags/Counters/Pending-Felder werden **nicht**
  zurückgesetzt?
- **Hilfsmaschinen:** Idle-Bypass-Gate vs. Vollpfad, Fade-/Smoothing-Gates,
  Auto-Gain-Messfenster, IR-/Tape-Stage-Lifecycles, LFO-/Sequencer-Zustände,
  UI-Overlays/Tutorial-Docking, Popup-Hover/Collapse-Generationen.
- **Invarianten prüfen:** Genau eine klingende Note pro Voice/Stack-Gruppe;
  jeder Start endet oder wird bewusst gestohlen; kein Pending-Rest ohne Owner;
  kein stuck-mute/stuck-fade; kein Schritt wird doppelt/auf falschem Stack
  angewandt; fast-path/idle-path muss bit-identisch zum Vollpfad sein.
- **Typische Bug-Muster:** Generation-Mismatch kehrt zurück, ohne Pending-Flag
  zu löschen; Flag-Rückwechsel während Fade setzt Gain auf 1 oder lässt
  `pendingFamily` stehen; Timer nutzt nur Editor-Generation und sieht Host-
  Restore nicht; `int`-Sample-Counter laufen über; Ringpuffer mit stillem Drop
  von Note-Off/Note-End; leere/ausgelassene Reset-Felder.

## 2. VST3-/CLAP-Parität

- **Parameter:** IDs, Anzahl, Reihenfolge, Ranges, Normalisierung, Defaults,
  Choice-Listen, Anzeige-/Parse-Formatierung, Modulations-Capabilities.
- **State:** `getStateInformation`/`setStateInformation`, Preset-XML,
  ValueTree-Struktur, Host-State-Roundtrip, Migrationen/Idempotenz, Undo-
  Interaktion, globale UI-Keys vs. Preset-Parameter (target-only Keys dürfen
  nicht leaken), Host- vs. Preset-Snapshot.
- **DSP-nahe Metadaten:** Latenz-Reporting (`setLatencySamples`), Tail-Länge,
  Buses/Layouts, Sample-Rate-/Blockgrößen-Verhalten, Bypass.
- **Event-Pfade:** MIDI- vs. CLAP-Direct-Events (`NOTE_ON`, `NOTE_OFF`,
  `NOTE_CHOKE`, `PARAM_MOD`) inklusive Latch/Sustain/Retrigger-Parität,
  Note-ID-Zuordnung, Key-FIFOs, Param-Mod-Ringe und **NOTE_END genau einmal**
  pro gestarteter Note.
- **Build-Parität:** Beide Targets/Defines wirklich kompilieren
  (`-DKLANG_CLAP_PROTOTYPE`-artige Schalter, `#if`-Zweige, nur dort genutzte
  Parameter). Nichts nur im Standard-Build prüfen, was `#if FORMAT` enthält.
  Unbenutzte Parameter nicht einfach namenlos machen, wenn ein anderer Build
  sie im Body verwendet (`[[maybe_unused]]`).
- **Host-Matrix:** Host-spezifische Smoke-Tests (z. B. Bitwig und Reaper) vor
  Release; dabei Fenster nicht in den Vordergrund holen, verdeckte Fenster per
  WGC prüfen und vor Plugin-Rebuilds das Plugin im Host schließen/entfernen.

## 3. Audio-Thread-Hygiene (RT-Safety)

Suche im Aufrufpfad von `processBlock`/Audio-Callback nach:

- **Allokationen/Freigaben:** `new`, `make_unique`, `std::vector`-Wachstum,
  `juce::String`, `File`, `URL`, `std::function`, `AudioBuffer::setSize`/
  `makeCopyOf` ohne `avoidReallocating`, `Convolution::loadImpulseResponse`
  (JUCE dokumentiert wait-free, trotzdem prüfen), FIR/IIR-Filterkoeffizienten
  bei Parameterwechseln, Vorab-Berechnung in `prepare()` statt im Callback.
- **Locks/I/O:** `ScopedLock`, `Mutex`, `CriticalSection`, `SpinLock`, Logger,
  Debug-Dateien, `MessageManager`, `File::*`, Preferences, `callAsync`.
- **Exceptions/Bounds:** throw-Pfade, Array-/Ring-Indizes, Belt-and-Suspenders-
  Clamps (z. B. Engine-`setModel` erwartet Familienindex, nicht Master-Index),
  `std::array`-Caps, Off-by-one bei Fade-/Crossfade-Zählern.
- **Numerik:** `ScopedNoDenormals`, NaN/Inf-Guards an allen Sample-Pfaden,
  DC-/Subsonik-Schutz, Limiter/Soft-Ceiling, Integer-Overflow bei Sample-/
  Mess-Countern, Division durch 0 bei Parametern/Gain.
- **Thread-Handoff:** Welche Felder teilen Message-/Audio-Thread? Atomics nur
  wenn korrekt geordnet; keine non-atomaren Flags/Snapshots, die der Editor
  schreibt und der Audio-Thread liest (oder umgekehrt). Seqlock-/Ringpuffer-
  Muster prüfen.
- **Blockgrößen-/Samplerate-Wechsel:** erster Block nach `prepare`, Wechsel
  zwischen 1/16/64/512/2048 Samples, 44.1/48/96/192 kHz; Pre-Allokation muss
  größer/gleich `maximumBlockSize` sein.

## 4. Audio-Bug-Testing (DSP + Host-Verhalten)

Kleine, deterministische Tests bevorzugen; jeden Befund mit einem konkreten
Test absichern:

- **Null-/Bypass-Tests:** Deaktivierte/gebalancierte Stufe muss bit-identisch
  durchreichen; Idle-Bypass an/aus bit-identisch (Referenz-Hashes); Kaltstart-
  /Re-Entry-Nachweis nach Pause.
- **Fades/Übergänge:** Preset-Wechsel, Modell-/Family-Wechsel, Filtertyp-/
  Oversampling-Wechsel, Stage-Bypass: keine Klicks/Peaks, endliche Dauer,
  kein Rücksprung auf Gain 1 mitten im Fade, kein Hänger bei schnellem
  Hin-und-Her-Schalten (mehrfach pro 5-ms-Fade, Blockgröße 1–64 Samples).
- **Noten-Replay:** gleiche Note mehrfach, Note-Off während Steal/Pending,
  Note-On während Release, Unison-Wechsel bei vollem Pool, Latch/Sustain-
  Kombinationen, All-Notes-Off/Kill, MIDI vs. CLAP-Note-IDs inklusive
  überlaufender Event-Bursts und mehrfacher Note-Ends.
- **Extremwerte/Audio-Safety:** maximale Drive-/Resonanz-/Saturations-/
  Modulationswerte, steile Sprünge, lange Stille + plötzlicher Einsatz,
  Denormal-Tails, NaN/Inf-Injektion, Sample-Rate-Extreme; Ausgabe auf
  Endlichkeit, DC, Subsonik, Slew, Headroom prüfen.
- **State-/Preset-Tests:** Host-State-Roundtrip, Preset-XML-Reparatur
  (legacy Entities), Migrationen/Idempotenz, Undo/Redo-Snapshot-Roundtrip,
  URL-/Pfad-/Name-Validierung, Tutorial-Read-only, target-only Global-UI-Keys,
  Save-Dialog-State, Timer-Races (40-ms-artige Fades + Host-Restore).
- **DSP-Invarianten:** Stimmung/Kalibrierung (Frequenz, Trim), Filter-
  Stabilität, Hysterese-/Solver-Grenzen (`|M| <= Limit`), Pegel-/Makeup-Logik,
  Crossfade-Längen, Oversampling-Latenz, Sequencer-Timing.
- **Fuzzing & Langzeit:** Gesäte Zufallsfolgen aus MIDI-Events, Parameter-
  Sprüngen, Preset-Wechseln und Blockgrößenwechseln mit Invarianten-Asserts
  (kein NaN/Inf, jede Note endet genau einmal, kein Stuck-Mute, State-
  Roundtrip stabil, Counter ohne Overflow); Long-Run-Soak über mehrere
  virtuelle Stunden für Zähler/Timer/Fades.
- **Host-/Performance-Matrix:** Wenn Hosts oder `pluginval` verfügbar sind,
  Smoke-Tests in echten Hosts (z. B. Bitwig, Reaper) plus Offline-Benchmark
  gegen Baseline; CPU-Ausreißer in den RT-Pfaden (Allokationen, Locks) sind
  ebenso Bugs wie falsche Samples.
- **Werkzeuge:** Projekt-Harness für Block-Render/Nulltest/Content-Checks,
  `--unit-tests`, ASan/UBSan/TSan/MSVC `/analyze`/clang-tidy falls vorhanden;
  bei fehlendem Tool kit Fehlen melden statt überspringen. Test-Hooks sparsam
  und klar als Test-API markieren, wenn Schwarzbox-Tests zu grob sind.
- **Testmatrix-Format:** `Fundstelle | Risiko | kleinster Test | Erwartung |
  Status (behoben/offen)`. Top-Liste zuerst, sortiert nach Crash-/Hang-
  Wahrscheinlichkeit, danach die vollständige Matrix.

## 5. Fixes & Verifikation

- Vor einem Release/einem Tag: Release-Gate prüfen (projektspezifische
  Referenz, für SCHLAG `references/schlag-checks.md`): sauberer Stand, Version
  konsistent, alle Pflicht-Checks grün, Host-Smoke-Tests, reproduzierbares
  Paket (Größe + SHA-256 + Inhalt), keine Commits/Pushes/Uploads ohne Freigabe.
- Erst Befund reproduzieren (Test oder Counterexample), dann minimal fixen;
  Randfälle (Blockgröße, Rate, Format-Schalter, Timer-Race) mit abdecken.
- Nach Codeänderungen: Projekt-Check-Pipeline laufen lassen (z. B.
  `pwsh tools/run-checks.ps1`), echte CMake-Targets bauen (inkl. CLAP/VST3-
  Shared-Code; Host-Deploy nur, wenn die DAW geschlossen ist), Unit-Tests
  ausbauen und Sanitizer/Statik bei Bedarf nachziehen.
- Neue Tests nicht löschen; offene Restpunkte (z. B. nicht getesteter Host-
  Deploy weil DAW läuft, ungeprüfte Vendor-Funde) explizit im Abschluss
  nennen.
