/**
 * @file cheat_menu.h
 * @brief A game's cheats, for Game info's Cheats tab: each one a row to
 *        switch on and off before starting it.
 *
 * The cheats are the ones in the game's cheat file ("Game.datel" beside it,
 * written by the Companion's Cheats tab or by hand). Each cheat is a line
 * with a name, plus any nameless lines under it; a switched-off cheat has
 * ": " in front of its lines, as the stock loader reads it. The file is
 * read when the Cheats tab opens and written once, when the tab or the
 * screen is left or the game started, and only if something changed.
 * Switching any cheat on turns Use Cheats on for the game; switching them
 * all off turns it off. A cheat called "Must be on" isn't shown: it is on
 * while any other is (cheat_text.h).
 */

#ifndef CHEAT_MENU_H__
#define CHEAT_MENU_H__

#include <stdbool.h>
#include "cheat_text.h"
#include "menu_state.h"

#define CHEAT_MENU_MOST (128)   /* cheats of a file */

/** True if the game at this full path has a cheat file. */
bool cheat_menu_available (const char *rom_path);

/** Read the cheats of the game being shown (menu->load), kept until cheat_menu_tab_close(). @return how many (0: no file, unreadable or empty). */
int cheat_menu_tab_open (menu_t *menu);

int cheat_menu_tab_count (void);
int cheat_menu_tab_on_count (void);
const char *cheat_menu_tab_name (int i);
bool cheat_menu_tab_on (int i);

/** Switch a cheat on or off (kept in memory until the close). @return false if it wouldn't fit with the others that are on. */
bool cheat_menu_tab_switch (int i);

/** Write the file if anything changed (Use Cheats follows: any on, on), and let the list go. Safe to call when it isn't open. */
void cheat_menu_tab_close (menu_t *menu);

/* For the Add Cheats screen (cheat_add.h): the file's cheats told apart from the menu's list. */

/** Read the game's file, if it has one, and mark the items that are in it. @return false if it can't be read. */
bool cheat_menu_pick_open (menu_t *menu, cheat_item_t *items, int count);

/** Can the game run the cheats that are on with the items' ticks as they stand? */
bool cheat_menu_pick_fits (const cheat_item_t *items, int count, const char *must);

/** Write the file if a tick changed (Use Cheats follows), and let it go. */
void cheat_menu_pick_close (menu_t *menu, const cheat_item_t *items, int count, const char *must);

#endif /* CHEAT_MENU_H__ */
