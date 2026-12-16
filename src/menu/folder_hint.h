/**
 * @file folder_hint.h
 * @brief Tells the player when other folders on the card hold games the
 *        Games tab isn't showing.
 *
 * The Games tab lists the start folder and the folders added to it
 * (games_folders.h). Games anywhere else show only on the Folders tab, which
 * players took for "covers only work at the top of the card" (Reddit,
 * 2026-12). Once per start, while the Games tab sits still and the idle
 * reader (game_learn.h) has finished, the card's top folders are looked
 * through, one a frame, each only until its first game (in it or one folder
 * down, as adding it would show). If some hold games the Games tab doesn't
 * show, a note says which and how to add them, for a few seconds.
 *
 * Left out: the menu's own, hidden and system folders, the start folder,
 * added folders and folder tabs. The same set of folders is pointed out only
 * once (option folder_hint, the console's): a folder kept off the Games tab
 * on purpose isn't nagged about, a new one is.
 */

#ifndef FOLDER_HINT_H__
#define FOLDER_HINT_H__

#include "menu_state.h"

/** Once a frame on the Games tab, after the frame has been handed over (browser.c). */
void folder_hint_update (menu_t *menu);

/** The note, while it shows (browser.c, over the covers). */
void folder_hint_draw (void);

#endif /* FOLDER_HINT_H__ */
