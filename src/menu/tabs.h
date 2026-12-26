/**
 * @file tabs.h
 * @brief Which tabs are on the tab bar, and in what order.
 *
 * The bar has up to eight places (four show at a time; the bar scrolls). The player picks what goes in each
 * (Settings > Tabs): Games, Favorites, Folders, Recent, Homebrew,
 * Collections, Retro, Hacks, one collection of its own, a folder of its
 * own (made from the Folders tab: Z, "Make ... a tab"), or nothing. Out of the box it is Games, Favorites, Folders. L and R step
 * through them.
 *
 * Games, Homebrew, Collections and Folders are the same screen (the file
 * browser): Folders shows another list, Homebrew the Games list with only
 * homebrew in it, Collections the Games list one collection at a time. So
 * this also keeps track of which of them is wanted.
 */

#ifndef TABS_H__
#define TABS_H__

#include <stdbool.h>
#include "games_ui.h"
#include "menu_state.h"

/** How many places the bar has. */
#define TABS_PLACES     (8)

/** What a place on the bar can hold (options `tab1` to `tab8` in options.ini). */
typedef enum {
    TAB_CHOICE_NONE,
    TAB_CHOICE_GAMES,
    TAB_CHOICE_FAVORITES,
    TAB_CHOICE_FOLDERS,
    TAB_CHOICE_RECENT,
    TAB_CHOICE_HOMEBREW,
    TAB_CHOICE_COLLECTIONS,
    TAB_CHOICE_RETRO,
    TAB_CHOICE_HACKS,
    TAB_CHOICE_COUNT,
    TAB_CHOICE_COLLECTION = 16,     /* 16 + a collection's number (collections.h): that collection as a tab */
    TAB_CHOICE_FOLDER = TAB_CHOICE_COLLECTION + 64,     /* the folder kept for this place (tab_names.h) as a tab */
    TAB_CHOICE_VALUES
} tab_choice_t;

/** Name of a choice, for the settings screen ("" for a value not in use: Settings skips it). */
const char *tabs_choice_name (int choice);

/** The same for one place's Shows list in Settings: a folder tab named by its folder, only where the place has one. */
const char *tabs_place_choice_name (int place, int choice);

/** The name a place's tab has when it has none of its own ("Retro", a collection's, a folder's). */
const char *tabs_place_usual_name (int place);

/** The folder a GAMES_TAB_PINNED tab shows ("/Utilities"), or NULL when it isn't a folder tab. */
const char *tabs_pinned_folder (games_tab_t tab);

/** The folders on the bar as folder tabs ("/Utilities"), each once. @param out Room for TABS_PLACES. */
int tabs_folders (const char **out);

/** How a tab shows its covers: 0 as set on Look > Style > Cover Layout, else a cover_layout_t value + 1. */
int tabs_layout (games_tab_t tab);

/** The place showing this folder ("sd:/Utilities" or "/Utilities") as a tab, or -1. */
int tabs_folder_place (const char *folder);

/**
 * Make a folder a tab, in the first place set to None. Returns the place,
 * or -1 when every place is in use. The folder from the top of the card.
 */
int tabs_add_folder (const char *folder);

/** Take a folder's tab off the bar (its place goes back to None, its name with it). */
void tabs_remove_folder (const char *folder);

/** The collection a GAMES_TAB_PINNED tab shows (its number), or -1. */
int tabs_pinned_collection (games_tab_t tab);

/** A tab's name on the bar: the name the player gave its place (tab_names.h), else its usual one. */
const char *tabs_label (games_tab_t tab);

/** One of the player's own collections was deleted: tabs that showed it go, later ones keep theirs. */
void tabs_collection_deleted (int id);

/**
 * The tabs on the bar, in order. A tab chosen twice counts once; if nothing
 * is chosen, the built-in order is used.
 * @param out Room for GAMES_TAB_COUNT tabs.
 * @return How many there are.
 */
int tabs_list (games_tab_t *out);

/** What a place (0 to 7) shows, as Settings names it: its own name if it has one, else the usual one. */
const char *tabs_place_name (int place);

/** The tab the menu opens on. */
games_tab_t tabs_first (void);

/** The tab that is open, or that Settings was opened from. */
games_tab_t tabs_current (void);

/** The tab before (-1) or after (+1) `from`, going round at the ends. */
games_tab_t tabs_step (games_tab_t from, int direction);

/** Go to a tab: sets the next screen and, for Games/Folders/Homebrew, which list it shows. */
void tabs_open (menu_t *menu, games_tab_t tab);

/**
 * The new tab's covers, or the Folders list, slide in from the side when a
 * tab is switched to. Call when L (-1) or R (+1) changes tab, after
 * tabs_open().
 */
void tabs_slide_begin (menu_t *menu, int direction);

/**
 * How far the new tab's covers still have to travel: +1 (a full step to the
 * right of where they rest) or -1 at the start, 0 once they are in place.
 * The clock starts at the first call after tabs_slide_begin(), so a slow
 * first frame on the new tab does not eat the slide.
 */
float tabs_slide (void);

/** The same for the Folders list (0 when the slide is for a row of covers, and the other way round). */
float tabs_slide_folders (void);

/** Whether the browser screen should show Folders (true) or Games (false). */
bool tabs_browser_shows_folders (void);
void tabs_browser_show_folders (bool folders);

/** Whether the browser screen's Games list should show only homebrew (the Homebrew tab). */
bool tabs_browser_shows_homebrew (void);

/** Whether the browser screen should show the Collections tab. */
bool tabs_browser_shows_collections (void);

/** Whether the browser should show the Games list on its Retro shelf (retro.h). */
bool tabs_browser_shows_retro (void);

/** Whether the browser should show the Games list on its Hacks shelf. */
bool tabs_browser_shows_hacks (void);

/** The collection tab the browser should show (GAMES_TAB_PINNED1..8), or GAMES_TAB_COUNT for none. */
games_tab_t tabs_browser_pinned (void);

#endif /* TABS_H__ */
