/**
 * @file simple_pick.h
 * @brief Simple Mode's checklist: which games it shows (simple_mode.h).
 *
 * Settings > Console > Controls > Simple Mode... opens it. Every game the
 * Games tab has read is listed, whatever tab it lives on, a system at a
 * time (N64, Homebrew, Hacks, 64DD, NES, SNES, Game Boy, ...): A ticks one,
 * L and R change system, C-up and C-down go a page, START turns Simple Mode
 * on (asking first) and B goes back. The ticked games are the player's own
 * collection "Simple Mode" (my_collections.h), written once on the way out,
 * so it can also be filled with Z on a cover or by the Companion. With
 * nothing ticked, Simple Mode locks to the tab Settings was opened from.
 *
 * It shows on the browser's screen, which reads the Games list if need be.
 */

#ifndef SIMPLE_PICK_H__
#define SIMPLE_PICK_H__

#include <stdbool.h>
#include <libdragon.h>
#include "menu_state.h"

/** Go to the checklist. */
void simple_pick_open (menu_t *menu);

/**
 * The browser's frame while the checklist is showing.
 * @return false if it isn't, or has just closed: the browser carries on.
 */
bool simple_pick_frame (menu_t *menu, surface_t *display);

#endif /* SIMPLE_PICK_H__ */
