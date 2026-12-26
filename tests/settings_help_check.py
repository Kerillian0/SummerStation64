#!/usr/bin/env python3
"""Every Settings help text must fit its panel (settings_menu.c, draw_help_box()).

The panel's text box is 548 px wide and holds 5 lines of the body font
(Firple Bold 15 px, monospaced: 9.23 px a letter, 19 px a line); the menu
drops whatever doesn't fit. On/off rows get a one-line note under their
help, and so do rows shared by every player (shown with 2+ profiles), so
those may have 4 lines of help. Run by tests/run.sh.
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, "assets", "data"))
from make_settings_help import rows     # noqa: E402  (the same rows the menu's help file is made of)

WIDTH = 548
ADVANCE = 9.234375
LINES = 5


def wrapped_lines(text):
    lines = 0
    for paragraph in text.split("\n"):
        used, count = 0.0, 1
        for word in paragraph.split(" "):
            width = len(word) * ADVANCE
            if used == 0:
                used = width
            elif used + ADVANCE + width <= WIDTH:
                used += ADVANCE + width
            else:
                count, used = count + 1, width
        lines += count
    return lines


source = open(os.path.join(ROOT, "src", "menu", "views", "settings_menu.c")).read()
checked = failed = 0
for kind, name, help_text, args in rows(source):
    shared = any(o in args for o in ("OPTION_FONT,", "OPTION_AVATAR_SHAPE", "OPTION_CONSOLE_TYPE", "default_folder"))
    note = 1 if kind in ("FEATURE", "SWITCH", "CHOICE") or shared else 0
    checked += 1
    needed = wrapped_lines(help_text) + note
    if needed > LINES:
        failed += 1
        print(f"settings help: \"{name}\" needs {needed} lines, the panel holds {LINES}")
print(f"settings help: {checked} rows, {failed} too long")
sys.exit(1 if failed else 0)
