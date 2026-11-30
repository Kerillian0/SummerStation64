#include <math.h>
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

void bg_effect_draw (int bright) {
    if (!overlay_shown_here() || safe_mode_active()) {
        return;
    }
    switch (theme_get()->effect) {
        case THEME_EFFECT_AURORA:
            rdpq_mode_push();
                aurora_draw(bright);
            rdpq_mode_pop();
            break;
        default:
            break;
    }
}
