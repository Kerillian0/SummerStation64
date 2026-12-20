/**
 * @file manual_reader.c
 * @brief The manual reader (see manual_reader.h).
 */

#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libdragon.h>

#include "fonts.h"
#include "games_ui.h"
#include "manual_file.h"
#include "manual_reader.h"
#include "screenshot.h"
#include "sound.h"
#include "theme.h"

/* Where pages are shown, above one row of hints that ends where the menu's
   other hints do (lower or wider was cut off on the owner's CRT). */
#define VIEW_X0         (32)
#define VIEW_X1         (608)
#define VIEW_Y0         (20)
#define VIEW_Y1         (412)
#define VIEW_W          (VIEW_X1 - VIEW_X0)
#define VIEW_H          (VIEW_Y1 - VIEW_Y0)
#define SPINE_X         (320)
#define HINT_Y          (416)
#define HOLD_Y          (412)       /* how far B has been held, between the page and the hints */

#define TURN_MS         (360)
#define ZOOM_MS         (260)
#define SLIDE_MS        (240)
#define EXIT_HOLD_MS    (600)       /* B held this long closes the manual: quick presses out of a zoom don't */
#define REPEAT_FIRST_MS (500)       /* L or R held: goes on turning */
#define REPEAT_NEXT_MS  (420)
#define STICK_DEADZONE  (12)
#define MOVE_PER_S      (520.0f)    /* screen pixels a second, stick fully over */

#define LEVELS          (4)         /* the booklet, then a page this many times the screen's width */
static const float level_scale[LEVELS] = { 0.0f, 1.0f, 1.5f, 2.0f };

/* The chip holds 2 KB of a 256-colour picture at a time: 64 x 32. A column
   and a row of that overlap the next piece, so a stretched page has no seams. */
#define PIECE_W         (64)
#define PIECE_STEP      (56)
#define STRIP_ROWS      (32)
#define STRIP_STEP      (31)

#define SMALLS_MOST     (6)         /* this opening, the next and the last */
#define SMALL_BYTES     (MANUAL_PAK_PALETTE + (MANUAL_SMALL_W_MOST * MANUAL_SMALL_H_MOST) + 512)
#define STRIPS_IN_VIEW  (14)
#define STRIPS_MOST     (STRIPS_IN_VIEW * 2 + 2)
#define STRIP_BYTES     (MANUAL_BIG_W_MOST * STRIP_ROWS)
#define COPY_CHUNK      (32 * 1024) /* from cart memory: about 7 ms */
#define COPY_US         (9000)      /* spent copying, a frame */
#define STREAM_US       (3000)      /* spent reading the card, a frame */
#define KEEP_FREE       (128 * 1024)

typedef struct {
    float x, y, w;                  /* a page on the screen: its corner and width */
} place_t;

static char path[48];               /* "" = no manual */
static char code[4];
static bool tried = false;          /* to open the file */
static bool showing = false;

static int level = 0;
static int focus = 0;               /* the page being read */
static float pan_x, pan_y;          /* how far the view is into the page (zoomed in) */

static enum { STILL, TURN, ZOOM, SLIDE } moving = STILL;
static uint64_t moving_since;
static int moving_dir;              /* TURN and SLIDE: 1 on, -1 back */
static int from_page;               /* TURN: a page of the opening left; SLIDE: the page left */
static place_t from_place;          /* ZOOM and SLIDE */

static uint64_t exit_since = 0;     /* B went down on the booklet then (0: it isn't held) */

static uint32_t frame = 1;          /* the one being drawn */

/* Small pictures in the console's memory, each with its colours in front. */
static struct {
    uint8_t *mem;
    int page;
    uint32_t got;
    uint32_t drawn;                 /* the last frame that used it */
} smalls[SMALLS_MOST];

/* Strips of the big pictures. */
static struct {
    uint8_t *mem;
    int page, index;
    uint32_t drawn;
} strips[STRIPS_MOST];

/* The page each manual was left on, until the console is switched off. */
static struct {
    char code[4];
    int page;
} left_at[8];
static int left_next = 0;

static int clip_x0, clip_y0, clip_x1, clip_y1;      /* where pictures may be drawn now */

static color_t tone (uint8_t v, uint8_t a) {
    return RGBA32(v, v, v, a);
}

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    if (color.a == 0xFF) {
        rdpq_set_mode_fill(color);
    } else {
        rdpq_set_mode_standard();
        rdpq_set_prim_color(color);
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    }
    rdpq_fill_rectangle(x0, y0, x1, y1);
}

static bool memory_for (uint32_t bytes) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    return (heap.total - heap.used) >= (int) (bytes + KEEP_FREE);
}

/* ---- the pictures kept ready ---- */

static uint32_t small_bytes (const manual_page_t *p) {
    uint32_t bytes = p->small_at + (uint32_t) p->small_w * p->small_h;
    return (bytes + 15) & ~15UL;
}

static int small_find (int page) {
    for (int i = 0; i < SMALLS_MOST; i++) {
        if (smalls[i].mem && smalls[i].page == page) {
            return i;
        }
    }
    return -1;
}

/* A page's small picture, whole, or -1. */
static int small_ready (int page) {
    const manual_page_t *p = manual_file_page(page);
    int i = p ? small_find(page) : -1;
    return (i >= 0 && smalls[i].got >= small_bytes(p)) ? i : -1;
}

static int strip_find (int page, int index) {
    for (int i = 0; i < STRIPS_MOST; i++) {
        if (strips[i].mem && strips[i].page == page && strips[i].index == index) {
            return i;
        }
    }
    return -1;
}

static void free_pictures (void) {
    bool any = false;
    for (int i = 0; i < SMALLS_MOST; i++) any |= (smalls[i].mem != NULL);
    for (int i = 0; i < STRIPS_MOST; i++) any |= (strips[i].mem != NULL);
    if (!any) {
        return;
    }
    rspq_wait();    /* nothing may still be drawing from them */
    for (int i = 0; i < SMALLS_MOST; i++) {
        free(smalls[i].mem);
        smalls[i].mem = NULL;
    }
    for (int i = 0; i < STRIPS_MOST; i++) {
        free(strips[i].mem);
        strips[i].mem = NULL;
    }
}

static void copy_in (uint8_t *to, uint32_t from, uint32_t bytes) {
    data_cache_hit_invalidate(to, bytes);
    dma_read(to, from, bytes);
}

/* ---- where pages lie ---- */

static place_t book_place (int page) {
    const manual_page_t *p = manual_file_page(page);
    bool right = (page % 2) == 0;
    return (place_t) {
        .x = right ? SPINE_X : SPINE_X - p->small_w,
        .y = ((VIEW_Y0 + VIEW_Y1) / 2) - (p->small_h / 2),
        .w = p->small_w,
    };
}

static void clamp_pan (void) {
    const manual_page_t *p = manual_file_page(focus);
    if (!p || level == 0) {
        return;
    }
    float most_x = p->big_w * level_scale[level] - VIEW_W, most_y = p->big_h * level_scale[level] - VIEW_H;
    if (pan_x > most_x) pan_x = most_x;
    if (pan_y > most_y) pan_y = most_y;
    if (pan_x < 0.0f) pan_x = 0.0f;
    if (pan_y < 0.0f) pan_y = 0.0f;
}

/* Where the page being read belongs, once nothing moves. Whole pixels, and
   even lines: text would shimmer on 240p. */
static place_t read_place (void) {
    if (level == 0) {
        return book_place(focus);
    }
    const manual_page_t *p = manual_file_page(focus);
    float w = p->big_w * level_scale[level], h = p->big_h * level_scale[level];
    return (place_t) {
        .x = (w <= VIEW_W) ? VIEW_X0 + (int) ((VIEW_W - w) / 2) : VIEW_X0 - (int) pan_x,
        .y = (h <= VIEW_H) ? VIEW_Y0 + (int) ((VIEW_H - h) / 2) : VIEW_Y0 - ((int) pan_y & ~1),
        .w = w,
    };
}

static float moved (uint32_t ms) {
    float t = (float) (uint32_t) (get_ticks_ms() - moving_since) / (float) ms;
    return (t > 1.0f) ? 1.0f : t;
}

static float ease (float t) {
    return 1.0f - ((1.0f - t) * (1.0f - t) * (1.0f - t));
}

static place_t between (place_t a, place_t b, float t) {
    return (place_t) { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t };
}

/* Where the page being read is right now. */
static place_t place_now (void) {
    place_t to = read_place();
    return (moving == ZOOM) ? between(from_place, to, ease(moved(ZOOM_MS))) : to;
}

/* ---- drawing ---- */

static void picture_mode (uint8_t *palette, bool stretched, uint8_t shade) {
    rdpq_set_mode_standard();
    rdpq_mode_filter(stretched ? FILTER_BILINEAR : FILTER_POINT);
    if (shade < 0xFF) {
        rdpq_set_prim_color(tone(shade, 0xFF));
        rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, 0, PRIM, 0), (0, 0, 0, 1)));
    } else {
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    }
    rdpq_mode_tlut(TLUT_RGBA16);
    rdpq_tex_upload_tlut((uint16_t *) palette, 0, 256);
}

/* `rows` rows of a 256-colour picture `w` wide, the first at (x, y) on the
   screen, each pixel kx by ky. The last row and the last column loaded are
   only there to blend with, unless the picture ends there. */
static void draw_rows (uint8_t *pixels, int w, int rows, bool last, float x, float y, float kx, float ky) {
    int show = (last || rows < STRIP_ROWS) ? rows : STRIP_STEP;
    int y0 = (int) ceilf(y), y1 = (int) ceilf(y + show * ky);
    if (y0 < clip_y0) y0 = clip_y0;
    if (y1 > clip_y1) y1 = clip_y1;
    if (y1 <= y0) {
        return;
    }
    surface_t picture = surface_make_linear(pixels, FMT_CI8, w, rows);
    for (int c = 0; c < w; c += PIECE_STEP) {
        int c_end = (c + PIECE_W < w) ? c + PIECE_W : w;
        int c_show = (c + PIECE_STEP < w) ? c + PIECE_STEP : w;
        int x0 = (int) ceilf(x + c * kx), x1 = (int) ceilf(x + c_show * kx);
        if (x0 < clip_x0) x0 = clip_x0;
        if (x1 > clip_x1) x1 = clip_x1;
        if (x1 <= x0) {
            continue;
        }
        rdpq_tex_upload_sub(TILE0, &picture, NULL, c, 0, c_end, rows);
        rdpq_texture_rectangle_scaled(TILE0, x0, y0, x1, y1,
            (x0 - x) / kx, (y0 - y) / ky, (x1 - x) / kx, (y1 - y) / ky);
    }
}

/* A sheet of paper where a page isn't here yet. */
static void draw_blank (place_t at, float h) {
    int x0 = (int) at.x, y0 = (int) at.y, x1 = (int) (at.x + at.w), y1 = (int) (at.y + h);
    if (x0 < clip_x0) x0 = clip_x0;
    if (y0 < clip_y0) y0 = clip_y0;
    if (x1 > clip_x1) x1 = clip_x1;
    if (y1 > clip_y1) y1 = clip_y1;
    fill(x0, y0, x1, y1, tone(0xC0, 0xFF));
}

/* A page's small picture `at` a place, squeezed to `squeeze` of its width (a page turning over). */
static void draw_small (int page, place_t at, float squeeze, uint8_t shade) {
    const manual_page_t *p = manual_file_page(page);
    if (!p) {
        return;
    }
    float k = at.w / p->small_w;
    int s = small_ready(page);
    if (s < 0) {
        at.w *= squeeze;
        draw_blank(at, p->small_h * k);
        return;
    }
    smalls[s].drawn = frame;
    picture_mode(smalls[s].mem, k != 1.0f || squeeze != 1.0f, shade);
    uint8_t *pixels = smalls[s].mem + p->small_at;
    for (int r = 0; r < p->small_h; r += STRIP_STEP) {
        int rows = (r + STRIP_ROWS < p->small_h) ? STRIP_ROWS : p->small_h - r;
        draw_rows(pixels + r * p->small_w, p->small_w, rows, r + rows >= p->small_h, at.x, at.y + r * k, k * squeeze, k);
        if (r + rows >= p->small_h) {
            break;
        }
    }
}

/* The strips of a page in view when it is `at` a place. @return false if none. */
static bool strips_in_view (const manual_page_t *p, place_t at, int *first, int *last) {
    float step = STRIP_STEP * at.w / p->big_w;
    int most = (p->big_h - 1) / STRIP_STEP;
    *first = (int) floorf((VIEW_Y0 - at.y) / step);
    *last = (int) floorf((VIEW_Y1 - 1 - at.y) / step);
    if (*first < 0) *first = 0;
    if (*last > most) *last = most;
    return *first <= *last;
}

/* A page close up: its sharp strips, over its small picture where some are still to come. */
static void draw_page (int page, place_t at) {
    const manual_page_t *p = manual_file_page(page);
    if (!p || at.x >= VIEW_X1 || at.x + at.w <= VIEW_X0) {
        return;
    }
    int first, last, s = small_find(page);
    bool sharp = at.w > p->small_w * 1.3f && strips_in_view(p, at, &first, &last)
        && s >= 0 && smalls[s].got >= MANUAL_PAK_PALETTE;       /* the colours come with the small picture */
    if (!sharp) {
        draw_small(page, at, 1.0f, 0xFF);
        return;
    }
    float k = at.w / p->big_w;
    int from = -1, to = -1;         /* the strips still to come */
    for (int i = first; i <= last; i++) {
        if (strip_find(page, i) < 0) {
            if (from < 0) from = i;
            to = i;
        }
    }
    if (from >= 0) {
        /* The small picture only there: painting the rest twice costs the chip. */
        int y0 = clip_y0, y1 = clip_y1;
        int top = (int) floorf(at.y + from * STRIP_STEP * k), bottom = (int) ceilf(at.y + (to + 1) * STRIP_STEP * k);
        if (top > clip_y0) clip_y0 = top;
        if (bottom < clip_y1) clip_y1 = bottom;
        draw_small(page, at, 1.0f, 0xFF);
        clip_y0 = y0;
        clip_y1 = y1;
    }
    smalls[s].drawn = frame;
    picture_mode(smalls[s].mem, k != 1.0f, 0xFF);
    for (int i = first; i <= last; i++) {
        int n = strip_find(page, i);
        if (n < 0) {
            continue;
        }
        strips[n].drawn = frame;
        int row = i * STRIP_STEP, rows = (row + STRIP_ROWS < p->big_h) ? STRIP_ROWS : p->big_h - row;
        draw_rows(strips[n].mem, p->big_w, rows, row + rows >= p->big_h, at.x, at.y + row * k, k, k);
    }
}

/* The shadow in the fold, on the sides where a page lies. */
static void draw_fold (int spread) {
    int left = manual_spread_left(spread, manual_file_pages()), right = manual_spread_right(spread, manual_file_pages());
    const manual_page_t *p = manual_file_page(left >= 0 ? left : right);
    if (!p) {
        return;
    }
    int y0 = (int) book_place(left >= 0 ? left : right).y, y1 = y0 + p->small_h;
    static const uint8_t dark[4] = { 0x58, 0x3C, 0x24, 0x10 };
    for (int i = 0; i < 4; i++) {
        if (left >= 0) fill(SPINE_X - (i + 1) * 4, y0, SPINE_X - i * 4, y1, RGBA32(0, 0, 0, dark[i]));
        if (right >= 0) fill(SPINE_X + i * 4, y0, SPINE_X + (i + 1) * 4, y1, RGBA32(0, 0, 0, dark[i]));
    }
}

static void draw_book_page (int page, float squeeze, uint8_t shade) {
    if (!manual_file_page(page)) {
        return;
    }
    place_t at = book_place(page);
    if (page % 2) {
        at.x = SPINE_X - at.w * squeeze;    /* a left page stays at the spine */
    }
    if (squeeze > 0.02f) {
        draw_small(page, at, squeeze, shade);
    }
}

static void draw_book (void) {
    int pages = manual_file_pages(), spread = manual_spread_of(focus);
    int left = manual_spread_left(spread, pages), right = manual_spread_right(spread, pages);
    if (moving != TURN) {
        draw_book_page(left, 1.0f, 0xFF);
        draw_book_page(right, 1.0f, 0xFF);
        draw_fold(spread);
        return;
    }
    /* The page that turns lifts off one side, thins to nothing over the
       spine and comes down on the other as the page printed on its back. */
    int old = manual_spread_of(from_page);
    int old_left = manual_spread_left(old, pages), old_right = manual_spread_right(old, pages);
    float turned = cosf(moved(TURN_MS) * (float) M_PI);
    bool lifting = turned > 0.0f;
    uint8_t shade = (uint8_t) (0x90 + (0xFF - 0x90) * fabsf(turned));
    if (moving_dir > 0) {
        draw_book_page(old_left, 1.0f, 0xFF);
        draw_book_page(right, 1.0f, 0xFF);
        draw_book_page(lifting ? old_right : left, fabsf(turned), shade);
    } else {
        draw_book_page(left, 1.0f, 0xFF);
        draw_book_page(old_right, 1.0f, 0xFF);
        draw_book_page(lifting ? old_left : right, fabsf(turned), shade);
    }
    draw_fold(spread);
}

static void draw_close (void) {
    place_t at = place_now();
    if (moving == SLIDE) {
        float gone = ease(moved(SLIDE_MS)) * VIEW_W * moving_dir;
        place_t old = from_place;
        old.x -= (int) gone;
        at.x += (int) (VIEW_W * moving_dir - gone);
        draw_page(from_page, old);
    } else if (moving == ZOOM) {
        /* The page beside it goes the same way. */
        int beside = (focus % 2) ? focus + 1 : focus - 1;
        const manual_page_t *p = manual_file_page(beside), *f = manual_file_page(focus);
        if (p) {
            place_t other = at;
            other.w = p->small_w * at.w / f->small_w;
            other.x = (focus % 2) ? at.x + at.w : at.x - other.w;
            if (other.x < VIEW_X1 && other.x + other.w > VIEW_X0) {
                draw_small(beside, other, 1.0f, 0xFF);
            }
        }
    }
    draw_page(focus, at);
}

/* Where the view is on the page: a thin bar down the right, as the menu's lists have. */
static void draw_bar (void) {
    const manual_page_t *p = manual_file_page(focus);
    float h = p->big_h * level_scale[level];
    if (h <= VIEW_H || moving == ZOOM) {
        return;
    }
    const theme_t *t = theme_get();
    int length = (int) (VIEW_H * VIEW_H / h), at = VIEW_Y0 + (int) (pan_y * VIEW_H / h);
    fill(VIEW_X1 - 6, VIEW_Y0, VIEW_X1 - 2, VIEW_Y1, tone(0x30, 0xFF));
    fill(VIEW_X1 - 6, at, VIEW_X1 - 2, at + length, RGBA32(t->accent.r, t->accent.g, t->accent.b, 0xFF));
}

static void draw_words (void) {
    int pages = manual_file_pages();
    char where[40];
    int left = manual_spread_left(manual_spread_of(focus), pages), right = manual_spread_right(manual_spread_of(focus), pages);
    if (manual_file_failed()) {
        snprintf(where, sizeof(where), "Card read error");
    } else if (level == 0 && left >= 0 && right >= 0) {
        snprintf(where, sizeof(where), "Pages %d-%d of %d", left + 1, right + 1, pages);
    } else {
        snprintf(where, sizeof(where), "Page %d of %d", focus + 1, pages);
    }
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = 200, .height = 20, .align = ALIGN_RIGHT, .valign = VALIGN_CENTER, .wrap = WRAP_NONE, .style_id = STL_ORANGE,
    }, FNT_DEFAULT, GAMES_UI_CONTENT_X1 - 200, HINT_Y, "%s", where);
    int x = GAMES_UI_CONTENT_X0;
    if (level < LEVELS - 1) {
        x = games_ui_hint_draw_at(x, HINT_Y, "A", level ? "Closer" : "Zoom");
    }
    x = games_ui_hint_draw_at(x, HINT_Y, "B", level ? "Out" : "Hold: exit");
    games_ui_hint_draw_at(x, HINT_Y, "L R", "Turn");
    if (exit_since) {
        const theme_t *t = theme_get();
        int held = (int) (get_ticks_ms() - exit_since), width = GAMES_UI_CONTENT_X1 - GAMES_UI_CONTENT_X0;
        fill(GAMES_UI_CONTENT_X0, HOLD_Y, GAMES_UI_CONTENT_X0 + width * (held < EXIT_HOLD_MS ? held : EXIT_HOLD_MS) / EXIT_HOLD_MS, HOLD_Y + 4,
            RGBA32(t->accent.r, t->accent.g, t->accent.b, 0xFF));
    }
}

void manual_reader_draw (void) {
    frame++;
    if ((moving == TURN && moved(TURN_MS) >= 1.0f) || (moving == ZOOM && moved(ZOOM_MS) >= 1.0f)
            || (moving == SLIDE && moved(SLIDE_MS) >= 1.0f)) {
        moving = STILL;
    }
    fill(0, 0, display_get_width(), display_get_height(), RGBA32(10, 12, 16, 0xFF));
    if (manual_file_pages() == 0) {
        return;
    }
    clip_x0 = VIEW_X0; clip_y0 = VIEW_Y0; clip_x1 = VIEW_X1; clip_y1 = VIEW_Y1;
    if (level == 0 && moving != ZOOM) {
        draw_book();
    } else {
        draw_close();
        if (level > 0) {
            draw_bar();
        }
    }
    rdpq_mode_tlut(TLUT_NONE);
    draw_words();
}

void manual_reader_tab_draw (int x0, int y0, int x1, int y1) {
    frame++;
    int pages = manual_file_pages();
    const manual_page_t *p = manual_file_page(0);
    int text_x = x0 + 12;
    if (p) {
        float h = (float) (y1 - y0 - 20), w = h * p->small_w / p->small_h;
        clip_x0 = x0; clip_y0 = y0; clip_x1 = x1; clip_y1 = y1;
        draw_small(0, (place_t) { .x = x0 + 12, .y = y0 + 10, .w = w }, 1.0f, 0xFF);
        rdpq_set_mode_standard();   /* looking colours up switched off again */
        text_x += (int) w + 16;
    }
    char lines[96];
    if (pages == 0) {
        snprintf(lines, sizeof(lines), "%s", tried ? "This manual's file can't be read. Make it again." : "Opening...");
    } else if (focus > 0) {
        snprintf(lines, sizeof(lines), "%d pages\n\nYou were on page %d.", pages, focus + 1);
    } else {
        snprintf(lines, sizeof(lines), "%d pages", pages);
    }
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = x1 - 10 - text_x, .height = y1 - y0 - 20, .wrap = WRAP_WORD, .style_id = STL_DEFAULT,
    }, FNT_DEFAULT, text_x, y0 + 12, "%s", lines);
}

/* ---- the buttons ---- */

static void begin (int kind) {
    moving = kind;
    moving_since = get_ticks_ms();
}

static void zoom_to (int to) {
    if (to < 0 || to >= LEVELS || to == level) {
        return;
    }
    from_place = place_now();
    if (level > 0 && to > 0) {
        float k = level_scale[to] / level_scale[level];     /* the middle of the view stays there */
        pan_x = (pan_x + VIEW_W / 2) * k - VIEW_W / 2;
        pan_y = (pan_y + VIEW_H / 2) * k - VIEW_H / 2;
    } else {
        pan_x = pan_y = 0.0f;       /* into a page: from its top */
    }
    sound_play_effect(to > level ? SFX_ENTER : SFX_EXIT);
    level = to;
    clamp_pan();
    begin(ZOOM);
}

static void turn (int dir) {
    int pages = manual_file_pages();
    if (level > 0) {
        int to = focus + dir;
        if (to < 0 || to >= pages) {
            return;
        }
        from_place = read_place();
        from_page = focus;
        focus = to;
        pan_x = pan_y = 0.0f;
        moving_dir = dir;
        begin(SLIDE);
    } else {
        int spread = manual_spread_of(focus) + dir;
        if (spread < 0 || spread >= manual_spreads(pages)) {
            return;
        }
        from_page = focus;
        int left = manual_spread_left(spread, pages), right = manual_spread_right(spread, pages);
        focus = (left >= 0) ? left : right;
        moving_dir = dir;
        /* It turns over if what it uncovers is ready; else the pages change at once and fill in. */
        bool ready = (left < 0 || small_ready(left) >= 0) && (right < 0 || small_ready(right) >= 0);
        if (ready) {
            begin(TURN);
        } else {
            moving = STILL;
        }
    }
    sound_play_effect(SFX_CURSOR);
}

/* L (-1) or R (1): pressed, or held long enough to go again. */
int manual_reader_turn_button (void) {
    static int held_dir = 0;
    static uint64_t again_at = 0;
    joypad_buttons_t pressed = screenshot_pressed();
    uint64_t now = get_ticks_ms();
    int dir = pressed.r ? 1 : (pressed.l ? -1 : 0);
    if (dir) {
        held_dir = dir;
        again_at = now + REPEAT_FIRST_MS;
        return dir;
    }
    bool held = false;
    JOYPAD_PORT_FOREACH (port) {
        joypad_buttons_t b = joypad_get_buttons(port);
        held |= (held_dir > 0 && b.r) || (held_dir < 0 && b.l);
    }
    if (!held) {
        held_dir = 0;
    } else if (now >= again_at) {
        again_at = now + REPEAT_NEXT_MS;
        return held_dir;
    }
    return 0;
}

/* B held on the booklet, from a press made there (`began`): true once it has been long enough. */
static bool exit_hold (bool began) {
    if (began) {
        exit_since = get_ticks_ms();
    }
    bool held = false;
    JOYPAD_PORT_FOREACH (port) {
        held |= joypad_get_buttons(port).b;
    }
    if (!held || level > 0) {
        exit_since = 0;
    }
    return exit_since && (get_ticks_ms() - exit_since) >= EXIT_HOLD_MS;
}

static void leave (void) {
    exit_since = 0;
    showing = false;
    moving = STILL;
    level = 0;
    for (int i = 0; i < 8; i++) {
        if (memcmp(left_at[i].code, code, 4) == 0) {
            left_at[i].page = focus;
            return;
        }
    }
    memcpy(left_at[left_next].code, code, 4);
    left_at[left_next].page = focus;
    left_next = (left_next + 1) % 8;
}

void manual_reader_process (menu_t *menu) {
    static uint64_t last_ms = 0;
    uint64_t now = get_ticks_ms();
    float dt = (float) (uint32_t) (now - last_ms) / 1000.0f;
    last_ms = now;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    if (exit_hold(menu->actions.back && level == 0)) {
        leave();
        sound_play_effect(SFX_EXIT);
        return;
    }
    if (manual_file_pages() == 0) {
        return;
    }
    if (menu->actions.back && level > 0) {
        zoom_to(level - 1);
        return;
    }
    if (menu->actions.enter) {
        zoom_to(level + 1);
        return;
    }
    int dir = manual_reader_turn_button();
    if (!dir && level == 0) {
        dir = menu->actions.go_right ? 1 : (menu->actions.go_left ? -1 : 0);
    }
    if (dir) {
        turn(dir);
        return;
    }
    if (level == 0 || moving == ZOOM) {
        return;
    }
    float mx = 0.0f, my = 0.0f;
    JOYPAD_PORT_FOREACH (port) {
        joypad_inputs_t in = joypad_get_inputs(port);
        joypad_buttons_t held = joypad_get_buttons(port);
        if (in.stick_x > STICK_DEADZONE || in.stick_x < -STICK_DEADZONE) mx += in.stick_x / 85.0f;
        if (in.stick_y > STICK_DEADZONE || in.stick_y < -STICK_DEADZONE) my -= in.stick_y / 85.0f;
        if (held.d_left) mx -= 0.7f;
        if (held.d_right) mx += 0.7f;
        if (held.d_up) my -= 0.7f;
        if (held.d_down) my += 0.7f;
    }
    pan_x += mx * MOVE_PER_S * dt;
    pan_y += my * MOVE_PER_S * dt;
    clamp_pan();
}

/* ---- reading ahead ---- */

/* The small pictures to have, the most needed first. */
static int wanted_smalls (int *out, bool tab) {
    int most = is_memory_expanded() ? SMALLS_MOST : (level ? 2 : 4);
    int list[10], n = 0, pages = manual_file_pages();
    if (!showing) {
        list[n++] = 0;      /* the tab: the cover */
        if (!tab) n = 0;
        most = 1;
    } else if (level > 0 || moving == ZOOM) {
        list[n++] = focus;
        if (moving == ZOOM) list[n++] = (focus % 2) ? focus + 1 : focus - 1;
        list[n++] = focus + 1;
        list[n++] = focus - 1;
    } else {
        int spread = manual_spread_of(focus), old = (moving == TURN) ? manual_spread_of(from_page) : spread;
        int order[4] = { spread, old, spread + 1, spread - 1 };
        for (int i = 0; i < 4; i++) {
            list[n++] = manual_spread_left(order[i], pages);
            list[n++] = manual_spread_right(order[i], pages);
        }
    }
    int kept = 0;
    for (int i = 0; i < n && kept < most; i++) {
        bool again = (list[i] < 0 || list[i] >= pages);
        for (int j = 0; j < kept; j++) again |= (out[j] == list[i]);
        if (!again) out[kept++] = list[i];
    }
    return kept;
}

/* Copy a piece of the first small picture that isn't whole. @return false if there is nothing to do. */
static bool poll_small (bool tab) {
    int want[SMALLS_MOST], count = wanted_smalls(want, tab);
    for (int w = 0; w < count; w++) {
        const manual_page_t *p = manual_file_page(want[w]);
        uint32_t need = small_bytes(p);
        int s = small_find(want[w]);
        if (s >= 0 && smalls[s].got >= need) {
            continue;
        }
        uint32_t from = manual_file_at(want[w], p->big_at);
        if (!from) {
            continue;       /* still on its way from the card */
        }
        if (s < 0) {
            int empty = -1, old = -1;
            for (int i = 0; i < SMALLS_MOST; i++) {
                bool used = false;
                for (int j = 0; j < count; j++) used |= (smalls[i].page == want[j]);
                if (!smalls[i].mem) {
                    empty = i;
                } else if (!used && smalls[i].drawn != frame && (old < 0 || smalls[i].drawn < smalls[old].drawn)) {
                    old = i;
                }
            }
            if (old >= 0) {
                s = old;
            } else if (empty >= 0 && memory_for(SMALL_BYTES)) {
                smalls[empty].mem = memalign(16, SMALL_BYTES);
                s = smalls[empty].mem ? empty : -1;
            }
            if (s < 0) {
                return false;       /* no room: what is there is shown */
            }
            smalls[s].page = want[w];
            smalls[s].got = 0;
            smalls[s].drawn = 0;
        }
        uint32_t bytes = need - smalls[s].got;
        if (bytes > COPY_CHUNK) {
            bytes = COPY_CHUNK;
        }
        copy_in(smalls[s].mem + smalls[s].got, from + smalls[s].got, bytes);
        smalls[s].got += bytes;
        return true;
    }
    return false;
}

/* Copy the next strip of a page. @return 1 copied, 0 nothing to do, -1 no room or not read yet. */
static int poll_strip (int page, place_t at) {
    const manual_page_t *p = manual_file_page(page);
    int first, last;
    if (!p || !strips_in_view(p, at, &first, &last)) {
        return 0;
    }
    for (int i = first; i <= last; i++) {
        if (strip_find(page, i) >= 0) {
            continue;
        }
        int row = i * STRIP_STEP, rows = (row + STRIP_ROWS < p->big_h) ? STRIP_ROWS : p->big_h - row;
        uint32_t start = p->big_at + (uint32_t) row * p->big_w, bytes = (uint32_t) rows * p->big_w;
        uint32_t from = manual_file_at(page, start + bytes);
        if (!from) {
            return -1;
        }
        int into = -1, old = -1;
        int most = is_memory_expanded() ? STRIPS_MOST : STRIPS_IN_VIEW + 1;
        for (int n = 0; n < most; n++) {
            if (!strips[n].mem) {
                into = n;
            } else if (strips[n].drawn != frame
                    && !(strips[n].page == page && strips[n].index >= first && strips[n].index <= last)
                    && (old < 0 || strips[n].drawn < strips[old].drawn)) {
                old = n;
            }
        }
        if (into >= 0 && memory_for(STRIP_BYTES)) {
            strips[into].mem = memalign(16, STRIP_BYTES);
        }
        if (into < 0 || !strips[into].mem) {
            into = old;
        }
        if (into < 0) {
            return -1;
        }
        copy_in(strips[into].mem, from + start, (bytes + 15) & ~15UL);
        strips[into].page = page;
        strips[into].index = i;
        strips[into].drawn = 0;
        return 1;
    }
    return 0;
}

/* Without the Expansion Pak: let go of what this view doesn't use. */
static void trim (void) {
    if (is_memory_expanded() || moving != STILL) {
        return;
    }
    int want[SMALLS_MOST], count = wanted_smalls(want, false);
    for (int i = 0; i < SMALLS_MOST; i++) {
        bool used = false;
        for (int j = 0; j < count; j++) used |= (smalls[i].page == want[j]);
        if (smalls[i].mem && !used && smalls[i].drawn != frame) {
            free(smalls[i].mem);
            smalls[i].mem = NULL;
        }
    }
    for (int i = 0; level == 0 && i < STRIPS_MOST; i++) {
        if (strips[i].mem && strips[i].drawn != frame) {
            free(strips[i].mem);
            strips[i].mem = NULL;
        }
    }
}

void manual_reader_poll (bool tab) {
    if (!path[0]) {
        return;
    }
    if (!tab && !showing) {
        free_pictures();    /* another tab */
        return;
    }
    if (!tried) {
        tried = true;
        if (manual_file_open(path) && focus >= manual_file_pages()) {
            focus = 0;
        }
        return;
    }
    if (manual_file_pages() == 0) {
        return;
    }
    manual_file_stream(showing || small_ready(0) >= 0 ? focus : 0, STREAM_US);
    if (showing) {
        trim();
    }
    uint64_t began = get_ticks_us();
    while ((get_ticks_us() - began) < COPY_US) {
        if (showing && level > 0) {
            int did = poll_strip(focus, read_place());
            if (did > 0) {
                continue;
            }
            /* The top of the next page too, so it slides in sharp. */
            if (did == 0 && moving == STILL && is_memory_expanded() && focus + 1 < manual_file_pages()) {
                place_t top = read_place();
                top.y = VIEW_Y0;
                const manual_page_t *next = manual_file_page(focus + 1);
                top.w = next->big_w * level_scale[level];
                if (poll_strip(focus + 1, top) > 0) {
                    continue;
                }
            }
        }
        if (!poll_small(tab)) {
            break;
        }
    }
}

/* ---- opening and closing ---- */

bool manual_reader_open (const char *game_code) {
    manual_reader_close();
    if (!manual_file_find(game_code, path, sizeof(path))) {
        return false;
    }
    memcpy(code, game_code, 4);
    focus = 0;
    for (int i = 0; i < 8; i++) {
        if (memcmp(left_at[i].code, code, 4) == 0) {
            focus = left_at[i].page;
        }
    }
    return true;
}

void manual_reader_close (void) {
    if (showing) {
        leave();
    }
    free_pictures();
    manual_file_close();
    path[0] = '\0';
    tried = false;
    level = 0;
    moving = STILL;
}

void manual_reader_start (void) {
    if (!path[0] || (tried && manual_file_pages() == 0)) {
        sound_play_effect(SFX_ERROR);
        return;
    }
    showing = true;
    level = 0;
    moving = STILL;
    sound_play_effect(SFX_ENTER);
}

bool manual_reader_showing (void) {
    return showing;
}
