"""Final colour pass: A1 (baseline-clipped) in the theme highlight red.

Theme source (KLANG shared/KlangTheme.h):
  base::accent::red / color::accent::red = 0xffd93b3b  (Dark & Mid-Dark)
  paper::accentRed                       = 0xffc8372d  (Cream/Paper)

Outputs:
  A1_theme_red          filled burst, #D93B3B, clipped flat at the baseline
  A1_theme_red_outline  same clipped silhouette as outline only, #D93B3B
  A1_paper_red          filled burst, #C8372D (Paper variant)
PNG + SVG each. Re-run: python generate_theme_red.py
"""
import math, os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.dirname(os.path.abspath(__file__))
W, H = 1600, 600
BG, WHITE = (17, 19, 24), (238, 240, 244)   # theme primaryWhite #EEF0F4
DARK_RED = (0xD9, 0x3B, 0x3B)               # #D93B3B
PAPER_RED = (0xC8, 0x37, 0x2D)              # #C8372D
FONT = r"C:\Windows\Fonts\arialbd.ttf"

font = ImageFont.truetype(FONT, 270)
X0, YTOP = 70, 170
_probe = ImageDraw.Draw(Image.new("RGB", (W, H)))
bbox = _probe.textbbox((X0, YTOP), "SCHLAG", font=font)
tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
BOTTOM = bbox[3]
G_RIGHT = X0 + tw

def pt(cx, cy, r, deg):
    a = math.radians(deg)
    return (cx + r * math.cos(a), cy + r * math.sin(a))

def burst(cx, cy, r_out, spikes, spread, jag):
    a0, a1 = spread
    pts = [(cx, cy)]
    n = spikes * 2
    for i in range(n + 1):
        deg = a0 + (a1 - a0) * i / n
        r = r_out if i % 2 == 0 else r_out * jag
        pts.append(pt(cx, cy, r, deg))
    pts.append((cx, cy))
    return pts

def clip_below(pts, y_max):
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

POLY = clip_below(burst(G_RIGHT - 24, BOTTOM - th * 0.38, 230, 5, (-78, 58), 0.55), BOTTOM)
assert max(p[1] for p in POLY) <= BOTTOM + 0.01, "burst crosses baseline!"

def finish(name, rgb, mode):
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    hx = '#%02x%02x%02x' % rgb
    if mode == "fill":
        d.polygon(POLY, fill=rgb)
        shape = f'<polygon points="{" ".join(f"{x:.0f},{y:.0f}" for x, y in POLY)}" fill="{hx}"/>'
    else:
        d.polygon(POLY, outline=rgb, width=16)
        shape = (f'<polygon points="{" ".join(f"{x:.0f},{y:.0f}" for x, y in POLY)}" '
                 f'fill="none" stroke="{hx}" stroke-width="16" stroke-linejoin="round"/>')
    d.text((X0, YTOP), "SCHLAG", font=font, fill=WHITE)
    im.save(os.path.join(OUT, name + ".png"))
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">\n'
           f'  <rect width="{W}" height="{H}" fill="#111318"/>\n  {shape}\n'
           f'  <text x="{X0}" y="{BOTTOM}" font-family="Arial Black, Arial" font-weight="900" font-size="270" fill="#eef0f4">SCHLAG</text>\n</svg>')
    open(os.path.join(OUT, name + ".svg"), "w").write(svg)
    print(name, hx, mode)

finish("A1_theme_red", DARK_RED, "fill")
finish("A1_theme_red_outline", DARK_RED, "outline")
finish("A1_paper_red", PAPER_RED, "fill")

names = ["A1_theme_red", "A1_theme_red_outline", "A1_paper_red"]
labels = ["A1_theme_red  #D93B3B filled", "A1_theme_red_outline  #D93B3B outline only", "A1_paper_red  #C8372D (Paper theme)"]
sheet = Image.new("RGB", (900, 3 * 390), (30, 32, 38))
sd = ImageDraw.Draw(sheet)
lf = ImageFont.truetype(FONT, 32)
for i, (n, lab) in enumerate(zip(names, labels)):
    im = Image.open(os.path.join(OUT, n + ".png")).resize((880, 330))
    y = i * 390
    sd.text((16, y + 4), lab, font=lf, fill=(255, 220, 120))
    sheet.paste(im, (10, y + 48))
sheet.save(os.path.join(OUT, "contact_sheet_theme_red.png"))
print("done, baseline =", BOTTOM)
