# SCHLAG — Firmware-Mods & Open-Source-Drum-Ideen (Recherche)

Stand: 20.12.2026
Zweck: Sammlung interessanter Features aus LXR-02-/LXR-Firmware-Mods und
verwandten Open-Source-Drum-Projekten als Ideen- und Priorisierungsquelle für
Phase 2 und danach. Keine verbindliche Spec; Verbindlichkeit entsteht erst durch
Eintrag in `docs/ARCHITECTURE.md` / `docs/HANDOFF.md`.

Hintergrund: Erica Synths hat die LXR-02-Firmware im Oktober 2026 unter
GPL-3.0-only veröffentlicht; seitdem gibt es eine schnell wachsende Fork-Szene.
Viele Ideen sind hardware-gebunden (SD-Projektformat, Bootloader, Encoder,
CPU-Meter) und für ein Plugin nicht relevant — die folgenden Punkte sind nach
Plugin-Nutzen gefiltert.

---

## 1. LXR-02- / LXR-Firmware-Mods

### 1.1 Gefundene Projekte

| Projekt | Stand/Thema | Für SCHLAG relevant |
|---|---|---|
| [erica-synths/lxr-desktop-app](https://github.com/erica-synths/lxr-desktop-app) | Offizielle Firmware (GPL-3.0), Ursprung unseres `engine/` | Upstream-Quelle; Bugfix-Vergleich |
| [tunefish777/openelixir-02](https://github.com/tunefish777/openelixir-02) | v1.4: Voice-Engines frei zuordenbar, Step-Arp, Song + REP, DJ-Filter, globale LFOs, Limiter, Bugfixes | hoch |
| [oikoaudio/tack](https://github.com/oikoaudio/tack) | LXR-02-Engine als CLAP/VST3/AU + FM-1-Firmware; Multi-Out, Single-Voice-Plugins, Reverb, Delay-Sync, viele Bugfixes | sehr hoch (Schwesterprojekt) |
| [G3nzalo/analogmodels-firmware](https://github.com/G3nzalo/analogmodels-firmware) | v0.5: 25 TR-808/909-Modelle, 13 modale Akustik-Instrumente, 8 Locks/Step, Per-Voice-FX, Slendro/Pelog | hoch |
| [MalgAmoe/LXR02-QEONDA](https://github.com/MalgAmoe/LXR02-QEONDA) | 0.2: Single-File-Projekt, Momentary Mute, Loops, Rotation, Master-Filter/Kompressor, Change-All | mittel–hoch |
| [z0th-mm0g/HY-lxr02-mod](https://github.com/z0th-mm0g/HY-lxr02-mod) | Beat Repeat (`rpt`), Bitcrusher (`bit`), Humanize (`hum`), CPU-Meter | hoch (Performance-FX) |
| [brendanclarke/LXR02Open](https://github.com/brendanclarke/LXR02Open) | Port des Sonic-Potions-LXR 0.37: Sample-Loader (120 Samples), Oszillator-Interpolation | mittel |
| [brendanclarke/Helicase](https://github.com/brendanclarke/Helicase) | Bare-Metal-Neufassung: Scenes, Effekt-Sequencer, neue Engines (Alkaline/Colloid/Tetrakt), Wavetables, Run-Modi | experimentell, Ideenquelle |
| [sunskiefer/LXR02XXL](https://github.com/sunskiefer/LXR02XXL) | LXR-Engine als MPC-Plugin | gering |
| [clickysteve/clatter](https://github.com/clickysteve/clatter) | Web-Drum-Workstation (LXR-Engine in WASM), generative Rhythm/Sound-Features | Ideenquelle (Generatoren) |
| [dmajka/elixir](https://github.com/dmajka/elixir) | FM-1-Firmware, LXR-Port + Plaits/Rings/Granular/Conditions/Generatoren | hoch (siehe §2) |
| [brendanclarke/LXR](https://github.com/brendanclarke/LXR) (Catalyst), [rudeog/LXR](https://github.com/rudeog/LXR), [smaolab/LXR-OWL](https://github.com/smaolab/LXR-OWL) | Original-LXR-Mods: Morph-Target-Kurzwahl, Rotation, Pattern-Presets, Randomizer, Loop/Divide, FX | mittel |

### 1.2 Kleine, direkt in Phase 2 einbaubare Features

- **Engine-Bugfixes übernehmen** (Tack / OpenElixir / AnalogModels): >30 Bugs
  aus der Firmware-Review (erica-synths/lxr-desktop-app#3), u. a.
  Delay-Pingpong-Bufferüberlauf, Wavetable-Interpolations-Off-by-one,
  Distortion-Tabellen-Überlauf, Reverb-Leck/DC, TiltEq-DC bei Mitte,
  Sequencer-Länge 0, clockSync-Division durch 0, MIDI-CC-Kitload-Überlauf.
  **Umgesetzt 21.12.2026 (F1):** u. a. TiltEq-DC-Clamp, `clockSync`-Division
  durch 0, Decay-EG-NaN bei Slope 127, Snare-/Compressor-Sättigung,
  Ringmod-Mono-Fix, MIDI-CC-Array `[0x100]` + Bounds-Guards, NRPN-Guard,
  Euklid-Guards/Länge 16. Bereits vorher gepatcht: Delay-Pingpong,
  Distortion-Tabelle, Wavetable-Guard, Reverb eigener Buffer.
  Offen bleiben F2-Themen (`USE_REVERB` noch 0, Delay-Sync/Pingpong im Sync)
  sowie weitere Review-Fixes (z. B. MIDI-Thru/Realtime, UI-Pfade).
- **Reverb aus der Firmware aktivieren** (Tack): Code ist vorhanden, nur
  `USE_REVERB 0` kompiliert ihn heraus; im Plugin ist CPU unkritisch.
  Füllt eine Lücke auf der FX-Seite nahezu kostenlos.
- **Delay-Sync/Ping-Pong im Sync** (Tack): 10 Bruchteile 1/32–1/2, folgt Tempo;
  plus Dry/Wet als Modulationsziel (Target 229).
- **Limiter / 32-Bit-Summe pro Ausgang**, abschaltbar für exakten „stock mix“
  (OpenElixir, Tack).
- **Bis zu 8 Parameter-Locks pro Step** statt 2, inkl. 192 Extra-Locks pro
  Pattern, rückwärtskompatibel angehängt (AnalogModels); plus **Waveform als
  Step-Lock** (anderes Instrument pro Step). Vor breiter Format-Veröffentlichung
  in `PatternModel`/PatV03-Erweiterung einplanen.
- **Per-Voice-FX** (AnalogModels: Kompressor, Tube, Wavefolder, Clipper,
  Ringmod mit Amount/Tone/Freq + Send zum Bus) — Upgrade gegenüber geteiltem
  FX-Bus.
- **Master-Chain:** DJ-Filter (LP links / HP rechts vom Center, Resonance),
  Master-HP/LP und Bus-Kompressor mit Auto-Makeup (OpenElixir, QEONDA,
  Helicase).
- **Performance-FX:** Beat Repeat (tempo-synchron, fwd/rev/rnd, Länge
  1/4–1/128, Probability, Pitch pro Wiederholung, shrinks) und Bitcrusher
  (Bits/Downsample/Jitter/Vol) aus HY-mod; Humanize (Vel ±31).
- **Sequencer-Ergänzungen:** Song-Modus mit **REP x01–x32**, Step-Arp-Akkorde
  (OpenElixir); Momentary Pattern Mute, 2/4/6/8-Step-Loops bei weiterlaufendem
  Playhead, Track-Rotation inkl. Locks (QEONDA / LXR-OWL / rudeog); Autofill
  (Bribeluge).
- **Engine-Zuordnung pro Slot:** Jede der 6 Stimmen darf jede Engine
  (Drum/Snare/Cymbal/Hat) nutzen (OpenElixir).
- **Workflow:** Shift+Knob = gröbere Schritte; Shift+Knob ändert denselben
  Parameter über alle Voicestimmen (QEONDA); Morph-Zielwert per SHIFT direkt
  editieren (Catalyst); Voice-Preview bei Stop; SHIFT als Latch; Notennamen
  60 = C4; Morph-/Filter-Reset per Shift+Reload (QEONDA).

### 1.3 Mittelfristig / größere Sound-Erweiterungen

- **AnalogModels v0.5:** 25 TR-808/909-Instrumente (BD8/9, SD8/9, Toms,
  Congas, Clap, Hats, Cymbals, Rim, Clave, Cowbell, Maracas) und 13 modale
  Akustik-Instrumente (Gamelan: Saron, Gender, Bonang, Gong Ageng; Djembe,
  Congas, Odaiko/Nagado/Shime-Daiko, Rim) — synthetisiert, kein Sample-ROM.
  Dazu Slendro/Pelog-Mikrotonalität pro Voice.
- **Sample-/Wavetable-Schicht:** LXR02Open (120 WAVs, 44,1 kHz/16 Bit,
  1-Shot/Loop), Transient/Click als Sample und Wavetable-Oszillator
  (Helicase); Oszillator-Run-Modi Reset/Free-run/Crossfade und
  Interpolation gegen Retrigger-Klicks.
- **Neue Engines (Helicase):** Alkaline (Transistor-Ladder-Bassline,
  Slide/Accent), Colloid (Stereo-Detuned-Stack, Dual-Filter, Scanning-
  Wavetable), Tetrakt (4-Sample-Player), CrumpBit u. a. — Blaupause/Labor.
- **Morph erweitern:** Morph für Effekte/Instrumente, Scene-Ketten (Helicase).

### 1.4 Für ein Plugin nicht relevant

SD-/Projektformate, Bootloader-Updater, CPU-Meter, Screensaver, Hardware-
Encoder/Pot-Logik, Fader-Log-Kurve, USB-Audio-Tricks der Hardware.

---

## 2. Open-Source-Drum-Projekte (mittel-/langfristig)

| Projekt | Lizenz | Warum interessant |
|---|---|---|
| [oikoaudio/tack](https://github.com/oikoaudio/tack) | GPL-3.0 (+ Sonic-Potions-Altlast) | Direktes Schwesterprojekt: LXR-Engine als CLAP/VST3/AU, **7 Stereo-Outs** (Main + 3 Drums + Snare + Cymbal + Hi-Hat) und **Single-Voice-Plugins** — Referenz für Multi-Out und evtl. Einzel-Voice-Varianten; .SND-Kit-Browser; Bugfix-Liste. |
| [dmajka/elixir](https://github.com/dmajka/elixir) (FM-1) | GPL-3.0 | Feature-Füllhorn: Plaits-/Rings-Engines, Granular, 18 Filter, 9 Waveshaper, Trig-Conditions (A:B, FILL, PRE, NEI, 1ST), Ratchets 2–8 (Flat/Down/Up), Euclid/Grids/Turing/Cellular-Generatoren, Groove-Templates, „Spells“-Randomizer mit Undo, 85 LXR-Factory-Kits. Ideenquelle für Sequencer-Vollausbau. |
| [SynthstromAudible/DelugeFirmware](https://github.com/SynthstromAudible/DelugeFirmware) + [thisisbribery/DelugeFirmware](https://github.com/thisisbribery/DelugeFirmware) (Bribeluge) | GPL-3.0 | Offene Groovebox-Community; Bribeluge mit Drum-Engines (TRIBE 808/909, Cycles, LXR-Voices, GIN, ULTRAKIK, DXIA), Autofill, Kit-Browsing — Song/Arranger-/Performance-UX. |
| [pichenettes/eurorack](https://github.com/pichenettes/eurorack) (Mutable Instruments) | STM32: MIT, AVR: GPL-3.0, Hardware CC-BY-SA | **Grids** (Drum-Pattern-Generator), **Peaks** (808/909-Voices), **Plaits/Braids** (Oszillator-Engines), **Rings/Elements** (Modal), **Marbles** (Random), **Stages** (Hüllkurven/LFO), **Streams** (Kompressor). Namen „Plaits/Rings/Mutable Instruments“ nicht als Produktnamen nutzen; Lizenztexte beilegen. |
| [surge-synthesizer/stochas](https://github.com/surge-synthesizer/stochas) | GPL-3.0 | Probabilistischer Step-Sequencer als JUCE-Plugin: Chance, Conditions/Chaining, Layer mit eigener Taktsignatur/Tempo/Step-Zahl (Polyrhythmik), Humanize, Pattern-Bank. Referenz für UX/Zustandsmodell der Pattern-Erweiterungen. |
| [quamplex/geonkick](https://github.com/quamplex/geonkick) | GPL-3.0 | Percussion-Synth (3 Layer, 3 Oszillatoren + Noise + Sample, FM, Hüllkurven, Distortion-Typen, 16 Stereo-Outs, JSON-Kits/SFZ-Export) — Referenz für Layering, Multi-Out-Routing, Kit-Format. |
| Polyend Tracker CE, Sonicware Enaga/STRATA, FM-1-Ökosystem (Hortator, Felucca, playloop-fm …) | meist GPL-3.0/MIT | Langfristige Ideensteine (Tracker-, Groovebox-Workflows, kleine effiziente Engines). Übersicht: [Lapin/awesome-music-gear-firmware](https://github.com/Lapin/awesome-music-gear-firmware). |

**Empfohlene Reihenfolge:**
1. **Tack** als engsten Begleiter: Bugfixes, Reverb, Delay-Sync,
   Multi-Out-Blaupause.
2. **Elixir** als Feature-Katalog für den Sequencer-Vollausbau auswerten
   (Conditions, Ratchets, Generatoren, Spells) — schrittweise statt 1:1.
3. **Grids/Peaks** (MIT) für Pattern-Generator/klassische Drum-Voices;
   **AnalogModels**-Modelle für 808/909/Modal-Synthese.
4. **Stochas/geonkick** als UX-/Architekturreferenz für probabilistisches
   Sequencing und Multi-Out-Kits.

---

## 3. Lizenzhinweise

- SCHLAG ist durch die Engine bereits **GPL-3.0-only** inkl. der
  Sonic-Potions-Zusatzbedingungen. Code aus Tack/OpenElixir/Elixir (GPL-3.0)
  ist kompatibel, solange `NOTICE`/Credits/„modified“-Kennzeichnung stimmen;
  die Sonic-Potions-Beschränkung (kein Verkauf/kommerzielle Nutzung) bleibt
  der offene Punkt aus `ARCHITECTURE.md` §6.
- Mutable-Instruments-Code: STM32-Teile **MIT** (mit Attribution), AVR-Teile
  GPL-3.0, Hardware CC-BY-SA; Markennamen und Modulnamen nicht für eigene
  Produkte verwenden.
- Bei Übernahme fremder Engine-/DSP-Teile gilt die GPL-Weitergabe (kompletter
  Quellcode), wie bereits im Repo dokumentiert.

---

## 4. Vorschlag: Pakete für die Phase-2-Planung

| Paket | Inhalt | Aufwand |
|---|---|---|
| **F1 — Engine-Härtung** *(umgesetzt 21.12.2026)* | Diff unser `engine/` gegen Tack/OpenElixir/AnalogModels; Bugfixes und Speed-Ups übernehmen; Tests (`SCHLAGRender --engine/--smoke/--seq/--idle`, `SCHLAGTests`) als Gate | klein–mittel |
| **F2 — FX-/Mix-Basis** | Reverb aktivieren (`USE_REVERB`), Delay-Sync/Ping-Pong, Limiter/32-Bit-Summe, Per-Voice-FX, Master-DJ-Filter/HP/LP/Kompressor | mittel |
| **F3 — Pattern- & Locks-Modell** | 8 Locks/Step + Extralocks (PatV03-Erweiterung), Waveform-Lock pro Step, Song + REP, Loops, Rotation, Momentary Mute, Trig-Conditions/Ratchets (Elixir-Stil) | mittel–groß |
| **F4 — Performance-FX & Workflow** | Beat Repeat, Bitcrusher, Humanize, Autofill; Shift+Knob (coarse/change-all), Morph-Target direkt, Voice-Preview, Notennamen | klein–mittel |
| **F5 — Neue Klangwelten** | 808/909-Modelle + modale Akustik-Instrumente (AnalogModels-Ideen), bei Bedarf MI-Engines (Peaks/Grids zuerst) | groß |
| **F6 — Sample/Wavetable** | Sample-Oszillator/Loader, Transient als Sample, Wavetable/Interpolation, Run-Modi | groß |
| **F7 — Engine-Zuordnung & Struktur** | Engine pro Slot frei wählbar; evtl. Single-Voice-/Multi-Out-Varianten nach Tack-Vorbild | mittel–groß |

---

## 5. Quellen (Kurzliste)

- Firmware-Mods: openelixir-02, tack, analogmodels-firmware, LXR02-QEONDA,
  HY-lxr02-mod, LXR02Open, Helicase, LXR02XXL, clatter, elixir, LXR (Catalyst),
  rudeog/LXR, LXR-OWL.
- Sammlung: `Lapin/awesome-music-gear-firmware` (Abschnitt Erica Synths ›
  LXR-02, M-VAVE › FM-1, Synthstrom, Mutable Instruments).
- Firmware-Review: `erica-synths/lxr-desktop-app` Issue #3 (jhw) — Quelle der
  meisten Bugfixes in Tack/OpenElixir/AnalogModels.
