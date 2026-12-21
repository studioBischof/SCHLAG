# SCHLAG — Architektur-Spec (VST3 + CLAP Instrument)

Stand: 20.12.2026
Erstellt von: `architect` (deepseek-v4-pro) auf Basis von `docs/HANDOFF.md` und Code-Recherche in
`SCHLAG`, `LXR-02` (C-Engine + Rust-Port), `KLANG` / `KLANG-clap` (VST3+CLAP-Referenz).
Verbindlich für die Umsetzung; Ergänzungen/Entscheidungen stehen in Abschnitt 8.

**Kontext.** SCHLAG ist heute ein reiner UI-Prototyp: `SCHLAG/src/Main.cpp` (2897 Z.) baut einen
`SchlagMockupComponent : Component` in einer Standalone-`JUCEApplication`, hält aber bereits einen
echten `MockProcessor : AudioProcessor` (Main.cpp:121–259) nur wegen des APVTS. Die
Parameter-Tabellen kommen aus `SchlagData.h` (generiert aus `LXR-02/src/param_table.rs`). Ziel:
das Mockup-UI unverändert (740×696, 3×224 px, Dark/Cream) mit der LXR-02-C-Engine zu einem
ladefähigen VST3+CLAP-Instrument verbinden.

---

## 1. Mentales Modell

### Komponenten & Verantwortlichkeiten

| Komponente | Datei(en) | Verantwortung |
|---|---|---|
| `SchlagAudioProcessor : juce::AudioProcessor` | `src/PluginProcessor.h/.cpp` | Besitzer von APVTS, Engine-Wrapper, Sequencer-Modell, Preset/Kit/Morph-Zustand; `processBlock`, `get/setStateInformation` |
| `LxrEngine` (C++-Facade) | `src/engine/LxrEngine.h/.cpp` | RAII-Kapsel der C-Engine; `init/setParam/getParam/setFader/noteOn/render` + Sequencer-/FX-Facade; hält Resampler + Block-Puffer |
| C-Engine `lxr_engine` (STATIC) | `engine/**` (Kopie aus LXR-02) | Firmware-DSP-Subset + `lxr_bridge.c` + `lxr_entropia.c` + `lxr_stubs.c` + `shim/`; C-Globals, nicht thread-safe |
| `LxrResampler` | `src/engine/LxrResampler.h/.cpp` | 44,14 kHz → Host-Rate (Port von `engine.rs:304–383`), 4 Kanäle (Out1 L/R, Out2 L/R) |
| `SeqClock` | `src/engine/SeqClock.h/.cpp` | Host-synchroner 96-PPQ-Takt (Port von `engine.rs:226–298`): Step alle 24 Ticks, Shuffle, `lxr_seq_skip_steps` beim Positionieren |
| `PatternModel` | `src/model/PatternModel.h/.cpp` | 64 Patterns × 7 Tracks × 64 Steps, PatV03 (3663 B); Step-Daten, Locks, Längen, Kit-Nr. (Port von `seq.rs`) |
| `PresetManager` / `Morph` | `src/model/PresetManager.*`, `src/model/Morph.*` | Factory-/User-Presets, KIT A/B, Morph-Interpolation, Morph-Save |
| `SchlagAudioProcessorEditor : AudioProcessorEditor` | `src/PluginEditor.h/.cpp` | Hostet die UI; delegiert an `SchlagEditorComponent` |
| `SchlagEditorComponent` (+ Seiten) | `src/ui/*` | Port von `SchlagMockupComponent`; HeaderBar, VoicePage, FxPage, SeqPage, MorphPage, SettingsPage, Theme |
| `SCHLAGRender` (Console) | `src/RenderTest.cpp` | Headless: Audio-Smoke-Test (WAV) + UI-Snapshot-Vergleich (Port von `--snapshot`) |

### Daten- & Kontrollfluss

```
UI (Message-Thread)          Audio-Thread                      C-Engine (nur Audio-Thread)
  Widget ──apvts.setValueNotifyingHost──▶ APVTS ──getRawParameterValue──▶ LxrEngine::setParam ──▶ lxr_set_param
  Transport/Play/Rec ──▶ SchlagAudioProcessor::setTransportState (atomic) ──▶ SeqClock ──▶ lxr_seq_tick/start/stop
  MIDI-In (Host) ────────────────────────────────────────────────▶ noteOn/Off ──▶ lxr_note_on(voice, note, vel)
  Pattern-Edit (UI) ──▶ PatternModel (mutex, dirty-Flag) ──▶ sync (Audio) ──▶ lxr_seq_read/write_pattern
  Preset laden ──▶ setStateInformation ──▶ apvts.replaceState + PatternModel + Engine-Abgleich
  Engine ──▶ lxr_render(out1L/R, out2L/R) ──▶ LxrResampler ──▶ masterVolume/tune ──▶ AudioBuffer (Stereo [+Out2])
```

Grundregel: **Die C-Engine wird ausschließlich auf dem Audio-Thread berührt.** `lxr_*` sind weder
thread-safe noch reentrant; Zustand liegt in C-Globals (`lxr_bridge.h:2`, `engine.rs:1–6`).

### Zustände & Grenzen

- **Audio-Thread vs. Message-Thread:** Parameter fließen nur über APVTS; `processBlock` liest
  `getRawParameterValue(...)` und wendet nur *geänderte* Werte an (uint8-Vergleich gegen
  `activeParameters`-Kopie). Pattern-/Sequencer-Edits: `PatternModel` mit `std::mutex` + dirty-Bit,
  Audio-Thread übernimmt per `lxr_seq_read_pattern` (wie Rust `sync_sequencer`, `lib.rs:467–522`).
- **Blockgrößen-Grenze:** Engine rendert fest 64 Frames (`LXR_BLOCK_FRAMES`) bei 44 140 Hz;
  Host-Block ist beliebig. `LxrEngine::render` pullt 64er-Blöcke durch den Resampler und puffert
  den Rest (Carry).
- **Eine Engine-Instanz pro Binary:** mehrere Host-Instanzen teilen sich die C-Globals → MVP
  unterstützt **eine** aktive Instanz; Mehr-Instanzen-Isolation ist Vollausbau (Abschnitt 6).
- **Clock/Tempo:** Host-`PlayHead` liefert `isPlaying/bpm/ppqPosition`; `SeqClock` synchronisiert,
  `lxr_fx_clock(beat, bpm)` speist den synced Ring-LFO.

---

## 2. Engine-Strategie

### Empfehlung: **A — C-Engine als CMake-STATIC-Lib `lxr_engine`, C++-Facade `LxrEngine`**

Der DSP-Kern wird unverändert aus dem LXR-02-Repo übernommen, als C-Static-Lib gebaut und direkt
in das Plugin gelinkt. Der bestehende Rust-Port dient als exakte Referenz für die C++-Bridge (er
kapselt exakt dieselbe C-API).

**Zu übernehmende Dateien** (komplett, unverändert):

- `engine/firmware/Core/Src/Soundengine/**` — 43 `.c`, davon **ausschließen** (`build.rs:9–17`):
  `Soundengine.c`, `cs4344_cs5343.c`, `AudioCodecManager.c`, `TriggerOut.c`, `USB/`,
  `MIDI/Uart.c`, `MIDI/CortexParser.c`.
- `engine/firmware/Core/Src/Preset/initKit.c`, `engine/firmware/Core/Src/menu/Cc2Text.c`
- `engine/lxr_bridge.c` (+ `.h`), `engine/lxr_entropia.c`, `engine/lxr_stubs.c`
- `engine/shim/{stm32f7xx_hal.h, stm32f7xx.h, fatfs.h, usbd_cdc.h}` (Header-Ersatz für STM32-HAL)
- Include-Pfade: `engine/shim`, `Core/Inc`, `Core/Inc/Soundengine`, `Core/Inc/Soundengine/DSPAudio`
- **Patches sind bereits im Baum angewendet** (`0001…0005`; `README.md:409–427`; verifiziert z. B.
  `Distortion.c:143`, `wavetable.h:40–42`, `Delay.c:101–103`, `mixer.c:60,77`,
  `Reverb.c:37–38`). **Keine Aktion nötig.**

**Nötige Anpassungen / Risiken beim Compiler:**

Der Rust-Port baut mit Zig/clang auf `x86_64-pc-windows-gnu` (`-std=gnu11 -include
shim/stm32f7xx_hal.h -Dsection(x)=used -O3`; `build.rs:49–70`, `.cargo/config.toml`). Für MSVC ist
das **ungetestet**. Empfehlung in Prioritätsreihenfolge:

1. **`clang-cl`** (VS-LLVM-Toolset, `-T ClangCL` oder `CMAKE_C_COMPILER=clang-cl`): beherrscht
   `__fp16` (13 Dateien: `FxRamBuffer.*`, `FxBus.c`, `Delay.c`, `Reverb.*`, `AllpassDelay.*`,
   `VerbDelay.*`, `VerbModDelay.*`, `lxr_entropia.c:35`), `__attribute__`, `__builtin_clz`
   (`shim/stm32f7xx_hal.h:17`), `_Static_assert` (C11) und `-include`-Preinclude — und erzeugt
   COFF-Objekte für den MSVC-Linker. **Niedrigstes Risiko.**
2. **MSVC `cl`**: bräuchte einen kleinen Shim: `__fp16`→`float`/`_Float16`-Ersatz, `section(x)`→leer
   (d. h. `__attribute__((used))`→`__declspec(selectany)` bzw. weg), `__builtin_clz`→
   `_BitScanReverse`, `_Static_assert`→C11 `static_assert` (von `cl` inzwischen teilweise
   unterstützt), `M_PI` via `_USE_MATH_DEFINES`. Machbar, aber eigener Wartungsaufwand.
3. **Zig/clang im MinGW-Modus** (wie das Original) → Objekte, dann COFF-Link; erfordert
   Zig-Toolchain im Build. Nur als Fallback.

Für MVP: **Variante 1 (`clang-cl`)**, da minimal-invasiv; als offene Frage markiert, ob die 48 `.c`
darunter warnungsfrei bauen (Risiko 3).

**Gegenoptionen:**

- **B — Rust-Engine via FFI/staticlib:** Der Rust-Port kapselt die C-Engine bereits; man könnte
  `lib.rs`/`engine.rs` als `cdylib`/`staticlib` bauen und aus C++ laden. **Verworfen:** doppeltes
  Toolchain-/FFI-Geflecht (Rust+Zig+MSVC in einem Build), kein Gewinn gegenüber direkter
  C-Einbindung, und der JUCE-Host (MIDI/Transport/Preset) müsste trotzdem in C++ nachgebaut
  werden. Nur sinnvoll, falls die Rust-Seite (Sequencer/Preset/Maestro) als Ganzes übernommen
  werden soll — das ist aber nicht das Ziel.
- **C — Neuimplementierung:** **Verworfen** für den Kern (Soundidentität, Wavetables ~286 KB,
  Transient-Tabellen, Init-Kit, Patches); nur die *umliegende* Logik (Resampler, Clock,
  Pattern-Modell, Preset) wird neu in C++ geschrieben, der DSP bleibt C.

**Konsequenzen dieser Wahl:**

- **Aufwand:** gering (Kopieren + CMake-Target + Facade). **Build-Risiko:** mittel (Compiler s. o.).
  **Lizenz:** GPL-3.0-only wirkt auf das gesamte Plugin (Abschnitt 6). **Determinismus:** gegeben
  (fester LCG-Seed `lfo_seed=0x2545f491`, feste Rate/Blockgröße, `lxr_entropia.c:41`).
- **Thread-Safety:** die Facade erzwingt „nur Audio-Thread“; keine Locks in der Engine selbst.
- **Stimmen:** 6 Klang-Voices (`voiceArray[3]`+`snareVoice`+`cymbalVoice`+`hatVoice`) + 7 Trigger
  (`voice 0..6`; 5=CL HH `isOpen=0`, 6=OP HH `isOpen=1`, eine gemeinsame `hatVoice`;
  `lxr_bridge.h:33`, `MidiVoiceControl.c:30–64`).

---

## 3. Parameter- & Zustandsmodell

### Quelle der Wahrheit

- **Kanonisch:** `LXR-02/src/param_table.rs` — `PARAMS` (234 Einträge, Index 1..245, fehlen
  0,5,97,98,127,221–227,244,246), `INIT_KIT` (246 Werte), `Display { Plain, Offset(i32),
  Names(&[&str]), ModTarget }`.
- `SchlagData.h` wird **neu** aus `param_table.rs` generiert (Generator `tools/gen_mockup_data.py`
  anpassen/ersetzt durch `tools/gen_params.py`-Logik); nicht aus der alten `SchlagData.h`
  weitervererben. **Offene Frage:** `SchlagData.h` hat 233 Einträge, `param_table.rs` 234 —
  Differenz von 1 beim Regenerieren auflösen (vermutlich ein `Display`-Sonderfall im
  Mock-Generator).

### APVTS-Parameter-IDs & Ranges

- `juce::UndoManager` an APVTS (`apvts(*this, &undoManager, "PARAMETERS", layout)`, wie
  `PluginProcessor.cpp:1211`).
- **LXR-Parameter:** ID `"p<index>"`, gespeichert **roh 0..127** (1:1 zu `lxr_set_param(idx,
  uint8_t value)`). `kind`/`offset`/`choices` dienen **nur der Anzeige**:
  - `Plain` → `AudioParameterInt` (0..127)
  - `Offset(n)` → `AudioParameterInt` mit `stringFromValue` = `v-n` (Signierung wie
    `addIntParam(..., signedDisplay)`)
  - `Names` → `AudioParameterChoice`
  - `ModTarget` → `AudioParameterChoice` (Ziele aus `MOD_TARGETS`); geht **nicht** als Wert an die
    Engine, sondern über `send_mod_target` (`lxr_bridge.c:49–66`, `PAR_VEL_DEST_1..6=149–154`,
    `PAR_TARGET_LFO1..6=167–172`).
  - **Ignorieren:** `PAR_BANK_CHANGE`(127) und `PAR_VOICE_LFO1..6`(161–166) — `is_ignored_param`,
    `lxr_bridge.c:34–38`.
- **Zusatzparameter (Nicht-LXR):** `fader1..6` (0..100 → `lxr_set_fader(i, v/100)`),
  `masterVolume` (0..100, C++-Gain), `masterTune` (−24..24, auf Note), `morph` (0..100),
  `morphKitA`/`morphKitB` (Preset-Choice), `lock1Dest`/`lock2Dest`, `fxOn`/`seqOn`/`morphOn`
  (OFF/ON).
- **FX-Parameter** (map auf `lxr_fx_set(id, value)` + `lxr_fx_set_mode`; IDs aus
  `lxr_bridge.h:42–79`): `fxDelay*` (Type/Time/Range/Tone/Feedback/Return), `fxVerb*`
  (Type/Size/Decay/Tone/Variation/Return), `fxRing*` (Wave/Freq/Return/LfoRate/LfoDepth/LfoWave/
  LfoSync, 16 Sync-Stufen), `fxDrive*` (Type/Amount/Color/Tone/Level/Mix/Bias), `fxComp*`
  (Ratio/Attack/Release/Thresh/Gain/Mix/Knee). Sends-Matrix (18 Werte) als späterer Ausbau.
  Master-Filter (Freq/Reso) bewusst erstmal raus (HANDOFF §5).
- **Count-Skizze:** 234 LXR + 6 Fader + 4 Master + 2 Morph-Kit + 2 Lock + 3 On + ~33 FX ≈ 285
  Parameter.

### Pattern-Daten

- Format PatV03, `LXR_PATTERN_BYTES=3663`, `LXR_NUM_PATTERNS=64` (`lxr_bridge.h:91–92`). Layout/
  `StepData` aus `seq.rs` übernehmen: Velocity (untere 7 Bit Byte0, Bit7=substep), Prob 0–100, Note
  0–127, 2 Lock-Slots (`dest`/`value`, 0xff=aus), Flam/Ratchet 0–5, Shift −7..+7 (high nibble
  Timing), Track-Länge 1..64 (0=16), Kit-Nr.; `empty_pattern()` (Velocity 127, Prob 100, Note 60,
  Timing 0x70, Länge 16).
- **MVP:** 64 Steps × 7 Tracks, Solo/Mute, Length, Play/Rec, Velocity-Ansicht; Locks/Prob/Note/
  Ratchet/Shift erst im Vollausbau (HANDOFF §6).
- `PatternModel` hält 64 Patterns in `std::vector<std::array<uint8_t,3663>>` unter `std::mutex` +
  `dirty`-Bitmasken (Port von `SeqShared`, `seq.rs:397–525`).

### Kit / Preset / Morph

- **Preset =** kompletter APVTS-State (Voice-Parameter + FX + Fader + Master) + Pattern-Set +
  KIT A/B-Wahl. **Factory** unter `presets/` als eingebettetes ZIP (`juce_add_binary_data`, wie
  `KlangPresets.zip`), **User** unter `Documents/SCHLAG/Presets`. KIT A/B wählen Presets; Morph
  (0..100) interpoliert A→B (Referenz: `lib.rs:762 morph_interpolates_like_the_firmware`).
- **Morph-Save:** aktuellen Morph-Stand als neues Preset speichern, `morph=0` (HANDOFF §7).

### Serialisierung (`get/setStateInformation`)

- Binärblock = XML-String (`apvts.state.createXml()` → `copyXmlToBinary`, wie KLANG). Root **mit
  Versionsfeld**:
  ```xml
  <SCHLAG version="1">
    <parameters>…apvts.state…</parameters>
    <morph kitA=".." kitB=".." value=".."/>
    <patterns base64="…"/>   <!-- nur dirty/aktive Patterns, 3663 B je Pattern -->
  </SCHLAG>
  ```
  `setStateInformation` lädt APVTS (`replaceState`), Pattern-Set, dann Engine-Abgleich (Parameter +
  Patterns dirty). KLANG verzichtet auf ein Versionsfeld im APVTS-XML — **hier explizit
  einführen**, da das Pattern-Format sich ändern wird.

### Undo/Redo-Grenzen

- APVTS-Undo über `UndoManager` (kostenlos mit APVTS). **MVP:** Undo deckt Parameter, *nicht*
  Pattern-Edits (eigener `PatternUndo` später). Grenze im UI dokumentieren.

### Settings

- Theme (Dark/Cream), User-Folder + Rescan, Routing-Mode (Stereo/Multi, nur Anzeige). Persistiert
  in `Documents/SCHLAG/ui/gui-state.json` (versioniert, wie `gui-state.json` in KLANG).

---

## 4. UI-Portierung

### Datei-Zerlegung von `Main.cpp` (2897 Z.) → `src/ui/`

| Neue Datei | Inhalt (aus Main.cpp) |
|---|---|
| `src/ui/SchlagEditorComponent.h/.cpp` | Port von `SchlagMockupComponent` (1763–2756): Header/Tabs/Seitenlogik, `setVoice/setPage/setTheme/updateTabs/updatePageVisibility/paint`, `applyTheme` |
| `src/ui/HeaderBar.h/.cpp` | `buildHeader` (2184–2270), Preset-Dropdown, Undo/Redo, Prev/Next, Save/Save As, Meter (`HeaderMeter` 264–281), Titel/Drumstick |
| `src/ui/VoicePage.h/.cpp` | `buildSections` (2272–2369), `rebuildVoiceControls` (2441–2638), `layoutSectionControls` (2640–2710), `ClickableSectionFrame` (1618–1731), Hi-Hat CL/OP-Doppeltitel |
| `src/ui/MixerSection.h/.cpp` | `buildMixer`/`layoutMixer` (2371–2431), `SignalIndicator` (286–331), `MixerCurveOverlay` (335–391) |
| `src/ui/FxPage.h/.cpp` | `FxOverlay` (494–678), `SendMatrixComponent` (434–489), `PowerToggle` (683–725) |
| `src/ui/SeqPage.h/.cpp` | `PatternPage` (772–1257), Detail-Tabs, LOCK 1/2 |
| `src/ui/MorphPage.h/.cpp` | `MorphPage` (1263–1412) |
| `src/ui/SettingsPage.h/.cpp` | `SettingsPage` (1456–1613), `CreditsText` (1417–1454) |
| `src/ui/Snapshot.h/.cpp` | `--snapshot`-Logik (aus `MockupApplication::initialise` 2816–2873) als Library-Funktion für `SCHLAGRender` |

Klein-Helfer (`LabeledToggle` 395–421, `CopyHintComponent` 1734–1758, `FactoryPreset`/Menü 46–83)
wandern in die jeweiligen Seiten. **Ungenutzte Klassen entfernen:** `Divider` (423–431), `SeqPage`
(727–767), `FxOverlay::addHorizontalKnob` (660–668), der tote `s.group == -1`/`"fxMode"`-Zweig
(2497–2517).

### Mock-Aktionen → Processor/APVTS anbinden

Alle heute nur `flashFor(120)`-Platzhalter werden echte Aufrufe am `SchlagAudioProcessor`:

| Aktion (Herkunft) | Anbindung |
|---|---|
| Play/Stop (`PatternPage` 841–850) | `processor.setTransportPlaying(bool)` → `SeqClock` + `lxr_seq_start/stop` |
| Rec (851–856) | `processor.setRecording(bool)` → `lxr_seq_set_record` |
| Undo/Redo (803–815, 2222–2223) | `undoManager.undo()/redo()` |
| Preset laden (`presetBox` 2234–2248, Prev/Next) | `processor.loadPreset(name)` → `setStateInformation` |
| Save/Save As (2227) | `processor.savePreset(...)` → XML schreiben |
| Morph-Save (1284–1291) | `processor.saveMorphAsPreset()` |
| Copy/Paste Voice (1777–1778) | `processor.copyVoice(from, to)` (nur gleicher Typ) — Vollausbau |
| Rescan/Open Folder (1486–1497) | `PresetManager::rescan()/revealUserFolder()` |
| Theme (1475–1476, Titel-Klick 1996–2007) | `applyTheme` (unverändert aus `PolyWidgets`/`klangtheme`) |
| Pattern Prev/Next (820–835) | `lxr_seq_set_pattern` |

### Layout/Theme/Widgets erhalten

- Konstanten `kEditorW/H` etc. (33–44) unverändert; 740×696, 3×224 px + 16 Gap + 18 Rand kommen aus
  `designtokens`.
- KLANG-Widgets (`MacroSixKnob/Choice/Toggle/PushButton/SectionFrame`, `PresetComboBox`) aus
  `../KLANG/shared/ui/PolyWidgets.h` bleiben; Theme über `klangtheme` + `PluginLookAndFeel.h`
  (`editorLookAndFeel()/applyEditorPalette()/editorUsesNewTheme()`, dort Z. 41/50/85) mit
  `KLANG_NEW_THEME=1` (wie im Mockup-CMake 36–43).
- `SchlagAudioProcessorEditor` setzt `setResizable(false)`, Größe `kEditorW×kEditorH`, `createEditor()`
  liefert es zurück.

### Headless-Snapshot / Render-Test

- `SCHLAGRender` (Console, `juce_add_console_app`) portiert beide Pfade aus KLANG:
  - **UI-Snapshot:** `SCHLAGRender --snapshot <prefix>` erzeugt 20 PNGs (10 Seiten × Dark/Paper)
    exakt wie `MockupApplication::initialise` (2819–2873) — **Vergleich gegen `preview/mockup_*.png`**
    als Regressionsgate.
  - **Audio-Smoke:** `SCHLAGRender --smoke out.wav [note]` instanziiert den Processor ohne GUI
    (`setPlayConfigDetails(0,2,sr,bs)` + `prepareToPlay`), spielt Notes, schreibt WAV, gibt
    Peak/RMS aus (Muster: `KLANGRender`/`RenderTest.cpp:625–765`). Verifikation „nicht still“ +
    deterministisch.

---

## 5. Build & Targets

### CMake-Struktur (im SCHLAG-Repo)

```
cmake_minimum_required(3.22); project(SCHLAG VERSION 0.1.0 LANGUAGES C CXX)
C++20, MSVC /Zc:__cplusplus, /Gy (Release), _USE_MATH_DEFINES
option(SCHLAG_CLAP "Build CLAP" OFF)

# 1) Engine
add_library(lxr_engine STATIC <48 .c>)            # C, clang-cl/-std=gnu11, -include shim, -Dsection(x)=used, -O3, /W0
target_include_directories(lxr_engine PUBLIC engine/shim engine/firmware/Core/Inc .../Soundengine .../DSPAudio)

# 2) Plugin (VST3 + Standalone)
juce_add_plugin(SCHLAG  ... FORMATS VST3 Standalone IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE
                PLUGIN_MANUFACTURER_CODE Bjrn PLUGIN_CODE Schg VST3_CATEGORIES "Instrument")
target_link_libraries(SCHLAG PRIVATE lxr_engine juce::juce_audio_processors juce::juce_dsp
                      juce::juce_gui_basics juce::juce_gui_extra SchlagPresets juce::juce_recommended_config_flags)

# 3) CLAP (analog KLANG/CMakeLists.txt:241–248)
if(SCHLAG_CLAP)
    add_subdirectory(../KLANG/vendor/clap-juce-extensions EXCLUDE_FROM_ALL)
    target_compile_definitions(SCHLAG PRIVATE SCHLAG_CLAP=1)
    clap_juce_extensions_plugin(TARGET SCHLAG CLAP_ID "com.studiobischof.schlag"
                                CLAP_FEATURES instrument CLAP_PROCESS_EVENTS_RESOLUTION_SAMPLES 64)
endif()

# 4) Headless
juce_add_console_app(SCHLAGRender ...)            # src/RenderTest.cpp + PluginProcessor/Editor (+ Engine)
```

- **Abhängigkeiten:** JUCE + `clap-juce-extensions` aus `../KLANG/vendor`; KLANG `shared/` nur als
  Include-Dirs (`DesignTokens.h`, `KlangLookAndFeel.h`, `KlangTheme.h`, `PluginLookAndFeel.h`,
  `UiFont.h`, `UiTheme.h`, `ui/*`).
- **`SCHLAGMockup`:** während der Portierung **beibehalten** (Pixel-Referenz für
  Snapshot-Vergleich), am Ende durch das Plugin ersetzen oder als reines UI-Preview-Target
  belassen. Offen, s. u.
- **Compile-Defines:** `KLANG_NEW_THEME=1`, `KLANG_CUSTOM_FONT=0`, `KLANG_THEME_CUSTOMIZATION=0`,
  `JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`, `JUCE_REPORT_APP_USAGE=0`,
  `JUCE_VST3_CAN_REPLACE_VST2=0`, `_USE_MATH_DEFINES`.
- **Artefakt-/Install-Pfade:** `build/SCHLAG_artefacts/<CONFIG>/VST3/SCHLAG.vst3`,
  `.../CLAP/SCHLAG.clap`; Deploy via `cmake/deploy-vst3.ps1` (Umbenennen-bei-Lock) nach `../VST3`
  und `../Clap`.

### Windows-Fallstricke (belegt)

1. **LNK1104/MSB6003:** laufende DAW hält die DLL → Deploy-Skript benennt die geladene DLL um
   (`deploy-vst3.ps1`); HANDOFF §12.
2. **GPL-Notices:** `engine/firmware/NOTICE.md` + `LICENSE` mit ausliefern; Credits im Settings-Tab
   exakt wie HANDOFF §8 („Erica Synths — LXR-02 firmware (GPL-3.0)“, „ELABS RLX / EntropiaLabs —
   original LXR-02 port“). Keine Fremd-Links.
3. **`vendor/clap-juce-extensions` ist nicht versioniert** (`.gitignore`) und hat **uncommittete
   Windows-DPI-Patches** im Wrapper (`src/wrapper/clap-juce-wrapper.cpp`, +19/−12) — beim Neu-Clone
   verloren; Patch dokumentieren/kopieren.
4. **`/bigobj`** für große TUs (`wavetable.c` ~286 KB etc.); **IPO/LTCG aus** für die heißen
   DSP-Loops (KLANG-Erfahrung `CMakeLists.txt:339–351`).
5. **CLAP-Target** existiert nur bei `SCHLAG_CLAP=ON` und baut `SCHLAG_CLAP` als MODULE
   (`.clap`-Suffix), das gegen `SCHLAG` (als `SCHLAG_SharedCode.lib`) linkt.

---

## 6. Entscheidungen / Trade-offs, Risiken, offene Fragen

**Entscheidungen/Trade-offs**
- **C-Engine statt Reimplementierung:** authentischer Klang + Init-Kit/Tabellen/Patches geschenkt;
  Preis: GPL-3.0 + nicht thread-safe + feste Rate/Blockgröße (Resampler nötig).
- **Rohwerte (0..127) im APVTS statt Offset:** 1:1 zu `lxr_set_param`; Anzeige/Formatierung rein
  kosmetisch. Kosten: `stringFromValue` je `Display`-Variante.
- **Eine globale Engine-Instanz (MVP):** einfach; Preis: nur 1 Instanz/Host-Prozess sinnvoll.
  Mehr-Instanzen-Lösung = DLL-Kopien-Trick des Rust-Ports (`engine.rs:99–120`, `%TEMP%`-Kopie)
  später.
- **Resampler neu in C++:** Port von `engine.rs` (64-Tap-Sinc) statt JUCE-`ResamplingAudioSource`,
  weil exakt auf 64-Frame-Blöcke + 4-Kanal-Engine zugeschnitten und deterministisch.

**Risiken**
- **MSVC/C-Kompilierbarkeit** der 48 `.c` (höchstes Risiko): `__fp16`, `__attribute__((used))`,
  `-include`, `__builtin_clz`. Mitigation: `clang-cl`; Smoke-Build früh (Paket 1).
- **GPL-3.0-Verbreitungspflicht:** Plugin muss unter GPL-3.0 ausgeliefert werden; Markenrechte
  („Erica Synths/LXR“) und „modified version“-Kennzeichnung beachten (`NOTICE.md` §7). Rechtlich vor
  Veröffentlichung klären.
- **CLAP-Wrapper-Fragilität** (unversionierter Vendor + DPI-Patches).
- **Pattern-State-Größe** (64×3663 B = 234 KB, wenn alles gespeichert) → nur dirty/aktive Patterns
  persistieren.

**Offene Fragen**
1. Kompilieren alle 48 `.c` unter `clang-cl` warnungsfrei? (zu verifizieren in Paket 1).
2. `SchlagData.h` (233) vs. `param_table.rs` (234) — 1 Eintrag Differenz klären.
3. `SCHLAGMockup` dauerhaft behalten (UI-Referenz) oder nach Portierung entfernen?
4. Mehr-Instanzen-Isolation: MVP-Doku „1 Instanz“ akzeptabel oder sofort nötig?
5. Preset-Format: PatV03-Patterns als Base64 in XML (wie Rust) oder separates Binär-Sidecar?

---

## 7. Umsetzungsreihenfolge (MVP → Vollausbau)

**MVP-Definition (Phase 1, zwingend):** ladefähiges VST3 **und** CLAP mit Editor, APVTS,
Engine-Sound für alle 6 Stimmen/7 Tracks, Sequencer-Basic (64 Steps + Transport), Preset-State
(Save/Load), Factory-Preset laden, Theme Dark/Cream, Headless-Render/Smoke-Test, Snapshot-Parität.

| # | Paket | Dateien | Verifikation | Günstiger Subagent? |
|---|---|---|---|---|
| 1 | **Engine-Static-Lib + Smoke-Build** | `engine/**` kopieren, CMake-Target `lxr_engine` (clang-cl, Defines/Includes), minimale `RenderTest`-Stub | CMake-Build `lxr_engine` + `SCHLAGRender` baut; `lxr_init`+`lxr_render` liefert Nicht-Silence | **ja (grunt)**: rein mechanische Kopie + CMake |
| 2 | **`LxrEngine`-Facade + Resampler** | `src/engine/LxrEngine.*`, `LxrResampler.*` | Unit/Smoke: Note 60 → 6 Stimmen ergeben deterministische Peaks; Rate 44,1/48/96 kHz | teils (grunt für Resampler-Port), Facade vom Architekt |
| 3 | **`SchlagAudioProcessor` + APVTS** | `src/PluginProcessor.*`, `SchlagParameters.h` (neu generiert), `processBlock` (MIDI→Note, Param-Sync, Resampler, Master) | `SCHLAGRender --smoke` pro Voice nicht still; APVTS-Parameteränderung ändert Klang | nein (Kernlogik) |
| 4 | **UI-Portierung in `src/ui/*`** | Zerlegung wie Abschnitt 4; `SchlagAudioProcessorEditor` | VST3-Build; `SCHLAGRender --snapshot` == `preview/mockup_*.png` (Dark+Paper) | **ja (grunt)** für mechanisches Verschieben; Layout-Abgleich vom Architekt |
| 5 | **Sequencer-Basic + Transport** | `src/model/PatternModel.*`, `SeqClock.*`, Transport-Hooks, Play/Rec/Prev-Next, Solo/Mute/Length | Render eines laufenden Patterns erzeugt getriggerte Hits; `lxr_take_triggered` stimmt | nein (Timing-kritisch) |
| 6 | **Preset/State + Factory + Theme** | `get/setStateInformation` (XML v1 + Patterns), `PresetManager`, `presets/`+`juce_add_binary_data`, Settings-Theme | Save→Load-Roundtrip bitident; Factory-Preset ändert Klang; Dark/Cream-Snapshot | **ja (grunt)** für Preset-Ordner/I/O-Rahmen |
| 7 | **CLAP-Target** | CMake `SCHLAG_CLAP` + `clap_juce_extensions_plugin` + DPI-Patch-Doku | `SCHLAG_CLAP` baut, lädt in DAW, spielt | teils (grunt für CMake-Verdrahtung) |

**Vollausbau (Phase 2, danach):**
- FX-Feinschliff: Sends-Matrix interaktiv, Entropia-Parameter (Bias/Knee/Reverb-Type) angleichen,
  Master-Filter optional.
- Morph-Interpolation A→B + Morph-Save-Validierung.
- Parameter-Locks: volle Mod-Target-Liste, Lock-Edit im Seq.
- Copy/Paste Voice (gleicher Typ).
- Pattern-Undo, Duplicate/Halve/Reset.
- Output-Routing/Multi-Out, Song/PERF/Euclid/Shuffle, Maestro (Variationen/Fills/Moves),
  Pattern-/Projekt-Browser mit Kit-Follow/Note Lock (HANDOFF §10).
- Mehr-Instanzen-Isolation (DLL-Kopien-Trick).

**Hinweis Subagenten-Nutzung:** Pakete 1, 4, 6, 7 (mechanisch: Kopieren, Datei-Zerlegung, Preset-I/O,
CMake) eignen sich für `grunt`/`builder`; Pakete 2, 3, 5 (Engine-Facade, APVTS/processBlock,
Sequencer-Timing) erfordern Architektur-/Review-Verantwortung. Alle Pakete verifizieren über echte
CMake-Targets (`SCHLAG`, `SCHLAG_CLAP`, `SCHLAGRender`) und den Snapshot-Vergleich gegen
`preview/`.

---

**Belegte Schlüssel-Fakten** (Datei:Zeile): Mockup `MockProcessor` 121–259, APVTS-IDs
`"p"+index` 139, `mockParams()`/`mockVoicePages()` in `SchlagData.h` 30–268/270–345,
`--snapshot` 2819–2873, `SchlagMockupComponent` 1763–2756; Engine-API `lxr_bridge.h` 21–120,
`build.rs` 9–70, Firmware-Subset `Core/Src/Soundengine` (43 `.c`) + `initKit.c`+`Cc2Text.c`,
Shim `engine/shim/stm32f7xx_hal.h`; KLANG-CLAP `CMakeLists.txt` 178–248 (`juce_add_plugin` +
`clap_juce_extensions_plugin`), `RenderTest.cpp` 319–765; GPL `engine/firmware/NOTICE.md` +
`LICENSE`.

---

## 8. Entscheidungen des Haupt-Agenten (Umsetzungsleitplanken)

Stand 20.12.2026, nach Prüfung der offenen Fragen:

1. **Engine-Compiler (löst offene Frage 1):** Kein `clang-cl` installiert; MSVC `cl` scheitert an
   `__fp16`/`section(x)`. **Entscheidung:** Engine-Quellen werden mit
   `zig cc -target x86_64-windows-msvc` aus `../LXR-02/.toolchain/zig-x86_64-windows-0.17.1/zig.exe`
   (CMake-Cache-Variable `SCHLAG_ZIG`, Fallback `zig` im PATH) zu COFF-Objekten kompiliert und als
   `EXTERNAL_OBJECT`s in die STATIC-Lib `lxr_engine` gelegt; gelinkt wird mit dem MSVC-Linker.
   Flags: `-std=gnu11 -O3 -w -D_USE_MATH_DEFINES -D_CRT_SECURE_NO_WARNINGS -Dsection(x)=used
   -Dinline= -include engine/shim/stm32f7xx_hal.h`, Includes `engine/shim`,
   `engine/firmware/Core/Inc`, `.../Inc/Soundengine`, `.../Inc/Soundengine/DSPAudio`.
   - **`-Dinline=` ist nötig**, weil `clang` im MSVC-Target die externen Definitionen von
     `inline`-Funktionen mit Header-Prototyp (VerbDelay/VerbModDelay/AllpassDelay) nicht emittiert.
   - **`engine/runtime_shim.c`** ergänzt `__extendhfsf2`, `__truncsfhf2` (IEEE-half <-> float,
     Round-to-nearest-even) und `int _fltused = 1;` (sonst unresolved beim MSVC-Link).
     **Achtung ABI (20.12.2026):** Clang übergibt und liefert `__fp16`-Werte auf diesem Target in den
     unteren 16 Bit von `xmm0` (`pinsrw xmm0`/`pextrw xmm0`) — die Shim-Funktionen müssen deshalb mit
     `_Float16` als Parameter-/Rückgabetyp definiert und ebenfalls mit `zig cc` kompiliert werden.
     Eine `uint16_t`-Signatur (MSVC-kompiliert) las Registermüll → Reverb/Delay (deren `__fp16`-Puffer)
     erzeugten im Leerlauf ein lautes Dröhnen/Rauschen.
   - **Verifiziert (20.12.2026):** alle 48 Quellen kompilieren fehlerfrei, Link mit MSVC-Objekten
     ok, `lxr_init()` + `lxr_note_on(0,60,127)` + 400×`lxr_render` → Peak 0.424835.
2. **`SCHLAGMockup` bleibt** als UI-Referenz- und Snapshot-Vergleichstarget erhalten.
3. **MVP grenzt auf eine Engine-Instanz** pro Host-Prozess ab (Doku-Hinweis); DLL-Kopien-Trick
   bleibt Vollausbau.
4. **Preset-Format:** XML `SCHLAG version="1"` mit eingebettetem APVTS-State und PatV03-Patterns
   als Base64 (kein Sidecar).
5. **Engine-Quellen werden als Kopie unter `SCHLAG/engine/`** geführt (kein Pfad-Link in
   `../LXR-02`), damit das Repo selbstständig ist; Lizenzdateien (`LICENSE`, `NOTICE.md`) und
   Patches (`engine/patches/`) werden mitkopiert.
6. **Runtime-Shim-Datei:** nicht in `engine/shim/` (bleibt 1:1-Kopie aus LXR-02), sondern
   `engine/runtime_shim.c`.

---

## 9. Umsetzungsstand (20.12.2026)

**Umgesetzt und über die echten CMake-Targets verifiziert:**

| Paket | Stand | Verifikation |
|---|---|---|
| 1 Engine-Import + `lxr_engine` | `engine/**` 1:1 kopiert, `engine/runtime_shim.c`, `CMakeLists.txt` | 48 Quellen via zig cc, Link ok; `SCHLAGRender --engine`: Peaks 0.12–0.59 für alle 7 Trigger |
| 2 `LxrEngine`, `LxrResampler`, `SeqClock` | `src/engine/*` (Port aus `engine.rs`) | in `--smoke`/`--seq` im Einsatz, deterministisch |
| 3 `SchlagAudioProcessor` + APVTS | `src/PluginProcessor.*`, `src/SchlagParameters.*` (Layout aus Mockup extrahiert, IDs unverändert `p<idx>`, `fader1..6`, `master*`, `fx*` …) | `SCHLAGRender --smoke 36` → peak 0.28/rms 0.08; `--state` → 0 Mismatches (Params + Patterns, 321.512 B State) |
| 4 UI-Zerlegung | `src/ui/SchlagLayout.h`, `SchlagEditorComponent.*`, `FxPage.*`, `SeqPage.*`, `MorphPage.*`, `SettingsPage.*`, `Snapshot.*`; `src/Main.cpp` nur noch Mockup-App | `SCHLAGMockup --snapshot` vs. `preview/`: **20/20 pixelgleich** (`tools/compare_snapshots.ps1`) |
| 5 Sequencer-Basic + Transport | `src/model/PatternModel.*` (Port aus `seq.rs`, inkl. Euclid), Clock/Mute/Record, Controller-Interface `src/ui/SchlagController.h`; PatternPage im Plugin-Modus an `PatternModel` (Steps, Velocity, Mute/Solo, Length, Duplicate/Halve/Reset, Prev/Next), PLAY/REC, Header-Undo/Redo | `SCHLAGTests`: **5247 Checks, 0 Fehler**; `SCHLAGRender --seq 120`: Trigger-Maske 41 (DRUM1/SNARE/CL HH), peak 0.87 |
| 6 State + Theme | `get/setStateInformation`: XML `SCHLAG version=1`, `PARAMETERS` (via `apvts.copyState()`) + `PATTERNS` Base64 (64×3663 B) + `activePattern`; Dark/Cream-Snapshots | `--state` Roundtrip 0 Mismatches; `SCHLAGRender --snapshot`: 18/20 identisch, nur `seq*.png` zeigt im Plugin-Modus das echte (leere) Pattern |
| 7 CLAP | `-DSCHLAG_CLAP=ON` + `clap-juce-extensions_plugin` (`CLAP_ID com.studiobischof.schlag`, features `instrument synthesizer`, Resolutionssamples 64) | `build-clap`: `SCHLAG_CLAP` baut, `SCHLAG.clap` 7,1 MB |
| Formate | `SCHLAG_VST3` (`SCHLAG.vst3`), `SCHLAG_Standalone` (`SCHLAG.exe`), `SCHLAGRender` (JUCE-Konsole), `SCHLAGTests`, `SCHLAGMockup` | alle Targets bauen in `build` bzw. `build-clap` |

**Nachzügler (20.12.2026):**

- **Voice-Mixer-Levelmeter:** Engine-Patch `engine/patches/0006-voice-meter-hook.patch` (Peak pro
  Mixer-Stimme im `mixer_decimateBlock`), API `lxr_get_voice_levels()` /
  `LxrEngine::readVoiceLevels()`, Processor-Atomics `voiceLevels[6]` (`SchlagController::getVoiceLevel`).
  Die früheren LED-Punkte unter den Fadern sind entfernt; stattdessen steht rechts neben jedem
  Fader (3 px Abstand) eine schmale **2-px-Level-Linie** (`VoiceLevelMeter`, 20 Hz, schneller
  Attack / Release 0,85/Tick, Rail + weißer Füllstand von unten). Layout: Fader 24×140 px (statt
  28×128), Pitch 34 px, Levelmeter 2×115 px direkt an der Fader-Kante (2 px neben dem 16-px-
  Slider) und exakt auf den gezeichneten Fader-Track ausgerichtet (KLANG-Fader zeichnet von
  12,5 px bis H−12,5 px: Thumb-Radius 8 + Cap-Inset 4,5 → Meter y = 12, H = FaderH−25), Labels
  34×12 px zentriert unter dem Kanal und vertikal mittig zwischen sichtbarer Fader-Unterkante
  (Track-Ende) und Kartenrand (y = 169), Karte 32+140+18 = 190 px hoch mit normalem 16-px-Abstand
  zur MIX-Karte (endet bündig bei y=676). Mockup-Modus
  (ohne Controller) zeigt statische Beispielpegel; `preview/mockup_*.png` wurden mit dem neuen
  Mixer neu erzeugt. Test: `SCHLAGRender --meter` (idle 0; MIDI 36–42 → Voice 0–5,5; keine
  Crosstalk-Pegel).
- **Kurze Hits / Voice-Tab-Highlight (20.12.2026):** Processor hält die Voice-Pegel zeitbasiert
  (~0,25 s Release, `exp(-n/(sr*0.25))`), damit der 20-Hz-UI-Poll kurze Hits (z. B. DR3 mit Decay 3)
  sicher sieht; UI hat zusätzlich einen eigenen Release (0,85/Tick), damit das Levelmeter auch bei
  gestoppter Verarbeitung auf 0 zurückfällt. `--meter` prüft zusätzlich einen kurzen DR3-Hit (sichtbar nach
  50 ms, abgeklungen nach 550 ms). Die Voice-Tabs (`VoiceTabButton`, DRUM 1 … HIHAT) leuchten im
  Plugin-Modus kurz auf (hellerer Text + sanfter Wash), gesteuert vom selben Voice-Pegel im
  30-Hz-Editor-Timer; Mockup-Modus unverändert (20/20 Snapshots).

- **Presets / Import / Pattern-Sets (20.12.2026):** `src/model/PresetManager.*` (Controller-API
  `getPresetManager()`), Header-Dropdown (Factory → Init Kit, ELABS → 11 Kits, User Presets →
  Unterordner USER/FACTORY/HRTL DLC/SDCARDIMAGE/UNTZKITS mit den 155 importierten Kits, My Presets →
  gespeicherte XML unter `Documents/SCHLAG/presets`, Pattern Sets → 7 ELABS-RLX-Projekte), Prev/Next,
  Save (überschreibt User-Preset, sonst Save As per FileChooser), Settings „Rescan Folder“; Theme
  persistiert in `Documents/SCHLAG/ui/gui-state.json` (PluginEditor). Preset = APVTS-State
  (Sound + FX + Master); Patterns bleiben Session-State bzw. kommen aus Pattern-Sets.
  Daten: `tools/import_lxr_library.py` (liest `~/Music/ELABS RLX` wie `library.rs`: 155 eindeutige
  Kits, 448 .PAT → v3, 7 Projekte/78 Non-Empty-Patterns, insb. `FACTORY 2..6`, `HRTL DLC`,
  `UNTZKITS`), `tools/gen_preset_data.py` → `src/PresetData.h` (166 Kits + Init Kit) und
  `src/PatternLibraryData.h`; `presets/library/patterns.bin` via `juce_add_binary_data(SchlagPatterns)`.
  Import-Kits sind vorerst **User Presets** (Factory-Set wird später separat festgelegt).
  Test: `SCHLAGRender --presets` (167 Presets, Kit-Mapping p50/p8, Save/Load-Roundtrip, Projekt 0
  lädt 8 non-empty Patterns). **Preset-Menü = KLANG-Browser:** `src/ui/BrowserPopup.h` ist 1:1 aus
  `../KLANG/src/BrowserPopup.h` übernommen (`polyui::BrowserPopup`, zweispaltiger Flyout mit
  Ordnerbaum, Hover-/Auswahlzuständen, Tastatur, Dark/Cream-Palette); `showPresetMenu()` baut den
  `BrowserFolderNode`-Baum (Init Kit im Root, ELABS, User Presets mit Bank-Unterordnern, My Presets,
  Pattern Sets mit Patternanzahl als Beschreibung) und öffnet ihn wie KLANG
  (`openFirstFolderIfUnselected=false`, `foldersBeforeRootEntries=true`, `onClosed` → `presetBox.hidePopup()`).
  Rechtsklick auf My-Presets: „Show in Explorer“ / „Delete Preset“ (`setContextMenuActive`).
  Test: `SCHLAGRender --presetbrowser` (Combo öffnet sichtbaren `polyui::BrowserPopup`, 167 Items).

- **KLANG-Theme-Update übernommen (21.12.2026):** Die gemeinsamen KLANG-Header (UiTheme, KlangTheme,
  PluginLookAndFeel, KlangLookAndFeel, PolyWidgets …) sind aktualisiert; es gibt drei V05-Themes:
  **Dark (Slot 0)**, **Cream/Paper (Slot 1)**, **Mid-Dark (Slot 2)** (Anzeige-Reihenfolge Dark →
  Mid-Dark → Cream; `polytheme::clampTheme/nextThemeSlot/themeCount`, `klangtheme::midDark`-Palette,
  `resetColours(slot)`). SCHLAG-Anpassungen: `applyTheme` nutzt `clampTheme`,
  `themeDefaultBackdropColour/themeDefaultHighlightColour` (+ backdropBrightness/Saturation/TintHue)
  und `applyEditorPalette(slot)`; Titel-Klick wechselt per `nextThemeSlot` (Dark→Mid-Dark→Cream→Dark);
  Settings-Themesegmente jetzt **DARK | MID-DARK | CREAM** (3er-Segmentgruppe, Slots 0/2/1);
  `BrowserPopup.h` erneut 1:1 aus `../KLANG/src` übernommen (Mid-Dark-Overlay-Sheets);
  `Snapshot::writeSnapshots` rendert 30 Bilder (`_middark`-Suffix, `_paper` wie bisher),
  `tools/compare_snapshots.ps1` vergleicht 30; `preview/mockup_*.png` neu erzeugt (**30/30
  pixelgleich**); Mockup-App zusätzlich `--middark`; Theme-Persistenz (`gui-state.json`) speichert
  Slot 0..2 und lädt/klemmt auf `themeCount()`. **Default-Theme ist Mid-Dark (Slot 2):**
  `SchlagEditorComponent`-Default, Fallback in `loadSavedTheme()` und Mockup-Standard; Mockup
  `--dark`/`--paper` erzwingen die anderen Slots; `--presetbrowser`-Test prüft den Default-Slot.

**Bewusste Abweichungen / Hinweise:**

- **MIX-Sektion / Hi-Hat-Umschalter / Fader = Volume (20.12.2026):** Die **VOICE MIXER-Fader** sind
  jetzt direkt die Per-Voice-Kit-Volume-Parameter `p88..p93` (Drum 1–3, Snare, Cymbal, Hihat) —
  damit Teil des Presets; die früheren `fader1..6`-APVTS-Parameter sind entfernt, die Firmware-
  Fader-Gain bleibt fest auf 1.0 (`engine.setFader(i, 1.0f)`). Es gibt nur ein gemeinsames
  Hihat-Volume `p93` für CL und OP (gleiche `hatVoice`; getrennt nur Decay Closed/Open + PWM).
  Der gespiegelte **FADER**-Regler und der **VOLUME**-Regler sind aus der MIX-Sektion entfernt
  (MIX zeigt Pan, Smp Rate, Drive, Output); `MixerCurveOverlay` schreibt normiert auf `p88..p93`.
  Hi-Hat CLOSED/OPEN: `oscFrame->onStateClick` wurde bisher VOR den `addSection`-Aufrufen gesetzt
  (oscFrame noch nullptr → Klick wirkungslos); jetzt nach der Schleife verdrahtet. Regressionstest:
  `SCHLAGRender --hihat` (CLOSED 7 Controls → OPEN 6 → CLOSED 7).
  Designregel für Dual-Titel-Toggles (`ClickableSectionFrame::mouseDown`): Klick auf den linken
  Titel wählt den linken Zustand, Klick auf den rechten Titel den rechten, Klick auf die Linie
  zwischen den Titeln toggelt in den anderen Zustand.
- In `LxrResampler` wird pro 64-Frame-Block ein Scratch-`std::array` genutzt (kein Heap im Callback).
- FX-Mapping: `fxOn` ON = ENTROPIA MOD, OFF = CLASSIC. **Nicht** angebunden (kein Engine-Gegenstück):
  `fxVerbType`, `fxDriveBias`, `fxCompKnee`; die Sends-Matrix (Engine-IDs 0–17) ist noch nicht in
  der APVTS und bleibt 0 → Delay/Ring/Reverb wirken erst nach Einbau der Sends (Phase 2).
- `morph` wird gespeichert, aber noch nicht interpoliert (Phase 2).
- Sequencer: Prev/Next fordert das Pattern an (`requestPattern`), die SEQ-Undo/Redo-Buttons bleiben
  Mock (Pattern-Undo ist Vollausbau); Host-Transportstart aktualisiert den Playhead erst nach PLAY.
- Preset-Dropdown, Save/Save As, Morph-Save, Copy/Paste, Rescan/Open Folder sind weiterhin Mock.

**Phase 2 – nächste Arbeitspakete:**

1. **Presets/Factory:** `PresetManager` (User unter `Documents/SCHLAG/Presets`, Factory embedded),
   Kits aus `../LXR-02` (`.SND`/`kits.rs`-`kit_value` → `p<idx>`-Werte), Save/Save As, Prev/Next,
   Preset-Dropdown-Anbindung, Settings-Theme-Persistenz.
2. **FX-Sends-Matrix** interaktiv + APVTS-Parameter `sendDelay1..6`/`sendRing1..6`/`sendVerb1..6`
   (Engine-IDs 0–17); Platzhalter-Regler (`Bias`, `Knee`, `Reverb Type`) klären.
3. **Morph:** A/B-Interpolation (Referenz `lib.rs` `morph_value`), Morph-Save als neues Preset.
4. **Pattern-Vollausbau:** Editieren der Detail-Lanes PROB/NOTE/RATCHET/SHIFT + Locks, Pattern-Undo,
   Copy/Paste Voice, Host-Transport-Playhead im Timer.
5. **Output-Routing / Multi-Out**, Song/PERF/Euclid/Shuffle-UI, Maestro, Browser (HANDOFF §10).
6. **Mehr-Instanzen-Isolation** (DLL-Kopien-Trick) und Deploy-Skripte (`../VST3`, `../Clap`).
