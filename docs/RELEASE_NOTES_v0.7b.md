# SummerStation64 v0.7b

A small update to v0.7, mostly from your reports: more room without the
Expansion Pak, big libraries remembered in full, and a few choices you asked for.

## 🔧 Fixed

- **"Out of memory" without the Expansion Pak.** The menu has up to 90 KB more
  free memory, and more again with the Ocean theme or a background picture. If
  memory still runs short, the menu now says so instead of showing "No games
  found". Two players reported this. I couldn't reproduce their crashes, so
  please tell me if you still see one.
- **Libraries of more than 768 games.** The menu forgot the oldest ones and
  then took them for new. It now remembers 4,096, and marks verified dumps and
  hacks for all of them.
- **Shrink wrap on games you've played**, on the Recent and Favorites tabs.
- **A short pause** while the menu saved its list of games.
- **Settings search** also finds the rows inside Look > Style > Boxes.

## ✨ New

- **A layout for each tab** (**Settings > Games > Tabs**, open a tab, then
  **Tab Layout**): Row, Grid or Shelf for one tab and not the others. The
  Collections tab is always a grid for now: its row needs more work.
- **Your own picture as wallpaper** (**Look > Theme > Wallpaper > Picture**), with
  or without the Expansion Pak. It fills the screen.
- **Your theme behind Game info** (**Look > Game Info > Backdrop**) in place of
  the blurred cover.
- **Save Panel** (same page) turns off the look inside Ocarina of Time's save,
  if you'd rather not see it.
- **The Companion's [Missing Metadata](https://kerillian0.github.io/SummerStation64/companion/#art)
  page** says how many games it filled in, which it left out, and why.

## 📥 Updating from v0.7

**Only `sc64menu.n64` changed.** Copy it over the old one in the top folder of
your SD card. Your covers, logos, clips, settings and saves stay as they are.

If you have 760 games or more, New badges and shrink wrap are cleared once at the
first start, because the old list couldn't tell which games were really new.
Games you add after that are marked as usual.

New to SummerStation64? Copy this `sc64menu.n64` to the top folder of your SD
card, then unzip `SummerStation64-v0.7-Covers-Logos-and-Clips.zip` from the
[v0.7 release](https://github.com/Kerillian0/SummerStation64/releases/tag/v0.7)
there too. The
[Companion Guide](https://kerillian0.github.io/SummerStation64/companion/#guide-setup)
walks through the rest.

## 💛 Free, always

SummerStation64 is free and always will be. I will never charge for it. If
you'd like to give money, please support
**Polprzewodnikowy** ([ko-fi.com/polprzewodnikowy](https://ko-fi.com/polprzewodnikowy)),
creator of the SummerCart64, and **networkfusion**
([ko-fi.com/networkfusion](https://ko-fi.com/networkfusion)), maintainer of
N64FlashcartMenu.

## 🤖 AI disclosure

Made with **Claude** (Claude Opus 5.6), an AI model by Anthropic, through
Claude Code. The full disclosure is in the
[v0.7 release notes](https://github.com/Kerillian0/SummerStation64/releases/tag/v0.7).

## 🔒 Checksum (SHA-1)

```
a7af219da8ab5b1469c44b5365782f756fe8fb56  sc64menu.n64
```
