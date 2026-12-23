/**
 * @file cover_shelf.h
 * @brief The cover tabs as a shelf of boxes (Look > Style > Cover Layout:
 * Shelf).
 *
 * The games stand on a shelf with their spines out, 12 to a shelf in list
 * order: a spine is the box's top label from the art pack, stood upright,
 * or for a game without one a coloured spine with its name down it. The
 * selected spine lifts out in the accent color, and its box is "pulled
 * out" above the shelf: the cover, with its name and a few facts beside it.
 * Left and right go along (on to the next shelf at the end), up and down
 * to the shelf above or below, keeping the place along it.
 *
 * It shows whichever list cover_list.h says is current, drawn by
 * carousel_draw() in views/browser.c. The selected cover comes from
 * carousel_art.h; the spines are loaded here, one a frame, once the cover is in.
 */

#ifndef COVER_SHELF_H__
#define COVER_SHELF_H__

#include <stdbool.h>
#include "menu_state.h"

/** Spines on one shelf: up and down move this many games. */
#define COVER_SHELF_SPINES  (12)     /* reads well in 480i and HD; at 240p not even 10 did: the labels are 22 px across (2026-12-23) */

/** The cover tabs show the shelf (never in Safe Mode). */
bool cover_shelf_on (void);

/**
 * Draw the pulled-out box with its facts, and the shelf.
 * @param bright 255, or lower while the menu fades in.
 */
void cover_shelf_draw (menu_t *menu, int bright);

/** After the frame is shown: load the next spine (one a frame), and let go of another shelf's. */
void cover_shelf_update (menu_t *menu);

/** Let go of every spine (leaving the screen, another layout). */
void cover_shelf_reset (void);

/** The cover flies back from Game info as a plain box: its picture, on the card, waits until it has landed (searching would hold the flight up). */
bool cover_shelf_loading_waits (void);

/** Where the selected cover's middle is, and the most room it has. */
void cover_shelf_selected_place (int *center_x, int *center_y, int *w, int *h);

#endif
