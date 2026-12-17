/**
 * @file game_info_box.h
 * @brief Game info's box: the game's box (or its cartridge, with
 *        Cover Style on Cartridges) in the cover's place, turned to show its
 *        side, floating and tilting gently. Its side pictures come from the art
 *        pack, one a frame after the page is up; a box without them gets
 *        plain sides in the cover's colour.
 */

#ifndef GAME_INFO_BOX_H__
#define GAME_INFO_BOX_H__

#include <libdragon.h>

#include "menu_state.h"

/** Game info opened on a game: the last game's pictures go; this one's load from game_info_box_poll(). */
void game_info_box_open (menu_t *menu);

/** Call after each Game info frame is shown: loads one picture, if any are left. */
void game_info_box_poll (void);

/** Leaving Game info: the pictures' memory given back. */
void game_info_box_close (void);

/**
 * Draw it fitted into x, y, w, h. `front` is the cover; `amount` 0 flat,
 * 1 the full box (it eases in as the cover flies in); `side` the colour of
 * sides without a picture; `still` stops the turn where it is.
 * @return false if there's nothing to draw (no cover, no cartridge)
 */
bool game_info_box_draw (surface_t *front, int x, int y, int w, int h, float amount, color_t side, bool still);

/** Call once a frame while the box shows: true eases it flat (the clip is ready to fade in), false back to a box. Returns 0 (a box) to 1 (flat). */
float game_info_box_settle (bool flat);

/** How flat it is now, without moving it. */
float game_info_box_settled (void);

#endif /* GAME_INFO_BOX_H__ */
