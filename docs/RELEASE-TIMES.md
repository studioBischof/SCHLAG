# SCHLAG / KLANG - Release- und Check-Zeiten

Stand: 01.01.2027

Gemessene Laufzeiten für die Release-/Verifikationspipelines. GitHub-Actions-Zeiten
sind Cold-Builds auf `windows-latest` (leerer Runner, kein Build-Verzeichnis-Cache;
nur die Zig-Toolchain ist bei SCHLAG gecacht). Lokale Zeiten sind mit vorhandenem
Build-Verzeichnis gemessen.

Die GitHub-Workflows (`SCHLAG: release-checks`, `KLANG: checks`) hängen an
`release: published` bzw. `workflow_dispatch` und laufen **nach** der
Veröffentlichung: Sie verzögern kein Release, liefern aber einen nachträglichen
Clean-Room-Vollcheck des Tag-Commits inklusive der Plugin-Formate (VST3 + CLAP)
und der Headless-Checks.

## SCHLAG

### GitHub Actions `release-checks` (aktuelles Schema)

| Lauf | Stand | Gebaut | Ergebnis | Dauer |
|---|---|---|---|---:|
| `53127264826` | `cc9664e` (main, 01.01.2027) | `SCHLAG_VST3`, `SCHLAG_CLAP`, `SCHLAGTests`, `SCHLAGRender` + 26 Gates | erfolgreich | **12m 59s** |
| `53126691971` | `2a23f7a` (ohne Plugin-Formate) | `SCHLAGTests`, `SCHLAGRender` + 26 Gates | erfolgreich | **6m 31s** |
| `53072686764` | `2df0287` (ein Build-Ordner, Zig-Cache-Miss) | VST3, CLAP, Tests, Render + 26 Gates | erfolgreich | 13m 08s |
| `53072112629` | Tag `v1.1.4` (`707e710`, alter zwei-Build-Workflow) | VST3, Tests, Render; CLAP separat | erfolgreich | 15m 32s |

Aufschlüsselung des Laufs `53127264826` (VST3 + CLAP in einem Build-Ordner,
`-DSCHLAG_CLAP=ON`, Zig-Cache-Treffer):

| Schritt | Dauer |
|---|---:|
| Checkout inkl. KLANG-Submodul | 18 s |
| Pinned KLANG Commit melden | <1 s |
| Cache Zig 0.17.1 (Treffer, Install übersprungen) | 8 s |
| Resolve Zig path | 1 s |
| CMake Configure (pinned KLANG, VST3 + CLAP) | 132 s (2m 12s) |
| Build VST3 + CLAP + Tests + Render | 512 s (8m 32s) |
| Checks (`SCHLAGTests` 5280 + `tools/run-checks.ps1` 26 Gates) | 98 s (1m 38s) |
| Post/Cleanup | 5 s |

Einkalkulieren für einen SCHLAG-Release: **ca. 13 min** GitHub-Vollcheck
(inkl. VST3 + CLAP, Clean Room); ohne Plugin-Formate ca. 6,5 min.

Lokal mit vorhandenem Build:

- `pwsh tools/run-checks.ps1` (26 Gates inkl. 5280 Unit-Checks und Audio-Safety):
  ca. **100 s** (gemessen 103,2 s)
- `pwsh tools/run-checks.ps1 -SkipBuild -SafetyOnly`: ca. **1 s**
- `SCHLAGRender --check-audio-safety quick`: ca. **1 s**
- `schlag mcp check` (`--check-mcp`): 1 Gate in `run-checks.ps1`

Ältere Läufe (historisch): `51088944752` (v0.2.0-alpha, 17m 16s),
`51025085612` (v0.1.0-alpha, 19m 08s), davor `51017324659` (19m 22s) – jeweils
noch mit Zig-Download (3m 25s) und getrenntem CLAP-Build (5m 00s).

## KLANG

Lokal mit vorhandenem Build (Pre-Push-/Entwickler-Gate):

- `pwsh tools/run-checks.ps1`: ca. **38 s**
  - `run-checks: pass=40 fail=0 known-fail=0 nulltest=11/11 bench=14/14`
  - inkl. Audio-Safety-Matrix

### GitHub Actions `checks` (aktuelles Schema)

| Lauf | Stand | Gebaut | Ergebnis | Dauer |
|---|---|---|---|---:|
| `53127350436` | `2327346` (main, 01.01.2027) | `KLANGRender`, `KLANG_VST3`, `KLANG_CLAP` + 40 Gates | erfolgreich | **13m 53s** |
| `53126775861` | `090b258` (ohne Plugin-Formate) | `KLANGRender` + 40 Gates | erfolgreich | **5m 53s** |
| `53076275378` | `0b742d2` (erstmals mit VST3 + CLAP) | `KLANGRender`, `KLANG_VST3`, `KLANG_CLAP` + 40 Gates | erfolgreich | 10m 52s |
| `53074762425` | `1fe240a` (erstmals nach Generator-Fix, ohne Plugin-Formate) | `KLANGRender` + 40 Gates | erfolgreich | 6m 35s |

Aufschlüsselung des Laufs `53127350436`:

| Schritt | Dauer |
|---|---:|
| Checkout | 12 s |
| Configure (VST3/Render) | 112 s (1m 52s) |
| Build `KLANGRender` + `KLANG_VST3` | 381 s (6m 21s) |
| Checks (`tools/run-checks.ps1 -SkipBuild`, 40 Gates) | 27 s |
| Configure CLAP-Release-Build (`-DKLANG_CLAP_PROTOTYPE=ON`) | 100 s (1m 40s) |
| Build `KLANG_CLAP` | 192 s (3m 12s) |
| Post/Cleanup | 2 s |

Einkalkulieren für einen KLANG-Release: **ca. 14 min** GitHub-Vollcheck
(inkl. VST3 + CLAP, Clean Room); ohne Plugin-Formate ca. 6 min.

### Historischer Hinweis

Bis 1.7.4 brachen alle KLANG-Läufe nach 13–22 s im Configure ab, weil der
Workflow `-G "Visual Studio 17 2022"` fest vorgab und der `windows-latest`-Runner
diesen Generator nicht mehr hat (Commit `1fe240a` entfernt die Vorgabe; der
Workflow nutzt jetzt die automatische Generator-Erkennung wie SCHLAG). Der
Release-Check von SCHLAG `v1.1.4` deckte außerdem auf, dass
`SCHLAGRender --check-mcp` (`list_presets`) auf einem leeren `Documents/SCHLAG`
fehlschlug, weil der Check ≥135 Presets verlangte (Fix `707e710`: Baseline
`1 + kKitCount`).
