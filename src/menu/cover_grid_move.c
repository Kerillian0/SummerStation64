/**
 * @file cover_grid_move.c
 * @brief How the selection moves in the grid of covers.
 */

#include "cover_grid_move.h"

int cover_grid_step (int selected, int entries, int rows, bool wrap) {
    if (entries <= 0 || selected < 0 || selected >= entries) {
        return selected;
    }
    int column = selected % COVER_GRID_COLUMNS;
    int row = selected / COVER_GRID_COLUMNS;
    int last = (entries - 1) / COVER_GRID_COLUMNS;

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
    int to = row * COVER_GRID_COLUMNS + column;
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
