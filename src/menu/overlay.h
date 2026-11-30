/**
 * @file overlay.h
 * @brief Seasonal overlays: snow, falling leaves, fireflies or cherry petals
 *        drifting over the background, behind the covers and text.
 *
 * Option `overlay` (Look > Theme > Overlay): Theme's (whatever the
 * theme's `overlay` key asks for, usually none), Off, one of the kinds (snow,
 * leaves, fireflies, petals, rising embers, rain, storm, twinkling stars, bubbles, confetti, dust motes), or By Season (winter snow, spring petals, summer fireflies, autumn leaves, by the
 * clock's month). Drawn on the cover rows and Folders only, right after the
 * background. 16-48 small tinted pictures moved by the clock; a few hundred
 * bytes of pictures and a small table.
 */

#ifndef OVERLAY_H__
#define OVERLAY_H__

#include <stdbool.h>

/** Option values (OPTION_OVERLAY). */
typedef enum {
    OVERLAY_CHOICE_THEME,
    OVERLAY_CHOICE_OFF,
    OVERLAY_CHOICE_SNOW,
    OVERLAY_CHOICE_LEAVES,
    OVERLAY_CHOICE_FIREFLIES,
    OVERLAY_CHOICE_PETALS,
    OVERLAY_CHOICE_SEASON,
    OVERLAY_CHOICE_EMBERS,  /* new kinds go last: options.ini keeps the number */
    OVERLAY_CHOICE_RAIN,
    OVERLAY_CHOICE_STORM,
    OVERLAY_CHOICE_STARS,
    OVERLAY_CHOICE_BUBBLES,
    OVERLAY_CHOICE_CONFETTI,
    OVERLAY_CHOICE_DUST,
    OVERLAY_CHOICE_COUNT
} overlay_choice_t;

/** Name of an option value, for Settings. */
const char *overlay_choice_name (int choice);

/** At the start of each frame (menu.c): no screen has asked for the overlay yet. */
void overlay_frame_begin (void);

/** A screen that shows the overlay (cover rows, Folders), before it draws the background. */
void overlay_here (void);

/** Edit Theme, each frame: show the theme's own overlay here, whatever the player's Overlay setting (with overlay_here()). */
void overlay_show_theme_here (void);

/** True if a screen asked for the overlay this frame (the background effects show there too, bg_effect.h). */
bool overlay_shown_here (void);

/** Draw it over the background just drawn, at `bright` (0-255; the start-up fade). theme.c calls it. */
void overlay_draw (int bright);

#endif /* OVERLAY_H__ */
