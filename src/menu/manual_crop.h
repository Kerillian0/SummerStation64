/**
 * @file manual_crop.h
 * @brief A profile picture cut from a page of a game's manual: Z on the
 *        Profile Picture screen (avatar_pick.h), and nowhere else.
 *
 * First a list of the manuals on the card (sd:/menu/manuals/, the ones the
 * reader shows), then a page with a square frame over it: L and R turn the
 * page, the stick or the D-Pad moves the frame, C-up / C-down size it, A
 * takes it and B goes back to the list. The square becomes a 64 x 64 PNG in
 * menu/avatars, as from a cover (avatar_crop.h), and the player's picture.
 *
 * Pages come through manual_file.h, as in the reader; a small frame is cut
 * from the page's big picture, so a little drawing still comes out sharp.
 * About 190 KB while a page shows, freed after.
 */

#ifndef MANUAL_CROP_H__
#define MANUAL_CROP_H__

#include <stdbool.h>
#include "menu_state.h"

/** Whether the card has a manual at all. */
bool manual_crop_any (void);

/** Show the list, for a player's picture. */
void manual_crop_open (int profile);
bool manual_crop_active (void);

/** While open: the buttons. @return true if a picture was made (and the screen has closed). */
bool manual_crop_process (menu_t *menu);
void manual_crop_draw (void);

/** While open, once a frame after it is drawn: reads names and pages. */
void manual_crop_poll (void);

#endif /* MANUAL_CROP_H__ */
