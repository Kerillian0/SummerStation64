/**
 * @file showcase.h
 * @brief Attract Mode's Showcase (attract.h): one game at a time, like the
 * demo in a shop window.
 *
 * The covers fade away and a random game's 3D box slides in, with its name
 * and a few facts beside it; with the Expansion Pak its clip takes the box's
 * place after a moment. Then the next game, on the other side of the screen.
 * The Menu Name (menu_name.h) stands across the top.
 *
 * It moves the cover tab's own selection, so the tab's art loader
 * (carousel_art.h) and clips (cover_clip.h) do the work for every kind of
 * game, and the press that ends it lands on the game being shown.
 */

#ifndef SHOWCASE_H__
#define SHOWCASE_H__

#include <stdbool.h>
#include <libdragon.h>
#include "menu_state.h"

/**
 * A cover tab's frame while the Showcase runs, in place of its own: call it
 * after the tab's input handling.
 * @return false if the Showcase isn't showing: the tab draws itself.
 */
bool showcase_frame (menu_t *menu, surface_t *display);

/** From attract_frame(): how far the selection moves now, to the next game (0: it stays). */
int showcase_take_move (void);

#endif /* SHOWCASE_H__ */
