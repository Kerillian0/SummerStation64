#!/usr/bin/env python3
"""Draws the hint buttons after the N64 controller's own: button_icons.png.

Nothing here is a photo or anyone else's artwork: every shape is drawn by the
code below; the letters are the menu's own font (assets/fonts/Firple-Bold.ttf).

    python3 make_button_icons.py

Each strip 20 pixels high, in full color with soft edges (RGBA32, about
16 KB in memory once a hint is drawn; only the one in use is loaded). The menu cuts each button out of it by
the table this prints (BUTTON_ICONS in src/menu/games_ui.c): keep the two in
step.

  A, B      the blue and green buttons, lit from above
  C         the four yellow C buttons, as they sit on the pad
  START     the round red button, with an S
  Z         the trigger under the pad
  L, R      the shoulder buttons ("L R" is the two side by side)
  D-Pad     the cross, the arms in use lit: left-right, up-down, all four
  C pairs   the C buttons with left-right or up-down lit, the others dimmed

Two strips, the same table:
  button_icons.png       full detail, for an HDMI mod, the Analogue 3D or the
                         M64 in 480i
  button_icons_240p.png  each icon shrunk to 10 lines and every line given
                         twice, for a CRT TV or 240p. At 240p the console
                         shows only every other line of the menu's 480, so an
                         icon with 20 different lines lost half its edge rows
                         on a CRT (START looked cut off, 2026-12-22); with each
                         line doubled, whichever lines show, the whole icon
                         does. (On a CRT in 480i, one-line details flicker.)
The menu picks one by Settings > Console > TV & Video (games_ui.c).
"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, '..', 'fonts', 'Firple-Bold.ttf')
H = 20          # the hints' badge height (BADGE_HEIGHT)
SS = 8          # drawn this many times larger, then shrunk: soft edges

BLUE, GREEN, YELLOW, RED, GREY = (0x1C, 0x54, 0xD8), (0x14, 0x94, 0x34), (0xE8, 0xB4, 0x10), (0xCC, 0x20, 0x28), (0x8C, 0x8C, 0x96)
INK = (0x24, 0x24, 0x2A)        # letters on the grey buttons
UNLIT = (0x6A, 0x5C, 0x30)      # C buttons not in use


def font(px):
    return ImageFont.truetype(FONT, int(px * SS))


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


def canvas(w):
    return Image.new('RGBA', (w * SS, H * SS), (0, 0, 0, 0))


def finish(img):
    w, h = img.size
    return img.resize((w // SS, h // SS), Image.LANCZOS)


def letter(d, box, s, px, fill=(255, 255, 255)):
    f = font(px)
    l, t, r, b = d.textbbox((0, 0), s, font=f)
    x0, y0, x1, y1 = box
    d.text(((x0 + x1 - (r - l)) / 2 - l, (y0 + y1 - (b - t)) / 2 - t), s, font=f, fill=fill)


def disc(color, mark):
    """A round button: a darker rim, the face lit from above, a soft shine."""
    img = canvas(H)
    d = ImageDraw.Draw(img)
    s = H * SS
    d.ellipse((0, 0, s - 1, s - 1), fill=shade(color, 0.62))
    d.ellipse((SS, SS, s - 1 - SS, s - 1 - SS), fill=color)            # an even rim: a thicker one below read as cut off
    d.ellipse((s * 0.28, s * 0.14, s * 0.62, s * 0.36), fill=shade(color, 1.35))
    letter(d, (0, 0, s, s), mark, 13)
    return finish(img)


def c_buttons(lit=('up', 'left', 'right', 'down')):
    """The four C buttons; those not in use (lit) dimmed."""
    w = 22
    img = canvas(w)
    d = ImageDraw.Draw(img)
    u, r = SS, 4.6 * SS
    for name, (cx, cy) in zip(('up', 'left', 'right', 'down'), ((11, 4.6), (4.6, 10), (17.4, 10), (11, 15.4))):
        face = YELLOW if name in lit else UNLIT
        d.ellipse((cx * u - r, cy * u - r, cx * u + r, cy * u + r), fill=shade(face, 0.62))
        d.ellipse((cx * u - r + u * 0.8, cy * u - r + u * 0.8, cx * u + r - u * 0.8, cy * u + r - u * 0.8), fill=face)
    return finish(img)


def shoulder(mark):
    w = 20
    img = canvas(w)
    d = ImageDraw.Draw(img)
    s = SS
    d.rounded_rectangle((0, 3 * s, w * s - 1, (H - 2) * s - 1), radius=4 * s, fill=shade(GREY, 0.62))
    d.rounded_rectangle((s, 4 * s, w * s - 1 - s, (H - 3) * s - 1), radius=3.4 * s, fill=GREY)
    letter(d, (0, 3 * s, w * s, (H - 2) * s), mark, 12, fill=INK)
    return finish(img)


def trigger():
    w = 16
    img = canvas(w)
    d = ImageDraw.Draw(img)
    s = SS
    d.rounded_rectangle((s, 0, (w - 1) * s, H * s - 1), radius=5 * s, fill=shade(GREY, 0.62))
    d.rounded_rectangle((2 * s, s, (w - 2) * s, (H - 1) * s), radius=4 * s, fill=GREY)
    letter(d, (s, 0, (w - 1) * s, H * s), 'Z', 13, fill=INK)
    return finish(img)


def dpad(arms):
    img = canvas(H)
    d = ImageDraw.Draw(img)
    s, a, e = SS, 8, 0.9 * SS
    lo, hi = (H / 2 - a / 2) * s, (H / 2 + a / 2) * s
    d.rectangle((lo, 0, hi, H * s - 1), fill=shade(GREY, 0.5))
    d.rectangle((0, lo, H * s - 1, hi), fill=shade(GREY, 0.5))
    d.rectangle((lo + e, lo + e, hi - e, hi - e), fill=shade(GREY, 0.8))
    faces = {'up': (lo + e, e, hi - e, lo + e), 'down': (lo + e, hi - e, hi - e, H * s - e),
             'left': (e, lo + e, lo + e, hi - e), 'right': (hi - e, lo + e, H * s - e, hi - e)}
    for k, box in faces.items():
        d.rectangle(box, fill=(0xF4, 0xF4, 0xF4) if k in arms else shade(GREY, 0.8))
    return finish(img)


ICONS = [
    ('A', disc(BLUE, 'A')),
    ('B', disc(GREEN, 'B')),
    ('C', c_buttons()),
    ('START', disc(RED, 'S')),
    ('Z', trigger()),
    ('L', shoulder('L')),
    ('R', shoulder('R')),
    ('LR_PAD', dpad(['left', 'right'])),
    ('UD_PAD', dpad(['up', 'down'])),
    ('ALL_PAD', dpad(['up', 'down', 'left', 'right'])),
    ('C_LR', c_buttons(['left', 'right'])),
    ('C_UD', c_buttons(['up', 'down'])),
]

if __name__ == '__main__':
    width = sum(icon.width for _, icon in ICONS)
    detail = Image.new('RGBA', (width, H), (0, 0, 0, 0))
    lines = Image.new('RGBA', (width, H), (0, 0, 0, 0))
    x = 0
    print('BUTTON_ICONS (name, x, width):')
    for name, icon in ICONS:
        detail.paste(icon, (x, 0))
        lines.paste(icon.resize((icon.width, H // 2), Image.BOX).resize((icon.width, H), Image.NEAREST), (x, 0))    # 240p: lines in pairs
        print(f'    {{ "{name}", {x}, {icon.width} }},')
        x += icon.width
    detail.save(os.path.join(HERE, 'button_icons.png'))
    lines.save(os.path.join(HERE, 'button_icons_240p.png'))
    print(f'button_icons.png, button_icons_240p.png: {width} x {H}')
