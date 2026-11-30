/**
 * @file avatar_crop.h
 * @brief A profile picture cut from a game's cover: Z on a game > "Make
 *        profile picture".
 *
 * The cover shows large with a square frame over it: the stick or D-Pad moves
 * the frame, C-up / C-down make it bigger or smaller, A takes it, B gives up.
 * The square is shrunk to 64 x 64, saved as a PNG in menu/avatars (named after
 * the game; " 2", " 3"... rather than over one already there) and becomes the
 * current player's picture at once; every player's picture grid has it too.
 * The cover is copied while the frame is open (about 35 KB, freed after).
 */

#ifndef AVATAR_CROP_H__
#define AVATAR_CROP_H__

#include <stdbool.h>
#include "menu_state.h"

/** Open the frame on cover-row entry `index`. False (nothing opened) if its cover isn't loaded or there is no memory. */
bool avatar_crop_open (menu_t *menu, int index);

/** True while the frame is open. */
bool avatar_crop_active (void);

/** While open: handles the buttons; true if it took them. */
bool avatar_crop_process (menu_t *menu);

/** Draw it, if open. */
void avatar_crop_draw (void);

/** What happened after it closed ("Saved as ..."), once; NULL if nothing to say. */
const char *avatar_crop_take_note (void);

#endif /* AVATAR_CROP_H__ */
