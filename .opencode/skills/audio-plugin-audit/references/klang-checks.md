# KLANG-spezifische Checks (Referenz)

Gilt nur für das Repository `KLANG` (Audio-Plugin, JUCE, VST3/CLAP). Generische
Regeln und Checklisten stehen in `../SKILL.md`.

## Verifikationspflicht nach Code-/DSP-/UI-Änderungen

```powershell
pwsh tools\run-checks.ps1
# Erwartet: run-checks: pass=37 fail=0 known-fail=0 nulltest=11/11 bench=14/14 ...
```

- Audio-Safety ist Gate: `build\KLANGRender_artefacts\Release\KLANGRender.exe --check-audio-safety`
  (225 Fälle; Details `docs/audio-safety.md`, Schwellen `tools/audio-safety-limits.json`).
- Weitere Harness-Checks: `--unit-tests` (derzeit ~1393 Checks), `--validate-content`,
  `--verify-layout tools/spacing-expect.json`, `--check-aux-osc`,
  `--check-internal-spread`, `--check-modmatrix`, `--check-default`,
  `--osc-switch-test`, `--lfo-check-clap <preset.xml> 64 2.0 out.wav 60`
  (nur `build-clap`), `--aux-drag-snapshot out.png preset.xml 0.5`.
- Referenz-Hashes (`tools/reference-hashes.json`) und Bench-Baseline
  (`tools/bench-baseline.json`) nur bei beabsichtigter Klangänderung bzw.
  Freigabe aktualisieren. Schwellen nicht aufweichen.
- Statische Analyse/Sanitizer (eigene Build-Verzeichnisse, gitignored):
  ```powershell
  pwsh tools\run-static-analysis.ps1 -Mode tidy      # build-tidy/clang-tidy.log
  pwsh tools\run-static-analysis.ps1 -Mode analyze   # build-analyze/msvc-analyze.log
  pwsh tools\run-static-analysis.ps1 -Mode ubsan     # build-ubsan/ubsan-run.log
  pwsh tools\run-static-analysis.ps1 -Mode asan      # build-asan
  ```
  Stand 21.12.2026: tidy 0/0, `/analyze` 0/0, UBSan `own=0 vendor=0` (Ignorelist
  `tools/ubsan-ignorelist.txt`).

## Builds (echte CMake-Targets)

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' --build build --config Release --target KLANG_VST3
& 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' --build build-clap --config Release --target KLANG_CLAP
```

- `KLANG_VST3`/`KLANG_CLAP` deployen nach `../VST3` bzw. `../Clap` und starten
  danach automatisch `run-checks.ps1`. **Nur bei geschlossener DAW bauen/deployen.**
  CLAP braucht `build-clap` mit `-DKLANG_CLAP_PROTOTYPE=ON`.
- Nur-Clap-Kompilat prüfen ohne Deployment:
  `cmake --build build-clap --config Release --target KLANG` (Shared Code mit
  `KLANG_CLAP_PROTOTYPE=1`).
- `KLANGRender` baut ohne Deploy: `--build build --config Release --target KLANGRender`.

## Release-Gate (vor Tag/Release)

1. Sauberer Stand, Version in `CMakeLists.txt`/README konsistent, Content aus
   `Documents/KLANG/` ggf. in Factory-Pfade (`presets/`, `themes/`,
   `docs/Compressor-Tutorial.md`, `docs/tutorials/`) übernommen.
2. Beide Plugin-Targets bauen (DAW zu), `run-checks.ps1` grün.
3. Kurzer Host-Smoke-Test (Bitwig/CLAP + VST3): Note-On/Off, Latch/Sustain,
   Preset-Wechsel, Undo/Redo, Save/Reload; Fenster nicht in den Vordergrund
   holen; verdeckte Fenster per WGC prüfen.
4. `pwsh tools\release.ps1` ausführen; Größe und SHA-256 notieren/prüfen,
   ZIP-Inhalt (8 Einträge: `KLANG.vst3/...`, `KLANG.clap`, Manuals,
   3 Screenshots) verifizieren; `out/` ist gitignored.
5. Keine Commits/Pushes/Release-Uploads ohne ausdrückliche Freigabe.

## Nützliche Diagnose-Umgebungsvariablen (nur Entwicklung/Test)

- `KLANG_NO_IDLE_BYPASS=1` – Idle-Bypass aus (A/B-Nulltest).
- `KLANG_NO_FILTER_OS=1`, `KLANG_FORCE_FILTER_OS=1` – Filter-Oversampling A/B.
- `KLANG_OS_PASSTHROUGH=1` – Filter-Oversampling-Wrapper messen.
- `KLANG_NO_ENV_SHARING=1`, `KLANG_NO_COEFF_SHARING=1`,
  `KLANG_NO_COEFF_TARGET_CACHE=1`, `KLANG_NO_FILTER_PACK=1` – Optimierungs-AB.
- `KLANG_FILTER_TEST_HZ=<hz>` – Sinus-Testton im Frequenzgang-Messpfad.
- `KLANG_RANDOM_SEED=<n>` – reproduzierbare Noten-/Random-Seeds.

## Host-Arbeitsregeln (Bitwig)

- Plugin vor Rebuild im Host **entfernen/schließen**; danach den neuesten
  (untersten) KLANG-Eintrag im Browser einfügen.
- Fenster nie per `SetForegroundWindow`/TOPMOST nach vorn holen. Headless
  `KLANGRender`-Snapshots bevorzugen; verdeckte Fenster per WGC;
  `PrintWindow` nur nach Schwarz-Check.
- Deploy-Ordner enthalten nur Plugin-Bundles (`../VST3`, `../Clap`).
- `run-checks.ps1` sichert/restauriert `Documents/KLANG/ui/gui-state.json`.
- Agent-Regeln für KLANG: siehe `AGENTS.md` im Repo.
