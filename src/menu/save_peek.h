/**
 * @file save_peek.h
 * @brief Save peek: what's in a game's save files, as rows on Game info's
 *        Saves tab. Ocarina of Time so far (save_peek_oot.h); Majora's Mask
 *        and Paper Mario next (the Discord poll's picks).
 */

#ifndef SAVE_PEEK_H__
#define SAVE_PEEK_H__

#include "menu_state.h"

/** Add the game's save file rows to the Saves tab; nothing for games it can't read. Reads the card. */
void save_peek_fill (menu_t *menu);

#endif /* SAVE_PEEK_H__ */
