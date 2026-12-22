# Fonts

Both are under the SIL Open Font License 1.1: free to use, change and share,
as long as the licence comes with them and a changed font gets a new name.

| File | What it is | Source | Licence |
|---|---|---|---|
| `Firple-Bold.ttf` | The menu's font (Menu Font: Firple). Firple by negset, made from Fira Code and IBM Plex Sans JP. | https://github.com/negset/Firple | `OFL-Firple.txt` (reserved names "Firple", "Plex") |
| `lexend/Lexend-wght.ttf` | Lexend, as published by Google Fonts. | https://github.com/googlefonts/lexend (copy from https://github.com/google/fonts, `ofl/lexend`) | `lexend/OFL.txt` (reserved name "RevReading Lexend") |
| `LexendSS64-Bold.ttf` | Lexend Bold with the arrows, circled button letters and Japanese taken from Firple Bold, made by `make_lexend_ss64.py` (Menu Font: Lexend). Renamed "Lexend SS64" as the licence asks; both fonts' copyrights are kept in it. | the two above | SIL Open Font License 1.1 (both licence files above) |

`make_lexend_ss64.py` needs fontTools (MIT, https://github.com/fonttools/fonttools)
to run; the font it makes is kept here, so building the menu doesn't need it.
