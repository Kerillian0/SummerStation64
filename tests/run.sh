#!/bin/sh
# PC-side tests: the theme.ini reader, the hack finder, the review scores reader, play stats per year, status marks, settings search,
# the RetroAchievements bridge's planning (C, built with the
# PC's own compiler), the Theme Maker's share codes, the Card Prep page and the Hacks, Missing Art and Collections tabs
# (JavaScript, run with Node.js).
# Run from anywhere:  sh tests/run.sh
# Needs gcc and node (in the dev container: sudo apt-get install -y nodejs).
set -e
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT

status=0

echo "== theme.ini reader =="
gcc -std=gnu11 -Wall -Werror -I"$here/stubs" -I"$here/../src/menu" \
    -o "$out/theme_parse_test" "$here/theme_parse_test.c" "$here/../src/menu/theme_parse.c"
"$out/theme_parse_test" || status=1

echo
echo "== grid of covers =="
gcc -Wall -Wextra -Werror -std=gnu11 \
    -o "$out/cover_grid_test" "$here/cover_grid_test.c" "$here/../src/menu/cover_grid_move.c"
"$out/cover_grid_test" || status=1

echo
echo "== retro compatibility lists =="
gcc -std=gnu11 -Wall -Wextra -Werror -I"$here/../src/menu" \
    -o "$out/retro_compat_test" "$here/retro_compat_test.c" "$here/../src/menu/retro_compat_parse.c"
"$out/retro_compat_test" || status=1

echo
echo "== cheats =="
gcc -Wall -Wextra -Werror -std=gnu11 -I"$here/../src/libs" -I"$here/../src/libs/miniz" \
    -o "$out/cheat_text_test" "$here/cheat_text_test.c" "$here/../src/menu/cheat_text.c" "$here/../src/libs/miniz/miniz_tinfl.c"
"$out/cheat_text_test" "$here/../assets/data/cheats.bin" || status=1

echo
echo "== hacks with codes of their own =="
gcc -Wall -Wextra -Werror -Wno-format-truncation -std=gnu11 -I"$here/stubs" -include stdlib.h -Dfopen=card_open '-Ddebugf(...)=((void)0)' \
    -o "$out/hack_games_test" "$here/hack_games_test.c" "$here/../src/menu/hack_games.c" "$here/../src/menu/dump_check.c"
"$out/hack_games_test" "$out" || status=1

echo
echo "== big libraries =="
gcc -Wall -Wextra -Werror -Wno-format-truncation -Wno-unused-variable -std=gnu11 -I"$here/stubs" -include stdlib.h -Dfopen=card_open '-Ddebugf(...)=((void)0)' '-Dget_ticks_ms()=test_ticks()' \
    -o "$out/game_index_test" "$here/game_index_test.c" "$here/../src/menu/game_index.c"
"$out/game_index_test" "$out" || status=1

echo
echo "== log and big games =="
gcc -Wall -Wextra -Werror -Wno-format-truncation -Wno-unused-parameter -std=gnu11 -I"$here/stubs" \
    -o "$out/log_file_test" "$here/log_file_test.c"
"$out/log_file_test" || status=1

echo
echo "== files over USB =="
mkdir -p "$out/usb"
grep -v -E '^#include "(folder_index|sound|usb_comm|views/views)\.h"' "$here/../src/menu/usb_comm.c" > "$out/usb/usb_comm.c"
gcc -Wall -Wextra -Werror -Wno-sign-compare -Wno-unused-parameter -Wno-format -Wno-format-truncation -std=gnu11 -I"$here/stubs/usb" -iquote "$here/../src" -iquote "$here" -include menu_stub.h \
    -o "$out/usb_card_test" "$here/usb_card_test.c" "$here/../pc/n64usb/card.c" "$out/usb/usb_comm.c"
"$out/usb_card_test" "$out" || status=1

echo
echo "== game notes =="
gcc -Wall -Wextra -Werror -std=gnu11 \
    -o "$out/game_notes_test" "$here/game_notes_test.c" "$here/../src/menu/game_notes_parse.c"
"$out/game_notes_test" || status=1

echo
echo "== saved assistants =="
gcc -Wall -Wextra -Werror -std=gnu11 \
    -o "$out/assistant_saved_test" "$here/assistant_saved_test.c" "$here/../src/menu/assistant_saved.c"
"$out/assistant_saved_test" || status=1

echo
echo "== save peek: Ocarina of Time =="
gcc -Wall -Wextra -Werror -std=gnu11 \
    -o "$out/save_peek_oot_test" "$here/save_peek_oot_test.c" "$here/../src/menu/save_peek_oot.c"
"$out/save_peek_oot_test" || status=1

echo
echo "== game manuals =="
gcc -Wall -Wextra -Werror -std=gnu11 \
    -o "$out/manual_pak_test" "$here/manual_pak_test.c" "$here/../src/menu/manual_pak.c"
"$out/manual_pak_test" "$here/../output/menu/manuals" || status=1

echo
echo "== hacks told from originals =="
gcc -std=gnu11 -Wall -Werror -I"$here/../src/menu" \
    -o "$out/rom_hacks_test" "$here/rom_hacks_test.c" "$here/../src/menu/rom_hacks.c"
"$out/rom_hacks_test" || status=1

echo
echo "== preview clip check =="
gcc -std=gnu11 -Wall -Werror -I"$here/../src/menu" \
    -o "$out/video_clip_test" "$here/video_clip_test.c" "$here/../src/menu/video_clip_check.c"
"$out/video_clip_test" || status=1
echo
echo "== review scores file =="
gcc -std=gnu11 -Wall -Werror -I"$here/../src/menu" \
    -o "$out/review_scores_test" "$here/review_scores_test.c" "$here/../src/menu/review_scores.c"
"$out/review_scores_test" || status=1

echo
echo "== play stats per year =="
gcc -std=gnu11 -Wall -Werror -I"$here/../src/menu" \
    -o "$out/play_years_test" "$here/play_years_test.c" "$here/../src/menu/play_years.c"
"$out/play_years_test" || status=1

echo
echo "== status marks =="
gcc -std=gnu11 -Wall -Werror -I"$here/../src/menu" \
    -o "$out/game_status_test" "$here/game_status_test.c" "$here/../src/menu/game_status_list.c"
"$out/game_status_test" || status=1

echo
echo "== what's new list =="
python3 "$here/whats_new_check.py" || status=1
python3 "$here/settings_help_check.py" || status=1
python3 "$here/../assets/data/make_settings_help.py" "$here/../src/menu/views/settings_menu.c" "$out/settings_help.bin" || status=1
gcc -std=gnu17 -Wall -Werror -I"$here/stubs" -I"$here/../src/menu" '-Ddebugf(...)=((void) 0)' -DHELP_PATH="\"$out/settings_help.bin\"" \
    -o "$out/settings_help_test" "$here/settings_help_test.c" "$here/../src/menu/settings_help.c"
"$out/settings_help_test" || status=1

echo
echo "== RetroAchievements bridge: what the hook copies and follows =="
ra="$here/../pc/ra_bridge"
for f in "$ra"/rcheevos/src/runtime/*.c "$ra"/rcheevos/src/util/*.c; do
    gcc -O2 -std=c99 -w -DRC_DISABLE_LUA -I"$ra/rcheevos/include" -I"$ra/rcheevos/src" -c "$f" -o "$out/rc_$(basename "$f" .c).o"
done
gcc -O2 -std=gnu11 -Wall -Wextra -Werror -DWATCH_TEST -I"$ra" -I"$ra/rcheevos/include" \
    -o "$out/ra_watch_test" "$here/ra_watch_test.c" "$ra/watch.c" "$out"/rc_*.o -lm
"$out/ra_watch_test" > "$out/ra_watch.txt" || status=1
grep -v "WOULD UNLOCK" "$out/ra_watch.txt"

echo
echo "== settings search =="
gcc -std=gnu11 -Wall -Werror -I"$here/../src/menu" \
    -o "$out/settings_search_test" "$here/settings_search_test.c" "$here/../src/menu/settings_search.c"
"$out/settings_search_test" || status=1

echo
echo "== screenshot pictures =="
gcc -std=gnu11 -Wall -Werror -O2 -I"$here/../src/menu" \
    -o "$out/shot_png_test" "$here/shot_png_test.c" "$here/../src/menu/shot_png.c"
"$out/shot_png_test" "$out" && python3 "$here/shot_png_check.py" "$out" || status=1

echo
echo "== share codes =="
if command -v node >/dev/null 2>&1; then
    node "$here/share_code_test.js" || status=1
    echo
    echo "== the Companion over USB (against the menu's own code) =="
    mkdir -p "$out/usb-page"
    node "$here/companion_usb_test.js" "$out/usb_card_test" "$out/usb-page" || status=1
    echo
    echo "== card prep page =="
    node "$here/prep_tool_test.js" || status=1
    echo
    echo "== manuals step (its files read by the menu's code) =="
    mkdir -p "$out/manuals"
    node "$here/manuals_tab_test.js" "$out/manuals" && "$out/manual_pak_test" "$out/manuals" || status=1
    echo
    echo "== hacks tab =="
    node "$here/hacks_tab_test.js" || status=1
    echo "== the Companion's patcher =="
    node "$here/patch_test.js" || status=1
    echo
    echo "== missing art tab =="
    node "$here/art_tab_test.js" || status=1
    echo
    echo "== collections tab =="
    node "$here/collections_tab_test.js" || status=1
    echo
    echo "== cheats tab =="
    node "$here/cheats_tab_test.js" || status=1
    echo
    echo "== sounds tab (compared with audioconv64) =="
    node "$here/sounds_tab_test.js" || status=1
    echo
    echo "== profile pictures tab =="
    node "$here/pics_tab_test.js" || status=1
    echo
    echo "== clips tab (GIFs decoded with Pillow) =="
    node "$here/clips_tab_test.js" "$out" && python3 "$here/clips_gif_check.py" "$out" || status=1
else
    echo "node not found: skipped (sudo apt-get install -y nodejs)"
    status=1
fi

echo
[ $status -eq 0 ] && echo "All tests passed." || echo "Some tests failed."
exit $status
