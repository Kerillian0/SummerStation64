/**
 * @file cover_grid.c
 * @brief The cover tabs as a grid of covers.
 */

#include <libdragon.h>
#include <math.h>

#include "animations.h"
#include "baked_art.h"
#include "carousel_art.h"
#include "cover_grid.h"
#include "cover_grid_move.h"
#include "cover_list.h"
#include "display_name.h"
#include "fonts.h"
#include "games_ui.h"
#include "menu_features.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "tabs.h"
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
#define OTHERS_UNMARKED (140)   /* ... with Selection Marker off, when only this and the size tell them apart */
#define PLAIN_LIGHTER   (0.22f) /* ... and a game without art gets a lighter box: this far toward the text color */
#define SELECTED_SCALE  (0.05f) /* and the selected one is this much larger */
#define SLIDE_MS        (160)   /* the rows moving up or down by one, as the row of covers slides */
#define SLIDE_PAGE_MS   (260)   /* ... and by a page */
#define SELECT_MS       (150)   /* the frame gliding to the next cover, which grows and brightens */
#define RAPID_MS        (120)   /* moves closer together than this jump instead */
#define BACK_MS         (300)   /* back from Game info: the cover flies to its place (Showy) */
#define LABEL_H         (24)    /* the name across a card's foot */

static int top = 0;             /* the first row in view */
static int slide_by = 0;        /* how many rows the grid set off to travel (down when above 0); 0 at rest */
static uint64_t slide_since = 0;
static int direction = 1;       /* the way it last went, for which row to load ahead */
static uint64_t last_move = 0;
static bool rapid = false;      /* a direction is held: covers jump, and none are loaded until it stops */
static const entry_t *seen_list = NULL;
static int seen_entries = -1;
static int seen_selected = -1;

static const char *(*card_name) (int index) = NULL;

/* The frame's place, in pixels from the top of the whole list (so it keeps with the rows as they slide). */
typedef struct { float x, y, w, h; } place_t;
static place_t frame_now = { 0 }, frame_from = { 0 };
static bool frame_glides = false;
static int left_behind = -1;    /* the cover selected before, shrinking back */
static uint64_t select_since = 0;

static int back_from[4];
static uint64_t back_since = 0;     /* the cover flies back from Game info since then; 0: it doesn't */
static bool back_plain = false;     /* ... as a plain box: its picture is on the card, not in the pack */
static const entry_t *plain_entry = NULL;   /* the game that came back plain, and its cover's shape on Game info */
static float plain_aspect = 0.0f;

const char *cover_grid_layout_name (int value) {
    return (value == COVER_LAYOUT_ROW) ? "Row" : (value == COVER_LAYOUT_GRID) ? "Grid" : (value == COVER_LAYOUT_SHELF) ? "Shelf" : "";
}

/* Set when a tab opens, not asked of the tab bar each time: the tab being
   left draws one more frame after L or R, and must keep its own look. */
static int layout_now = -1;

cover_layout_t cover_layout_now (void) {
    int layout = (layout_now >= 0) ? layout_now : options_get(OPTION_COVER_LAYOUT);
    return (safe_mode_active() || layout < 0 || layout >= COVER_LAYOUT_COUNT) ? COVER_LAYOUT_ROW : (cover_layout_t) layout;
}

void cover_layout_use_tab (games_tab_t tab) {
    int own = tabs_layout(tab);
    int layout = (own > 0) ? own - 1 : options_get(OPTION_COVER_LAYOUT);
    if (tab == GAMES_TAB_COLLECTIONS) {
        layout = COVER_LAYOUT_GRID;     /* its row of cards needs more work, and it has no shelf: a grid for now, whatever is set (the owner, 2026-12-26) */
    }
    if (layout == layout_now) {
        return;
    }
    if (layout_now >= 0) {
        carousel_art_reset();   /* a grid's covers are smaller pictures than a row's */
        debugf("cover layout: %s\n", cover_grid_layout_name(layout));
    }
    layout_now = layout;
    seen_list = NULL;           /* the grid starts at the selected cover's row */
}

bool cover_grid_on (void) {
    return cover_layout_now() == COVER_LAYOUT_GRID;
}

bool cover_grid_rapid (void) {
    return rapid;
}

void cover_grid_cards (const char *(*name) (int index)) {
    card_name = name;
}

/* Keep the selected cover's row in view, and start the moves there. */
static void follow (const cover_list_t *covers) {
    uint64_t now = get_ticks_ms();
    if (covers->list != seen_list || covers->entries != seen_entries) {
        /* Another list (or a filter): the selected cover's row in the middle, at once. */
        top = cover_grid_top(covers->selected, covers->entries, covers->selected / COLUMNS - ROWS / 2);
        slide_by = 0;
        left_behind = -1;
        frame_glides = false;
        select_since = 0;
        rapid = false;
    } else if (covers->selected != seen_selected) {
        animations_note_direction(covers->selected - seen_selected);    /* the name slides in from that side (Showy) */
        int to = cover_grid_top(covers->selected, covers->entries, top);
        int by = to - top;
        int rows = covers->selected / COLUMNS - seen_selected / COLUMNS;
        rapid = (now - last_move) < RAPID_MS;
        bool moves = !rapid && features_enabled(FEATURE_CAROUSEL_ANIMATION);
        /* A page slides only with the Expansion Pak, which has the next page's covers in already. */
        int most = is_memory_expanded() ? ROWS : 1;
        slide_by = (moves && by >= -most && by <= most) ? by : 0;
        slide_since = now;
        if (by != 0) {
            direction = (by > 0) ? 1 : -1;
        }
        left_behind = moves ? seen_selected : -1;
        frame_from = frame_now;
        frame_glides = moves && rows >= -1 && rows <= 1;    /* after a page the frame comes along with its cover */
        select_since = moves ? now : 0;
        top = to;
        last_move = now;
    }
    seen_list = covers->list;
    seen_entries = covers->entries;
    seen_selected = covers->selected;
}

/* How many rows the grid still has to travel: 0 at rest. */
static float sliding (void) {
    if (slide_by == 0) {
        return 0.0f;
    }
    float t = (float) (get_ticks_ms() - slide_since) / ((slide_by == 1 || slide_by == -1) ? SLIDE_MS : SLIDE_PAGE_MS);
    if (t >= 1.0f) {
        slide_by = 0;
        return 0.0f;
    }
    return slide_by * (1.0f - t) * (1.0f - t);      /* fast at first, easing into place */
}

/* How far the selection's move has got, 0 to 1. */
static float selecting (void) {
    if (select_since == 0) {
        return 1.0f;
    }
    float t = (float) (get_ticks_ms() - select_since) / SELECT_MS;
    if (t >= 1.0f) {
        select_since = 0;
        left_behind = -1;
        frame_glides = false;
        return 1.0f;
    }
    return animations_ease_out(t);
}

static float between (float a, float b, float t) {
    return a + (b - a) * t;
}

static color_t dimmed (color_t c, int bright) {
    return RGBA32(c.r * bright / 255, c.g * bright / 255, c.b * bright / 255, 0xFF);
}

static void box (int x0, int y0, int x1, int y1, color_t color) {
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

static void words (int x, int y, int w, int h, rdpq_textwrap_t wrap, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = w,
        .height = h,
        .align = ALIGN_CENTER,
        .valign = VALIGN_CENTER,
        .wrap = wrap,
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
}

/* The selected cover's mark (Look > Covers > Selection Marker), just outside it. */
static void frame_draw (int x0, int y0, int x1, int y1, color_t color) {
    int marker = options_get(OPTION_SELECTION);
    if (marker == SELECTION_OFF) {
        return;
    }
    if (marker == SELECTION_CORNERS) {
        int arm = ((((x1 - x0) < (y1 - y0)) ? (x1 - x0) : (y1 - y0)) / 4) & ~1;     /* how far each bracket reaches along the cover */
        for (int side = 0; side < 2; side++) {
            int bar_x = side ? x1 : x0 - FRAME;
            int arm_x = side ? x1 - arm : x0;
            box(bar_x, y0 - FRAME, bar_x + FRAME, y0 + arm, color);
            box(bar_x, y1 - arm, bar_x + FRAME, y1 + FRAME, color);
            box(arm_x, y0 - FRAME, arm_x + arm, y0, color);
            box(arm_x, y1, arm_x + arm, y1 + FRAME, color);
        }
        return;
    }
    box(x0 - FRAME, y0 - FRAME, x1 + FRAME, y0, color);
    box(x0 - FRAME, y1, x1 + FRAME, y1 + FRAME, color);
    box(x0 - FRAME, y0, x0, y1, color);
    box(x1, y0, x1 + FRAME, y1, color);
}

/* A cover's own shape within its tile (a Japanese box is tall), `grown` from 0 to 1 toward the selected size. */
static bool tile_fit (menu_t *menu, int index, float grown, int *x, int *y, int *w, int *h) {
    float aspect;
    bool art = carousel_art_aspect(menu, index, &aspect) && aspect > 0.0f;
    float fit_w = TILE_W, fit_h = TILE_H;
    bool plain = !art && !card_name && plain_entry && plain_entry == &cover_list_current(menu)->list[index];
    if (plain) {
        aspect = plain_aspect;      /* just back from Game info: its picture comes in the same shape */
    }
    if (art || plain) {
        if (fit_w / fit_h > aspect) {
            fit_w = fit_h * aspect;
        } else {
            fit_h = fit_w / aspect;
        }
        fit_w *= 1.0f + SELECTED_SCALE * grown;
        fit_h *= 1.0f + SELECTED_SCALE * grown;
    }
    *w = (int) fit_w;
    *h = (int) fit_h;
    *x += (TILE_W - *w) / 2;
    *y += (TILE_H - *h) / 2;
    return art;
}

/* One cover, or its name on a plain box while its art is on the way (or if it has none). */
static void tile_draw (menu_t *menu, entry_t *entry, int index, int x, int y, float grown, int bright) {
    int w, h;
    bool selected = (index == seen_selected);
    menu_font_style_t style = selected ? STL_DEFAULT : STL_GRAY;
    bool show_text = (bright >= 255 && y >= 0);     /* text can't fade, so it waits for the fade-in */
    bool unmarked = (options_get(OPTION_SELECTION) == SELECTION_OFF);

    if (tile_fit(menu, index, grown, &x, &y, &w, &h)) {
        carousel_art_brightness((int) (bright * between(unmarked ? OTHERS_UNMARKED : OTHERS_BRIGHT, 255, grown)) / 255);
        carousel_art_draw(menu, index, x, y, w, h, 255, false);
        carousel_art_brightness(255);
        if (card_name && show_text) {
            /* A collection's card: its first game's cover, and its name across the foot. */
            color_t panel = theme_get()->panel;
            int foot = (y + h - LABEL_H) & ~1;
            box(x, foot, x + w, y + h, RGBA32(panel.r, panel.g, panel.b, 0xD8));
            words(x + 4, foot, w - 8, y + h - foot, WRAP_ELLIPSES, style, card_name(index));
        }
        return;
    }
    color_t plain = theme_get()->panel;
    if (unmarked) {
        color_t text = theme_get()->text;
        float lighter = PLAIN_LIGHTER * grown;
        plain = RGBA32((int) between(plain.r, text.r, lighter), (int) between(plain.g, text.g, lighter),
            (int) between(plain.b, text.b, lighter), 0xFF);
    }
    box(x, y, x + w, y + h, dimmed(plain, bright));
    if (show_text) {
        words(x + 6, y + 4, w - 12, h - 8, WRAP_WORD, style, card_name ? card_name(index) : display_name(entry));
    }
}

/* Just back from Game info? A cover from the pack is loaded now, so no frame
   is without it; for one on the card a plain box of its shape flies at once. */
static void back_begin (menu_t *menu, const cover_list_t *covers) {
    if (card_name || !animations_cover_take(menu->mode, back_from)) {
        return;
    }
    int index = covers->selected;
    char code[5];
    float kept_aspect;
    back_plain = !carousel_art_aspect(menu, index, &kept_aspect)     /* kept while Game info was open */
        && !(carousel_art_code(menu, index, code) && baked_art_has(code, IMAGE_BOXART_FRONT));
    plain_entry = NULL;
    if (back_plain) {
        int w = back_from[2] - back_from[0], h = back_from[3] - back_from[1];
        if (w > 0 && h > 0) {
            plain_entry = &covers->list[index];
            plain_aspect = (float) w / h;
        }
    } else {
        carousel_art_load_now(menu);
        carousel_art_arrived(menu, index);      /* at full brightness from the start */
    }
    back_since = get_ticks_ms();
}

bool cover_grid_loading_waits (void) {
    return back_plain && back_since && animations_progress(back_since, BACK_MS) < 1.0f;
}

/* The selected cover on its way back from Game info. @return true while it flies. */
static bool back_draw (menu_t *menu, int index, int x, int y, int w, int h) {
    if (!back_since) {
        return false;
    }
    float t = animations_progress(back_since, BACK_MS);
    if (t >= 1.0f) {
        back_since = 0;
        return false;
    }
    float e = animations_ease_out(t);
    int x0 = (int) between(back_from[0], x, e), y0 = (int) between(back_from[1], y, e);
    int fw = (int) between(back_from[2] - back_from[0], w, e), fh = (int) between(back_from[3] - back_from[1], h, e);
    if (fw > 4 && fh > 4 && !carousel_art_draw(menu, index, x0, y0, fw, fh, 255, false)) {
        box(x0, y0, x0 + fw, y0 + fh, theme_get()->panel);
    }
    return true;
}

void cover_grid_draw (menu_t *menu, int bright) {
    const cover_list_t *covers = cover_list_current(menu);
    follow(covers);
    float view = top - sliding();       /* the row at the top of the grid, part of one while it slides */
    float moved = selecting();
    bool moving = (slide_by != 0);
    int first = (int) floorf(view);
    int scrolled = (int) lroundf(view * PITCH_Y) & ~1;      /* in steps of 2: text doesn't shimmer on 240p */

    /* Where the selected cover is, and whether it is in its place. */
    int sx = GRID_X + (covers->selected % COLUMNS) * (TILE_W + GAP_X);
    int sy = GRID_Y + (covers->selected / COLUMNS) * PITCH_Y - scrolled;
    int sw, sh;
    bool landing = versions_screen_active();    /* the versions column's cover is landing here */
    if (!landing) {
        back_begin(menu, covers);
    }
    tile_fit(menu, covers->selected, moved, &sx, &sy, &sw, &sh);

    if (moving) {
        rdpq_set_scissor(0, CLIP_Y0, DISPLAY_WIDTH, CLIP_Y1);
    }
    for (int row = first; row <= first + ROWS; row++) {
        int y = GRID_Y + row * PITCH_Y - scrolled;
        if (row < 0 || y >= CLIP_Y1 - FRAME || y + TILE_H <= CLIP_Y0) {
            continue;
        }
        for (int column = 0; column < COLUMNS; column++) {
            int index = row * COLUMNS + column;
            if (index >= covers->entries) {
                break;
            }
            if (index != covers->selected) {
                tile_draw(menu, &covers->list[index], index, GRID_X + column * (TILE_W + GAP_X), y,
                    (index == left_behind) ? 1.0f - moved : 0.0f, bright);
            }
        }
    }

    /* The selected one last, over its neighbours. */
    if (!landing && !back_draw(menu, covers->selected, sx, sy, sw, sh)) {
        tile_draw(menu, &covers->list[covers->selected], covers->selected, GRID_X + (covers->selected % COLUMNS) * (TILE_W + GAP_X),
            GRID_Y + (covers->selected / COLUMNS) * PITCH_Y - scrolled, moved, bright);
        place_t to = { sx, sy + scrolled, sw, sh };
        frame_now = to;
        if (frame_glides) {
            frame_now = (place_t) {
                between(frame_from.x, to.x, moved), between(frame_from.y, to.y, moved),
                between(frame_from.w, to.w, moved), between(frame_from.h, to.h, moved),
            };
        }
        int fx = (int) lroundf(frame_now.x), fy = (int) lroundf(frame_now.y) - scrolled;
        frame_draw(fx, fy, fx + (int) lroundf(frame_now.w), fy + (int) lroundf(frame_now.h), dimmed(theme_get()->accent, bright));
        if (!card_name) {
            animations_cover_note(menu->mode, sx, sy, sx + sw, sy + sh);    /* where Game info's cover flies from */
        }
    }
    if (moving) {
        rdpq_set_scissor(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    }
}

int cover_grid_wanted (menu_t *menu, int *wanted, int max, int *in_view) {
    const cover_list_t *covers = cover_list_current(menu);
    int count = 0;
    *in_view = 0;
    if (covers->selected < 0 || covers->selected >= covers->entries || max < 1) {
        return 0;
    }
    if (!is_memory_expanded() && max > COVER_GRID_KEPT_4MB) {
        max = COVER_GRID_KEPT_4MB;
    }
    int first = cover_grid_top(covers->selected, covers->entries, top);
    wanted[count++] = covers->selected;
    for (int i = first * COLUMNS; i < (first + ROWS) * COLUMNS && i < covers->entries && count < max; i++) {
        if (i != covers->selected) {
            wanted[count++] = i;
        }
    }
    *in_view = count;
    /* Then the rows just out of view, nearest first: ahead, the way the grid
       last went, before behind. While it slides, the rows leaving come first,
       to keep their covers on the way out. */
    int ahead = (slide_by != 0) ? -direction : direction;
    for (int far = 1; far <= ROWS; far++) {
        for (int side = 1; side >= -1; side -= 2) {
            int row = (side * ahead > 0) ? first + ROWS - 1 + far : first - far;
            for (int i = row * COLUMNS; row >= 0 && i < (row + 1) * COLUMNS && i < covers->entries && count < max; i++) {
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
    *w = (int) (TILE_W * (1.0f + SELECTED_SCALE));
    *h = (int) (TILE_H * (1.0f + SELECTED_SCALE));
}
