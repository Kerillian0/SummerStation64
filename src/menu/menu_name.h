/**
 * @file menu_name.h
 * @brief The name the menu shows for itself, and the player's own.
 *
 * MENU_DISPLAY_NAME is the one place the menu's own name is written. Look >
 * Start-up > Menu Name lets the player give the menu a name of their own
 * (one for the whole console, kept in sd:/menu/menuname.txt), which the
 * intro shows under the logo in its place, and Simple Mode across the top. An empty name brings back
 * SummerStation64.
 */

#ifndef MENU_NAME_H__
#define MENU_NAME_H__

#include <stdbool.h>

#define MENU_DISPLAY_NAME   "SummerStation64"
#define MENU_NAME_MAX       (27)    /**< the name dial's longest name */

/** The name the intro shows: the player's own, or MENU_DISPLAY_NAME. */
const char *menu_name_shown (void);

/** True if the player has given the menu a name of their own. */
bool menu_name_is_own (void);

/** Keep a new name (empty or NULL: the menu's own again) and save it at once. */
void menu_name_set (const char *name);

#endif /* MENU_NAME_H__ */
