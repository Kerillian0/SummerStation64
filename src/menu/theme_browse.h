/**
 * @file theme_browse.h
 * @brief The Theme list in Settings: a row of colour squares beside each
 *        theme, and the theme the cursor rests on shown live behind Settings.
 *
 * The squares are the background's two colours, the panel, the accent and the
 * text. Built-in themes are read when the list opens, card themes one a frame
 * (each is a file on the card), and kept until Settings reads the themes
 * folder again. After 300 ms on a row its theme is shown (background, panels,
 * text colours); B puts the theme in use back, A keeps the new one (the caller
 * applies it as usual).
 */

#ifndef THEME_BROWSE_H__
#define THEME_BROWSE_H__

#include <stdbool.h>

#define THEME_BROWSE_SWATCH_WIDTH   (92)    /**< width of a row of squares, in pixels */

/** The list opened, with these choices in this order. */
void theme_browse_open (const int *choices, int count);

/** Each frame while the list is open: `choice` is the row under the cursor. */
void theme_browse_step (int choice);

/** Draw `choice`'s squares with their left edge at x, centred on a row from y of this height. Nothing until they are known. */
void theme_browse_swatch_draw (int choice, int x, int y, int row_height);

/** The list closed. `kept` false (B): the theme in use comes back if another was shown. */
void theme_browse_close (bool kept);

#endif /* THEME_BROWSE_H__ */
