/**
 * @file assistant_list.h
 * @brief Swap Assistant (Settings > Console > Assistant > My Assistants): up
 *        to eight saved assistants to swap between.
 *
 * Each keeps its own name, character, mood, color, arrival, idle motion and
 * glow. One is in use; what the player changes on the My Assistants page
 * belongs to that one, so there is nothing to save by hand. Which fairy it
 * is gets picked when it is made.
 * Moving through the list shows each fairy as it is. Kept per player in
 * menu/assistants.txt (assistant_saved.h); how often it comes and how solid
 * its box is stay the same for all of them.
 */

#ifndef ASSISTANT_LIST_H__
#define ASSISTANT_LIST_H__

#include <stdbool.h>
#include "menu_state.h"

/** Open the list. */
void assistant_list_open (void);

/** True while the list is open. */
bool assistant_list_active (void);

/** While it is open: handles the buttons; true if it took them. */
bool assistant_list_process (menu_t *menu);

/** Draw the list, if open. */
void assistant_list_draw (void);

/** Close it without choosing: the fairy in use looks as before. */
void assistant_list_close (void);

#endif /* ASSISTANT_LIST_H__ */
