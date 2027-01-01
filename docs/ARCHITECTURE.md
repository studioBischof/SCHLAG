# SCHLAG — Architektur-Spec (VST3 + CLAP Instrument)

Stand: 22.12.2026
Erstellt von: `architect` (deepseek-v4-pro) auf Basis von `docs/HANDOFF.md` und Code-Recherche in
`SCHLAG`, `LXR-02` (C-Engine + Rust-Port), `KLANG` / `KLANG-clap` (VST3+CLAP-Referenz).
Verbindlich für die Umsetzung; Ergänzungen/Entscheidungen stehen in Abschnitt 8.

**Kontext (historischer Ausgangspunkt).** SCHLAG begann als UI-Prototyp: `SCHLAG/src/Main.cpp`
(2897 Z.) baut einen `SchlagMockupComponent : Component` in einer Standalone-`JUCEApplication`,
hielt aber bereits einen echten `MockProcessor : AudioProcessor` (Main.cpp:121–259) nur wegen des
APVTS. Die Parameter-Tabellen kommen aus `SchlagData.h` (generiert aus
`LXR-02/src/param_table.rs`). Ziel: das Mockup-UI unverändert (740×696, 3×224 px, Dark/Cream) mit
der LXR-02-C-Engine zu einem ladefähigen VST3+CLAP-Instrument verbinden. Inzwischen ist das
Plugin umgesetzt (VST3/CLAP/Standalone, Engine, Sequencer, Presets, Morph, Multi-Out; Stand s.
Abschnitt 9).

---

## 1. Mentales Modell

### Komponenten & Verantwortlichkeiten

| Komponente | Datei(en) | Verantwortung |
|---|---|---|
| `SchlagAudioProcessor : juce::AudioProcessor` | `src/PluginProcessor.h/.cpp` | Besitzer von APVTS, Engine-Wrapper, Sequencer-Modell, Preset/Kit/Morph-Zustand und Multi-Out-Bussen (Hauptbus Stereo + 6 optionale Mono-Busse); `processBlock`, `get/setStateInformation`; Host-Metadaten Tail **8 s** (`kTailLengthSeconds`) / Latenz **1 Sample**; MIDI-Output (`producesMidi() == true`, Sequencer-Noten aus der Engine-Queue als Host-MIDI-Out, All Notes Off beim Abschalten); Kit Follow nur im Editor (Haupt-Preset-Dropdown), nicht mehr im Processor; State-Mutes (`mutes`) + Payload-Validierung; CLAP-Block-Split-Kompensation (`hostSplitOffsetBeats`); MIDI Solo (`midiSoloEnabled`/`midiSoloVoice`); Per-Slot-Voice-Engine-Sync (`voiceEngine1..6` + Rollenparameter via `voiceEngineRuntime`/`sentVoiceEngines`), Voice-Mixer-Solo (`voiceSoloMask`, UI-only, über Engine-Fader); Scope-Ringpuffer (`scopeRing`, `scopeRevision`) |
| `LxrEngine` (C++-Facade) | `src/engine/LxrEngine.h/.cpp` | RAII-Kapsel der C-Engine; `init/setParam/getParam/setFader/setVoiceEngine/getVoiceEngine/noteOn/render` + Sequencer-/FX-Facade (`seqSetPattern`, `seqSetPatternImmediate` → `lxr_seq_set_pattern_immediate`, MIDI-Out-Queue `resetMidiOut`/`popMidiOut` → `lxr_midi_out_reset/pop`), `setDirectMask/getDirectBlock`; hält Resampler + Block-Puffer. Lädt pro Instanz eine private Kopie der eingebetteten `lxr_engine.dll` (`%TEMP%/SCHLAG/engines/lxr_engine_<pid>_<counter>.dll`, `LoadLibraryW` + `GetProcAddress`), Destruktor `FreeLibrary` + Datei löschen (alte Kopien >24h werden aufgeräumt); `Impl`-Pimpl (22.12.2026) |
| C-Engine `lxr_engine_dll` (SHARED, eingebettet) | `engine/**` (Kopie aus LXR-02) + `engine/lxr_dll_anchor.c` | Firmware-DSP-Subset (**49** C-Quellen inkl. `VoiceSlot.c`/`VoiceCommon.h`/`VoiceSlot.h`) + `lxr_bridge.c` (inkl. Per-Slot-Engine-API, Rollen-Mapping, Lock-Pseudo-ID-Übersetzung 227/246→223/224, `lxr_midi_out_*` Queue und `lxr_seq_set_pattern_immediate`) + `lxr_entropia.c` + `lxr_stubs.c` (`usb_sendMidi` pusht Sequencer-Noten in die MIDI-Out-Queue) + `shim/`; als DLL gebaut (`WINDOWS_EXPORT_ALL_SYMBOLS TRUE`), per `tools/embed_binary.py` als `LxrEngineDllData.cpp` in `SCHLAG` + `SCHLAGRender` eingebettet (nicht Mockup); C-Globals, nicht thread-safe — daher DLL-Kopie pro Instanz (Mehrinstanz-Isolation E.1) |
| `LxrResampler` | `src/engine/LxrResampler.h/.cpp` | 44,14 kHz → Host-Rate (Port von `engine.rs:304–383`), **10 Kanäle**: Out1 L/R, Out2 L/R + 6 dezimierte Mono-Voice-Blöcke (`lxr_direct_block[6][64]`) für Multi-Out; Ringpuffer (`kRingSize = 4096`) statt wiederholter History-Kopien |
| `SeqClock` | `src/engine/SeqClock.h/.cpp` | Host-synchroner 96-PPQ-Takt (Port von `engine.rs:226–298`): Step alle 24 Ticks, Shuffle, `lxr_seq_skip_steps` beim Positionieren; Large-Locate-Skip bewusst als O(steps)-Fast-Forward belassen (`--skipbench`) |
| `PatternModel` | `src/model/PatternModel.h/.cpp` | 64 Patterns × 7 Tracks × 64 Steps, PatV03 (3663 B); Step-Daten, Locks, Längen, Kit-Nr. (Port von `seq.rs`); Pattern-Undo/Redo-Historie (max. 32 `PatternBytes`-Kopien als `std::deque` inkl. 64-Slot-Snapshot + Kit-Map + `loadedProjectIndex`), `kitPresets`, `loadedProjectIndex` (Projekt des zuletzt geladenen Pattern-Sets, Reset -1 bei State-Restore); Pattern-Wechsel-Request `requestPattern(nr, immediate=false)` (Immediate = Bit 7 im `select`-Atomic), `takeRequestWithMode(bool& immediate)`, `takeRequest()` (kompatibel) |
| `LockTargets` | `src/model/LockTargets.h` | generierte volle Mod-Target-Liste `schlag::kLockTargets` (**229** Einträge inkl. OFF aus Firmware `modTargets`/`Cc2Text.c` + zwei angehängte Engine-Rollen-Ziele) für `lock1Dest`/`lock2Dest`; Mapping Choice → Firmware-Paramnummer/Pseudo-ID |
| `VoiceEngines` / `VoiceDestinations` | `src/model/VoiceEngines.h`, `src/model/VoiceDestinations.h` | Header-only: vier Engine-IDs (`Drum`/`Snare`/`Cymbal`/`Hi-Hat`), Stock-Zuordnung, Rollentabelle `kVoiceSlotRoleParams` (7 Rollen pro Slot, identisch zu Firmware `slot_rolePar`), Alt-Parameter-IDs (`voiceRole<slot>Wave0/1`, `Int1..6`, `Mode6`), Label-Helfer (Tab/Mixer/FX-Send/SEQ/Morph), Defaults/Reset pro Engine, `voiceEngineForSlot`/`voiceEnginesFromApvts`; engine-abhängige LFO-/Velo-/Lock-Ziele, Labels, Gruppierung, Sanitizer (`sanitizeDestinationsForAllEngines`) und Choice-Mapping (Hardware 0..228 + zwei Engine-Choices 229/230) |
| `PresetManager` / `Morph` | `src/model/PresetManager.*`, `src/model/Morph.*` | Factory-/User-Presets (`PresetInfo` mit `folderKey` + `description`; User-Preset-Scan rekursiv via `RangedDirectoryIterator` recursive mit mtime/size-Cache; `description` als XML-Attribut am `<SCHLAGPRESET>`-Root; `saveUserPreset(name, apvts, description={}, folderKey={})` + `saveUserPresetToFile(file, name, apvts, description)`; `sanitizeFileStem` erlaubt `+` und `&`, Folder-Key-Sanitizing), KIT A/B, Morph-Interpolation, `bakeMorphIntoKitA` (Save Morph to Kit A); `saveMorphPreset` bleibt für Tests; `applyKit` mit Parameter-Pointer-Cache; `loadProjectPatterns` (mit `beginEditAll()`, setzt `loadedProject`, mappt `kProjectKitNames` → `PatternModel::kitPresets`), `saveUserPatternSet(name, model)` (aktuelle 64 Slots + Kit-Map als User Pattern Set unter `.pattern_sets/<Name>/`; gleicher Name überschreibt, leeres Set abgelehnt), `importPresetFile`/`importFolder`/`importLxr01Folder` (LXR-01/Catalyst `.ALL`/`.PRF`/`.PAT`/`.SND`), `makeImportedPresetXmlFromLxrKit` (User-Sample-Wave-Fallback auf Sine + Description-Warnung), `loadPatternKit`, `findPresetIndexByName`, `getProjectTrackLength(project, slot, track)`, `getPatternLocationsForPreset` (ALLE nicht-leeren passenden Slots) / `getPatternLocationForPreset` (`locations.front()`) / `PatternLocation` (Preset → Pattern: 10 Factory-Projektsets aus `patterns_bin` + `elabs_patterns_bin` (inkl. INIT für Init Kit) sowie User-Pattern-Sets) |
| `Routing` / `GuiState` / `RandomKit` | `src/model/Routing.h`, `src/model/GuiState.h`, `src/model/RandomKit.h` | Header-only: Legacy-Output-Normalisierung (`p215..p220` → Stereo 1) + Routing-Helfer; persistente Settings (`gui-state.json`: Theme, `midiStartNote`, `midiPadKeyLayout`, `midiOut`, `voiceOut1..6`, `animationMode`, `aegAnim`, `filterAnim`; unbekannte Properties bleiben; GuiState-Cache); CLATTER-basierter Zufallsgenerator `I feel lucky` |
| `VisualCurves` | `src/model/VisualCurves.h` | Header-only, reine Mathematik für die UI: exakte Firmware-`slopeEg2`-Simulation (`aegCurve`/`aegGraph`, log-Zeitachse 1 ms–30 s, Repeat-Zyklen, Attack 0) + `aegLogX` für den Live-Playhead und Filter-Betragsfrequenzgang (`filterMagnitude`) |
| `GraphToggleButton` | `src/ui/GraphToggleButton.h` | Kleiner Hover-Schalter oben rechts in den AEG-/FILTER-Graphen (Playhead-/Spektrum-Icon, wie KLANG) |
| `EnvelopeDisplay` (Engine/Processor) | `engine/lxr_bridge.c/.h`, `src/engine/LxrEngine.*`, `src/PluginProcessor.*`, `src/ui/SchlagController.h` | Audio-Thread veröffentlicht pro 64-Frame-Engine-Block den realen `SlopeEg2`-Zustand (`lxr_get_voice_envelope`) als AEG-Playhead-Zeit/Level und den Post-Voice-Block (decimated mono) in einen Lock-free-Spektrumsring für die Filter-Spektrumanimation; Editor liest per `getVoiceAegDisplay`/`readVoiceSpectrumSamples` |
| `SchlagAudioProcessorEditor : AudioProcessorEditor` | `src/PluginEditor.h/.cpp` | Hostet die UI; delegiert an `SchlagEditorComponent`; **980×624**, skalierbar **735×468..1960×1248**, festes Seitenverhältnis `kEditorW/kEditorH` (980/624) |
| Catalyst-Edition (Samples, eigene Morph-Ziele, Per-Voice-Morph) | `src/model/SampleLibrary.*`, `src/model/SampleRefs.h`, `src/model/OscWaveParams.h`, `src/model/Morph.h`, `engine/firmware/Core/.../Oscillator.c`, `engine/lxr_bridge.c`, `src/PluginProcessor.*`, `src/ui/MorphPage.*`, `src/ui/SettingsPage.*` | 9 Catalyst-WAVs + 16 TR-Patches-WAVs eingebettet (`SchlagSamples`), `Documents/SCHLAG/samples` wird automatisch angelegt/beim Start gescannt, Settings-`SCAN SAMPLE FOLDER`, Engine-Sample-Pool + Wiedergabe (waves 6..253); Sample-Speed: `SampleInfo.sampleRate` (aus WAV), `osc_calcUserSampleFreq` spielt bei Coarse/Fine-Mitte (Note 60) mit Originalgeschwindigkeit, Coarse/Fine skalieren 2^(Halbtöne/12) (12 = 2x/0.5x); Sample-Dropdowns zeigen nur den Namen ohne `sN`-Slot-Präfix und ohne führende Laufnummer samt Bindestrich (`00-cut.wav` → `cut`, empfohlene Ordnerbenennung `NN-name.wav`); zu lange Dropdown-Werte zeigen den vollen Text als Hover-Tooltip, der aktive Listenplatz hat einen roten Balken und fetten Text in normaler Schriftfarbe (keine rote Schrift); Pfeiltasten in allen Dropdowns/Preset-Browser (shared `PresetComboBox`/`ModelComboBox`/`BrowserPopup`, `onStepByKey` für SCHLAGs Browser-Reihenfolge, Home/End, Return/Leertaste öffnet, Browser gibt Fokus an das Dropdown zurück); Sample-Referenzen in Presets/State zusätzlich per Dateiname (`sampleRefs`), fehlende Samples → Sine + `MISSING SAMPLE`-Overlay (Ersatzsample/Cancel); `<PARAMETERS morphTarget="...">` wird importiert/gespeichert; Voice-Morph auf der `VOICE MORPH`-Karte: Master (`morph`, Default 0) + `voiceMorph1..6` (0–100 %, Default 0), immer Ziel `KIT B`, `morphVoice1..6` nur Würfel-Auswahl; `MorphContext`/`morphContextValue`; Locks 230–235 → Slots 221–226 → `lxr_voice_morph` (Details `docs/CATALYST-FEATURES.md` §4a) |
| `SchlagEditorComponent` (+ Seiten) | `src/ui/*` | Port von `SchlagMockupComponent`; HeaderBar (inkl. MIDI SOLO), VoicePage, FxPage, SeqPage (LOAD/SAVE/COPY/PASTE, Pattern-Ablage, LOAD-Browser mit `Pattern Sets` → `Factory`/`User Patterns`), MorphPage, SettingsPage (IMPORT-Zeile, MIDI-Karte mit MIDI OUTPUT, klickbarer GitHub-Link), Theme; `SchlagGraphWidgets.*` mit `CurvePlot` (AEG/Filter), `ScopeSection` (PRE/POST/LFO, aktiver Modus nur fett ohne Unterstreichung, VBlank-Pacing ~60 fps, Hintergrundkurven im LFO-Modus pausiert); 4-Spalten-Voice-Layout (980×624) mit engine-abhängigem Neuaufbau (`rebuildVoiceControls`), Voice-Engine-Menü per Klick auf den aktiven Voice-Tab (Reset auf Engine-Defaults + Ziel-Sanitizer), Voice-Mixer-Solo-Buttons `S` (exklusiv/Shift-Multi), Hi-Hat zweispaltige HI-HAT-Karte (OSC+AEG); Save/Save As über KLANG-`polyui::PresetNameDialog` (`showSavePresetDialog`), Preset-Tooltip über `polyui::HoverExplanationTipController` (`currentPresetDescription`), My-Presets-Gruppierung nach `folderKey`, Browser-Side-Card (`onEntryExplanation`, `dimBehind`, `explanationSectionWidth=260`); `loadPresetAt` wertet `kitFollow` aus (ON → Pattern laden, OFF → Pattern stehen lassen) |
| `SCHLAGRender` (Console) | `src/RenderTest.cpp` | Headless: Audio-Smoke-Test (WAV) + UI-Snapshot-Vergleich (Port von `--snapshot`) sowie Testmodi (`--engines`, `--seqedit`, `--morph`, `--morphdisplay`, `--voiceclip`, `--state`, `--fx`, `--graphs`, `--skipbench`, …; s. §4/§9) |

### Daten- & Kontrollfluss

```
UI (Message-Thread)          Audio-Thread                      C-Engine (nur Audio-Thread)
  Widget ──apvts.setValueNotifyingHost──▶ APVTS ──getRawParameterValue──▶ LxrEngine::setParam ──▶ lxr_set_param
  Transport/Play/Rec ──▶ SchlagAudioProcessor::setTransportState (atomic) ──▶ SeqClock ──▶ lxr_seq_tick/start/stop
  MIDI-In (Host) ────────────────────────────────────────────────▶ noteOn/Off ──▶ lxr_note_on(voice, note, vel)
  Pattern-Edit (UI) ──▶ PatternModel (mutex, dirty-Flag, Undo-Historie) ──▶ sync (Audio) ──▶ lxr_seq_read/write_pattern
  Pattern-Wechsel (Prev/Next, showPattern, loadProjectPatterns, State-Restore) ──▶ requestPattern(nr, immediate) ──▶ syncSequencer: takeRequestWithMode ──▶ seqSetPatternImmediate (lxr_seq_set_pattern_immediate: sofort + Step 0) oder seqSetPattern
  NOTE-Lane-Edit ──▶ setzt `noteLock` automatisch OFF (Step-Note steuert den Pitch)
  Note Lock ON ──▶ syncSequencer sendet Kopie mit allen Step-Notes = 60 (`schlag::lockNotes`)
  Haupt-Preset-Dropdown/Prev-Next/Browser ──▶ SchlagEditorComponent::loadPresetAt: kitFollow ON ──▶ ggf. loadProjectPatterns + PatternPage::showPattern(slot); OFF ──▶ nur Kit laden (Pattern bleibt)
  Preset-Import (Settings) ──▶ PresetManager::importPresetFile/importFolder/importLxr01Folder ──▶ XML unter presets/<folderKey>/, Pattern-Sets unter presets/.pattern_sets/
  Save / Save As ──▶ PresetNameDialog (Name, Description, Folder) ──▶ PresetManager::saveUserPreset / saveUserPresetToFile ──▶ XML unter Documents/SCHLAG/presets/<folderKey>/
  Preset-Pattern-Zyklus (SEQ-Button PRESET PATTERN, >1 Pattern) ──▶ PatternPage::setPresetPatternChoices ──▶ Klick: ggf. loadProjectPatterns + showPattern(nextSlot), Kit bleibt
  Pattern-Set laden (SEQ LOAD-Browser: Pattern Sets → Factory / User Patterns) ──▶ PresetManager::loadProjectPatterns (beginEditAll, kitPresets, loadedProject) ──▶ PatternModel, Kit bleibt
  Pattern SAVE/COPY/PASTE (SEQ) ──▶ saveUserPatternSet(name, model) / page-lokale PatternBytes-Ablage + beginEdit/setPattern
  Preset laden ──▶ setStateInformation ──▶ apvts.replaceState + PatternModel (+ `<PATTERN_KITS>`) + Engine-Abgleich
  Voice-Engine (UI) ──▶ voiceEngine1..6 + voiceRole... ──▶ syncParameters: setVoiceEngine + Rollen-Mapping auf slotRoleParam (Audio-Thread)
  Voice-Mixer-Solo (UI) ──▶ voiceSoloMask ──▶ syncParameters: setFader (0 bzw. Volume) für nicht-soloierte Stimmen
  Sequencer-Noten ──▶ lxr_midi_out-Pop im Audio-Thread ──▶ Host-MIDI-Output (`midiOut` ON)
  GuiState (gui-state.json) ──loadSavedSettings──▶ APVTS (MIDI/Routing-Startwerte inkl. `midiOut`; Host-State gewinnt danach)
  Engine ──▶ lxr_render(out1L/R, out2L/R) + lxr_direct_block[6][64] ──▶ LxrResampler (10 Ch)
        ──▶ masterVolume/tune ──▶ Hauptbus Stereo (Out1+Out2) [+ 6 optionale Mono-Busse Ch3..Ch8]
```

Grundregel: **Die C-Engine wird ausschließlich auf dem Audio-Thread berührt.** `lxr_*` sind weder
thread-safe noch reentrant; Zustand liegt in C-Globals (`lxr_bridge.h:2`, `engine.rs:1–6`).

### Zustände & Grenzen

- **Audio-Thread vs. Message-Thread:** Parameter fließen nur über APVTS; `processBlock` liest
  `getRawParameterValue(...)` und wendet nur *geänderte* Werte an (uint8-Vergleich gegen
  `activeParameters`-Kopie). Pattern-/Sequencer-Edits: `PatternModel` mit `std::mutex` +
  dirty-Bit + Undo-Historie (Message-Thread), Audio-Thread übernimmt per
  `lxr_seq_read_pattern` (wie Rust `sync_sequencer`, `lib.rs:467–522`); bei `noteLock` ON
  sendet `syncSequencer` eine Kopie mit allen Step-Notes = 60 (`schlag::lockNotes`).
- **Blockgrößen-Grenze:** Engine rendert fest 64 Frames (`LXR_BLOCK_FRAMES`) bei 44 140 Hz;
  Host-Block ist beliebig. `LxrEngine::render` pullt 64er-Blöcke durch den Resampler und puffert
  den Rest (Carry).
- **Mehrinstanz-Isolation (seit 22.12.2026, E.1 erledigt):** Die Engine ist eine DLL
  (`lxr_engine_dll`, per `tools/embed_binary.py` in `SCHLAG`/`SCHLAGRender` eingebettet); `LxrEngine`
  lädt pro Instanz eine private Kopie nach `%TEMP%/SCHLAG/engines/lxr_engine_<pid>_<counter>.dll`
  und gibt sie im Destruktor frei + löscht sie (alte Kopien >24h werden aufgeräumt) — mehrere
  LxrEngine- bzw. SchlagAudioProcessor-Instanzen im selben Prozess teilen keine C-Globals mehr
  (Test `SCHLAGRender --multiinstance`). Innerhalb einer Instanz gilt weiter: C-Engine nur auf
  dem Audio-Thread.
- **Clock/Tempo:** Host-`PlayHead` liefert `isPlaying/bpm/ppqPosition`; `SeqClock` synchronisiert,
  `lxr_fx_clock(beat, bpm)` speist den synced Ring-LFO.
- **Multi-Out:** Bis auf Weiteres 6 Voices → Hauptbus `Output` (Stereo, Out1+Out2) + 6 optionale
  Mono-Busse `Drum 1`, `Drum 2`, `Drum 3`, `Snare`, `Cymbal`, `Hihat` (Ch3..Ch8, im Host
  default inaktiv). `processBlock` holt pro Bus `getBusBuffer(buffer,false,busIndex)`; eine per
  `voiceOut1..6` auf Ch3..Ch8 geroutete Voice wird mono auf Bus `1+voice` geschrieben und per
  `setDirectMask` aus der Dry-Stereosumme genommen (ENTROPIA-Sends bleiben), aber nur wenn der
  Zielbus im Host aktiv ist; sonst fällt sie in den Stereomix zurück. Kein 7.1-/8-Kanal-Bus.
- **Settings-Persistenz:** `gui-state.json` unter `Documents/SCHLAG/ui` speichert Theme (über
  `PluginEditor`) sowie `midiStartNote`, `midiPadKeyLayout`, `midiOut`, `voiceOut1..6` (über
  `GuiState.h::saveSetting`/`writeGuiStateProperty`) und die Graph-Animationen (`animationMode`,
  `aegAnim`, `filterAnim`, direkt über `GuiState.h` im Editor); unbekannte JSON-Properties
  bleiben erhalten. `loadSavedSettings(apvts)` im Processor-Konstruktor; Host-Projektstate
  gewinnt danach.
- **Host-Metadaten, MIDI-Output & Kit Follow:** `kTailLengthSeconds = 8.0`,
  `setLatencySamples(1)` (Resampler-Zuordnung n → n·step − 1 Sample). `producesMidi() == true`;
  `midiOut` (Default OFF) sendet Sequencer-Note-On/Off aus der Engine-Queue (`lxr_midi_out_*`,
  via `usb_sendMidi` im Firmware-Stub) als Host-MIDI-Output, beim Abschalten All Notes Off.
  Kit Follow läuft **nicht** mehr im Processor, sondern nur im Editor beim Preset-Wählen aus dem
  Haupt-Dropdown (`SchlagEditorComponent::loadPresetAt`: ON lädt zusätzlich das zugeordnete
  Pattern, OFF nur das Kit; Pattern-Laden im SEQ ändert das Kit nie). Track-Mutes werden im
  State als `mutes`-Attribut gespeichert.
- **CLAP-Block-Split-Kompensation:** CLAP kann einen Host-Block an Parameter-Events teilen und
  meldet für jeden Teil dieselbe Block-Start-PPQ; `hostSplitOffsetBeats` akkumuliert die
  verstrichene Zeit, damit Sequencer- und FX-Clock kontinuierlich bleiben.
- **Scope & MIDI Solo:** Audio-Thread schreibt den Scope-Ringpuffer (`scopeRing`,
  `scopeRevision`, `scopeSource = mode*6 + voice`) für PRE/POST/LFO; MIDI Solo (`channel 1`)
  spielt die gewählte Engine-Voice mit Keyboard-Note und Velocity.
- **Graph-Animationen (AEG-/Filter-Darstellung):** Der Audio-Thread veröffentlicht pro
  Engine-Block (64 Frames) den realen `SlopeEg2`-Zustand über `lxr_get_voice_envelope` als
  Playhead-Zeit/Level (`aegDisplayTime`/`aegDisplayLevel`) und schreibt die Post-Voice-Blocks
  (decimated mono, vor Routing) aller sechs Voices in den Lock-free-Ring
  `voiceSpectrumRing` (`voiceSpectrumRevision`, `voiceSpectrumPeak`). Der Editor liest diese
  Daten über `SchlagController::getVoiceAegDisplay`/`readVoiceSpectrumSamples` mit einem nur
  bei aktiver Animation laufenden 60-Hz-Timer und aktualisiert `CurvePlot`: Live-Playhead-Punkt
  auf der AEG-Kurve, FFT-Spektrum (2048 Punkte, 20 Hz–20 kHz log; Peak-Fast-Idle-Pfad wie
  KLANG, Fenster vorberechnet) hinter der Filterkurve, Hover-Icon (Playhead/Spektrum) in
  `GraphToggleButton.h`; Settings ANIMATIONS (`Off`/`On`/`Icon`) steuert beide Graphen.
  Kurven-Pfade werden gecacht und nur bei Parameter-/Plot-Änderungen neu gebaut. Statische
  Kurven folgen Parameteränderungen auch im SCOPE-LFO-Modus; nur die Live-Animationen pausieren
  dort. Cream nutzt für Graph-Rahmen und 0-dB-Linie kontrastreichere Linien (`lightSurface`).

---

## 2. Engine-Strategie

### Empfehlung: **A — C-Engine als CMake-Lib `lxr_engine`, C++-Facade `LxrEngine`**

> Stand 22.12.2026: Umgesetzt als `lxr_engine_dll` (SHARED, `WINDOWS_EXPORT_ALL_SYMBOLS TRUE`,
> `engine/lxr_dll_anchor.c` für MSVC-CRT/DLL-Startup), per `tools/embed_binary.py` als Byte-Array
> `LxrEngineDllData.cpp` in `SCHLAG`/`SCHLAGRender` eingebettet; `LxrEngine` lädt pro Instanz eine
> private Kopie aus `%TEMP%` (Mehrinstanz-Isolation E.1). Als STATIC-Lib wurde die Engine nur in
> der MVP-Phase gebaut.

Der DSP-Kern wird unverändert aus dem LXR-02-Repo übernommen, als C-Bibliothek gebaut und direkt
in das Plugin gelinkt (seit 22.12.2026 als eingebettete DLL, s. o.). Der bestehende Rust-Port dient als exakte Referenz für die C++-Bridge (er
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
  **Lizenz:** Das Plugin als Ganzes steht unter AGPL-3.0 (JUCE + KLANG-UI-Kit
  AGPL-3.0, Engine GPL-3.0-only; Abschnitt 6, `LICENSE`, `NOTICE.md`). **Determinismus:** gegeben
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
- **Zusatzparameter (Nicht-LXR):** `masterVolume` (0..100, C++-Gain), `masterTune` (−24..24, auf
  Note), `morph` (0..100), `morphKitA`/`morphKitB` (Preset-Choice, 135 Einträge),
  `morphVoice1..6` (OFF/ON, Default OFF), `voiceOut1..6` (Stereo/Ch3..Ch8, Default Stereo),
  `voiceEngine1..6` (Drum/Snare/Cymbal/Hi-Hat, Default Stock-Mapping) + Alternativ-Rollen
  `voiceRole<slot>Wave0/1`, `voiceRole<slot>Int1..6`, `voiceRole<slot>Mode6` (werden nur bei
  Nicht-Stock-Engines auf `slotRoleParamIndex` gemappt),
  `midiStartNote` (C1..C4), `midiPadKeyLayout` (White + Black / White only),
  `kitFollow` (OFF/ON, Default ON) / `noteLock` (OFF/ON, Default **OFF**; Segmentpaare auf der
  SEQ-Seite, Tooltip erlaubt Abschalten; NOTE-Lane-Edit setzt `noteLock` automatisch OFF),
  `lock1Dest`/`lock2Dest` (volle Lock-Liste `schlag::kLockTargets`, **229** Einträge inkl. OFF aus
  `src/model/LockTargets.h` + zwei angehängte Engine-Rollen-Ziele mit Pattern-Pseudo-IDs 227/246;
  Mapping Choice → Firmware-Paramnummer; Ziel-Param 128 = CC2 in
  `PatternModel.cpp` `destFromSeq` korrekt), `fxOn`/`seqOn`/`morphOn` (OFF/ON), 18 Sends
  `sendDelay1..6`/`sendRing1..6`/`sendVerb1..6` (0..127, Default 0). **`p114` (Master Sample
  Rate)** hat Range 1..127 (0 wird auf 1 geklemmt, Wert 1 links bleibt hörbar; alte Presets/
  States mit 0 landen auf 1). Die früheren Voice-Mixer-Parameter
  `fader1..6` sind entfernt (Fader = `p88..p93`); `p215..p220` sind Legacy (Pre-/State-Normalisierung
  auf Stereo 1, `syncParameters` hält sie auf 0).
- **FX-Parameter** (map auf `lxr_fx_set(id, value)` + `lxr_fx_set_mode`; IDs aus
  `lxr_bridge.h:42–79`): `fxDelay*` (Type/Sync/Time/Range/Tone/Feedback/Return; `fxDelaySync`
  schaltet auf die 10 Bar-Anteile aus `Delay.c` `Delay_setSync`), `fxVerb*`
  (Type/Size/Decay/Tone/Variation/Return), `fxRing*` (Wave/Freq/Return/LfoRate/LfoDepth/LfoWave/
  LfoSync, 16 Sync-Stufen; UI als Off/On-Toggle + `Beats`-Knopf), `fxDrive*`
  (Type/Amount/Color/Tone/Level/Mix), `fxComp*` (Ratio/Attack/Release/Thresh/Gain/Mix),
  `fxFilter`/`fxFilterReso` (Master-Filter der ENTROPIA-Kette, `LXR_FX_FILTER`/
  `LXR_FX_FILTER_RESO`; Header-Knopf `fxFilter` zwischen SMP RATE und MASTER, Detailkarte oben
  in `MASTER INSERTS`, Engine-Reihenfolge Filter → Drive → Compressor). `fxVerbType`,
  `fxDriveBias` und `fxCompKnee` waren tot
  und sind aus UI/APVTS entfernt (Paket A). Sends-Matrix (18 Werte) umgesetzt (Paket A,
  `sendDelay1..6`/`sendRing1..6`/`sendVerb1..6` → `LXR_FX_SEND + bus*6 + voice`).
- **Count-Skizze:** 234 LXR + 6 Fader + 4 Master + 2 Morph-Kit + 2 Lock + 2 Kit-Follow/Note-Lock
  + 3 On + ~33 FX ≈ 286 Parameter.

### Pattern-Daten

- Format PatV03, `LXR_PATTERN_BYTES=3663`, `LXR_NUM_PATTERNS=64` (`lxr_bridge.h:91–92`). Layout/
  `StepData` aus `seq.rs` übernehmen: Velocity (untere 7 Bit Byte0, Bit7=substep), Prob 0–100, Note
  0–127, 2 Lock-Slots (`dest`/`value`, 0xff=aus), Flam/Ratchet 0–5, Shift −7..+7 (high nibble
  Timing), Track-Länge 1..64 (0=16), Kit-Nr.; `empty_pattern()` (Velocity 127, Prob 100, Note 60,
  Timing 0x70, Länge 16).
- **Paket C.1/C.2 (umgesetzt 21.12.2026):** Detail-Lanes in `PatternPage` (`SeqPage.cpp`,
  `setDetailAt`) per Drag editierbar: VELOCITY, PROB (0..100), NOTE (0..127), RATCHET/Flam (0..5),
  SHIFT (−7..+7), LOCK 1/2 (Wert 0..127) über `schlag::getStep/setStep`; Track-Length per Drag auf
  der Length-Box (1..64, 2 px/Step, `schlag::setTrackLength`, ein Undo-Schritt pro Drag).
  Lock-Ziele über die volle Liste `kLockTargets`.
  **Detail-Lane-Malen (21.12.2026):** Drag im Detail-Fenster startet überall in der Lane, auch auf
  inaktiven Steps (nicht mehr nur auf `isOn`-Steps), solange Step-Spalte < Track-Länge. Alle
  überstrichenen Step-Spalten (auch per Interpolation zwischen letzter und aktueller Spalte) werden
  mit dem aktuellen Y-Wert bemalt (`PatternPage::mouseDrag`/`setDetailAt`, ein Undo-Schritt pro
  Geste); gilt für alle Detail-Lanes. Inaktive Steps speichern den Wert in den Pattern-Bytes und
  nutzen ihn beim Aktivieren; Balken werden weiterhin nur für aktive Steps gezeichnet.
  **UI-/Seq-Fixes (21.12.2026):** (1) Dynamische Spaltenbreite `PatternPage::visibleSteps()`:
  32 Steps (BAR 1/2) wenn alle Track-Längen ≤ 32, sonst 64 (BAR 1..4); gilt für Grid,
  Detail-Lane, `stepAt`, Bar-Separatoren. (2) Doppelklick (`getNumberOfClicks() >= 2`) auf die
  Length-Box setzt auf die Original-Länge des geladenen Preset-Patterns zurück
  (`PresetManager::getProjectTrackLength(project, slot, track)`, 16 bei Custom), ein Undo-Schritt.
  (3) Shift-Tooltips in den Detail-Tabs (SHIFT: negativ = früher in den vorherigen Step hinein,
  positiv = später innerhalb des Steps, bis ±7/8 Step, 3 Ticks/Stufe bei 24 Ticks/Step, 96 PPQ;
  Firmware `getShiftValue`/`seq_getShiftFlamPattern`). (4) HALVE /2 zeichnet Steps außerhalb
  der Track-Länge nicht als aktiv (`on = inside && isOn`); Daten bleiben wie in `halvePattern`.
  (5) REC-Button mit rotem Punkt im aktiven Zustand (`setRedDotWhenActive(true)` wie LATCH).
  (6) NOTE-Lane-Edit setzt `noteLock` auf OFF, damit die Step-Note den Pitch steuert.
- **Automatische Preset-Patterns (Preset → Pattern, 21.12.2026):** `tools/gen_preset_data.py`
  erzeugt zusätzlich `presets/elabs_patterns.bin` (ELABS: 6 Patterns/Kits TEKKNO, BOOM808,
  ELECTRO, LOFIDUST, INDUSTRL, MINIMAL; ENTROPIA: 1 Pattern/Kit NTRPBT1; Quelle
  `../LXR-02/kits/lxr_projects.bin`). `src/PatternLibraryData.h`:
  `kImportedProjectCount=7`, `kElabsProjectStart=7`, `kProjectCount=9`; `SchlagPatterns`
  embeddet `patterns_bin` + `elabs_patterns_bin`; Browser listet 10 Pattern-Sets.
  `PresetManager::getPatternLocationsForPreset(index)` liefert ALLE nicht-leeren Pattern-Slots,
  deren Kit-Name (über `kProjectKitNames`, case-insensitiv) zum Preset passt — kein Fallback auf
  leere mehr; `getPatternLocationForPreset(index)` ist nur noch `locations.front()`. InitKit/User
  Presets ohne Treffer und ELABS-Kits ohne Pattern (CHAPA/CONCRETO/FERRUGEM/MADRUGA) liefern
  keine Location. **Statistik/Mehrfach-Presets:** eingebettet sind 134 Kit-Presets (11 ELABS +
  114 Factory: LXR02 85 + LXR01 29 + 9 TR-Patches, letztere ohne Pattern-Set); Statistik der
  125 ELABS/LXR-Kits: LXR02 Factory 31×1, 11×mehrere, 43×keine; LXR01 Factory
  (SDCARDIMAGE): 28 ohne Pattern, nur `Electro` matcht per Name auf ELABS ELECTRO; ELABS 7×1 +
  4×keine. Badonka: 3 Patterns (FACTORY 3 Slot 4, FACTORY 4 Slot 2, FACTORY 5 Slot 13), die
  anderen 5 je 2. Die Pattern-Sets nennen zusätzlich Kit-Namen der User-Bänke (HRTL DLC 16×1;
  UNTZKITS 16×1 + 3× Inkit-Platzhalter; USER 6×keine), die nur matchen, wenn die passenden
  XML-Presets im User-Ordner liegen.
  `SchlagEditorComponent::loadPresetAt()` lädt bei KIT FOLLOW ON und gültiger Location ggf. das
  Projektset (`loadedProject()` weicht ab → `loadProjectPatterns`, `beginEditAll` = ein
  Undo-Schritt inkl. `loadedProject` in der Historie) und zeigt den Slot via
  `PatternPage::showPattern(slot)` (setzt `patternIndex`, `requestPattern`, `cached`, Label);
  mit KIT FOLLOW OFF wird nur das Kit geladen, das aktuelle Pattern bleibt stehen. Ein
  Pattern-Set-Load aus dem SEQ `LOAD`-Browser ändert das Kit nie. Im selben Projekt wird nur der
  Slot gewechselt, Bearbeitungen bleiben erhalten. `loadPresetAt` setzt die
  Preset-Pattern-Choices bei jedem Preset-Laden bzw. leert sie, wenn keins vorliegt;
  `PatternPage::patternSetLoaded` leert sie ebenfalls.
  **SEQ-Button `PRESET PATTERN`:** nur sichtbar bei >1 zugeordneten Patterns
  (`PatternPage::setPresetPatternChoices/clearPresetPatternChoices`, Text z. B.
  `FACTORY 3  P05  (1/3)`); Klick zyklisiert durch alle zugeordneten Patterns, lädt bei Bedarf
  das jeweilige Projektset (undo-fähig via `loadProjectPatterns`) und zeigt den Slot mit
  `showPattern(slot)`; das gewählte Preset-Kit bleibt erhalten.
  `PatternModel::loadedProjectIndex` (Reset -1 bei State-Restore) steckt in `HistoryEntry`
  (Undo/Redo stellt Projekt + Patterns wieder her).
- `PatternModel` hält 64 Patterns in `std::vector<std::array<uint8_t,3663>>` unter `std::mutex` +
  `dirty`-Bitmasken (Port von `SeqShared`, `seq.rs:397–525`) sowie die Pattern-Undo/Redo-Historie
  (max. 32 `PatternBytes`-Kopien, inkl. kompletter 64-Slot-Snapshots + Kit-Map).
- **Live-Patternwechsel (21.12.2026):** `PatternModel::requestPattern(nr, immediate=false)` setzt
  optional das Immediate-Flag (Bit 7 im `select`-Atomic); Audio-Thread holt es mit
  `takeRequestWithMode(bool& immediate)` (`takeRequest()` bleibt kompatibel). Bei Immediate:
  `seq_setNextPattern(nr)` plus (bei laufendem Sequencer) `seq_setPendingPatternActive()` →
  sofortiger Wechsel + Neustart bei Step 0 statt Warten auf Pattern-Ende (Engine-Bridge
  `lxr_seq_set_pattern_immediate(nr)` / `LxrEngine::seqSetPatternImmediate`). `syncSequencer` ruft
  `seqSetPatternImmediate` oder `seqSetPattern`. Immediate genutzt von `PatternPage` Prev/Next,
  `showPattern` (Preset→Pattern, `PRESET PATTERN`-Selector), `PresetManager::loadProjectPatterns`
  (request 0) und State-Restore (`setStateInformation` activePattern) → Anzeige/Grid und
  abgespieltes Pattern stimmen auch beim Presetwechsel während laufender Wiedergabe überein.

### Kit / Preset / Morph

- **Preset =** kompletter APVTS-State (Voice-Parameter + FX + Fader + Master) + Pattern-Set +
  KIT A/B-Wahl. Bei Presets mit zugeordnetem Pattern lädt `loadPresetAt` bei KIT FOLLOW ON
  automatisch das passende Projektset + Slot (Preset → Pattern,
  `getPatternLocationsForPreset`/`getPatternLocationForPreset`; bei >1 Pattern zyklisiert der
  SEQ-Button `PRESET PATTERN`; KIT FOLLOW OFF lädt nur das Kit). **Factory** unter `presets/` als eingebettetes ZIP (`juce_add_binary_data`, wie
  `KlangPresets.zip`), **User** unter `Documents/SCHLAG/presets` (rekursiv gescannt; Unterordner =
  `folderKey`; User-Pattern-Sets unter `presets/.pattern_sets/`). **Import (Settings):**
  `.xml`/`.snd` + LXR-Projektordner (`.PAT`/`.SND`) + `IMPORT LXR-01`/Catalyst-SD-Ordner
  (`.SND`, eingebettete Kits aus `.ALL`/`.PRF`, Pattern-Konvertierung nach PatV03, User-Sample-
  Wave-Fallback auf Sine mit Description-Warnung, Re-Import-Idempotenz); User-Sample-Waves in
  generierten eingebetteten Kits werden in `tools/gen_preset_data.py` ebenfalls auf Sine gesetzt
  (`FACTORY/Acid`). **Save/Save As (22.12.2026):** KLANG-`polyui::PresetNameDialog` (Save: Name +
  Description, überschreibt per `saveUserPresetToFile`; Save As / bei eingebettetem Kit:
  Folder-Auswahl Root `Presets` + Unterordner, New Folder, Name, Description; Ordner werden beim
  Speichern angelegt; Description als XML-Attribut am `<SCHLAGPRESET>`-Root; `sanitizeFileStem`
  erlaubt `+` und `&`). KIT A/B wählen Presets; Morph
  (0..100) interpoliert A→B (Referenz: `lib.rs:762 morph_interpolates_like_the_firmware`).
- **Save Morph to Kit A:** `schlag::bakeMorphIntoKitA` (`Morph.h`) backt den aktuellen Morphstand
  (inkl. `morphVoice1..6`-Auswahl; alle OFF = alle) in die Kit-A/p-Parameter, setzt `morph=0` und
  `morphOn=0`, ohne neues User-Preset (Header-Presetname bleibt); `PresetManager::saveMorphPreset`
  bleibt für bestehende Tests erhalten. `I feel lucky` (`RandomKit.h`, CLATTER-Archetypen +
  Limits, `Velocity > Volume`, `morph=0`) respektiert `morphVoice1..6` und ist nur bei `morphOn`
  ON aktiv.

### Serialisierung (`get/setStateInformation`)

- Binärblock = XML-String (`apvts.state.createXml()` → `copyXmlToBinary`, wie KLANG). Root **mit
  Versionsfeld**:
  ```xml
  <SCHLAG version="1" activePattern="…" mutes="…">
    <parameters>…apvts.state…</parameters>
    <morph kitA=".." kitB=".." value=".."/>
    <patterns base64="…"/>   <!-- nur dirty/aktive Patterns, 3663 B je Pattern -->
    <PATTERN_KITS>…</PATTERN_KITS>   <!-- 64 kommaseparierte Preset-Indizes (Kit-Map) -->
  </SCHLAG>
  ```
  `setStateInformation` validiert Version (`version != 1` → ignorieren) und alle Payloads
  (Base64/Pattern-Größe, Kit-Liste, `mutes` 0..0x7f) **vor** dem Ändern des Live-States;
  danach lädt APVTS (`replaceState`), Pattern-Set (+ `<PATTERN_KITS>` + `mutes`), dann
  Engine-Abgleich (Parameter + Patterns dirty); `PatternModel::clearHistory()` bei State-Restore;
  `activePattern` wird per Immediate-Request (`requestPattern(nr, true)`) gesetzt, damit auch ein
  Presetwechsel während laufender Wiedergabe sofort das richtige Pattern spielt.
  KLANG verzichtet auf ein Versionsfeld im APVTS-XML — **hier explizit einführen**, da das
  Pattern-Format sich ändern wird. Nach `replaceState` normalisiert
  `Routing.h` Legacy-`p215..p220` (inkl. Stereo 2) auf Stereo 1; `morphKitA`-Reload wird während
  des Restores unterdrückt (`loadingState`).

### Undo/Redo-Grenzen

- APVTS-Undo über `UndoManager` (Parameter). Pattern-Edits haben eine eigene Historie in
  `PatternModel` (`beginEdit`/`beginEditAll`/`undo`/`redo`/`canUndo`/`canRedo`/`clearHistory`,
  max. 32 `PatternBytes`-Kopien inkl. 64-Slot-Snapshot + Kit-Map; C.3/C.4). Die SEQ-Buttons
  UNDO/REDO sind entfernt (Layout `DUPLICATE x2 / HALVE /2 / PLAY / REC`); Header-Undo/Redo
  (`<`/`>`) ruft auf Page 2 (SEQ) `PatternPage::undoEdit()/redoEdit()` (Pattern-Historie),
  sonst `controller->undo()/redo()` (APVTS). Pattern-Aktionen (duplicate/halve/reset) und Drags
  erzeugen je einen Undo-Schritt; `PresetManager::loadProjectPatterns` ruft `beginEditAll()` vor
  dem Überschreiben aller 64 Slots (Pattern-Set-Load ist undo-fähig; Historie enthält auch
  `loadedProjectIndex`). Preset → Pattern: `loadPresetAt()` lädt bei KIT FOLLOW ON und
  abweichendem Projekt das Set (ein Undo-Schritt) und zeigt den Slot (`showPattern(slot)`);
  mit KIT FOLLOW OFF wird nur das Kit geladen, das Pattern bleibt stehen.
- **Gruppierung:** Würfel-Press = ein Schritt `"I feel lucky"`; Morph-Regler-Drag = ein Schritt
  pro Drag; `Morph On`, `Morph Voices`, `Select Kit A/B` und `Save Morph to Kit A` je eigene
  Transaktion + sofortiger Flush (`copyState()`); `parameterChanged("morphKitA")` flusht Kit-Load
  + `morph=0` sofort. Voice-Page-Morph-Preview bleibt UI-only ohne Undo.

### Settings

- Theme (Dark / **Mid-Dark Default** / Cream), ANIMATIONS (`animationMode`
  Off/On/Icon; per-graph `aegAnim`/`filterAnim` über Hover-Icon), User-Folder +
  Rescan + Import (`IMPORT PRESET`/`IMPORT FOLDER`/`IMPORT LXR-01`), OUTPUT
  ROUTING (`voiceOut1..6`: `Stereo` oder `Ch3..Ch8`) oben rechts, darunter die
  einspaltige MIDI-Karte (`midiStartNote`, `midiPadKeyLayout`, `midiOut` als
  kompakter ON-Latch neben dem Start-Note-Toggle); GENERAL füllt die linke
  Spalte, CREDITS steht vollbreit unten. Persistiert in
  `Documents/SCHLAG/ui/gui-state.json` (Theme + 9 Settings-IDs + drei
  Animations-Keys; unbekannte JSON-Properties bleiben erhalten).
  `loadSavedSettings(apvts)` läuft im Processor-Konstruktor (Host-Projektstate
  gewinnt danach); Settings-Klicks schreiben per `writeGuiStateProperty`,
  Theme über `PluginEditor`.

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

Klein-Helfer (`LabeledToggle` 395–421, `CopyHintComponent` 1734–1758 — inzwischen entfernt,
`FactoryPreset`/Menü 46–83)
wandern in die jeweiligen Seiten. **Ungenutzte Klassen entfernen:** `Divider` (423–431), `SeqPage`
(727–767), `FxOverlay::addHorizontalKnob` (660–668), der tote `s.group == -1`/`"fxMode"`-Zweig
(2497–2517).

### Mock-Aktionen → Processor/APVTS anbinden

Alle heute nur `flashFor(120)`-Platzhalter werden echte Aufrufe am `SchlagAudioProcessor`:

| Aktion (Herkunft) | Anbindung |
|---|---|
| Play/Stop (`PatternPage` 841–850) | `processor.setTransportPlaying(bool)` → `SeqClock` + `lxr_seq_start/stop` |
| Rec (851–856) | `processor.setRecording(bool)` → `lxr_seq_set_record` |
| Undo/Redo (803–815, 2222–2223) | Header (`<`/`>`): auf Page 2 (SEQ) `PatternPage::undoEdit()/redoEdit()` (Pattern-Historie), sonst `controller->undo()/redo()` (APVTS); SEQ-Buttons UNDO/REDO entfernt (C.3) |
| Detail-Lanes-Drag (SeqPage `setDetailAt`) | `schlag::getStep/setStep` (VELOCITY/PROB/NOTE/RATCHET/SHIFT/LOCK 1/2), `beginEdit` je Drag; Start auch auf inaktiven Steps, alle überstrichenen Spalten inkl. Interpolation mit aktuellem Y-Wert, ein Undo-Schritt pro Geste; Lock-Ziele aus `schlag::kLockTargets` (229 Einträge, engine-abhängige Labels/Gruppen, `LockTargets.h`); Detail-Tab-Tooltips für alle Lanes (SHIFT: negativ = früher, positiv = später, bis ±7/8 Step); NOTE-Lane-Edit setzt `noteLock` automatisch OFF |
| Spaltenbreite (SEQ) | `PatternPage::visibleSteps()`: 32 (BAR 1/2) wenn alle Track-Längen ≤ 32, sonst 64 (BAR 1..4); gilt für Grid, Detail-Lane, `stepAt`, Bar-Separatoren |
| Track-Length-Drag (Length-Box) | 1..64, 2 px/Step → `schlag::setTrackLength`, markDirty, ein Undo-Schritt pro Drag (C.2); Doppelklick setzt auf Original-Länge des Preset-Patterns (`PresetManager::getProjectTrackLength`, 16 bei Custom), ein Undo-Schritt |
| Pattern-Aktionen Duplicate/Halve/Reset | je ein Pattern-Undo-Schritt (`beginEdit`/`endEdit`, C.3); HALVE /2 zeichnet nur Steps innerhalb der Track-Länge als aktiv (`on = inside && isOn`), Daten unverändert |
| Kit-Follow / Note Lock (SEQ, erste Kopfzeile) | APVTS-Choices `kitFollow` (Default ON) / `noteLock` (Default OFF); `kitFollow` wird nur in `SchlagEditorComponent::loadPresetAt` (Haupt-Preset-Dropdown/Prev-Next/Browser) ausgewertet: ON → passendes Pattern laden/zeigen, OFF → nur Kit laden (Pattern bleibt); Pattern-Laden/-Wechsel im SEQ ändert das Kit nie, `showPattern(slot)` ohne Kit-Follow-Schalter, `requestPattern(nr, immediate)` ohne Suppress-Parameter; `noteLock` ON → `syncSequencer` sendet Kopie mit allen Step-Notes 60 (`schlag::lockNotes`) |
| Preset laden (`presetBox` 2234–2248, Prev/Next) | Dropdown: Factory-Ordner `ELABS`/`LXR01`/`LXR02`/`TR-Patches`, Trennlinie, User-Ordner aus `Documents/SCHLAG/presets` (`USER`/`HRTL DLC`/`UNTZKITS` nur als User-Dateien, nicht eingebettet), Root-Einträge mit Init Kit zuletzt; kein „User Presets“-Wrapper, keine Pattern Sets; `processor.loadPreset(name)` → `setStateInformation`; `loadPresetAt` lädt bei KIT FOLLOW ON und Preset-Pattern (`getPatternLocationsForPreset`/`getPatternLocationForPreset`) ggf. `loadProjectPatterns` + `PatternPage::showPattern(slot)`, bei OFF nur das Kit; setzt/leert die Preset-Pattern-Choices. Prev/Next läuft über die gesamte Browser-Reihenfolge inkl. Ordnerwechsel (Wrap) |
| `PRESET PATTERN` (SEQ-Seite, nur bei >1 Pattern) | `PatternPage::setPresetPatternChoices`/`clearPresetPatternChoices` (Text z. B. `FACTORY 3  P05  (1/3)`); Klick zyklisiert: ggf. `loadProjectPatterns` (undo-fähig) + `showPattern(slot)`, Preset-Kit bleibt erhalten; `patternSetLoaded` leert die Choices |
| SEQ `LOAD`/`SAVE`/`COPY`/`PASTE` | `LOAD` öffnet `polyui::BrowserPopup` im Pattern-Modus (`LOAD PATTERN`): Presets mit Pattern-Locations + `Pattern Sets` → `Factory`/`User Patterns`; Set-Wahl lädt nur Patterns/Kit-Map, nie das Kit. `SAVE` öffnet `Save User Patterns`-Dialog → `PresetManager::saveUserPatternSet` schreibt aktuelle 64 Slots + Kit-Map unter `presets/.pattern_sets/<Name>/` (gleicher Name überschreibt, leeres Set abgelehnt). `COPY`/`PASTE` über page-lokale `std::optional<PatternBytes>`-Ablage, ein Pattern-Undo-Schritt (`PASTE` bis `COPY` disabled) |
| Settings Import | `GENERAL` → `IMPORT` mit `IMPORT PRESET`/`IMPORT FOLDER`/`IMPORT LXR-01` → `PresetManager::importPresetFile`/`importFolder`/`importLxr01Folder`; Ziel-Dialog (`PresetNameDialog`-artig) für Kit-Ordner; Pattern-Sets immer unter `presets/.pattern_sets/` |
| MIDI Output | Settings `MIDI` → `MIDI OUTPUT` (`midiOut` OFF/ON, Default OFF, in `gui-state.json` persistiert); Processor published Sequencer-Noten aus `LxrEngine::popMidiOut` als Host-MIDI-Out, beim Abschalten All Notes Off |
| Save/Save As (2227) | `SchlagEditorComponent::showSavePresetDialog` → KLANG-`polyui::PresetNameDialog` (`ui/PresetDialog.h`; Save: Preset-Key + Description in-place per `PresetManager::saveUserPresetToFile`; Save As / eingebettetes Kit: Folder-Auswahl + Name + Description) → XML unter `Documents/SCHLAG/presets/<folderKey>/`; Preset-Tooltip via `polyui::HoverExplanationTipController` (`ui/ExplanationTooltip.h`, Anker `presetBox`, `currentPresetDescription`, Fallback `Load preset`); Browser-Side-Card über `onEntryExplanation` |
| Morph-Save (1284–1291) | `Save Morph to Kit A` → `schlag::bakeMorphIntoKitA` (MorphPage, eigene Undo-Transaktion) |
| `I feel lucky` (MorphPage) | `SchlagController::randomizeKit(seed)` → `schlag::randomizeVoices` (`RandomKit.h`, ein Undo-Schritt) |
| Copy/Paste Voice (1777–1778) | `processor.copyVoice/pasteVoice` (nur gleiche Engine, APVTS + Undo); Buttontexte `Copy Voice`/`Paste Voice`, Tooltip `Works for same Voice Type.`, `CopyHintComponent` entfernt |
| Rescan/Open Folder (1486–1497) | `PresetManager::rescan()/revealUserFolder()` |
| Theme (1475–1476, Titel-Klick 1996–2007) | `applyTheme` (unverändert aus `PolyWidgets`/`klangtheme`) |
| Pattern Prev/Next (820–835) | `requestPattern(nr, immediate=true)` → `syncSequencer` → `seqSetPatternImmediate`/`lxr_seq_set_pattern_immediate` (sofortiger Wechsel + Step 0); `showPattern`, `loadProjectPatterns` (request 0) und State-Restore ebenfalls Immediate |

### Layout/Theme/Widgets erhalten

- Konstanten `kEditorW/H` etc. (`src/ui/SchlagLayout.h`): Editor **980×624** (vier
  Funktionsspalten), 4×224 px + 3×16 Gap + 2×18 Rand kommen aus `designtokens`; Voice-Seiten
  werden aus der Engine-Zuordnung aufgebaut (`rebuildVoiceControls`), Copy/Paste/Load Voice unten
  in Spalte 4, Voice-Mixer-Solo-Reihe im Voice-Mixer.
- KLANG-Widgets (`MacroSixKnob/Choice/Toggle/PushButton/SectionFrame`, `PresetComboBox`) aus
  `external/KLANG/shared/core/ui/PolyWidgets.h` bleiben (KLANG-Pin `60cccb9`, KLANG v1.7.3, UI API 2 / `schlag_ui`; vorher `9065e5f` (v1.7.2) und `5cb52f1` (`klang_ui_legacy`), davor `f3ea250`, v1.6.13 + Popup-/
  Rec-Dot-Fixes); Theme über `klangtheme` + `PluginLookAndFeel.h`
  (`editorLookAndFeel()/applyEditorPalette()/editorUsesNewTheme()`, dort Z. 41/50/85) mit
  `KLANG_NEW_THEME=1` (wie im Mockup-CMake 36–43).
- `SchlagAudioProcessorEditor` setzt `setResizable(true, true)`, Resize-Limits
  `kEditorW*3/4 .. kEditorW*2` / `kEditorH*3/4 .. kEditorH*2` (735×468 .. 1960×1248) und festes
  Seitenverhältnis `kEditorW/kEditorH`; `createEditor()` liefert die Größe `kEditorW×kEditorH`.

### Headless-Snapshot / Render-Test

- `SCHLAGRender` (Console, `juce_add_console_app`) portiert beide Pfade aus KLANG:
  - **UI-Snapshot:** `SCHLAGRender --snapshot <prefix>` erzeugt 30 PNGs (10 Seiten ×
    Dark/Mid-Dark/Cream; anfangs 20: 10 × Dark/Paper) exakt wie
    `MockupApplication::initialise` (2819–2873) — **Vergleich gegen `preview/mockup_*.png`** als
    Regressionsgate (`tools/compare_snapshots.ps1`).
  - **Audio-Smoke:** `SCHLAGRender --smoke out.wav [note]` instanziiert den Processor ohne GUI
    (`setPlayConfigDetails(0,2,sr,bs)` + `prepareToPlay`), spielt Notes, schreibt WAV, gibt
    Peak/RMS aus (Muster: `KLANGRender`/`RenderTest.cpp:625–765`). Verifikation „nicht still“ +
    deterministisch.
- **Testmodi `SCHLAGRender` (Stand 25.12.2026):** `--engine`, `--engines` (Per-Slot-Engines,
  Rollen-Mapping, Audio, Mehrfach-Engines, Preset-/State-/Load-Voice-Roundtrip, engine-abhängige
  Labels/Locks, Voice-Mixer-Solo inkl. Solo-Audio), `--smoke`, `--seq`, `--seqedit`
  (Last/Protokoll: Lock-Liste/Mapping, `kitFollow` Default ON / `noteLock` Default OFF inkl.
  NOTE-Lane-Edit → Note ~114 und `noteLock=0`, p114 Range/Clamp und hörbar bei 1,
  Detail-Felder-Roundtrip inkl. Param 128, Track-Länge inkl. Doppelklick auf Original-Länge,
  dynamische Spaltenbreite 32/64 (Klick bei 32-Ansicht trifft Step 10, nach Länge 33 gleiche
  X-Position Step 21), Pattern-Undo/Redo, Pattern-Set-Load Undo/Redo, Kit Follow nur aus dem
  Haupt-Dropdown (ON lädt Pattern, OFF lässt es stehen), Pattern-Laden im SEQ
  (`LOAD`/Pattern-Dropdown/Preset im LOAD-Browser) ändert das Kit nie, COPY/PASTE eines
  Pattern-Slots inkl. Undo/deaktiviertem PASTE, LOAD/SAVE-Buttons + SAVE-Dialog, REC-Capture,
  Copy/Paste-Voice-Buttontexte+Tooltips, Detail-Lane-Malen auf inaktivem Step 1 (Drag 1..5 →
  gleicher Wert ~44, ein Undo → 127), Preset → Pattern: ELABS 6/ENTROPIA 1, Browser-Callback
  Preset 1 TEKKNO → ELABS Slot 0 p50=42, Preset 2 BOOM808 → Slot 1 ohne Edit-Verlust,
  Preset 7 NTRPBT1 → ENTROPIA Slot 0, Badonka mappt auf 3 Patterns, Browser-Callback lädt
  Preset → FACTORY 3 Slot 4, Selector-Button `(1/3)` → Klick `(2/3)` FACTORY 4 Slot 2 →
  `(3/3)` FACTORY 5 Slot 13 → Wrap `(1/3)`),
  Live-Patternwechsel während laufender Sequenz (Live-Presetwechsel TEKKNO → BOOM808 aktiviert
  Slot 1 nach einem Audio-Block, Wechsel auf Brownie aktiviert Projekt 0 Slot 0 sofort,
  `requestPattern(5,true)` schaltet laufend sofort um),
  `--state` (inkl. Kit-Map-Roundtrip), `--idle`, `--meter`, `--hihat`, `--presets` (10 Projekte,
  `saveUserPatternSet`-Roundtrip/Überschreiben/leere Ablehnung, LXR-01-Import/Idempotenz,
  User-Sample-Wave-Fallback inkl. `Acid`), `--presetbrowser`, `--fx`, `--resize`, `--morph`,
  `--morphdisplay`, `--voiceclip`, `--midiinput`, `--graphs` (AEG-/Filter-Kurvenmathematik +
  Live-PRE/POST/LFO-Scope-Capture), `--skipbench` (SeqClock-Large-Locate-Benchmark,
  diagnostisch), `--multiinstance` (22.12.2026: zwei LxrEngine + zwei SchlagAudioProcessor
  gleichzeitig isoliert, Temp-Kopien entfernt), `--logo`, `--snapshot`, `--import-lxr01 <folder>
  [subfolder]` (echter LXR-01/Catalyst-Import als CLI); `SCHLAGTests` (5280 Checks, 0 failed, inkl.
  `testUndoRedo`). `SCHLAGRender` wird mit `SCHLAG_DISABLE_SAVED_UI_SETTINGS=1` gebaut.
  `tools/run-checks.ps1` bündelt **25 Gates** (Unit-Tests, 21 Headless-Modi/Idle-Szenarien inkl. `--audit-interaction`,
  Audio-Safety, Smoke, Seq).
  Snapshot-Policy: kein Pixel-Gate/Refresh für bestehende KLANG-basierte Seiten; Snapshots nur
  zur Sichtkontrolle neuer/zukünftiger Bereiche.

---

## 5. Build & Targets

### CMake-Struktur (im SCHLAG-Repo)

```
cmake_minimum_required(3.22); project(SCHLAG VERSION 1.1.4 LANGUAGES C CXX)
C++20, MSVC /Zc:__cplusplus, /Gy (Release), _USE_MATH_DEFINES
option(SCHLAG_CLAP "Build CLAP" OFF)

# 1) Engine (seit 22.12.2026 SHARED + eingebettet; STATIC war MVP)
add_library(lxr_engine_dll SHARED ${SCHLAG_ENGINE_OBJS} engine/lxr_dll_anchor.c)  # WINDOWS_EXPORT_ALL_SYMBOLS TRUE
# tools/embed_binary.py -> LxrEngineDllData.cpp (Byte-Array), via Custom-Command in SCHLAG + SCHLAGRender eingebettet
target_include_directories(lxr_engine PUBLIC engine/shim engine/firmware/Core/Inc .../Soundengine .../DSPAudio)

# 2) Plugin (VST3 + Standalone)
juce_add_plugin(SCHLAG  ... FORMATS VST3 Standalone IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE
                PLUGIN_MANUFACTURER_CODE Bjrn PLUGIN_CODE Schg VST3_CATEGORIES "Instrument")
target_link_libraries(SCHLAG PRIVATE juce::juce_audio_processors juce::juce_dsp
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

- **Abhängigkeiten:** JUCE + `clap-juce-extensions` aus `external/KLANG/vendor`; das
  gemeinsame KLANG-UI-Kit (`external/KLANG/shared`) wird eingebunden
  (`add_subdirectory("${KLANG_DIR}/shared")`, API-Check über
  `KLANG_UI_API_VERSION` = 2; `KLANG_DIR` ist als Cache-Pfad überschreibbar) und
  über das Familien-Target **`schlag_ui`** (V05 Dark/Mid-Dark/Cream, keine Film-Slot-
  Defines) sowie den neutralen Kern `klang_ui` gelinkt. Alle Shared-Header
  (`DesignTokens.h`, `KlangLookAndFeel.h`, `KlangTheme.h`, `PluginLookAndFeel.h`,
  `UiFont.h`, `UiTheme.h`, `core/ui/*` inkl. `core/ui/BrowserPopup.h`,
  `core/ui/PresetDialog.h`, `core/ui/UiAccessibility.h`) kommen über diese Targets -
  keine Kopien in SCHLAG.
- **`SCHLAGMockup`:** während der Portierung **beibehalten** (Pixel-Referenz für
  Snapshot-Vergleich), am Ende durch das Plugin ersetzen oder als reines UI-Preview-Target
  belassen. Offen, s. u.
- **Compile-Defines:** Projekt-seitig `KLANG_NEW_THEME=ON`, `KLANG_FILM_THEME=OFF`,
  `KLANG_THEME_CUSTOMIZATION=OFF` vor `add_subdirectory(shared)`; `schlag_ui` liefert
  danach `KLANG_UI_THEME_FAMILY_LEGACY=1`, `KLANG_UI_THEME_FAMILY_FILM=0`,
  `KLANG_NEW_THEME=1`, `KLANG_FILM_THEME=0`, `KLANG_THEME_CUSTOMIZATION=<BOOL>`.
  Die alten Optionen `KLANG_VIDEO_THEME` und `KLANG_CUSTOM_FONT` sind im Shared-Kit
  (KLANG 1.7.x) entfernt; dazu kommen `JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`,
  `JUCE_REPORT_APP_USAGE=0`, `JUCE_VST3_CAN_REPLACE_VST2=0`, `_USE_MATH_DEFINES`.
- **Keyboard/Accessibility:** `SchlagEditorComponent` besitzt die Tab-Fokus-Schicht:
  Tab/Shift+Tab sammelt sichtbare Ziele (`collectTabTargets`) in visueller Reihenfolge
  (Header zeilenweise, Body spaltenweise), zeichnet in `paintOverChildren` einen 2-px-
  Fokusring (`klangtheme::ui::state::focusVisible`, theme-abhängig) und routet
  Pfeile/Enter/Space/Esc über `dispatchTabFocusKey`. Overlays (`PresetNameDialog`,
  `MissingSamplesOverlay`) sind eigene Fokus-Roots, offene `BrowserPopup`-Listen halten
  Tab gefangen und behalten ihre Pfeil-/Enter-/Esc-Behandlung. Custom-Controls
  (`LabeledToggle`, `LfoSyncToggle`, `PowerToggle`, `SendMatrixComponent`, `CurvePlot`,
  `ScopeModeSwitch`, `ScopeWaveform`, `PatternPage`-Step-Grid) implementieren
  `createAccessibilityHandler()` mit `polyui::makeActionAccessibility` (Titel,
  Beschreibung, Wert, Press-Aktion); Shared-Controls bringen sie aus dem Kit mit.
  Headless: `SCHLAGRender --audit-interaction [dump.json]` prüft Cursor/Hover-Policy,
  A11y-Labels, Tab-Reihenfolge auf allen 5 Seiten, Shift+Tab, Esc, Aktivierung per
  Enter/Pfeil und Fokusfallen für Dialog/Overlay/Browser.
- **Artefakt-/Install-Pfade:** `build/SCHLAG_artefacts/<CONFIG>/VST3/SCHLAG.vst3`,
  `.../CLAP/SCHLAG.clap`; POST_BUILD-Deploy über `external/KLANG/cmake/deploy-vst3.ps1`
  (Umbenennen-bei-Lock) nach `../VST3/SCHLAG.vst3` und `../CLAP/SCHLAG.clap`.

### Windows-Fallstricke (belegt)

1. **LNK1104/MSB6003:** laufende DAW hält die DLL → Deploy-Skript benennt die geladene DLL um
   (`deploy-vst3.ps1`); HANDOFF §12.
2. **Lizenz-/GPL-Notices:** Root-`LICENSE` + `NOTICE.md` sowie `engine/firmware/NOTICE.md` +
   `LICENSE` mit ausliefern; Credits im Settings-Tab wie HANDOFF §8 (zweispaltige `CREDITS`-Karte
   inkl. Lizenzspalte).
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
- **Eine globale Engine-Instanz (MVP) — abgelöst 22.12.2026:** MVP unterstützte nur 1 aktive
  Instanz/Host-Prozess. Jetzt: Engine als eingebettete `lxr_engine.dll`
  (`lxr_engine_dll` + `tools/embed_binary.py` → `LxrEngineDllData.cpp`), DLL-Kopien-Trick des
  Rust-Ports (`engine.rs:99–120`, `%TEMP%/SCHLAG/engines/lxr_engine_<pid>_<counter>.dll`,
  `LoadLibraryW`/`GetProcAddress`, `FreeLibrary` + Datei löschen im Destruktor, Aufräumen >24h);
  Test `SCHLAGRender --multiinstance`.
- **Resampler neu in C++:** Port von `engine.rs` (64-Tap-Sinc) statt JUCE-`ResamplingAudioSource`,
  weil exakt auf 64-Frame-Blöcke + 4-Kanal-Engine zugeschnitten und deterministisch; inzwischen
  10-Kanal-Ausgang (Out1/Out2 L/R + 6 dezimierte Direct-Voices für Multi-Out).

**Risiken**
- **MSVC/C-Kompilierbarkeit** der 48 `.c` (höchstes Risiko): `__fp16`, `__attribute__((used))`,
  `-include`, `__builtin_clz`. Mitigation: `clang-cl`; Smoke-Build früh (Paket 1).
- **AGPL-3.0-/GPL-3.0-Verbreitungspflicht:** Plugin wird als Ganzes unter AGPL-3.0 ausgeliefert
  (JUCE + KLANG-UI-Kit AGPL-3.0; Engine GPL-3.0-only mit Zusatzbedingungen). Root-`LICENSE` +
  `NOTICE.md` und `engine/firmware/NOTICE.md` + `LICENSE` beilegen; Markenrechte („Erica
  Synths/LXR“) und „modified version“-Kennzeichnung beachten (`engine/firmware/NOTICE.md` §7).
  Rechtlich vor Veröffentlichung klären.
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
- FX-Feinschliff: Sends-Matrix ist interaktiv umgesetzt; tote Regler (Bias/Knee/Reverb-Type)
  wurden entfernt (Paket A); Master-Filter (`fxFilter`/`fxFilterReso`, Header + MASTER INSERTS)
  und Delay-Tempo-Sync (Toggle + Beats, ebenso Ring-LFO/Voice-LFO Beats) sind umgesetzt.
- Morph-Interpolation A→B + `Save Morph to Kit A` (umgesetzt 21.12.2026).
- Parameter-Locks: volle Mod-Target-Liste (`LockTargets.h`) + Lock-Edit im Seq — umgesetzt
  21.12.2026 (C.1).
- Copy/Paste Voice (gleicher Typ) — umgesetzt 21.12.2026.
- Pattern-Undo/Redo, Duplicate/Halve/Reset — umgesetzt 21.12.2026 (C.3); Pattern-Set-Load
  undo-fähig (C.4).
- Kit-Follow + Note Lock (`kitFollow`/`noteLock`, Kit-Map `<PATTERN_KITS>`) — umgesetzt
  21.12.2026 (C.6).
- Multi-Out/Ausgangsrouting (umgesetzt 21.12.2026: Hauptbus Stereo + 6 optionale Mono-Busse
  Ch3..Ch8), Song/PERF/Euclid/Shuffle, Maestro (Variationen/Fills/Moves),
  großer Pattern-/Projekt-Browser (HANDOFF §10, offen C.7).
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
   **Seit 22.12.2026 abgelöst:** dieselben Objekte gehen in die SHARED-Lib `lxr_engine_dll`
   (`engine/lxr_dll_anchor.c`), die per `tools/embed_binary.py` eingebettet wird (E.1).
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
   bleibt Vollausbau. → **Erledigt 22.12.2026 (E.1):** `lxr_engine_dll` eingebettet, private
   DLL-Kopie pro `LxrEngine`-Instanz, `--multiinstance` grün.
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
| 5 Sequencer-Basic + Transport | `src/model/PatternModel.*` (Port aus `seq.rs`, inkl. Euclid), Clock/Mute/Record, Controller-Interface `src/ui/SchlagController.h`; PatternPage im Plugin-Modus an `PatternModel` (Steps, Velocity, Mute/Solo, Length, Duplicate/Halve/Reset, Prev/Next), PLAY/REC, Header-Undo/Redo | `SCHLAGTests`: **5280 Checks, 0 Fehler** (Stand 21.12.2026 inkl. `testUndoRedo`); `SCHLAGRender --seq 120`: Trigger-Maske 41 (DRUM1/SNARE/CL HH), peak 0.87 |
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

- **Presets / Import / Pattern-Sets (20.12.2026, aktualisiert 23.12.2026):**
  `src/model/PresetManager.*` (Controller-API `getPresetManager()`), Header-Dropdown
  (Root-Reihenfolge: Factory-Ordner `ELABS` mit 11 Kits, `LXR01` mit 29 Kits, `LXR02` mit
  85 Kits und `TR-Patches` mit 9 Kits (Björn Fogelberg, Sample-Wellen 15..30), Trennlinie,
  User-Ordner aus `Documents/SCHLAG/presets`, Root-Presets ohne
  Ordner mit Init Kit zuletzt; kein synthetischer „User Presets“/„My Presets“-Wrapper).
  Eingebettet sind **nur** die 134 Factory-Kits (11 ELABS + 114 LXR02/LXR01 + 9 TR-Patches); `USER` (6),
  `HRTL DLC` (16) und `UNTZKITS` (19) sind **nicht eingebettet** (auch nicht in
  `presets/library/kits.*`) und werden nicht automatisch exportiert, sondern
  ausschließlich als normale User-Presets aus `Documents/SCHLAG/presets/<ordner>/*.xml`
  geladen. `morphKitA`/`morphKitB` haben 135 Choices (Init Kit + 134 eingebettete Kits),
  `findPresetIndexForEmbeddedKit()` löst die Kit-Indizes auf. Pattern Sets → 10 Projekte:
  7 importierte ELABS-RLX-Projekte + die eingebetteten ELABS/ENTROPIA-Sets, s. Preset →
  Pattern unten), Prev/Next über die gesamte Browser-Reihenfolge inkl. Ordnerwechsel,
  Save (überschreibt User-Preset, sonst Save As per Dialog), Settings „Rescan Folder“;
  Theme persistiert in `Documents/SCHLAG/ui/gui-state.json` (PluginEditor). Preset =
  APVTS-State (Sound + FX + Master); Patterns bleiben Session-State bzw. kommen aus
  Pattern-Sets.
  Daten: `tools/import_lxr_library.py` (liest `~/Music/ELABS RLX` wie `library.rs`, aber
  ohne die User-Bänke USER/HRTL DLC/UNTZKITS: 114 Factory-Kits, 448 .PAT → v3, 7 importierte
  Projekte/78 Non-Empty-Patterns, insb. `FACTORY 2..6`; dazu ELABS 6 + ENTROPIA 1 aus
  `presets/elabs_patterns.bin`), `presets/TR-Patches/*.SND` →
  `tools/gen_preset_data.py` → `src/PresetData.h`
  (`kKitCount = 134`, `kTrPatchesKitStart = 125`, `kTrPatchesKitCount = 9`,
  Filter für USER/HRTL DLC/UNTZKITS als Sicherung; TR-Sample-Wellen +9) und
  `src/PatternLibraryData.h` (kProjectCount=9); `presets/library/patterns.bin` +
  `presets/elabs_patterns.bin` via `juce_add_binary_data(SchlagPatterns)`,
  `presets/samples/catalyst/*.wav` + `presets/samples/TR-Patches/*.wav` via
  `juce_add_binary_data(SchlagSamples)`.
  Test: `SCHLAGRender --presets` (135 Presets auf leerem User-Ordner, Kit-Mapping
  p50/p8, TR-Patches-Wellen 15..30, User-Ordner erscheint nur per XML, Save/Load-Roundtrip, Projekt 0 lädt 8
  non-empty Patterns). **Preset-Menü = KLANG-Browser:** der geteilte Kit-Header `external/KLANG/shared/core/ui/BrowserPopup.h` (keine Kopie mehr in SCHLAG
  (`polyui::BrowserPopup`, zweispaltiger Flyout mit
  Ordnerbaum, Hover-/Auswahlzuständen, Tastatur, Dark/Cream-Palette); `showPresetMenu()` baut den
  `BrowserFolderNode`-Baum (Init Kit im Root, Factory-Ordner `ELABS`/`LXR01`/`LXR02`/`TR-Patches`,
  User-Ordner aus `Documents/SCHLAG/presets` – inklusive dort vorhandener
  `USER`/`HRTL DLC`/`UNTZKITS`-XMLs –, Root-Einträge) und öffnet ihn wie KLANG
  (`openFirstFolderIfUnselected=false`, `foldersBeforeRootEntries=true`, `onClosed` → `presetBox.hidePopup()`).
  Rechtsklick auf User-Presets: "Show in Explorer" / "Delete Preset" (`setContextMenuActive`).
  Test: `SCHLAGRender --presetbrowser` (Combo öffnet sichtbaren `polyui::BrowserPopup`,
  mindestens 135 Items; mit dem User-Ordner des Entwicklers 176).

- **KLANG-Theme-Update übernommen (21.12.2026):** Die gemeinsamen KLANG-Header (UiTheme, KlangTheme,
  PluginLookAndFeel, KlangLookAndFeel, PolyWidgets …) sind aktualisiert; es gibt drei V05-Themes:
  **Dark (Slot 0)**, **Cream/Paper (Slot 1)**, **Mid-Dark (Slot 2)** (Anzeige-Reihenfolge Dark →
  Mid-Dark → Cream; `polytheme::clampTheme/nextThemeSlot/themeCount`, `klangtheme::midDark`-Palette,
  `resetColours(slot)`). SCHLAG-Anpassungen: `applyTheme` nutzt `clampTheme`,
  `themeDefaultBackdropColour/themeDefaultHighlightColour` (+ backdropBrightness/Saturation/TintHue)
  und `applyEditorPalette(slot)`; Titel-Klick wechselt per `nextThemeSlot` (Dark→Mid-Dark→Cream→Dark);
  Settings-Themesegmente jetzt **DARK | MID-DARK | CREAM** (3er-Segmentgruppe, Slots 0/2/1);
  `BrowserPopup` kommt aus dem geteilten Kit (`external/KLANG/shared/core/ui/BrowserPopup.h`, Mid-Dark-Overlay-Sheets);
  `Snapshot::writeSnapshots` rendert 30 Bilder (`_middark`-Suffix, `_paper` wie bisher),
  `tools/compare_snapshots.ps1` vergleicht 30; `preview/mockup_*.png` neu erzeugt (**30/30
  pixelgleich**); Theme-Persistenz (`gui-state.json`) speichert Slot 0..2 und lädt/klemmt auf
  `themeCount()`. **Default-Theme ist Mid-Dark (Slot 2):** `SchlagEditorComponent`-Default,
  Fallback in `loadSavedTheme()` und Mockup-Standard; Mockup `--dark`/`--paper` erzwingen die
  anderen Slots (kein eigenes `--middark`-Flag; Default ist Mid-Dark);
  `--presetbrowser`-Test prüft den Default-Slot.

- **KLANG-Theme-Kontrastpass übernommen (25.12.2026, KLANG 1.6.13):**
  `external/KLANG` auf `v1.6.13` gehoben (`shared/core/KlangTheme.h`,
  Scope-Komponenten im Shared-Kit). Gemeinsame Theme-Tokens aktualisiert:
  Dark-Hauptpanels `#282E37` / Rahmen `#39404A` (`darkAlpha 0.118`);
  Mid-Dark-Knob-Caps `#343A44` (effektiv `#454E5F`) und dezentes 3×3-Scope-
  Raster im Ruhezustand (`scopeGrid #3C4452`, nur Mid-Dark, 75 % Alpha);
  Cream-Inaktivkontur `#ABA59A`, Beschreibungstext `#635F59`, Muted/
  inaktive Tabs `#807B73`. SCHLAG-Landingpage-Palette spiegelt den neuen
  Control-Cap (`--cap: #343a44`); die 30 Mockup-Snapshots und die drei
  Landingpage-/README-Screenshots (`preview/mockup_*.png`,
  `docs/screenshot-*.png`) sind auf den gemeinsamen Stand neu erzeugt.
  Keine Geometrie-, Layout- oder Klangänderung.

- **Engine-Härtung F1 (21.12.2026):** Firmware-Review-Fixes aus Tack/OpenElixir/AnalogModels
  übernommen: `TiltEq` Highpass-Clamp ab 10 Hz (DC bei Mitte), `sync_calcBpm` Guard gegen
  Division durch 0, `DecayEg` NaN-Schutz (Slope ≤ -1; data2 127 begrenzt), Snare- und
  Compressor-Mono-Sättigung (`__SSAT`), Ringmod-Mono-Wet-Sättigung, `midiParser_originalCcValues`
  auf `[0x100]` + Bounds-Guards in beiden CC-Zweigen, NRPN-Guard > 0xff, Euklid-Guards
  (`rotation >= length`, Shift bei length 64, Länge 16 als 16, `getObjSize(0)`). Gates:
  `--engine`, `--smoke`, `--seq`, `--state`, `--idle` (processor/engine-entropia/engine-classic),
  `SCHLAGTests` (5280/0).
- **Paket A — FX-Seite (21.12.2026):** 18 Send-Parameter `sendDelay1..6`, `sendRing1..6`,
  `sendVerb1..6` (0..127, Default 0) in APVTS, gemappt auf `LXR_FX_SEND + bus*6 + voice`
  (raw/127) über `fxPtrs`; `SendMatrixComponent` interaktiv (Klick/Drag mit begin/endChangeGesture,
  `ParameterAttachment`s für Preset-/State-Updates); tote Regler `fxVerbType`, `fxDriveBias`,
  `fxCompKnee` aus UI und APVTS entfernt, Reverb-Karte neu angeordnet; `preview/mockup_fx*.png`
  aktualisiert. Tests: `--fx` (18 Params, Tail mit `sendDelay3=127` 0.150657, UI-Klick
  `sendDelay1=95`, tote Parameter absent), `--idle processor-fx-sends` 0, `--state` 0 Mismatches,
  Snapshots 30/30.
- **UI-Skalierung (21.12.2026, Geometrie 0.2.0-alpha: 740×776):**
  `SchlagAudioProcessorEditor` ist proportional resizable (`setResizable(true,true)`, Limits
  555×582..1480×1552, `setFixedAspectRatio(740/776)`); `SchlagEditorComponent` bleibt auf
  740×776 und wird in `resized()` per `AffineTransform::scale` skaliert und zentriert;
  Editor-`paint` füllt `polytheme::background`. Test: `SCHLAGRender --resize`
  (Start 740×776, Aspect 0.95361, Scales 0.75/1.5/2.0, Constrainer hält das Seitenverhältnis);
  Mockup-Snapshots unverändert 30/30.
- **Paket B.1/B.2 - Morph + Voice-Copy (21.12.2026):** `morphPresetNames()` (Init Kit + 134
  eingebettete Factory-Kits = 135 Choices, identisch zu `PresetManager::getPresets()`); `src/model/Morph.h`
  mit Firmware-`morphValue`/`morphAmount255`/`morphedEngineValue` (exkl. `kind==3`, 161–166,
  215–220), `PluginProcessor::syncParameters` wendet Morph nur bei `morphOn` ON und `morph>0` an.
  `morphKitA`-Listener lädt das Preset (mit `loadingState`-Schutz in `setStateInformation`);
  `PresetManager::saveMorphPreset` backt die interpolierten p-Werte in die APVTS, setzt `morph=0`
  und speichert als User-Preset (MorphPage generiert eindeutigen Namen und refresht die Liste).
  Voice-Solo für Morph: `morphVoice1..6` (Default ON; Segment-Schalter DR1/DR2/DR3/SNR/CYM/HAT in
  der MORPH-Karte); aktive Schalter = nur diese Stimmen, mehrere gleichzeitig möglich, alle aus =
  alle Stimmen (`effectiveMorphVoiceMask`: `0 || 0x3f → 0x3f`); Filter über `voiceOfParam`
  (`VoiceGroups.h`) in Interpolation und `saveMorphPreset`.
  Voice-Copy: `src/model/VoiceGroups.h` (6 LXR-Gruppen, `voiceKind`), Controller-Methoden
  `copyVoice`/`canPasteVoice`/`pasteVoice` (normalisierte APVTS-Werte, Undo-Transaktion + Flush),
  Buttons in `SchlagEditorComponent` mit Disable-Zustand. Tests: `--morph` (135 Choices,
  morph 0→100 diffRms 0.1305, morphOn OFF identisch, Save/Roundtrip, Kit-A-Load, State-Restore,
  Voice-Solo inkl. alle-aus=alle-an) und `--voiceclip` (Kind-Regeln, Paste maxDelta 0, Undo
  maxDelta 0). Header-Meter jetzt live: `PluginProcessor::getOutputLevel()` Master-Peak nach
  Volume (0,25 s Release), Editor-Timer 30 Hz; Optik 14×28, Radius 4, geclippter Fill
  (alle 30 `preview/`-Snapshots aktualisiert); Test in `--meter`.

- **MIDI INPUT Settings (21.12.2026):** Settings-Karte `MIDI INPUT` mit `midiStartNote`
  (Choice `C1`/`C2`/`C3`/`C4`, Default C1 = MIDI 36; 48/60/72) und `midiPadKeyLayout`
  (`White + Black` Default / `White Notes Only`). Kanal-1-Mapping: chromatisch Start+0..6 bzw.
  White-Notes-Offsets 0,2,4,5,7,9,11 → Voices 0..6; Kanäle 2–8 unverändert chromatisch pro Voice.
  Test: `--midiinput` (Startnoten, weiße/schwarze Tasten, Kanal 3), `--state` 0 Mismatches;
  `preview/mockup_settings*.png` waren aktualisiert (30/30), sind aber durch die späteren
  Settings-Änderungen (Output Routing, Card-Layout) wieder veraltet.
- **Multi-Out + Settings-Persistenz + `I feel lucky` + Undo-Gruppierung (21.12.2026):**
  - Settings-Karte `OUTPUT ROUTING` (ersetzt den `ROUTING MODE`-Platzhalter): 6 Zeilen
    `Voice 1..6 [Stereo | Ch3..Ch8]` → `voiceOut1..6` (Default Stereo); Toggles schmaler,
    Settings-Karten passen vollständig in die Seitenhöhe (MIDI INPUT über CREDITS).
  - VST3/CLAP-Busse: `Output` Stereo (Ch1/2, Default aktiv) + `Drum 1`, `Drum 2`, `Drum 3`,
    `Snare`, `Cymbal`, `Hihat` (Mono, Ch3..Ch8, Default inaktiv, in Bitwig als Additional
    Outputs/Chains aktivierbar); `isBusesLayoutSupported` akzeptiert Hauptbus Stereo + Aux
    Mono/disabled. Engine-Patch: `mixer_decimateBlock` kopiert den dezimierten Mono-Block pro
    Voice nach `lxr_direct_block[6][64]`; `lxr_set_direct_mask`/`lxr_direct_mask` überspringt
    die Dry-Stereosumme der direkten Voices (ENTROPIA-Sends bleiben); `LxrResampler` 10 Kanäle.
    `processBlock` schreibt geroutete Voices mono auf Bus 1+v und nimmt sie nur aus dem Stereomix,
    wenn der Bus im Host aktiv ist (sonst Stereo-Fallback). Alte `p215..p220` aus Voice-MIX
    entfernt; `Routing.h`/`setStateInformation`/`PresetManager` normalisieren Legacy (inkl. Stereo
    2) auf Stereo 1, `syncParameters` hält `p215..p220=0`. Pan-Regler (`p94/95/96/99/100/101`)
    deaktiviert/ausgegraut (Alpha 0.35, Slider disabled), solange die Voice auf Ch3..Ch8 geroutet
    ist (`SchlagEditorComponent::updatePanEnabledState`, Seitenwechsel + 30-Hz-Timer).
  - Settings-Persistenz: `GuiState.h` (`gui-state.json`) speichert Theme + `midiStartNote` +
    `midiPadKeyLayout` + `voiceOut1..6`, unbekannte Properties bleiben; `loadSavedSettings(apvts)`
    im Processor-Konstruktor, Speichern bei Settings-Klicks; Host-Projektstate gewinnt danach.
  - `src/model/RandomKit.h`: „I feel lucky“-Würfel nach CLATTER-Archetyp-Rezepturen (Kick/Tom/
    Perc/Snare/Clap/Hat/Cymbal × Machine/Electro/Acoustic/Industrial/Glitch/Dub, `kitgen.ts`
    portiert) mit Decay-/Volume-/Drive-/Resonanz-/FM-/Transient-Limits, `Velocity > Volume`,
    `morph=0`. Würfel respektiert `morphVoice1..6` (alle OFF = alle Voices), nur aktiv bei
    `morphOn` ON; Morph-Voice-Schalter heißen `Only for selected Voices` (Klick = Solo,
    Ctrl/Shift-Klick = add/remove, erneuter Klick auf Solo = alle). KIT-A-Overlay (UI-only,
    klickdurchlässig) zeigt `RANDOM` bzw. `Saved Morph Kit`, wird bei Kit-A-Laden/-Wechsel und
    Header-Presetload entfernt. `Save Morph to Kit A` (`bakeMorphIntoKitA`, MorphPage) backt den
    Morphstand inkl. Voice-Auswahl in Kit A, setzt `morph=0` und `morphOn=0`, erzeugt kein neues
    User-Preset (Header-Presetname bleibt); `PresetManager::saveMorphPreset` bleibt für Tests.
    Morph-Regler springt bei Würfelwurf, Kit-A-Load (`parameterChanged("morphKitA")`) und
    `<`/`>` der Kit-Karten auf 0; nach Save schaltet die erste Regler-Bewegung `morphOn` wieder ON.
    Layout MORPH-Karte: Regler `(20,40,72,72)`, Würfel `(139,40,58,58)`, Caption `I FEEL LUCKY`,
    Voice-Schalter y=130.
  - Undo-Gruppierung: Würfel = ein Schritt `"I feel lucky"`, Morph-Drag = ein Schritt pro Drag,
    eigene Transaktionen + sofortiger Flush für `Morph On`, `Morph Voices`, `Select Kit A/B`,
    `Save Morph to Kit A`; `parameterChanged("morphKitA")` flusht Kit-Load + `morph=0`; Preview
    bleibt UI-only ohne Undo.
  - MIDI-Tab-Highlight (`VoiceTabButton::paintButton`): nur noch kompakter Akzent-Wash (Höhe max.
    18 px, zentriert, gleichmäßig gerundete Ecken, kein Rand/Outline/Unterstreichung;
    Basis-Tab-Paint wird währenddessen übersprungen).
  - Credits: `CLATTER - random kit archetype recipes for "I feel lucky" (GPL-3.0)` +
    `https://github.com/clickysteve/clatter`.
  - **Offene Verifikation:** dedizierte Tests für Multi-Out, Dice/Selected Voices, Save Morph to
    Kit A, Settings-Persistenz und Pan-Dimmen fehlen noch (`RenderTest.cpp`/`SCHLAGTests`);
    `preview/mockup_settings*.png` und `preview/mockup_morph*.png` bleiben bewusst alt
    (Snapshot-Policy: kein Pixel-Gate/Refresh für Bestandsseiten); die bestehenden
    `SCHLAGRender`-Modi laufen grün.

- **Paket C — Sequencer-Vollausbau C.1–C.6 (21.12.2026):**
  - C.1 Detail-Lanes editierbar per Drag in `src/ui/SeqPage.cpp` (`PatternPage::setDetailAt`):
    VELOCITY, PROB (0..100), NOTE (0..127), RATCHET/Flam (0..5), SHIFT (−7..+7), LOCK 1/2
    (Wert 0..127); `StepData::dest/value` über `schlag::getStep/setStep`. Neue generierte Datei
    `src/model/LockTargets.h` (221 Einträge inkl. OFF aus Firmware `modTargets` in
    `engine/firmware/Core/Src/menu/Cc2Text.c`; Mapping Choice → Firmware-Paramnummer);
    Ziel-Param 128 (CC2) in `PatternModel.cpp` `destFromSeq` korrekt gefixt; `lock1Dest`/
    `lock2Dest` nutzen die volle Liste statt Mock-Auswahl.
  - C.2 Track-Length editierbar: Drag auf der Length-Box (1..64, 2 px pro Step),
    `schlag::setTrackLength`, markDirty, ein Undo-Schritt pro Drag.
  - C.3 Pattern-Undo/Redo: `PatternModel::beginEdit/beginEditAll/undo/redo/canUndo/canRedo/
    clearHistory`, Historie (max. 32) mit `PatternBytes`-Kopien inkl. kompletter 64-Slot-Snapshots
    + Kit-Map. SEQ-Buttons UNDO/REDO real angebunden (inzwischen entfernt; Header-Undo/Redo auf
    Page 2 nutzt `PatternPage::undoEdit()/redoEdit()`, s. UI-/Seq-Fixes); Pattern-Aktionen (duplicate/halve/reset)
    und Drags = je ein Undo-Schritt; `clearHistory` bei State-Restore.
  - C.4 Pattern-Set-Laden abgesichert: `PresetManager::loadProjectPatterns` ruft `beginEditAll()`
    vor dem Überschreiben aller 64 Slots; Undo/Redo stellt Patterns + Kit-Map wieder her.
  - C.5 Playhead/Pattern-Anzeige: PatternPage-Timer läuft in Plugin-Mode dauerhaft mit 24 Hz
    (startTimerHz im Konstruktor, kein stopTimer mehr bei !playing); `playing` aus
    `controller->isTransportPlaying() || model->isRunning()`; Playhead aus
    `model->stepIndex(selectedTrack)`; `cached` pro Tick refresht (REC-Noten sichtbar).
    Pattern-Label zeigt aktives Pattern und bei ausstehendem Wechsel `PATTERN 01>02`
    (active>pending; horizontaler Shrink `setMinimumHorizontalScale(0.68)`). Host-Transportstart
    wird ohne UI-PLAY erkannt; REC über `--seqedit` getestet.
  - C.6 Kit-Follow + Note Lock: neue APVTS-Choices `kitFollow` (OFF/ON, Default ON) und
    `noteLock` (OFF/ON, Default **OFF** seit UI-/Seq-Fix 21.12.2026), als Segmentpaare OFF|ON im unteren freien Bereich der
    SEQ-Seite (Captions `KIT FOLLOW`, `NOTE LOCK`, Tooltips). `loadProjectPatterns` mappt
    `kProjectKitNames` auf Preset-Indizes (`findPresetIndexByName`, case-insensitiv) in
    `PatternModel::kitPresets`; `PresetManager::loadPatternKit(patternNr, model, apvts)` lädt
    das gemappte Kit. PatternPage-Timer lädt bei aktivem Wechsel das Kit (bei aktivem
    `kitFollow`); `patternSetLoaded()` lädt das Slot-0-Kit sofort und setzt `patternIndex=0`.
    `noteLock` ON: `PluginProcessor::syncSequencer` sendet eine Kopie mit `schlag::lockNotes`
    (alle Step-Notes 60) an die Engine; Änderung von `noteLock` markiert alle Patterns dirty.
    Kit-Map wird im Host-State als `<PATTERN_KITS>` (64 kommaseparierte Indizes) gespeichert/
    geladen.
  - C.7 (Song/PERF/Copy-Clear/Maestro/großer Browser) bleibt offen.
  - **Detail-Lane-Malen + Preset → Pattern (21.12.2026):** Drag im Detail-Fenster startet überall
    in der Lane (auch inaktive Steps, solange Step < Track-Länge); alle überstrichenen Spalten
    (inkl. Interpolation bei schnellem Drag) erhalten den Wert an der Mausposition, ein Undo-
    Schritt pro Geste, alle Detail-Lanes; inaktive Steps speichern den Wert in den Pattern-Bytes,
    Balken nur für aktive Steps. `tools/gen_preset_data.py` erzeugt zusätzlich
    `presets/elabs_patterns.bin` (ELABS 6 Kits TEKKNO..MINIMAL, ENTROPIA 1 Kit NTRPBT1) aus
    `../LXR-02/kits/lxr_projects.bin`; `PatternLibraryData.h`: `kImportedProjectCount=7`,
    `kElabsProjectStart=7`, `kProjectCount=9`; `SchlagPatterns` embeddet `patterns_bin` +
    `elabs_patterns_bin`; Browser listet 10 Pattern-Sets. `PresetManager::
    getPatternLocationForPreset` (case-insensitiv über `kProjectKitNames`; **inzwischen erweitert
    auf `getPatternLocationsForPreset` = ALLE nicht-leeren passenden Slots, s. u.**;
    CHAPA/CONCRETO/FERRUGEM/MADRUGA ohne Pattern, Library-Kits mit passendem Namen
    gemappt); `SchlagEditorComponent::loadPresetAt()` lädt bei
    abweichendem `loadedProject()` das Set (`loadProjectPatterns`, `beginEditAll` inkl.
    `loadedProject` in der Historie) und zeigt den Slot via `showPattern(slot,
    suppressKitFollow=true)`; Slot-Wechsel im selben Projekt erhält Bearbeitungen, Kit-Follow für
    genau diesen Wechsel unterdrückt. `PatternModel::loadedProjectIndex` (Reset -1 bei
    State-Restore) in `HistoryEntry`. Tests `--seqedit`: Detail-Malen ab inaktivem Step 1
    (Drag 1..5, ~44, ein Undo → 127), 10 Projekte/ELABS 6/ENTROPIA 1/INIT 1, Browser-Callback Preset 1
    TEKKNO → ELABS Slot 0 (p50=42), Preset 2 BOOM808 → Slot 1 ohne Edit-Verlust, Preset 7 NTRPBT1
    → ENTROPIA Slot 0, Undo/Redo stellt Projekt + Patterns wieder her; `--presets` erwartet 9
    Projekte; `SCHLAGTests` 5280 Checks und alle bestehenden `SCHLAGRender`-Modi grün.
  - **Preset → Pattern: Mehrfach-Patterns + `PRESET PATTERN`-Button (21.12.2026):**
    `PresetManager::getPatternLocationsForPreset(presetIndex)` liefert ALLE nicht-leeren
    Pattern-Slots, deren Kit-Name zum Preset passt (kein Fallback auf leere mehr);
    `getPatternLocationForPreset` ist nur noch `locations.front()`. Statistik/Mehrfach-Presets:
    eingebettet sind 134 Kit-Presets (11 ELABS + 114 Factory: LXR02 85 + LXR01 29 + 9 TR-Patches): LXR02
    Factory 31×1, 11×mehrere, 43×keine; LXR01 Factory (SDCARDIMAGE) 28 ohne Pattern, nur
    `Electro` matcht auf ELABS ELECTRO; ELABS 7×1 + 4×keine. Die Pattern-Sets nennen zusätzlich
    Kit-Namen der User-Bänke (HRTL DLC 16×1; UNTZKITS 16×1 + 3× Inkit-Platzhalter;
    USER 6×keine), die nur matchen, wenn die XMLs im User-Ordner liegen.
    SEQ-Seite hat einen `PRESET PATTERN`-Button (nur sichtbar bei >1 zugeordneten Patterns;
    `PatternPage::setPresetPatternChoices/clearPresetPatternChoices`, Text z. B.
    `FACTORY 3  P05  (1/3)`), Klick zyklisiert durch alle zugeordneten Patterns: lädt bei Bedarf
    das jeweilige Projektset (undo-fähig via `loadProjectPatterns`) und zeigt den Slot mit
    `showPattern(slot, suppressKitFollow=true)`; das gewählte Preset-Kit bleibt erhalten.
    `SchlagEditorComponent::loadPresetAt` setzt die Choices bei jedem Preset-Laden bzw. leert sie,
    wenn keins; `patternSetLoaded` leert sie ebenfalls. Tests `--seqedit`: Badonka mappt auf
    3 Patterns; Browser-Callback lädt Preset → FACTORY 3 Slot 4; Selector-Button `(1/3)` → Klick
    `(2/3)` FACTORY 4 Slot 2 → `(3/3)` FACTORY 5 Slot 13 → Wrap `(1/3)`. Bestehende Tests weiter
    grün, `SCHLAGTests` 5280.
  - **Tests:** neuer `SCHLAGRender --seqedit` (Lock-Liste/Mapping, `kitFollow`/`noteLock`-
    Defaults, p114 Range/Clamp, Detail-Felder-Roundtrip inkl. Param 128, Track-Länge,
    Pattern-Undo/Redo, Pattern-Set-Load Undo/Redo, Kit-Mapping/-Follow, REC-Capture, p114=1
    hörbar, Copy/Paste-Buttons + Tooltips); `SCHLAGTests` um `testUndoRedo` erweitert (5280
    Checks, 0 failed; zwei bestehende Erwartungen für Roh-Dest 128 auf korrekt 128 statt 127
    aktualisiert); bestehende `SCHLAGRender`-Modi (inkl. `--state` mit Kit-Map-Roundtrip,
    `--morph`, `--seq`, `--fx`, `--midiinput`, `--presets`, `--presetbrowser`) laufen grün.

- **Weitere Anpassungen (21.12.2026):**
  - **Master Sample Rate p114:** Header-Knopf `SMP RATE` minimal 1 statt 0
    (`SchlagParameters.cpp`: Range 1..127); 0 wird auf 1 geklemmt; Wert 1 links bleibt hörbar
    (Test `--seqedit`, Peak ~0.308). Alte Presets/States mit 0 landen auf 1.
  - **Voice Copy/Paste-Buttons:** Text jetzt `Copy Voice` / `Paste Voice` im Button (statt
    `Copy`/`Paste`); der kleine Erklärungstext darüber (`CopyHintComponent`) entfernt; Tooltip
    beider Buttons `Works for same Voice Type.` (`--seqedit` prüft das).
  - **UI-/Seq-Fixes (21.12.2026):** `SchlagEditorComponent::showPresetMenu` ohne synthetischen
    Ordner „User Presets“ (Library-Banken direkt als Root-Ordner); Kit-Follow-Sync
    (`PatternPage::maybeFollowKit` → `onPresetLoaded(index)` → `currentPresetIndex`/`presetBox`
    + Morph-Overlay leeren, Test `--seqedit` Brownie); Track-Length-Doppelklick =
    Original-Länge (`PresetManager::getProjectTrackLength`); dynamische Spaltenbreite
    `PatternPage::visibleSteps()` 32/64 für Grid/Detail-Lane/`stepAt`/Bar-Separatoren; SEQ-
    Undo/Redo-Buttons entfernt, Header-Undo/Redo auf Page 2 nutzt
    `PatternPage::undoEdit()/redoEdit()`; `noteLock` Default OFF, NOTE-Lane-Edit schaltet
    `noteLock` OFF (Kit-Pitch bleibt Option); Detail-Tab-Tooltips inkl. SHIFT-Erklärung;
    HALVE-/2-Anzeige blendet Steps außerhalb der Track-Länge aus; REC-Button mit rotem Punkt
    (`setRedDotWhenActive(true)`). Test `--seqedit` erweitert, alle `SCHLAGRender`-Modi + `--idle`
    grün, `SCHLAGTests` 5280 Checks; VST3/CLAP neu deployt; Snapshots: SEQ 32-Spalten-Layout,
    keine Undo/Redo-Buttons, NOTE LOCK OFF.
  - **Live-Patternwechsel (21.12.2026):** `PatternModel::requestPattern(nr, immediate=false)`
    (Immediate = Bit 7 im `select`-Atomic), `takeRequestWithMode(bool& immediate)`;
    `lxr_seq_set_pattern_immediate(nr)`/`LxrEngine::seqSetPatternImmediate` (`seq_setNextPattern`
    + bei laufendem Sequencer `seq_setPendingPatternActive` → sofortiger Wechsel + Neustart bei
    Step 0). `PluginProcessor::syncSequencer` nutzt `takeRequestWithMode` und ruft
    `seqSetPatternImmediate` oder `seqSetPattern`. Immediate genutzt von `PatternPage` Prev/Next,
    `showPattern` (Preset→Pattern, `PRESET PATTERN`-Selector), `PresetManager::loadProjectPatterns`
    (request 0) und State-Restore (`setStateInformation` activePattern). Test `--seqedit`:
    Live-Presetwechsel TEKKNO (ELABS Slot 0) → BOOM808 (Slot 1) aktiviert Slot 1 nach einem
    Audio-Block; Wechsel auf Brownie (Projekt 0 Slot 0) aktiviert Slot 0 sofort;
    `requestPattern(5,true)` schaltet laufend sofort um. Alle Tests grün, `SCHLAGTests` 5280,
    deployed 23:42.

- **Save/Save As Dialoge + Description + Tooltip (22.12.2026):** KLANG-`polyui::PresetNameDialog`
  (`ui/PresetDialog.h`) in `SchlagEditorComponent` (`showSavePresetDialog`) ersetzt den nativen
  FileChooser. Save bei User-Preset: Dialog `Save Preset:` (Preset-Key + Description),
  überschreibt per `PresetManager::saveUserPresetToFile`; Save As (oder Save bei eingebettetem
  Kit): Dialog `Save Preset as:` mit Folder-Auswahl (Root `Presets` + Unterordner unter
  `Documents/SCHLAG/presets`, New Folder), Name, Description; Validierung wie KLANG
  (`validateName`, `validateFolderName`), Ordner werden beim Speichern angelegt. `PresetInfo`:
  `folderKey` + `description`; `PresetManager` scannt User-Presets rekursiv, `description` als
  XML-Attribut am `<SCHLAGPRESET>`-Root, `saveUserPreset(name, apvts, description={},
  folderKey={})` + `saveUserPresetToFile(file, name, apvts, description)`; `sanitizeFileStem`
  erlaubt `+` und `&`; Folder-Key-Sanitizing. Header-Browser: User-Presets nach `folderKey`
  gruppiert, `entry.description`, `BrowserPopup::onEntryExplanation` (Side-Card), `dimBehind=true`,
  `explanationSectionWidth=260`. Preset-Tooltip: `polyui::HoverExplanationTipController`
  (`ui/ExplanationTooltip.h`), Anker `presetBox`, Provider `currentPresetDescription` (Fallback
  `Load preset`), Breite bis Save-As-Button; Update bei Preset-Load, Kit-Follow-Sync, Rescan, Save.
  Tests: `--presets` (Description/Folder-Roundtrip, XML-Attribut, In-place-Description-Update,
  Ordner bleibt), `--seqedit` (Save-As öffnet PresetNameDialog, Name+Description-Felder, Accept
  schreibt XML, Save-Dialog zeigt gespeicherte Description und aktualisiert in place).
- **Mehrinstanz-Isolation E.1 (22.12.2026):** Engine als `lxr_engine_dll` (SHARED,
  `WINDOWS_EXPORT_ALL_SYMBOLS TRUE`, `engine/lxr_dll_anchor.c` für MSVC-CRT/DLL-Startup,
  `build/engine_dll/Release/lxr_engine.dll` ~254 KB); `tools/embed_binary.py` →
  `LxrEngineDllData.cpp` (Byte-Array) via CMake-Custom-Command in `SCHLAG` + `SCHLAGRender`
  eingebettet (nicht Mockup) → kein separater DLL-Deploy. `LxrEngine`: pro Instanz Kopie nach
  `%TEMP%/SCHLAG/engines/lxr_engine_<pid>_<counter>.dll`, `LoadLibraryW`, alle Bridge-Funktionen
  per `GetProcAddress`, Destruktor `FreeLibrary` + Datei löschen, Aufräumen alter Kopien >24h;
  Konstruktor/Destruktor neu, `Impl`-Pimpl, `initKitValue` entfernt. Tests: `--multiinstance`
  (zwei LxrEngine: A spielt, B still, Parameteränderung isoliert; zwei SchlagAudioProcessor:
  A spielt, B still; Temp-Kopien entfernt); `--engine`, `--smoke`, `--seq` etc. liefern identische
  Werte, alle Tests grün.
- **Landing Page (22.12.2026):** `docs/index.html` neu (analog KLANG `docs/index.html`, Mid-Dark-
  Optik, Sections Header/Hero/Screenshot mit Theme-Switch/Features/Download & Install/Docs/Footer)
  mit SCHLAG-Inhalten (v0.1.0, Windows x64, VST3+CLAP+Standalone, 6 Voices/LXR-Firmware, 7×64
  Sequencer, 135 eingebettete Kits (Init + 134 Factory), 10 Pattern-Sets inkl. Init-Kit-Pattern, Morph/I feel lucky, FX-Sends/Drive/Compressor/Multi-Out, KLANG-UI,
  Multi-Instanz); Screenshots `docs/screenshot-dark.png`, `docs/screenshot-middark.png`,
  `docs/screenshot-cream.png` (aus SCHLAGMockup Drum-1-Snapshot); `docs/.nojekyll`; Inline-Burst-SVG
  (28-Punkt-Polygon + Richtungs-Echo aus `SchlagLogo`) in Brand/H1/Favicon; Theme-Switch-JS Dark/Mid-Dark/Cream;
  Links auf GitHub `studioBischof/SCHLAG` (README/Releases/Architecture/Handoff/Roadmap,
  `engine/firmware/LICENSE` + `NOTICE.md`).
- **Release 0.2.0-alpha (22.12.2026):** Editor 740×776 (`kEditorH = 776`, Resize
  555×582..1480×1552, Aspect 740/776); Voice-Copy/Paste unter dem VOICE MIXER in Spalte 3.
  Voice-Pages: AEG-Envelope-Grafik (`VisualCurves.h`: Firmware-`slopeEg2`-Simulation,
  log-Zeitachse 1 ms–30 s, Repeat-Zyklen explizit, Attack 0 korrekt; Hi-Hat weiße
  Decay-Closed- + rote Decay-Open-Kurve), Filter-Frequenzgang-Grafik (Typ/Freq/Reso),
  SCOPE-Sektion unten links unter der Ton-Karte mit PRE/POST/LFO (PRE amp-EG-gated, POST Voice-Block, LFO live;
  VBlank-Pacing ~60 fps, Hintergrundkurven im LFO-Modus pausiert); Hi-Hat wieder zweispaltig
  (HI-HAT-Karte OSC + ein AEG Attack/Dec CL/Slope/Dec OP, Dec OP rot; FILTER/MIX/VOICE MIXER
  in Spalte 3); MIDI Solo (Header-Button mit rotem Punkt, Kanal-1-Keyboard spielt gewählte
  Voice mit Pitch+Velocity, Voice-Tab rot). Host: Tail 8 s, Latenz 1 Sample; globales Kit
  Follow im Processor (auch headless); State speichert `mutes` und validiert Version/Payloads
  vor dem Anwenden; CLAP-Block-Split-Kompensation; Threading-/Preset-Fixes; Performance
  (applyKit-Cache, Rescan-/GuiState-Cache, `PatternModel`-Deque, Resampler-Ringpuffer,
  `SeqClock`-Mikrooptimierung, UI-Caches). Verifikation: 5280 `SCHLAGTests`, `--graphs` neu,
  23 Gates in `tools/run-checks.ps1`; Release-Zip `SCHLAG-0.2.0-alpha-win64.zip` mit
  `SCHLAG.vst3`, `SCHLAG.clap`, `SCHLAG.exe`, `README.md`, `LICENSE`, `NOTICE.md`.
  **Bewusst offen/akzeptiert (Audit):** `SeqClock`-Shuffle/Large-Locate-Skip, `fxSetMode`-Memset,
  `SafetyStage`, MIDI-Note-Off, CLAP-Bus-Wrapper.
- **User-Entscheidungen (22.12.2026):** Verifikationspunkt 2 (dedizierte Tests für Multi-Out,
  Dice/Selected Voices, Save Morph to Kit A, Settings-Persistenz, Pan-Dimmen) als „im Stand so ok
  und abgenommen“ akzeptiert; C.7 (Song/PERF/Copy-Clear/Maestro/großer Browser) evtl. später =
  zurückgestellt/optional, nicht priorisiert; übrige Optionen (B.3, B.4, D, E.2,
  FIRMWARE-IDEAS F2–F7) bleiben optional/später gemerkt. Repo wird auf
  `https://github.com/studioBischof/SCHLAG` gepusht (erster Push).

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
- In `LxrResampler` wird pro 64-Frame-Block ein Scratch-`std::array` genutzt (kein Heap im Callback);
  er verarbeitet jetzt 10 Kanäle (Out1/Out2 L/R + 6 dezimierte Mono-Voice-Blöcke aus
  `lxr_direct_block[6][64]`), Direct-Mask (`lxr_set_direct_mask`) blendet die Dry-Stereosumme der
  gerouteten Voices aus, ENTROPIA-Sends bleiben erhalten.
- FX-Mapping: `fxOn` ON = ENTROPIA MOD, OFF = Bypass (der Firmware-FX-Bus wird nicht
  gespeist, weil `p215..p220` auf Stereo 1 normalisiert sind). Die 18 Sends (`sendDelay1..6`,
  `sendRing1..6`, `sendVerb1..6`) sind an die Engine-IDs 0–17 angebunden; die Send-Matrix ist
  interaktiv. Die früheren toten Regler `fxVerbType`, `fxDriveBias`, `fxCompKnee` sind entfernt.
- `morph` wird über `morphKitA/B` (135 eingebettete Presets) auf die Engine-Parameter angewandt
  (nur bei `morphOn` ON und `morph > 0`); `Save Morph to Kit A` (`bakeMorphIntoKitA`) backt den
  Morphstand in Kit A (inkl. Voice-Auswahl), setzt `morph=0` und `morphOn=0` und legt kein neues
  User-Preset an (`PresetManager::saveMorphPreset` bleibt für bestehende Tests). `I feel lucky`
  (`RandomKit.h`) respektiert `morphVoice1..6` und ist nur bei `morphOn` ON aktiv. Copy/Paste
  Voice kopiert die Parameter einer Voicegruppe auf eine Voice gleichen Typs (Drums 1–3
  gemeinsam; Snare/Cymbal/Hihat je eigener Typ), APVTS+Undo.
- Sequencer: Prev/Next fordert das Pattern an (`requestPattern(nr, true)`, Immediate: sofortiger
  Wechsel + Neustart bei Step 0 via `seqSetPatternImmediate`; ebenso `showPattern`,
  `loadProjectPatterns` und State-Restore); Pattern-Undo/Redo ist real
  angebunden (`PatternModel::undo/redo`, C.3) und über Header-Undo/Redo auf Page 2 erreichbar
  (`PatternPage::undoEdit()/redoEdit()`); der 24-Hz-Timer aktualisiert Playhead und
  Pattern-Label auch bei Host-Transportstart ohne UI-PLAY (C.5). Preset-Dropdown, Save/Save As
  und Settings-Rescan sind angebunden; offen nur noch C.7 (Song/PERF/Copy-Clear/Maestro/großer
  Browser, siehe `docs/ROADMAP.md`).

**Aktuelle offene Punkte / nächste Session:** siehe
[`docs/ROADMAP.md`](ROADMAP.md) (Pakete A–E, offene Entscheidungen, empfohlene Reihenfolge).
Seit dem MVP erledigt: Presets/Bibliothek inkl. Import der ELABS-RLX-Kits und Pattern-Sets,
Theme-Persistenz, KLANG-Theme-Update (Dark/Mid-Dark/Cream), Voice-Mixer-Levelmeter statt LEDs,
Voice-Tab-Signal, Hi-Hat-CL/OP-Umschalter inkl. Klick auf die Trennlinie, Idle-Noise-Fix,
Engine-Härtung F1, Paket A (FX-Sends-Matrix + tote Regler), proportionale Editor-Skalierung,
Paket B.1/B.2 (Morph-Seite inkl. Voice-Solo + Copy/Paste Voice), Header-Meter live, MIDI INPUT,
Paket B.6 (Multi-Out + Settings-Persistenz), `I feel lucky` + `Save Morph to Kit A`,
Undo-Gruppierung, kompakter MIDI-Tab-Wash, CLATTER-Credits, Paket C.1–C.6 (Sequencer-Vollausbau
inkl. Pattern-Undo/Redo, volle Lock-Liste, Kit-Follow/Note Lock), p114-Minimum 1,
Copy/Paste-Buttontexte + Tooltip, Preset-Pattern-Mehrfachzuordnung (`getPatternLocationsForPreset`,
SEQ-Button `PRESET PATTERN`), Live-Patternwechsel während laufender Sequenz, Save/Save As
`PresetNameDialog` + Description/Folder/Tooltip, Mehrinstanz-Isolation E.1 (eingebettete
`lxr_engine.dll` pro Instanz, `--multiinstance`), Landing Page `docs/index.html`,
Release 0.2.0-alpha (AEG-/Filter-Grafiken, SCOPE, MIDI Solo, Hi-Hat zweispaltig, Editor
740×776, Tail 8 s/Latenz 1 Sample, globales Kit Follow, State-Mutes/Validierung,
CLAP-Block-Split-Kompensation, Threading-/Preset-Fixes, Performance-Optimierungen,
`--graphs`/`--skipbench`, 23 `run-checks`-Gates, `docs/RELEASE-NOTES-0.2.0-alpha.md`),
danach bis **Release 1.0** (23.12.2026): TR-Patches-Bank + 16 Samples, Factory-Overrides
(`.factory_overrides`, `Reset to Factory`), Sample-Ordner-Gruppierung + 248-Slot-Warnung,
Tastaturbedienung aller Dropdowns/Browser (roter Balken + fetter Text in normaler Farbe),
Preset-/LXR-01-Import, MIDI Output, Factory- und User-Pattern-Sets (`LOAD`/`SAVE`/`COPY`/
`PASTE`, Kit Follow/Note Lock), Multi-Out, Editor-Skalierung, Landing Page, Release-Paket
`SCHLAG-1.0-win64.zip` (`docs/RELEASE-NOTES-1.0.md`), und bis **Release 1.1**
(25.12.2026): Per-Slot-Voice-Engines (Drum/Snare/Cymbal/Hi-Hat, `voiceEngine1..6` +
Alternativ-Rollenparameter, Firmware-Rollentabelle, Engine-Default-Reset, Ziel-Sanitizer,
engine-abhängige UI-Labels/Destinationen/FX-Sends/SEQ-Lanes/LOCK-Menüs/Morph/Mixer/Load Voice,
Preset-/State-Persistenz, Stock-Mapping für eingebettete Kits), Voice-Mixer-Solo (`S`-Buttons,
exklusiv/Shift-Multi, Engine-Fader-basiert, UI-only), 4-Spalten-Layout/Editor 980×624
(735×468..1960×1248, Aspect 980/624), quadratische 1-Bar-Steps / 4-Bar-Steps in voller Zeilenhöhe mit flachen
Flächen + Bevel-Kanten und kompakter Detailzone, SEQ-Highlight unter der Optionszeile,
229 Lock-Ziele inkl. Engine-Rollen-Pseudo-IDs 227/246, Scope-Modi nur fett ohne Unterstreichung,
Popup-Textfarbe/Rec-Dot-Fixes in KLANG `f3ea250`, Morph-Preview-Keyboard-Fix; VST3/CLAP/
Standalone Release-Builds, `docs/RELEASE-NOTES-1.1.md`, Landing Page v1.1 mit aktualisierten
Screenshots und in die Feature-Boxen eingearbeiteten v1.1-Features. Danach **Release 1.1.1**
(28.12.2026): kombinierte titellose Ton-Karte über Spalten 1+2 mit Untertiteln `OSC`/`FM`/`MOD`/
`CLICK` (Drum OSC+FM / MOD+CLICK, Snare OSC+CLICK / MOD, Cymbal+Hi-Hat OSC+MOD / FM+CLICK;
zweite Zeilen ausgerichtet), SCOPE/LFO in unterer Reihe, Hi-Hat-OSC-Untertitel `OSC`, KLANG
UI API 2 (`klang_ui_legacy`, Pin `5cb52f1`), konsistente Pfeil-Cursor und gerahmte
SEQ-Detailbalken; VST3/CLAP/Standalone Release-Builds und `docs/RELEASE-NOTES-1.1.1.md`.

---

## 10. Arbeitsstand 22.12.2026 (Nachtrag nach 0.2.0-alpha)

- **Preset-Import / LXR-01/Catalyst:** Settings `GENERAL` → `IMPORT` (`IMPORT PRESET` /
  `IMPORT FOLDER` / `IMPORT LXR-01`). `PresetManager::importPresetFile` (`.xml`, LXR `.SND`),
  `importFolder` (rekursiv `.xml`/`.SND`/`.PAT`-Projekte) und `importLxr01Folder` (LXR-01
  Standard/Catalyst: `.SND`, eingebettete Kits aus `.ALL`/`.PRF`, `.PAT`/`.ALL`/`.PRF` → PatV03,
  Notes −3 / Prob 0..100 / Locks 1..220, Track-Rotation eingerechnet, Set-Namen
  `LXR-01 Pxxx EXT Kitname`); Pattern-Sets landen unter
  `Documents/SCHLAG/presets/.pattern_sets/<Name>/` (`name.txt`, `NN-.PAT`, `NN-.SND`-Kitmarker),
  Kits als XML im gewählten Preset-Ordner; Re-Import ist idempotent (bekannte Namen/identische
  Kit-Daten/Pattern-Sets werden übersprungen). CLI `SCHLAGRender --import-lxr01 <folder> [subfolder]`.
- **User-Sample-Wellen:** LXR-Oszillator-Werte > 5 (Sample-ROM) sind in SCHLAG nicht verfügbar
  (`Oscillator.c` Sample-Wiedergabe `#if 0`). `makeImportedPresetXmlFromLxrKit` setzt sie beim
  Import auf Sine (0) und schreibt eine Warnung in die Preset-`description` (z. B. `Ogit3`:
  `Drum 1 Osc Wave = 66`, user sample 61). `tools/gen_preset_data.py` wendet dieselbe Regel auf
  ELABS- und Library-Kits an (einziger Treffer `FACTORY/Acid`: p2/p4/p21 → 0); Pattern-Locks
  auf Wellen-Parametern enthalten keine Werte > 5. Test in `--presets`.
- **Pattern-Sets im SEQ:** `Pattern Sets` nur im `LOAD`-Browser (`Factory` = 10 eingebaute Sets, inkl. INIT-Pattern für Init Kit,
  `User Patterns` = importierte/gespeicherte Sets; Set-Namen mit Pattern-Anzahl, kein
  `N patterns`-Untertitel). `LOAD`/`SAVE`: `SAVE` schreibt aktuelle 64 Slots + Kit-Map als
  User-Pattern-Set (`saveUserPatternSet`, gleicher Name überschreibt, leeres Set abgelehnt);
  `COPY`/`PASTE` eines Pattern-Slots über page-lokale `std::optional<PatternBytes>`-Ablage
  (ein Undo-Schritt, `PASTE` bis `COPY` disabled). Pattern-Set-Laden ändert nie das Kit.
- **Kit Follow:** nur noch `SchlagEditorComponent::loadPresetAt` wertet `kitFollow` beim
  Preset-Wählen aus dem Haupt-Preset-Dropdown (sowie Prev/Next/Browser) aus: ON lädt zusätzlich
  das zugeordnete Pattern (ggf. `loadProjectPatterns` + `showPattern(slot)`), OFF lädt nur das Kit.
  Der globale Kit-Follow im Audio-Thread/Processor ist entfernt; `showPattern(slot)` und
  `requestPattern(nr, immediate)` haben keine Kit-Follow-/Suppress-Parameter mehr.
- **MIDI Output:** `midiOut` (Settings-Karte `MIDI`, Default OFF, in `gui-state.json`),
  `producesMidi() == true`, `NEEDS_MIDI_OUTPUT TRUE`; `usb_sendMidi` (`lxr_stubs.c`) pusht
  Noten in die `lxr_midi_out_*`-Queue (`lxr_bridge.c`), Audio-Thread leert sie pro Block in
  `pendingMidiOut` und schreibt sie in den Host-MIDI-Output; Abschalten sendet All Notes Off.
- **UI/Settings/FX/Morph:** Settings-Karten `GENERAL` (THEME, USER FOLDER, IMPORT-Zeile) und
  `OUTPUT ROUTING` 344×232, Karte `MIDI` (linke Spalte INPUT START NOTE/PAD LAYOUT, rechte
  Spalte MIDI OUTPUT) 704×180, klickbarer GitHub-Link in CREDITS; FX-Sends-Matrix zeigt Handles
  auch bei 0, Wert der aktiven Zelle, Doppelklick setzt Default; RING-MOD-Defaults nach
  ENTROPIA (RECT, Freq 38, Return 127, LFO Rate 51, LFO Depth 0); FX-/Morph-Choice-Dropdowns
  sortiert; Morph-Überschrift `Only for selected Voice`, Kartenpositionen leicht angepasst.
- **Doku/Tests:** vollständiges Handbuch `docs/SCHLAG-Manual.md`; `--seqedit` prüft
  Kit-Follow-Gating, LOAD/SAVE/COPY/PASTE und SAVE-Dialog; `--presets` prüft 10 Projekte,
  `saveUserPatternSet` (Roundtrip/Überschreiben/leer), LXR-01-Import/Idempotenz und
  User-Sample-Fallback; `SCHLAGTests` unverändert 5280 Checks; `run-checks.ps1 -SkipBuild` 23/23
  grün; VST3/CLAP/Standalone/Render/Tests/Mockup gebaut und deployt.
- **KLANG-Submodul 9065e5f, schlag_ui & Fokus/A11y (28.12.2026):**
  `external/KLANG` von `5cb52f1` auf `9065e5f` (KLANG v1.7.2) gehoben; Target
  `klang_ui_legacy` -> `schlag_ui` (API 2), `KLANG_VIDEO_THEME`/`KLANG_CUSTOM_FONT`
  aus CMake entfernt, `KLANG_THEME_CUSTOMIZATION=OFF` bleibt (wird von
  `shared/CMakeLists.txt` gelesen). `SchlagEditorComponent` erhielt die
  Tab-Fokus-/A11y-Schicht (2-px-Ring, Pfeil/Enter/Space/Esc, Fokusfallen,
  Custom-Control-Handler, Dialog-Labels); neuer Gate `--audit-interaction`
  (Cursor/Hover, A11y-Labels, Tab-Reihenfolge auf 5 Seiten, Shift+Tab,
  Aktivierung, Fokusfallen) -> `run-checks.ps1` **25 Gates**; `SCHLAGMockup`
  weiter **30/30 pixelgleich**; Version/Audio/Hashes unverändert.

- **Editable User-Texte / Release 1.1.4 (01.01.2027):** `src/ui/SchlagTexts.h`
  (Header-only) liest/schreibt `Documents/SCHLAG/Tooltips.json` und
  `Documents/SCHLAG/Credits.json`; Vorlagen werden beim ersten Bedarf angelegt,
  bestehende Dateien nie ueberschrieben (fehlende Keys bzw. Datei ergaenzt).
  `Tooltips.json` ist standardmaessig komplett leer (kein eingebauter Tooltip,
  kein sichtbarer Fallback); `apply()`/`applyWithProvider()` setzen `tooltipKey`
  und entfernen native Tooltips, `HoverExplanationTipController` fragt den Text
  beim Hover ab (dynamische Provider fuer Pattern-Label, Preset-Pattern-Button
  und Mixer-Fader inkl. `p88`..`p93` der gehoverten Voice). `Credits.json`
  (`heading`, `credits`, `licenseHeading`, `license`) speist die CREDITS-Karte,
  Defaults bleiben Fallback. `RESCAN FOLDER` ruft `reloadUserTexts()` auf
  (Tooltips + Credits + dynamische Anker). Im `SCHLAGRender`-Build
  (`SCHLAG_DISABLE_SAVED_UI_SETTINGS=1`) werden keine User-Dateien gelesen oder
  geschrieben. Standalone: `JUCE_ASIO=1`, `ICON_BIG` (`icons/SCHLAG_icon.svg`),
  `SCHLAG_Standalone` via `EXCLUDE_FROM_ALL` nur auf Anfrage. Release 1.1.4 ist
  gepackt als `SCHLAG-1.1.4-win64.zip` (VST3, CLAP, Standalone); `SCHLAGTests`
  5280 Checks, `run-checks.ps1` 26 Gates, Audio/Hashes unveraendert.

- **Release 1.1.2 (28.12.2026):** ALLY-/Keyboard-Fokus- und
  Accessibility-Schicht sowie `schlag_ui`-Umstellung gepackt als
  `SCHLAG-1.1.2-win64.zip` (VST3, CLAP, Standalone); `run-checks.ps1`
  25 Gates, 30/30 Mockup-Snapshots, Audio/Hashes unveraendert.

- **MIX + VOICE MIXER eine Sektion (28.12.2026):** Die vierte Spalte der
  Voice-Seiten verschmilzt `<VOICE> MIX` und `VOICE MIXER` in einen
  `ToneSectionFrame` mit zwei gemalten Innentiteln; die MIX-Regler bleiben
  oben, die Fader-/Caption-/SOLO-Reihe des Voice Mixers folgt direkt darunter
  (alle sechs Voices/Engines). Keine Audio-/Parameteraenderung; 18
  Voice-Snapshots sowie die drei Landing-Screenshots aktualisiert.

- **AEG vor FILTER (28.12.2026):** In Spalte 3 der Voice-Seiten steht jetzt
  die AEG-Karte oben und FILTER darunter (alle Voices/Engines); die
  Tab-Reihenfolge folgt der visuellen Ordnung. Keine Audioaenderung;
  Voice-Snapshots und Landing-Screenshots aktualisiert.
