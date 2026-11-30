#include <libdragon.h>

#include "accent_follow.h"
#include "carousel_art.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "theme.h"

#define FADE_MS     (300)   /* about how long the accent takes to reach the new color */
#define AWAY_MS     (500)   /* longer than this without a cover row: start again from the theme's accent */

static float r = -1.0f, g, b;
static uint32_t last_ms = 0;

void accent_follow_frame_begin (void) {
    theme_accent_restore();
}

const char *accent_follow_name (int value) {
    return (value == 0) ? "Off" : (value == 1) ? "On" : "";
}

void accent_follow_cover_row (menu_t *menu, int index) {
    if (!options_get(OPTION_ACCENT_FOLLOW) || safe_mode_active()) {
        return;
    }
    color_t own = theme_get()->accent;      /* the theme's (restored at the frame's start) */
    uint32_t now = get_ticks_ms();
    if (r < 0.0f || (now - last_ms) > AWAY_MS) {
        r = own.r; g = own.g; b = own.b;    /* back on the covers: start from the theme's */
    }
    color_t target = own;
    art_tint_state_t state = carousel_art_tint_state(menu, index, &target);
    if (state == ART_TINT_PENDING) {
        target = RGBA32((int) r, (int) g, (int) b, 0xFF);   /* its art is on the way: keep the color it has */
    } else if (state == ART_TINT_NONE) {
        target = own;
    }
    float step = (float) (now - last_ms) / FADE_MS;
    if (step > 1.0f || last_ms == 0) {
        step = 1.0f;
    }
    r += (target.r - r) * step;
    g += (target.g - g) * step;
    b += (target.b - b) * step;
    last_ms = now;
    theme_accent_override(RGBA32((int) r, (int) g, (int) b, 0xFF));
}
