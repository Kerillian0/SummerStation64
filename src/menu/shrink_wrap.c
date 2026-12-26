#include <math.h>
#include <libdragon.h>

#include "shrink_wrap.h"
#include "cover_list.h"
#include "game_index.h"
#include "menu_features.h"
#include "play_stats.h"
#include "utils/fs.h"

/* The light across the plastic, as drawn on the PC first
   (summerstation-notes/shrink-wrap/mock.py, look B): bands leaning the
   same way, each brightest along its middle and fading out at its edges.
   Where it starts along the top (0 the left edge, 1 the right), how wide,
   and how strong (0-1). */
typedef struct { float start; float width; float strength; } band_t;
static const band_t BANDS[] = {
    { 0.22f, 0.20f, 0.41f },
    { 0.50f, 0.06f, 0.35f },
    { 0.95f, 0.10f, 0.24f },
};
#define RIM         (0.55f)     /* the bright edge round the plastic */
#define RIM_PX      (2.0f)      /* 2 px: one line of a 240p picture */

/* The folds: short lines from one edge to another, near two corners
   (in the cover's own 0-1 space), and how strong. */
typedef struct { float u0, v0, u1, v1; float strength; } crease_t;
static const crease_t CREASES[] = {
    { 0.852f, 0.0f, 1.0f, 0.161f, 0.47f },
    { 0.807f, 0.0f, 1.0f, 0.218f, 0.24f },
    { 0.0f, 0.855f, 0.080f, 1.0f, 0.35f },
};

bool shrink_wrap_wanted (menu_t *menu, int index) {
    const cover_list_t *covers = cover_list_current(menu);
    if (index < 0 || index >= covers->entries) {
        return false;
    }
    const entry_t *entry = &covers->list[index];
    if ((entry->type != ENTRY_TYPE_ROM && entry->type != ENTRY_TYPE_DISK)) {
        return false;
    }
    path_t *path = covers->path(menu, index);   /* the list knows where its games are: Recent and Favorites keep only the file's name */
    /* -1: on the card since the first run (or no clock): not a new game */
    bool wrapped = game_index_added_days(path_get(path), entry->size) >= 0 && play_stats_get(path_get(path), NULL) == 0;
    path_free(path);
    return wrapped;
}

bool shrink_wrap_wanted_path (const char *path) {
    if (!path || !features_enabled(FEATURE_SHRINK_WRAP)) {
        return false;
    }
    /* size 0: matched by name alone (a replaced file was noted again when its list was read) */
    return game_index_added_days(path, 0) >= 0 && play_stats_get(path, NULL) == 0;
}

/* The light and the folds, drawn once into a small grey picture (3 KB,
   on first use): each cover then takes it stretched over it in one draw.
   Drawn as triangles per cover instead, the wrap cost 12 ms of the chip and
   as much of the processor on a grid of covers (2026-12-22): it was the
   number of shapes, not their pixels. A grey (I8) picture's brightness is
   also how strongly it mixes toward white. */
#define TEX_W       (64)
#define TEX_H       (48)
#define TEX_LEAN    (0.43f)     /* a band moves 0.6 cover heights left from top to bottom: on an N64 box (0.72 as tall as wide), 0.43 widths */

static surface_t texture;
static bool texture_made = false;

static float band_light (float u, float v) {
    float x = u + TEX_LEAN * v;     /* where along the top this point's band line starts */
    float most = 0.0f;
    for (int i = 0; i < (int) (sizeof(BANDS) / sizeof(BANDS[0])); i++) {
        const band_t *b = &BANDS[i];
        float half = b->width / 2;
        float d = fabsf(x - (b->start + half));
        if (d < half) {
            float light = b->strength * (1.0f - d / half);
            most = (light > most) ? light : most;
        }
    }
    return most;
}

static float crease_light (float u, float v) {
    float most = 0.0f;
    for (int i = 0; i < (int) (sizeof(CREASES) / sizeof(CREASES[0])); i++) {
        const crease_t *f = &CREASES[i];
        /* distance in texels from the fold's line */
        float ax = f->u0 * TEX_W, ay = f->v0 * TEX_H, bx = f->u1 * TEX_W, by = f->v1 * TEX_H;
        float px = u * TEX_W, py = v * TEX_H;
        float dx = bx - ax, dy = by - ay;
        float t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
        t = (t < 0) ? 0 : (t > 1) ? 1 : t;
        float ex = ax + dx * t - px, ey = ay + dy * t - py;
        float d = sqrtf(ex * ex + ey * ey);
        if (d < 1.0f) {
            float light = f->strength * (1.0f - d);
            most = (light > most) ? light : most;
        }
    }
    return most;
}

static bool texture_ready (void) {
    if (texture_made) {
        return true;
    }
    texture = surface_alloc(FMT_I8, TEX_W, TEX_H);
    if (!texture.buffer) {
        return false;
    }
    uint8_t *pixels = texture.buffer;
    for (int y = 0; y < TEX_H; y++) {
        for (int x = 0; x < TEX_W; x++) {
            float u = (x + 0.5f) / TEX_W, v = (y + 0.5f) / TEX_H;
            float light = band_light(u, v);
            float fold = crease_light(u, v);
            light = (fold > light) ? fold : light;
            pixels[y * texture.stride + x] = (uint8_t) (light * 255.0f + 0.5f);
        }
    }
    data_cache_hit_writeback(texture.buffer, texture.stride * TEX_H);
    texture_made = true;
    return true;
}

/* White, mixed in by the picture's brightness times the cover's own alpha. */
static void light_mode (float k) {
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (TEX0,0,PRIM,0)));
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);   /* a see-through mix toward white: an adding blend would wrap to black */
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    rdpq_set_prim_color(RGBA32(0xFF, 0xFF, 0xFF, (uint8_t) (k * 255.0f)));
}

/* A point of the cover (u across, v down, both 0-1) on the screen: the four
   corners mixed by how near each one is. */
static void place (const float c[4][2], float u, float v, float *x, float *y) {
    float tl = (1 - u) * (1 - v), tr = u * (1 - v), br = u * v, bl = (1 - u) * v;
    *x = c[0][0] * tl + c[1][0] * tr + c[2][0] * br + c[3][0] * bl;
    *y = c[0][1] * tl + c[1][1] * tr + c[2][1] * br + c[3][1] * bl;
}

/* A line across the cover from (u0, v0) to (u1, v1), `px` wide on the screen (two shaded triangles). */
static void line (const float c[4][2], float u0, float v0, float u1, float v1, float px, float strength) {
    float x0, y0, x1, y1;
    place(c, u0, v0, &x0, &y0);
    place(c, u1, v1, &x1, &y1);
    float dx = x1 - x0, dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    if (length < 0.5f) {
        return;
    }
    float nx = -dy / length * px / 2, ny = dx / length * px / 2;
    float a[6] = { x0 + nx, y0 + ny, 1, 1, 1, strength };
    float b[6] = { x1 + nx, y1 + ny, 1, 1, 1, strength };
    float d[6] = { x1 - nx, y1 - ny, 1, 1, 1, strength };
    float e[6] = { x0 - nx, y0 - ny, 1, 1, 1, strength };
    rdpq_triangle(&TRIFMT_SHADE, a, b, d);
    rdpq_triangle(&TRIFMT_SHADE, a, d, e);
}

void shrink_wrap_draw (const float c[4][2], int alpha) {
    if (alpha <= 0 || !texture_ready()) {
        return;
    }
    float k = (alpha > 255 ? 255 : alpha) / 255.0f;
    float wide = sqrtf((c[1][0] - c[0][0]) * (c[1][0] - c[0][0]) + (c[1][1] - c[0][1]) * (c[1][1] - c[0][1]));
    float tall = sqrtf((c[3][0] - c[0][0]) * (c[3][0] - c[0][0]) + (c[3][1] - c[0][1]) * (c[3][1] - c[0][1]));
    if (wide < 4.0f || tall < 4.0f) {
        return;
    }

    rdpq_mode_push();
        /* The picture on the four corners: two triangles. */
        light_mode(k);
        rdpq_tex_upload(TILE0, &texture, NULL);
        float tl[5] = { c[0][0], c[0][1], 0, 0, 1 };
        float tr[5] = { c[1][0], c[1][1], TEX_W, 0, 1 };
        float br[5] = { c[2][0], c[2][1], TEX_W, TEX_H, 1 };
        float bl[5] = { c[3][0], c[3][1], 0, TEX_H, 1 };
        rdpq_triangle(&TRIFMT_TEX, tl, tr, br);
        rdpq_triangle(&TRIFMT_TEX, tl, br, bl);

        /* The rim, just inside the cover's edges. */
        rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
        float ru = RIM_PX / wide, rv = RIM_PX / tall, rim = RIM * k;
        line(c, 0, rv / 2, 1, rv / 2, RIM_PX, rim);
        line(c, 0, 1 - rv / 2, 1, 1 - rv / 2, RIM_PX, rim);
        line(c, ru / 2, rv, ru / 2, 1 - rv, RIM_PX, rim);
        line(c, 1 - ru / 2, rv, 1 - ru / 2, 1 - rv, RIM_PX, rim);
    rdpq_mode_pop();
}

/* ---------- the peel ---------- */

/* The lifted sheet: whitest along the fold, fainter towards its far end;
   the fold itself a bright line. Kept inside 0.015..0.985 (shaded ramps). */
#define FLAP_NEAR   (0.50f)
#define FLAP_FAR    (0.22f)
#define FOLD        (0.85f)
#define FLAP_FADE   (0.70f)     /* from here on (of t) the sheet fades as it leaves */

/* The cover's square (u, v 0-1) cut by the fold u + v = s: the part beyond
   it (`beyond`, still on) or before it (lifted). Up to 5 corners. */
static int square_cut (float s, bool beyond, float out[5][2]) {
    static const float sq[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    int n = 0;
    for (int i = 0; i < 4; i++) {
        const float *a = sq[i], *b = sq[(i + 1) % 4];
        float fa = a[0] + a[1] - s, fb = b[0] + b[1] - s;
        if (!beyond) {
            fa = -fa;
            fb = -fb;
        }
        if (fa >= 0) {
            out[n][0] = a[0];
            out[n][1] = a[1];
            n++;
        }
        if ((fa >= 0) != (fb >= 0)) {
            float k = fa / (fa - fb);
            out[n][0] = a[0] + (b[0] - a[0]) * k;
            out[n][1] = a[1] + (b[1] - a[1]) * k;
            n++;
        }
    }
    return n;
}

/* A rim line, only the part still under the wrap (u + v >= s). */
static void rim_cut (const float c[4][2], float u0, float v0, float u1, float v1, float s, float strength) {
    float f0 = u0 + v0 - s, f1 = u1 + v1 - s;
    if (f0 < 0 && f1 < 0) {
        return;
    }
    if (f0 < 0 || f1 < 0) {
        float k = f0 / (f0 - f1);
        float um = u0 + (u1 - u0) * k, vm = v0 + (v1 - v0) * k;
        if (f0 < 0) {
            u0 = um;
            v0 = vm;
        } else {
            u1 = um;
            v1 = vm;
        }
    }
    line(c, u0, v0, u1, v1, RIM_PX, strength);
}

void shrink_wrap_peel_draw (const float c[4][2], float t) {
    t = (t < 0.0f) ? 0.0f : t;
    if (t >= 1.0f || !texture_ready()) {
        return;
    }
    float wide = sqrtf((c[1][0] - c[0][0]) * (c[1][0] - c[0][0]) + (c[1][1] - c[0][1]) * (c[1][1] - c[0][1]));
    float tall = sqrtf((c[3][0] - c[0][0]) * (c[3][0] - c[0][0]) + (c[3][1] - c[0][1]) * (c[3][1] - c[0][1]));
    if (wide < 4.0f || tall < 4.0f) {
        return;
    }
    float s = 2.0f * t;     /* the fold, from the top-left corner (0) to the bottom-right (2) */
    float poly[5][2];

    rdpq_mode_push();
        /* What is still on: the picture over that part, a fan of triangles. */
        light_mode(1.0f);
        rdpq_tex_upload(TILE0, &texture, NULL);
        int n = square_cut(s, true, poly);
        float v[5][5];
        for (int i = 0; i < n; i++) {
            place(c, poly[i][0], poly[i][1], &v[i][0], &v[i][1]);
            v[i][2] = poly[i][0] * TEX_W;
            v[i][3] = poly[i][1] * TEX_H;
            v[i][4] = 1;
        }
        for (int i = 1; i + 1 < n; i++) {
            rdpq_triangle(&TRIFMT_TEX, v[0], v[i], v[i + 1]);
        }

        rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
        float ru = RIM_PX / wide, rv = RIM_PX / tall;
        rim_cut(c, 0, rv / 2, 1, rv / 2, s, RIM);
        rim_cut(c, 0, 1 - rv / 2, 1, 1 - rv / 2, s, RIM);
        rim_cut(c, ru / 2, rv, ru / 2, 1 - rv, s, RIM);
        rim_cut(c, 1 - ru / 2, rv, 1 - ru / 2, 1 - rv, s, RIM);

        /* The lifted part, folded back over the fold line: (u, v) lands on
           (s - v, s - u). It may reach past the cover's edges, as the real
           sheet would. */
        float fade = (t <= FLAP_FADE) ? 1.0f : 1.0f - (t - FLAP_FADE) / (1.0f - FLAP_FADE);
        n = square_cut(s, false, poly);
        if (n >= 3 && fade > 0.02f) {
            float f[5][6];
            for (int i = 0; i < n; i++) {
                float d = s - poly[i][0] - poly[i][1];     /* how far from the fold */
                d = (d > 1.0f) ? 1.0f : d;
                place(c, s - poly[i][1], s - poly[i][0], &f[i][0], &f[i][1]);
                f[i][2] = f[i][3] = f[i][4] = 1.0f;
                f[i][5] = (FLAP_NEAR + (FLAP_FAR - FLAP_NEAR) * d) * fade;
                f[i][5] = (f[i][5] < 0.015f) ? 0.015f : f[i][5];
            }
            for (int i = 1; i + 1 < n; i++) {
                rdpq_triangle(&TRIFMT_SHADE, f[0], f[i], f[i + 1]);
            }
        }

        /* The fold. */
        if (s > 0.0f && s < 2.0f) {
            if (s <= 1.0f) {
                line(c, s, 0, 0, s, RIM_PX, FOLD * fade);
            } else {
                line(c, 1, s - 1, s - 1, 1, RIM_PX, FOLD * fade);
            }
        }
    rdpq_mode_pop();
}

void shrink_wrap_draw_rect (float x0, float y0, float w, float h, int alpha) {
    if (alpha <= 0 || w < 4.0f || h < 4.0f || !texture_ready()) {
        return;
    }
    float k = (alpha > 255 ? 255 : alpha) / 255.0f;
    rdpq_mode_push();
        light_mode(k);
        rdpq_tex_blit(&texture, x0, y0, &(rdpq_blitparms_t) { .scale_x = w / TEX_W, .scale_y = h / TEX_H });

        /* The rim: four plain strips. */
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
        rdpq_set_prim_color(RGBA32(0xFF, 0xFF, 0xFF, (uint8_t) (RIM * k * 255.0f)));
        float x1 = x0 + w, y1 = y0 + h;
        rdpq_fill_rectangle(x0, y0, x1, y0 + RIM_PX);
        rdpq_fill_rectangle(x0, y1 - RIM_PX, x1, y1);
        rdpq_fill_rectangle(x0, y0 + RIM_PX, x0 + RIM_PX, y1 - RIM_PX);
        rdpq_fill_rectangle(x1 - RIM_PX, y0 + RIM_PX, x1, y1 - RIM_PX);
    rdpq_mode_pop();
}
