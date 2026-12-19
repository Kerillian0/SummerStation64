/* The grid of covers: how the selection moves and which rows are in view. */

#include <stdio.h>
#include "../src/menu/cover_grid_move.h"

static int checks = 0, failed = 0;

static void is (int got, int want, const char *what) {
    checks++;
    if (got != want) {
        failed++;
        printf("FAILED: %s: %d, should be %d\n", what, got, want);
    }
}

int main (void) {
    /* 11 games: rows 0-2, 3-5, 6-8 and 9-10. */
    is(cover_grid_step(4, 11, 1, false), 7, "down a row");
    is(cover_grid_step(4, 11, -1, false), 1, "up a row");
    is(cover_grid_step(8, 11, 1, false), 10, "down to a short last row");
    is(cover_grid_step(7, 11, 1, false), 10, "down to the last row's own column");
    is(cover_grid_step(9, 11, 1, false), 9, "down at the end stays");
    is(cover_grid_step(9, 11, 1, true), 0, "down at the end, round to the top");
    is(cover_grid_step(1, 11, -1, false), 1, "up at the top stays");
    is(cover_grid_step(1, 11, -1, true), 10, "up at the top, round to the end");
    is(cover_grid_step(2, 11, -1, true), 10, "up at the top, round to a short last row");
    is(cover_grid_step(1, 11, 3, false), 10, "a page down");
    is(cover_grid_step(4, 11, 3, true), 10, "a page down stops at the last row, no wrap on the way");
    is(cover_grid_step(5, 11, -3, true), 2, "a page up stops at the first row");
    is(cover_grid_step(0, 1, 1, true), 0, "one game, down");
    is(cover_grid_step(0, 1, -1, true), 0, "one game, up");
    is(cover_grid_step(1, 2, 1, true), 1, "one row, down");
    is(cover_grid_step(0, 0, 1, true), 0, "no games");

    is(cover_grid_top(4, 11, 0), 0, "in view: stays");
    is(cover_grid_top(10, 11, 0), 1, "the fourth row: one down");
    is(cover_grid_top(3, 30, 4), 1, "above: up to it");
    is(cover_grid_top(29, 30, 0), 7, "a jump to the end");
    is(cover_grid_top(2, 5, 4), 0, "a list that got shorter");
    is(cover_grid_top(0, 0, 3), 0, "an empty list");

    /* Every move from every place of every short list stays inside it, in view. */
    for (int n = 1; n <= 40; n++) {
        for (int s = 0; s < n; s++) {
            for (int rows = -3; rows <= 3; rows++) {
                for (int wrap = 0; wrap < 2; wrap++) {
                    int to = cover_grid_step(s, n, rows, wrap);
                    int top = cover_grid_top(to, n, cover_grid_top(s, n, 0));
                    int row = to / COVER_GRID_COLUMNS;
                    if (to < 0 || to >= n || row < top || row >= top + COVER_GRID_ROWS || top < 0) {
                        is(to, -1, "inside the list and in view");
                    }
                }
            }
        }
    }
    checks++;
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
