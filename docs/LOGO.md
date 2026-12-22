# SCHLAG – Logo-Design und Vektorisierung

Stand: 21.12.2026

Dieses Dokument hält das finale Logo-Design, die Herleitung aus der Vorlage
und die JUCE-Implementierung fest.

## 1. Gestaltung

- **Wortmarke:** `SCHLAG` in Roboto Black, weiß bzw. Theme-Textfarbe.
  Kein Punkt, keine Laufweite-Sperrung, keine Unterstreichung.
- **Explosion / Zackenlinie:** rechts neben dem `G`, oberhalb des `G`
  beginnend und nach rechts unten auslaufend. Die Zackenlinie ist eine
  **einfarbige, gefüllte Kontur** in der Highlight-Farbe Rot.
- **Eine Rotstufe:** Die frühere zweifarbige Variante (Rot + Hellrot) und der
  Drumstick-Unterstrich sind verworfen. Alle Zackenflächen haben exakt dieselbe
  Highlight-Farbe.
- **Kein Cursor, kein Bitmap-Logo:** Das Logo wird vollständig als Vektor in
  JUCE gezeichnet (`juce::Path`), damit es in jeder Größe scharf bleibt.

Referenzvorlage: `preview/logo_vector/Schlag_Logo_Vorlage.png` (261 × 129 px).

## 2. Farben

| Rolle | Theme | Wert | Quelle |
| --- | --- | --- | --- |
| Wortmarke | Dark | `#EEF0F4` | `color::text::primaryWhite` (über `polytheme::accent`) |
| Wortmarke | Mid-Dark | `#F0F3F8` | `midDark::activeText` (über `polytheme::accent`) |
| Wortmarke | Cream/Paper | `#6D6962` | `paper::primaryWhite` (über `polytheme::accent`) |
| Highlight-Rot | Dark / Mid-Dark | `#D93B3B` | `color::accent::red` |
| Highlight-Rot | Cream/Paper | `#C8372D` | `color::accent::red` |

Die Preview-Assets unten nutzen die Dark-Werte: Wortmarke `#EEF0F4`,
Zackenlinie `#D93B3B`, Hintergrund `#16171B`.

## 3. Geometrie

### Koordinatensystem

Alle Pfaddaten liegen in Vorlagen-Koordinaten: `0..261` in X, `0..129` in Y,
Ursprung oben links, Y nach unten. Damit stimmen Koordinaten und Spitzen
direkt mit der Vorlage überein.

### Zackenlinie

- Aus der Vorlage als Alphakontur extrahiert (`alpha >= 0.5`, 8-fach
  hochskaliert) und danach als sauberes **28-Punkt-Polygon** mit
  ausschließlich spitzen Ecken neu aufgebaut: Jede lange Kante behält ihren
  Winkel aus der Kontur, und jede Ecke (äußere Spitze, innere Kerbe, Tal) ist
  der exakte Schnittpunkt ihrer beiden angrenzenden Kanten. Frühere
  Bevel-/Treppen-Zwischenpunkte entfallen.
- Die Außenlinien ganz unten und ganz links (fast senkrecht) laufen gerade bis
  zu ihrer Ecke durch, ohne ihren Winkel zu ändern.
- Die Spitzen sind einzelne scharfe Punkte, u. a.:
  - höchste Spitze oben: `(195.12, 14.82)`
  - linke obere Spitze: `(176.31, 29.94)`
  - rechte obere Spitze: `(228.99, 23.20)`
  - weiteste rechte Spitze: `(242.90, 70.10)`
  - untere rechte Spitze: `(225.06, 88.94)`
  - untere linke Spitze: `(175.12, 48.18)`
- Es gibt **keinen Stroke** und keine zweite Kontur: der Pfad wird direkt mit
  der Highlight-Farbe gefüllt (`fillPath`). Die Strichstärke der Vorlage ist
  dadurch Teil der Kontur (dünne Linie, nicht der frühere breite Umriss).
- Verifikation gegen die Vorlage: IoU der roten Fläche ca. 0,90 bei 1×
  (Abweichung durch Kantenglättung/Resampling der Vorlage sowie die auf
  Schnittpunkte verlängerten Spitzen), Bounding-Box `x 175–243`,
  `y 15–89`.

### Wortmarke

- Roboto Black (Apache 2.0) als Glyphen-Outlines, keine Laufzeitabhängigkeit
  von installierten Fonts.
- Platzierung in Vorlagen-Koordinaten: Pen-Start `x = 19`, Baseline `y = 84`,
  Schriftgröße `44,3 px`, Tracking `+0,25 px`.
- Ink-Bounds: `x ≈ 20.38–190.53`, `y ≈ 52.05–84.43`.

### Gesamte Ink-Bounds

`x = 20.38 … 242.90`, `y = 14.82 … 88.94` (ca. 222,5 × 74,1 px), in
`SchlagLogo::getInkBounds()` hinterlegt.

## 4. JUCE-Implementierung

Dateien: `src/ui/SchlagLogo.h`, `src/ui/SchlagLogo.cpp`.

- `SchlagLogo::createBurstPath()` – 28-Punkt-Polygon der roten Zackenlinie.
- `SchlagLogo::createWordmarkPath()` – Glyphen-Outlines von `SCHLAG`.
- `SchlagLogo::draw(g, wordmarkColour, highlightColour)` – zeichnet beide
  Pfade in Vorlagen-Koordinaten (Zacken zuerst, Wortmarke darüber).
- `SchlagLogo::paint(g, target, wordmarkColour, highlightColour)` – skaliert
  das Logo gleichmäßig und zentriert in einen Zielbereich.

### Header-Einbindung

`SchlagEditorComponent::paint` ersetzt Titel + Drumstick durch:

```cpp
const auto logoInk = SchlagLogo::getInkBounds();
const float logoH = 42.0f;
const float logoW = logoH * logoInk.getWidth() / logoInk.getHeight();
SchlagLogo::paint (g, Rectangle<float> (18.0f, 2.0f, logoW, logoH),
                   polytheme::accent, color::accent::red);
```

- Logo-Ink-Box: `x = 18`, `y = 2`, Höhe `42 px`, Breite ca. `127 px`.
- Untertitel `LXR inspired Drum Synthesizer`: `y = 46`, Höhe `12 px`.
- Klick auf Logo/Untertitel (`x < 160`, `y < headerHeight`) wechselt weiterhin
  das Theme.
- Farben kommen aus dem Theme, dadurch funktioniert das Logo in Dark,
  Mid-Dark und Cream ohne eigene Varianten.

## 5. Assets und Generierung

Ordner: `preview/logo_vector/`

| Datei | Inhalt |
| --- | --- |
| `Schlag_Logo_Vorlage.png` | Vom Nutzer gelieferte Vorlage (261 × 129) |
| `SCHLAG_burst_vector.svg` | Nur die rote Zackenlinie, transparenter Grund |
| `SCHLAG_logo_vector.svg` | Gesamtes Logo, transparenter Grund |
| `SCHLAG_logo_vector_dark.svg` | Gesamtes Logo auf `#16171B` |
| `SCHLAG_logo_vector.png` | JUCE-Render 4× (1044 × 516) |
| `SCHLAG_logo_vector_261.png` | JUCE-Render 1× (261 × 129) |
| `generate_vector_logo.py` | Erzeugt die drei SVGs aus den Pfaddaten |

Die Pfaddaten in `generate_vector_logo.py` und `SchlagLogo.cpp` sind identisch
und jeweils kommentiert.

PNG-Previews werden mit dem echten JUCE-Vektorpfad erzeugt:

```powershell
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --logo preview\logo_vector\SCHLAG_logo_vector.png 4
.\build\SCHLAGRender_artefacts\Release\SCHLAGRender.exe --logo preview\logo_vector\SCHLAG_logo_vector_261.png 1
```

## 6. Verifikation

- `SCHLAGRender --logo` rendert das Logo direkt über `SchlagLogo::draw`;
  `SCHLAG_logo_vector.png` (4×) und `SCHLAG_logo_vector_261.png` (1×) wurden
  mit der 28-Punkt-Kontur neu erzeugt.
- Builds erfolgreich: `SCHLAGRender` und `SCHLAG_VST3` (Release, echtes
  CMake-Target); `SCHLAG_VST3` deployt dabei nach
  `Documents/OpenCode/VST3/SCHLAG.vst3`.
- `SCHLAGRender --state`, `--hihat` OK; `SCHLAGTests`: 5247 Checks OK
  (Stand der vorherigen Logo-Änderung).
- Die 30 Mockup-Referenzbilder in `preview/mockup_*.png` wurden für diese
  Zackenlinien-Anpassung nicht neu erzeugt (Snapshot-Policy, siehe
  `docs/HANDOFF.md`); sie zeigen im Header noch die vorherige 40-Punkt-Kontur.

## 7. Verworfene Ansätze

- Zweifarbige Zackenlinie (Rot + Hellrot) aus der ersten Vorlage.
- Breiter gefüllter Umriss über die komplette alte Rotfläche (zu dick).
- Drumstick-Unterstrich unter der Wortmarke.
- Bitmap-/PNG-Einbettung im Plugin.
- Laufzeitabhängigkeit von einem installierten Roboto-Black-Font.

Die früheren Explorationsvarianten bleiben in
`preview/logo_explosion_variants/` als Designhistorie liegen.
