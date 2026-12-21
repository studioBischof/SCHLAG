"""SCHLAG logo explosion variants - deterministic vector-style drafts.

Variants (all: explosion anchored at lower-right of the G, pointing right):
  A_halfburst   flat red half-burst behind the G, 6 spikes, no inner detail
  B_floorburst  flat-bottom impact burst sitting ON the baseline
  C_outline     same silhouette as A, outline only
  D_white       A in letter-white (monochrome, merges with the wordmark)
  E_shards      no closed shape: 4 tapered shards radiating from the G foot

Outputs PNG (1600x600) + SVG per variant into this folder.
Re-run: python generate_logo_variants.py
"""
import math, os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.dirname(os.path.abspath(__file__))
W, H = 1600, 600
BG = (17, 19, 24)
WHITE = (245, 245, 245)
RED = (230, 50, 41)
FONT = r"C:\Windows\Fonts\arialbd.ttf"

img0 = Image.new("RGB", (W, H), BG)
d0 = ImageDraw.Draw(img0)
font = ImageFont.truetype(FONT, 270)
TEXT = "SCHLAG"
X0, YTOP = 70, 170
bbox = d0.textbbox((X0, YTOP), TEXT, font=font)
tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
baseline = YTOP + (bbox[3] - YTOP) - font.getmetrics()[0] + font.getmetrics()[0]  # bbox bottom approx
bottom = bbox[3]
g_right = X0 + tw          # right edge of G (approx, incl. side bearing)
g_mid_y = YTOP + th * 0.52

def pt(cx, cy, r, deg):
    a = math.radians(deg)
    return (cx + r * math.cos(a), cy + r * math.sin(a))

def half_burst(cx, cy, r_out, spikes=6, spread=(-78, 78), jag=0.45):
    """Star polygon spanning `spread` degrees around the +x axis."""
    a0, a1 = spread
    pts = [(cx, cy)]
    n = spikes * 2
    for i in range(n + 1):
        deg = a0 + (a1 - a0) * i / n
        r = r_out if i % 2 == 0 else r_out * jag
        pts.append(pt(cx, cy, r, deg))
    return pts

def draw_wordmark(d):
    d.text((X0, YTOP), TEXT, font=font, fill=WHITE)

def finish(name, draw_fn):
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    draw_fn(d)
    draw_wordmark(d)
    png = os.path.join(OUT, name + ".png")
    im.save(png)
    print("PNG", png)
    return im

# --- A: flat half-burst behind G -------------------------------------------
def varA(d, fill=RED, outline_only=False):
    cy = bottom - th * 0.38
    pts = half_burst(g_right - 24, cy, 230, spikes=5, spread=(-78, 58), jag=0.55)
    if outline_only:
        d.line(pts[1:], fill=RED, width=15, joint="curve")
    else:
        d.polygon(pts, fill=fill)
finish("A_halfburst_red", lambda d: varA(d))
finish("D_halfburst_white", lambda d: varA(d, fill=WHITE))
finish("C_halfburst_outline", lambda d: varA(d, outline_only=True))

# --- B: floor burst on the baseline -----------------------------------------
def varB(d):
    cx, cy = g_right - 6, bottom - 4
    pts = half_burst(cx, cy, 240, spikes=4, spread=(-86, -2), jag=0.48)
    arc = pts[1:]
    d.polygon(arc + [(arc[-1][0], cy), (cx, cy)], fill=RED)
finish("B_floorburst", varB)

# --- E: shards only ----------------------------------------------------------
def shard_pts(cx, cy, ang, ln, half_w):
    a = math.radians(ang)
    tip = (cx + ln * math.cos(a), cy + ln * math.sin(a))
    px, py = -math.sin(a), math.cos(a)
    bx, by = cx + 18 * math.cos(a), cy + 18 * math.sin(a)
    return [(bx + half_w * px, by + half_w * py), tip, (bx - half_w * px, by - half_w * py)]

SHARDS = [(-52, 230, 15), (-24, 300, 18), (4, 280, 17), (30, 190, 14)]
def varE(d):
    cx, cy = g_right - 4, bottom - 55
    for ang, ln, hw in SHARDS:
        d.polygon(shard_pts(cx, cy, ang, ln, hw), fill=RED)
finish("E_shards", varE)

# --- SVGs (same geometry, text as Arial Black) ------------------------------
def svg_pts(pts):
    return " ".join(f"{x:.0f},{y:.0f}" for x, y in pts)

def write_svg(name, inner):
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">
  <rect width="{W}" height="{H}" fill="#111318"/>
  {inner}
  <text x="{X0}" y="{bottom}" font-family="Arial Black, Arial" font-weight="900" font-size="270" fill="#f5f5f5">SCHLAG</text>
</svg>'''
    p = os.path.join(OUT, name + ".svg")
    open(p, "w").write(svg)
    print("SVG", p)

ptsA = half_burst(g_right - 24, bottom - th * 0.38, 230, spikes=5, spread=(-78, 58), jag=0.55)
write_svg("A_halfburst_red", f'<polygon points="{svg_pts(ptsA)}" fill="#e63229"/>')
write_svg("D_halfburst_white", f'<polygon points="{svg_pts(ptsA)}" fill="#f5f5f5"/>')
write_svg("C_halfburst_outline", f'<polyline points="{svg_pts(ptsA[1:])}" fill="none" stroke="#e63229" stroke-width="15" stroke-linejoin="round" stroke-linecap="round"/>')

cx, cy = g_right - 6, bottom - 4
ptsB = half_burst(cx, cy, 240, spikes=4, spread=(-86, -2), jag=0.48)
write_svg("B_floorburst", f'<polygon points="{svg_pts(ptsB[1:] + [(ptsB[-1][0], cy), (cx, cy)])}" fill="#e63229"/>')

cx, cy = g_right - 4, bottom - 55
sh = ""
for ang, ln, hw in SHARDS:
    sh += f'<polygon points="{svg_pts(shard_pts(cx, cy, ang, ln, hw))}" fill="#e63229"/>\n  '
write_svg("E_shards", sh)

# --- contact sheet ------------------------------------------------------------
names = ["A_halfburst_red", "B_floorburst", "C_halfburst_outline", "D_halfburst_white", "E_shards"]
sheet = Image.new("RGB", (900, 5 * 390), (30, 32, 38))
sd = ImageDraw.Draw(sheet)
lf = ImageFont.truetype(FONT, 34)
for i, n in enumerate(names):
    im = Image.open(os.path.join(OUT, n + ".png")).resize((880, 330))
    y = i * 390
    sd.text((16, y + 4), n, font=lf, fill=(255, 220, 120))
    sheet.paste(im, (10, y + 48))
sheet.save(os.path.join(OUT, "contact_sheet.png"))
print("contact sheet done; g_right=", g_right, "bottom=", bottom, "text_w=", tw)
