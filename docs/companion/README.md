# SummerStation64 Companion

One web page, `index.html`, with ten tabs: **Theme Maker**, **Card Prep**,
**Hacks**, **Missing Metadata**, **Collections**, **Clips**, **Sounds**,
**Pictures** (profile pictures), **Cheats** and **Guide**. Published with GitHub Pages from this folder
(Settings > Pages: branch `summerstation`, folder `/docs`), at
`https://kerillian0.github.io/SummerStation64/companion/`. Each tab has its
own address: `#themes`, `#prep`, `#hacks`, `#art`, `#coll`, `#clips`, `#sounds`, `#pics`, `#cheats`, `#guide` (and `#guide-setup`,
`#guide-themes`, `#guide-themes-console`, `#guide-menu`, `#guide-profiles`, `#guide-hardware`, `#guide-tools`, `#guide-help`).

Markup, styles and scripts are all in the one file, with no build step, except
`vadpcm.js`: the Sounds tab's VADPCM encoder for button sounds, a port of the
codec in libdragon's audioconv64 (by Dietrich Epp). It is under the Mozilla
Public License 2.0 like the code it comes from, so it stays a file of its own
with that notice. The page also opens straight from disk in a browser (keep
`vadpcm.js` beside it; without it, button sounds are written uncompressed).

`pdfjs/` is Mozilla's pdf.js (Apache License 2.0), unchanged, for the Manuals
step under Card Prep; it is loaded only when that step makes a file. A page
opened from disk loads it from the published page.

## Theme Maker

Designs a theme for the menu with a preview of its 640x480 screens and exports
a `theme.ini` (or a share code that can be pasted back in). On GitHub Pages,
"Save as file" downloads `theme.ini`; inside a claude.ai page it uses the
host's save prompt (the old published copy:
https://claude.ai/artifact/HxMPCpbZTSRZURJfWswAma).

When a feature switch or a color key is added to the menu, add it here too:

- `FRAME_KEYS` / `FRAME_INI` for `[colors]` keys.
- `FEATURES` for `[features]` keys. The order of that list is the bit order in
  share codes, so only ever add to the end, and keep a dropped switch in place
  with `retired: true` (`frame_borders` is bit 3). The first eight fit in a v2 code;
  later ones need v3, which has room for sixteen. Fifteen are used. Leave out
  switches that are personal habits and not part of a look.
- `PRESETS` starts with the six themes built into the menu (Midnight, the
  default, first); keep them the same as `src/menu/builtin_themes.c`.
- `BG_TYPES` for background types (two bits in a share code: all four used).
- The preview (`drawTopbar`, `drawGames`, `drawFolders`, `drawHints`) uses the
  console's own layout numbers from `games_ui.c`, `browser.c` and
  `folders_ui.c`. When the menu's layout changes, change them here too.
- The ocean background (`drawOcean`) is the same sums as `theme.c`.

The `theme.ini` keys are read by `src/menu/theme_parse.c`; the share code
formats are written and read by `encodeTheme()` / `decodeTheme()`.

## Card Prep

Checks every game on the SD card against No-Intro's Nintendo 64 list and
writes `menu/verified.txt`, which the menu reads for its dump check marks
(`src/menu/dump_check.c`).

1. The player picks the card's top folder (Chrome and Edge can then save onto
   it; other browsers read it and offer the file as a download).
2. The list is downloaded from
   [libretro-database](https://github.com/libretro/libretro-database)
   (CC-BY-SA 4.0) when the page opens, or loaded from a `.dat` file.
3. Every `.z64`, `.v64` and `.n64` (not in `menu/` or `saves/`) is put in the
   console's byte order and its CRC-32 worked out. Nothing leaves the browser.
4. `menu/verified.txt`: the line `verified 1`, then one line per game:

```
<path key> <size> <crc32> <result> <No-Intro name>
5f3a9c21 8388608 3ce60709 V Super Mario 64 (USA)
```

- **path key**: FNV-1a of the full path as the menu writes it
  (`sd:/N64(US)/Game.z64`), the same sum as `path_key()` in
  `src/menu/game_index.c`.
- **result**: `V` a known good dump, `M` a game the list knows but not this
  file, `U` a game the list doesn't know (homebrew, prototypes).

A second run reuses the CRC of every file whose path and size are unchanged.

### The Manuals step

Under Card Prep (`#manuals`): turns a player's own PDFs into the files of the
menu's manual reader, `menu/manuals/<game code>.pak`, the same files as
`assets/manuals/make_manuals.py` makes (the layout is described there; the
menu reads it in `src/menu/manual_pak.c`). Nothing is uploaded.

- `manualPak` (the script `manualLogic`) holds the sums: which sheets are
  spreads, the order of the pages, the shrinking, the 256 colours, the file,
  and which game a file name belongs to (No-Intro's list, or a code such as
  `NSME.pdf`). Web workers run that same script, so it may not use the page.
  Tested by `tests/manuals_tab_test.js`, whose files `manual_pak_test.c`
  then reads with the menu's own code.
- The scans come from the Internet Archive's
  [Nintendo 64 Manuals](https://archive.org/details/Nintendo64Manuals_201812):
  the step lists the ones for the games on the card (each game's code, else the
  US version's) and downloads those a player ticks, one at a time, from
  archive.org's `/cors/` address, which other sites' pages may use. PDFs of
  their own work too. No scan is kept in this repository or on the page.
- pdf.js draws each sheet at twice the size kept. Chrome and Edge can save
  each manual onto the card as it is done. Every browser can put them in
  `manuals-for-sd-card.zip`, whose `menu` folder is dragged onto the card
  (a second zip is begun past 1 GB).

## Hacks

Gives a hack a game code of its own, so the menu shows it with its own name,
cover and description instead of those of the game it was made from (see
`src/menu/hack_games.h`).

1. The player picks the card's top folder. Each game's code is read from its
   header; `menu/hacks.txt`, `menu/verified.txt` and the hack folders already
   on the card (`menu/metadata/X/...`) are read too.
2. Games that share a code with another file are listed (or every game).
3. For the chosen file: name, maker, release date, players, short and full
   description, a code (suggested: X, two letters from the name, E; codes
   already on the card are refused) and a cover, cut in the browser to the
   pack's size (158x112, or 112x158 for a tall box).
4. Saving writes each hack's folder (`metadata.ini`, `description.txt`,
   `boxart_front.png`), then `menu/hacks.txt`:

```
hacks 1
; size crc32 code file name   (a CRC of 0: match by file name and size)
16777216 3b780fd0 XMLE Legend of Zelda, The Missing Link (U) (V1.3).z64
```

The CRC is the same as Card Prep's (the console's byte order), taken from
`verified.txt` when it has the file, otherwise worked out. Browsers that
can't write to the card get a `.zip` (stored, no packing) to unzip onto it.
Removing a hack takes its line out of `hacks.txt` and leaves its folder.

**Known hacks (work in progress).** Step 3 offers a list of popular hacks
(`assets/data/popular_hacks.txt`: one `[Name]` block each with its base game,
a fixed code, maker, year, players, Expansion Pak and real-N64 notes, and the
words its file names usually hold). A file whose name holds an entry's words,
made from the same game, gets that entry suggested; choosing one fills in the
name, maker, players and code. The page holds a copy of the list (so it works
opened from disk): after changing the list run
`python3 scripts/embed_popular_hacks.py`; the tests check the two match. The
compatibility notes are still being checked, and the page says so.

## Missing Metadata (`#art`)

Fills in what the menu's own check (Settings > Library > Find Missing Metadata)
found missing, listed in `menu/missingart.txt`: one line per game, tab-separated:
its folder under `menu/metadata/`, kind (game, hack, homebrew), what it lacks
(front, back, top, cartridge, description, date, developer) and its file. For
each game the page offers only what is missing: pictures chosen from the
player's own files (the front and back cut to the cover's size like the Hacks
tab's, the top label and cartridge fitted inside 158 x 158), the developer,
the release date and a description (written to `description.txt`, with the
start of it as `short-desc`). An existing `metadata.ini` keeps everything
else; a developer keeps the publisher after its `|`.

Everything goes in the folder with the region letter (`N/S/M/E`), the only
one the menu reads details from. If the game was using the folder without
the letter (`N/S/M`, with no single-region folders beside it), its files are
copied along, or the menu would stop finding them. Homebrew shares its game
code with unrelated games, so its pictures go in `homebrew/<title>/` and its
details in `Game.metadata.ini` beside its file (the only place Game info reads
them for homebrew), with the description as a longer `short-desc` (the menu
keeps 255 characters of a value). Pictures and details baked
into the menu file are not on the list (they count as there).

Emulator games (NES, SNES, Game Boy, Game Boy Color: `src/menu/retro.c`) and
64DD disks are not in the menu's report, so the page finds them itself. A
disk's ID is read from its image as `src/menu/disk_info.c` does (the first
four bytes of system block 14, else 15; 85 sectors of 232 bytes a block),
and its folder is the ID's (`D/M/P/J`, else the one without the region
letter), as for cartridges. For both, a missing description (no
`description.txt` and no `short-desc`), `release-date` or `author` is
offered too, written as for cartridges. A system filter shows one system
at a time. Both are looked for in the Games tab's folders
(`menu/config.ini` and `menu/gamefolders.txt`, read as the Collections tab
does). An emulator game's folder is `menu/metadata/<nes|snes|gb|gbc>/<file
name without extension>/`, with `boxart_front.png`, `boxart_back.png`,
`boxart_spine.png`, `gamepak_front.png` and `gamepak_back.png`; its pictures
keep their own shape (fitted inside 158 x 158), since each system's box has a
different one. A disk takes a front and a back, cut like an N64 box. Art
baked into the menu file is not known to the page for these, so a disk
whose cover is only baked is listed as missing it.

Two buttons fill details in by themselves, only for what a game lacks and
never over what the player typed; nothing is written until Save:
- **libretro** (CC-BY-SA 4.0): `metadat/developer`, `releaseyear`,
  `releasemonth`, `genre` and `maxusers` for NES, SNES, Game Boy and Game Boy
  Color, fetched at run time, matched by each file's CRC-32 (as it is, and
  without an iNES or SNES copier header), else by its No-Intro name.
- **LaunchBox**: the player's own `Metadata.zip` (or the `Metadata.xml` in
  it) from the LaunchBox Games Database, read as a stream (the .zip
  unpacked with `DecompressionStream`), keeping only the platforms wanted.
  Games are matched by name (`matchName()`: no brackets, articles, case,
  accents or punctuation) within their platform, LaunchBox's alternate names
  (`GameAlternateName`, after the games in the file) included; failing that,
  by the main title (before " - " or ":", `mainName()`) when only one game
  fits (`launchboxMatch()`). Game Boy and Game Boy Color are searched
  together (`ALSO_LISTED`), here and for libretro, whose name fallback uses
  `matchName()` too. It adds descriptions and covers N64 and 64DD too. LaunchBox publishes no terms for reuse, so it is never
  fetched by the page or bundled; the page says so.
Genre and player counts are written as `genre` and `num-players`, which the
64DD and Retro Game info screens show (`src/menu/game_info_more.c`).

## Collections

Edits the player's own collections in `menu/collections.txt`, the file the
console's Collections tab keeps (`src/menu/my_collections.h`): `collections 1`,
then a `= Name` line per collection followed by its games, each as its file
from the top of the card (`N64(US)/Game.z64`). The console shows the last
collection in the file first, so the page lists them that way and a new one
goes at the end. Limits as on the console: 32 collections, 128 games, names of
28 bytes.

The games offered are those of the console's Games tab: the files with a game
extension directly in the start folder (`default_directory` in
`menu/config.ini`) and in each folder of `menu/gamefolders.txt`, named with
the folder as those files spell it. A game in a collection that is no longer
there (renamed or moved) is shown as missing, with a button to drop them all;
hidden games (`menu/hidden.txt`) are marked. The console reads the file at
start-up.

## Clips

Turns a clip recorded on the console (Settings > System > Record Clip,
`src/menu/clip.c`) into an animated GIF. A clip is a folder
`menu/clips/clipNNNN/` of `frameNNNN.png` with a `clip.txt` (`clip 1`, then
`fps`, `frames`, `size`). The page samples colors from every frame and makes
one palette of 255 by median cut (index 255 is see-through), maps each frame
to it (nearest color, remembered per 15-bit color), and writes a GIF89a with
its own LZW encoder: frames after the first keep only the rectangle that
changed, with unchanged pixels see-through, and a frame with no change adds
its time to the one before. Delays are in hundredths of a second, rounded so
the whole clip keeps its speed (15 a second: 7, 7, 6, ...). Options: size,
first and last frame, loop. Tested in Node with the GIFs decoded by Pillow
(`tests/clips_tab_test.js`, `tests/clips_gif_check.py`).

## Guide

Plain HTML in the `#guide` tab: SD card setup, hardware, tools and
troubleshooting. Keep it in step with the menu's own wording (menu entries
and settings are named exactly as on the console).

## Tests

There is no browser in the dev container. `sh tests/run.sh` runs the Theme
Maker's share codes, Card Prep's working code (between `// --- logic` and
`// --- end logic ---`), the Hacks tab's (`// --- hacks logic`), the Missing Metadata
tab's (`// --- art logic`), the Collections tab's (`// --- collections logic`) and the Sounds tab's
(`// --- sounds logic`, with `vadpcm.js` checked byte for byte against audioconv64) in Node.js, taken straight out of this page. The parts
that need a browser (the preview, picking a folder, saving) are checked by
opening the page.
