#!/usr/bin/env python3
"""Draws the IonoTTY application icon into win/ionotty.ico.

Each size is drawn separately (4x supersampled), so the small sizes stay sharp.
Usage: python3 tools/make_icon.py [A|B|C|D] [out.ico] [preview_dir]
Design B (spectrum + waterfall) is the one in use; A, C, D are the other drafts."""
import math, sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

SS = 4
FONT = "/usr/share/fonts/opentype/inter/Inter-ExtraBold.otf"


def base(size, top, bot, radius=0.2):
    S = size * SS
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    grad = Image.new("RGBA", (S, S))
    gd = ImageDraw.Draw(grad)
    for y in range(S):
        t = y / (S - 1)
        c = tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3)) + (255,)
        gd.line([(0, y), (S, y)], fill=c)
    mask = Image.new("L", (S, S), 0)
    m = 0 if size <= 16 else S * 0.03
    ImageDraw.Draw(mask).rounded_rectangle([m, m, S - 1 - m, S - 1 - m], radius=S * radius, fill=255)
    img.paste(grad, (0, 0), mask)
    return img, S


def glow(layer, S, r):
    g = layer.filter(ImageFilter.GaussianBlur(S * r))
    return Image.alpha_composite(g, layer)


def ellipse_pts(cx, cy, a, b, ang, n=200):
    ca, sa = math.cos(ang), math.sin(ang)
    return [(cx + a * math.cos(t) * ca - b * math.sin(t) * sa,
             cy + a * math.cos(t) * sa + b * math.sin(t) * ca)
            for t in [2 * math.pi * i / n for i in range(n + 1)]]


def design_a(size):
    """XY tuning scope: crossed mark/space ellipses, green phosphor."""
    img, S = base(size, (20, 32, 44), (6, 12, 18))
    lay = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    c = S / 2
    if size > 24:
        d.ellipse([S * .14, S * .14, S * .86, S * .86], outline=(60, 110, 90, 255), width=max(SS, int(S * .012)))
        for k in (-1, 1):
            pass
        d.line([(S * .5, S * .16), (S * .5, S * .84)], fill=(40, 80, 64, 255), width=max(SS, int(S * .008)))
        d.line([(S * .16, S * .5), (S * .84, S * .5)], fill=(40, 80, 64, 255), width=max(SS, int(S * .008)))
    w = int(S * (0.075 if size <= 16 else 0.05 if size <= 32 else 0.04))
    a, b = S * .33, S * .085
    d.line(ellipse_pts(c, c, a, b, math.radians(45)), fill=(120, 255, 140, 255), width=w, joint="curve")
    d.line(ellipse_pts(c, c, a, b, math.radians(-45)), fill=(255, 210, 80, 255), width=w, joint="curve")
    img = Image.alpha_composite(img, glow(lay, S, .02))
    return img.resize((size, size), Image.LANCZOS)


def design_b(size):
    """Spectrum with two mark/space peaks over a waterfall."""
    img, S = base(size, (18, 40, 90), (6, 14, 36))
    d = ImageDraw.Draw(img)
    # waterfall lower part
    import random
    rnd = random.Random(3)
    y0 = S * .62
    rows = 6 if size <= 32 else 10
    for r in range(rows):
        y = y0 + (S * .3) * r / rows
        hgt = S * .3 / rows + 1
        for xi in range(24):
            x = S * .1 + S * .8 * xi / 24
            v = rnd.random() * .25
            for px in (.36, .64):
                v += math.exp(-((x / S - px) / .035) ** 2) * (.9 - r * .04)
            v = min(1, v)
            col = (int(255 * min(1, v * 1.6)), int(220 * v * v), int(60 + 120 * (1 - v)) if v < .5 else int(40 * v), 255)
            d.rectangle([x, y, x + S * .8 / 24 + 1, y + hgt], fill=col)
    # spectrum line
    pts = []
    for i in range(301):
        x = i / 300
        v = 0.04 + 0.02 * math.sin(i * 1.7) * (size > 32)
        for px in (.36, .64):
            v += .40 * math.exp(-((x - px) / .03) ** 2)
        pts.append((S * (.1 + .8 * x), y0 - S * .05 - S * v))
    w = int(S * (.07 if size <= 16 else .045 if size <= 32 else .028))
    lay = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(lay).line(pts, fill=(120, 230, 255, 255), width=w, joint="curve")
    img = Image.alpha_composite(img, glow(lay, S, .015))
    return img.resize((size, size), Image.LANCZOS)


def design_c(size):
    """Bold "TTY" with an FSK square wave underneath, warm orange."""
    img, S = base(size, (255, 140, 40), (220, 70, 20))
    d = ImageDraw.Draw(img)
    if size <= 16:
        f = ImageFont.truetype(FONT, int(S * .62))
        txt = "T"
    else:
        f = ImageFont.truetype(FONT, int(S * .36))
        txt = "TTY"
    bb = d.textbbox((0, 0), txt, font=f)
    tw, th = bb[2] - bb[0], bb[3] - bb[1]
    ty = S * (.12 if size <= 16 else .17)
    d.text(((S - tw) / 2 - bb[0], ty - bb[1]), txt, font=f, fill=(255, 255, 255, 255))
    # FSK wave
    bits = [1, 0, 1, 1, 0, 0, 1, 0] if size > 16 else [1, 0, 1, 0]
    x0, x1 = S * .12, S * .88
    yh, yl = S * .66, S * .82
    if size <= 16:
        yh, yl = S * .78, S * .92
    pts = []
    for i, bt in enumerate(bits):
        xa = x0 + (x1 - x0) * i / len(bits)
        xb = x0 + (x1 - x0) * (i + 1) / len(bits)
        y = yh if bt else yl
        pts += [(xa, y), (xb, y)]
    w = int(S * (.08 if size <= 16 else .05 if size <= 32 else .035))
    d.line(pts, fill=(40, 20, 10, 255), width=w, joint="curve")
    return img.resize((size, size), Image.LANCZOS)


def design_d(size):
    """Ionosphere: glowing layer arc, HF ray bouncing between ground and layer."""
    img, S = base(size, (10, 20, 60), (30, 60, 120))
    clip = img.getchannel("A")
    lay = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(lay)
    # ionosphere arc
    w_arc = int(S * (.10 if size <= 16 else .07))
    d.arc([-S * .4, S * .14, S * 1.4, S * 1.9], 200, 340, fill=(90, 220, 255, 255), width=w_arc)
    # ground arc (earth)
    d.pieslice([-S * .5, S * .78, S * 1.5, S * 2.6], 180, 360, fill=(40, 170, 90, 255))
    # ray
    def arcy(x):  # y of ionosphere arc inner edge
        cx, cy, r = S * .5, S * 1.02, S * .9 - w_arc / 2
        return cy - math.sqrt(max(0, r * r - (x - cx) ** 2))
    def gnd(x):
        cx, cy, r = S * .5, S * 1.69, S * 1.0
        return cy - math.sqrt(max(0, r * r - (x - cx) ** 2))
    xs = [S * .14, S * .32, S * .5, S * .68, S * .86] if size > 24 else [S * .14, S * .5, S * .86]
    pts = []
    for i, x in enumerate(xs):
        pts.append((x, gnd(x) if i % 2 == 0 else arcy(x)))
    wr = int(S * (.09 if size <= 16 else .06 if size <= 32 else .04))
    d.line(pts, fill=(255, 210, 70, 255), width=wr, joint="curve")
    if size > 32:
        r = S * .045
        x, y = pts[0]
        d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 210, 70, 255))
    img = Image.alpha_composite(img, glow(lay, S, .015))
    from PIL import ImageChops
    img.putalpha(ImageChops.multiply(img.getchannel("A"), clip))
    return img.resize((size, size), Image.LANCZOS)


DESIGNS = {"A": design_a, "B": design_b, "C": design_c, "D": design_d}
SIZES = [256, 64, 48, 40, 32, 24, 20, 16]

if __name__ == "__main__":
    import os
    key = sys.argv[1] if len(sys.argv) > 1 else "B"
    here = os.path.dirname(os.path.abspath(__file__))
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "..", "win", "ionotty.ico")
    imgs = [DESIGNS[key](s) for s in SIZES]
    imgs[0].save(out, format="ICO", sizes=[(s, s) for s in SIZES], append_images=imgs[1:])
    if len(sys.argv) > 3:
        for s, im in zip(SIZES, imgs):
            im.save(os.path.join(sys.argv[3], f"icon-{s}.png"))
