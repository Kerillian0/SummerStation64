/**
 * @file wallpaper.h
 * @brief A game's cover as the menu's wallpaper, blurred and dimmed, in place
 *        of the theme's background (option `wallpaper`, Look > Theme).
 *
 * Theme: the theme's background, as before.
 * Selected Cover: on the cover rows (Games, the shelves, Recent, Favorites),
 *   the selected game's cover; moving to another game dips the picture to
 *   dark and brings the new one up. Other screens keep the theme's.
 * Chosen Cover: one cover the player picked with Z > "Use as wallpaper", on
 *   every screen. Its small copy is kept per player in menu/wallpaper.bin, so
 *   nothing has to be looked up at power-on.
 *
 * The picture is a tiny averaged copy of the cover (about 40 pixels wide,
 * 2-4 KB) stretched over the screen with smoothing, like Game info's
 * backdrop.
 * Picture: the player's own, set from the image viewer (open a PNG or JPG in
 *   the Folders tab), on every screen. ui_components/background.c keeps it on
 *   the card and draws it whole, which takes 600 KB; without the Expansion Pak
 *   a small copy of it (38 KB) is stretched over the screen here instead.
 * Safe Mode shows the theme.
 */

#ifndef WALLPAPER_H__
#define WALLPAPER_H__

#include <stdbool.h>
#include "menu_state.h"

typedef enum {
    WALLPAPER_THEME,
    WALLPAPER_SELECTED,
    WALLPAPER_CHOSEN,
    WALLPAPER_PICTURE,
    WALLPAPER_COUNT
} wallpaper_mode_t;

/** Name of an option value, for Settings. */
const char *wallpaper_name (int choice);

/** At the start of each frame (menu.c): no cover row has asked yet. */
void wallpaper_frame_begin (void);

/** A cover row, before it draws the background: `index` is the selected entry. */
void wallpaper_cover_row (menu_t *menu, int index);

/**
 * Draw the wallpaper over (x0, y0)-(x1, y1) at `bright` (0-255) and `alpha`
 * (255 solid; less: over what is there). False when the theme's background
 * should be drawn instead (theme.c asks first).
 */
bool wallpaper_draw (int x0, int y0, int x1, int y1, int bright, int alpha);

/** Z > "Use as wallpaper": keep this entry's cover as the Chosen Cover. False if it has no cover (yet). */
bool wallpaper_use_cover (menu_t *menu, int index);

/** Whether Wallpaper is on Picture (never in Safe Mode). */
bool wallpaper_picture_wanted (void);

/** The player set a new picture (background.c has saved it): Wallpaper goes to Picture. */
void wallpaper_picture_set (void);

/** The player's picture was deleted: Wallpaper goes back to the theme's. */
void wallpaper_picture_removed (void);

#endif /* WALLPAPER_H__ */
