/**
 * @file game_info_ui.h
 * @brief The redesigned Game info screen: the cover art stretched and
 *        darkened as the background, the box and the tabs down the left
 *        (game_info_tabs.h; Hero: the cover big at the top right), the title
 *        or logo, and the shown tab: Overview
 *        (badges, played, players, the description) or a list of rows.
 *        The 64DD and Retro pages keep the earlier look: the cover top
 *        right, a few facts in boxes and the description.
 *
 * Only the main page is drawn here. The pop-ups (extra info, advanced info,
 * the Expansion Pak warning, the options menu) stay with the stock screen.
 */

#ifndef GAME_INFO_UI_H__
#define GAME_INFO_UI_H__

#include "menu_state.h"
#include "ui_components.h"
#include "fonts.h"

/** How a game's page is laid out (option `game_info_layout`, Look > Game Info). */
typedef enum {
    GAME_INFO_LAYOUT_BOX,       /**< the game's box floating in a column on the left, the tabs under it */
    GAME_INFO_LAYOUT_HERO,      /**< the front cover big at the top right in its ring, the title and tabs to its left and under it */
    GAME_INFO_LAYOUT_COUNT
} game_info_layout_t;

/** The layout in use. */
game_info_layout_t game_info_ui_layout (void);

/** A layout's name, for Settings. */
const char *game_info_ui_layout_name (int choice);

/** What is behind the page (option `info_backdrop`, Look > Game Info). Hero always has the theme's background. */
typedef enum {
    GAME_INFO_BACKDROP_COVER,   /**< the game's cover, blurred and dimmed */
    GAME_INFO_BACKDROP_THEME,   /**< the theme's background, as on the other screens */
    GAME_INFO_BACKDROP_COUNT
} game_info_backdrop_t;

/** A backdrop's name, for Settings. */
const char *game_info_ui_backdrop_name (int choice);

/** Text the stock screen already knows how to produce, handed over as is. */
typedef struct {
    const char *name;           /**< the name to show at the top */
    const char *description;    /**< short description, or a placeholder */
    const char *save;           /**< save type in words */
    const char *tv;             /**< TV region in words */
    bool cheats;                /**< Datel cheats switched on for this game */
    bool patches;               /**< patches switched on for this game */
    bool clear_rdram;           /**< "clear memory before start" switched on */
    bool front_picture;         /**< the picture being shown is the front cover */
    sprite_t *logo;             /**< the game's title logo, drawn in the name's place, or NULL */
    bool logo_coming;           /**< the logo is still being read: its place stays empty, not the name for a moment */
    const char *clip;           /**< the game's preview clip (video_preview.h), or NULL */
} game_info_view_t;

/**
 * Draw the main page. Call after the shared background has been drawn.
 * @param art The box art being shown, or NULL if there is none (yet).
 */
void game_info_ui_draw (menu_t *menu, component_boxart_t *art, const game_info_view_t *view);

/**
 * True if the backdrop for the game being shown is ready and the page draws
 * it. It covers the whole screen, so the shared background underneath need
 * not be drawn. False with the Hero layout or Backdrop on Theme, which keep the
 * theme's background.
 */
bool game_info_ui_backdrop_ready (menu_t *menu);

/** The same for the game at this full path (the 64DD and Retro screens). */
bool game_info_ui_backdrop_ready_for (const char *path);

#define GAME_INFO_PAGE_BADGES   (3)

/**
 * A game other than an N64 cartridge (a 64DD disk, an emulator game), drawn
 * the same way: backdrop, cover, the line above the title, the title,
 * badges, Played and Last played (play_stats.h) and one box of its own,
 * the description and the button hints.
 */
typedef struct {
    const char *path;           /**< the game's full path: its play counts, and whose backdrop is kept */
    const char *name;
    const char *above;          /**< the grey line above the title (genre, date, maker), or NULL */
    const char *badges[GAME_INFO_PAGE_BADGES];      /**< up to three, NULL after the last */
    menu_font_style_t badge_styles[GAME_INFO_PAGE_BADGES];
    const char *fact_caption;   /**< the third box */
    const char *fact_value;
    menu_font_style_t fact_style;   /**< the value's color (STL_DEFAULT unless set) */
    const char *description;    /**< NULL: "No description available." */
    const char *a_hint;         /**< NULL: "Play" */
    const char *r_hint, *z_hint, *start_hint;   /**< NULL: not shown */
    bool pictures;              /**< ◀▶ Pictures */
    bool front_picture;         /**< the picture shown is the front cover (the backdrop is made from it) */
} game_info_page_t;

void game_info_ui_draw_page (menu_t *menu, component_boxart_t *art, const game_info_page_t *page);

/** "1998-10-26" -> "Oct 26, 1998" (or as it was, if it isn't a date). */
void game_info_ui_format_date (char *out, size_t size, const char *text);

/** Played ("12 times") and Last played ("Nov 13, 2026"), as Overview shows them; Details shows them when the save panel takes their place. */
void game_info_ui_played (menu_t *menu, char *played, size_t played_size, char *last_played, size_t last_size);

/** The review score's text ("8.5", "None") and its style; -1 if scores aren't shown. */
int game_info_ui_score (menu_t *menu, char *out, size_t size);

/** Where the cover was last drawn (x0, y0, x1, y1). @return false if it hasn't been. */
bool game_info_ui_cover_rect (int rect[4]);

/** A game started without showing this page (quick launch, Simple Mode): its
 *  cover is where the row had it, and its backdrop is made, for the start animation. */
void game_info_ui_pass_by (menu_t *menu, component_boxart_t *art);

/** Leave the cover out (the game-start animation has taken it). */
void game_info_ui_hide_cover (bool hide);

/** The blurred backdrop over the whole screen at `bright` (0-255; the page uses 0x58), see-through below 255 alpha.
 *  @return false if this game has none. */
bool game_info_ui_backdrop_draw (menu_t *menu, int bright, int alpha);

#endif /* GAME_INFO_UI_H__ */
