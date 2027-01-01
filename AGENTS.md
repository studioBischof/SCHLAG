# SCHLAG — Agenten-Regeln

Gilt für alle Agenten, die in diesem Repository arbeiten.

## Tooltip- und Textänderungen (kein Build)

- **Tooltip-Stil:** Titelbegriffe nicht in der Erklärung wiederholen. Wörter,
  die bereits im Control-/Eintrags-Titel stehen (z. B. `LFO 1 Half`,
  `Amp Atk`, `Filter/Cutoff`), im Tooltip-Satz nicht erneut nennen; nur den
  Effekt/Charakter in einem Satz beschreiben (Beispiel: Titel `LFO 1 Half` →
  „Runs at the slower rate with the same waveform and fades.“). Das gilt für
  alle neu generierten Tooltips und Textvorschläge.
- Reine Wortlaut- und Tooltip-Änderungen ausschließlich in den Textdateien
  im SCHLAG-User-Ordner vornehmen:
  - Windows: `C:\Users\<Benutzer>\Documents\SCHLAG\`
  - Tooltips: `Documents/SCHLAG/Tooltips.json`
  - Credits/Lizenztexte (Settings): `Documents/SCHLAG/Credits.json`
- Beide Dateien werden beim ersten Start (bzw. beim ersten Öffnen des
  Plugin-Fensters) automatisch als Vorlage erzeugt, sofern sie fehlen.
  Bestehende User-Dateien werden **nie überschrieben**:
  - `Tooltips.json`: **standardmäßig leer** — alle Keys sind mit `""`
    angelegt, es gibt **keine eingebauten Tooltip-Texte und keinen
    sichtbaren Fallback**. Ein Tooltip erscheint erst, wenn der User für den
    Key einen nicht-leeren Text einträgt; leere oder fehlende Keys bedeuten
    „kein Tooltip". Fehlende Keys werden in der Vorlage ergänzt; vorhandene
    Werte bleiben unverändert. Keys, die mit `_` beginnen, sind reine Doku und
    werden ignoriert. Platzhalter: `patternLabel` (`{active}`),
    `patternLabelPending` (`{active}`, `{pending}`), `presetPatternInfo`
    (`{project}`, `{slot}`, `{count}`). Die Keys sind entweder APVTS-
    Parameter-IDs (`pN`, `masterVolume`, `fxDelayTime`, `fxVerbSize`,
    `fxRingFreq`, `fxDriveAmount`, `fxCompRatio`, `fxFilter`, `sendDelay1`
    usw.) oder manuelle Schlüssel für Buttons/Optionen (`copyVoice`,
    `mixerSolo`, `sendMatrix`, `themeDark`, `luckyDice`, `seqPrev`, ...);
    die vollständige Liste steht in der Vorlage bzw. in
    `src/ui/SchlagTexts.h` (`knownKeys()`).
  - `Credits.json`: wird nur angelegt, wenn die Datei fehlt
    (`heading`, `credits`, `licenseHeading`, `license`).
  - Vorlagen-Erzeugung, Key-Liste und Text-Laden stehen in
    `src/ui/SchlagTexts.h`. Die Defaults im Code bleiben leer, bis Texte
    bewusst eingepflegt werden.
  - Native JUCE-`setTooltip`-Strings sind für alle gebundenen Controls
    geleert; die sichtbaren Hover-Tooltips kommen allein aus
    `HoverExplanationTipController` (liest `Tooltips.json` zur Laufzeit).
- Für reine Text-/Tooltip-Änderungen **keinen CMake-Build, kein Deploy und
  keinen `tools/run-checks.ps1`-Lauf** anstoßen — auch nicht „zur Kontrolle".
- Keine Texte in C++-Defaults/Fallbacks nachziehen, solange ohnehin kein
  Code-Build ansteht. Eingebettete Defaults (derzeit bewusst leer) und ggf.
  neue Keys werden erst beim nächsten Release oder bei einem aus anderen
  Gründen notwendigen Build übernommen. Den User-Ordner nicht automatisch in
  den Code/Repo-Stand spiegeln.
- **Reload ohne Build:** Settings-Seite → `USER FOLDER` → **RESCAN FOLDER**
  (lädt `Tooltips.json` und `Credits.json` neu und wendet die Texte sofort an;
  lädt zusätzlich Presets/Samples-Listen neu). Alternativ das Plugin-Fenster
  schließen und neu öffnen. `OPEN FOLDER` öffnet `Documents/SCHLAG/`.
- Ein Build/Check ist nur nötig, wenn sich das Code-Verhalten ändert (neue
  Tooltip-Logik, neue UI-Controls, Layout/Schema/Parameter). Danach die
  Textdateien wie gewohnt mitpflegen.

## Verifikations-Pipeline

- Vor Abschluss von Code-/DSP-/UI-Änderungen: `pwsh tools/run-checks.ps1`
  laufen lassen (baut `SCHLAGTests` und `SCHLAGRender`, führt Unit-Tests,
  Render-/Interaktions-Gates, Audio-Safety und Smoke-/Seq-Renders aus).
- Lokaler Plugin-Build (nur wenn ein Code-Build nötig ist):
  `cmake --build build --config Release --target SCHLAG_VST3`.
  `SCHLAG_Standalone` nur auf ausdrücklichen Hinweis bauen.
- `SCHLAGRender` wird mit `SCHLAG_DISABLE_SAVED_UI_SETTINGS=1` gebaut und
  liest/schreibt keine User-Dateien; Checks bleiben dadurch unabhängig von
  lokalen `Documents/SCHLAG/`-Inhalten.

## Projekt

- `external/KLANG` ist ein gepinntes Submodule und wird nicht angefasst.
- Keine Commits oder Pushes ohne ausdrückliche Freigabe.
- Fremde, nicht committete Änderungen nie überschreiben; im Zweifel
  nachfragen.
