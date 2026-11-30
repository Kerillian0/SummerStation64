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

#endif /* CAROUSEL_H__ */
