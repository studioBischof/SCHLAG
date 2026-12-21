"""Re-trace the Gemini reference burst by eye (proportions relative to G):
large hollow spiky outline behind the G, tall spikes above the cap height,
far right, one lower spike drooping below/right. Single solid stroke in the
theme accent red #D93B3B (no double/gradient outline like the reference).

Outputs:
  SCHLAG_ref_like.png          exactly like the reference (unclipped)
  SCHLAG_ref_like_clipped.png  same shape, hard-clipped at the baseline
Re-run: python generate_ref_like.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.dirname(os.path.abspath(__file__))
W, H = 1800, 1000
BG = (17, 19, 24)
WHITE = (238, 240, 244)
RED = (0xD9, 0x3B, 0x3B)
FONT = r"C:\Windows\Fonts\arialbd.ttf"

font = ImageFont.truetype(FONT, 300)
X0, YTOP = 90, 330
_probe = ImageDraw.Draw(Image.new("RGB", (W, H)))
bbox = _probe.textbbox((X0, YTOP), "SCHLAG", font=font)
TW, HC = bbox[2] - bbox[0], bbox[3] - bbox[1]     # HC = cap height
BASELINE = bbox[3]
G_RIGHT = X0 + TW

# burst centre: just behind the G's right stem, mid-height
CX = G_RIGHT - HC * 0.02
CY = BASELINE - HC * 0.48

# Visible outline arc traced from the reference (units of cap height,
# dy negative = up), clockwise from behind the G's top arch around the
# right side to behind the G's bottom. The rest is hidden behind the G,
# exactly as in the reference. Open polyline, single solid stroke.
OFFSETS = [
    (-0.30, -0.35),                   # start, hidden in the G top arch
    (-0.58, -0.98), (-0.26, -0.62),   # NW tip, valley
    (-0.06, -1.28), ( 0.20, -0.66),   # tallest N tip, valley
    ( 0.46, -1.02), ( 0.36, -0.50),   # NE tip, valley
    ( 0.88, -0.72), ( 0.56, -0.30),   # ENE tip, valley
    ( 1.04, -0.10), ( 0.62,  0.06),   # E tip, valley
    ( 0.72,  0.45),                   # SE tip (droops below baseline)
    (-0.07,  0.28),                   # end, inside the G right stem (covered)
]
POLY = [(CX + dx * HC, CY + dy * HC) for dx, dy in OFFSETS]

def clip_polyline_runs(pts, y_max):
    """Runs of the polyline with y <= y_max (hard cut at the baseline)."""
    def cut(a, b):
        if b[1] == a[1]: return a
        t = (y_max - a[1]) / (b[1] - a[1])
        return (a[0] + t * (b[0] - a[0]), y_max)
    runs, run = [], []
    for p, q in zip(pts, pts[1:]):
        p_in, q_in = p[1] <= y_max, q[1] <= y_max
        if p_in and q_in:
            if not run: run = [p]
            run.append(q)
        elif p_in:
            if not run: run = [p]
            run.append(cut(p, q)); runs.append(run); run = []
        elif q_in:
            run = [cut(q, p), q]
        elif run:
            runs.append(run); run = []
    if run: runs.append(run)
    return [r for r in runs if len(r) > 1]

def render(name, runs):
    im = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(im)
    for run in runs:
        d.line(run, fill=RED, width=22, joint="curve")
    d.text((X0, YTOP), "SCHLAG", font=font, fill=WHITE)  # glyph covers the ends
    im.save(os.path.join(OUT, name))
    lines = "\n".join(
        '  <polyline points="%s" fill="none" stroke="#d93b3b" stroke-width="22" stroke-linejoin="round" stroke-linecap="round"/>'
        % " ".join(f"{x:.0f},{y:.0f}" for x, y in run) for run in runs)
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}">\n'
           f'  <rect width="{W}" height="{H}" fill="#111318"/>\n{lines}\n'
           f'  <text x="{X0}" y="{BASELINE}" font-family="Arial Black, Arial" font-weight="900" font-size="300" fill="#eef0f4">SCHLAG</text>\n</svg>')
    open(os.path.join(OUT, name.replace(".png", ".svg")), "w").write(svg)
    print(name, "baseline:", BASELINE, "runs:", len(runs))

render("SCHLAG_ref_like.png", [POLY])
render("SCHLAG_ref_like_clipped.png", clip_polyline_runs(POLY, BASELINE))
