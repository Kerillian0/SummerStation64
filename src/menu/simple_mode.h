/**
 * @file simple_mode.h
 * @brief Simple Mode: a menu that only starts games, for a console others use.
 *
 * Settings > Console > Controls > Simple Mode... turns it on, for the games
 * ticked in its checklist (simple_pick.h), or with none ticked for the tab
 * that was open. That is then the only tab: no tab bar, no button hints, and
 * A starts a game at once, without its info page. The Menu Name
 * (menu_name.h) stands where the tabs were. L, R, Z, START, C-up and
 * C-down do nothing, so Settings, Options, the filters and the Folders tab
 * can't be reached. It stays on through RESET and power-off (option
 * `simple_mode`). Holding L + R + Z for three seconds turns it off; so does,
 * for that start only, Safe Mode (holding Z while the menu starts).
 */

#ifndef SIMPLE_MODE_H__
#define SIMPLE_MODE_H__

#include <stdbool.h>
#include <libdragon.h>
#include "games_ui.h"
#include "menu_state.h"
#include "ui_components/constants.h"

/** Simple Mode is on. */
bool simple_mode_on (void);

/** The one tab it shows. */
games_tab_t simple_mode_tab (void);

/** The name of the player's own collection that holds the ticked games. */
#define SIMPLE_MODE_COLLECTION  "Simple Mode"

/** That collection's place (my_collections.h), or -1 if there is none. */
int simple_mode_collection (void);

/** It is on, and shows the ticked games: its tab is that collection, whatever else is on the bar (tabs.c). */
bool simple_mode_list (void);

/** Turn it on for the ticked games, save that, and go there. */
void simple_mode_start_list (menu_t *menu);

/** The Menu Name across the top, in the tab bar's place (games_ui_topbar_draw()). */
#define SIMPLE_MODE_NAME_Y0  (VISIBLE_AREA_Y0)
#define SIMPLE_MODE_NAME_Y1  (GAMES_UI_TOPBAR_BOTTOM + 1)
void simple_mode_name_draw (void);

/** True once after the ticked games' Simple Mode was left: their tab is gone, so another has to open. */
bool simple_mode_take_left (void);

/** Turn it on for a tab (not Folders), save that, and go to the tab. */
void simple_mode_start (menu_t *menu, games_tab_t tab);

/**
 * Take the buttons it keeps from the menu out of a controller's new presses.
 * @return true while it does: the screenshot button is left out as well.
 */
bool simple_mode_buttons (joypad_buttons_t *pressed);

/** Once a frame, after the controllers were read: L + R + Z held long enough? */
void simple_mode_poll (void);

/** On the cover tabs, over everything: the countdown while the buttons are held, and that it is off. */
void simple_mode_draw (void);

#endif /* SIMPLE_MODE_H__ */
