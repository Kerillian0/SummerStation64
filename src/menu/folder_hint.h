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
 * show, a prompt says which and how to add them, until A ("I understand").
 *
 * Left out: the menu's own, hidden and system folders, the start folder,
 * added folders and folder tabs. Once A was pressed it never comes back,
 * whatever folders change later and whoever plays (option folder_hint, the
 * console's). It used to return for every change in the set of folders,
 * which the owner found annoying (2026-12-24). Switched off before the
 * press, it shows at the next start.
 */

#ifndef FOLDER_HINT_H__
#define FOLDER_HINT_H__

#include "menu_state.h"

/** Once a frame on the Games tab, after the frame has been handed over (browser.c). */
void folder_hint_update (menu_t *menu);

/** The prompt's buttons. @return true while it shows: nothing else may act on them. */
bool folder_hint_process (menu_t *menu);

/** The prompt, while it shows (browser.c, over the covers). */
void folder_hint_draw (void);

/** Longest folder path kept ("/N64(US)"), with its end. */
#define FOLDER_HINT_NAME    (64)

/** Whether the Games tab reads a folder ("/SNES") already: the start folder, an added one or a folder tab. */
bool folder_hint_shown (menu_t *menu, const char *folder);

/** The card's top folders ("/SNES") the Games tab doesn't read, at most `most`, skipping the menu's, hidden and system ones. @return how many. */
int folder_hint_top_folders (menu_t *menu, char (*out)[FOLDER_HINT_NAME], int most);

/**
 * The games in a folder ("/SNES"), counting up to `most`; `inside_too` also
 * counts the folders one level down that the Games tab doesn't read already
 * (what adding the folder would show).
 */
int folder_hint_games_in (menu_t *menu, const char *folder, bool inside_too, int most);

#endif /* FOLDER_HINT_H__ */
