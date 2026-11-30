#include <math.h>
#include <time.h>
#include <libdragon.h>

#include "overlay.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "theme.h"

#define MAX_PARTS   (48)

typedef struct {
    float x, y;         /* where it is (fireflies: the middle of its wander) */
    float speed;        /* pixels a second */
    float phase;        /* where it is in its sway, turn or pulse */
    float size;         /* pixels across */
    uint8_t tint;       /* which of its kind's colors */
} part_t;

static const char *const NAMES[OVERLAY_CHOICE_COUNT] = {
    "Theme's", "Off", "Snow", "Falling Leaves", "Fireflies", "Cherry Petals", "By Season", "Rising Embers",
};

static part_t parts[MAX_PARTS];
static int count = 0;
static int made_for = THEME_OVERLAY_NONE;   /* the kind the table was filled for */
static uint32_t moved_at = 0;
static float seconds = 0.0f;                /* time the overlay has run, for sways and pulses */
static bool here = false;
static sprite_t *picture = NULL;            /* the kind's picture, loaded when it starts */
static uint32_t seed = 0x2545F491;

static const color_t LEAF_COLORS[] = {
    { 0xD8, 0x6A, 0x1E, 0xFF }, { 0xB8, 0x3A, 0x1E, 0xFF }, { 0xE0, 0xB0, 0x30, 0xFF }, { 0x9A, 0x5A, 0x2A, 0xFF },
};
static const color_t EMBER_COLORS[] = {
    { 0xFF, 0x8A, 0x2A, 0xFF }, { 0xFF, 0xB0, 0x40, 0xFF }, { 0xFF, 0x5A, 0x1E, 0xFF },
};
static const color_t PETAL_COLORS[] = {
    { 0xF7, 0xB6, 0xC8, 0xFF }, { 0xF2, 0x9A, 0xB4, 0xFF }, { 0xFB, 0xD0, 0xDC, 0xFF },
};

const char *overlay_choice_name (int choice) {
    return (choice >= 0 && choice < OVERLAY_CHOICE_COUNT) ? NAMES[choice] : "";
}

void overlay_frame_begin (void) {
    here = false;
}

void overlay_here (void) {
    here = true;
}

static float rnd (void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (seed & 0xFFFFFF) / (float) 0x1000000;
}

/* The kind to show now: the player's choice, the theme's, or the season's. */
static int kind_now (void) {
    if (safe_mode_active()) {
        return THEME_OVERLAY_NONE;
    }
    int choice = options_get(OPTION_OVERLAY);
    int kind;
    switch (choice) {
        case OVERLAY_CHOICE_THEME: kind = theme_get()->overlay; break;
        case OVERLAY_CHOICE_SNOW: kind = THEME_OVERLAY_SNOW; break;
        case OVERLAY_CHOICE_LEAVES: kind = THEME_OVERLAY_LEAVES; break;
        case OVERLAY_CHOICE_FIREFLIES: kind = THEME_OVERLAY_FIREFLIES; break;
        case OVERLAY_CHOICE_PETALS: kind = THEME_OVERLAY_PETALS; break;
        case OVERLAY_CHOICE_SEASON: kind = THEME_OVERLAY_SEASON; break;
        case OVERLAY_CHOICE_EMBERS: kind = THEME_OVERLAY_EMBERS; break;
        default: kind = THEME_OVERLAY_NONE; break;
    }
    if (kind == THEME_OVERLAY_SEASON) {
        time_t now = time(NULL);
        struct tm *t = localtime(&now);
        if (!t || t->tm_year < 100) {
            return THEME_OVERLAY_NONE;  /* no clock: no season */
        }
        static const uint8_t BY_MONTH[12] = {
            THEME_OVERLAY_SNOW, THEME_OVERLAY_SNOW, THEME_OVERLAY_PETALS, THEME_OVERLAY_PETALS, THEME_OVERLAY_PETALS, THEME_OVERLAY_FIREFLIES,
            THEME_OVERLAY_FIREFLIES, THEME_OVERLAY_FIREFLIES, THEME_OVERLAY_LEAVES, THEME_OVERLAY_LEAVES, THEME_OVERLAY_LEAVES, THEME_OVERLAY_SNOW,
        };
        kind = BY_MONTH[t->tm_mon % 12];
    }
    return kind;
}

static void start (int kind) {
    if (picture) {
        rspq_wait();
        sprite_free(picture);
        picture = NULL;
    }
    made_for = kind;
    count = 0;
    const char *path = NULL;
    switch (kind) {
        case THEME_OVERLAY_SNOW: count = 44; path = "rom:/menu/sprites/overlay_snow.sprite"; break;
        case THEME_OVERLAY_LEAVES: count = 16; path = "rom:/menu/sprites/overlay_leaf.sprite"; break;
        case THEME_OVERLAY_FIREFLIES: count = 18; path = "rom:/menu/sprites/glow.sprite"; break;
        case THEME_OVERLAY_PETALS: count = 22; path = "rom:/menu/sprites/overlay_petal.sprite"; break;
        case THEME_OVERLAY_EMBERS: count = 28; path = "rom:/menu/sprites/glow.sprite"; break;
        default: return;
    }
    picture = sprite_load(path);
    int w = display_get_width(), h = display_get_height();
    for (int i = 0; i < count; i++) {
        part_t *p = &parts[i];
        p->x = rnd() * w;
        p->y = rnd() * h;
        p->phase = rnd() * 6.2832f;
        switch (kind) {
            case THEME_OVERLAY_SNOW: p->speed = 18 + rnd() * 26; p->size = 4 + rnd() * 5; break;
            case THEME_OVERLAY_LEAVES: p->speed = 28 + rnd() * 26; p->size = 12 + rnd() * 6; p->tint = (uint8_t) (rnd() * 4); break;
            case THEME_OVERLAY_FIREFLIES: p->speed = 4 + rnd() * 6; p->size = 10 + rnd() * 8; p->y = h * (0.3f + rnd() * 0.65f); break;
            case THEME_OVERLAY_EMBERS: p->speed = 22 + rnd() * 30; p->size = 5 + rnd() * 6; p->tint = (uint8_t) (rnd() * 3); break;
            default: p->speed = 26 + rnd() * 22; p->size = 9 + rnd() * 5; p->tint = (uint8_t) (rnd() * 3); break;
        }
    }
    debugf("overlay: %d of kind %d\n", count, kind);
}

static float wrap (float v, float lo, float hi) {
    float span = hi - lo;
    while (v >= hi) v -= span;
    while (v < lo) v += span;
    return v;
}

/* Moved on by the time passed since the last frame (not more than a quarter second: a pause doesn't jump). */
static void move (void) {
    uint32_t now = get_ticks_ms();
    float dt = (float) (uint32_t) (now - moved_at) / 1000.0f;
    moved_at = now;
    if (dt > 0.25f) {
        dt = 0.0f;
    }
    seconds += dt;
    float w = display_get_width(), h = display_get_height();
    for (int i = 0; i < count; i++) {
        part_t *p = &parts[i];
        switch (made_for) {
            case THEME_OVERLAY_SNOW:
                p->y += p->speed * dt;
                p->x += 4.0f * dt;
                break;
            case THEME_OVERLAY_LEAVES:
                p->y += p->speed * dt;
                p->x += 12.0f * dt;
                break;
            case THEME_OVERLAY_FIREFLIES:
                p->x += cosf(p->phase) * p->speed * dt;
                p->y += sinf(p->phase * 1.7f) * p->speed * 0.5f * dt;
                break;
            case THEME_OVERLAY_EMBERS:     /* rising, drifting a little with the heat */
                p->y -= p->speed * dt;
                p->x += 3.0f * dt;
                break;
            default:    /* petals, carried sideways by the wind */
                p->x += p->speed * dt;
                p->y += p->speed * 0.45f * dt;
                break;
        }
        p->x = wrap(p->x, -24.0f, w + 24.0f);
        p->y = wrap(p->y, -24.0f, h + 24.0f);
    }
}

void overlay_draw (int bright) {
    int kind = kind_now();
    if (kind != made_for) {
        start(kind);
    }
    if (!here || !count || !picture) {
        return;
    }
    move();
    int pw = picture->width, ph = picture->height;
    float h = display_get_height();
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (TEX0,0,PRIM,0)));    /* its tint, as see-through as its picture */
        for (int i = 0; i < count; i++) {
            part_t *p = &parts[i];
            color_t c = { 0xFF, 0xFF, 0xFF, 0xFF };
            float x = p->x, y = p->y, k = p->size / pw, theta = 0.0f, across = 1.0f;
            int alpha = 200;
            switch (made_for) {
                case THEME_OVERLAY_SNOW:
                    x += sinf(seconds * 0.9f + p->phase) * 10.0f;
                    alpha = 120 + (int) (p->size * 12);
                    break;
                case THEME_OVERLAY_LEAVES:
                    c = LEAF_COLORS[p->tint & 3];
                    x += sinf(seconds * 1.2f + p->phase) * 28.0f;
                    theta = p->phase + seconds * 1.4f;
                    across = cosf(seconds * 2.1f + p->phase);   /* tumbling */
                    alpha = 230;
                    break;
                case THEME_OVERLAY_EMBERS: {
                    c = EMBER_COLORS[p->tint % 3];
                    x += sinf(seconds * 1.3f + p->phase) * 9.0f;
                    /* Bright near the bottom, fading out as it rises, with a flicker. */
                    float low = (y + 24.0f) / (h + 48.0f);
                    low = (low < 0.0f) ? 0.0f : (low > 1.0f ? 1.0f : low);
                    alpha = (int) ((60.0f + 190.0f * low) * (0.75f + 0.25f * sinf(seconds * 9.0f + p->phase * 5.0f)));
                    break;
                }
                case THEME_OVERLAY_FIREFLIES:
                    c = (color_t) { 0xD8, 0xF0, 0x70, 0xFF };
                    x += sinf(seconds * 0.35f + p->phase) * 40.0f;
                    y += sinf(seconds * 0.27f + p->phase * 1.7f) * 26.0f;
                    alpha = (int) (110.0f + 110.0f * sinf(seconds * 1.6f + p->phase * 3.0f));
                    break;
                default:
                    c = PETAL_COLORS[p->tint % 3];
                    y += sinf(seconds * 1.1f + p->phase) * 14.0f;
                    theta = p->phase + seconds * 0.9f;
                    across = cosf(seconds * 1.7f + p->phase);
                    alpha = 220;
                    break;
            }
            if (fabsf(across) < 0.15f) {
                across = (across < 0) ? -0.15f : 0.15f;     /* edge-on: a sliver, not nothing */
            }
            rdpq_set_prim_color(RGBA32(c.r * bright / 255, c.g * bright / 255, c.b * bright / 255, alpha > 0 ? alpha : 0));
            rdpq_sprite_blit(picture, x, y, &(rdpq_blitparms_t) {
                .cx = pw / 2, .cy = ph / 2,
                .scale_x = k * fabsf(across), .scale_y = k,
                .theta = theta,
            });
        }
    rdpq_mode_pop();
}
