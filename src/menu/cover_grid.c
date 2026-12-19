/**
 * @file cover_grid.c
 * @brief The cover tabs as a grid of covers.
 */

#include <libdragon.h>
#include <math.h>

#include "animations.h"
#include "carousel_art.h"
#include "cover_grid.h"
#include "cover_grid_move.h"
#include "cover_list.h"
#include "display_name.h"
#include "fonts.h"
#include "menu_features.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "theme.h"
#include "ui_components/constants.h"
#include "versions_screen.h"

#define COLUMNS     COVER_GRID_COLUMNS
#define ROWS        COVER_GRID_ROWS
#define TILE_W      (144)
#define TILE_H      (102)
#define GAP_X       (14)
#define GAP_Y       (8)
#define PITCH_Y     (TILE_H + GAP_Y)
#define GRID_X      (DISPLAY_CENTER_X - (COLUMNS * TILE_W + (COLUMNS - 1) * GAP_X) / 2)
#define GRID_Y      (64)        /* 8 under the tab bar */
#define FRAME       (4)         /* the selected cover's frame, drawn outside it */
#define CLIP_Y0     (GRID_Y - FRAME)    /* rows sliding in and out are cut here */
#define CLIP_Y1     (GRID_Y + ROWS * PITCH_Y - GAP_Y + FRAME)

#define OTHERS_BRIGHT   (190)   /* of 255: the covers that aren't selected */
#define SLIDE_MS        (160)   /* the rows moving up or down by one, as the row of covers slides */
#define RAPID_MS        (120)   /* moves closer together than this jump instead */

static int top = 0;             /* the first row in view */
static int leaving = -1;        /* the row sliding out of view, while one does */
static int slide_from = 0;      /* rows the grid still had to travel when it set off: +1 or -1 */
static uint64_t slide_since = 0;
static uint64_t last_move = 0;
static const entry_t *seen_list = NULL;
static int seen_entries = -1;
static int seen_selected = -1;

const char *cover_grid_layout_name (int value) {
    return (value == COVER_LAYOUT_ROW) ? "Row" : (value == COVER_LAYOUT_GRID) ? "Grid" : "";
}

bool cover_grid_on (void) {
    return options_get(OPTION_COVER_LAYOUT) == COVER_LAYOUT_GRID && !safe_mode_active();
}

/* Keep the selected cover's row in view. */
static void follow (const cover_list_t *covers) {
    uint64_t now = get_ticks_ms();
    if (covers->list != seen_list || covers->entries != seen_entries) {
        /* Another list (or a filter): the selected cover's row in the middle, at once. */
        top = cover_grid_top(covers->selected, covers->entries, covers->selected / COLUMNS - ROWS / 2);
        leaving = -1;
    } else if (covers->selected != seen_selected) {
        animations_note_direction(covers->selected - seen_selected);    /* the name slides in from that side (Showy) */
        int to = cover_grid_top(covers->selected, covers->entries, top);
        bool rapid = (now - last_move) < RAPID_MS;
        int by = to - top;
        leaving = -1;
        if ((by == 1 || by == -1) && !rapid && features_enabled(FEATURE_CAROUSEL_ANIMATION)) {
            leaving = (by > 0) ? top : top + ROWS - 1;
            slide_from = by;
            slide_since = now;
        }
        top = to;
        last_move = now;
    }
    seen_list = covers->list;
    seen_entries = covers->entries;
    seen_selected = covers->selected;
}

/* How many rows the grid still has to travel: 0 at rest. */
static float sliding (void) {
    if (leaving < 0) {
        return 0.0f;
    }
    float t = (float) (get_ticks_ms() - slide_since) / SLIDE_MS;
    if (t >= 1.0f) {
        leaving = -1;
        return 0.0f;
    }
    return slide_from * (1.0f - t) * (1.0f - t);    /* fast at first, easing into place */
}

static color_t dimmed (color_t c, int bright) {
    return RGBA32(c.r * bright / 255, c.g * bright / 255, c.b * bright / 255, 0xFF);
}

static void frame_draw (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_mode_push();
        rdpq_set_mode_fill(color);
        rdpq_fill_rectangle(x0 - FRAME, y0 - FRAME, x1 + FRAME, y0);
        rdpq_fill_rectangle(x0 - FRAME, y1, x1 + FRAME, y1 + FRAME);
        rdpq_fill_rectangle(x0 - FRAME, y0, x0, y1);
        rdpq_fill_rectangle(x1, y0, x1 + FRAME, y1);
    rdpq_mode_pop();
}

/* One cover, or its name on a plain box while its art is on the way (or if it has none). */
static void tile_draw (menu_t *menu, entry_t *entry, int index, int x, int y, bool selected, int bright, bool moving) {
    int w = TILE_W, h = TILE_H;
    int shade = selected ? bright : bright * OTHERS_BRIGHT / 255;
    float aspect;
    bool art = carousel_art_aspect(menu, index, &aspect) && aspect > 0.0f;

    if (art) {
        /* In its own shape: a Japanese box is tall. */
        if ((float) TILE_W / TILE_H > aspect) {
            w = (int) (TILE_H * aspect);
        } else {
            h = (int) (TILE_W / aspect);
        }
        x += (TILE_W - w) / 2;
        y += (TILE_H - h) / 2;
        carousel_art_brightness(shade);
        carousel_art_draw(menu, index, x, y, w, h, 255, false);
        carousel_art_brightness(255);
    } else {
        rdpq_mode_push();
            rdpq_set_mode_fill(dimmed(theme_get()->panel, bright));
            rdpq_fill_rectangle(x, y, x + w, y + h);
        rdpq_mode_pop();
        if (bright >= 255 && y >= 0) {      /* text can't fade, so it waits for the fade-in */
            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = w - 12,
                .height = h - 8,
                .align = ALIGN_CENTER,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_WORD,
                .style_id = selected ? STL_DEFAULT : STL_GRAY,
            }, FNT_DEFAULT, x + 6, y + 4, "%s", display_name(entry));
        }
    }
    if (selected) {
        frame_draw(x, y, x + w, y + h, dimmed(theme_get()->accent, bright));
        if (!moving) {
            animations_cover_note(menu->mode, x, y, x + w, y + h);  /* where Game info's cover flies from */
        }
    }
}

void cover_grid_draw (menu_t *menu, int bright) {
    const cover_list_t *covers = cover_list_current(menu);
    follow(covers);
    float view = top - sliding();       /* the row at the top of the grid, part of one while it slides */
    bool moving = (leaving >= 0);
    int first = (int) floorf(view);

    if (moving) {
        rdpq_set_scissor(0, CLIP_Y0, DISPLAY_WIDTH, CLIP_Y1);
    }
    for (int row = first; row <= first + ROWS; row++) {
        int y = GRID_Y + ((int) lroundf((row - view) * PITCH_Y) & ~1);      /* in steps of 2: text doesn't shimmer on 240p */
        if (row < 0 || y >= CLIP_Y1 - FRAME || y + TILE_H <= CLIP_Y0) {
            continue;
        }
        for (int column = 0; column < COLUMNS; column++) {
            int index = row * COLUMNS + column;
            if (index >= covers->entries) {
                break;
            }
            bool selected = (index == covers->selected);
            if (selected && versions_screen_active()) {
                continue;   /* the versions column's cover is landing here */
            }
            tile_draw(menu, &covers->list[index], index, GRID_X + column * (TILE_W + GAP_X), y, selected, bright, moving);
        }
    }
    if (moving) {
        rdpq_set_scissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    }
}

int cover_grid_wanted (menu_t *menu, int *wanted, int max) {
    const cover_list_t *covers = cover_list_current(menu);
    int count = 0;
    if (covers->selected < 0 || covers->selected >= covers->entries || max < 1) {
        return 0;
    }
    int first = cover_grid_top(covers->selected, covers->entries, top);
    wanted[count++] = covers->selected;
    for (int i = first * COLUMNS; i < (first + ROWS) * COLUMNS && i < covers->entries && count < max; i++) {
        if (i != covers->selected) {
            wanted[count++] = i;
        }
    }
    /* One more row: the one leaving, so it keeps its covers on the way out,
       else the next one the way the grid last went. */
    int more = (leaving >= 0) ? leaving : (slide_from < 0) ? first - 1 : first + ROWS;
    if (more < first || more >= first + ROWS) {
        for (int i = more * COLUMNS; i < (more + 1) * COLUMNS && count < max; i++) {
            if (i >= 0 && i < covers->entries) {
                wanted[count++] = i;
            }
        }
    }
    return count;
}

void cover_grid_selected_place (int *center_x, int *center_y, int *w, int *h) {
    int selected = (seen_selected < 0) ? 0 : seen_selected;
    *center_x = GRID_X + (selected % COLUMNS) * (TILE_W + GAP_X) + TILE_W / 2;
    *center_y = GRID_Y + (selected / COLUMNS - top) * PITCH_Y + TILE_H / 2;
    *w = TILE_W;
    *h = TILE_H;
}
