#!/usr/bin/env python3
"""Turn scanned manuals (PDFs) into the files the menu's manual reader opens.

    python3 assets/manuals/make_manuals.py <folder of PDFs> [output folder]

Default output: output/menu/manuals. Copy its files to sd:/menu/manuals/.
One file per game, named by its game code (NSME.pak), so the menu opens the
one it needs at once and single manuals can be added or taken away.

PDFs are named as No-Intro names games: "Super Mario 64 (USA).pdf". The code
comes from No-Intro's list (libretro-database, CC-BY-SA 4.0), fetched once
into build/. "NSME.pdf" works too. The scans themselves are the publishers':
they are never committed, and neither are the files made from them.

Needs Pillow and pypdfium2 (pip install pillow pypdfium2).

A scan of an open spread (wider than tall) is cut into its two pages. When
the first page is a spread it is the cover laid flat: its right half is the
front, its left half the back.

Layout (all numbers big-endian, as the N64 reads them):
  0      header: b"SS64MAN\\0", version 1, pages, record size 32, 0
  512    one record a page: offset, small width and height (2 + 2),
         big width and height (2 + 2), small picture's and big picture's
         place in the page (4 + 4), the page's size, 8 zeros
  ...    each page, on a 512-byte boundary: 256 colours (RGBA5551, shared),
         the small picture (the open booklet, at most 272 x 392), the big one
         (a page filling the screen's width, 576 wide), each padded to 512
"""

import concurrent.futures
import os
import re
import struct
import sys
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SECTOR = 512
VERSION = 1
RECORD = 32
SMALL_W, SMALL_H = 272, 392
BIG_W, BIG_H = 576, 944         # taller pages are made narrower
PAGES_MOST = 240
DAT = os.path.join(ROOT, "build", "no-intro-n64.dat")
DAT_URL = ("https://raw.githubusercontent.com/libretro/libretro-database/master/"
           "metadat/no-intro/Nintendo%20-%20Nintendo%2064.dat")
EXTRA = re.compile(r"reference card|operation card", re.I)     # a leaflet beside the manual
# Named otherwise in the list.
RENAMED = {
    "007 - goldeneye": "goldeneye 007",
    "wave race 64": "wave race 64 - kawasaki jet ski",
    "elmo's letter adventure": "sesame street - elmo's letter adventure",
    "gt64 - championship edition": "gt 64 - championship edition",
    "kobe bryant's nba courtside": "kobe bryant in nba courtside",
    "nfl quarterback club 2001": "nfl qb club 2001",
    "superman": "superman - the new superman aventures",
    "toy story 2": "toy story 2 - buzz lightyear to the rescue!",
}


def pad(data):
    return data.ljust((len(data) + SECTOR - 1) // SECTOR * SECTOR, b"\0")


def plain(name):
    """The name without its brackets, and its region."""
    title = re.sub(r"\s*\([^)]*\)", "", name).strip().lower()
    title = RENAMED.get(title, title)
    region = next((r for r in ("USA", "Europe", "Japan", "Australia") if re.search(rf"\([^)]*{r}", name)), "")
    return re.sub(r"[^a-z0-9]+", " ", title).strip(), region


def read_codes():
    if not os.path.exists(DAT):
        os.makedirs(os.path.dirname(DAT), exist_ok=True)
        with urllib.request.urlopen(DAT_URL, timeout=60) as answer:
            data = answer.read()
        with open(DAT, "wb") as f:
            f.write(data)
    with open(DAT, encoding="utf-8") as f:
        text = f.read()
    codes = {}
    for name, serial in re.findall(r'^\tname "([^"]+)"\n(?:\t(?!rom).*\n)*?\tserial "([0-9A-Z]{4})"', text, re.M):
        codes.setdefault(plain(name), serial)
    return codes


def code_of(name, codes):
    if re.fullmatch(r"[0-9A-Z]{4}", name):
        return name
    return codes.get(plain(name))


def fit(image, width, height):
    from PIL import Image
    scale = min(width / image.width, height / image.height)
    w = max(8, min(width, round(image.width * scale / 8) * 8))      # whole 8-byte rows, for the graphics chip
    h = max(1, min(height, round(image.height * scale)))
    return image.resize((w, h), Image.LANCZOS)


def pages_of(path):
    """The manual's pages in reading order."""
    import pypdfium2
    document = pypdfium2.PdfDocument(path)
    pages, last = [], None
    for i in range(len(document)):
        page = document[i]
        w, h = page.get_size()
        image = page.render(scale=2400 / max(w, h)).to_pil().convert("RGB")
        if w > h * 1.15:
            half = image.width // 2
            left = image.crop((0, 0, half, image.height))
            right = image.crop((image.width - half, 0, image.width, image.height))
            if i == 0 and len(document) > 1:
                pages.append(right)
                last = left
            else:
                pages += [left, right]
        else:
            pages.append(image)
    return pages + ([last] if last else [])


def pack(pages):
    from PIL import Image
    start = len(pad(bytes(SECTOR + RECORD * len(pages))))
    records, blobs, offset = b"", [], start
    for page in pages:
        big = fit(page, BIG_W, BIG_H).quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        small = fit(page, SMALL_W, SMALL_H).quantize(palette=big, dither=Image.Dither.NONE)
        colours = (big.getpalette() + [0] * 768)[:768]
        table = b"".join(struct.pack(">H", (colours[c] >> 3) << 11 | (colours[c + 1] >> 3) << 6 | (colours[c + 2] >> 3) << 1 | 1)
                         for c in range(0, 768, 3))
        small_bytes, big_bytes = pad(small.tobytes()), pad(big.tobytes())
        small_at, big_at = len(table), len(table) + len(small_bytes)
        blob = table + small_bytes + big_bytes
        records += struct.pack(">IHHHHIII8x", offset, small.width, small.height, big.width, big.height, small_at, big_at, len(blob))
        blobs.append(blob)
        offset += len(blob)
    header = b"SS64MAN\0" + struct.pack(">IIII", VERSION, len(pages), RECORD, 0)
    return pad(header) + pad(records) + b"".join(blobs)


def make(job):
    path, code, out = job
    pages = pages_of(path)
    if not 1 <= len(pages) <= PAGES_MOST:
        return f"skipped, {len(pages)} pages: {os.path.basename(path)}"
    data = pack(pages)
    target = os.path.join(out, code + ".pak")
    with open(target + ".tmp", "wb") as f:
        f.write(data)
    os.replace(target + ".tmp", target)
    return f"{code}.pak  {len(pages):3d} pages  {len(data) / 1e6:5.1f} MB  {os.path.basename(path)}"


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    source = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "output", "menu", "manuals")
    os.makedirs(out, exist_ok=True)
    codes = read_codes()
    jobs, seen = [], {}
    for name in sorted(os.listdir(source)):
        stem, kind = os.path.splitext(name)
        if kind.lower() != ".pdf":
            continue
        if EXTRA.search(stem):
            print(f"left out (a leaflet): {name}")
            continue
        code = code_of(stem, codes)
        if not code:
            print(f"left out (no game of this name): {name}")
        elif code in seen:
            print(f"left out ({code} already from {seen[code]}): {name}")
        else:
            seen[code] = name
            jobs.append((os.path.join(source, name), code, out))
    with concurrent.futures.ProcessPoolExecutor(max_workers=min(4, os.cpu_count() or 1)) as pool:
        for line in pool.map(make, jobs):
            print(line, flush=True)


if __name__ == "__main__":
    main()
