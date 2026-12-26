#!/usr/bin/env python3
"""The Settings help texts, taken out of src/menu/views/settings_menu.c into
rom:/settings_help.bin, so the menu keeps them in memory only while Settings
is open (src/menu/settings_help.h). The Makefile runs it.

    python3 assets/data/make_settings_help.py settings_menu.c settings_help.bin

The texts stay written beside their rows. The file: "SS64HLP1", then for each
row its name and its help, each ended by a zero byte, in the source's order.
"""
import re
import sys

MAGIC = b"SS64HLP1"
KINDS = r'\b(FEATURE|CHOICES|CHOICE|SWITCH|ACTION_INFO|ACTION|SLIDER|INFO)\('


def unescaped(text):
    return text.replace('\\"', '"').replace("\\n", "\n").replace("\\\\", "\\")


def rows(source):
    """Each row's kind, name, help text and all its arguments."""
    for m in re.finditer(KINDS, source):
        if source[source.rfind("\n", 0, m.start()) + 1:m.start()].startswith("#define"):
            continue
        i = j = m.end()
        depth = 1
        while depth:
            c = source[j]
            if c == '"':
                j += 1
                while source[j] != '"':
                    j += 2 if source[j] == "\\" else 1
            elif c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
            j += 1
        args = source[i:j - 1]
        strings = list(re.finditer(r'"((?:[^"\\]|\\.)*)"', args))
        if len(strings) < 2:
            continue
        k = len(strings) - 1      # the help: the last run of joined string pieces
        while k > 0 and re.fullmatch(r"\s*", args[strings[k - 1].end():strings[k].start()]):
            k -= 1
        if k == 0:
            continue
        yield m.group(1), unescaped(strings[0].group(1)), unescaped("".join(s.group(1) for s in strings[k:])), args


def main():
    source = open(sys.argv[1], encoding="utf-8").read()
    out, names = bytearray(MAGIC), set()
    for kind, name, text, args in rows(source):
        if name in names:
            sys.exit(f"make_settings_help: two rows are named \"{name}\"; the menu finds a help text by its row's name")
        names.add(name)
        out += name.encode() + b"\0" + text.encode() + b"\0"
    if len(names) < 100:
        sys.exit(f"make_settings_help: only {len(names)} rows found in {sys.argv[1]}")
    with open(sys.argv[2], "wb") as f:
        f.write(out)


if __name__ == "__main__":
    main()
