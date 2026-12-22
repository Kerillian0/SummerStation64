#include <libdragon.h>

#include "shrink_wrap.h"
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
#define LEAN        (0.6f)      /* a band moves this many cover heights left from top to bottom */
#define RIM         (0.55f)     /* the bright edge round the plastic */
#define RIM_PX      (2.0f)      /* 2 px: one line of a 240p picture */
#define FADED       (0.02f)     /* "clear": a shade ramp must not reach 0 or 1 (it can overshoot and wrap) */

/* The folds: short lines from one edge to another, near two corners
   (in the cover's own 0-1 space), and how strong. */
typedef struct { float u0, v0, u1, v1; float strength; } crease_t;
static const crease_t CREASES[] = {
    { 0.852f, 0.0f, 1.0f, 0.161f, 0.47f },
    { 0.807f, 0.0f, 1.0f, 0.218f, 0.24f },
    { 0.0f, 0.855f, 0.080f, 1.0f, 0.35f },
};

bool shrink_wrap_wanted (menu_t *menu, entry_t *entry) {
    if (!entry || (entry->type != ENTRY_TYPE_ROM && entry->type != ENTRY_TYPE_DISK)) {
        return false;
    }
    path_t *path = path_clone_push(menu->browser.directory, entry->name);
    /* -1: on the card since the first run (or no clock): not a new game */
    bool wrapped = game_index_added_days(path_get(path), entry->size) >= 0 && play_stats_get(path_get(path), NULL) == 0;
    path_free(path);
    return wrapped;
}

/* A point of the cover (u across, v down, both 0-1) on the screen: the four
   corners mixed by how near each one is. */
static void place (const float c[4][2], float u, float v, float *x, float *y) {
    float tl = (1 - u) * (1 - v), tr = u * (1 - v), br = u * v, bl = (1 - u) * v;
    *x = c[0][0] * tl + c[1][0] * tr + c[2][0] * br + c[3][0] * bl;
    *y = c[0][1] * tl + c[1][1] * tr + c[2][1] * br + c[3][1] * bl;
}

typedef struct { float u, v, a; } point_t;

/* Keep the part of a shape on one side of u = edge (keep_above: u >= edge),
   the strength carried along where it is cut. */
static int clip_u (const point_t *in, int n, point_t *out, float edge, bool keep_above) {
    int count = 0;
    for (int i = 0; i < n; i++) {
        const point_t *p = &in[i];
        const point_t *q = &in[(i + 1) % n];
        bool p_in = keep_above ? (p->u >= edge) : (p->u <= edge);
        bool q_in = keep_above ? (q->u >= edge) : (q->u <= edge);
        if (p_in) {
            out[count++] = *p;
        }
        if (p_in != q_in) {
            float t = (edge - p->u) / (q->u - p->u);
            out[count++] = (point_t) { edge, p->v + (q->v - p->v) * t, p->a + (q->a - p->a) * t };
        }
    }
    return count;
}

/* A four-cornered patch of the cover, cut to the cover's sides, drawn white
   with its corners' strengths (shaded triangles, see-through). */
static void patch (const float c[4][2], const point_t quad[4], float alpha) {
    point_t a[8], b[8];
    int n = clip_u(quad, 4, a, 0.0f, true);
    n = clip_u(a, n, b, 1.0f, false);
    if (n < 3) {
        return;
    }
    float v[8][6];
    for (int i = 0; i < n; i++) {
        place(c, b[i].u, b[i].v, &v[i][0], &v[i][1]);
        v[i][2] = v[i][3] = v[i][4] = 1.0f;
        float s = b[i].a * alpha;
        v[i][5] = (s < FADED) ? FADED : s;
    }
    for (int i = 1; i + 1 < n; i++) {
        rdpq_triangle(&TRIFMT_SHADE, v[0], v[i], v[i + 1]);
    }
}

/* A line across the cover from (u0, v0) to (u1, v1), `px` wide on the screen. */
static void line (const float c[4][2], float u0, float v0, float u1, float v1, float px, float strength, float alpha) {
    float x0, y0, x1, y1;
    place(c, u0, v0, &x0, &y0);
    place(c, u1, v1, &x1, &y1);
    float dx = x1 - x0, dy = y1 - y0;
    float length = sqrtf(dx * dx + dy * dy);
    if (length < 0.5f) {
        return;
    }
    float nx = -dy / length * px / 2, ny = dx / length * px / 2;
    float s = strength * alpha;
    float a[6] = { x0 + nx, y0 + ny, 1, 1, 1, s };
    float b[6] = { x1 + nx, y1 + ny, 1, 1, 1, s };
    float d[6] = { x1 - nx, y1 - ny, 1, 1, 1, s };
    float e[6] = { x0 - nx, y0 - ny, 1, 1, 1, s };
    rdpq_triangle(&TRIFMT_SHADE, a, b, d);
    rdpq_triangle(&TRIFMT_SHADE, a, d, e);
}

void shrink_wrap_draw (const float c[4][2], int alpha) {
    if (alpha <= 0) {
        return;
    }
    float k = (alpha > 255 ? 255 : alpha) / 255.0f;

    /* How far a band leans, in the cover's widths: LEAN heights. */
    float wide = sqrtf((c[1][0] - c[0][0]) * (c[1][0] - c[0][0]) + (c[1][1] - c[0][1]) * (c[1][1] - c[0][1]));
    float tall = sqrtf((c[3][0] - c[0][0]) * (c[3][0] - c[0][0]) + (c[3][1] - c[0][1]) * (c[3][1] - c[0][1]));
    if (wide < 4.0f || tall < 4.0f) {
        return;
    }
    float lean = LEAN * tall / wide;

    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);   /* a see-through mix toward white: an adding blend would wrap to black */
        rdpq_mode_dithering(DITHER_BAYER_NONE);

        /* Each band in two halves: clear at its edge, strongest in the middle. */
        for (int i = 0; i < (int) (sizeof(BANDS) / sizeof(BANDS[0])); i++) {
            const band_t *b = &BANDS[i];
            float l = b->start, m = b->start + b->width / 2, r = b->start + b->width;
            point_t left[4] = { { l, 0, 0 }, { m, 0, b->strength }, { m - lean, 1, b->strength }, { l - lean, 1, 0 } };
            point_t right[4] = { { m, 0, b->strength }, { r, 0, 0 }, { r - lean, 1, 0 }, { m - lean, 1, b->strength } };
            patch(c, left, k);
            patch(c, right, k);
        }

        /* The rim, just inside the cover's edges. */
        float ru = RIM_PX / wide, rv = RIM_PX / tall;
        line(c, 0, rv / 2, 1, rv / 2, RIM_PX, RIM, k);
        line(c, 0, 1 - rv / 2, 1, 1 - rv / 2, RIM_PX, RIM, k);
        line(c, ru / 2, rv, ru / 2, 1 - rv, RIM_PX, RIM, k);
        line(c, 1 - ru / 2, rv, 1 - ru / 2, 1 - rv, RIM_PX, RIM, k);

        for (int i = 0; i < (int) (sizeof(CREASES) / sizeof(CREASES[0])); i++) {
            const crease_t *f = &CREASES[i];
            line(c, f->u0, f->v0, f->u1, f->v1, 2.0f, f->strength, k);
        }
    rdpq_mode_pop();
}

void shrink_wrap_draw_rect (float x0, float y0, float w, float h, int alpha) {
    const float c[4][2] = { { x0, y0 }, { x0 + w, y0 }, { x0 + w, y0 + h }, { x0, y0 + h } };
    shrink_wrap_draw(c, alpha);
}
