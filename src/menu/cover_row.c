/**
 * @file cover_row.c
 * @brief A row of covers for a saved list of games (the Recent and Favorites tabs).
 */

#include <libdragon.h>

#include "attract.h"

#include "carousel.h"
#include "carousel_art.h"
#include "controls.h"
#include "cover_list.h"
#include "cover_grid.h"
#include "cover_grid_move.h"
#include "cover_shelf.h"
#include "hidden_games.h"
#include "cover_row.h"
#include "fonts.h"
#include "game_facts.h"
#include "menu_features.h"
#include "games_ui.h"
#include "sound.h"
#include "ui_components/constants.h"

#define ROW_MAX     (50)      /* FAVORITES_COUNT */

static bookkeeping_item_t *row_items = NULL;
static entry_t row_entries[ROW_MAX];
static int row_places[ROW_MAX];     /* each entry's place in the saved list */
static cover_list_t row;

/* Where each list's row was left (Recent and Favorites each have their
   own), so coming back from a game's info screen or from another tab returns
   to the same cover. Kept while the console is on. */
#define LISTS_REMEMBERED    (2)
static struct {
    bookkeeping_item_t *items;  /* which list; NULL = not used yet */
    int selected;               /* the cover it was on */
    int place;                  /* that game's place in the saved list */
} left[LISTS_REMEMBERED];
static int current = 0;         /* which of those the open row is */

static path_t *row_path (menu_t *menu, int index) {
    (void) menu;
    return path_clone(row_items[row_places[index]].primary_path);
}

void cover_row_open (menu_t *menu, bookkeeping_item_t *items, int count) {
    (void) menu;

    bool seen = false;
    current = 0;
    for (int i = 0; i < LISTS_REMEMBERED; i++) {
        if (left[i].items == items) {
            current = i;
            seen = true;
            break;
        }
        if (!left[i].items) {
            current = i;    /* a free place, unless this list turns up further on */
        }
    }
    int before = seen ? left[current].selected : 0;
    int last_place = seen ? left[current].place : -1;

    row_items = items;
    row.list = row_entries;
    row.entries = 0;
    row.selected = 0;
    row.path = row_path;

    for (int i = 0; i < count && row.entries < ROW_MAX; i++) {
        bookkeeping_item_t *item = &items[i];
        if (item->bookkeeping_type == BOOKKEEPING_TYPE_EMPTY || !path_has_value(item->primary_path)
            || hidden_games_is(path_get(item->primary_path))) {
            continue;   /* nothing there, or hidden from the cover tabs (hidden_games.h) */
        }
        entry_t *entry = &row_entries[row.entries];
        entry->name = path_last_get(item->primary_path);
        entry->type = (item->bookkeeping_type == BOOKKEEPING_TYPE_DISK) ? ENTRY_TYPE_DISK : ENTRY_TYPE_ROM;
        entry->size = 0;
        entry->index = i;
        row_places[row.entries] = i;
        row.entries++;
    }

    if (seen) {
        /* A list shown before: back to the same game, or (after one was
           removed) to the one that took its place. */
        row.selected = (before < row.entries) ? before : (row.entries - 1);
        if (row.selected < 0) {
            row.selected = 0;
        }
        for (int i = 0; i < row.entries; i++) {
            if (row_places[i] == last_place) {
                row.selected = i;
            }
        }
    }
    left[current].items = items;
    left[current].selected = row.selected;
    left[current].place = (row.entries > 0) ? row_places[row.selected] : -1;

    cover_list_use(&row);
}

int cover_row_process (menu_t *menu) {
    if (row.entries <= 0) {
        return -1;
    }

    int grid_rows = (cover_grid_on() || cover_shelf_on()) ? controls_grid_rows(menu) : 0;
    if (controls_consume_flip_request() && carousel_art_flip()) {
        sound_play_effect(SFX_CURSOR);
    }

    /* controls_remap_tabs() has turned left/right into "up" and "down". */
    bool wrap = menu->settings.wrap_file_list_scrolling && row.entries > 1;
    int to = cover_shelf_on() ? cover_grid_step_by(row.selected, row.entries, grid_rows, wrap, COVER_SHELF_SPINES)
        : cover_grid_step(row.selected, row.entries, grid_rows, wrap);
    if (to != row.selected) {
        row.selected = to;      /* a grid: up or down a row, or a page */
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_up && (row.selected > 0 || wrap)) {
        row.selected = (row.selected > 0) ? (row.selected - 1) : (row.entries - 1);
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down && (row.selected < (row.entries - 1) || wrap)) {
        row.selected = (row.selected < (row.entries - 1)) ? (row.selected + 1) : 0;
        sound_play_effect(SFX_CURSOR);
    }
    /* Left alone: the covers drift on their own, the selection moving on silently (attract.h). */
    int drift = attract_frame(row.entries);
    if (drift) {
        row.selected = (row.selected + drift + row.entries) % row.entries;
    }

    left[current].selected = row.selected;
    left[current].place = row_places[row.selected];
    return left[current].place;
}

void cover_row_random (void) {
    if (row.entries < 2) {
        return;
    }
    int pick = (int) (getentropy32() % (uint32_t) (row.entries - 1));
    if (pick >= row.selected) {
        pick++;     /* never the game already selected */
    }
    row.selected = pick;
    left[current].selected = row.selected;
    left[current].place = row_places[row.selected];
}

void cover_row_draw (menu_t *menu, const char *empty_message, const char *z_action) {
    if (row.entries <= 0) {
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = DISPLAY_WIDTH,
            .height = DISPLAY_HEIGHT - GAMES_UI_TOPBAR_BOTTOM,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, 0, GAMES_UI_TOPBAR_BOTTOM, "%s", empty_message);
        return;
    }

    uint64_t covers_began = get_ticks_us();
    carousel_draw(menu);
    attract_time(ATTRACT_TIME_COVERS, (uint32_t) (get_ticks_us() - covers_began));
    if (games_ui_minimal() || games_ui_grid_here()) {
        return;     /* Look > Style > Minimal, or a grid: no button hints */
    }
    games_ui_hints_backdrop_draw();

    const char *tap = "Load";
    const char *hold = NULL;
    if (row_entries[row.selected].type == ENTRY_TYPE_ROM) {
        controls_rom_actions(&tap, &hold);
    }
    int x = games_ui_hint_draw(GAMES_UI_HINTS_X, 0, "A", tap);
    if (hold) {
        games_ui_hint_draw(x, 0, "Hold", hold);
    }
    x = GAMES_UI_HINTS_X;
    if (row_entries[row.selected].type == ENTRY_TYPE_ROM && features_enabled(FEATURE_BOX_3D)) {
        x = games_ui_hint_draw(x, 1, "B", "Inspect");   // hold B to turn the 3D Box (box_motion.h)
    }
    if (z_action) {
        games_ui_hint_draw(x, 1, "Z", z_action);
    }
}

void cover_row_after_draw (menu_t *menu) {
    if (row.entries > 0) {
        carousel_art_update(menu, features_enabled(FEATURE_SIDE_COVERS));
    }
}

void cover_row_close (menu_t *menu) {
    carousel_art_leave(menu);   /* free the covers, or keep them while Game info is open */
    game_facts_reset();
    cover_list_use(NULL);
    row_items = NULL;
}
