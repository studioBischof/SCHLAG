"""Vectorised SCHLAG logo (template: Schlag_Logo_Vorlage.png, 261 x 129).

The red burst line was traced from the template with sub-pixel contour
extraction (alpha >= 0.5, 8x upsampled) and then rebuilt as a clean 28-point
polygon with sharp corners only: every long edge keeps its traced angle, and
each corner (outer spike, inner notch, valley) is the exact intersection of
its two adjacent edges. The former trace bevels/staircases and intermediate
points are gone, the bottom outer edge and the far-left near-vertical outer
edge run straight into their corner, and every spike is a single sharp tip.
The burst is a filled outline in the template colour #D93B3B (theme accent
red) with a KLANG-style directional echo: three stacked copies of the burst
shifted along the explosion direction (burst centroid -> big upper-right
spike tip, ~13 o'clock) at 38 %, 62 % and 100 % opacity. The copies are true
semi-transparent fills, so the 62 % copy overlapping the 38 % copy combines
to ~76 % alpha. The echo only extends outward in that direction.

The wordmark is the Roboto Black outline (Apache 2.0) in the template
position: baseline y = 84, pen start x = 19, 44.3 px, tracking +0.25 px.
Its original fill is #EEF0F4 (KLANG primary white).

Outputs (same folder):
  SCHLAG_burst_vector.svg       red burst only, transparent background
  SCHLAG_logo_vector.svg        full logo, transparent background
  SCHLAG_logo_vector_dark.svg   full logo on #16171B like the template

The PNG previews are rendered by the real JUCE vector code:
  SCHLAGRender.exe --logo preview/logo_vector/SCHLAG_logo_vector.png 4
  SCHLAGRender.exe --logo preview/logo_vector/SCHLAG_logo_vector_261.png 1
Re-run: python generate_vector_logo.py
"""
import os

OUT = os.path.dirname(os.path.abspath(__file__))

W, H = 261, 129
BG = "#16171B"
WHITE = "#EEF0F4"
RED = "#D93B3B"

# Burst outline in template coordinates (origin = top-left, x right, y down).
# 28 points, sharp corners only: each vertex is the intersection of the two
# straight edges meeting there (traced angles preserved, no bevels/steps).
# Mirrors kSchlagBurstPoints in src/ui/SchlagLogo.cpp.
BURST = [
    (201.76, 85.91), (200.31, 82.19), (208.14, 81.84), (201.16, 75.82),
    (221.73, 70.29), (201.09, 64.94), (208.19, 59.44), (199.81, 58.94),
    (210.69, 41.19), (190.87, 53.32), (190.31, 35.69), (183.56, 46.56),
    (179.06, 41.56), (178.69, 45.56), (175.12, 48.18), (176.31, 29.94),
    (182.31, 38.31), (195.12, 14.82), (195.94, 36.31), (202.19, 31.69),
    (201.44, 39.44), (228.99, 23.20), (211.19, 52.44), (226.06, 51.56),
    (214.44, 62.31), (242.90, 70.10), (213.69, 78.69), (225.06, 88.94),
]

# Directional echo layers in draw order (bottom to top): offset along the
# explosion direction (unit vector (0.5904, -0.8071) from the burst centroid
# to the upper-right spike tip (228.99, 23.20)) and fill opacity.
# Mirrors kSchlagEchoShift1/2 and kSchlagEchoAlpha1/2 in src/ui/SchlagLogo.cpp.
ECHO_LAYERS = [
    (2.83, -3.87, 0.38),
    (1.42, -1.94, 0.62),
    (0.0, 0.0, 1.0),
]

# Roboto Black "SCHLAG" glyph outlines in the same template coordinates.
# Mirrors kSchlagWordmarkCommands in src/ui/SchlagLogo.cpp.
WORDMARK = (
    "M37.62 75.63 Q37.62 73.96 36.45 73.03 Q35.27 72.10 32.30 71.11 "
    "Q29.34 70.11 27.46 69.18 Q21.34 66.18 21.34 60.92 Q21.34 58.30 22.86 56.30 "
    "Q24.39 54.30 27.18 53.19 Q29.97 52.07 33.45 52.07 Q36.85 52.07 39.54 53.28 "
    "Q42.23 54.50 43.72 56.73 Q45.22 58.97 45.22 61.85 L37.65 61.85 "
    "Q37.65 59.92 36.47 58.86 Q35.29 57.81 33.28 57.81 Q31.24 57.81 30.06 58.70 "
    "Q28.89 59.60 28.89 60.98 Q28.89 62.20 30.18 63.18 Q31.48 64.16 34.75 65.21 "
    "Q38.01 66.26 40.11 67.47 Q45.22 70.42 45.22 75.59 Q45.22 79.72 42.10 82.07 "
    "Q38.99 84.43 33.56 84.43 Q29.73 84.43 26.62 83.06 Q23.52 81.69 21.95 79.30 "
    "Q20.38 76.91 20.38 73.79 L28.00 73.79 Q28.00 76.32 29.31 77.52 "
    "Q30.62 78.72 33.56 78.72 Q35.44 78.72 36.53 77.91 Q37.62 77.10 37.62 75.63 Z "
    "M74.84 73.34 Q74.69 76.62 73.07 79.14 Q71.45 81.66 68.51 83.05 "
    "Q65.58 84.43 61.82 84.43 Q55.61 84.43 52.04 80.39 Q48.47 76.34 48.47 68.97 "
    "L48.47 67.41 Q48.47 62.78 50.08 59.31 Q51.70 55.84 54.72 53.94 "
    "Q57.75 52.05 61.73 52.05 Q67.47 52.05 70.95 55.07 Q74.43 58.09 74.91 63.39 "
    "L67.34 63.39 Q67.25 60.51 65.89 59.25 Q64.52 58.00 61.73 58.00 "
    "Q58.90 58.00 57.58 60.12 Q56.26 62.24 56.20 66.89 L56.20 69.12 "
    "Q56.20 74.16 57.46 76.32 Q58.73 78.48 61.82 78.48 Q64.44 78.48 65.82 77.25 "
    "Q67.21 76.02 67.29 73.34 Z "
    "M105.01 84.00 L97.46 84.00 L97.46 70.85 L86.27 70.85 L86.27 84.00 "
    "L78.68 84.00 L78.68 52.51 L86.27 52.51 L86.27 65.01 L97.46 65.01 "
    "L97.46 52.51 L105.01 52.51 Z "
    "M117.65 78.16 L130.87 78.16 L130.87 84.00 L110.06 84.00 L110.06 52.51 "
    "L117.65 52.51 Z "
    "M152.21 78.12 L141.80 78.12 L139.99 84.00 L131.87 84.00 L143.43 52.51 "
    "L150.56 52.51 L162.20 84.00 L154.05 84.00 Z "
    "M143.62 72.25 L150.39 72.25 L146.99 61.33 Z "
    "M190.53 80.11 Q188.78 82.05 185.40 83.24 Q182.03 84.43 178.00 84.43 "
    "Q171.82 84.43 168.12 80.65 Q164.42 76.86 164.16 70.11 L164.14 67.39 "
    "Q164.14 62.74 165.78 59.27 Q167.43 55.79 170.49 53.92 Q173.55 52.05 177.57 52.05 "
    "Q183.45 52.05 186.71 54.74 Q189.97 57.44 190.51 62.78 L183.20 62.78 "
    "Q182.81 60.14 181.51 59.02 Q180.21 57.89 177.83 57.89 Q174.98 57.89 173.42 60.31 "
    "Q171.86 62.74 171.84 67.24 L171.84 69.14 Q171.84 73.86 173.45 76.22 "
    "Q175.06 78.59 178.52 78.59 Q181.49 78.59 182.94 77.27 L182.94 72.38 "
    "L177.66 72.38 L177.66 67.17 L190.53 67.17 Z"
)


def burst_path(dx=0.0, dy=0.0):
    return " ".join(
        ("M" if i == 0 else "L") + f"{x + dx:.2f} {y + dy:.2f}"
        for i, (x, y) in enumerate(BURST)) + " Z"


def burst_svg():
    out = []
    for index, (dx, dy, opacity) in enumerate(ECHO_LAYERS):
        name = "burst" if index == len(ECHO_LAYERS) - 1 else f"burst-echo-{index + 1}"
        if opacity < 1.0:
            out.append(
                f'  <path id="{name}" d="{burst_path(dx, dy)}" fill="{RED}" '
                f'fill-opacity="{opacity:.2f}"/>\n')
        else:
            out.append(f'  <path id="{name}" d="{burst_path()}" fill="{RED}"/>\n')
    return "".join(out)


def write(name, body):
    svg = (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" '
        f'width="{W}" height="{H}">\n'
        f'  <title>SCHLAG logo (vector)</title>\n'
        f'{body}</svg>\n'
    )
    path = os.path.join(OUT, name)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)
    print("wrote", path)


def main():
    burst = burst_svg()
    word = (f'  <path id="wordmark" d="{WORDMARK}" fill="{WHITE}"/>\n')

    write("SCHLAG_burst_vector.svg", burst)
    write("SCHLAG_logo_vector.svg", burst + word)
    write(
        "SCHLAG_logo_vector_dark.svg",
        f'  <rect width="{W}" height="{H}" fill="{BG}"/>\n' + burst + word,
    )


if __name__ == "__main__":
    main()
