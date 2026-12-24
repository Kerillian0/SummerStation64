/**
 * @file folders_ui.h
 * @brief The Folders tab.
 *
 * Every file and folder by its real name, one per line. Beside the list a
 * panel shows what the highlighted one is: a folder's covers and how many
 * games it holds, a game's cover, a file's kind and size (folder_peek.h);
 * or (Games > Files > Folders Layout) the plain list, full width, with sizes.
 * This is where pictures, music, text files and zips are opened, and where
 * the start folder (the one the Games tab shows) is chosen.
 */

#ifndef FOLDERS_UI_H__
#define FOLDERS_UI_H__

#include "menu_state.h"

/** Option `folders_layout`. */
typedef enum {
    FOLDERS_LAYOUT_PREVIEW,     /**< the list with a panel beside it (the default) */
    FOLDERS_LAYOUT_PLAIN,       /**< the list alone, full width, with sizes */
    FOLDERS_LAYOUT_COUNT
} folders_layout_t;

/** Name of a Folders Layout value, for Settings. */
const char *folders_ui_layout_name (int value);

/** Draw the current folder's path and its list, under the tab bar. */
void folders_ui_draw (menu_t *menu);

/** After the frame was handed to the graphics chip: read a little more for the panel. */
void folders_ui_after_draw (menu_t *menu);

/** Let go of the laid-out text kept for the rows (when leaving the Folders tab). */
void folders_ui_forget (void);

#endif /* FOLDERS_UI_H__ */
