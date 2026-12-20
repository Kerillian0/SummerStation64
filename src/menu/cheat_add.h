/**
 * @file cheat_add.h
 * @brief The Add Cheats screen: the menu's own cheats for a game
 *        (cheat_lists.h) to tick, from Game info's Cheats tab.
 *
 * A ticks a cheat, up/down and C-up/down (a page) move, L and R go to the
 * previous or next group, Z finds cheats by words and B goes back. On the way
 * out the ticks go into the game's cheat file ("Game.datel"), so the Cheats
 * tab lists them to switch on and off; unticked ones are taken out of it. A
 * cheat the player put in the file is never touched. If the game needs a code
 * that must be on, it is added by itself.
 *
 * Not for hacks: they carry the original game's code, but their memory isn't
 * laid out like it.
 */

#ifndef CHEAT_ADD_H__
#define CHEAT_ADD_H__

#include <stdbool.h>
#include "menu_state.h"

/** How many cheats the menu has for the game being shown (menu->load). 0: none, or no Expansion Pak to run them. */
int cheat_add_available (menu_t *menu);

/** Show the screen. @return false if its list can't be read. */
bool cheat_add_open (menu_t *menu);

bool cheat_add_showing (void);

/** This frame's buttons. @return true when it has just closed, its ticks written. */
bool cheat_add_process (menu_t *menu);

/** Everything but the background, which the caller draws. */
void cheat_add_draw (void);

#endif /* CHEAT_ADD_H__ */
