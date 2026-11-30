/**
 * @file collection_theme.h
 * @brief A theme of its own for a collection: Z on a collection's card >
 *        "Theme for this collection..." (any collection: the player's own,
 *        a series, a multiplayer one).
 *
 * While the collection is open (its games on the row, or a game's info from
 * there) its theme is the one in use, with its colours, background, sounds
 * and music; backing out to the cards, or another tab, brings the player's
 * own back. A collection's theme comes before the Night Theme. Kept per
 * player in menu/collthemes.txt, by the collection's name.
 */

#ifndef COLLECTION_THEME_H__
#define COLLECTION_THEME_H__

#include <stdbool.h>
#include "menu_state.h"

/** Each frame (menu.c): switches to a collection's theme when one is opened, and back. */
void collection_theme_poll (menu_t *menu);

/** Open the list of themes for collection `id` (collections.h). */
void collection_theme_pick (int id);

/** While the list is open: handles the buttons; true if it took them. */
bool collection_theme_process (menu_t *menu);

/** Draw the list, if open. */
void collection_theme_draw (void);

/** One of the player's own collections was renamed: its theme goes with it. */
void collection_theme_rename (const char *old_name, const char *new_name);

#endif /* COLLECTION_THEME_H__ */
