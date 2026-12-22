/**
 * @file games_ui.h
 * @brief Shared pieces of the redesigned Games screens: the tab bar with
 *        the clock, the title panel and the position bar.
 */

#ifndef GAMES_UI_H__
#define GAMES_UI_H__

#include "fonts.h"
#include "game_facts.h"
#include "ui_components/constants.h"
#include "menu_state.h"

typedef enum {
    GAMES_TAB_GAMES,
    GAMES_TAB_RECENT,
    GAMES_TAB_FAVORITES,
    GAMES_TAB_FOLDERS,
    GAMES_TAB_HOMEBREW,
    GAMES_TAB_COLLECTIONS,
    GAMES_TAB_RETRO,
    GAMES_TAB_HACKS,
    GAMES_TAB_PINNED1,      /* a collection of its own on the bar, in the first place (tabs.h) */
    GAMES_TAB_PINNED2,
    GAMES_TAB_PINNED3,
    GAMES_TAB_PINNED4,
    GAMES_TAB_PINNED5,
    GAMES_TAB_PINNED6,
    GAMES_TAB_PINNED7,
    GAMES_TAB_PINNED8,
    GAMES_TAB_COUNT
} games_tab_t;

/** Bottom edge of the tab bar, for laying out what goes under it. */
#define GAMES_UI_TOPBAR_BOTTOM  (56)

/** Where a list under the tab bar starts (Recent, Favorites). */
#define GAMES_UI_LIST_TOP       (GAMES_UI_TOPBAR_BOTTOM + 6)

/**
 * Tab bar across the top: the tabs the player chose (see tabs.h), and on the right the clock with
 * the memory badge under it (feature `memory_badge`). L and R switch tabs.
 */
void games_ui_topbar_draw (menu_t *menu, games_tab_t selected);

/** The tab the tab bar last showed as selected. */
games_tab_t games_ui_tab_shown (void);

/**
 * This frame's screen is a grid of covers (cover_grid.h): the title panel
 * goes to the bottom, the position bar down the right side, and the pieces
 * under the tab bar (memory, controllers, player) make way. Set it before
 * the tab bar is drawn; menu.c clears it at the start of every frame.
 */
void games_ui_set_grid (bool on);
bool games_ui_grid_here (void);

/** The filter in use, down the left side of a grid, one letter under another; "All" in grey. */
void games_ui_filter_tag_draw (const char *label);

/** Where the band behind the button hints is drawn (a grid has none: its title panel, where Vee's words go). */
void games_ui_hints_rect (int *x0, int *y0, int *x1, int *y1);

/** How the Controller, Rumble and Transfer Pak badges look (option `pak_badges`). */
typedef enum {
    PAK_BADGES_OFF,
    PAK_BADGES_PLAIN,       /**< grey words, like the player count */
    PAK_BADGES_COLORED,     /**< each in its own colored box, like Save found (the default) */
    PAK_BADGES_COUNT
} pak_badges_t;

/** Name of a pak_badges_t choice, for Settings. */
const char *games_ui_pak_badges_name (int choice);

/** How the selected cover is marked on the cover rows (option `selection`). */
typedef enum {
    SELECTION_RING,         /**< a frame all round it */
    SELECTION_CORNERS,      /**< a bracket at each corner */
    SELECTION_OFF,          /**< nothing: the selected cover stands out by its size alone (the default) */
    SELECTION_COUNT
} selection_style_t;

/** Name of a selection_style_t choice, for Settings. */
const char *games_ui_selection_name (int choice);

/** A dump mark (dump_state_t from dump_check.h): a 20 px colored disc with a check, ? or cross. */
void games_ui_dump_mark_draw (int x, int y, int state);

/** A dump mark and its word, centered in a hint row (0 top, 1 bottom). */
void games_ui_hint_mark_draw (int row, int state, const char *label, int style);

/** The color of a review score in tenths: green from 7.5, yellow from 5.0, red below, gray for none (0). */
menu_font_style_t games_ui_review_style (int review);

/**
 * Dark panel with the selected entry's name. Under it: badges for a game
 * whose facts are known, otherwise the plain line of detail. `review` is the
 * game's review score in tenths, shown at the right of the name line: 0 if it
 * has none (its room is still kept, so the name never changes width), -1 for
 * no room at all (a collection's card).
 */
/** The next games_ui_title_panel_draw() also shows this boxed badge, after the status badge (a collection's Complete). */
void games_ui_title_panel_badge (const char *label, menu_font_style_t style);

void games_ui_title_panel_draw (const char *title, const char *detail, const char *lead, bool hack, bool is_new, const char *with, const game_facts_t *facts, int review, int status);

/**
 * A word in a small box, as wide as its text (`boxed` false draws the word
 * alone). @return Where the next one goes.
 */
int games_ui_badge (int x, int y, const char *label, menu_font_style_t style, bool boxed);

/**
 * "You are here" bar: first letter, a track with a marker, and "13 of 79".
 * @param name The name the list is sorted by (the file name), so the letter
 *             matches the order: "Legend of Zelda, The" is under L, not T.
 */
void games_ui_position_draw (const char *title, int selected, int count, const char *label);

/**
 * The title panel and the button hints share these edges: a little wider
 * than the position bar, and well clear of the edges a CRT hides.
 */
#define GAMES_UI_CONTENT_X0 (VISIBLE_AREA_X0 + 48)
#define GAMES_UI_CONTENT_X1 (VISIBLE_AREA_X1 - 48)

/** A box with rounded corners (when Rounded Corners is on) in any color, see-through ones too. */
void games_ui_round_fill (int x0, int y0, int x1, int y1, color_t color);

/** Left edge of the button hints along the bottom. They sit in two rows. */
/** The lowest the memory badge under the clock reaches. */
#define GAMES_UI_MEMORY_BOTTOM  (GAMES_UI_TOPBAR_BOTTOM + 36)

/**
 * The parts of the screen the pieces above cover, handed one by one to
 * `rect` (x0, y0, x1, y1); none overlap. For the fade-in, which darkens
 * only what is drawn on top of the background. With `bare_only`, just the
 * parts that sit straight on the background with nothing behind them (tab
 * bar, memory badge, position bar): there the background is first put
 * back at full brightness, so it is not darkened twice.
 */
void games_ui_fade_rects (void (*rect) (int, int, int, int), bool bare_only);

#define GAMES_UI_HINTS_X    (GAMES_UI_CONTENT_X0)

/**
 * A see-through dark band behind the two rows of hints, like the title
 * panel's, so a busy background doesn't run through the text. Draw it
 * before the hints.
 */
void games_ui_hints_backdrop_draw (void);

/**
 * One button hint: the button in a small box, then what it does.
 * @param row 0 for the upper row, 1 for the lower one.
 * @return Where the next hint in that row goes.
 */
int games_ui_hint_draw (int x, int row, const char *button, const char *action);

/** The same at a height of its own, for a screen whose hints aren't in those two rows. */
int games_ui_hint_draw_at (int x, int y, const char *button, const char *action);

/** How much room a hint takes. */
int games_ui_hint_width (const char *button, const char *action);

/** The same, placed against the right edge. */
void games_ui_hint_right_draw (int row, const char *button, const char *action);

/** Two hints side by side against the right edge ("C◀▶ Scroll  C▲▼ Filter"). */
void games_ui_hint_pair_right_draw (int row, const char *button1, const char *action1, const char *button2, const char *action2);

/**
 * Each tabbed screen says "I am showing" when it opens, so that a screen
 * opened from it (a game's info) knows where B should go back to.
 */
void games_ui_set_origin (menu_mode_t tab);

/** A time of day as the player likes it (option `clock_24h`): "2:35 PM" or "14:35". */
void games_ui_time (char *out, size_t size, int hour, int minute);

/** Name of a Clock setting value: "12-Hour (2:35 PM)" / "24-Hour (14:35)". */
const char *games_ui_clock_name (int value);
menu_mode_t games_ui_origin (void);

/** Option `tab_style` (Look > Style > Boxes... > Tab Bar): how the tabs are drawn. */
typedef enum {
    TAB_STYLE_FILLED,       /**< boxes, the selected one filled with the accent color (the usual) */
    TAB_STYLE_UNDERLINE,    /**< names only, an accent bar under the selected one */
    TAB_STYLE_TEXT,         /**< names only, the selected one brighter */
    TAB_STYLE_COUNT
} tab_style_t;

/** Option `clock_style` (Look > Style > Boxes... > Clock Style). */
typedef enum {
    CLOCK_STYLE_PILL,       /**< in a box like the tabs (the usual) */
    CLOCK_STYLE_PLAIN,      /**< the time alone */
    CLOCK_STYLE_HIDDEN,
    CLOCK_STYLE_COUNT
} clock_style_t;

/** Name of a title panel badge's value (Look > Badges > Title Panel Badges...): "Shown", "Hidden". */
const char *games_ui_badge_shown_name (int value);

/** Names of the Tab Bar and Clock values, for Settings. */
const char *games_ui_tab_style_name (int value);
const char *games_ui_clock_style_name (int value);

/** Look > Style > Minimal: the cover rows leave out the button hints and the position bar. */
bool games_ui_minimal (void);

/** Name of a Minimal value, for Settings ("Off", "On"). */
const char *games_ui_minimal_name (int value);

/**
 * How solid a box is, from a Look > Style > Boxes... slider (OPTION_TAB_BOXES,
 * OPTION_TITLE_BOX, OPTION_VEE_BOX): 0 no box at all, 1-9 see-through in
 * even steps (9 = 85%, the title panel's usual), 10 solid.
 */
uint8_t games_ui_box_alpha (int option);

/** A box with a 2 px edge of another color round it (Vee's words box). A see-through box keeps the edge from showing through it. */
void games_ui_edged_fill (int x0, int y0, int x1, int y1, color_t inside, color_t edge);

/** Option `player_shown` (Look > Badges > Player): the player under the tabs, with two or more profiles. */
typedef enum {
    PLAYER_SHOWN_BOTH,      /**< picture and name (the usual) */
    PLAYER_SHOWN_PICTURE,   /**< the picture alone */
    PLAYER_SHOWN_HIDDEN,
    PLAYER_SHOWN_COUNT
} player_shown_t;

/** Name of a Player value, for Settings. */
const char *games_ui_player_shown_name (int value);

#endif /* GAMES_UI_H__ */
