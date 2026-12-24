#!/usr/bin/env python3
"""Imports the ELABS RLX user library (~/Music/ELABS RLX) into SCHLAG's data files.

Mirrors LXR-02/src/library.rs:
  - kits: every .SND file in the library (8 byte name + up to 247 values, zero
    padded); kits named INIT*/EMPTY*, second copies (same values) and later
    same-name duplicates within one bank (keep the first/original) are skipped;
    bank = USER for the top-level/Kits folder, otherwise the first folder under
    Imported (FACTORY, HRTL DLC, UNTZKITS, SDCARDIMAGE, ...).
  - projects: folders with NN-*.PAT / NN-*.SND files; .PAT of any version is
    converted to version 3 (3663 bytes), slots without a pattern become the
    empty pattern; only folders with at least one non-empty pattern count.

Outputs (presets/library/):
  kits.bin        unique factory library kits, 247 bytes each (USER, HRTL DLC
                  and UNTZKITS are user-folder content only and are NOT embedded)
  kits.tsv        bank<TAB>name per kit (same order)
  patterns.bin    64 slots x 3663 bytes per project
  projects.tsv    name<TAB>present<TAB>nonEmpty<TAB>kits
  project_kits.tsv  projectIndex<TAB>slot<TAB>kitName
"""
from __future__ import annotations

import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
KIT_SIZE = 247
PATTERN_BYTES = 3663
STEP_DATA = 64 * 7
TRACKS = 7


def default_source() -> Path:
    return Path(os.environ.get("USERPROFILE", str(Path.home()))) / "Music" / "ELABS RLX"


def parse_snd(b: bytes) -> tuple[str, bytes] | None:
    if len(b) < 24:
        return None
    raw = b[:8].split(b"\0", 1)[0]
    # Drop non-ASCII/control bytes and question marks left over from broken
    # encodings; collapse whitespace.
    name = "".join(chr(c) for c in raw if 32 <= c < 127 and c != ord("?"))
    name = " ".join(name.split())
    data = bytearray(b[8 : 8 + KIT_SIZE])
    data += bytes(KIT_SIZE - len(data))
    return name, bytes(data)


def empty_pattern() -> bytes:
    p = bytearray(8) + bytearray(b"PatV03")
    for _ in range(TRACKS):
        for k in range(64):
            volume = (0x80 | 127) if k % 8 == 0 else 127
            p += bytes([volume, 100, 60, 0xFF, 0, 0xFF, 0])
        p += bytes([0x70]) * 64
    p += bytes(TRACKS * 4 * 2)
    p += bytes([0])  # shuffle
    p += bytes([16]) * TRACKS
    p += bytes([0])  # kit
    assert len(p) == PATTERN_BYTES
    return bytes(p)


def pattern_to_v3(raw: bytes) -> bytes | None:
    if len(raw) >= 14 and raw[8:12] == b"PatV":
        try:
            version = int(raw[12:14].decode("ascii"))
        except Exception:
            return None
        pos = 14
    else:
        version, pos = 1, 8
    out = bytearray(8) + bytearray(b"PatV03")
    for _ in range(TRACKS):
        if pos + STEP_DATA > len(raw):
            return None
        out += raw[pos : pos + STEP_DATA]
        pos += STEP_DATA
        if version > 2:
            if pos + 64 > len(raw):
                return None
            out += raw[pos : pos + 64]
            pos += 64
        else:
            out += bytes([0x70]) * 64
    rest = TRACKS * 4 * 2 + 1 + TRACKS
    if pos + rest > len(raw):
        return None
    out += raw[pos : pos + rest]
    pos += rest
    if version > 1:
        if pos >= len(raw):
            return None
        out.append(raw[pos])
    else:
        out.append(0)
    return bytes(out) if len(out) == PATTERN_BYTES else None


def is_empty_pattern(p: bytes) -> bool:
    off = 14 + TRACKS * 64 * 8
    return all(p[off + i * 2] == 0 and p[off + i * 2 + 1] == 0 for i in range(TRACKS * 4))


def sorted_entries(d: Path) -> list[Path]:
    try:
        return sorted(d / n for n in os.listdir(d))
    except Exception:
        return []


def scan_kits(root: Path) -> list[tuple[str, str, bytes, Path]]:
    kits: list[tuple[str, str, bytes, Path]] = []
    seen: set[bytes] = set()
    seen_names: set[tuple[str, str]] = set()
    import_root = root / "Imported"

    def imported_as(d: Path) -> str | None:
        try:
            rel = d.relative_to(import_root)
        except ValueError:
            return None
        parts = rel.parts
        return parts[0] if parts else None

    def folder_name(d: Path) -> str:
        name = d.name
        imp = imported_as(d)
        if imp:
            m = re.fullmatch(r"PROJ(\d+)", name.upper())
            if m:
                return f"{imp} {int(m.group(1)) + 1}"
            if imp == name:
                return imp
            return f"{imp} {name}"
        if name.upper().startswith("PROJ"):
            parent = d.parent.name.split()[0][:6] if d.parent.name else ""
            return (parent + " " + name[4:]).strip()
        return name

    def walk(d: Path) -> None:
        entries = sorted_entries(d)
        # the user's own kits first (Kits folder), as library.rs does
        if d == root:
            entries.sort(key=lambda p: 0 if p.name == "Kits" else 1)
        for path in entries:
            if path.is_dir():
                walk(path)
            elif path.suffix.lower() == ".snd":
                try:
                    raw = path.read_bytes()
                except Exception:
                    continue
                parsed = parse_snd(raw)
                if parsed is None:
                    continue
                name, data = parsed
                upper = name.upper()
                if upper.startswith("INIT") or upper.startswith("EMPTY") or data in seen:
                    continue
                if d == root or d.name == "Kits":
                    bank = "USER"
                else:
                    imp = imported_as(d)
                    bank = imp if imp else folder_name(d)
                kit_name = name or path.stem
                name_key = (bank, kit_name.strip().lower())
                if name_key in seen_names:
                    continue
                seen.add(data)
                seen_names.add(name_key)
                kits.append((bank, kit_name, data, path))

    if root.is_dir():
        walk(root)
    return kits


def scan_projects(root: Path) -> tuple[list[dict], list[tuple[int, int, str]]]:
    projects: list[dict] = []
    project_kits: list[tuple[int, int, str]] = []
    if not root.is_dir():
        return projects, project_kits
    import_root = root / "Imported"

    def imported_as(d: Path) -> str | None:
        try:
            rel = d.relative_to(import_root)
        except ValueError:
            return None
        return rel.parts[0] if rel.parts else None

    def folder_name(d: Path) -> str:
        name = d.name
        imp = imported_as(d)
        if imp:
            m = re.fullmatch(r"PROJ(\d+)", name.upper())
            if m:
                return f"{imp} {int(m.group(1)) + 1}"
            if imp == name:
                return imp
            return f"{imp} {name}"
        if name.upper().startswith("PROJ"):
            parent = d.parent.name.split()[0][:6] if d.parent.name else ""
            return (parent + " " + name[4:]).strip()
        return name

    def slot_of(name: str) -> int | None:
        if len(name) < 3 or name[2] != "-":
            return None
        try:
            n = int(name[:2])
        except ValueError:
            return None
        return n if 0 <= n < 64 else None

    def collect(d: Path) -> None:
        entries = sorted_entries(d)
        patterns: dict[int, bytes] = {}
        present = 0
        non_empty = 0
        kits: dict[int, str] = {}
        for path in entries:
            if path.is_dir():
                collect(path)
                continue
            slot = slot_of(path.name)
            if slot is None:
                continue
            if path.suffix.lower() == ".pat":
                try:
                    raw = path.read_bytes()
                except Exception:
                    continue
                v3 = pattern_to_v3(raw)
                if v3 is not None:
                    patterns[slot] = v3
                    present += 1
                    non_empty += 0 if is_empty_pattern(v3) else 1
            elif path.suffix.lower() == ".snd":
                try:
                    raw = path.read_bytes()
                except Exception:
                    continue
                parsed = parse_snd(raw)
                if parsed is not None:
                    kits[slot] = parsed[0] or path.stem
        if non_empty > 0:
            idx = len(projects)
            projects.append(
                {
                    "name": folder_name(d),
                    "dir": d,
                    "patterns": patterns,
                    "present": present,
                    "non_empty": non_empty,
                    "kits": kits,
                    "import": imported_as(d),
                }
            )
            for slot, kit_name in sorted(kits.items()):
                project_kits.append((idx, slot, kit_name))

    collect(root)
    # an import with a single project is just its name ("HRTL DLC")
    for p in projects:
        imp = p["import"]
        if imp and sum(1 for q in projects if q["import"] == imp) == 1:
            p["name"] = imp
    # project_kits indices were assigned before renaming (order unchanged)
    return projects, project_kits


def main() -> None:
    source = Path(sys.argv[1]) if len(sys.argv) > 1 else default_source()
    if not source.is_dir():
        print(f"source library not found: {source}", file=sys.stderr)
        sys.exit(1)

    out_dir = ROOT / "presets" / "library"
    out_dir.mkdir(parents=True, exist_ok=True)

    # ---- kits (dedupe against the embedded ELABS kits, like LXR-02/kits.rs;
    # USER, HRTL DLC and UNTZKITS stay user-folder content and are never embedded)
    user_only_banks = {"USER", "HRTL DLC", "UNTZKITS"}
    builtin = (ROOT / "presets" / "lxr_kits.bin").read_bytes()
    builtin_data = {builtin[i * KIT_SIZE : (i + 1) * KIT_SIZE] for i in range(len(builtin) // KIT_SIZE)}
    kits = [k for k in scan_kits(source)
            if k[2] not in builtin_data and k[0] not in user_only_banks]

    (out_dir / "kits.bin").write_bytes(b"".join(k[2] for k in kits))
    (out_dir / "kits.tsv").write_text(
        "".join(f"{bank}\t{name}\n" for bank, name, _data, _path in kits), encoding="utf-8"
    )

    # ---- projects / patterns
    projects, project_kits = scan_projects(source)
    empty = empty_pattern()
    blob = bytearray()
    for p in projects:
        for slot in range(64):
            blob += p["patterns"].get(slot, empty)
    (out_dir / "patterns.bin").write_bytes(bytes(blob))
    (out_dir / "projects.tsv").write_text(
        "".join(f"{p['name']}\t{p['present']}\t{p['non_empty']}\t{len(p['kits'])}\n" for p in projects),
        encoding="utf-8",
    )
    (out_dir / "project_kits.tsv").write_text(
        "".join(f"{pi}\t{slot}\t{name}\n" for pi, slot, name in project_kits), encoding="utf-8"
    )

    banks: dict[str, int] = {}
    for bank, *_ in kits:
        banks[bank] = banks.get(bank, 0) + 1
    print(f"source: {source}")
    print(f"kits: {len(kits)} unique library kits " + ", ".join(f"{b}={n}" for b, n in sorted(banks.items())))
    print(f"projects: {len(projects)} with {sum(p['non_empty'] for p in projects)} non-empty patterns "
          f"({sum(p['present'] for p in projects)} .PAT files)")
    for p in projects:
        print(f"  {p['name']:12s} present={p['present']:2d} nonEmpty={p['non_empty']:2d} kits={len(p['kits']):2d}")


if __name__ == "__main__":
    main()
