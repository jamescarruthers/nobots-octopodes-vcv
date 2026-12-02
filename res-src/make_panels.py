#!/usr/bin/env python3
"""Build the VCV Rack panel SVGs from the Octopodes print artwork.

The print file (octopodes_PRINT.ai) holds four 4HP panels: COUNT, DIVIDE,
SHIFT and ADC. Its text and logo are already outlines, so this script copies
them across. The red drill circles are dropped; the dot strip and the hatched
output area are redrawn as plain shapes, because Rack's SVG renderer
(nanosvg) supports neither clip paths nor text. The fifth panel, DAC, is the
ADC panel with a new title and the hatching moved to its two outputs.

Usage:
    python3 make_panels.py --font /path/to/Brother-1816-ExtraBold.otf

Needs: pdftocairo (poppler), lxml, fontTools. The font is used only for the
DAC title; it is not part of this repository (its licence forbids that).
"""
import argparse
import math
import os
import re
import subprocess
import tempfile

from lxml import etree
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.boundsPen import BoundsPen

HERE = os.path.dirname(os.path.abspath(__file__))
RES = os.path.join(HERE, "..", "res")
SVGNS = "{http://www.w3.org/2000/svg}"

PT = 25.4 / 72.0            # millimetres per point
PANEL_W = 20.32             # 4HP in Rack
PANEL_H = 128.5
X_OFF = (PANEL_W - 56.69 * PT) / 2   # the print panel is 20.0 mm; centre it

INK = "#1d1d1b"
LED_RING = "#bdbdbd"

# Layout of the print file, in points (origin top left).
JACK_ROWS = [130.013 + i * 27.7483 for i in range(8)]
OUT_X = 38.937
HATCH_R = 11.15
HATCH_PITCH = 2.607         # perpendicular distance between hatch lines
HATCH_W = 0.497
DOT_D = 1.17
SCREWS = [(21.144, 9.074), (21.144, 354.430)]
LEDS_X = 14.730
LED_D = 14.09

PAGES = {"Count": 0, "Divide": 1, "Shift": 2, "Adc": 3}


def mm(x, y):
    return x * PT + X_OFF, y * PT


def fmt(v):
    s = "%.3f" % v
    s = s.rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


# --- reading the print file -------------------------------------------------

def parse_matrix(tr):
    if not tr:
        return (1, 0, 0, 1, 0, 0)
    m = re.match(r"matrix\(([^)]*)\)", tr)
    if not m:
        raise ValueError("unsupported transform " + tr)
    return tuple(float(v) for v in re.split(r"[ ,]+", m.group(1).strip()))


def mul(a, b):
    a0, a1, a2, a3, a4, a5 = a
    b0, b1, b2, b3, b4, b5 = b
    return (a0 * b0 + a2 * b1, a1 * b0 + a3 * b1,
            a0 * b2 + a2 * b3, a1 * b2 + a3 * b3,
            a0 * b4 + a2 * b5 + a4, a1 * b4 + a3 * b5 + a5)


def transform_d(d, m):
    """Apply matrix m to an M/L/C/Z path, then convert points to mm."""
    a, b, c, dd, e, f = m
    out = []
    tokens = re.findall(r"[MLCZ]|-?[\d.]+(?:e-?\d+)?", d)
    nums = []
    for tok in tokens + ["M"]:
        if tok in "MLCZ":
            for i in range(0, len(nums), 2):
                x, y = nums[i], nums[i + 1]
                X, Y = mm(a * x + c * y + e, b * x + dd * y + f)
                out.append(fmt(X) + " " + fmt(Y))
            nums = []
            out.append(tok)
        else:
            nums.append(float(tok))
    s = " ".join(out[:-1])
    return re.sub(r"\s+", " ", s).strip()


def path_bbox(d, m):
    a, b, c, dd, e, f = m
    vals = [float(v) for v in re.findall(r"-?[\d.]+(?:e-?\d+)?", d)]
    xs = [a * vals[i] + c * vals[i + 1] + e for i in range(0, len(vals), 2)]
    ys = [b * vals[i] + dd * vals[i + 1] + f for i in range(0, len(vals), 2)]
    return min(xs), min(ys), max(xs), max(ys)


def artwork_paths(svg_root, page):
    """Return [(kind, d_mm, bbox_pt)] for text and logo on one page."""
    pg = svg_root.findall(".//" + SVGNS + "page")[page]
    found = []

    def walk(el, m, clipped):
        m = mul(m, parse_matrix(el.get("transform")))
        clipped = clipped or el.get("clip-path") is not None
        if el.tag == SVGNS + "path" and not clipped:
            fill = el.get("fill") or "none"
            if fill != "none" and not el.get("stroke"):
                bb = path_bbox(el.get("d"), m)
                if bb[3] < 17.0:
                    kind = "dots"           # redrawn below
                elif bb[1] > 340.0:
                    kind = "logo"
                else:
                    kind = "text"
                found.append((kind, transform_d(el.get("d"), m), bb))
        for ch in el:
            walk(ch, m, clipped)

    walk(pg, (1, 0, 0, 1, 0, 0), False)
    seen, unique = set(), []
    for item in found:               # the logo is drawn twice in the file
        if item[1] not in seen:
            seen.add(item[1])
            unique.append(item)
    return unique


# --- drawing ----------------------------------------------------------------

def dots():
    """Staggered dot strip across the top of the panel."""
    out = []
    rows = [3.700, 5.925, 8.210, 10.430, 12.725, 14.945]
    pitch = 3.2425
    for i, y in enumerate(rows):
        x = 0.565 + (pitch / 2 if i % 2 else 0)
        while x < 56.69:
            if all(math.hypot(x - sx, y - sy) > 6.0 for sx, sy in SCREWS):
                X, Y = mm(x, y)
                out.append('<circle cx="%s" cy="%s" r="%s"/>'
                           % (fmt(X), fmt(Y), fmt(DOT_D / 2 * PT)))
            x += pitch
    return '<g fill="%s">%s</g>' % (INK, "".join(out))


def clip_line_to_stadium(c, p0, p1, r):
    """Clip the line x + y = c (a 45 degree hatch line, y down) to the
    stadium around segment p0-p1 with radius r. Returns two points or None."""
    # Parametrise the line as (t, c - t). The stadium is convex, so the
    # intersection is one interval: union of the intervals for the two end
    # circles and the rectangle between them.
    ts = []

    def circle(cx, cy):
        # (t-cx)^2 + (c-t-cy)^2 = r^2
        k = c - cy
        A = 2.0
        B = -2 * cx - 2 * k
        C = cx * cx + k * k - r * r
        disc = B * B - 4 * A * C
        if disc >= 0:
            s = math.sqrt(disc)
            ts.extend([(-B - s) / (2 * A), (-B + s) / (2 * A)])

    circle(*p0)
    circle(*p1)
    # Rectangle: axis aligned between the circle centres, width 2r across.
    (x0, y0), (x1, y1) = p0, p1
    if abs(x1 - x0) < 1e-9:      # vertical stadium
        xmin, xmax = x0 - r, x0 + r
        ymin, ymax = min(y0, y1), max(y0, y1)
    else:                        # horizontal stadium
        xmin, xmax = min(x0, x1), max(x0, x1)
        ymin, ymax = y0 - r, y0 + r
    lo, hi = max(xmin, c - ymax), min(xmax, c - ymin)
    if lo <= hi:
        ts.extend([lo, hi])
    if len(ts) < 2:
        return None
    a, b = min(ts), max(ts)
    if b - a < 1e-6:
        return None
    return (a, c - a), (b, c - b)


def hatch(p0, p1, r=HATCH_R):
    xs = [p0[0] - r, p1[0] + r]
    ys = [p0[1] - r, p1[1] + r]
    cmin, cmax = min(xs) + min(ys), max(xs) + max(ys)
    step = HATCH_PITCH * math.sqrt(2)
    c = math.floor(cmin / step) * step
    segs = []
    while c <= cmax:
        seg = clip_line_to_stadium(c, p0, p1, r - HATCH_W / 2)
        if seg:
            (ax, ay), (bx, by) = seg
            A, B = mm(ax, ay), mm(bx, by)
            segs.append("M%s %sL%s %s" % (fmt(A[0]), fmt(A[1]),
                                          fmt(B[0]), fmt(B[1])))
        c += step
    return ('<path fill="none" stroke="%s" stroke-width="%s" '
            'stroke-linecap="butt" d="%s"/>'
            % (INK, fmt(HATCH_W * PT), "".join(segs)))


def screw_holes():
    out = []
    for x, y in SCREWS:
        X, Y = mm(x, y)
        out.append('<circle cx="%s" cy="%s" r="2.05" fill="#f4f4f4"/>'
                   '<circle cx="%s" cy="%s" r="1.6" fill="url(#hole)"/>'
                   % (fmt(X), fmt(Y), fmt(X), fmt(Y)))
    return "".join(out)


def led_rings():
    out = []
    for y in JACK_ROWS:
        X, Y = mm(LEDS_X, y)
        out.append('<circle cx="%s" cy="%s" r="%s" fill="url(#ring)"/>'
                   % (fmt(X), fmt(Y), fmt(LED_D / 2 * PT)))
    return "".join(out)


def font_title(font_path, text, centre_x_pt, baseline_pt, cap_pt):
    font = TTFont(font_path)
    gs = font.getGlyphSet()
    cmap = font.getBestCmap()
    scale = cap_pt / font["OS/2"].sCapHeight
    names = [cmap[ord(ch)] for ch in text]
    kern = {}
    if "GPOS" in font:
        kern = gpos_pairs(font)
    advances, x = [], 0.0
    for i, g in enumerate(names):
        advances.append(x)
        x += gs[g].width
        if i + 1 < len(names):
            x += kern.get((g, names[i + 1]), 0)
    # Centre on the ink, not on the advance widths.
    lo, hi = None, None
    for g, ax in zip(names, advances):
        b = BoundsPen(gs)
        gs[g].draw(b)
        if b.bounds:
            lo = ax + b.bounds[0] if lo is None else min(lo, ax + b.bounds[0])
            hi = ax + b.bounds[2] if hi is None else max(hi, ax + b.bounds[2])
    x0 = centre_x_pt - (lo + hi) / 2 * scale
    paths = []
    for g, ax in zip(names, advances):
        pen = SVGPathPen(gs, ntos=fmt)
        # font units -> mm, flipping y
        tx, ty = mm(x0 + ax * scale, baseline_pt)
        s = scale * PT
        gs[g].draw(TransformPen(pen, (s, 0, 0, -s, tx, ty)))
        paths.append('<path d="%s"/>' % pen.getCommands())
    return '<g fill="%s">%s</g>' % (INK, "".join(paths))


def gpos_pairs(font):
    """Collect simple pair kerning (format 1 only) from GPOS."""
    pairs = {}
    gpos = font["GPOS"].table
    if not gpos.LookupList:
        return pairs
    for lookup in gpos.LookupList.Lookup:
        for st in lookup.SubTable:
            if st.LookupType == 9:
                st = st.ExtSubTable
            if getattr(st, "LookupType", None) != 2 or st.Format != 1:
                continue
            for first, ps in zip(st.Coverage.glyphs, st.PairSet):
                for pvr in ps.PairValueRecord:
                    v = pvr.Value1
                    if v is not None and getattr(v, "XAdvance", None):
                        pairs.setdefault((first, pvr.SecondGlyph), v.XAdvance)
    return pairs


DEFS = """<defs>
<linearGradient id="bg" x1="0" y1="0" x2="1" y2="0">
<stop offset="0" stop-color="#e6e6e6"/><stop offset="0.5" stop-color="#f6f6f6"/>
<stop offset="1" stop-color="#e2e2e2"/></linearGradient>
<radialGradient id="hole" cx="0.5" cy="0.5" r="0.5">
<stop offset="0" stop-color="#000000"/><stop offset="0.8" stop-color="#1a1a1a"/>
<stop offset="1" stop-color="#555555"/></radialGradient>
<radialGradient id="ring" cx="0.5" cy="0.5" r="0.5">
<stop offset="0.6" stop-color="#9a9a9a"/><stop offset="0.85" stop-color="#d8d8d8"/>
<stop offset="1" stop-color="#8a8a8a"/></radialGradient>
</defs>"""


def panel(body):
    return ('<?xml version="1.0" encoding="UTF-8"?>\n'
            '<svg xmlns="http://www.w3.org/2000/svg" width="%smm" height="%smm" '
            'viewBox="0 0 %s %s">\n%s\n'
            '<rect x="0" y="0" width="%s" height="%s" fill="url(#bg)"/>\n'
            '<rect x="0.1" y="0.1" width="%s" height="%s" fill="none" '
            'stroke="#a8a8a8" stroke-width="0.2"/>\n%s\n</svg>\n'
            % (fmt(PANEL_W), fmt(PANEL_H), fmt(PANEL_W), fmt(PANEL_H), DEFS,
               fmt(PANEL_W), fmt(PANEL_H), fmt(PANEL_W - 0.2),
               fmt(PANEL_H - 0.2), body))


def build(svg_root, name, page, title=None, font=None):
    items = artwork_paths(svg_root, page)
    parts = [dots(), screw_holes(), led_rings()]
    if name == "Dac":
        # Outputs are UNI and BI; hatch them, leave the bit inputs plain.
        parts.append(hatch((14.801, 88.718), (41.583, 88.718)))
    else:
        parts.append(hatch((OUT_X, JACK_ROWS[0]), (OUT_X, JACK_ROWS[-1])))
    text = []
    title_box = None
    for kind, d, bb in items:
        if kind == "dots":
            continue
        is_title = kind == "text" and bb[3] < 40.0
        if is_title:
            title_box = bb if title_box is None else (
                min(title_box[0], bb[0]), min(title_box[1], bb[1]),
                max(title_box[2], bb[2]), max(title_box[3], bb[3]))
            if title:
                continue
        text.append('<path d="%s"/>' % d)
    parts.append('<g fill="%s">%s</g>' % (INK, "".join(text)))
    if title:
        # Match the cap height and baseline of the title being replaced.
        # Measured on the flat-topped "D" of the ADC title.
        cap_top, baseline = 24.29, 31.45
        parts.append(font_title(font, title, 56.69 / 2, baseline,
                                baseline - cap_top))
    out = os.path.join(RES, name + ".svg")
    with open(out, "w") as f:
        f.write(panel("\n".join(parts)))
    print("wrote", os.path.relpath(out))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--font", required=True,
                    help="Brother 1816 ExtraBold .otf, for the DAC title")
    ap.add_argument("--art", default=os.path.join(HERE, "octopodes_PRINT.ai"))
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        svg = os.path.join(tmp, "art.svg")
        subprocess.run(["pdftocairo", "-svg", args.art, svg], check=True)
        root = etree.parse(svg).getroot()
    for name, page in PAGES.items():
        build(root, name, page)
    build(root, "Dac", PAGES["Adc"], title="DAC", font=args.font)


if __name__ == "__main__":
    main()
