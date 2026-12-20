/**
 * @file game_info_tabs.h
 * @brief The tabs of a game's Game info screen: Overview, Details, Saves,
 *        Notes, Cheats and Manual, down the left under the cover.
 *
 * Two levels. On the rail (where the screen opens) ▲▼ pick a tab, its
 * content showing at once, and A goes into it. Inside a tab ▲▼ scroll it or
 * move through its rows, A does the picked row, B goes back to the rail.
 * The screen (views/load_rom.c) fills the shown tab's rows when asked
 * (game_info_tabs_wants_rows()) and acts on A; game_info_ui.c draws the rail,
 * and the rows of every tab but Overview, which it draws itself. The tab
 * last looked at is kept until the console is switched off (no card write).
 * L and R are left free: later, other groups of tabs (a game's manual,
 * soundtrack, guides).
 */

#ifndef GAME_INFO_TABS_H__
#define GAME_INFO_TABS_H__

#include <stdbool.h>

#include "fonts.h"
#include "menu_state.h"

typedef enum {
    GAME_INFO_TAB_OVERVIEW,
    GAME_INFO_TAB_DETAILS,
    GAME_INFO_TAB_SAVES,
    GAME_INFO_TAB_NOTES,
    GAME_INFO_TAB_CHEATS,
    GAME_INFO_TAB_MANUAL,   /* only for a game with one (manual_reader.h); A opens the reader */
    GAME_INFO_TABS,
} game_info_tab_t;

/** A game's page opens, on the rail: its rows are to be filled again, its tabs not greyed. The tab shown stays. */
void game_info_tabs_open (void);

/** Leaving the screen: the rows' and the text's memory given back. */
void game_info_tabs_close (void);

game_info_tab_t game_info_tabs_current (void);

/** Show a tab greyed in the rail (it has nothing for this game). It can still be looked at. */
void game_info_tabs_grey (game_info_tab_t tab, bool grey);

/** Leave a tab out of the rail (a game without a manual). Until the next game_info_tabs_open(). */
void game_info_tabs_hide (game_info_tab_t tab);

/** True once each time the shown tab's rows need filling (it was just opened or changed to). */
bool game_info_tabs_wants_rows (void);

/** Empty the shown tab's rows, to fill them again (after a change). Keeps the selection where it can. */
void game_info_tabs_rows_clear (void);

/**
 * Add a row to the shown tab: the label on the left (dim), the value on the
 * right in `style`. A NULL label gives a line of its own, the whole width,
 * dim. A row with an `action` (not 0) can be picked with ▲▼, and A does it;
 * `verb` is A's hint for it ("Open").
 */
void game_info_tabs_row (const char *label, const char *value, menu_font_style_t style, int action, const char *verb);

/** A row that switches something (a cheat): its name on the left, On or Off at the right; A ("Switch") does `action`. */
void game_info_tabs_switch_row (const char *name, bool on, int action);

/** A text at the top of the shown tab, wrapped to its width, above its rows (a note); "" for none. Cleared with the rows. */
void game_info_tabs_text (const char *text);

/**
 * ▲▼, A on the rail and B inside a tab, each frame before the screen's own buttons.
 * @return true if it used the press.
 */
bool game_info_tabs_process (menu_t *menu);

/** Inside a tab (not on the rail): ▲▼ and A work on the tab's content. */
bool game_info_tabs_inside (void);

/** Inside a tab, the picked row's action, or 0 (A does nothing there). */
int game_info_tabs_action (void);

/** The hints for A, B and ▲▼ where the player is; A's is NULL when A does nothing. */
const char *game_info_tabs_a_hint (void);
const char *game_info_tabs_b_hint (void);
const char *game_info_tabs_updown_hint (void);

/** The rail of tabs in the box (x0, y0, x1, y1): the tabs share its height. */
void game_info_tabs_draw_rail (int x0, int y0, int x1, int y1);

/** The shown tab's rows in the box (x0, y0, x1, y1), on a panel of `panel`; framed in the accent color while inside it. */
void game_info_tabs_draw_rows (int x0, int y0, int x1, int y1, color_t panel);

/** An accent frame 2 pixels wide inside the box (the content the player is in). */
void game_info_tabs_frame (int x0, int y0, int x1, int y1);

#endif /* GAME_INFO_TABS_H__ */
