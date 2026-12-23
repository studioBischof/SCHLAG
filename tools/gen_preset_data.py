#!/usr/bin/env python3
"""Generates src/PresetData.h and src/PatternLibraryData.h for SCHLAG.

Inputs:
  presets/lxr_kits.bin + ../LXR-02/src/kit_table.rs   (11 ELABS factory kits)
  presets/library/kits.bin + kits.tsv                 (factory library kits, see import_lxr_library.py;
                                                       user-bank folders USER/HRTL DLC/UNTZKITS are never embedded)
  engine/firmware/Core/Src/Preset/initKit.c           (Init Kit: 8 byte name + 247 values)
  presets/library/projects.tsv + project_kits.tsv     (project / pattern metadata)

The pattern bytes themselves live in presets/library/patterns.bin and are
embedded at build time via juce_add_binary_data (SchlagPatterns).
"""
from __future__ import annotations

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LXR = ROOT.parent / "LXR-02"
KIT_SIZE = 247
PATTERN_BYTES = 3663
SLOTS = 64

# LXR oscillator/FM wave parameters. Values 0..5 are the stock waveforms
# (Sine, Tri, Saw, Rec, Noise, PWM); values >= 6 reference user samples in the
# LXR-02 sample ROM. SCHLAG has no user-sample playback, so imported kits get
# the same Sine fallback that PresetManager::makeImportedPresetXmlFromLxrKit
# applies to .SND/.XML imports.
LX_SAMPLE_WAVES = (1, 2, 3, 4, 6, 7, 20, 21, 22, 23, 24, 25, 26)

# These library banks live only in the user's preset folder
# (Documents/SCHLAG/presets) and must never be embedded into the plugin.
USER_LIBRARY_BANKS = {"USER", "HRTL DLC", "UNTZKITS"}


def sanitize_sample_waves(kit: bytes) -> bytes:
    data = bytearray(kit)
    for idx in LX_SAMPLE_WAVES:
        if idx < len(data) and data[idx] > 5:
            data[idx] = 0
    return bytes(data)


def read_init_kit() -> list[int]:
    init_src = (ROOT / "engine" / "firmware" / "Core" / "Src" / "Preset" / "initKit.c").read_text(
        encoding="utf-8", errors="replace"
    )
    m = re.search(r"initKit\s*\[[^\]]*\]\s*=\s*\{(.*?)\};", init_src, re.S)
    assert m, "initKit array not found"
    raw = [int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]{2}", m.group(1))]
    # 8 byte name + 246 values; lxr_init_kit_value returns 0 for the last index
    assert len(raw) >= 8 + KIT_SIZE - 1, f"initKit has only {len(raw)} bytes"
    values = raw[8 : 8 + KIT_SIZE]
    return values + [0] * (KIT_SIZE - len(values))


def write_hex_array(out: list[str], name: str, data: bytes, per_line: int = 24, indent: str = "    ") -> None:
    out.append(f"inline constexpr unsigned char {name}[{len(data)}] = {{")
    for i in range(0, len(data), per_line):
        out.append(indent + ", ".join(f"0x{v:02X}" for v in data[i : i + per_line]) + ",")
    out.append("};")

# Built-in ELABS demo projects shipped in the LXR-02 checkout (kits/elabs):
# patterns come from ../LXR-02/kits/lxr_projects.bin (64 patterns + 64 kits per
# project), appended after the imported library pattern sets.
ELABS_PROJECTS = [
    ("ELABS", 6, 6, 6, ["TEKKNO", "BOOM808", "ELECTRO", "LOFIDUST", "INDUSTRL", "MINIMAL"]),
    ("ENTROPIA", 1, 1, 1, ["NTRPBT1"]),
]


def gen_elabs_projects() -> None:
    src = LXR / "kits" / "lxr_projects.bin"
    if not src.exists():
        raise SystemExit(f"missing {src} (needed for the built-in ELABS/ENTROPIA patterns)")
    raw_src = src.read_bytes()
    project_src_bytes = SLOTS * (PATTERN_BYTES + KIT_SIZE)
    out = bytearray()
    for i in range(len(ELABS_PROJECTS)):
        base = i * project_src_bytes
        chunk = raw_src[base : base + SLOTS * PATTERN_BYTES]
        if len(chunk) != SLOTS * PATTERN_BYTES:
            raise SystemExit(f"lxr_projects.bin too short for project {i}")
        out += chunk
    target = ROOT / "presets" / "elabs_patterns.bin"
    target.write_bytes(bytes(out))
    print(f"wrote {target}: {len(ELABS_PROJECTS)} projects, {len(out)} bytes")


def gen_preset_data() -> None:
    tables = (LXR / "src" / "kit_table.rs").read_text(encoding="utf-8")
    names = re.findall(r'\("([A-Z0-9]+)", "([A-Z0-9]+)"\)', tables)
    elabs_bin = (ROOT / "presets" / "lxr_kits.bin").read_bytes()
    elabs = [elabs_bin[i * KIT_SIZE : (i + 1) * KIT_SIZE] for i in range(len(elabs_bin) // KIT_SIZE)]
    assert len(elabs) == len(names), f"{len(names)} names for {len(elabs)} ELABS kits"

    lib_bin = (ROOT / "presets" / "library" / "kits.bin").read_bytes()
    lib_kits = [lib_bin[i * KIT_SIZE : (i + 1) * KIT_SIZE] for i in range(len(lib_bin) // KIT_SIZE)]
    lib_meta = []
    for line in (ROOT / "presets" / "library" / "kits.tsv").read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        bank, name = line.split("\t", 1)
        lib_meta.append((bank, name))
    assert len(lib_meta) == len(lib_kits), f"{len(lib_meta)} kit entries for {len(lib_kits)} kits"

    # User-library banks are loaded from Documents/SCHLAG/presets only; keep
    # them out of the embedded factory kit table.
    filtered = [
        (meta, kit) for meta, kit in zip(lib_meta, lib_kits)
        if meta[0] not in USER_LIBRARY_BANKS
    ]
    lib_meta = [meta for meta, _ in filtered]
    lib_kits = [kit for _, kit in filtered]

    banks = [b for b, _ in names] + [b for b, _ in lib_meta]
    kit_names = [n for _, n in names] + [n for _, n in lib_meta]
    clean_kits: list[bytes] = []
    for bank, name, kit in zip(banks, kit_names, elabs + lib_kits):
        clean = sanitize_sample_waves(kit)
        if clean != kit:
            refs = ", ".join(
                f"p{idx}={kit[idx]}" for idx in LX_SAMPLE_WAVES
                if idx < len(kit) and kit[idx] > 5
            )
            print(f"fallback to Sine for user-sample waveform in {bank}/{name}: {refs}")
        clean_kits.append(clean)
    kit_data = b"".join(clean_kits)
    init_kit = sanitize_sample_waves(bytes(read_init_kit()))

    out: list[str] = []
    out.append("#pragma once")
    out.append("// Generated by tools/gen_preset_data.py. Do not edit by hand.")
    out.append("// Embedded factory banks only: 11 ELABS kits from ../LXR-02/kits/lxr_kits.bin,")
    out.append("// then LXR02 (FACTORY) and LXR01 (SDCARDIMAGE) from presets/library.")
    out.append("// User-library banks (USER, HRTL DLC, UNTZKITS) are NOT embedded;")
    out.append("// they are loaded only from the user preset folder.")
    out.append("// User-sample oscillator waveforms (LXR wave values > 5) are not available")
    out.append("// in SCHLAG and fall back to stock Sine (0), like the preset importer.")
    out.append("")
    out.append("#include <cstdint>")
    out.append("")
    out.append("namespace schlagpreset")
    out.append("{")
    out.append(f"inline constexpr int kKitSize = {KIT_SIZE};")
    out.append(f"inline constexpr int kElabsKitCount = {len(elabs)};")
    out.append(f"inline constexpr int kKitCount = {len(banks)};")
    out.append("")
    out.append("inline constexpr const char* kKitBank[kKitCount] = {")
    for bank in banks:
        out.append(f'    "{bank}",')
    out.append("};")
    out.append("inline constexpr const char* kKitName[kKitCount] = {")
    for name in kit_names:
        out.append(f'    "{name}",')
    out.append("};")
    out.append("")
    write_hex_array(out, "kKitData", kit_data)
    out.append("")
    write_hex_array(out, "kInitKit", bytes(init_kit))
    out.append("} // namespace schlagpreset")
    out.append("")
    target = ROOT / "src" / "PresetData.h"
    target.write_text("\n".join(out), encoding="utf-8")
    print(f"wrote {target}: {len(banks)} kits ({len(elabs)} ELABS + {len(lib_kits)} library)")


def gen_pattern_library_data() -> None:
    projects: list[tuple[str, int, int, int]] = []
    for line in (ROOT / "presets" / "library" / "projects.tsv").read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        name, present, non_empty, kits = line.split("\t")
        projects.append((name, int(present), int(non_empty), int(kits)))

    kit_names: list[str] = [""] * (len(projects) * SLOTS)
    kits_tsv = ROOT / "presets" / "library" / "project_kits.tsv"
    for line in kits_tsv.read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        pi, slot, name = line.split("\t")
        kit_names[int(pi) * SLOTS + int(slot)] = name

    blob_size = (ROOT / "presets" / "library" / "patterns.bin").stat().st_size
    assert blob_size == len(projects) * SLOTS * PATTERN_BYTES, f"patterns.bin is {blob_size} bytes"
    imported_projects = len(projects)

    # Append the built-in ELABS / ENTROPIA demo projects (preset -> pattern).
    for name, present, non_empty, kits, names in ELABS_PROJECTS:
        projects.append((name, present, non_empty, kits))
        base_slot = len(kit_names)
        kit_names.extend([""] * SLOTS)
        for slot, kit_name in enumerate(names):
            kit_names[base_slot + slot] = kit_name
    elabs_blob = ROOT / "presets" / "elabs_patterns.bin"
    assert elabs_blob.stat().st_size == len(ELABS_PROJECTS) * SLOTS * PATTERN_BYTES, \
        f"elabs_patterns.bin has {elabs_blob.stat().st_size} bytes"

    out: list[str] = []
    out.append("#pragma once")
    out.append("// Generated by tools/gen_preset_data.py. Do not edit by hand.")
    out.append("// Pattern sets imported from the ELABS RLX library (converted to PatV03)")
    out.append("// plus the two built-in ELABS demo projects (preset -> pattern).")
    out.append("// The imported bytes live in presets/library/patterns.bin (BinaryData::patterns_bin),")
    out.append("// the built-in ELABS/ENTROPIA bytes in presets/elabs_patterns.bin")
    out.append("// (BinaryData::elabs_patterns_bin); 64 slots x 3663 bytes per project.")
    out.append("")
    out.append("#include <cstdint>")
    out.append("")
    out.append("namespace schlagpatternlib")
    out.append("{")
    out.append(f"inline constexpr int kPatternBytes = {PATTERN_BYTES};")
    out.append(f"inline constexpr int kSlotsPerProject = {SLOTS};")
    out.append(f"inline constexpr int kImportedProjectCount = {imported_projects};")
    out.append(f"inline constexpr int kElabsProjectStart = {imported_projects};")
    out.append(f"inline constexpr int kProjectCount = {len(projects)};")
    out.append("")
    out.append("struct ProjectInfo")
    out.append("{")
    out.append("    const char* name;")
    out.append("    int presentPatterns;   // .PAT files found in the folder")
    out.append("    int nonEmptyPatterns;  // of those, patterns with at least one step on")
    out.append("    int kitCount;          // NN-*.SND kits next to the patterns")
    out.append("};")
    out.append("")
    out.append("inline constexpr ProjectInfo kProjects[kProjectCount] = {")
    for name, present, non_empty, kits in projects:
        out.append(f'    {{ "{name}", {present}, {non_empty}, {kits} }},')
    out.append("};")
    out.append("")
    out.append("// Kit name per project slot (for later kit-follow); \"\" = no kit file for that slot.")
    out.append("inline constexpr const char* kProjectKitNames[kProjectCount * kSlotsPerProject] = {")
    for i in range(0, len(kit_names), 8):
        chunk = kit_names[i : i + 8]
        out.append("    " + ", ".join(f'"{n}"' for n in chunk) + ",")
    out.append("};")
    out.append("} // namespace schlagpatternlib")
    out.append("")
    target = ROOT / "src" / "PatternLibraryData.h"
    target.write_text("\n".join(out), encoding="utf-8")
    print(f"wrote {target}: {len(projects)} projects, {sum(p[2] for p in projects)} non-empty patterns")


if __name__ == "__main__":
    gen_preset_data()
    gen_elabs_projects()
    gen_pattern_library_data()
