/**
 * @file game_info_tabs.c
 * @brief The tabs of a game's Game info screen (see game_info_tabs.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libdragon.h>

#include "game_info_tabs.h"
#include "games_ui.h"
#include "sound.h"
#include "theme.h"

#define ROWS_FEW        (32)    /* kept ready; a long cheat list takes up to ROWS_MOST, allocated while shown */
#define ROWS_MOST       (160)
#define LABEL_LENGTH    (24)
#define VALUE_LENGTH    (80)

#define RAIL_TAB_HEIGHT      (32)
#define BUTTON_GAP      (6)     /* between the rail's buttons */
#define TAB_EDGE        (4)     /* the shown tab's accent edge on its left */
#define ROW_HEIGHT      (26)
#define ROWS_TOP        (10)    /* room above the first row, inside the panel */
#define PAD             (10)
#define LABEL_WIDTH     (124)   /* "Expansion Pak", "Boot address" */

static const char *tab_names[GAME_INFO_TABS] = { "Overview", "Details", "Saves", "Notes", "Cheats", "Manual" };

static game_info_tab_t shown = GAME_INFO_TAB_OVERVIEW;     /* kept from game to game, until power-off */
static bool greyed[GAME_INFO_TABS];
static bool hidden[GAME_INFO_TABS];
static bool rows_wanted = true;
static bool inside = false;     /* in the shown tab, not on the rail */

typedef struct {
    char label[LABEL_LENGTH];   /* "" = a line of its own */
    char value[VALUE_LENGTH];
    menu_font_style_t style;
    int action;
    const char *verb;
    int8_t toggle;              /* a switch row: 0 not one, 1 off, 2 on (game_info_tabs_switch_row()) */
} row_t;
static row_t few[ROWS_FEW];
static row_t *rows = few;
static int rows_room = ROWS_FEW;
static int row_count = 0;

/* Back to the few rows kept ready, the long list's memory given back. */
static void rows_shrink (void) {
    if (rows != few) {
        free(rows);
        rows = few;
        rows_room = ROWS_FEW;
    }
    row_count = 0;
}
static char block[256];                     /* game_info_tabs_text() */
static rdpq_paragraph_t *block_layout = NULL;   /* laid out once, at the width it was drawn at */
static int block_width = 0;
static int block_height = 0;                /* room it takes above the rows, from the last draw */
static int picked = -1;         /* the picked row (one with an action), or -1 */
static int first = 0;           /* the top row in view */

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_mode_push();
        if (color.a == 0xFF) {
            rdpq_set_mode_fill(color);
        } else {
            rdpq_set_mode_standard();
            rdpq_set_prim_color(color);
            rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        }
        rdpq_fill_rectangle(x0, y0, x1, y1);
    rdpq_mode_pop();
}

static void block_forget (void) {
    block[0] = '\0';
    if (block_layout) {
        rdpq_paragraph_free(block_layout);
        block_layout = NULL;
    }
    block_height = 0;
}

void game_info_tabs_text (const char *text) {
    block_forget();
    snprintf(block, sizeof(block), "%s", text ? text : "");
}

void game_info_tabs_open (void) {
    block_forget();
    rows_shrink();
    memset(greyed, 0, sizeof(greyed));
    memset(hidden, 0, sizeof(hidden));
    inside = false;
    row_count = 0;
    picked = -1;
    first = 0;
    rows_wanted = true;
}

void game_info_tabs_close (void) {
    block_forget();
    rows_shrink();
}

game_info_tab_t game_info_tabs_current (void) {
    return shown;
}

void game_info_tabs_grey (game_info_tab_t tab, bool grey) {
    if (tab < GAME_INFO_TABS) {
        greyed[tab] = grey;
    }
}

void game_info_tabs_hide (game_info_tab_t tab) {
    if (tab < GAME_INFO_TABS) {
        hidden[tab] = true;
        if (shown == tab) {
            shown = GAME_INFO_TAB_OVERVIEW;     /* the last game had it */
        }
    }
}

bool game_info_tabs_wants_rows (void) {
    bool wanted = rows_wanted;
    rows_wanted = false;
    return wanted;
}

void game_info_tabs_rows_clear (void) {
    row_count = 0;
    block_forget();
}

void game_info_tabs_row (const char *label, const char *value, menu_font_style_t style, int action, const char *verb) {
    if (row_count >= rows_room) {
        row_t *more = (rows == few) ? malloc(sizeof(row_t) * ROWS_MOST) : NULL;
        if (!more) {
            return;     /* full (or no memory): the rest are left out */
        }
        memcpy(more, few, sizeof(few));
        rows = more;
        rows_room = ROWS_MOST;
    }
    snprintf(rows[row_count].label, LABEL_LENGTH, "%s", label ? label : "");
    snprintf(rows[row_count].value, VALUE_LENGTH, "%s", value ? value : "");
    rows[row_count].style = style;
    rows[row_count].action = action;
    rows[row_count].verb = verb;
    rows[row_count].toggle = 0;
    row_count++;
}

void game_info_tabs_switch_row (const char *name, bool on, int action) {
    int at = row_count;
    game_info_tabs_row(NULL, name, on ? STL_GREEN : STL_DEFAULT, action, "Switch");
    if (row_count > at) {
        rows[at].toggle = on ? 2 : 1;
    }
}

static bool any_action (void) {
    for (int i = 0; i < row_count; i++) {
        if (rows[i].action) return true;
    }
    return false;
}

/* The pick on a row with an action (the nearest one after a refill), or none. */
static void pick_fix (void) {
    if (picked >= 0 && picked < row_count && rows[picked].action) {
        return;
    }
    int from = (picked < 0) ? 0 : ((picked >= row_count) ? row_count - 1 : picked);
    picked = -1;
    for (int d = 0; d < row_count && picked < 0; d++) {
        if (from + d < row_count && rows[from + d].action) picked = from + d;
        else if (from - d >= 0 && rows[from - d].action) picked = from - d;
    }
}

static int rows_in_view (int height) {
    int n = (height - ROWS_TOP - block_height) / ROW_HEIGHT;
    return (n < 1) ? 1 : n;
}

static int view_height = 200;   /* the rows' box, from the last draw */

static void show_tab (int step) {
    int to = (int) shown + step;
    while (to >= 0 && to < GAME_INFO_TABS && hidden[to]) {
        to += step;
    }
    if (to < 0 || to >= GAME_INFO_TABS) {
        return;     /* the rail ends at Overview and the last tab */
    }
    shown = (game_info_tab_t) to;
    rows_shrink();
    block_forget();
    picked = -1;
    first = 0;
    rows_wanted = true;
    sound_play_effect(SFX_CURSOR);
}

static void rows_step (int step) {
    int in_view = rows_in_view(view_height);
    if (any_action()) {
        pick_fix();
        int at = picked;
        for (int i = picked + step; i >= 0 && i < row_count; i += step) {
            if (rows[i].action) {
                at = i;
                break;
            }
        }
        if (at != picked) {
            picked = at;
            sound_play_effect(SFX_CURSOR);
        }
        if (picked >= 0 && picked < first) first = picked;
        if (picked >= first + in_view) first = picked - in_view + 1;
        /* The rows without an action above the first one, and the last
           ones below, come into view too. */
        if (step < 0 && picked >= 0) {
            bool earlier = false;
            for (int i = 0; i < picked; i++) earlier |= (rows[i].action != 0);
            if (!earlier) first = 0;
        }
        if (step > 0 && picked >= 0) {
            bool later = false;
            for (int i = picked + 1; i < row_count; i++) later |= (rows[i].action != 0);
            if (!later && row_count - in_view > first) first = row_count - in_view;
        }
    } else {
        int most = row_count - in_view;
        int to = first + step;
        if (to >= 0 && to <= most) {
            first = to;
            sound_play_effect(SFX_CURSOR);
        }
    }
}

bool game_info_tabs_process (menu_t *menu) {
    int step = menu->actions.go_up ? -1 : (menu->actions.go_down ? 1 : 0);
    if (!inside) {
        if (step) {
            show_tab(step);
            return true;
        }
        if (menu->actions.enter) {
            inside = true;      /* into the tab: ▲▼ and A work on its content */
            pick_fix();
            sound_play_effect(SFX_ENTER);
            return true;
        }
        return false;   /* B leaves the screen; START plays */
    }
    if (menu->actions.back) {
        inside = false;
        sound_play_effect(SFX_EXIT);
        return true;
    }
    if (step) {
        if (shown != GAME_INFO_TAB_OVERVIEW) {
            rows_step(step);    /* Overview: ▲▼ scroll the description (game_info_ui.c) */
        }
        return true;
    }
    return false;
}

bool game_info_tabs_inside (void) {
    return inside;
}

int game_info_tabs_action (void) {
    if (!inside || shown == GAME_INFO_TAB_OVERVIEW) {
        return 0;
    }
    pick_fix();
    return (picked >= 0) ? rows[picked].action : 0;
}

const char *game_info_tabs_a_hint (void) {
    if (!inside) {
        return (shown == GAME_INFO_TAB_MANUAL) ? "Read" : "Open";
    }
    return game_info_tabs_action() ? rows[picked].verb : NULL;
}

const char *game_info_tabs_b_hint (void) {
    return inside ? "Tabs" : "Back";
}

const char *game_info_tabs_updown_hint (void) {
    if (!inside) {
        return "Tabs";
    }
    return (shown != GAME_INFO_TAB_OVERVIEW && any_action()) ? "Choose" : "Scroll";
}

void game_info_tabs_frame (int x0, int y0, int x1, int y1) {
    const theme_t *t = theme_get();
    color_t accent = RGBA32(t->accent.r, t->accent.g, t->accent.b, 0xFF);
    fill(x0, y0, x1, y0 + 2, accent);
    fill(x0, y1 - 2, x1, y1, accent);
    fill(x0, y0 + 2, x0 + 2, y1 - 2, accent);
    fill(x1 - 2, y0 + 2, x1, y1 - 2, accent);
}

/* Each tab its own rounded button, apart from the others: the shown one in
   the tab colour with an accent bar, ringed in the accent while ▲▼ work the
   tabs; the rest on the panel colour. */
void game_info_tabs_draw_rail (int x0, int y0, int x1, int y1) {
    const theme_t *t = theme_get();
    color_t panel = RGBA32(t->panel.r, t->panel.g, t->panel.b, 0xD8);
    color_t lit = RGBA32(t->tab_active.r, t->tab_active.g, t->tab_active.b, 0xFF);
    color_t accent = RGBA32(t->accent.r, t->accent.g, t->accent.b, 0xFF);
    int count = 0, at = 0;
    for (int i = 0; i < GAME_INFO_TABS; i++) {
        count += !hidden[i];
    }
    int tab_height = (y1 - y0 + BUTTON_GAP) / count - BUTTON_GAP;
    if (tab_height > RAIL_TAB_HEIGHT) {
        tab_height = RAIL_TAB_HEIGHT;
    }
    tab_height &= ~1;   /* even, so the names don't shimmer on 240p */
    for (int i = 0; i < GAME_INFO_TABS; i++) {
        if (hidden[i]) {
            continue;
        }
        int y = y0 + (at++) * (tab_height + BUTTON_GAP);
        if (i != (int) shown) {
            games_ui_round_fill(x0, y, x1, y + tab_height, panel);
        } else {
            if (!inside) {
                games_ui_edged_fill(x0, y, x1, y + tab_height, lit, accent);   /* where ▲▼ are working */
            } else {
                games_ui_round_fill(x0, y, x1, y + tab_height, lit);
            }
            fill(x0 + 4, y + 6, x0 + 4 + TAB_EDGE, y + tab_height - 6, accent);
        }
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = x1 - x0 - TAB_EDGE - PAD - 4,
            .height = tab_height,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES,
            .style_id = greyed[i] ? STL_GRAY : STL_DEFAULT,
        }, FNT_DEFAULT, x0 + TAB_EDGE + PAD, y, "%s", tab_names[i]);
    }
}

void game_info_tabs_draw_rows (int x0, int y0, int x1, int y1, color_t panel) {
    view_height = y1 - y0;
    int top = y0;
    fill(x0, y0, x1, y1, panel);
    if (block[0]) {
        /* The text first, wrapped; the rows under it. */
        int width = x1 - x0 - (PAD * 2);
        if (!block_layout || block_width != width) {
            if (block_layout) rdpq_paragraph_free(block_layout);
            int nbytes = (int) strlen(block);
            block_layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
                .width = width,
                .height = 400,      /* no real limit; a height puts the origin at the box's top */
                .wrap = WRAP_WORD,
            }, FNT_DEFAULT, block, &nbytes);
            block_width = width;
        }
        if (block_layout) {
            rdpq_paragraph_render(block_layout, x0 + PAD, y0 + ROWS_TOP + 2);
            block_height = (int) block_layout->bbox.y1 + 10;
        }
        y0 += block_height;
    }
    if (row_count == 0) {
        return;
    }
    int in_view = rows_in_view(view_height);
    if (first > row_count - in_view) first = (row_count > in_view) ? row_count - in_view : 0;
    if (first < 0) first = 0;
    pick_fix();

    const theme_t *t = theme_get();
    color_t accent = RGBA32(t->accent.r, t->accent.g, t->accent.b, 0xFF);
    if (inside && picked < 0) {
        game_info_tabs_frame(x0, top, x1, y1);  /* nothing to pick: the list itself scrolls */
    }
    bool scrolls = row_count > in_view;
    int right = x1 - PAD - (scrolls ? 8 : 0);
    for (int i = first; i < row_count && i < first + in_view; i++) {
        int y = y0 + ROWS_TOP + (i - first) * ROW_HEIGHT;
        if (inside && i == picked) {
            /* A frame in the accent color around the picked row. */
            fill(x0 + 4, y - 2, x1 - 4, y, accent);
            fill(x0 + 4, y + ROW_HEIGHT - 2, x1 - 4, y + ROW_HEIGHT, accent);
            fill(x0 + 4, y, x0 + 6, y + ROW_HEIGHT - 2, accent);
            fill(x1 - 6, y, x1 - 4, y + ROW_HEIGHT - 2, accent);
        }
        if (rows[i].toggle) {
            /* A switch: its name, and On or Off at the right. */
            bool on = (rows[i].toggle == 2);
            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = right - (x0 + PAD) - 44,
                .height = ROW_HEIGHT - 2,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_ELLIPSES,
                .style_id = rows[i].style,
            }, FNT_DEFAULT, x0 + PAD, y, "%s", rows[i].value);
            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = 40,
                .height = ROW_HEIGHT - 2,
                .align = ALIGN_RIGHT,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_NONE,
                .style_id = on ? STL_GREEN : STL_GRAY,
            }, FNT_DEFAULT, right - 40, y, "%s", on ? "On" : "Off");
            continue;
        }
        if (!rows[i].label[0]) {
            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = right - (x0 + PAD),
                .height = ROW_HEIGHT - 2,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_ELLIPSES,
                .style_id = rows[i].action ? rows[i].style : STL_GRAY,
            }, FNT_DEFAULT, x0 + PAD, y, "%s", rows[i].value);
            continue;
        }
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = LABEL_WIDTH - 6,
            .height = ROW_HEIGHT - 2,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, x0 + PAD, y, "%s", rows[i].label);
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = right - (x0 + PAD + LABEL_WIDTH),
            .height = ROW_HEIGHT - 2,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES,
            .style_id = rows[i].style,
        }, FNT_DEFAULT, x0 + PAD + LABEL_WIDTH, y, "%s", rows[i].value);
    }
    if (scrolls) {
        /* Where the view is in the list: a thin bar on the right. */
        int track0 = y0 + ROWS_TOP, track1 = y0 + ROWS_TOP + in_view * ROW_HEIGHT;
        int len = (track1 - track0) * in_view / row_count;
        int at = track0 + (track1 - track0 - len) * first / (row_count - in_view);
        fill(x1 - 9, track0, x1 - 6, track1, RGBA32(t->text_dim.r, t->text_dim.g, t->text_dim.b, 0x60));
        fill(x1 - 9, at, x1 - 6, at + len, accent);
    }
}
