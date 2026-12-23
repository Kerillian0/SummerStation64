/**
 * @file cover_grid_move.h
 * @brief How the selection moves in the grid of covers, apart from the rest
 * so the PC can test it (tests/cover_grid_test.c).
 */

#ifndef COVER_GRID_MOVE_H__
#define COVER_GRID_MOVE_H__

#include <stdbool.h>

#define COVER_GRID_COLUMNS  (3)
#define COVER_GRID_ROWS     (3)     /* in view at once */

/**
 * The entry `rows` rows below the selected one (above when negative), in the
 * same column: no further than the first or last row, and from there round to
 * the other end if `wrap`. A column the last row doesn't reach gives its last
 * entry.
 */
int cover_grid_step (int selected, int entries, int rows, bool wrap);

/** The same with `columns` across (the shelf: a shelf of spines is one row). */
int cover_grid_step_by (int selected, int entries, int rows, bool wrap, int columns);

/** The first row in view once entry `selected` is, when row `top` was first: it moves no more than it has to. */
int cover_grid_top (int selected, int entries, int top);

#endif
