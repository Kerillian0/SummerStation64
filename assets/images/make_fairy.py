#!/usr/bin/env python3
"""Draws the menu assistant's own fairies (assistant.c), from scratch by the
code below: Vee, a glowing orb with two pale wings, then a butterfly, a wisp
and a dragonfly.

Needs Pillow (in the dev container: sudo apt-get install python3-pil).
Run it from this folder:

    python3 make_fairy.py

fairy.png: two 40 x 40 pictures side by side (wings up, wings down), in
shades of white with soft edges (IA16 in the menu: 6.4 KB). Each pixel says
how close to white it is: the menu paints it in the player's fairy colour
(Settings > Console > Assistant > My Assistants > Fairy Color), its darkest parts the colour
itself and its heart white. Loaded only while the assistant is on screen.

fairy_butterfly.png, fairy_wisp.png, fairy_dragonfly.png: the same for the
others.

glow.png: a 32 x 32 soft round glow in 256 shades (I8, 1 KB), tinted and
drawn behind every fairy, Navi and Tatl too.

sparkle.png: a 16 x 16 four-pointed star with a soft glow, white in 16
shades (128 bytes), tinted by the menu: the sparkles where a new line
sweeps in while the assistant chats (Showy).
"""
import math

from PIL import Image, ImageDraw, ImageFilter

SIZE = 40
SCALE = 8
WING = 215      # how white the wings are (0: the fairy's colour, 255: white)


def frame(wings_up):
    """One picture: luminance = whiteness, alpha = coverage."""
    big = SIZE * SCALE
    c = big / 2

    # Two wings, as long ellipses tilted up or down from the middle.
    wings = Image.new("LA", (big, big), (0, 0))
    tilt = -28 if wings_up else 18
    for side in (-1, 1):
        wing = Image.new("LA", (big, big), (0, 0))
        ImageDraw.Draw(wing).ellipse([c - 7 * SCALE, c - 3 * SCALE, c + 7 * SCALE, c + 3 * SCALE], fill=(WING, 170))
        wing = wing.rotate(-tilt * side, center=(c, c))
        dx = int(side * 9 * SCALE)
        dy = int((-3 if wings_up else 1) * SCALE)
        moved = Image.new("LA", (big, big), (0, 0))
        moved.paste(wing, (dx, dy), wing)
        wings = Image.alpha_composite(wings.convert("RGBA"), moved.convert("RGBA")).convert("LA")

    # The body: an orb in the fairy's colour, white at its heart.
    body = Image.new("LA", (big, big), (0, 0))
    bp = body.load()
    radius = 7 * SCALE
    for y in range(big):
        for x in range(big):
            d = math.hypot(x - c, y - c) / radius
            if d < 1.0:
                bp[x, y] = (int(255 * (1 - d ** 1.5)), 255)

    out = Image.alpha_composite(wings.convert("RGBA"), body.convert("RGBA").filter(ImageFilter.GaussianBlur(SCALE * 0.6)))
    return out.resize((SIZE, SIZE), Image.LANCZOS).convert("LA")


sheet = Image.new("LA", (SIZE * 2, SIZE), (0, 0))
sheet.paste(frame(True), (0, 0))
sheet.paste(frame(False), (SIZE, 0))
sheet.save("fairy.png")
print(f"fairy.png: two {SIZE} x {SIZE} pictures")

# The glow behind a fairy: bright in the middle, fading to nothing.
GLOW = 32
glow = Image.new("L", (GLOW, GLOW), 0)
gp = glow.load()
for y in range(GLOW):
    for x in range(GLOW):
        d = math.hypot(x + 0.5 - GLOW / 2, y + 0.5 - GLOW / 2) / (GLOW / 2)
        gp[x, y] = int(255 * max(0.0, 1.0 - d) ** 2.0)
glow.save("glow.png")
print(f"glow.png: {GLOW} x {GLOW}")


# The sparkle: a four-pointed star (two thin diamonds crossed) over a soft glow.
SPARK = 16
big = SPARK * SCALE
c = big / 2
spark = Image.new("L", (big, big), 0)
sp = spark.load()
for y in range(big):
    for x in range(big):
        dx, dy = abs(x - c) / c, abs(y - c) / c
        glow = max(0.0, 1.0 - math.hypot(dx, dy) * 1.6) ** 2
        star = 1.0 if (dx + dy * 6 < 1.0 or dy + dx * 6 < 1.0) else 0.0
        sp[x, y] = int(255 * min(1.0, star + glow))
spark = spark.resize((SPARK, SPARK), Image.LANCZOS).point(lambda v: (v // 17) * 17)
spark.save("sparkle.png")
print(f"sparkle.png: {SPARK} x {SPARK}")


# The other fairies. Their shapes are placed in the picture's pixels from its
# middle (-20 to 20), drawn SCALE times larger and shrunk.
N, K = SIZE, SCALE
B = N * K
def clip(v): return 0.0 if v < 0 else 1.0 if v > 1 else v
def px(v): return (v + 20) * K

class Pic:
    def __init__(s): s.p = Image.new("L", (B, B), 0); s.a = Image.new("L", (B, B), 0)      # whiteness times coverage, coverage
    def put(s, mask, white, alpha=1.0, soft=0.35):
        m = mask.filter(ImageFilter.GaussianBlur(soft * K)).point(lambda v: int(v * alpha + .5))
        if callable(white):
            w = Image.new("L", (B, B), 0); q = w.load(); x0, y0, x1, y1 = m.getbbox()
            for y in range(y0, y1):
                for x in range(x0, x1): q[x, y] = int(255 * clip(white((x + .5) / K - 20, (y + .5) / K - 20)))
        else: w = Image.new("L", (B, B), int(255 * white))
        s.p = Image.composite(w, s.p, m); s.a = Image.composite(Image.new("L", (B, B), 255), s.a, m)
    def small(s):
        p, a = s.p.resize((N, N), Image.LANCZOS), s.a.resize((N, N), Image.LANCZOS)
        l = Image.new("L", (N, N)); l.putdata([min(255, round(v * 255 / c)) if c else 0 for v, c in zip(p.getdata(), a.getdata())])
        return Image.merge("LA", [l, a])
def blank(): return Image.new("L", (B, B), 0)
def poly(pts):
    im = blank(); ImageDraw.Draw(im).polygon([(px(x), px(y)) for x, y in pts], fill=255); return im
def ell(x, y, cx, cy, rx, ry, deg=0):
    t = math.radians(deg); dx, dy = x - cx, y - cy
    return math.hypot((dx * math.cos(t) + dy * math.sin(t)) / rx, (-dx * math.sin(t) + dy * math.cos(t)) / ry)
def E_(cx, cy, rx, ry, deg=0):
    t = math.radians(deg)
    return poly([(cx + rx * math.cos(a) * math.cos(t) - ry * math.sin(a) * math.sin(t), cy + rx * math.cos(a) * math.sin(t) + ry * math.sin(a) * math.cos(t))
                 for a in (i * math.pi / 36 for i in range(72))])
def dots(list_):
    im = blank(); d = ImageDraw.Draw(im)
    for x, y, r in list_: d.ellipse([px(x - r), px(y - r), px(x + r), px(y + r)], fill=255)
    return im
def curve(p0, p1, p2, w0, w1, n=60):
    return dots([((1-t)**2*p0[0] + 2*t*(1-t)*p1[0] + t*t*p2[0], (1-t)**2*p0[1] + 2*t*(1-t)*p1[1] + t*t*p2[1], w0 + (w1-w0)*t) for t in (i / n for i in range(n + 1))])

def butterfly(f):
    p = Pic(); k = 1.0 if f == 0 else .62
    for s in (-1, 1):
        for cx, cy, rx, ry, deg in ((8.6, -5.2, 9.2, 6.4, -38), (6.4, 7.2, 6.4, 4.9, 42)):
            e = (s * cx * k, cy, rx * (k * .5 + .5), ry * (1 if f == 0 else .92), s * deg * (1 if f == 0 else 1.25))
            p.put(E_(*e), lambda x, y: .95 if ell(x, y, *e) > .78 else .12 + .4 * ell(x, y, *e), .93)
            p.put(E_(s * cx * k * 1.12, cy * 1.05, rx * .26 * k, ry * .30), .95, .9)
        tip = s * 5 * (k * .4 + .6)
        p.put(curve((s * .4, -6), (s * 1.5, -12), (tip, -14), .42, .42), .9); p.put(E_(tip, -14, 1.1, 1.1), 1)
    p.put(E_(0, .5, 1.8, 7.6), 1.0); return p
def wisp(f):
    p = Pic(); w = 1 if f == 0 else -1
    p.put(dots([(w * 3.4 * math.sin(t * 4.1) * t ** 1.1, 8 - 25 * t, 8.6 * (1 - t) ** .78 + .35) for t in (i / 119 for i in range(120))]),
          lambda x, y: .95 * (1 - clip(ell(x, y, 0, 7, 9.5, 12)) ** 1.3), .95, .6)
    for s, yy, r in ((-1, -2 - 2 * w, 1.5), (1, -5 + 2 * w, 1.15), (-1, -9 + w, .8)): p.put(E_(s * (9.4 - r), yy, r, r * 1.25), .7, .85)
    for s in (-1, 1): p.put(E_(s * 3.0, 6.2, 1.25, 2.1), 0.0)
    return p
def dragonfly(f):
    p = Pic(); up = f == 0
    for s in (-1, 1):
        for y0, dg, ln in ((-5, -26 if up else -4, 18), (-2.4, 8 if up else 26, 15.6)):
            t = math.radians(dg); e = (s * math.cos(t) * ln * .52, y0 + math.sin(t) * ln * .52, ln * .52, 2.7, s * dg)
            p.put(E_(*e), lambda x, y: .98 if ell(x, y, *e) > .74 else .55, .80)
    b = 1.2 if up else -1.2
    for i in range(7):
        t = i / 6; p.put(E_(b * math.sin(t * 2.2), 1 + 15.5 * t, 1.75 - .75 * t, 1.75), .75 if i % 2 == 0 else .12)
    p.put(E_(0, -3.4, 2.7, 4.0), lambda x, y: .12 + .5 * clip(-(y + 1) / 6))
    p.put(E_(0, -9.4, 3.5, 3.5), lambda x, y: 1 - clip(ell(x, y, 0, -9.4, 3.5, 3.5)) ** 2, soft=.5)
    for s in (-1, 1): p.put(E_(s * 2.7, -10.4, 1.7, 2.0), 0.0)
    return p


for name, draw in (("butterfly", butterfly), ("wisp", wisp), ("dragonfly", dragonfly)):
    sheet = Image.new("LA", (N * 2, N), (0, 0))
    for f in (0, 1):
        sheet.paste(draw(f).small(), (f * N, 0))
    sheet.save(f"fairy_{name}.png")
    print(f"fairy_{name}.png: two {N} x {N} pictures")
