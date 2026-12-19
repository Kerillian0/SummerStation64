/**
 * @file cover_grid.h
 * @brief The cover tabs as a grid: three covers across and three rows in
 * view, instead of one row with the selected cover in the middle (option
 * `cover_layout`, Look > Style > Cover Layout).
 *
 * The selected cover has a frame in the accent color, the others are a
 * little darker. The D-Pad or stick moves one cover at a time, C-left and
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
#include "menu_state.h"

/** Option `cover_layout`. */
typedef enum {
    COVER_LAYOUT_ROW,       /**< one row, the selected cover large in the middle (the default) */
    COVER_LAYOUT_GRID,
    COVER_LAYOUT_COUNT
} cover_layout_t;

/** Name of a Cover Layout value, for Settings. */
const char *cover_grid_layout_name (int value);

/** The cover tabs show a grid (never in Safe Mode). */
bool cover_grid_on (void);

/**
 * Draw the covers in view and the selected one's frame.
 * @param bright 255, or lower while the menu fades in.
 */
void cover_grid_draw (menu_t *menu, int bright);

/**
 * The entries whose art the grid wants, most important first: the selected
 * one, the others in view, then the row about to come into view (or, while
 * the rows slide, the one leaving).
 * @return how many, `max` at most.
 */
int cover_grid_wanted (menu_t *menu, int *wanted, int max);

/** Where the selected cover's middle is, and the most room a cover has. */
void cover_grid_selected_place (int *center_x, int *center_y, int *w, int *h);

#endif
