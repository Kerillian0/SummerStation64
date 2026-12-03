#include <math.h>
#include <stdlib.h>
#include <libdragon.h>

#include "bg_effect.h"
#include "overlay.h"
#include "safe_mode.h"
#include "theme.h"

#define AURORA_COLUMNS  (20)

/* One corner: x, y, then r, g, b, a (0-1) for the chip. */
static void corner (float *v, float x, float y, float r, float g, float b, float a) {
    v[0] = x;
    v[1] = y;
    v[2] = r;
    v[3] = g;
    v[4] = b;
    v[5] = a;
}

static void aurora_draw (int bright) {
    float t = get_ticks_ms() / 1000.0f;
    float w = display_get_width();
    float k = bright / 255.0f;
    /* Each column: where the bright lower edge is, how tall the rays are, its color and strength. */
    float x[AURORA_COLUMNS + 1], edge[AURORA_COLUMNS + 1], top[AURORA_COLUMNS + 1], low[AURORA_COLUMNS + 1];
    float red[AURORA_COLUMNS + 1], green[AURORA_COLUMNS + 1], blue[AURORA_COLUMNS + 1], strength[AURORA_COLUMNS + 1];
    for (int i = 0; i <= AURORA_COLUMNS; i++) {
        float px = w * i / AURORA_COLUMNS;
        x[i] = px;
        edge[i] = 96.0f + 20.0f * sinf(px * 0.009f + t * 0.25f) + 10.0f * sinf(px * 0.021f - t * 0.4f);
        float tall = 62.0f + 22.0f * sinf(px * 0.013f + t * 0.33f);
        top[i] = edge[i] - tall;
        low[i] = edge[i] + 10.0f;
        /* Green to teal to violet along the curtain, drifting. */
        float m = 0.5f + 0.5f * sinf(px * 0.006f + t * 0.15f);
        red[i] = (0.25f + 0.40f * m) * k;
        green[i] = (1.00f - 0.55f * m) * k;
        blue[i] = (0.60f + 0.40f * m) * k;
        strength[i] = 0.42f * (0.6f + 0.4f * sinf(px * 0.017f + t * 0.5f));
    }
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    for (int i = 0; i < AURORA_COLUMNS; i++) {
        int j = i + 1;
        float a[6], b[6], c[6], d[6];
        /* The rays: clear at the top, the color at the edge. */
        corner(a, x[i], top[i], red[i], green[i], blue[i], 0.0f);
        corner(b, x[j], top[j], red[j], green[j], blue[j], 0.0f);
        corner(c, x[j], edge[j], red[j], green[j], blue[j], strength[j]);
        corner(d, x[i], edge[i], red[i], green[i], blue[i], strength[i]);
        rdpq_triangle(&TRIFMT_SHADE, a, b, c);
        rdpq_triangle(&TRIFMT_SHADE, a, c, d);
        /* The lower edge: from the color to clear in a few pixels. */
        corner(a, x[i], low[i], red[i], green[i], blue[i], 0.0f);
        corner(b, x[j], low[j], red[j], green[j], blue[j], 0.0f);
        rdpq_triangle(&TRIFMT_SHADE, d, c, b);
        rdpq_triangle(&TRIFMT_SHADE, d, b, a);
    }
}

/* ---------- the synthwave horizon ---------- */

#define HORIZON_Y       (280)       /* just under the covers' bottom edge (260) */
#define SUN_RADIUS      (170.0f)    /* wide enough to glow out between the covers; Folders shows it whole */
#define SUN_SLICES      (36)
#define GRID_SPEED      (0.45f)     /* grid lines passed a second */

static sprite_t *palm = NULL;

static float mixf (float a, float b, float t) {
    return a + (b - a) * t;
}

/* The sun: horizontal slices of a circle from its top down to the horizon,
   yellow to orange to magenta, with gaps cut across its lower half that get
   taller toward the horizon. Solid, so cheap. */
static void sun_draw (float k) {
    float w = display_get_width();
    float cx = w / 2.0f, cy = HORIZON_Y + 8.0f, top = cy - SUN_RADIUS;
    static const float stops[3][3] = { { 1.00f, 0.88f, 0.29f }, { 1.00f, 0.54f, 0.24f }, { 1.00f, 0.24f, 0.54f } };
    for (int i = 0; i < SUN_SLICES; i++) {
        float y0 = top + (HORIZON_Y - top) * i / SUN_SLICES;
        float y1 = top + (HORIZON_Y - top) * (i + 1) / SUN_SLICES;
        float mid = (y0 + y1) / 2.0f;
        float down = (mid - top) / (HORIZON_Y - top);      /* 0 at its top, 1 at the horizon */
        if (down > 0.5f) {
            /* The bands: every other slice in the lower half loses its lower part, more toward the horizon. */
            float gap = (down - 0.5f) * 2.0f;
            if (i % 2) {
                y0 = mixf(y0, y1, 0.15f + 0.8f * gap);
            }
        }
        float half0 = sqrtf(fmaxf(0.0f, SUN_RADIUS * SUN_RADIUS - (y0 - cy) * (y0 - cy)));
        float half1 = sqrtf(fmaxf(0.0f, SUN_RADIUS * SUN_RADIUS - (y1 - cy) * (y1 - cy)));
        float c0[3], c1[3];
        for (int ch = 0; ch < 3; ch++) {
            float t0 = (y0 - top) / (HORIZON_Y - top), t1 = (y1 - top) / (HORIZON_Y - top);
            c0[ch] = (t0 < 0.5f ? mixf(stops[0][ch], stops[1][ch], t0 * 2.0f) : mixf(stops[1][ch], stops[2][ch], t0 * 2.0f - 1.0f)) * k;
            c1[ch] = (t1 < 0.5f ? mixf(stops[0][ch], stops[1][ch], t1 * 2.0f) : mixf(stops[1][ch], stops[2][ch], t1 * 2.0f - 1.0f)) * k;
        }
        float a[6], b[6], c[6], d[6];
        corner(a, cx - half0, y0, c0[0], c0[1], c0[2], 1.0f);
        corner(b, cx + half0, y0, c0[0], c0[1], c0[2], 1.0f);
        corner(c, cx + half1, y1, c1[0], c1[1], c1[2], 1.0f);
        corner(d, cx - half1, y1, c1[0], c1[1], c1[2], 1.0f);
        rdpq_triangle(&TRIFMT_SHADE, a, b, c);
        rdpq_triangle(&TRIFMT_SHADE, a, c, d);
    }
}

static void horizon_draw (int bright) {
    float k = bright / 255.0f;
    float w = display_get_width(), h = display_get_height();
    const theme_t *t = theme_get();
    float accent[3] = { t->accent.r / 255.0f * k, t->accent.g / 255.0f * k, t->accent.b / 255.0f * k };
    /* The ground: the theme's second color made very dark, darker still toward the bottom. */
    float g_top[3] = { t->color2.r / 255.0f * 0.30f * k + 0.03f * k, t->color2.g / 255.0f * 0.30f * k, t->color2.b / 255.0f * 0.30f * k + 0.05f * k };
    float g_low[3] = { g_top[0] * 0.25f, g_top[1] * 0.25f, g_top[2] * 0.25f };

    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    sun_draw(k);

    float a[6], b[6], c[6], d[6];
    corner(a, 0, HORIZON_Y, g_top[0], g_top[1], g_top[2], 1.0f);
    corner(b, w, HORIZON_Y, g_top[0], g_top[1], g_top[2], 1.0f);
    corner(c, w, h, g_low[0], g_low[1], g_low[2], 1.0f);
    corner(d, 0, h, g_low[0], g_low[1], g_low[2], 1.0f);
    rdpq_triangle(&TRIFMT_SHADE, a, b, c);
    rdpq_triangle(&TRIFMT_SHADE, a, c, d);

    /* The grid's long lines, meeting at the middle of the horizon: dark there, the accent at the bottom. */
    float ground = h - HORIZON_Y;
    for (int i = -9; i <= 9; i++) {
        float xb = w / 2.0f + i * 96.0f;
        float half = 1.5f;
        corner(a, w / 2.0f + i * 1.2f - 0.5f, HORIZON_Y, g_top[0], g_top[1], g_top[2], 1.0f);
        corner(b, w / 2.0f + i * 1.2f + 0.5f, HORIZON_Y, g_top[0], g_top[1], g_top[2], 1.0f);
        corner(c, xb + half, h, accent[0], accent[1], accent[2], 1.0f);
        corner(d, xb - half, h, accent[0], accent[1], accent[2], 1.0f);
        rdpq_triangle(&TRIFMT_SHADE, a, b, c);
        rdpq_triangle(&TRIFMT_SHADE, a, c, d);
    }
    /* The cross lines, coming toward you; closer ones lower, brighter and thicker. */
    float phase = fmodf(get_ticks_ms() / 1000.0f * GRID_SPEED, 1.0f);
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    for (int j = 0; j < 14; j++) {
        float depth = j + 1.0f - phase;
        float y = HORIZON_Y + ground * 1.2f / (depth + 1.2f);
        if (y >= h || y <= HORIZON_Y + 1.0f) {
            continue;
        }
        float near = (y - HORIZON_Y) / ground;    /* 0 at the horizon, 1 at the bottom */
        float thick = (near > 0.5f) ? 3.0f : 2.0f;
        float r = mixf(g_top[0], accent[0], near), g = mixf(g_top[1], accent[1], near), bl = mixf(g_top[2], accent[2], near);
        rdpq_set_prim_color(RGBA32((uint8_t) (r * 255.0f), (uint8_t) (g * 255.0f), (uint8_t) (bl * 255.0f), 0xFF));
        int y0 = ((int) y) & ~1;    /* even rows: steady on 240p */
        rdpq_fill_rectangle(0, y0, w, y0 + (int) thick);
    }

    if (t->palms) {
        if (!palm) {
            palm = sprite_load("rom:/menu/sprites/palm.sprite");
        }
        if (palm) {
            /* Dark against the sun's glow: the ground's color, a little purple. */
            rdpq_set_mode_standard();
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
            rdpq_mode_filter(FILTER_BILINEAR);
            rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (TEX0,0,PRIM,0)));
            rdpq_set_prim_color(RGBA32((uint8_t) (g_low[0] * 255.0f), (uint8_t) (g_low[1] * 255.0f), (uint8_t) (g_low[2] * 255.0f + 6.0f * k), 0xFF));
            static const float spots[4][3] = { { 64, 2.4f, 0 }, { 128, 1.7f, 0 }, { -64, 2.4f, 1 }, { -136, 1.9f, 1 } };
            for (int i = 0; i < 4; i++) {
                float px = (spots[i][0] > 0) ? spots[i][0] : w + spots[i][0];
                rdpq_sprite_blit(palm, px, HORIZON_Y + 14.0f, &(rdpq_blitparms_t) {
                    .cx = palm->width / 2, .cy = palm->height,
                    .scale_x = spots[i][1], .scale_y = spots[i][1],
                    .flip_x = spots[i][2] > 0,
                });
            }
        }
    }
}

/* ---------- the starfield ---------- */

#define STARS           (64)
#define STAR_SPEED      (0.16f)     /* depth crossed a second (from 1, far, to 0.06, at your nose) */
#define STAR_NEAREST    (0.06f)
#define STAR_FOV        (230.0f)    /* pixels for one unit across at depth 1 */
#define STAR_TAIL       (0.05f)     /* the streak: from this much further away to where it is */

static struct { float x, y, z; } stars[STARS];
static bool stars_made = false;
static uint32_t stars_moved_at = 0;
static uint32_t star_seed = 0x9E3779B9;

static float star_rnd (void) {
    star_seed ^= star_seed << 13;
    star_seed ^= star_seed >> 17;
    star_seed ^= star_seed << 5;
    return (star_seed & 0xFFFFFF) / (float) 0x1000000;
}

static void star_new (int i, bool anywhere) {
    stars[i].x = (star_rnd() * 2.0f - 1.0f) * 1.6f;
    stars[i].y = (star_rnd() * 2.0f - 1.0f) * 1.2f;
    stars[i].z = anywhere ? STAR_NEAREST + star_rnd() * (1.0f - STAR_NEAREST) : 1.0f;
}

static void starfield_draw (int bright) {
    float w = display_get_width(), h = display_get_height();
    float cx = w / 2.0f, cy = h / 2.0f;
    uint32_t now = get_ticks_ms();
    if (!stars_made) {
        for (int i = 0; i < STARS; i++) {
            star_new(i, true);
        }
        stars_made = true;
        stars_moved_at = now;
    }
    float dt = (float) (uint32_t) (now - stars_moved_at) / 1000.0f;
    stars_moved_at = now;
    if (dt > 0.25f) {
        dt = 0.0f;  /* back from another screen: carry on, don't jump */
    }
    float k = bright / 255.0f;
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    for (int i = 0; i < STARS; i++) {
        stars[i].z -= STAR_SPEED * dt;
        if (stars[i].z < STAR_NEAREST) {
            star_new(i, false);
        }
        float z = stars[i].z, tail_z = z + STAR_TAIL;
        float hx = cx + stars[i].x / z * STAR_FOV, hy = cy + stars[i].y / z * STAR_FOV;
        if (hx < -8 || hx > w + 8 || hy < -8 || hy > h + 8) {
            star_new(i, false);     /* flown past the edge */
            continue;
        }
        float tx = cx + stars[i].x / tail_z * STAR_FOV, ty = cy + stars[i].y / tail_z * STAR_FOV;
        float near = 1.0f - z;                      /* 0 far away, about 1 close */
        float alpha = near * near;
        float half = 0.6f + 1.6f * near;            /* thicker as it nears */
        /* Across the streak: a little sideways step at the head. */
        float dx = hx - tx, dy = hy - ty, len = sqrtf(dx * dx + dy * dy);
        if (len < 0.5f) {
            dx = 1.0f; dy = 0.0f; len = 1.0f;       /* far away: a dot */
            tx = hx - 1.0f;
        }
        float px = -dy / len * half, py = dx / len * half;
        float c = 0.85f * k, b = 1.0f * k;
        float a[6], bb[6], cc[6], d[6];
        corner(a, tx, ty, c, c, b, 0.0f);
        corner(bb, hx + px, hy + py, c, c, b, alpha);
        corner(cc, hx - px, hy - py, c, c, b, alpha);
        rdpq_triangle(&TRIFMT_SHADE, a, bb, cc);
        /* The head's round end: a short tip beyond it. */
        corner(d, hx + dx / len * half, hy + dy / len * half, c, c, b, alpha);
        rdpq_triangle(&TRIFMT_SHADE, bb, d, cc);
    }
}

/* ---------- stars and the nebula ---------- */

/* A sprinkle of stars over the whole screen, each twinkling at its own
   pace, in the same places every time (the planet and the nebula). */
#define SKY_STARS       (56)

static void sky_stars_draw (float k) {
    float t = get_ticks_ms() / 1000.0f;
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    uint32_t seed = 0x2545F491;
    for (int i = 0; i < SKY_STARS; i++) {
        seed = seed * 1664525u + 1013904223u;
        int x = (seed >> 8) % 640;
        seed = seed * 1664525u + 1013904223u;
        int y = ((seed >> 8) % 480) & ~1;
        seed = seed * 1664525u + 1013904223u;
        float base = 0.45f + 0.55f * ((seed >> 8) & 0xFF) / 255.0f;
        float shine = base * (0.7f + 0.3f * sinf(t * (0.8f + (i % 5) * 0.35f) + i)) * k;
        uint8_t g = (uint8_t) (shine * 255.0f);
        rdpq_set_prim_color(RGBA32(g, g, g, 0xFF));
        int size = (i % 5 == 0) ? 4 : 2;
        rdpq_fill_rectangle(x, y, x + size, y + 2);
    }
}

/* The nebula's clouds: value noise like the sky's (theme.c), repeating
   exactly once across the screen so it can drift without a seam. The same
   sums as the PC mock the owner picked (2026-12-03). */
static uint32_t nebula_hash (uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t n = x * 374761393u + y * 668265263u + seed * 2246822519u;
    n = (n ^ (n >> 13)) * 1274126177u;
    n = n ^ (n >> 16);
    return n & 0xFFFF;
}

static float nebula_smooth (float t) {
    return t * t * (3.0f - 2.0f * t);
}

static float nebula_noise (float u, float v, int cells_x, int cells_y, uint32_t seed) {
    float gx = u * cells_x, gy = v * cells_y;
    int ix = (int) floorf(gx), iy = (int) floorf(gy);
    float fx = nebula_smooth(gx - ix), fy = nebula_smooth(gy - iy);
    int x0 = ((ix % cells_x) + cells_x) % cells_x, x1 = (x0 + 1) % cells_x;
    int y0 = ((iy % cells_y) + cells_y) % cells_y, y1 = (y0 + 1) % cells_y;
    float a = nebula_hash(x0, y0, seed) / 65535.0f, b = nebula_hash(x1, y0, seed) / 65535.0f;
    float c = nebula_hash(x0, y1, seed) / 65535.0f, d = nebula_hash(x1, y1, seed) / 65535.0f;
    float top = a + (b - a) * fx, bottom = c + (d - c) * fx;
    return top + (bottom - top) * fy;
}

void bg_effect_nebula_light (float u, float v, float light[3]) {
    static const float purple[3] = { 0.55f, 0.22f, 0.80f }, blue[3] = { 0.18f, 0.38f, 0.90f }, pink[3] = { 1.00f, 0.38f, 0.68f };
    float n = 0.0f, amp = 0.5f;
    int cx = 4, cy = 3;
    for (int o = 0; o < 4; o++) {
        n += amp * nebula_noise(u, v, cx, cy, 21 + o);
        amp *= 0.5f;
        cx *= 2;
        cy *= 2;
    }
    n /= 0.9375f;
    float a = fminf(1.0f, fmaxf(0.0f, (n - 0.40f) / 0.36f));
    a = nebula_smooth(a) * 0.80f;
    float h1 = nebula_smooth(nebula_noise(u, v, 2, 2, 41));
    float h2 = nebula_smooth(fminf(1.0f, fmaxf(0.0f, (nebula_noise(u, v, 3, 2, 57) - 0.45f) / 0.4f)));
    float core = fminf(1.0f, fmaxf(0.0f, (n - 0.62f) / 0.2f)) * 0.35f;    /* brighter where the clouds are thick */
    for (int i = 0; i < 3; i++) {
        float c = mixf(mixf(purple[i], blue[i], h1), pink[i], h2);
        c = mixf(c, (i == 1) ? 0.92f : (i == 2) ? 0.95f : 1.0f, core);
        light[i] = c * a * 0.75f;
    }
}

/* ---------- the ringed planet ---------- */

/* Low on the left, so it rises behind the covers and under the title box
   (the owner picked it from PC mocks, 2026-12-03). Sizes in the 640 x 480
   screen; the ring's slant turns the planet's own up and down. */
#define PLANET_X        (150.0f)
#define PLANET_Y        (330.0f)
#define PLANET_R        (150.0f)
#define PLANET_TILT     (-0.35f)
#define PLANET_ROWS     (24)        /* slices of the body, by angle: closer at the poles, so its edge stays round */
#define PLANET_COLS     (4)
#define RING_SQUASH     (0.30f)     /* the ring seen from a little above */
#define RING_SEGMENTS   (48)        /* around; the first half is in front of the planet */

/* Saturn's cream and tan, light to dark; the bands repeat 1.6 times pole to pole. */
static const float planet_bands[5][3] = {
    { 0.93f, 0.80f, 0.55f }, { 0.80f, 0.62f, 0.38f }, { 0.95f, 0.86f, 0.66f }, { 0.72f, 0.52f, 0.32f }, { 0.88f, 0.74f, 0.50f },
};
static const float ring_color[3] = { 0.85f, 0.78f, 0.62f };

/* Where each corner of the body's slices is and how much light it gets
   never changes: worked out once (2 KB, only for a theme that uses it).
   The body and ring are then recorded once as the chip's own commands and
   replayed every frame (about 370 triangles, 36 KB while the planet is the
   effect): working them out each frame cost the processor 6 ms (the owner's
   log, 2026-12-03). The bands therefore stand still; the stars twinkle. */
typedef struct {
    float x, y;     /* on the screen */
    float u, v;     /* across and up/down in the planet's own slant, in radii */
    float lit;
} planet_point_t;

static planet_point_t *planet_mesh = NULL;
static rspq_block_t *planet_block = NULL;    /* the body and ring at full brightness */
static float ring_cos[RING_SEGMENTS + 1], ring_sin[RING_SEGMENTS + 1];

static void planet_make (void) {
    planet_mesh = malloc(sizeof(planet_point_t) * (PLANET_ROWS + 1) * (PLANET_COLS + 1));
    if (!planet_mesh) {
        return;
    }
    float c = cosf(PLANET_TILT), s = sinf(PLANET_TILT);
    float lx = -0.55f, ly = -0.45f, lz = 0.70f;     /* the light, from the upper left and in front */
    float ln = sqrtf(lx * lx + ly * ly + lz * lz);
    lx /= ln; ly /= ln; lz /= ln;
    for (int i = 0; i <= PLANET_ROWS; i++) {
        float angle = 3.14159265f * i / PLANET_ROWS;
        float v = -cosf(angle), half = sinf(angle);
        for (int j = 0; j <= PLANET_COLS; j++) {
            planet_point_t *p = &planet_mesh[i * (PLANET_COLS + 1) + j];
            float u = half * (2.0f * j / PLANET_COLS - 1.0f);
            float nx = c * u - s * v, ny = s * u + c * v;   /* back to the screen's slant */
            float nz = sqrtf(fmaxf(0.0f, 1.0f - nx * nx - ny * ny));
            p->x = PLANET_X + nx * PLANET_R;
            p->y = PLANET_Y + ny * PLANET_R;
            p->u = u;
            p->v = v;
            p->lit = fmaxf(0.0f, nx * lx + ny * ly + nz * lz) * 0.9f + 0.1f;
        }
    }
    for (int k = 0; k <= RING_SEGMENTS; k++) {
        float a = 6.2831853f * k / RING_SEGMENTS;
        ring_cos[k] = cosf(a);
        ring_sin[k] = sinf(a);
    }
}

/* One corner of the ring, `rr` radii out at segment `k`: brighter toward the light, thinner toward its rim. */
static void ring_corner (float *out, int k, float rr, float k_bright) {
    float c = cosf(PLANET_TILT), s = sinf(PLANET_TILT);
    float u = rr * ring_cos[k], v = rr * RING_SQUASH * ring_sin[k];
    float lit = fminf(1.0f, fmaxf(0.3f, 0.55f - 0.45f * u / 2.2f)) * k_bright;
    float alpha = 0.85f - 0.25f * (rr - 1.30f) / 0.85f;
    corner(out, PLANET_X + (c * u - s * v) * PLANET_R, PLANET_Y + (s * u + c * v) * PLANET_R,
        ring_color[0] * lit, ring_color[1] * lit, ring_color[2] * lit, alpha);
}

/* Half the ring: `front` the segments below the planet's middle, which pass in front of it. Two bands with a dark gap between. */
static void ring_draw (bool front, float k) {
    static const float bands[2][2] = { { 1.30f, 1.72f }, { 1.80f, 2.15f } };
    int from = front ? 0 : RING_SEGMENTS / 2, to = front ? RING_SEGMENTS / 2 : RING_SEGMENTS;
    for (int b = 0; b < 2; b++) {
        for (int i = from; i < to; i++) {
            float a[6], bb[6], cc[6], d[6];
            ring_corner(a, i, bands[b][0], k);
            ring_corner(bb, i + 1, bands[b][0], k);
            ring_corner(cc, i + 1, bands[b][1], k);
            ring_corner(d, i, bands[b][1], k);
            rdpq_triangle(&TRIFMT_SHADE, a, bb, cc);
            rdpq_triangle(&TRIFMT_SHADE, a, cc, d);
        }
    }
}

static void planet_body_draw (float k);

/* The planet is no longer the effect: let go of its recording (once the chip is done with it) and its corners. */
static void planet_free (void) {
    if (planet_block) {
        rspq_wait();
        rspq_block_free(planet_block);
        planet_block = NULL;
    }
    free(planet_mesh);
    planet_mesh = NULL;
}

static void planet_draw (int bright) {
    if (!planet_mesh) {
        planet_make();
        if (!planet_mesh) {
            return;
        }
    }
    float k = bright / 255.0f;
    sky_stars_draw(k);

    if (bright == 255) {
        if (!planet_block) {
            uint32_t from = get_ticks_ms();
            rspq_block_begin();
                planet_body_draw(1.0f);
            planet_block = rspq_block_end();
            debugf("planet: recorded in %d ms\n", (int) (get_ticks_ms() - from));
        }
        rspq_block_run(planet_block);
    } else {
        planet_body_draw(k);    /* dimmed (Dim Screen): worked out live */
    }
}

/* The ring's far half, the body, the ring's near half, at brightness `k`. */
static void planet_body_draw (float k) {
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    ring_draw(false, k);

    /* The body: solid. Each corner's band color from its height in the
       planet's slant, waved a little across it. */
    rdpq_mode_blender(0);
    static float colors[PLANET_COLS + 1][3], above[PLANET_COLS + 1][3];
    for (int i = 0; i <= PLANET_ROWS; i++) {
        for (int j = 0; j <= PLANET_COLS; j++) {
            const planet_point_t *p = &planet_mesh[i * (PLANET_COLS + 1) + j];
            float lat = p->v + 0.04f * sinf(p->u * 5.0f);
            float band = (lat + 1.0f) / 2.0f * 5.0f * 1.6f;
            int b0 = ((int) floorf(band)) % 5;
            float f = band - floorf(band);
            if (b0 < 0) {
                b0 += 5;
            }
            int b1 = (b0 + 1) % 5;
            for (int ch = 0; ch < 3; ch++) {
                colors[j][ch] = mixf(planet_bands[b0][ch], planet_bands[b1][ch], f) * p->lit * k;
            }
        }
        if (i > 0) {
            for (int j = 0; j < PLANET_COLS; j++) {
                const planet_point_t *p0 = &planet_mesh[(i - 1) * (PLANET_COLS + 1) + j];
                const planet_point_t *p1 = p0 + 1;
                const planet_point_t *p2 = &planet_mesh[i * (PLANET_COLS + 1) + j + 1];
                const planet_point_t *p3 = p2 - 1;
                float a[6], b[6], c[6], d[6];
                corner(a, p0->x, p0->y, above[j][0], above[j][1], above[j][2], 1.0f);
                corner(b, p1->x, p1->y, above[j + 1][0], above[j + 1][1], above[j + 1][2], 1.0f);
                corner(c, p2->x, p2->y, colors[j + 1][0], colors[j + 1][1], colors[j + 1][2], 1.0f);
                corner(d, p3->x, p3->y, colors[j][0], colors[j][1], colors[j][2], 1.0f);
                if (i > 1) {
                    rdpq_triangle(&TRIFMT_SHADE, a, b, c);  /* the top pole's slices are triangles already */
                }
                if (i < PLANET_ROWS) {
                    rdpq_triangle(&TRIFMT_SHADE, a, c, d);  /* and the bottom pole's */
                }
            }
        }
        for (int j = 0; j <= PLANET_COLS; j++) {
            for (int ch = 0; ch < 3; ch++) {
                above[j][ch] = colors[j][ch];
            }
        }
    }

    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    ring_draw(true, k);
}

/* ---------- dark corners ---------- */

#define VIGNETTE_RADIUS (170.0f)
#define VIGNETTE_STEPS  (8)

static void vignette_draw (int strength) {
    float w = display_get_width(), h = display_get_height();
    float dark = strength * 0.091f;     /* 10: 91% dark at the very corner (7% a step was too weak on a CRT, the owner 2026-12-01) */
    static float cosines[VIGNETTE_STEPS + 1], sines[VIGNETTE_STEPS + 1];
    static bool made = false;
    if (!made) {
        for (int i = 0; i <= VIGNETTE_STEPS; i++) {
            float a = 1.5707963f * i / VIGNETTE_STEPS;
            cosines[i] = cosf(a);
            sines[i] = sinf(a);
        }
        made = true;
    }
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    static const float corners[4][4] = { { 0, 0, 1, 1 }, { 1, 0, -1, 1 }, { 0, 1, 1, -1 }, { 1, 1, -1, -1 } };    /* where, and which way inward */
    for (int k = 0; k < 4; k++) {
        float cx = corners[k][0] * w, cy = corners[k][1] * h, sx = corners[k][2], sy = corners[k][3];
        float centre[6];
        corner(centre, cx, cy, 0, 0, 0, dark);
        for (int i = 0; i < VIGNETTE_STEPS; i++) {
            float a[6], b[6];
            corner(a, cx + sx * cosines[i] * VIGNETTE_RADIUS, cy + sy * sines[i] * VIGNETTE_RADIUS, 0, 0, 0, 0);
            corner(b, cx + sx * cosines[i + 1] * VIGNETTE_RADIUS, cy + sy * sines[i + 1] * VIGNETTE_RADIUS, 0, 0, 0, 0);
            rdpq_triangle(&TRIFMT_SHADE, centre, a, b);
        }
    }
}

void bg_effect_draw (int bright) {
    if (theme_get()->effect != THEME_EFFECT_PLANET && planet_mesh) {
        planet_free();
    }
    if (!overlay_shown_here() || safe_mode_active()) {
        return;
    }
    switch (theme_get()->effect) {
        case THEME_EFFECT_AURORA:
            rdpq_mode_push();
                aurora_draw(bright);
            rdpq_mode_pop();
            break;
        case THEME_EFFECT_HORIZON:
            rdpq_mode_push();
                horizon_draw(bright);
            rdpq_mode_pop();
            break;
        case THEME_EFFECT_STARFIELD:
            rdpq_mode_push();
                starfield_draw(bright);
            rdpq_mode_pop();
            break;
        case THEME_EFFECT_PLANET:
            rdpq_mode_push();
                planet_draw(bright);
            rdpq_mode_pop();
            break;
        case THEME_EFFECT_NEBULA:
            rdpq_mode_push();
                sky_stars_draw(bright / 255.0f);    /* the clouds are in the background itself (theme.c) */
            rdpq_mode_pop();
            break;
        default:
            break;
    }
    if (theme_get()->vignette > 0) {
        rdpq_mode_push();
            vignette_draw(theme_get()->vignette);
        rdpq_mode_pop();
    }
}
