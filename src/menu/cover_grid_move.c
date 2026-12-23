/**
 * @file cover_grid_move.c
 * @brief How the selection moves in the grid of covers.
 */

#include "cover_grid_move.h"

int cover_grid_step (int selected, int entries, int rows, bool wrap) {
    return cover_grid_step_by(selected, entries, rows, wrap, COVER_GRID_COLUMNS);
}

int cover_grid_step_by (int selected, int entries, int rows, bool wrap, int columns) {
    if (entries <= 0 || selected < 0 || selected >= entries || columns < 1) {
        return selected;
    }
    int column = selected % columns;
    int row = selected / columns;
    int last = (entries - 1) / columns;

    if (rows > 0) {
        if (row == last) {
            row = wrap ? 0 : last;
        } else {
            row = (row + rows < last) ? row + rows : last;
        }
    } else if (rows < 0) {
        if (row == 0) {
            row = wrap ? last : 0;
        } else {
            row = (row + rows > 0) ? row + rows : 0;
        }
    }
    int to = row * columns + column;
    return (to < entries) ? to : entries - 1;
}

int cover_grid_top (int selected, int entries, int top) {
    int row = selected / COVER_GRID_COLUMNS;
    int most = (entries + COVER_GRID_COLUMNS - 1) / COVER_GRID_COLUMNS - COVER_GRID_ROWS;

    if (row < top) {
        top = row;
    } else if (row > top + COVER_GRID_ROWS - 1) {
        top = row - COVER_GRID_ROWS + 1;
    }
    if (top > most) {
        top = most;
    }
    return (top < 0) ? 0 : top;
}
