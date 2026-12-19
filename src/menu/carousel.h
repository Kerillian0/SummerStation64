/**
 * @file carousel.h
 * @brief The row of covers, as drawn on the Games screen.
 *
 * The drawing code lives in views/browser.c, where it began. It shows
 * whichever list cover_list.h says is current, so the Recent tab can use it.
 */

#ifndef CAROUSEL_H__
#define CAROUSEL_H__

#include "menu_state.h"

/** Draw the covers, the selection ring, the title panel and the position bar. */
void carousel_draw (menu_t *menu);

/** The collection whose games are on the Games list now (Collections tab or a collection's tab), or -1 (browser.c). */
int browser_collection_shown (void);

/** Option `cover_size` (Look > Covers > Cover Size). */
typedef enum {
    COVER_SIZE_SMALL,
    COVER_SIZE_NORMAL,
    COVER_SIZE_LARGE,
    COVER_SIZE_COUNT
} cover_size_t;

/** Option `side_count` (Look > Sides & 3D > Side Covers): how many covers each side of the middle one. */
typedef enum {
    SIDE_COUNT_ONE,
    SIDE_COUNT_TWO,
    SIDE_COUNT_COUNT
} side_count_t;

/** Name of a Side Covers value, for Settings. */
const char *carousel_side_count_name (int value);

/** Name of a Cover Size value, for Settings. */
const char *carousel_cover_size_name (int value);

/** The selected cover's middle and size: the row's middle cover at the Cover Size in use, or the one selected in a grid (browser.c). */
void carousel_middle (int *center_x, int *center_y, int *w, int *h);

#endif /* CAROUSEL_H__ */
