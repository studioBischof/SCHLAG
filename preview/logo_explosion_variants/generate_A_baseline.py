"""Variant A, corrected: explosion clipped flat ON the baseline (the 'floor'
the SCHLAG letters stand on). No spike may cross below the baseline.

  A1_baseline_clip   A as before, polygon clipped at y <= baseline
  A2_floor_root      burst centre sits ON the baseline at the G foot,
                     flat bottom = baseline itself
  A3_baseline_clip_tall  like A1 but taller/rounder (spikes less needle-like)

Outputs PNG + SVG per variant. Re-run: python generate_A_baseline.py
"""
import math, os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.dirname(os.path.abspath(__file__))
W, H = 1600, 600
BG, WHITE, RED = (17, 19, 24), (245, 245, 245), (230, 50, 41)
FONT = r"C:\Windows\Fonts\arialbd.ttf"

font = ImageFont.truetype(FONT, 270)
X0, YTOP = 70, 170
_probe = ImageDraw.Draw(Image.new("RGB", (W, H)))
bbox = _probe.textbbox((X0, YTOP), "SCHLAG", font=font)
tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
BOTTOM = bbox[3]                     # baseline = horizontal floor line
G_RIGHT = X0 + tw

def pt(cx, cy, r, deg):
    a = math.radians(deg)
    return (cx + r * math.cos(a), cy + r * math.sin(a))

def burst(cx, cy, r_out, spikes, spread, jag):
    a0, a1 = spread
    n = spikes * 2
    pts = [(cx, cy)]
    for i in range(n + 1):
        deg = a0 + (a1 - a0) * i / n
        r = r_out if i % 2 == 0 else r_out * jag
        pts.append(pt(cx, cy, r, deg))
    pts.append((cx, cy))
    return pts

def clip_below(pts, y_max):
    """Sutherland-Hodgman clip polygon to y <= y_max (flat cut at baseline)."""
    def inside(p): return p[1] <= y_max
    def inter(p, q):
        t = (y_max - p[1]) / (q[1] - p[1]) if q[1] != p[1] else 0
        return (p[0] + t * (q[0] - p[0]), y_max)
    out = []
    for i in range(len(pts)):
        cur, prev = pts[i], pts[i - 1]
        if inside(cur):
            if not inside(prev): out.append(inter(prev, cur))
            out.append(cur)
        elif inside(prev):
            out.append(inter(prev, cur))
    return out

def finish(name, poly, draw_extra=None):
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    if draw_extra: draw_extra(d)
    d.polygon(poly, fill=RED)
    d.text((X0, YTOP), "SCHLAG", font=font, fill=WHITE)
    im.save(os.path.join(OUT, name + ".png"))
    pts = " ".join(f"{x:.0f},{y:.0f}" for x, y in poly)
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">\n'
           f'  <rect width="{W}" height="{H}" fill="#111318"/>\n'
           f'  <polygon points="{pts}" fill="#e63229"/>\n'
           f'  <text x="{X0}" y="{BOTTOM}" font-family="Arial Black, Arial" font-weight="900" font-size="270" fill="#f5f5f5">SCHLAG</text>\n</svg>')
    open(os.path.join(OUT, name + ".svg"), "w").write(svg)
    print(name, "bottom_y range:", min(p[1] for p in poly), max(p[1] for p in poly), "baseline:", BOTTOM)
    return poly

# A1: original A burst, hard-clipped at baseline -------------------------------
p1 = clip_below(burst(G_RIGHT - 24, BOTTOM - th * 0.38, 230, 5, (-78, 58), 0.55), BOTTOM)
finish("A1_baseline_clip", p1)

# A3: taller, blunter spikes, also clipped -------------------------------------
p3 = clip_below(burst(G_RIGHT - 24, BOTTOM - th * 0.42, 250, 5, (-72, 52), 0.62), BOTTOM)
finish("A3_baseline_clip_tall", p3)

# A2: centre ON the baseline at the G foot, bottom edge lies on the floor -----
cx, cy = G_RIGHT - 8, BOTTOM
arc = burst(cx, cy, 255, 5, (-88, 2), 0.50)[1:-1]
p2 = clip_below(arc + [(arc[-1][0], cy), (cx, cy)], BOTTOM)
finish("A2_floor_root", p2)

# contact sheet ------------------------------------------------------------------
names = ["A1_baseline_clip", "A2_floor_root", "A3_baseline_clip_tall"]
sheet = Image.new("RGB", (900, 3 * 390), (30, 32, 38))
sd = ImageDraw.Draw(sheet)
lf = ImageFont.truetype(FONT, 34)
for i, n in enumerate(names):
    im = Image.open(os.path.join(OUT, n + ".png")).resize((880, 330))
    y = i * 390
    sd.text((16, y + 4), n, font=lf, fill=(255, 220, 120))
    sheet.paste(im, (10, y + 48))
sheet.save(os.path.join(OUT, "contact_sheet_A_baseline.png"))
print("done")
