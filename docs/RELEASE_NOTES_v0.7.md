# SummerStation64 v0.7

<p align="center">
  <b>☀️ A themeable game menu for the SummerCart64, built on a real N64 and a CRT. ☀️</b><br>
  <img src="https://img.shields.io/badge/SummerCart64-menu-f2b134" alt="SummerCart64 menu">
  <img src="https://img.shields.io/badge/runs%20on-4MB%20%26%208MB-3fa34d" alt="Runs on 4MB and 8MB">
  <img src="https://img.shields.io/badge/licence-AGPL--3.0-1c54d8" alt="Licence AGPL-3.0">
</p>

**v0.7** is about your games: finding them, reading about them and playing
them. See them as a **grid** or standing on a **shelf**, with new ones still
in their **shrink wrap**. **Game info has tabs**, for notes, saves, cheats
and the **game's manual**, and opens much faster. **Cheats for 377 games**
are built in. The **Folders tab** shows what's in a folder before you open
it, **Simple Mode** hands the console to guests and kids, and a **hack** goes
from patch file to its own cover in one go.

New here? Everything earlier releases brought (themes, overlays, Vee, the
setup wizard, the box opening, up to four players, title logos and video
previews) is in the **[v0.6](RELEASE_NOTES_v0.6.md)** and
**[v0.5 release notes](RELEASE_NOTES_v0.5.md)**.

> [!TIP]
> **Quick start:** from the Assets below, copy **`sc64menu.n64`** to the top
> folder of your SD card, and unzip
> **`SummerStation64-v0.7-Covers-Logos-and-Clips.zip`** there too (box art,
> title logos and preview clips). Switch on.

> [!NOTE]
> **Coming from v0.6?** Copy the new `sc64menu.n64` over the old one. That's
> all: the box art file (`menu/art.pak`) hasn't changed. From v0.5 or
> earlier, unzip the new pack too. Your settings, profiles, favorites,
> collections and saves all stay, and the menu **backs up your settings by
> itself** at the first start. **What's New** then lists the changes; A on one
> takes you to its setting.

---

## ✨ New in v0.7

### 🗃️ New ways to see your games
- **Grid** (**Look > Style > Cover Layout**): nine covers at once. The D-Pad
  or stick moves one cover, C-left and C-right turn a page.
- **Shelf**, in the same place: 12 games side by side with their spines out,
  the selected one's cover and facts above. It reads best in 480i or on an
  N64 with an HDMI mod.
- **Shrink wrap** (**Games > Library**): a game new to your card stays in its
  plastic until you play it. With **Game Start** on **Box Opens**, the wrap
  peels off the first time.
- **The Folders tab, redesigned:** icons, and a panel beside the list with a
  folder's covers and how many games it holds, a game's cover, or a file's
  kind and size. The plain list is still there (**Games > Files > Folders
  Layout**).
- **Retro games on the Games tab**, if you want them there (**Games > Library
  > Shown on Games...**).
- **Showcase** (**Console > Clock & Idle > Attract Style**): left alone, the
  menu shows one random game at a time, with its box, its clip and a few
  facts.

### 📖 Game info
- **Tabs down the side:** Overview, Details, Saves, Notes and Cheats. Up and
  down pick one, A goes in, B comes out, and START plays from anywhere.
- **Two layouts** (**Look > Game Info > Layout**): **Box**, with the game's 3D
  box floating beside the tabs, or **Hero**, with a big cover.
- **Notes:** up to 200 characters a game, for each player.
- **Your Ocarina of Time save at a glance:** name, hearts, medallions, stones
  and Gold Skulltulas, without starting the game.
- **Accessory badges** drawn as the real Paks.

### 📕 Game manuals
- **Read a game's manual** on its info page, as a booklet with turning pages
  and three steps of zoom.
- The Companion's **[Card Prep](https://kerillian0.github.io/SummerStation64/companion/#prep)**
  gets them onto your card: tick your games and it downloads the scans from
  the Internet Archive, or use PDFs of your own.

### 🎯 Cheats, built in
- **Cheats for 377 games**, up to 50 each: on Game info's Cheats tab, **Add
  cheats...** and tick the ones you want. They match your game's exact
  version, and need the Expansion Pak.

### 🔓 Simple Mode
- **For guests, kids and parties** (**Console > Controls > Simple Mode...**):
  only the games you tick, from any system. A starts one at once; Settings,
  Options and the other tabs are out of reach, also after switching off. Hold
  **L + R + Z** for three seconds to leave.

### 🛠️ Hacks, from patch to cover
- The Companion's **[Hacks tab](https://kerillian0.github.io/SummerStation64/companion/#hacks)**
  puts a `.bps`, `.xdelta`, `.ips` or `.aps` patch onto **your own copy** of
  the original game, corrects its checksum and saves it to your card.
- Then give the hack its **name, details and every picture** in the same
  place. The menu shows it as a game of its own, with its own cartridge.
- A hack **keeps its cover** when you update it to a new version.

### 🙋 Make it yours
- **Up to eight assistants** (**Console > Assistant > My Assistants...**),
  each with its own name, color, mood and way of moving. New ones can be a
  butterfly, a wisp or a dragonfly, and a theme can bring its own.
- **Menu Font** (**Console > TV & Video**): Firple as before, or Lexend.
- **Profile pictures from a manual's page**, and pictures on the card can be
  renamed (**Games > Profiles > Profile Picture**).
- **Spinning Logo:** a third choice for **Game Start** (**Look > Start-up**).
- **Two background effects** for themes: a ringed planet and a nebula.
- **See-through boxes** (**Look > Style > Boxes...**): the tabs, the title box
  and Vee's words, from solid to none.

### ⚡ Faster and clearer
- **Game info opens with a much shorter pause.** With the Expansion Pak its
  title logo is there at once, and going back to the covers is smooth.
- **Big folders no longer stutter** as covers and details load.
- **Your folders, found for you:** the setup wizard lists the folders with
  games to tick, and the menu tells you once if some aren't on the Games tab.
  You can add up to 16 (was 8).
- **Button pictures** in the hints look like the N64 controller's own, drawn
  to suit your screen (**Console > TV & Video > Played On**).

---

## 📥 Installing

| File in the Assets | What it is | Where it goes |
|---|---|---|
| `sc64menu.n64` | the menu (about 4 MB), game details built in | the top folder of the SD card |
| `SummerStation64-v0.7-Covers-Logos-and-Clips.zip` | box art (`menu/art.pak`), title logos and preview clips | unzip at the top of the SD card |

1. **Update your SummerCart64's firmware** if it is old, and **back up** your
   `sc64menu.n64`.
2. **Copy `sc64menu.n64`** to the top folder of your SD card.
3. **Unzip `SummerStation64-v0.7-Covers-Logos-and-Clips.zip`** at the top of
   the card, keeping its `menu` folder: `art.pak` goes into `menu/`, the
   logos and clips into `menu/metadata/` (nothing of yours is replaced). The clips need the Expansion Pak; the box
   art and logos work on every console.
4. **Switch the N64 on.**

> [!WARNING]
> **"Watchdog timeout" at power-on?** The SummerCart64 gives the menu file 5
> seconds to load; at about 4 MB even a slow card makes it. If it still
> happens, check that `sc64menu.n64` is the new one, then try reformatting
> the card (copy your files off, format FAT32 or exFAT with the SD
> Association's *SD Card Formatter*, copy everything back).

New to SummerStation64? The Companion's
**[Guide](https://kerillian0.github.io/SummerStation64/companion/#guide-setup)**
walks through setting up a card, including adding your game folders.

<details>
<summary><b>🎨 Sharing a theme</b></summary>

A theme made on the console or in the Theme Maker is a folder:

```
menu/themes/My Theme/theme.ini
                     music.wav64, intro.wav64        (optional)
                     move / select / back / setting / error / tab.wav64   (optional)
                     font.font64                     (optional)
```

Zip the folder to share all of it; others unzip it into `menu/themes/`. A
share code from the Theme Maker carries the look (colors, background,
pattern, overlay and effects), not the sounds or font. Use sounds you made,
or whose licence lets you share them.
</details>

<details>
<summary><b>🔐 Checksums</b></summary>

SHA-1 of each download (and of `art.pak` inside the zip), to check them:

```
e90303eba0a8ed5efa53da393fb83db754258be7  sc64menu.n64
84d308c01106ea046c207f8955cfd7005a017657  SummerStation64-v0.7-Covers-Logos-and-Clips.zip
65aa379d1e259a9053bcd39a39f987282affdde8  menu/art.pak (inside the zip)
```
</details>

---

## ⚠️ Known limitations

- **The Shelf at 240p:** the spines' print is very small there. Use 480i, or
  the Row or Grid.
- **Without the Expansion Pak**, clips, cheats and a few extras are left out,
  and the covers load again when you come back from Game info. On the Folders
  tab, a folder shows only covers from `menu/art.pak`. **Console > Tools >
  Memory** says what was left out.
- **A busy row or grid of covers** (a nebula, an overlay and Vee at once) can
  drop to 20 frames a second. The speed-up pass before v1.0 will look at it.
- **Built-in cheats** fit exact versions, so some regions and revisions have
  none, and hacks have none. A few codes may simply be bad: switch that one
  off.
- **The save panel** reads Ocarina of Time only, for now.
- **Fonts and Character Set** apply after a restart.
- **Profiles:** 64DD disk saves and the Controller Pak are shared by all
  players.
- **Going back to an older menu** keeps your files, but options it doesn't
  know are ignored.
- **Tested on:** every build on an NTSC N64 on a CRT with an Expansion Pak,
  and checked with a Jumper Pak (4MB). Players report earlier versions
  working on the **Analogue 3D**, the **ModRetro M64** and **PAL** consoles,
  thank you!
- Saves of 64DD disks are not backed up. Other flashcarts are not supported.

---

## 💬 Community

Come say hi, share your themes and report bugs on the
**[SummerStation64 Discord](https://discord.gg/zVcxN9xNh)**, or open an issue
here.

---

## 🤖 AI disclosure

SummerStation64 is made with **Claude**, an AI model by Anthropic, used
through **Claude Code** inside Visual Studio Code.

- **Model:** Claude Opus 5.5 and Claude Opus 5.6, as recorded on the commits.
- **How much, in v0.7:** all 77 commits since v0.6 are co-authored by Claude
  (December 3 to 24, 2026): about 14,400 added lines of menu code (28 new
  source files), the Companion's manuals step, patcher and Hacks tab, the
  tests, and these notes.
- **What the owner (Kerillian) did:** decided what v0.7 should hold and how
  each part should behave, chose among the designs offered, judged every look
  on the TV, and **tested every build on a real N64 and CRT**. Nothing was
  committed until it passed.
- **Not made by AI:** the music and interface sounds, the fonts, the box art
  and game details (a community pack), the game data (libretro), and
  N64FlashcartMenu and libdragon, which this is built on.

If something seems wrong, please open an issue.

---

## 💛 Free, always

SummerStation64 is free and always will be, from v0.1 to v1.0 and beyond. I
will never charge for it.

**If you'd like to give money,** please support the people who made it
possible:
- **Polprzewodnikowy**, creator of the SummerCart64:
  [ko-fi.com/polprzewodnikowy](https://ko-fi.com/polprzewodnikowy)
- **networkfusion**, maintainer of N64FlashcartMenu:
  [ko-fi.com/networkfusion](https://ko-fi.com/networkfusion)

Buying your SummerCart64 from an official seller supports Polprzewodnikowy
too.

**If you'd rather give time,** help with the box art and game details every
player sees. The
[N64 flashcart menu metadata](https://github.com/n64-tools/n64-flashcart-menu-metadata#description)
project welcomes new art, descriptions and fixes; its README shows how to
start.

---

## 🙏 Credits and licence

- Built on [N64FlashcartMenu](https://github.com/Polprzewodnikowy/N64FlashcartMenu)
  by Polprzewodnikowy, networkfusion and contributors (up to V0.3.9), and on [libdragon](https://github.com/DragonMinded/libdragon).
- Title logos, video previews and review scores by **[stewx](https://github.com/stewx)**.
- Ideas and reports from players, especially **NeonXeon** (the grid),
  **Dispacho** (saved assistants), **Nwllsn7** (the report behind the hack
  tools) and **senoravocado** (Controller Test, the intro's logo).
- Ideas from the [N64ever](https://github.com/bjerreman/N64FlashcartMenu-N64ever)
  fork.
- Genres, player counts, series, and the lists used by Card Prep and the
  Missing Metadata tab:
  [libretro-database](https://github.com/libretro/libretro-database)
  (CC-BY-SA 4.0). The built-in cheats are picked from its cheat lists, and
  shared under the same licence.
- Manuals are downloaded by you from the Internet Archive's
  [Nintendo 64 Manuals](https://archive.org/details/Nintendo64Manuals_201812);
  none come with the menu. The Companion reads PDFs with Mozilla's pdf.js
  (Apache 2.0).
- The menu's text is in [Firple](https://github.com/negset/Firple) or
  [Lexend](https://github.com/googlefonts/lexend) (SIL Open Font License).
- Music by Eric Matyas, www.soundimage.org ("Cyber-dream-loop").
  Interface sounds by Lokif (CC0). Title lettering drawn with the Anton and
  Mr Dafoe fonts (SIL Open Font License). Vee, the overlays' pictures and
  the palm trees are the project's own.

Released under the **GNU Affero General Public License v3**, like
N64FlashcartMenu; the source is in this repository.

> [!NOTE]
> **About the covers and game details:** the covers and cartridges in
> `menu/art.pak`, and the game descriptions built into the menu, are
> not part of the source code and not covered by its licence. They belong to
> the games' publishers and writers, and are included (in reduced size) for
> use with the menu on your own console. They come from the community
> [n64-flashcart-menu-metadata](https://github.com/n64-tools/n64-flashcart-menu-metadata)
> pack (scans credited there to ABeezy, LaunchBox community). If you hold
> the rights to any of them and want them removed, open an issue and the
> release files will be replaced without them. The same goes for the
> **title logos and preview clips** in the Covers, Logos and Clips pack:
> they belong to the games' publishers, are included in reduced size for use
> with the menu on your own console, and are not part of the source code.
> The logos come from libretro's thumbnail collection
> ([libretro-thumbnails](https://github.com/libretro-thumbnails/Nintendo_-_Nintendo_64));
> the clips are cut from gameplay recordings kept on
> [archive.org](https://archive.org). Ask, and they are removed.

<sub>SummerStation64 is an unofficial fan project, not made or approved by
Nintendo. Nintendo 64 and the N64 logo are trademarks of Nintendo.</sub>
