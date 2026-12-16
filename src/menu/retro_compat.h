/**
 * @file retro_compat.h
 * @brief How well each retro game plays in the menu's emulators: Works,
 *        Issues or Broken, from a list per system (retro_compat_parse.h).
 *
 * The lists are built into the menu file (rom:/compat/nes.txt, snes.txt,
 * gb.txt, gbc.txt, from assets/data/compat/); a list of the same name in
 * sd:/menu/compat/ replaces the built-in one, so a newer list needs no new
 * menu. A system's list is read the first time a game for it is listed and
 * kept. Each listed game's row is found once, when the game list loads
 * (games_filter.c), never per frame. With no list, or a broken one, every
 * game is simply untested.
 */

#ifndef RETRO_COMPAT_H__
#define RETRO_COMPAT_H__

#include "menu_state.h"
#include "retro_compat_parse.h"

/** Find every listed retro game's row. games_filter_after_load() calls it, after setting each entry's index. */
void retro_compat_build (menu_t *menu);

/** Let go of the rows found (the lists stay). games_filter_forget() calls it. */
void retro_compat_forget (void);

/** What the list says about this game (COMPAT_UNTESTED if it has no row). */
compat_status_t retro_compat_status (const entry_t *e);

/** This game's row (its note, emulator, tester), or NULL. */
const compat_row_t *retro_compat_row (const entry_t *e);

#endif /* RETRO_COMPAT_H__ */
