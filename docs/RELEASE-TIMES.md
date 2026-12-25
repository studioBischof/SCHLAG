# SCHLAG / KLANG – Release- und Check-Zeiten

Stand: 25.12.2026

Gemessene Laufzeiten für die Release-/Verifikationspipelines. GitHub-Actions-Zeiten
sind Cold-Builds auf `windows-latest` ohne Build-Cache; lokale Zeiten sind mit
vorhandenem Build-Verzeichnis gemessen.

## SCHLAG

### GitHub Actions `release-checks` (Release `v0.2.0-alpha`)

| Lauf | Commit | Ergebnis | Dauer |
|---|---|---|---:|
| `51088944752` (UI-Graphen, Scope, MIDI Solo, Audit-Fixes) | `0971d5f` | erfolgreich | **17m 16s** (Job `pinned-checks`) |

Lokal mit vorhandenem Build: `pwsh tools/run-checks.ps1` (24 Gates inkl.
5280 Unit-Checks und Audio-Safety) ca. **90-110 s** (v1.1: 110,2 s).

### GitHub Actions `release-checks` (Release `v0.1.0-alpha`)

| Lauf | Commit | Ergebnis | Dauer |
|---|---|---|---:|
| `51025085612` (aktueller Stand: Logo + Audio-Safety + `run-checks.ps1`) | `38a66c7` | erfolgreich | **19m 08s** (Job; Workflow 19m 11s) |
| `51017324659` (vorheriger erfolgreicher Lauf) | `f2de362` | erfolgreich | **19m 22s** |

Aufschlüsselung des Laufs `51025085612`:

| Schritt | Dauer |
|---|---:|
| Set up job | 1 s |
| Checkout inkl. KLANG-Submodul | 19 s |
| Pinned KLANG Commit melden | <1 s |
| Zig 0.17.1 installieren | 205 s (3m 25s) |
| CMake Configure (pinned KLANG) | 137 s (2m 17s) |
| Build VST3 + SCHLAGTests + SCHLAGRender | 400 s (6m 40s) |
| Checks (`SCHLAGTests` + `tools/run-checks.ps1`: 22 Gates inkl. Audio-Safety) | 82 s (1m 22s) |
| CMake Configure + Build CLAP (separates Build-Verzeichnis) | 300 s (5m 00s) |
| Post-Checkout | 3 s |

**Einkalkulieren für einen SCHLAG-Release:** ca. **17–20 Minuten** für den
GitHub-Release-Check (Cold Build) plus wenige Sekunden bis ~1 Minute für
Paketierung/Upload.

Lokal mit vorhandenem Build:

- `pwsh tools/run-checks.ps1` (24 Gates inkl. 5280 Unit-Checks und Audio-Safety):
  ca. **90-110 s**
- `pwsh tools/run-checks.ps1 -SkipBuild -SafetyOnly`: ca. **1 s**
- `SCHLAGRender --check-audio-safety quick` (6 Fälle): ca. **1 s**

## KLANG

Lokal mit vorhandenem Build (Pre-Push-/Entwickler-Gate):

- `pwsh tools/run-checks.ps1`: ca. **29–30 s**
  - 37 Gate-Checks
  - Nulltest 11/11
  - Benchmark 14/14
  - Audio-Safety-Matrix

GitHub Actions `checks`:

- Historisch gibt es aktuell keinen erfolgreichen GitHub-Lauf; die vorhandenen
  Läufe brechen nach **13–22 s** bereits beim Configure ab, weil der Workflow
  noch `-G "Visual Studio 17 2022"` fest vorgibt und der Runner diesen
  Generator nicht mehr findet.
- Nach Umstellung auf automatische Generator-Erkennung (wie bei SCHLAG) ist mit
  einem deutlich kürzeren Lauf als bei SCHLAG zu rechnen, weil der
  KLANG-Workflow nur `KLANGRender` baut (kein VST3/CLAP-Build). Eine belastbare
  Zahl dafür liegt erst nach einem erfolgreichen Lauf vor.
