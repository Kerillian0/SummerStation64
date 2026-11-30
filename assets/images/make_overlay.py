#!/usr/bin/env python3
"""Pictures for the seasonal overlays (src/menu/overlay.c), drawn from scratch.

overlay_snow.png:  an 8 x 8 soft snowflake (a round dot, bright in the middle).
overlay_leaf.png:  a 16 x 16 leaf with a stem and a lighter middle vein.
overlay_petal.png: a 12 x 8 cherry petal with a notch at its tip.
overlay_rain.png:  a 4 x 32 raindrop streak, faint at the top, brightest at its foot.
overlay_bubble.png: a 16 x 16 bubble: a thin bright ring, a faint inside, a shine.
overlay_confetti.png: an 8 x 4 scrap of paper, slightly soft at its ends.
palm.png:          a 32 x 48 palm tree silhouette (the horizon effect, bg_effect.c), solid.
All white in 16 shades (built as I4): the menu tints them as it draws, and
the shade is also how see-through they are. Fireflies use the fairy's glow.
Run from assets/images (needs Pillow).
"""
import math
from PIL import Image, ImageDraw

K = 8   # drawn 8 times larger, then shrunk for soft edges


def shrink(img, w, h):
    return img.resize((w, h), Image.LANCZOS)


# Snow: a soft dot.
snow = Image.new("L", (8, 8), 0)
sp = snow.load()
for y in range(8):
    for x in range(8):
        d = math.hypot(x + 0.5 - 4, y + 0.5 - 4) / 4
        sp[x, y] = int(255 * max(0.0, 1.0 - d) ** 0.8)
snow.save("overlay_snow.png")

# Leaf: a pointed oval on a slant, a stem, a lighter vein.
big = Image.new("L", (16 * K, 16 * K), 0)
d = ImageDraw.Draw(big)
pts = []
for i in range(40):
    t = i / 39 * math.pi
    # along the leaf (0 at the stem, 1 at the tip), its half width
    a = i / 39
    w = math.sin(t) * 0.36
    pts.append((a, w))
outline = [(a, w) for a, w in pts] + [(a, -w) for a, w in reversed(pts)]
ang = math.radians(-40)
def place(a, w):
    x, y = (a - 0.5) * 13, w * 13
    return (8 + x * math.cos(ang) - y * math.sin(ang)) * K, (8 + x * math.sin(ang) + y * math.cos(ang)) * K
d.polygon([place(a, w) for a, w in outline], fill=210)
d.line([place(-0.08, 0), place(0.95, 0)], fill=255, width=K)
leaf = shrink(big, 16, 16)
leaf.save("overlay_leaf.png")

# Petal: a rounded teardrop with a small notch at the wide end.
big = Image.new("L", (12 * K, 8 * K), 0)
d = ImageDraw.Draw(big)
d.ellipse((1 * K, 1 * K, 11 * K, 7 * K), fill=230)
d.polygon([(10.6 * K, 3.2 * K), (12 * K, 4 * K), (10.6 * K, 4.8 * K), (9.6 * K, 4 * K)], fill=0)
d.ellipse((0, 2.6 * K, 2.4 * K, 5.4 * K), fill=0)
petal = shrink(big, 12, 8)
petal.save("overlay_petal.png")

# Rain: a thin streak, fading in from the top, soft at the sides.
rain = Image.new("L", (4, 32), 0)
rp = rain.load()
for y in range(32):
    along = (y + 0.5) / 32
    for x in range(4):
        across = 1.0 - abs(x + 0.5 - 2) / 2
        rp[x, y] = int(255 * (along ** 1.4) * max(0.0, across) ** 0.7)
rain.save("overlay_rain.png")

# Bubble: a ring brighter at its edge, a faint fill, and a small shine at the top left.
big = Image.new("L", (16 * K, 16 * K), 0)
d = ImageDraw.Draw(big)
d.ellipse((0.6 * K, 0.6 * K, 15.4 * K, 15.4 * K), fill=255)
d.ellipse((2.1 * K, 2.1 * K, 13.9 * K, 13.9 * K), fill=50)
d.ellipse((3.6 * K, 3.4 * K, 7.0 * K, 6.6 * K), fill=235)
bubble = shrink(big, 16, 16)
bubble.save("overlay_bubble.png")

# Confetti: a small strip of paper; the menu colors and tumbles it.
confetti = Image.new("L", (8, 4), 255)
cp = confetti.load()
for y in range(4):
    cp[0, y] = 200
    cp[7, y] = 200
confetti.save("overlay_confetti.png")

# Palm: a trunk leaning and curving up from the bottom, six fronds drooping from its top.
big = Image.new("L", (32 * K, 48 * K), 0)
d = ImageDraw.Draw(big)
crown = (19.0, 17.0)
pts_l, pts_r = [], []
for i in range(21):
    t = i / 20
    x = 13.0 + 6.0 * t + 2.5 * math.sin(t * math.pi)    # leaning right, a gentle bow
    y = 48.0 - t * (48.0 - crown[1])
    half = 2.2 - 1.0 * t
    pts_l.append(((x - half) * K, y * K))
    pts_r.append(((x + half) * K, y * K))
d.polygon(pts_l + list(reversed(pts_r)), fill=255)
for ang, length, droop in ((-175, 14, 11), (-145, 13, 12), (-105, 8, 6), (-70, 9, 7), (-35, 13, 12), (-5, 14, 11), (155, 9, 5)):
    a = math.radians(ang)
    leaf = []
    for i in range(13):
        t = i / 12
        x = crown[0] + math.cos(a) * length * t
        y = crown[1] + math.sin(a) * length * t + droop * t * t
        leaf.append((x, y, 2.4 * math.sin(t * math.pi) + 0.3))
    upper = [((x) * K, (y - w) * K) for x, y, w in leaf]
    lower = [((x) * K, (y + w) * K) for x, y, w in reversed(leaf)]
    d.polygon(upper + lower, fill=255)
d.ellipse(((crown[0] - 2.4) * K, (crown[1] - 2.4) * K, (crown[0] + 2.4) * K, (crown[1] + 2.4) * K), fill=255)
palm = shrink(big, 32, 48)
palm.save("palm.png")

print("overlay_snow.png 8x8, overlay_leaf.png 16x16, overlay_petal.png 12x8, overlay_rain.png 4x32, overlay_bubble.png 16x16, overlay_confetti.png 8x4, palm.png 32x48")
