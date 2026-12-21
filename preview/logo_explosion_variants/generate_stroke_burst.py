"""Render SCHLAG + explosion stroke burst from the given normalized coords.

Outer/inner star taken verbatim from the spec (y in [-1,0], 0 = baseline).
Theme colours: text primaryWhite #EEF0F4, highlight/accent red #D93B3B.
Burst bounds anchored at the G: x = gRight - width*0.22, bottom = baseline.

Outputs:
  SCHLAG_stroke_burst.png            clean logo (no subtitle)
  SCHLAG_stroke_burst_subtitle.png   same + subtitle below the baseline,
                                     showing the free space under the burst
Re-run: python generate_stroke_burst.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.dirname(os.path.abspath(__file__))
W, H = 1800, 900
BG = (17, 19, 24)
WHITE = (238, 240, 244)      # #EEF0F4
RED = (0xD9, 0x3B, 0x3B)     # #D93B3B theme accent red
GRAY = (152, 157, 166)       # label gray
FONT = r"C:\Windows\Fonts\arialbd.ttf"
FONT_SUB = r"C:\Windows\Fonts\arialbd.ttf"

OUTER = [(0.00,-0.14),(0.24,-0.58),(0.31,-0.43),(0.46,-0.96),(0.55,-0.52),
         (0.72,-0.78),(0.68,-0.44),(0.94,-0.62),(0.77,-0.30),(1.00,-0.24),
         (0.74,-0.12),(0.88,-0.02),(0.56,-0.04),(0.42,-0.16),(0.22,-0.03),
         (0.00,-0.14)]
INNER = [(0.18,-0.22),(0.33,-0.42),(0.38,-0.33),(0.48,-0.64),(0.53,-0.38),
         (0.63,-0.52),(0.60,-0.33),(0.74,-0.43),(0.64,-0.24),(0.77,-0.20),
         (0.58,-0.13),(0.45,-0.22),(0.31,-0.12),(0.18,-0.22)]

im = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(im)

font = ImageFont.truetype(FONT, 300)
X0, YTOP = 90, 250
bbox = d.textbbox((X0, YTOP), "SCHLAG", font=font)
tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
baseline = bbox[3]
g_right = X0 + tw

# burst bounds: bottom = baseline, anchored overlapping the G's right edge.
# The normalized coords span a square (x 0..1, y -1..0), so keep bw == bh.
bh = th * 1.14
bw = bh
bx = g_right - bw * 0.22
by = baseline - bh

def map_pt(nx, ny):
    tY = max(0.0, min(1.0, 1.0 + ny))
    return (bx + nx * bw, by + tY * bh)

for star in (OUTER, INNER):
    pts = [map_pt(nx, ny) for nx, ny in star]
    assert all(ny <= 0.0 for _, ny in star)
    d.line(pts, fill=RED, width=13, joint="curve")

d.text((X0, YTOP), "SCHLAG", font=font, fill=WHITE)
im.save(os.path.join(OUT, "SCHLAG_stroke_burst.png"))

# variant: inner star filled instead of stroked (spec allows either)
im2 = Image.new("RGB", (W, H), BG)
d2 = ImageDraw.Draw(im2)
d2.polygon([map_pt(nx, ny) for nx, ny in INNER], fill=RED)
d2.line([map_pt(nx, ny) for nx, ny in OUTER], fill=RED, width=13, joint="curve")
d2.text((X0, YTOP), "SCHLAG", font=font, fill=WHITE)
im2.save(os.path.join(OUT, "SCHLAG_stroke_burst_innerfill.png"))

# subtitle variant: proves the space below the baseline is free
sub_font = ImageFont.truetype(FONT_SUB, 44)
sub = "D R U M   S Y N T H E S I Z E R"
# letter-spaced manually via spaces above; anchor under the G/burst area
d.text((g_right - 430, baseline + 55), sub, font=sub_font, fill=GRAY)
im.save(os.path.join(OUT, "SCHLAG_stroke_burst_subtitle.png"))
print(f"baseline={baseline} burst=({bx:.0f},{by:.0f},{bw:.0f}x{bh:.0f}) g_right={g_right} deepest_y={max(map_pt(*p)[1] for p in OUTER):.1f}")
