/**
 * @file accent_follow.h
 * @brief Accent From Cover (option `accent_follow`, Look > Theme): on the cover
 *        rows the theme's accent color (the selected tab, the ring, the
 *        position bar, badges...) eases to the selected cover's own color.
 *
 * The cover's color is the one Tint Ring From Art finds (art_tint.h); a cover
 * with no strong color brings the theme's own accent back. Only for the
 * frame: every frame starts with the theme's accent again, so other screens
 * never see a cover's color.
 */

#ifndef ACCENT_FOLLOW_H__
#define ACCENT_FOLLOW_H__

#include "menu_state.h"

/** At the start of each frame (menu.c): the theme's own accent again. */
void accent_follow_frame_begin (void);

/** A cover row, before it draws anything: `index` is the selected entry. */
void accent_follow_cover_row (menu_t *menu, int index);

/** Name of an option value, for Settings ("Off", "On"). */
const char *accent_follow_name (int value);

#endif /* ACCENT_FOLLOW_H__ */
