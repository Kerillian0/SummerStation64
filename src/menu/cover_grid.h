/**
 * @file cover_grid.h
 * @brief The cover tabs as a grid: three covers across and three rows in
 * view, instead of one row with the selected cover in the middle (option
 * `cover_layout`, Look > Style > Cover Layout).
 *
 * The selected cover is a little larger, with a frame in the accent color
 * that glides from cover to cover; the others are a little darker. The D-Pad or stick moves one cover at a time, C-left and
 * C-right a whole page. The title panel sits under the grid, and a position
 * bar down its right side stands in for the one along the bottom
 * (games_ui.h, games_ui_grid_here()). There is no room for button hints.
 *
 * It shows whichever list cover_list.h says is current, drawn by
 * carousel_draw() in views/browser.c, with the row's own art (carousel_art.h).
 */

#ifndef COVER_GRID_H__
#define COVER_GRID_H__

#include <stdbool.h>
#include "games_ui.h"
#include "menu_state.h"

/** Option `cover_layout`. */
typedef enum {
    COVER_LAYOUT_ROW,       /**< one row, the selected cover large in the middle (the default) */
    COVER_LAYOUT_GRID,
    COVER_LAYOUT_SHELF,     /**< spines on a shelf, the selected box pulled out (cover_shelf.h) */
    COVER_LAYOUT_COUNT
} cover_layout_t;

/** Name of a Cover Layout value, for Settings. */
const char *cover_grid_layout_name (int value);

/** A cover tab opens: its own layout, or the one on Look > Style, holds from now on. The covers of another layout are let go. */
void cover_layout_use_tab (games_tab_t tab);

/** The layout of the cover tab showing. */
cover_layout_t cover_layout_now (void);

/** The cover tab showing is a grid (never in Safe Mode). */
bool cover_grid_on (void);

/**
 * Draw the covers in view and the selected one's frame.
 * @param bright 255, or lower while the menu fades in.
 */
void cover_grid_draw (menu_t *menu, int bright);

/** Name the tiles for the next draw (the Collections tab's cards: a cover with the name across its foot); NULL for games. */
void cover_grid_cards (const char *(*name) (int index));

/** Covers kept at once: the ones in view, and a page above and below; without the Expansion Pak one more row only. */
#define COVER_GRID_KEPT     (27)
#define COVER_GRID_KEPT_4MB (12)

/**
 * The entries whose art the grid wants, most important first: the selected
 * one, the others in view, then the rows just out of view.
 * @param in_view Out: how many of them are in view.
 * @return how many, `max` at most.
 */
int cover_grid_wanted (menu_t *menu, int *wanted, int max, int *in_view);

/** A direction is held, so covers fly past: none are worth loading until it stops. */
bool cover_grid_rapid (void);

/** The cover flies back from Game info as a plain box: its picture, on the card, waits until it has landed (searching would hold the flight up). */
bool cover_grid_loading_waits (void);

/** Where the selected cover's middle is, and the most room a cover has. */
void cover_grid_selected_place (int *center_x, int *center_y, int *w, int *h);

#endif
