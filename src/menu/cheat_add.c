/**
 * @file cheat_add.c
 * @brief The Add Cheats screen (see cheat_add.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>

#include "cheat_add.h"
#include "cheat_lists.h"
#include "cheat_menu.h"
#include "cheat_text.h"
#include "dump_check.h"
#include "fonts.h"
#include "games_filter.h"
#include "games_ui.h"
#include "letter_wheel.h"
#include "path.h"
#include "screenshot.h"
#include "settings_search.h"
#include "sound.h"
#include "theme.h"
#include "ui_components.h"
#include "ui_components/constants.h"

#define LIST_X0     (GAMES_UI_CONTENT_X0)
#define LIST_X1     (GAMES_UI_CONTENT_X1)
#define TITLE_Y     (30)
#define ROW_HEIGHT  (20)
#define ROWS_Y      (TITLE_Y + 30)
#define ROWS        (16)
#define BOX_SIZE    (14)
#define NAME_X      (LIST_X0 + 34)
#define BAR_WIDTH   (4)
#define NOTE_MS     (3000)
#define QUERY_MOST  (20)
#define GROUP_ROW   (0x80)      /* a row that is a group's name: this plus the group's first item */

static char *text = NULL;       /* the list, cut up; NULL while the screen isn't showing */
static cheat_item_t *items = NULL;
static int count = 0;
static const char *must = "";
static uint8_t *rows = NULL;    /* an item, or a group's name (GROUP_ROW) */
static int row_count = 0;
static int row = 0;
static char query[QUERY_MOST + 1] = "";
static char note[96] = "";
static uint64_t note_until = 0;

_Static_assert(CHEAT_MENU_MOST <= GROUP_ROW, "a row holds an item's number and GROUP_ROW");

/* Laying text out is the slow part: each row's text is kept while it is on screen (its place is its number, round the window). */
static struct { int row; rdpq_paragraph_t *text; } kept[ROWS];

static void kept_free (void) {
    for (int i = 0; i < ROWS; i++) {
        if (kept[i].text) {
            rdpq_paragraph_free(kept[i].text);
        }
        kept[i].text = NULL;
        kept[i].row = -1;
    }
}

static void free_list (void) {
    if (text) {
        rspq_wait();    /* the last frame's text may still be drawing */
        kept_free();
    }
    free(text);
    free(items);
    free(rows);
    text = NULL;
    items = NULL;
    rows = NULL;
    count = row_count = 0;
}

static void say (const char *what) {
    snprintf(note, sizeof(note), "%s", what);
    note_until = get_ticks_ms() + NOTE_MS;
    sound_play_effect(SFX_ERROR);
}

/* The rows for what was searched (all of them for nothing), each group under its name. */
static void fill_rows (void) {
    const char *group = NULL;
    row_count = 0;
    for (int i = 0; i < count; i++) {
        if (query[0] && settings_search_match(query, items[i].name, NULL) == SETTINGS_SEARCH_NONE) {
            continue;
        }
        if (!group || strcmp(group, items[i].group) != 0) {
            group = items[i].group;
            rows[row_count++] = GROUP_ROW | i;
        }
        rows[row_count++] = i;
    }
    row = (row_count > 1) ? 1 : 0;
    rspq_wait();
    kept_free();
}

int cheat_add_available (menu_t *menu) {
    if (!is_memory_expanded() || games_filter_is_hack_path(menu, path_get(menu->load.rom_path))) {
        return 0;
    }
    return cheat_lists_find(menu->load.rom_info.game_code, menu->load.rom_info.version);
}

bool cheat_add_open (menu_t *menu) {
    text = cheat_lists_load();
    items = malloc(sizeof(cheat_item_t) * CHEAT_MENU_MOST);
    rows = malloc(CHEAT_MENU_MOST * 2);
    if (text && items && rows) {
        count = cheat_text_list(text, items, CHEAT_MENU_MOST, &must);
    }
    if (count == 0 || !cheat_menu_pick_open(menu, items, count)) {
        free_list();
        return false;
    }
    query[0] = '\0';
    note_until = 0;
    fill_rows();
    debugf("cheats: %d to pick from\n", count);
    return true;
}

bool cheat_add_showing (void) {
    return text != NULL;
}

static void searched (menu_t *menu, const char *name) {
    if (!name || !text) {
        return;
    }
    snprintf(query, sizeof(query), "%s", name);
    fill_rows();
}

/* Down or up by `step` rows, over the groups' names. */
static void move (int step) {
    int way = (step > 0) ? 1 : -1, to = row + step;
    to = (to < 1) ? 1 : (to >= row_count) ? row_count - 1 : to;
    if (rows[to] & GROUP_ROW) {
        to += way;      /* never two in a row, and the first and last rows are cheats */
    }
    if (to != row) {
        row = to;
        sound_play_effect(SFX_CURSOR);
    }
}

/* To the first cheat of the next or the previous group, round the ends. */
static void next_group (int way) {
    int at = row;
    for (int turn = 0, skip = (way < 0) ? 1 : 0; turn < row_count; turn++) {
        at = (at + way + row_count) % row_count;
        if ((rows[at] & GROUP_ROW) && skip-- <= 0) {    /* back: past this group's own name */
            if (at + 1 != row) {
                row = at + 1;
                sound_play_effect(SFX_TAB);
            }
            return;
        }
    }
}

bool cheat_add_process (menu_t *menu) {
    if (letter_wheel_naming()) {
        letter_wheel_name_process(menu);
        return false;
    }
    joypad_buttons_t pressed = screenshot_pressed();
    if (pressed.z) {
        letter_wheel_short_name_begin("Find a cheat", query, QUERY_MOST, searched);
        letter_wheel_name_allow_empty();
        sound_play_effect(SFX_ENTER);
    } else if (menu->actions.back && query[0]) {
        query[0] = '\0';
        fill_rows();
        sound_play_effect(SFX_EXIT);
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        cheat_menu_pick_close(menu, items, count, must);
        free_list();
        return true;
    } else if (row_count == 0) {
        return false;
    } else if (pressed.l || pressed.r) {
        next_group(pressed.r ? 1 : -1);
    } else if (menu->actions.go_up || menu->actions.go_down) {
        move((menu->actions.go_down ? 1 : -1) * (menu->actions.go_fast ? ROWS - 2 : 1));
    } else if (menu->actions.enter) {
        cheat_item_t *item = &items[rows[row]];
        item->ticked = !item->ticked;
        if (item->ticked && !cheat_menu_pick_fits(items, count, must)) {
            item->ticked = false;
            say("That's more than a game can run at once.\nUntick another cheat first.");
            return false;
        }
        sound_play_effect(SFX_SETTING);
    }
    return false;
}

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_set_mode_fill(color);
    rdpq_fill_rectangle(x0, y0, x1, y1);
}

static void label (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width,
        .height = ROW_HEIGHT,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
}

static rdpq_paragraph_t *row_text (int r) {
    bool group = (rows[r] & GROUP_ROW) != 0;
    const cheat_item_t *item = &items[rows[r] & ~GROUP_ROW];
    const char *string = group ? item->group : item->name;
    int bytes = strlen(string);
    return rdpq_paragraph_build(&(rdpq_textparms_t) {
        .width = LIST_X1 - BAR_WIDTH - 8 - (group ? LIST_X0 : NAME_X),
        .height = ROW_HEIGHT,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = group ? STL_ORANGE : STL_DEFAULT,
    }, FNT_DEFAULT, string, &bytes);
}

void cheat_add_draw (void) {
    if (letter_wheel_keyboard_showing()) {
        letter_wheel_draw();
        return;
    }
    const theme_t *t = theme_get();
    char line[64];
    int ticked = 0;
    for (int i = 0; i < count; i++) ticked += items[i].ticked ? 1 : 0;

    if (query[0]) {
        snprintf(line, sizeof(line), "Add cheats: \"%s\"", query);
    } else {
        snprintf(line, sizeof(line), "Add cheats");
    }
    label(LIST_X0, TITLE_Y, 400, ALIGN_LEFT, STL_DEFAULT, line);
    snprintf(line, sizeof(line), "%d of %d ticked", ticked, count);
    label(LIST_X1 - 180, TITLE_Y, 180, ALIGN_RIGHT, (ticked > 0) ? STL_ORANGE : STL_GRAY, line);

    int top = row - ROWS / 2;       /* the selected row near the middle while there is more to scroll to */
    top = (top > row_count - ROWS) ? row_count - ROWS : top;
    top = (top < 0) ? 0 : top;
    int shown = (row_count < ROWS) ? row_count : ROWS;

    if (row_count == 0) {
        label(LIST_X0, ROWS_Y + ROW_HEIGHT, LIST_X1 - LIST_X0, ALIGN_LEFT, STL_GRAY, "No cheat has those words in its name.");
    } else {
        int bar_y = ROWS_Y + (row - top) * ROW_HEIGHT;
        fill(LIST_X0, bar_y, LIST_X1 - BAR_WIDTH - 2, bar_y + ROW_HEIGHT, t->highlight);
        fill(LIST_X0, bar_y + ROW_HEIGHT - 2, LIST_X1 - BAR_WIDTH - 2, bar_y + ROW_HEIGHT, t->accent);
    }
    for (int i = 0; i < shown; i++) {       /* the empty boxes, in one mode */
        int r = rows[top + i];
        if (!(r & GROUP_ROW) && !items[r].ticked) {
            int y = ROWS_Y + i * ROW_HEIGHT + (ROW_HEIGHT - BOX_SIZE) / 2;
            fill(LIST_X0 + 9, y, LIST_X0 + 9 + BOX_SIZE, y + BOX_SIZE, t->tab_active);
            fill(LIST_X0 + 11, y + 2, LIST_X0 + 7 + BOX_SIZE, y + BOX_SIZE - 2, t->panel);
        }
    }
    if (row_count > ROWS) {
        int track = ROWS * ROW_HEIGHT;
        int thumb = (track * ROWS) / row_count;
        int thumb_y = ROWS_Y + ((track - thumb) * top) / (row_count - ROWS);
        fill(LIST_X1 - BAR_WIDTH, ROWS_Y, LIST_X1, ROWS_Y + track, t->tab_inactive);
        fill(LIST_X1 - BAR_WIDTH, thumb_y, LIST_X1, thumb_y + thumb, t->accent);
    }
    for (int i = 0; i < shown; i++) {
        int r = top + i, place = r % ROWS, y = ROWS_Y + i * ROW_HEIGHT;
        if (kept[place].row != r || !kept[place].text) {
            if (kept[place].text) {
                rdpq_paragraph_free(kept[place].text);
            }
            kept[place].text = row_text(r);
            kept[place].row = r;
        }
        bool group = (rows[r] & GROUP_ROW) != 0;
        rdpq_paragraph_render(kept[place].text, group ? LIST_X0 : NAME_X, y);
        if (!group && items[rows[r]].ticked) {
            games_ui_dump_mark_draw(LIST_X0 + 6, y, DUMP_VERIFIED);     /* the green check */
        }
    }

    games_ui_hints_backdrop_draw();
    int hint = games_ui_hint_draw(GAMES_UI_HINTS_X, 0, "A", "Tick");
    games_ui_hint_draw(hint, 0, "L R", "Group");
    games_ui_hint_draw(GAMES_UI_HINTS_X, 1, "B", query[0] ? "All cheats" : "Back");
    games_ui_hint_right_draw(0, "Z", "Find");
    if (letter_wheel_naming()) {
        letter_wheel_draw();    /* the dial, over the list */
    } else if (get_ticks_ms() < note_until) {
        ui_components_messagebox_draw("%s", note);
    }
}
