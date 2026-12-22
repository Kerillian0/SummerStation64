/**
 * @file shrink_wrap.h
 * @brief Shrink wrap: new games still in their plastic.
 *
 * A game that came onto the card after the menu's first run (the day the
 * game index noted it, as for the New badge) and has never been started
 * shows its cover under shrink wrap: light across the plastic, a bright
 * rim and folds at two corners. Starting it the first time takes the wrap
 * off for good (play_stats.h counts the start). Games on the card at the
 * first run never get one. Games > Library > Shrink Wrap turns it off.
 * Drawn over the cover from one small grey picture made on first use
 * (3 KB) and four rim strips: one draw per cover, not dozens of shapes.
 */

#ifndef SHRINK_WRAP_H__
#define SHRINK_WRAP_H__

#include <stdbool.h>
#include "menu_state.h"

/** Is this game still wrapped? Looks it up in the play counts and the game index (both kept in memory): call once per cover and keep the answer. */
bool shrink_wrap_wanted (menu_t *menu, entry_t *entry);

/**
 * Draw the wrap over a cover whose corners show at these places on the
 * screen: top-left, top-right, bottom-right, bottom-left. Any four-cornered
 * shape: a flat cover, an angled one or a box's front.
 * @param alpha 255 for a solid cover, less for a see-through one.
 */
void shrink_wrap_draw (const float corners[4][2], int alpha);

/** The same over a flat cover. */
void shrink_wrap_draw_rect (float x0, float y0, float w, float h, int alpha);

#endif /* SHRINK_WRAP_H__ */
