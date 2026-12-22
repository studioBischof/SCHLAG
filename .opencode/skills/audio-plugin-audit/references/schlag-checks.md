# SCHLAG-spezifische Checks (Referenz)

Gilt für das Repository `SCHLAG` (`C:\Users\bjoern\Documents\OpenCode\SCHLAG`):
Drum-Synthesizer-Plugin (JUCE, VST3/CLAP/Standalone) auf Basis der LXR-02-
Firmware-Engine (C, per Zig-COFF/`lxr_engine` eingebunden) und der
KLANG-Shared-UI (`../KLANG/shared`). Generische Regeln: `../SKILL.md`.

## Projektstruktur (schnell orientieren)

- `src/PluginProcessor.*` – APVTS (~285 Parameter), Engine-/Parameter-/FX-Sync,
  MIDI (Kanal 1: 36–42 → Voices 0–6; Kanäle 2–8 chromatisch), Transport,
  State-XML v1 inkl. Patterns.
- `src/model/PatternModel.*` – 64 Patterns × 7 Tracks × 64 Steps (PatV03).
- `src/model/PresetManager.*` – Kits/User-Presets/Pattern-Sets, Morph-Save.
- `src/model/Morph.h`, `VoiceGroups.h` – Firmware-Interpolation, Voice-Copy.
- `src/engine/*` – C++-Facade `LxrEngine`, Resampler, `SeqClock`.
- `engine/` – LXR-02-Firmware-C-Quellen (zig cc → COFF, Patches dokumentiert),
  `engine/lxr_bridge.c`, `engine/lxr_entropia.c`.
- `src/ui/*`, `src/PluginEditor.*` – Editor, Seiten, BrowserPopup, Snapshots.
- `tests/PatternModelTest.cpp` – Unit-Tests (`SCHLAGTests`).
- `src/RenderTest.cpp` – Headless-Harness `SCHLAGRender`.

## Bauen (echte CMake-Targets)

```powershell
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
cd C:\Users\bjoern\Documents\OpenCode\SCHLAG

& $cmake --build build --config Release --target SCHLAG_VST3 -- /m:4
& $cmake --build build --config Release --target SCHLAG_Standalone -- /m:4
& $cmake --build build --config Release --target SCHLAGRender -- /m:4
& $cmake --build build --config Release --target SCHLAGTests -- /m:4
& $cmake --build build --config Release --target SCHLAGMockup -- /m:4

# CLAP (separater Build, einmalig mit -DSCHLAG_CLAP=ON konfigurieren)
& $cmake --build build-clap --config Release --target SCHLAG_CLAP -- /m:4
```

- VST3/CLAP werden per POST_BUILD via `../KLANG/cmake/deploy-vst3.ps1` nach
  `../VST3/SCHLAG.vst3` bzw. `../CLAP/SCHLAG.clap` kopiert (Lock-Handling über
  `.old`). **Nur bei geschlossener DAW bauen/deployen.**
- Engine C-Quellen benötigen Zig 0.17.1 (`../LXR-02/.toolchain/...`, Override
  `-DSCHLAG_ZIG=<path>`). `SCHLAG` nutzt JUCE/clap-juce-extensions unter
  `../KLANG/vendor`.
- Kalte `build/`-Reconfigs vermeiden, wenn nur Skill-Doku geändert wurde: Diese
  Datei und `.opencode/` sind reine Doku, kein Build-/Runtime-Anteil.

## Headless-Checks & Tests

```powershell
$r = '.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe'
& $r --engine
& $r --smoke out.wav 36
& $r --seq out.wav 120
& $r --state
& $r --idle processor
& $r --idle processor-fx-sends
& $r --meter
& $r --hihat
& $r --presets
& $r --presetbrowser
& $r --fx
& $r --resize
& $r --morph
& $r --voiceclip
& $r --graphs
& $r --skipbench
& $r --snapshot out\mockup
& $r --logo out\logo.png 4

.\build\SCHLAGMockup_artefacts\Release\SCHLAG Mockup.exe --snapshot out\mockup
powershell -NoProfile -ExecutionPolicy Bypass -File tools\compare_snapshots.ps1 -RefDir preview -RefPrefix mockup -TestPrefix out\mockup
.\build\SCHLAGTests_artefacts\Release\SCHLAGTests.exe   # PatternModel (5280 Checks)
pwsh -NoProfile -ExecutionPolicy Bypass -File tools\run-checks.ps1   # 23 Gates (Stand 0.2.0-alpha)
```

- Die Modi/Marker in `docs/ROADMAP.md` / der README sind die aktuelle
  Referenz; vor neuen Tests immer den vorhandenen Harness-Modus wiederverwenden
  statt neue Tools zu bauen.
- **Stand 0.2.0-alpha gibt es `tools/run-checks.ps1` mit 23 Gates** (Unit-Tests,
  19 Headless-Modi/Idle-Szenarien inkl. `--graphs`, Audio-Safety, Smoke, Seq).
  `--skipbench` ist ein diagnostischer SeqClock-Large-Locate-Benchmark, kein
  Pass/Fail-Gate. Statische Analyse/Sanitizer (ASan/UBSan, clang-tidy,
  `/analyze`) wurden für SCHLAG noch nicht als Skript eingerichtet.
- **Bewusst offen/akzeptiert (Audit, nicht geändert):** `SeqClock`-Shuffle/
  Large-Locate-Skip, `fxSetMode`-Memset, `SafetyStage`, MIDI-Note-Off, CLAP-Bus-
  Wrapper.
- Engine-Grenze beachten: Viele DSP-Funde liegen in den portierten
  `engine/`-C-Quellen; bei UBSan/ASan die Pfade nach `engine/` vs. `src/`
  trennen und Firmware-/Port-Patches dokumentieren (`../LXR-02`).

## Presets & State

- Preset-Bibliothek: embedded ELABS-Kits + User-Presets unter
  `Documents/SCHLAG/presets` (Formate/Ordner siehe `PresetManager`),
  UI-State in `Documents/SCHLAG/ui/gui-state.json`.
- State-XML v1 enthält Parameter **und** Patterns; Roundtrip immer mit
  `--state` / `SchlagAudioProcessor::getStateInformation`/`setStateInformation`
  prüfen, inklusive Morph-/Voice-Copy-Marker und Modular-Bypass.
- Morph-Laden/Save (`SAVE MORPH AS NEW PRESET`) muss APVTS-Werte, Preset-Liste
  und State-Roundtrip konsistent halten; State-Restore darf keine
  Preset-Reloads/Listener-Schleifen auslösen (`loadingState`-Schutz prüfen).

## Bekannte Roadmap-Bereiche (Stand 0.2.0-alpha)

Umgesetzt und im Stand abgenommen (22.12.2026): FX-Sends-Matrix, Morph/Voice-Solo,
Voice-Copy, Sequencer-Detail-Lanes/Undo/Kit-Follow/Note Lock, Multi-Out
(`voiceOut1..6`), Multi-Instance-Isolation, Presets/Bibliothek, Release-Zip
0.2.0-alpha (mit `LICENSE`/`NOTICE.md`), AEG-/Filter-Grafiken, SCOPE
(PRE/POST/LFO), MIDI Solo, Editor 740×776.

Optional/später offen laut `docs/ROADMAP.md`: Master-Filter, C.7 (Song/PERF/
Copy-Clear/Maestro/großer Browser), MixerCurveOverlay, Meter-Position,
Factory-Preset-Kuratierung, Preset-Verwaltung/Live-Import, `pluginval`,
Endnutzer-Manual, Firmware-Ideen F2–F7. Bei Systemaudits nicht als „fertig“
auditieren, was nur Platzhalter ist; vor Release als Gesamtsystem prüfen.

## Empfohlener Audit-Fahrplan für SCHLAG (wenn Features stehen)

1. **Gate zuerst:** `SCHLAGRender`-Suite + `SCHLAGTests` + Snapshot-Vergleich
   in ein Check-Skript bündeln; Referenz-WAV-Hashes/Nulltest und Idle-Stille
   (`--idle processor`, `--idle processor-fx-sends`) als Gate; ASan/UBSan/
   Static-Analysis-Rezepte ergänzen.
2. **Zustandsmaschinen:** 6/7 Drum-Voices inkl. Choke/Hi-Hat CL/OP,
   Sequencer-Clock/Transport (Host vs. intern, Song-Position, Loop/Reset),
   Pattern-Undo/Redo, Preset-/Morph-/Voice-Copy-Zustände, State-Restore-
   Listener, Multi-Instance.
3. **VST3/CLAP-Parität:** `build` vs. `build-clap` (CLAP-Direct-Events?
   gemeinsame APVTS, State-XML, Deploy-Pfade, Editor-Skalierung).
4. **RT-Hygiene:** `processBlock`-Pfad durch `SchlagAudioProcessor` →
   `LxrEngine` → Engine-C; Allokationen/Locks/Logging/Denormals/NaN-Guards,
   Parameter-Sync aus APVTS-Listenern auf dem Audio-Thread (Morph-/FX-Sends-
   Mapping), Resampling/Blockgrößen.
5. **Audio-Bug-Tests:** deterministische Note-Replays (Kanal 1 36–42 + 2–8),
   Decay/Trigger-Kanten, Hi-Hat-Toggle, Sequencer-Timing inkl. Swing/Shift,
   FX-Send-Tails, Morph-Interpolation, Pattern-/Preset-Roundtrips,
   Snapshot-Pixelvergleich; danach Host-Smoke (Bitwig, Fensterregeln) und
   Release-Paket.

## Host-/Release-Regeln

- Bitwig-Fenster nicht nach vorn holen; vor Rebuild/Deploy Plugin im Host
  schließen/entfernen; Deploy-Ordner nur Plugin-Bundles.
- Release-Gate: Version/README/Docs konsistent, alle Harness-Modi + Tests +
  Snapshots grün, Host-Smoke-Test, reproduzierbares ZIP mit Größe + SHA-256,
  keine Commits/Pushes/Uploads ohne Freigabe.
