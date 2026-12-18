#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <libdragon.h>

#include "animations.h"
#include "fonts.h"
#include "game_data.h"
#include "game_info_ui.h"
#include "game_info_tabs.h"
#include "art_tint.h"
#include "baked_art.h"
#include "dump_check.h"
#include "games_filter.h"
#include "games_ui.h"
#include "menu_features.h"
#include "menu_options.h"
#include "path.h"
#include "play_stats.h"
#include "game_info_box.h"
#include "save_peek.h"
#include "theme.h"
#include "title_font.h"
#include "ui_components/constants.h"
#include "video_preview.h"

/* Everything sits between the same edges as the title panel on the Games screen. */
#define X0              (GAMES_UI_CONTENT_X0)
#define X1              (GAMES_UI_CONTENT_X1)

/* The layouts. The 64DD and Retro pages: the cover top right, the title
   and maker top left, three boxes of facts and the description across the
   width. A game's page, Box: a rail down the left (the box, the tabs under
   it, game_info_tabs.c), the title and the shown tab to its right. Hero:
   the front cover big at the top right, fading into the backdrop, the title
   and badges top left, the tabs and the shown tab under them. */
typedef struct {
    int cover_x, cover_y, cover_w, cover_h;
    int text_x, text_w;         /* the maker, the title or logo, the badges */
    int desc_x0, desc_x1, desc_y, desc_h;
    int content_x;              /* the shown tab's left edge */
    int rows_y;                 /* where a tab's rows start */
    int facts_y;                /* Overview's two lines of facts, or the save panel */
    int rail_w, rail_y;         /* the tab buttons */
    bool poster;                /* the cover with no ring, its edges fading into the backdrop */
    int title_shift;            /* the title or logo moved up (-) from its usual place */
    int maker_y;                /* the genre line's baseline */
    bool maker_short;           /* the genre line without the developer (on Details) */
    int badges_y;               /* the accessory badges */
} page_layout_t;

#define RAIL_WIDTH      (176)   /* the box and the clip: N64 boxes are wider than tall, so this sets their size */
#define RAIL_GAP        (14)
#define TABBED_TEXT_X   (X0 + RAIL_WIDTH + RAIL_GAP)
#define BOX_COVER_H     (168)   /* tall enough for the box (game_info_box.c) */
#define RAIL_TABS_Y     (44 + BOX_COVER_H + 8)

static const page_layout_t classic_layout = {
    .cover_x = X1 - 176, .cover_y = 44, .cover_w = 176, .cover_h = 126,
    .text_x = X0, .text_w = (X1 - 176) - X0 - 16,
    .desc_x0 = X0, .desc_x1 = X1, .desc_y = 182 + 46 + 8, .desc_h = 140,
    .content_x = X0, .rows_y = 182, .facts_y = 182,
    .maker_y = 58, .badges_y = 146,
};
static const page_layout_t tabbed_layout = {
    .cover_x = X0, .cover_y = 44, .cover_w = RAIL_WIDTH, .cover_h = BOX_COVER_H,
    .text_x = TABBED_TEXT_X, .text_w = X1 - TABBED_TEXT_X,
    .desc_x0 = TABBED_TEXT_X, .desc_x1 = X1, .desc_y = 222, .desc_h = 154,   /* down to just above the button hints */
    .content_x = TABBED_TEXT_X, .rows_y = 146, .facts_y = 176,  /* the rows from the badges' place down */
    .rail_w = RAIL_WIDTH, .rail_y = RAIL_TABS_Y,
    .maker_y = 58, .badges_y = 146,     /* the genre line above the title, the badges under it */
};

/* Hero: the cover up to 256 x 176 (about 1.6 times its size), well inside
   the edges a CRT shows (300 x 216 reaching past them looked edge to edge on
   the owner's TV), its right edge 16 px past the text's; from the top line
   down to the tabs and the shown tab, its fading bottom edge just above them.
   The title or logo, the genre line and the badges in a column left of it
   (228 px, logos shrink to fit), so nothing lies over the cover or the clip:
   the title from the top line, then the genre line (no developer: it's on
   Details), then the badges. */
#define HERO_COVER_W    (256)
#define HERO_COVER_H    (176)
#define HERO_RAIL_W     (106)   /* the tab buttons, "Overview" with room */
#define HERO_TOP        (216)   /* the tabs and the shown tab */
#define HERO_CONTENT_X  (X0 + HERO_RAIL_W + 10)
static const page_layout_t hero_layout = {
    .cover_x = X1 + 16 - HERO_COVER_W, .cover_y = HERO_TOP - HERO_COVER_H, .cover_w = HERO_COVER_W, .cover_h = HERO_COVER_H,
    .text_x = X0, .text_w = (X1 + 16 - HERO_COVER_W) - 12 - X0,
    .desc_x0 = HERO_CONTENT_X, .desc_x1 = X1, .desc_y = HERO_TOP + 46, .desc_h = 376 - (HERO_TOP + 46),
    .content_x = HERO_CONTENT_X, .rows_y = HERO_TOP, .facts_y = HERO_TOP,
    .rail_w = HERO_RAIL_W, .rail_y = HERO_TOP,
    .poster = true,
    .title_shift = -20, .maker_y = 146, .maker_short = true, .badges_y = 164,
};
static const page_layout_t *page_layout = &classic_layout;

#define COVER_WIDTH     (page_layout->cover_w)
#define COVER_HEIGHT    (page_layout->cover_h)
#define COVER_X         (page_layout->cover_x)
#define COVER_Y         (page_layout->cover_y)

/* Title and maker */
#define TEXT_X          (page_layout->text_x)
#define CONTENT_X       (page_layout->content_x)
#define TITLE_WIDTH     (page_layout->text_w)
#define MAKER_Y         (44)
#define TITLE_Y         (66 + page_layout->title_shift)
#define TITLE_HEIGHT    (72)    /* two lines of the big font */
#define TITLE_MAIN_HEIGHT   (36)    /* a "Series - Subtitle" name: the series on one big line... */
#define SUBTITLE_Y      (TITLE_Y + 34)
#define SUBTITLE_HEIGHT (40)        /* ...and the subtitle smaller under it */
#define LOGO_Y          (64 + page_layout->title_shift)     /* the title logo, in the name's place: from just under the maker... */
#define LOGO_HEIGHT     (78)        /* ...to just above the badges (scripts/fetch_logos.py makes them to fit 288 x this) */
#define BADGES_Y        (page_layout->badges_y)

/* Three boxes of facts */
#define FACTS_Y         (182)
#define FACTS_HEIGHT    (46)
#define FACTS_GAP       (8)

/* Description */
#define DESC_X0         (page_layout->desc_x0)
#define DESC_X1         (page_layout->desc_x1)
#define DESC_Y          (page_layout->desc_y)
#define DESC_HEIGHT     (page_layout->desc_h)
#define DESC_SWITCHES   (26)    /* room kept at the bottom when one of the game's switches is on */
#define DESC_NOTE       (46)    /* room for the two-line note about a copy that isn't a known good dump */

#define PAD             (10)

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

static color_t panel_color (void) {
    const theme_t *t = theme_get();
    return RGBA32(t->panel.r, t->panel.g, t->panel.b, 0xD8);
}

static bool art_ready (component_boxart_t *art) {
    return art && art->image && art->image->width > 0 && art->image->height > 0;
}

/* The backdrop is a tiny copy of the front cover (a quarter of its size each
   way, about 2 KB), kept for as long as this game is shown. It stays the
   front cover while the player looks through the game's other pictures. */
#define BACKDROP_SHRINK (4)

static surface_t backdrop;
static uint32_t backdrop_key = 0;

/* The cover's own color, for the ring round it (option `ring_tint`):
   worked out once per game, when the backdrop is made. */
static color_t ring_tint;
static bool ring_tint_ready = false;

static uint32_t text_hash (const char *text) {
    uint32_t hash = 2166136261u;
    while (*text) {
        hash = (hash ^ (uint8_t) *text++) * 16777619u;
    }
    return hash ? hash : 1;
}

static void backdrop_make (surface_t *image) {
    if (surface_get_format(image) != FMT_RGBA16) {
        return;
    }

    int w = image->width / BACKDROP_SHRINK;
    int h = image->height / BACKDROP_SHRINK;
    if (w < 1 || h < 1) {
        return;
    }

    backdrop = surface_alloc(FMT_RGBA16, w, h);
    if (!backdrop.buffer) {
        return;
    }

    /* Each small pixel is the average of a 4x4 block of the cover. */
    for (int y = 0; y < h; y++) {
        uint16_t *out = (uint16_t *) ((uint8_t *) backdrop.buffer + y * backdrop.stride);
        for (int x = 0; x < w; x++) {
            int r = 0, g = 0, b = 0;
            for (int sy = 0; sy < BACKDROP_SHRINK; sy++) {
                uint16_t *in = (uint16_t *) ((uint8_t *) image->buffer + (y * BACKDROP_SHRINK + sy) * image->stride);
                for (int sx = 0; sx < BACKDROP_SHRINK; sx++) {
                    uint16_t p = in[x * BACKDROP_SHRINK + sx];
                    r += (p >> 11) & 0x1F;
                    g += (p >> 6) & 0x1F;
                    b += (p >> 1) & 0x1F;
                }
            }
            int n = BACKDROP_SHRINK * BACKDROP_SHRINK;
            out[x] = (uint16_t) (((r / n) << 11) | ((g / n) << 6) | ((b / n) << 1) | 1);
        }
    }

    ring_tint_ready = art_tint_from(image, &ring_tint);
}

/* Keep the backdrop in step with the game being shown. */
static void backdrop_update (const char *key_path, surface_t *image, bool front_picture) {
    uint32_t key = key_path ? text_hash(key_path) : 0;

    if (key != backdrop_key) {
        if (backdrop.buffer) {
            rspq_wait(); /* nothing may still be drawing from it */
            surface_free(&backdrop);
        }
        memset(&backdrop, 0, sizeof(backdrop));
        backdrop_key = key;
        ring_tint_ready = false;
    }

    if (!backdrop.buffer && image && front_picture) {
        backdrop_make(image);
    }
}

bool game_info_ui_backdrop_ready (menu_t *menu) {
    if (game_info_ui_layout() == GAME_INFO_LAYOUT_HERO) {
        return false;   /* the page keeps the theme's background */
    }
    return game_info_ui_backdrop_ready_for(menu->load.rom_path ? path_get(menu->load.rom_path) : NULL);
}

bool game_info_ui_backdrop_ready_for (const char *path) {
    return backdrop.buffer && path && (backdrop_key == text_hash(path));
}

/* Showy (animations.h): the cover flies in from where it was on the row of
   covers while the backdrop brightens; the clip waits until it has landed,
   so loading it doesn't make the flight jerky. */
#define COVER_FLY_MS    (300)
static int fly_screen = 0;          /* the screen drawing the page: where the cover is noted for the way back */
static uint64_t fly_since = 0;
static int fly_from[4];

static float fly_progress (void) {
    return fly_since ? animations_progress(fly_since, COVER_FLY_MS) : 1.0f;
}

/* The game-start animation (game_start.c): where the cover was last drawn,
   and the cover left out while the box flies from that place. */
static int cover_at[4];
static bool cover_known = false;
static bool cover_hidden = false;

static void cover_note (int x0, int y0, int x1, int y1) {
    cover_at[0] = x0; cover_at[1] = y0; cover_at[2] = x1; cover_at[3] = y1;
    cover_known = true;
}

bool game_info_ui_cover_rect (int rect[4]) {
    if (!cover_known) {
        return false;
    }
    memcpy(rect, cover_at, sizeof(cover_at));
    return true;
}

void game_info_ui_hide_cover (bool hide) {
    cover_hidden = hide;
}

static void fly_begin (menu_t *menu) {
    fly_screen = menu->mode;
    if (animations_cover_take(fly_screen, fly_from)) {
        fly_since = get_ticks_ms();
    }
}

/* The backdrop stretched over the whole screen. Stretching so small a
   picture this far with smoothing blurs it, and drawing it at a third of its
   brightness keeps the text on top readable. */
static void draw_backdrop_at (surface_t *image, int bright, int alpha);

static void draw_backdrop (surface_t *image) {
    draw_backdrop_at(image, (int) (0x58 * animations_ease_out(fly_progress())), 0xFF);   /* brightens as the cover flies in */
}

bool game_info_ui_backdrop_draw (menu_t *menu, int bright, int alpha) {
    if (!game_info_ui_backdrop_ready_for(menu->load.rom_path ? path_get(menu->load.rom_path) : NULL)) {
        return false;
    }
    draw_backdrop_at(&backdrop, bright, alpha);
    return true;
}

static void draw_backdrop_at (surface_t *image, int bright, int alpha) {
    float scale_x = (float) DISPLAY_WIDTH / image->width;
    float scale_y = (float) DISPLAY_HEIGHT / image->height;
    float scale = (scale_x > scale_y) ? scale_x : scale_y;
    int w = (int) (image->width * scale);
    int h = (int) (image->height * scale);

    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_set_prim_color(RGBA32(bright, bright, bright, alpha));
        rdpq_mode_combiner(RDPQ_COMBINER_TEX_FLAT);
        if (alpha < 0xFF) {
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);   /* over the page: the page fades into it */
        }
        rdpq_tex_blit(image, (DISPLAY_WIDTH - w) / 2, (DISPLAY_HEIGHT - h) / 2, &(rdpq_blitparms_t) {
            .scale_x = scale,
            .scale_y = scale,
        });
    rdpq_mode_pop();
}

static color_t cover_ring_color (void) {
    return (ring_tint_ready && art_tint_on_game_info()) ? ring_tint : theme_get()->accent;
}

/* Hero: the cover with its left and bottom edges see-through, fading into
   the theme's background. Drawn as textured triangles in bands of rows, like
   a 3D box's face (box3d.c): the middle solid with no blending, the edges
   with a see-through amount per corner. The amounts stop just short of
   fully clear and fully solid: the chip's shading can overshoot at a
   triangle's edge and wrap round (a bright line where it should be clear).
   `fade` 0 draws it all solid (the cover flying in), 1 the full fade. */
#define POSTER_FADE_LEFT    (110)
#define POSTER_FADE_BOTTOM  (60)

static float poster_alpha (float px, float py, float x, float y1, float left, float bottom, float fade) {
    float rx = (px - x) / left, ry = (y1 - py) / bottom;
    rx = (rx < 0.0f) ? 0.0f : (rx > 1.0f) ? 1.0f : rx;
    ry = (ry < 0.0f) ? 0.0f : (ry > 1.0f) ? 1.0f : ry;
    float a = 1.0f - fade * (1.0f - rx * ry);
    return (a < 0.015f) ? 0.015f : (a > 0.985f) ? 0.985f : a;
}

static void poster_quad (float x0, float y0, float x1, float y1, int s0, int t0, int s1, int t1,
                         float x, float bottom_y, float left, float bottom, float fade) {
    float v[4][9];
    float px[4] = { x0, x1, x1, x0 }, py[4] = { y0, y0, y1, y1 };
    int ps[4] = { s0, s1, s1, s0 }, pt[4] = { t0, t0, t1, t1 };
    for (int i = 0; i < 4; i++) {
        v[i][0] = px[i]; v[i][1] = py[i];
        v[i][2] = v[i][3] = v[i][4] = 1.0f;
        v[i][5] = poster_alpha(px[i], py[i], x, bottom_y, left, bottom, fade);
        v[i][6] = ps[i]; v[i][7] = pt[i]; v[i][8] = 1.0f;
    }
    rdpq_triangle(&TRIFMT_SHADE_TEX, v[0], v[1], v[2]);
    rdpq_triangle(&TRIFMT_SHADE_TEX, v[0], v[2], v[3]);
}

static bool draw_poster (surface_t *image, float x, float y, float w, float h, float fade) {
    tex_format_t format = surface_get_format(image);
    if (format != FMT_RGBA16 && format != FMT_CI8) {
        return false;
    }
    int iw = image->width, ih = image->height;
    int line_bytes = (format == FMT_CI8) ? ((iw + 7) & ~7) : (((iw * 2) + 7) & ~7);
    int band = (((format == FMT_RGBA16) ? 4096 : 2048) / line_bytes) - 1;   /* rows a load holds, one kept for smoothing */
    if (band < 1) {
        return false;
    }
    float sx = w / iw, sy = h / ih;
    float left = (w / 2 < POSTER_FADE_LEFT) ? w / 2 : POSTER_FADE_LEFT;
    float bottom = (h / 2 < POSTER_FADE_BOTTOM) ? h / 2 : POSTER_FADE_BOTTOM;
    /* The see-through parts, in whole texels: columns [0, s_fade), rows [t_fade, ih). */
    int s_fade = (fade > 0.0f) ? (int) ceilf(left / sx) : 0;
    int t_fade = (fade > 0.0f) ? ih - (int) ceilf(bottom / sy) : ih;
    if (s_fade > iw) s_fade = iw;
    if (t_fade < 0) t_fade = 0;
    float y1 = y + h;

    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        baked_art_tlut(image);      /* a 256-colour cover's colour table */
        for (int t0 = 0; t0 < ih; t0 += band) {
            int t1 = (t0 + band < ih) ? (t0 + band) : ih;
            rdpq_tex_upload_sub(TILE0, image, NULL, 0, t0, iw, (t1 + 1 < ih) ? (t1 + 1) : ih);
            /* The band's rows above the bottom fade, then those in it. */
            int cuts[3] = { t0, (t_fade > t0 && t_fade < t1) ? t_fade : t1, t1 };
            for (int part = 0; part < 2; part++) {
                int ta = cuts[part], tb = cuts[part + 1];
                if (ta >= tb) {
                    continue;
                }
                float ya = y + ta * sy, yb = y + tb * sy;
                bool solid_rows = tb <= t_fade;
                int s_solid = solid_rows ? s_fade : 0;
                if (s_solid < iw && solid_rows) {
                    /* The solid middle: no blending. */
                    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
                    rdpq_mode_blender(0);
                    float v[4][9];
                    float px[4] = { x + s_solid * sx, x + w, x + w, x + s_solid * sx }, py[4] = { ya, ya, yb, yb };
                    int ps[4] = { s_solid, iw, iw, s_solid }, pt[4] = { ta, ta, tb, tb };
                    for (int i = 0; i < 4; i++) {
                        v[i][0] = px[i]; v[i][1] = py[i];
                        v[i][2] = v[i][3] = v[i][4] = v[i][5] = 1.0f;
                        v[i][6] = ps[i]; v[i][7] = pt[i]; v[i][8] = 1.0f;
                    }
                    rdpq_triangle(&TRIFMT_SHADE_TEX, v[0], v[1], v[2]);
                    rdpq_triangle(&TRIFMT_SHADE_TEX, v[0], v[2], v[3]);
                }
                /* The see-through edge parts. */
                rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,TEX0), (TEX0,0,SHADE,0)));
                rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
                if (solid_rows) {
                    if (s_fade > 0) {
                        poster_quad(x, ya, x + s_fade * sx, yb, 0, ta, s_fade, tb, x, y1, left, bottom, fade);
                    }
                } else {
                    if (s_fade > 0) {
                        poster_quad(x, ya, x + s_fade * sx, yb, 0, ta, s_fade, tb, x, y1, left, bottom, fade);
                    }
                    if (s_fade < iw) {
                        poster_quad(x + s_fade * sx, ya, x + w, yb, s_fade, ta, iw, tb, x, y1, left, bottom, fade);
                    }
                }
            }
        }
        rdpq_mode_tlut(TLUT_NONE);
    rdpq_mode_pop();
    return true;
}

static void draw_cover (surface_t *image) {
    const theme_t *t = theme_get();
    color_t ring = cover_ring_color();

    /* The box takes the art's own shape (a tall Japanese box stays tall,
       with no bars at its sides), kept in the middle of the cover's place. */
    int w = COVER_WIDTH, h = COVER_HEIGHT;
    float scale = 1.0f;
    if (image) {
        float scale_x = (float) COVER_WIDTH / image->width;
        float scale_y = (float) COVER_HEIGHT / image->height;
        scale = (scale_x < scale_y) ? scale_x : scale_y;
        w = (int) (image->width * scale);
        h = (int) (image->height * scale);
    }
    int x = COVER_X + (COVER_WIDTH - w) / 2;
    int y = COVER_Y + (COVER_HEIGHT - h) / 2;
    animations_cover_note(fly_screen, x, y, x + w, y + h);     /* for B: the row's cover flies back from here */
    float scale_x = scale, scale_y = scale;
    if (cover_hidden) {
        return;     /* the game is starting: the box has left this place */
    }
    float fly = fly_progress();
    if (fly < 1.0f) {
        float e = animations_ease_out(fly);
        int from_w = fly_from[2] - fly_from[0], from_h = fly_from[3] - fly_from[1];
        x = fly_from[0] + (int) ((x - fly_from[0]) * e);
        y = fly_from[1] + (int) ((y - fly_from[1]) * e);
        w = from_w + (int) ((w - from_w) * e);
        h = from_h + (int) ((h - from_h) * e);
        if (image) {
            scale_x = (float) w / image->width;
            scale_y = (float) h / image->height;
        }
    }
    cover_note(x, y, x + w, y + h);

    /* Ring in the cover's own color, or the accent color as on the Games
       screen (none round Hero's cover: it fades into the backdrop). */
    if (!page_layout->poster) {
        fill(x - 3, y - 3, x + w + 3, y + h + 3, ring);
        fill(x, y, x + w, y + h, t->panel);
    }

    if (!image) {
        return;
    }

    if (page_layout->poster && draw_poster(image, x, y, image->width * scale_x, image->height * scale_y, animations_ease_out(fly))) {
        return;     /* Hero: the edges fade in as the cover lands */
    }
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
        rdpq_tex_blit(image, x, y, &(rdpq_blitparms_t) {
            .scale_x = scale_x,
            .scale_y = scale_y,
        });
    rdpq_mode_pop();
}

/* The game's clip in the cover's place, once it has started (video_preview.c):
   the ring takes the clip's shape, and the cover fades out over it. Until
   then, and for games without one, the cover. */
/* Box layout: the game's box in the cover's place, turning (game_info_box.c).
   It flies in from the row as the flat cover and becomes a box as it lands;
   it stands still while a tab is open. False if there's nothing to draw. */
static bool draw_box (surface_t *image, float settled) {
    /* The front's own place in the middle, for B (back to the row) and the game start. */
    int fw = COVER_WIDTH * 3 / 4, fh = COVER_HEIGHT * 3 / 4;
    if (image) {
        float sx = (float) fw / image->width, sy = (float) fh / image->height;
        float scale = (sx < sy) ? sx : sy;
        fw = (int) (image->width * scale);
        fh = (int) (image->height * scale);
    }
    int fx = COVER_X + (COVER_WIDTH - fw) / 2, fy = COVER_Y + (COVER_HEIGHT - fh) / 2;
    animations_cover_note(fly_screen, fx, fy, fx + fw, fy + fh);
    cover_note(fx, fy, fx + fw, fy + fh);
    if (cover_hidden) {
        return true;    /* the game is starting: the box has left this place */
    }
    int x = COVER_X, y = COVER_Y, w = COVER_WIDTH, h = COVER_HEIGHT;
    float amount = 1.0f;
    float fly = fly_progress();
    if (fly < 1.0f) {
        float e = animations_ease_out(fly);
        int from_w = fly_from[2] - fly_from[0], from_h = fly_from[3] - fly_from[1];
        x = fly_from[0] + (int) ((x - fly_from[0]) * e);
        y = fly_from[1] + (int) ((y - fly_from[1]) * e);
        w = from_w + (int) ((w - from_w) * e);
        h = from_h + (int) ((h - from_h) * e);
        amount = e;
    }
    color_t side = ring_tint_ready ? ring_tint : theme_get()->panel;
    return game_info_box_draw(image, x, y, w, h, amount * (1.0f - settled), side, game_info_tabs_inside());
}

static void draw_cover_or_clip (surface_t *image, const char *clip);

/* The box, then the clip: once the player rests (load_rom.c hands the clip
   over only then), the box settles flat and the clip fades in over the
   cover; a button takes the clip away and the box comes back. */
static void draw_box_or_clip (surface_t *image, const char *clip) {
    bool ready = false;
    if (clip && fly_progress() >= 1.0f) {
        if (game_info_box_settled() >= 1.0f) {
            draw_cover_or_clip(image, clip);    /* it keeps the clip going itself */
            return;
        }
        int w, h;
        video_preview_update(clip);
        ready = video_preview_fit(COVER_WIDTH, COVER_HEIGHT, &w, &h);
    }
    float settled = game_info_box_settle(ready);
    if (!draw_box(image, settled)) {
        draw_cover(image);
    }
}

static void draw_cover_or_clip (surface_t *image, const char *clip) {
    int w, h;
    /* Showy, the clip carried on from its cover: the clip itself flies in,
       from the cover's place on the row to its place here. */
    float fly = fly_progress();
    if (fly < 1.0f && clip && video_preview_playing(clip)) {
        video_preview_update(clip);
        if (video_preview_fit(COVER_WIDTH, COVER_HEIGHT, &w, &h)) {
            int tx = COVER_X + (COVER_WIDTH - w) / 2, ty = COVER_Y + (COVER_HEIGHT - h) / 2;
            float e = animations_ease_out(fly);
            int from_w = fly_from[2] - fly_from[0], from_h = fly_from[3] - fly_from[1];
            int x = fly_from[0] + (int) ((tx - fly_from[0]) * e);
            int y = fly_from[1] + (int) ((ty - fly_from[1]) * e);
            int fw = from_w + (int) ((w - from_w) * e);
            int fh = from_h + (int) ((h - from_h) * e);
            if (!page_layout->poster) {
                fill(x - 3, y - 3, x + fw + 3, y + fh + 3, cover_ring_color());
            }
            if (video_preview_draw_moving(x, y, fw, fh)) {
                return;
            }
        }
    }
    if (clip) {
        video_preview_update(clip);
    }
    if (!clip || !video_preview_fit(COVER_WIDTH, COVER_HEIGHT, &w, &h)) {
        draw_cover(image);
        return;
    }
    int x = COVER_X + (COVER_WIDTH - w) / 2;
    int y = COVER_Y + (COVER_HEIGHT - h) / 2;
    animations_cover_note(fly_screen, x, y, x + w, y + h);     /* for B: the row's cover flies back from here */
    cover_note(x, y, x + w, y + h);
    if (!page_layout->poster) {
        fill(x - 3, y - 3, x + w + 3, y + h + 3, cover_ring_color());
    }
    video_preview_draw(COVER_X, COVER_Y, COVER_WIDTH, COVER_HEIGHT);

    float fade = video_preview_fade();
    if (fade >= 1.0f || !image) {
        return;
    }
    float scale_x = (float) w / image->width;
    float scale_y = (float) h / image->height;
    float scale = (scale_x < scale_y) ? scale_x : scale_y;
    int cw = (int) (image->width * scale);
    int ch = (int) (image->height * scale);
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_set_prim_color(RGBA32(0xFF, 0xFF, 0xFF, (uint8_t) ((1.0f - fade) * 255.0f)));
        rdpq_mode_combiner(RDPQ_COMBINER_TEX_FLAT);
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_tex_blit(image, x + (w - cw) / 2, y + (h - ch) / 2, &(rdpq_blitparms_t) {
            .scale_x = scale,
            .scale_y = scale,
        });
    rdpq_mode_pop();
}

/* Three fact boxes, or four with the review score (Review Scores on): a
   game's screen keeps four whether or not that game has a score, so the
   boxes are the same from game to game. */
static int fact_boxes = 3;

/* Four boxes are each as wide as what they hold, so none is cut short:
   Played ("12 times"), Last played ("Nov 13, 2026"), Players ("1-4,
   co-op/vs"), and Review score (its caption) gets the rest. With four, the
   gaps and the padding inside a box are a little narrower to make room, and
   text may run into the right padding: the ellipsis check counts a glyph's
   width past its advance, so a line that fits would otherwise be cut. The
   widths hold for both built-in fonts: the small one (no Expansion Pak) is
   the same typeface at the same size with fewer characters. */
static const int four_box_width[3] = { 90, 123, 133 };
#define FOUR_GAP        (3)
#define FOUR_PAD        (5)

/* A labelled fact in a dark box: a dim caption with the value under it. */
static void draw_fact_styled (int index, const char *caption, const char *value, menu_font_style_t style) {
    int width;
    int x = X0;
    int pad = PAD;
    int right_pad = PAD;
    if (fact_boxes == 4) {
        for (int i = 0; i < index; i++) {
            x += four_box_width[i] + FOUR_GAP;
        }
        width = (index == 3) ? (X1 - x) : four_box_width[index];
        pad = FOUR_PAD;
        right_pad = 0;
    } else {
        width = (X1 - X0 - (FACTS_GAP * 2)) / 3;
        x = X0 + index * (width + FACTS_GAP);
    }

    fill(x, FACTS_Y, x + width, FACTS_Y + FACTS_HEIGHT, panel_color());

    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width - pad - right_pad,
        .height = FACTS_HEIGHT / 2,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = STL_GRAY,
    }, FNT_DEFAULT, x + pad, FACTS_Y + 2, "%s", caption);

    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width - pad - right_pad,
        .height = FACTS_HEIGHT / 2,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, x + pad, FACTS_Y + (FACTS_HEIGHT / 2) - 2, "%s", value);
}

static void draw_fact (int index, const char *caption, const char *value) {
    draw_fact_styled(index, caption, value, STL_DEFAULT);
}

static const char *month_names[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

/* "Today", "Yesterday", "5 days ago", or the date once it is over a month. */
static void format_last_played (char *out, size_t size, time_t last, time_t now, int count) {
    if (count <= 0) {
        snprintf(out, size, "Never");
    } else if (last <= 0 || now <= 0) {
        snprintf(out, size, "Unknown"); /* no working clock then, or now */
    } else {
        long days = (long) (now / 86400) - (long) (last / 86400);
        if (days <= 0) {
            snprintf(out, size, "Today");
        } else if (days == 1) {
            snprintf(out, size, "Yesterday");
        } else if (days <= 30) {
            snprintf(out, size, "%ld days ago", days);
        } else {
            struct tm *when = localtime(&last);
            if (when) {
                snprintf(out, size, "%s %d, %d", month_names[when->tm_mon % 12], when->tm_mday, when->tm_year + 1900);
            } else {
                snprintf(out, size, "Unknown");
            }
        }
    }
}

/* "2000-10-26" as "Oct 26, 2000" (and "2000-10" as "Oct 2000"). Anything
   written another way is shown as it is. */
static void format_date (char *out, size_t size, const char *text) {
    int year = 0, month = 0, day = 0;
    int found = sscanf(text, "%4d-%2d-%2d", &year, &month, &day);
    if (found >= 2 && year >= 1000 && month >= 1 && month <= 12) {
        if (found == 3 && day >= 1 && day <= 31) {
            snprintf(out, size, "%s %d, %d", month_names[month - 1], day, year);
        } else {
            snprintf(out, size, "%s %d", month_names[month - 1], year);
        }
    } else {
        snprintf(out, size, "%s", text);
    }
}

/* The description, laid out once per game instead of every frame. If it
   is longer than its box, it is cut at a word and ends in "..." instead of
   stopping in the middle of a sentence. */
static rdpq_paragraph_t *desc_layout = NULL;
static uint32_t desc_key = 0;

static rdpq_paragraph_t *desc_build (const char *text, int length, int height) {
    int nbytes = length;
    rdpq_paragraph_t *layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
        .width = DESC_X1 - DESC_X0 - (PAD * 2),
        .height = height,
        .wrap = WRAP_WORD,
    }, FNT_DEFAULT, text, &nbytes);

    for (int attempt = 0; attempt < 4 && nbytes < (length - 2); attempt++) {
        /* Not all of it fitted. Keep what did, less its last word or two to
           make room, and end it with "...". */
        static char cut[1024];
        int keep = (nbytes < (int) sizeof(cut) - 4) ? nbytes : ((int) sizeof(cut) - 4);
        for (int words = 0; words < (2 + attempt) && keep > 0; words++) {
            while (keep > 0 && text[keep - 1] == ' ') keep--;
            while (keep > 0 && text[keep - 1] != ' ') keep--;
        }
        while (keep > 0 && (text[keep - 1] == ' ' || text[keep - 1] == ',' || text[keep - 1] == '.' || text[keep - 1] == ';' || text[keep - 1] == ':')) keep--;
        if (keep <= 0) {
            break;
        }
        memcpy(cut, text, keep);
        memcpy(cut + keep, "...", 4);

        rdpq_paragraph_free(layout);
        length = keep + 3;
        nbytes = length;
        layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
            .width = DESC_X1 - DESC_X0 - (PAD * 2),
            .height = height,
            .wrap = WRAP_WORD,
        }, FNT_DEFAULT, cut, &nbytes);
        text = cut;
    }
    return layout;
}

/* Scroll Descriptions: the whole text, laid out once, drawn through a window
   the size of the box. Left alone for SCROLL_WAIT_MS it drifts up, rests at
   the end, then starts again from the top; the D-Pad or stick moves it by
   hand at any time. Timed by the clock. */
#define SCROLL_WAIT_MS      (10000)
#define SCROLL_END_MS       (4000)
#define SCROLL_SPEED        (14.0f)     /* pixels a second on its own */
#define SCROLL_HAND_SPEED   (120.0f)    /* pixels a second, D-Pad or stick held all the way */
#define SCROLL_DEADZONE     (12)

static rdpq_paragraph_t *scroll_layout = NULL;
static rdpq_paragraph_t *scroll_shown = NULL;   /* the lines of it that can be seen at the moment */
static int scroll_shown_at = -1;                /* the offset scroll_shown was cut for */
static uint32_t scroll_key = 0;
static float scroll_offset = 0.0f;
static uint64_t scroll_still_since = 0;     /* last time it was at the top or moved by hand */
static uint64_t scroll_end_since = 0;       /* reached the end on its own; 0 = not there */
static uint64_t scroll_last_ms = 0;

/* -1 to 1: up is toward the start of the text. */
static float scroll_input (void) {
    float most = 0.0f;
    JOYPAD_PORT_FOREACH (port) {
        joypad_inputs_t in = joypad_get_inputs(port);
        float v = 0.0f;
        if (in.btn.d_up) {
            v = 1.0f;
        } else if (in.btn.d_down) {
            v = -1.0f;
        } else if (in.stick_y > SCROLL_DEADZONE || in.stick_y < -SCROLL_DEADZONE) {
            v = in.stick_y / 80.0f;
            v = (v > 1.0f) ? 1.0f : ((v < -1.0f) ? -1.0f : v);
        }
        if (fabsf(v) > fabsf(most)) {
            most = v;
        }
    }
    return most;
}

/* Only the letters that can show in the box: the whole text is several
   boxes tall, and drawing every letter of it each frame (the box's edges
   hiding the rest) cost about 11 ms a frame, more than a playing preview
   clip. Cut again only when the text has moved. Falls back to the whole
   text if there is no memory for the copy. */
static const rdpq_paragraph_t *visible_lines (int offset, int height) {
    if (offset == scroll_shown_at && scroll_shown) {
        return scroll_shown;
    }
    if (!scroll_shown) {
        scroll_shown = malloc(sizeof(rdpq_paragraph_t) + (scroll_layout->nchars + 1) * sizeof(rdpq_paragraph_char_t));
        if (!scroll_shown) {
            return scroll_layout;
        }
    }
    *scroll_shown = *scroll_layout;
    int n = 0;
    for (int i = 0; i < scroll_layout->nchars; i++) {
        const rdpq_paragraph_char_t *ch = &scroll_layout->chars[i];
        if (ch->font_id == 0) {
            break;
        }
        int y = ch->y + (int) scroll_layout->y0;     /* the letter's line, measured from the text's top */
        if (y >= offset - 4 && y <= offset + height + 24) {     /* a line above and below, for letters partly in */
            scroll_shown->chars[n++] = *ch;
        }
    }
    scroll_shown->chars[n] = (rdpq_paragraph_char_t) { 0 };   /* the end mark rdpq_paragraph_render stops at */
    scroll_shown->nchars = n;
    scroll_shown->capacity = n + 1;
    scroll_shown->flags &= ~RDPQ_PARAGRAPH_FLAG_MALLOC;
    scroll_shown_at = offset;
    return scroll_shown;
}

/* True if it drew the text (it was longer than the box). */
static bool draw_description_scrolling (const char *text, int height) {
    uint64_t now = get_ticks_ms();
    uint32_t key = text_hash(text) ^ (uint32_t) height ^ ((uint32_t) (DESC_X1 - DESC_X0) << 12) ^ ((uint32_t) (uintptr_t) theme_get()->text.r << 24);
    if (!scroll_layout || key != scroll_key) {
        if (scroll_layout) {
            rdpq_paragraph_free(scroll_layout);
        }
        free(scroll_shown);
        scroll_shown = NULL;
        scroll_shown_at = -1;
        int nbytes = strlen(text);
        scroll_layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
            .width = DESC_X1 - DESC_X0 - (PAD * 2),
            .height = 4000,         /* no real limit; a height puts the origin at the box's top, as below */
            .wrap = WRAP_WORD,
        }, FNT_DEFAULT, text, &nbytes);
        scroll_key = key;
        scroll_offset = 0.0f;
        scroll_still_since = now;
        scroll_end_since = 0;
    }
    if (now - scroll_last_ms > 500) {
        /* The screen has just been opened (again): start from the top. */
        scroll_offset = 0.0f;
        scroll_still_since = now;
        scroll_end_since = 0;
    }
    float seconds = (now - scroll_last_ms) / 1000.0f;
    scroll_last_ms = now;
    if (seconds > 0.1f) {
        seconds = 0.1f;
    }

    float overflow = scroll_layout->bbox.y1 - height + 4;
    if (overflow <= 0.0f) {
        return false;
    }

    /* A game's page: moved by hand only inside the Overview tab (on the rail ▲▼ pick tabs). */
    float hand = (page_layout != &classic_layout && !game_info_tabs_inside()) ? 0.0f : scroll_input();
    if (hand != 0.0f) {
        scroll_offset -= hand * SCROLL_HAND_SPEED * seconds;
        scroll_still_since = now;
        scroll_end_since = 0;
    } else if (now - scroll_still_since > SCROLL_WAIT_MS) {
        if (scroll_offset < overflow) {
            scroll_offset += SCROLL_SPEED * seconds;
        } else if (scroll_end_since == 0) {
            scroll_end_since = now;
        } else if (now - scroll_end_since > SCROLL_END_MS) {
            scroll_offset = 0.0f;       /* back to the start, and wait again */
            scroll_still_since = now;
            scroll_end_since = 0;
        }
    }
    scroll_offset = (scroll_offset < 0.0f) ? 0.0f : ((scroll_offset > overflow) ? overflow : scroll_offset);

    int top = DESC_Y + 20;
    /* Moved in whole steps of 2: with 240p output two of these lines are one
       line on the TV, and a step of 1 made the letters shimmer as they went. */
    int offset = (int) scroll_offset & ~1;
    rdpq_set_scissor(DESC_X0 + 2, top - 4, DESC_X1 - 2, top + height);
    rdpq_paragraph_render(visible_lines(offset, height), DESC_X0 + PAD, top - offset);
    rdpq_set_scissor(0, 0, display_get_width(), display_get_height());
    return true;
}

static void draw_description (const char *text, int height) {
    if (features_enabled(FEATURE_DESC_SCROLL) && draw_description_scrolling(text, height)) {
        return;
    }
    uint32_t key = text_hash(text) ^ (uint32_t) height ^ ((uint32_t) (DESC_X1 - DESC_X0) << 12) ^ ((uint32_t) (uintptr_t) theme_get()->text.r << 24);
    if (!desc_layout || key != desc_key) {
        if (desc_layout) {
            rdpq_paragraph_free(desc_layout);
        }
        desc_layout = desc_build(text, (int) strlen(text), height);
        desc_key = key;
    }
    rdpq_paragraph_render(desc_layout, DESC_X0 + PAD, DESC_Y + 20);
}

/* The name. "Series - Subtitle" is shown as the series in big letters
   with the subtitle smaller underneath; any other name as big as fits in
   two lines. */
static void draw_title (const char *name) {
    const char *dash = strstr(name, " - ");
    char series[96];
    if (dash && dash > name && dash[3] != '\0' && (size_t) (dash - name) < sizeof(series)) {
        memcpy(series, name, dash - name);
        series[dash - name] = '\0';
        const char *subtitle = dash + 3;

        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = TITLE_WIDTH,
            .height = TITLE_MAIN_HEIGHT,
            .wrap = WRAP_ELLIPSES,
        }, title_font_pick(series, TITLE_WIDTH - 16), TEXT_X, TITLE_Y, "%s", series);

        int font = title_font_pick(subtitle, TITLE_WIDTH - 16);
        if (font == FNT_TITLE) {
            font = FNT_TITLE_MEDIUM; /* never as big as the series */
        }
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = TITLE_WIDTH,
            .height = SUBTITLE_HEIGHT,
            .wrap = (font == FNT_DEFAULT) ? WRAP_WORD : WRAP_ELLIPSES,
            .style_id = STL_GRAY,
        }, font, TEXT_X, SUBTITLE_Y, "%s", subtitle);
    } else {
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = TITLE_WIDTH,
            .height = TITLE_HEIGHT,
            .wrap = WRAP_WORD,
        }, title_font_pick(name, (TITLE_WIDTH * 2) - 32), TEXT_X, TITLE_Y, "%s", name);
    }

}

/* The game's logo in the name's place: against the left edge like the name,
   in the middle of the room between the maker and the badges. Logos made to
   fit (scripts/fetch_logos.py) are drawn pixel for pixel; a bigger one is
   shrunk to fit, keeping its shape. Its own soft edges blend with what is
   behind. */
static void draw_logo (sprite_t *logo) {
    surface_t pixels = sprite_get_pixels(logo);
    if (pixels.width <= 0 || pixels.height <= 0) {
        return;
    }
    float scale = 1.0f;
    if (pixels.width > TITLE_WIDTH || pixels.height > LOGO_HEIGHT) {
        float scale_x = (float) TITLE_WIDTH / pixels.width;
        float scale_y = (float) LOGO_HEIGHT / pixels.height;
        scale = (scale_x < scale_y) ? scale_x : scale_y;
    }
    int h = (int) (pixels.height * scale);

    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter((scale < 1.0f) ? FILTER_BILINEAR : FILTER_POINT);
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_tex_blit(&pixels, TEXT_X, LOGO_Y + (LOGO_HEIGHT - h) / 2, &(rdpq_blitparms_t) {
            .scale_x = scale,
            .scale_y = scale,
        });
    rdpq_mode_pop();
}

/* How often and how long it has been played ("Never" if not), and when last. */
static void played_text (menu_t *menu, const char *path, char *played, size_t played_size, char *last_played, size_t last_size) {
    time_t last = 0;
    int plays = path ? play_stats_get(path, &last) : 0;

    uint32_t seconds = path ? play_stats_seconds(path) : 0;
    int minutes = (int) (seconds / 60);
    if (plays <= 0) {
        snprintf(played, played_size, "Never");
    } else if (minutes <= 0) {
        snprintf(played, played_size, (plays == 1) ? "1 time" : "%d times", plays);
    } else if (minutes < 60) {
        snprintf(played, played_size, "%d\u00d7  %d min", plays, minutes);    /* times and time played */
    } else if (minutes < 100 * 60) {
        snprintf(played, played_size, "%d\u00d7  %dh %02dm", plays, minutes / 60, minutes % 60);
    } else {
        snprintf(played, played_size, "%d\u00d7  %d h", plays, minutes / 60);
    }
    format_last_played(last_played, last_size, last, menu->current_time, plays);
}

/* The first two boxes: how often and how long it has been played, and when last. */
static void draw_played (menu_t *menu, const char *path) {
    char played[24], last_played[24];
    played_text(menu, path, played, sizeof(played), last_played, sizeof(last_played));
    draw_fact(0, "Played", played);
    draw_fact(1, "Last played", last_played);
}

static bool known (const char *text) {
    return text && text[0] != '\0' && strcmp(text, "Not specified") != 0;
}

/* Overview's accessory row, as on the back of a game's box: badges with a
   small icon and one word each (rom:/accessory_icons.sprite, 20 x 20 icons
   side by side in this order, made by make_icons.py; 1 KB, kept). */
enum { ACC_PLAYERS, ACC_RUMBLE, ACC_CONTROLLER_PAK, ACC_EXPANSION, ACC_TRANSFER, ACC_COUNT };
#define ACC_ICON        (20)
#define ACC_HEIGHT      (22)
#define ACC_ICON_PAD    (4)     /* left of the icon */
#define ACC_PAD         (6)     /* right of the word, or of a lone icon */
#define ACC_ICON_GAP    (4)
#define ACC_SPACING     (6)

static color_t accessory_color (menu_font_style_t style) {
    switch (style) {
        case STL_GREEN: return RGBA32(0x70, 0xFF, 0x70, 0xFF);
        case STL_ORANGE: return RGBA32(0xFF, 0x99, 0x00, 0xFF);
        default: return theme_get()->text;
    }
}

static void draw_accessories (rom_info_t *info, const game_data_t *data, int x, int y, int x1) {
    static sprite_t *icons = NULL;
    if (!icons) {
        icons = sprite_load("rom:/menu/sprites/accessory_icons.sprite");
    }

    struct { int icon; const char *word; menu_font_style_t style; rdpq_paragraph_t *layout; int width; } chips[ACC_COUNT];
    int count = 0;

    char players[8];
    int how_many = (data && data->players > 0) ? data->players : (int) info->meta.num_players;
    snprintf(players, sizeof(players), (how_many > 1) ? "1-%d" : "1", how_many);
    chips[count++] = (typeof(chips[0])) { ACC_PLAYERS, players, STL_DEFAULT };
    if (info->features.expansion_pak == EXPANSION_PAK_REQUIRED) {
        /* A warning only when the console has none. */
        chips[count++] = is_memory_expanded()
            ? (typeof(chips[0])) { ACC_EXPANSION, "Expansion", STL_GREEN }
            : (typeof(chips[0])) { ACC_EXPANSION, "Needed", STL_ORANGE };
    } else if (info->features.expansion_pak == EXPANSION_PAK_RECOMMENDED) {
        chips[count++] = (typeof(chips[0])) { ACC_EXPANSION, "Expansion", STL_GREEN };
    }
    if (info->features.rumble_pak) {
        chips[count++] = (typeof(chips[0])) { ACC_RUMBLE, "Rumble", STL_DEFAULT };
    }
    if (info->features.controller_pak) {
        chips[count++] = (typeof(chips[0])) { ACC_CONTROLLER_PAK, "Controller", STL_DEFAULT };
    }
    if (info->features.transfer_pak) {
        chips[count++] = (typeof(chips[0])) { ACC_TRANSFER, "Transfer", STL_DEFAULT };
    }

    /* Lay out each word; while the row is too wide, the last badges show
       only their icon (never the orange warning). */
    int total = 0;
    for (int i = 0; i < count; i++) {
        int nbytes = strlen(chips[i].word);
        chips[i].layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
            .height = ACC_HEIGHT,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_NONE,
            .style_id = chips[i].style,
        }, FNT_DEFAULT, chips[i].word, &nbytes);
        chips[i].width = ACC_ICON_PAD + ACC_ICON + ACC_ICON_GAP + (int) (chips[i].layout->bbox.x1 - chips[i].layout->bbox.x0) + ACC_PAD;
        total += chips[i].width + (i ? ACC_SPACING : 0);
    }
    for (int i = count - 1; i >= 0 && total > x1 - x; i--) {
        if (chips[i].style != STL_ORANGE) {
            total -= chips[i].width - (ACC_ICON_PAD + ACC_ICON + ACC_PAD);
            chips[i].width = ACC_ICON_PAD + ACC_ICON + ACC_PAD;
            rdpq_paragraph_free(chips[i].layout);
            chips[i].layout = NULL;
        }
    }

    color_t back = theme_get()->tab_inactive;
    for (int i = 0; i < count; i++) {
        games_ui_round_fill(x, y, x + chips[i].width, y + ACC_HEIGHT, back);
        if (icons) {
            rdpq_mode_push();
                rdpq_set_mode_standard();
                rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (0,0,0,TEX0)));
                rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
                rdpq_set_prim_color(accessory_color(chips[i].style));
                rdpq_sprite_blit(icons, x + ACC_ICON_PAD, y + (ACC_HEIGHT - ACC_ICON) / 2,
                    &(rdpq_blitparms_t) { .s0 = chips[i].icon * ACC_ICON, .width = ACC_ICON });
            rdpq_mode_pop();
        }
        if (chips[i].layout) {
            rdpq_paragraph_render(chips[i].layout, x + ACC_ICON_PAD + ACC_ICON + ACC_ICON_GAP, y);
            rdpq_paragraph_free(chips[i].layout);
        }
        x += chips[i].width + ACC_SPACING;
    }
}

/* Overview's two lines of facts, under the badges. */
#define FACTS_LINE_Y    (page_layout->facts_y)
#define FACTS_LINE_STEP (22)
#define FACTS_LABEL     (84)

static void draw_fact_line (int line, const char *label, const char *value, menu_font_style_t style) {
    int y = FACTS_LINE_Y + line * FACTS_LINE_STEP;
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = FACTS_LABEL - 6,
        .wrap = WRAP_ELLIPSES,
        .style_id = STL_GRAY,
    }, FNT_DEFAULT, CONTENT_X, y + 16, "%s", label);
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = X1 - CONTENT_X - FACTS_LABEL,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, CONTENT_X + FACTS_LABEL, y + 16, "%s", value);
}

void game_info_ui_played (menu_t *menu, char *played, size_t played_size, char *last_played, size_t last_size) {
    played_text(menu, menu->load.rom_path ? path_get(menu->load.rom_path) : NULL, played, played_size, last_played, last_size);
}

int game_info_ui_score (menu_t *menu, char *out, size_t size) {
    if (!game_data_review_scores_shown()) {
        return -1;
    }
    const char *rom_path = menu->load.rom_path ? path_get(menu->load.rom_path) : NULL;
    bool hack = rom_path && games_filter_is_hack_path(menu, rom_path);
    int review = hack ? 0 : game_data_review_score(menu->load.rom_info.game_code);   /* a hack is not the game that was scored */
    if (review > 0) {
        snprintf(out, size, "%d.%d", review / 10, review % 10);
    } else {
        snprintf(out, size, "None");
    }
    return games_ui_review_style(review);
}

/* The save panel (save_peek.h) sits where the facts are, and the description
   starts under it; a description left with less than this isn't shown. */
#define PEEK_Y          (FACTS_LINE_Y - 2)
#define PEEK_GAP        (6)
#define DESC_LEAST      (60)
static page_layout_t peek_layout;

static const char *layout_names[GAME_INFO_LAYOUT_COUNT] = { "Box", "Hero" };

game_info_layout_t game_info_ui_layout (void) {
    int choice = options_get(OPTION_GAME_INFO_LAYOUT);
    return (choice >= 0 && choice < GAME_INFO_LAYOUT_COUNT) ? (game_info_layout_t) choice : GAME_INFO_LAYOUT_BOX;
}

const char *game_info_ui_layout_name (int choice) {
    return (choice >= 0 && choice < GAME_INFO_LAYOUT_COUNT) ? layout_names[choice] : "";
}

void game_info_ui_draw (menu_t *menu, component_boxart_t *art, const game_info_view_t *view) {
    rom_info_t *info = &menu->load.rom_info;
    surface_t *image = art_ready(art) ? art->image : NULL;

    bool hero = game_info_ui_layout() == GAME_INFO_LAYOUT_HERO;
    const page_layout_t *base = hero ? &hero_layout : &tabbed_layout;
    page_layout = base;
    fly_begin(menu);
    backdrop_update(menu->load.rom_path ? path_get(menu->load.rom_path) : NULL, image, view->front_picture);
    if (backdrop.buffer && !hero) {
        draw_backdrop(&backdrop);   /* Hero keeps the theme's background */
    }
    /* The clip goes with the front cover: on the game's other pictures it
       waits, and carries on when the front comes back. Hero: the cover (or
       the clip) flat and big, the cover's edges fading. */
    if (hero) {
        if (view->front_picture) {
            draw_cover_or_clip(image, view->clip);
        } else {
            draw_cover(image);
        }
    } else if (view->front_picture) {
        draw_box_or_clip(image, view->clip);
    } else {
        draw_cover(image);  /* the game's other pictures, flat (◀▶) */
    }
    game_info_tabs_draw_rail(X0, base->rail_y, X0 + base->rail_w, base->desc_y + base->desc_h);

    /* The genre, when it came out and who made it, above the title (Hero:
       under it, without the developer): the developer last, so a long name
       is what gets cut short, not the date. */
    const game_data_t *data = game_data_find(info->game_code);
    const char *genre = (data && data->genre[0]) ? data->genre : NULL;
    const char *author = (!base->maker_short && known(info->meta.author)) ? info->meta.author : NULL;
    if (genre || author || known(info->meta.release_date)) {
        char released[32] = "";
        if (known(info->meta.release_date)) {
            format_date(released, sizeof(released), info->meta.release_date);
        }
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = TITLE_WIDTH,
            .wrap = WRAP_ELLIPSES,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, TEXT_X, base->maker_y, "%s%s%s%s%s",
            genre ? genre : "",
            (genre && (released[0] || author)) ? " \xC2\xB7 " : "",
            released,
            (released[0] && author) ? " \xC2\xB7 " : "",
            author ? author : "");
    }

    if (view->logo) {
        draw_logo(view->logo);
    } else {
        draw_title(view->name);
    }

    /* Whether this copy is a known good dump (Card Prep's verified.txt). */
    const char *rom_path = menu->load.rom_path ? path_get(menu->load.rom_path) : NULL;
    bool hack = rom_path && games_filter_is_hack_path(menu, rom_path);
    dump_state_t dump = dump_check(rom_path, -1, hack);

    /* What the game works with: Hero keeps it under the title on every tab;
       Box shows it on Overview, where the other tabs' rows start. */
    if (hero) {
        draw_accessories(info, data, TEXT_X - 6, BADGES_Y, TEXT_X + TITLE_WIDTH);
    }
    if (game_info_tabs_current() != GAME_INFO_TAB_OVERVIEW) {
        game_info_tabs_draw_rows(CONTENT_X, base->rows_y, X1, DESC_Y + DESC_HEIGHT, panel_color());
    } else {
        if (!hero) {
            draw_accessories(info, data, TEXT_X - 6, BADGES_Y, X1);
        }

        int peek = save_peek_height();
        bool description_shown = true;
        if (peek > 0) {
            /* The save's files in the facts' place (Played and Players go to Details). */
            save_peek_draw(CONTENT_X, PEEK_Y, X1, panel_color());
            peek_layout = *base;
            peek_layout.desc_y = PEEK_Y + peek + PEEK_GAP;
            peek_layout.desc_h = base->desc_y + base->desc_h - peek_layout.desc_y;
            page_layout = &peek_layout;
            description_shown = peek_layout.desc_h >= DESC_LEAST;
        } else {
            /* Played: how often, how long, and when last. */
            char played[24], last_played[24], line[56];
            played_text(menu, rom_path, played, sizeof(played), last_played, sizeof(last_played));
            if (strcmp(played, "Never") == 0) {
                snprintf(line, sizeof(line), "Never");
            } else {
                snprintf(line, sizeof(line), "%s \xC2\xB7 %s", played, last_played);
            }
            draw_fact_line(0, "Played", line, STL_DEFAULT);

            /* Players: the count and how they play together, from the built-in
               table (game_data.c), else the game's metadata. Then the review
               score out of 10 (a hack is not the game that was scored). */
            char players[40];
            const char *together = game_data_players_text(data, false);
            if (together[0]) {
                snprintf(players, sizeof(players), "%s", together);
            } else if (info->meta.num_players > 1) {
                snprintf(players, sizeof(players), "1-%d", (int) info->meta.num_players);
            } else {
                snprintf(players, sizeof(players), "1");
            }
            draw_fact_line(1, "Players", players, STL_DEFAULT);
            if (game_data_review_scores_shown()) {
                int review = hack ? 0 : game_data_review_score(info->game_code);
                char score[24] = "Score: none";
                if (review > 0) {
                    snprintf(score, sizeof(score), "Score %d.%d", review / 10, review % 10);
                }
                rdpq_text_printf(&(rdpq_textparms_t) {
                    .width = X1 - CONTENT_X,
                    .align = ALIGN_RIGHT,
                    .wrap = WRAP_NONE,
                    .style_id = games_ui_review_style(review),
                }, FNT_DEFAULT, CONTENT_X, FACTS_LINE_Y + FACTS_LINE_STEP + 16, "%s", score);
            }
        }

        if (description_shown) {
            /* Description. This game's own switches are only mentioned when one
               of them is on, as badges along the bottom of the box. */
            bool switches = view->cheats || view->patches || view->clear_rdram;
            fill(DESC_X0, DESC_Y, DESC_X1, DESC_Y + DESC_HEIGHT, panel_color());
            if (game_info_tabs_inside()) {
                game_info_tabs_frame(DESC_X0, DESC_Y, DESC_X1, DESC_Y + DESC_HEIGHT);   /* ▲▼ scroll it */
            }
            bool note = (dump == DUMP_BAD) && DESC_HEIGHT >= 130;  /* an unverified copy: a row on Details, and the mark below (the mark only, under a tall save panel) */
            draw_description(view->description, DESC_HEIGHT - 30 - (switches ? DESC_SWITCHES : 0) - (note ? DESC_NOTE : 0));
            if (note) {
                rdpq_text_printf(&(rdpq_textparms_t) {
                    .width = DESC_X1 - DESC_X0 - (PAD * 2),
                    .height = DESC_NOTE,
                    .wrap = WRAP_WORD,
                    .style_id = STL_GRAY,
                }, FNT_DEFAULT, DESC_X0 + PAD, DESC_Y + DESC_HEIGHT - (switches ? DESC_SWITCHES : 0) - DESC_NOTE + 4, "%s",
                    "A bad dump: it may freeze or glitch. Find a copy that Card Prep verifies.");
            }
            if (switches) {
                int bx = DESC_X0 + PAD - 6;
                int by = DESC_Y + DESC_HEIGHT - DESC_SWITCHES - 2;
                if (view->cheats) bx = games_ui_badge(bx, by, "Cheats on", STL_ORANGE, true);
                if (view->patches) bx = games_ui_badge(bx, by, "Patches on", STL_ORANGE, true);
                if (view->clear_rdram) bx = games_ui_badge(bx, by, "Clears memory", STL_ORANGE, true);
            }
        }
        page_layout = base;
    }

    /* Button hints, in the same two rows as the Games screen, on the same
       dark band so they can be read over bright art. On the rail A opens
       the tab; inside it, A does the picked row (Saves, Cheats). */
    games_ui_hints_backdrop_draw();
    const char *a_hint = game_info_tabs_a_hint();
    int x = GAMES_UI_HINTS_X;
    if (a_hint) {
        x = games_ui_hint_draw(x, 0, "A", a_hint);
    }
    games_ui_hint_draw(x, 0, "B", game_info_tabs_b_hint());
    x = games_ui_hint_draw(GAMES_UI_HINTS_X, 1, "▲▼", game_info_tabs_updown_hint());
    games_ui_hint_draw(x, 1, "Z", "Options");
    games_ui_hint_right_draw(0, "START", "Play");
    games_ui_hint_right_draw(1, "◀▶", "Pictures");
    if (dump != DUMP_NONE) {
        games_ui_hint_mark_draw(0, dump, dump_check_label(dump),
            (dump == DUMP_VERIFIED) ? STL_GREEN : (dump == DUMP_BAD) ? STL_RED : STL_ORANGE);
    }
}

void game_info_ui_draw_page (menu_t *menu, component_boxart_t *art, const game_info_page_t *page) {
    surface_t *image = art_ready(art) ? art->image : NULL;

    page_layout = &classic_layout;
    fly_begin(menu);
    fact_boxes = 3;     /* not a game: no review score */
    backdrop_update(page->path, image, page->front_picture);
    if (backdrop.buffer) {
        draw_backdrop(&backdrop);
    }
    draw_cover(image);

    if (page->above && page->above[0]) {
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = TITLE_WIDTH,
            .wrap = WRAP_ELLIPSES,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, TEXT_X, MAKER_Y + 14, "%s", page->above);
    }
    draw_title(page->name);

    int x = X0 - 6;
    for (int i = 0; i < GAME_INFO_PAGE_BADGES && page->badges[i]; i++) {
        if (x < COVER_X - 120) {
            x = games_ui_badge(x, BADGES_Y, page->badges[i], page->badge_styles[i], true);
        }
    }

    draw_played(menu, page->path);
    draw_fact_styled(2, page->fact_caption ? page->fact_caption : "", page->fact_value ? page->fact_value : "", page->fact_style);

    fill(X0, DESC_Y, X1, DESC_Y + DESC_HEIGHT, panel_color());
    draw_description((page->description && page->description[0]) ? page->description : "No description available.", DESC_HEIGHT - 30);

    games_ui_hints_backdrop_draw();
    x = games_ui_hint_draw(GAMES_UI_HINTS_X, 0, "A", page->a_hint ? page->a_hint : "Play");
    games_ui_hint_draw(x, 0, "B", "Back");
    x = GAMES_UI_HINTS_X;
    if (page->r_hint) {
        x = games_ui_hint_draw(x, 1, "R", page->r_hint);
    }
    if (page->z_hint) {
        games_ui_hint_draw(x, 1, "Z", page->z_hint);
    }
    if (page->start_hint) {
        games_ui_hint_right_draw(0, "START", page->start_hint);
    }
    if (page->pictures) {
        games_ui_hint_right_draw(1, "◀▶", "Pictures");
    }
}

void game_info_ui_format_date (char *out, size_t size, const char *text) {
    format_date(out, size, text);
}
