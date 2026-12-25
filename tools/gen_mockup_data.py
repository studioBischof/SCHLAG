#!/usr/bin/env python3
"""Builds src/SchlagData.h for the SCHLAG visual mockup from the LXR-02
generated parameter/page tables (src/param_table.rs and src/ui_pages.rs).

The mockup uses the real LXR parameter names, ranges, choices, init values and
voice page assignments; only the layout is SCHLAG's own.
"""
import re
import sys
from pathlib import Path

LXR = Path(r"C:\Users\bjoern\Documents\OpenCode\LXR-02")
OUT = Path(__file__).resolve().parent.parent / "src" / "SchlagData.h"

param_rs = (LXR / "src" / "param_table.rs").read_text(encoding="utf-8")
pages_rs = (LXR / "src" / "ui_pages.rs").read_text(encoding="utf-8")


def cstr(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


# --- INIT_KIT ---------------------------------------------------------------
m = re.search(r"pub static INIT_KIT: &\[u8\] = &\[(.*?)\];", param_rs, re.S)
init_kit = [int(x.strip()) for x in m.group(1).split(",") if x.strip()]

# --- PARAMS -----------------------------------------------------------------
params = {}
for line in param_rs.splitlines():
    m = re.match(
        r'\s*ParamInfo \{ index: (\d+), group: "([^"]*)", name: "([^"]*)", '
        r'min: (-?\d+), max: (-?\d+), display: (.+?) \}, // (\w+)',
        line,
    )
    if not m:
        continue
    idx = int(m.group(1))
    name = m.group(3)
    lo = int(m.group(4))
    hi = int(m.group(5))
    disp = m.group(6).strip()
    kind = 0
    offset = 0
    choices = []
    if disp.startswith("Display::Plain"):
        kind = 0
    elif disp.startswith("Display::Offset("):
        kind = 1
        offset = int(re.search(r"Display::Offset\((-?\d+)\)", disp).group(1))
    elif disp.startswith("Display::Names("):
        kind = 2
        arr = re.search(r"&\[(.*?)\]", disp).group(1)
        choices = re.findall(r'"([^"]*)"', arr)
    elif disp.startswith("Display::ModTarget"):
        kind = 3
    init = init_kit[idx] if idx < len(init_kit) else lo
    init = max(lo, min(hi, init))
    params[idx] = {
        "index": idx,
        "name": name,
        "min": lo,
        "max": hi,
        "init": init,
        "kind": kind,
        "offset": offset,
        "choices": choices,
    }

# --- MOD_TARGETS ------------------------------------------------------------
mod_targets = []
for m in re.finditer(
    r'ModTarget \{ param: (\d+), voice: (\d+), short: "([^"]*)", long: "([^"]*)" \}',
    pages_rs,
):
    long_name = m.group(4).strip()
    if not long_name:
        long_name = "Off"
    mod_targets.append(long_name)

# SCHLAG per-slot voice engines: append the two role parameters that have no
# hardware modTarget entry (slot 4 role 0 = PAR_UNUSED_3, slot 6 role 6 =
# PAR_UNUSED_4) after the untouched hardware indices 0..228.
mod_targets += ["Slot 4 Engine Role 0", "Slot 6 Engine Role 6"]

for p in params.values():
    if p["kind"] == 3:
        p["choices"] = list(mod_targets)
        p["max"] = len(mod_targets) - 1

# Drum 1 values as shown in the reference screenshot (init kit differs slightly).
drum1_override = {
    8: 31, 9: 63, 1: 0, 228: 0,
    49: 0, 50: 42, 62: 70,
    70: 28, 78: 8, 74: 72, 149: 0, 143: 0, 137: 1,
    82: 0, 83: 0, 20: 0, 134: 0,
    203: 5, 197: 60, 209: 12,
    37: 96, 43: 0, 191: 0, 128: 0,
    115: 0, 179: 0, 121: 0, 155: 0, 173: 0, 185: 0, 161: 1, 167: 0,
    88: 127, 94: 63, 108: 127, 102: 55, 215: 0,
}
for idx, value in drum1_override.items():
    if idx in params:
        params[idx]["init"] = value

# --- VOICE_PAGES ------------------------------------------------------------
def slot_re_match(t):
    return slot_re.match(t)


def display_label(param_index, fallback):
    """Readable captions matching the LXR front-panel screenshot."""
    p = param_index
    if p in (1, 2, 3, 4, 6, 7):
        return "Osc Wave"
    if 228 <= p <= 233:
        return "PWM"
    if p in (8, 10, 12, 14, 16, 18):
        return "Coarse"
    if p in (9, 11, 13, 15, 17, 19):
        return "Fine"
    if p == 27:
        return "Noise Frq"
    if p == 28:
        return "Noise Mix"
    if p in (23, 25):
        return "Osc1 Wave"
    if p in (24, 26):
        return "Osc2 Wave"
    if p in (29, 33):
        return "Osc1 Freq"
    if p in (30, 34):
        return "Osc2 Freq"
    if p in (31, 35):
        return "Osc1 Gain"
    if p in (32, 36):
        return "Osc2 Gain"
    if p in (49, 51, 53, 55, 57, 59):
        return "Attack"
    if p in (50, 52, 54, 56, 58):
        return "Decay"
    if p == 60:
        return "Dec Cl"
    if p == 61:
        return "Dec Op"
    if 62 <= p <= 67:
        return "Slope"
    if p in (68, 69):
        return "Repeat"
    if 70 <= p <= 73:
        return "Pitch Dec"
    if 74 <= p <= 77:
        return "Pitch Mod"
    if 78 <= p <= 81:
        return "Pitch Slp"
    if 82 <= p <= 87:
        return "FM Amt" if p in (82, 84, 86) else "FM Freq"
    if 20 <= p <= 22:
        return "FM Wave"
    if 134 <= p <= 136:
        return "FM Mode"
    if 203 <= p <= 208:
        return "Click Wave"
    if 197 <= p <= 202:
        return "Click Vol"
    if 209 <= p <= 214:
        return "Click Freq"
    if 37 <= p <= 42:
        return "Filt Freq"
    if 43 <= p <= 48:
        return "Resonance"
    if 191 <= p <= 196:
        return "Filt Type"
    if 128 <= p <= 133:
        return "Filt Drive"
    if 115 <= p <= 120:
        return "Freq"
    if 179 <= p <= 184:
        return "Sync"
    if 121 <= p <= 126:
        return "Amt"
    if 155 <= p <= 160:
        return "Wave"
    if 173 <= p <= 178:
        return "Retrig"
    if 185 <= p <= 190:
        return "Phase"
    if 161 <= p <= 166:
        return "Voice"
    if 167 <= p <= 172:
        return "Dest"
    if 88 <= p <= 93:
        return "Volume"
    if p in (94, 95, 96, 99, 100, 101):
        return "Pan"
    if 108 <= p <= 113:
        return "Smp Rate"
    if 102 <= p <= 107:
        return "Drive"
    if 215 <= p <= 220:
        return "Output"
    if 149 <= p <= 154:
        return "Velo Dest"
    if 143 <= p <= 148:
        return "Velo Amt"
    if 137 <= p <= 142:
        return "Velo>Vol"
    return fallback


slot_re = re.compile(
    r'Some\(Slot \{ param: (\d+), short: "([^"]*)", category: "([^"]*)", long: "([^"]*)" \}\)'
)
voices = []
lines = pages_rs.splitlines()
i = next(k for k, l in enumerate(lines) if "pub static VOICE_PAGES" in l) + 1
cur_voice = None
while i < len(lines):
    line = lines[i]
    if line.startswith("];"):
        break
    stripped = line.strip()
    if stripped == "[" and line.startswith("    [") and not line.startswith("        ["):
        cur_voice = []
        voices.append(cur_voice)
    elif cur_voice is not None and stripped.startswith("[") and ("Slot" in stripped or "None" in stripped):
        slots = []
        # split by "Some(" / "None" occurrences in order
        pos = 0
        for token in re.finditer(r"Some\(Slot \{.*?\}\)|None", stripped):
            t = token.group(0)
            if t == "None":
                slots.append(None)
            else:
                sm = slot_re.match(t)
                slots.append((int(sm.group(1)), sm.group(2),
                              display_label(int(sm.group(1)), sm.group(4))))
        if len(slots) == 8:
            cur_voice.append(slots)
    i += 1

assert len(voices) >= 7, f"expected 7 voice pages, got {len(voices)}"
for v in voices:
    assert len(v) == 8, f"expected 8 sub pages, got {len(v)}"

# --- write header -----------------------------------------------------------
out = []
out.append("#pragma once")
out.append("// Generated by tools/gen_mockup_data.py from the LXR-02 parameter/page tables.")
out.append("// Do not edit by hand.")
out.append("")
out.append("#include <array>")
out.append("#include <vector>")
out.append("")
out.append("struct MockSlot")
out.append("{")
out.append("    int param = -1;")
out.append("    const char* shortName = \"\";")
out.append("    const char* longName = \"\";")
out.append("};")
out.append("")
out.append("struct MockParamDef")
out.append("{")
out.append("    int index = 0;")
out.append("    const char* name = \"\";")
out.append("    int minValue = 0;")
out.append("    int maxValue = 127;")
out.append("    int initValue = 0;")
out.append("    int kind = 0; // 0 plain int, 1 offset int, 2 choice, 3 mod target")
out.append("    int offset = 0;")
out.append("    std::vector<const char*> choices;")
out.append("};")
out.append("")
out.append("using MockSubPage = std::array<MockSlot, 8>;")
out.append("using MockVoicePage = std::array<MockSubPage, 8>;")
out.append("")
out.append("inline const std::vector<MockParamDef>& mockParams()")
out.append("{")
out.append("    static const std::vector<MockParamDef> params = {")
for idx in sorted(params):
    p = params[idx]
    choices = ", ".join(cstr(c) for c in p["choices"])
    out.append(
        "        MockParamDef{ %d, %s, %d, %d, %d, %d, %d, { %s } },"
        % (
            p["index"],
            cstr(p["name"]),
            p["min"],
            p["max"],
            p["init"],
            p["kind"],
            p["offset"],
            choices,
        )
    )
out.append("    };")
out.append("    return params;")
out.append("}")
out.append("")
out.append("inline const std::vector<MockVoicePage>& mockVoicePages()")
out.append("{")
out.append("    static const std::vector<MockVoicePage> pages = {")
for v in voices:
    out.append("        MockVoicePage{{")
    for sub in v:
        slots = []
        for s in sub:
            if s is None:
                slots.append('MockSlot{ -1, "", "" }')
            else:
                slots.append("MockSlot{ %d, %s, %s }" % (s[0], cstr(s[1]), cstr(s[2])))
        out.append("            MockSubPage{ " + ", ".join(slots) + " },")
    out.append("        }},")
out.append("    };")
out.append("    return pages;")
out.append("}")
out.append("")

OUT.write_text("\n".join(out), encoding="utf-8")
print(f"wrote {OUT} ({len(params)} params, {len(voices)} voice pages, {len(mod_targets)} mod targets)")
