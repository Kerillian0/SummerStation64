/**
 * @file save_peek.h
 * @brief Save peek: what's in a game's save files, in a panel on Game info's
 *        Overview, drawn with the game's own icons read from the player's
 *        copy of the game. Ocarina of Time so far (save_peek_oot.h);
 *        Majora's Mask and Paper Mario next (the Discord poll's picks).
 *        Settings > Look > Game Info > Save Panel (option `save_panel`) turns it off.
 */

#ifndef SAVE_PEEK_H__
#define SAVE_PEEK_H__

#include "menu_state.h"

/** Game info opened on a game: forget the last one; this one's save is read at the next save_peek_poll(). */
void save_peek_open (menu_t *menu);

/** Call after each Game info frame is shown: reads the save, then the icons, once. */
void save_peek_poll (menu_t *menu);

/** Leaving Game info: the icons' memory given back. */
void save_peek_close (void);

/** True once there's a panel to show (a save with at least one file in use). */
bool save_peek_shown (void);

/** The panel's height for its files, 0 if there's none. */
int save_peek_height (void);

/** Draw the panel at x0..x1 from y0, on `panel` (the theme's panel colour). */
void save_peek_draw (int x0, int y0, int x1, color_t panel);

#endif /* SAVE_PEEK_H__ */
