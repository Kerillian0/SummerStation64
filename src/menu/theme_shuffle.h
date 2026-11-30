/**
 * @file theme_shuffle.h
 * @brief Theme Shuffle: a different theme each time the menu starts.
 *
 * Look > Theme > Theme Shuffle: Off, All Themes (every built-in and card
 * theme, but the old From SD Card file only if marked) or Marked Only (the
 * themes marked with Z in the Theme list, shown with a yellow *; marks can
 * be made whatever the setting). At every
 * start, power-on or RESET, and when another player is picked, the Theme
 * row becomes a theme from the pool other than the one it was. The Night
 * Theme and a collection's theme still take over as before, and Mix and
 * Match still holds its music, sounds and font. Marks are per player, in
 * menu/shufflemarks.txt (built-ins by number, card themes by folder name).
 */

#ifndef THEME_SHUFFLE_H__
#define THEME_SHUFFLE_H__

#include <stdbool.h>

typedef enum {
    THEME_SHUFFLE_OFF,
    THEME_SHUFFLE_ALL,
    THEME_SHUFFLE_MARKED,
    THEME_SHUFFLE_COUNT
} theme_shuffle_t;

/** Name of an option value, for Settings. */
const char *theme_shuffle_name (int value);

/** Pick this start's theme (once per start and player; theme.c and menu.c call it before the theme is used). */
void theme_shuffle_start (void);

/** True if this Theme choice is marked for the shuffle. */
bool theme_shuffle_marked (int choice);

/** Mark or unmark a Theme choice (saved when the list closes, theme_shuffle_flush()). */
void theme_shuffle_toggle (int choice);

/** Save the marks if they changed. */
void theme_shuffle_flush (void);

#endif /* THEME_SHUFFLE_H__ */
