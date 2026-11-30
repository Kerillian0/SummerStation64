#include <math.h>
#include <time.h>
#include <libdragon.h>

#include "overlay.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "theme.h"

#define MAX_PARTS   (64)

typedef struct {
    float x, y;         /* where it is (fireflies: the middle of its wander) */
    float speed;        /* pixels a second */
    float phase;        /* where it is in its sway, turn or pulse */
    float size;         /* pixels across */
    uint8_t tint;       /* which of its kind's colors */
} part_t;

static const char *const NAMES[OVERLAY_CHOICE_COUNT] = {
    "Theme's", "Off", "Snow", "Falling Leaves", "Fireflies", "Cherry Petals", "By Season", "Rising Embers", "Rain", "Storm", "Twinkling Stars", "Bubbles", "Confetti", "Dust Motes",
};

static part_t parts[MAX_PARTS];
static int count = 0;
static int made_for = THEME_OVERLAY_NONE;   /* the kind the table was filled for */
static uint32_t moved_at = 0;
static float seconds = 0.0f;                /* time the overlay has run, for sways and pulses */
static bool here = false;
static bool theme_own = false;              /* Edit Theme: the theme's overlay, whatever the player chose */
static sprite_t *picture = NULL;            /* the kind's picture, loaded when it starts */
static sprite_t *streak = NULL;             /* stars: the shooting star's tail (the raindrop's picture) */
static uint32_t seed = 0x2545F491;

static const color_t LEAF_COLORS[] = {
    { 0xD8, 0x6A, 0x1E, 0xFF }, { 0xB8, 0x3A, 0x1E, 0xFF }, { 0xE0, 0xB0, 0x30, 0xFF }, { 0x9A, 0x5A, 0x2A, 0xFF },
};
static const color_t EMBER_COLORS[] = {
    { 0xFF, 0x8A, 0x2A, 0xFF }, { 0xFF, 0xB0, 0x40, 0xFF }, { 0xFF, 0x5A, 0x1E, 0xFF },
};
static const color_t CONFETTI_COLORS[] = {
    { 0xFF, 0x4A, 0x5A, 0xFF }, { 0xFF, 0xD2, 0x3C, 0xFF }, { 0x4A, 0xD8, 0x7A, 0xFF },
    { 0x4A, 0xA8, 0xFF, 0xFF }, { 0xFF, 0x8A, 0xD8, 0xFF }, { 0xFF, 0x9A, 0x3C, 0xFF },
};
static const color_t PETAL_COLORS[] = {
    { 0xF7, 0xB6, 0xC8, 0xFF }, { 0xF2, 0x9A, 0xB4, 0xFF }, { 0xFB, 0xD0, 0xDC, 0xFF },
};

const char *overlay_choice_name (int choice) {
    return (choice >= 0 && choice < OVERLAY_CHOICE_COUNT) ? NAMES[choice] : "";
}

void overlay_frame_begin (void) {
    here = false;
    theme_own = false;
}

void overlay_show_theme_here (void) {
    here = true;
    theme_own = true;
}

void overlay_here (void) {
    here = true;
}

bool overlay_shown_here (void) {
    return here;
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
    int choice = theme_own ? OVERLAY_CHOICE_THEME : options_get(OPTION_OVERLAY);
    int kind;
    switch (choice) {
        case OVERLAY_CHOICE_THEME: kind = theme_get()->overlay; break;
        case OVERLAY_CHOICE_SNOW: kind = THEME_OVERLAY_SNOW; break;
        case OVERLAY_CHOICE_LEAVES: kind = THEME_OVERLAY_LEAVES; break;
        case OVERLAY_CHOICE_FIREFLIES: kind = THEME_OVERLAY_FIREFLIES; break;
        case OVERLAY_CHOICE_PETALS: kind = THEME_OVERLAY_PETALS; break;
        case OVERLAY_CHOICE_SEASON: kind = THEME_OVERLAY_SEASON; break;
        case OVERLAY_CHOICE_EMBERS: kind = THEME_OVERLAY_EMBERS; break;
        case OVERLAY_CHOICE_RAIN: kind = THEME_OVERLAY_RAIN; break;
        case OVERLAY_CHOICE_STORM: kind = THEME_OVERLAY_STORM; break;
        case OVERLAY_CHOICE_STARS: kind = THEME_OVERLAY_STARS; break;
        case OVERLAY_CHOICE_BUBBLES: kind = THEME_OVERLAY_BUBBLES; break;
        case OVERLAY_CHOICE_CONFETTI: kind = THEME_OVERLAY_CONFETTI; break;
        case OVERLAY_CHOICE_DUST: kind = THEME_OVERLAY_DUST; break;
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
    if (picture || streak) {
        rspq_wait();
        if (picture) sprite_free(picture);
        if (streak) sprite_free(streak);
        picture = NULL;
        streak = NULL;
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
        case THEME_OVERLAY_RAIN: count = 48; path = "rom:/menu/sprites/overlay_rain.sprite"; break;
        case THEME_OVERLAY_STORM: count = 64; path = "rom:/menu/sprites/overlay_rain.sprite"; break;
        case THEME_OVERLAY_STARS: count = 40; path = "rom:/menu/sprites/overlay_snow.sprite"; break;
        case THEME_OVERLAY_BUBBLES: count = 24; path = "rom:/menu/sprites/overlay_bubble.sprite"; break;
        case THEME_OVERLAY_CONFETTI: count = 40; path = "rom:/menu/sprites/overlay_confetti.sprite"; break;
        case THEME_OVERLAY_DUST: count = 20; path = "rom:/menu/sprites/overlay_snow.sprite"; break;
        default: return;
    }
    picture = sprite_load(path);
    if (kind == THEME_OVERLAY_STARS) {
        streak = sprite_load("rom:/menu/sprites/overlay_rain.sprite");
    }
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
            case THEME_OVERLAY_RAIN: p->speed = 380 + rnd() * 140; p->size = 22 + rnd() * 12; break;
            case THEME_OVERLAY_STORM: p->speed = 480 + rnd() * 160; p->size = 26 + rnd() * 14; break;
            case THEME_OVERLAY_BUBBLES: p->speed = 24 + rnd() * 34; p->size = 6 + rnd() * 12; break;
            case THEME_OVERLAY_CONFETTI: p->speed = 40 + rnd() * 40; p->size = 7 + rnd() * 4; p->tint = (uint8_t) (rnd() * 6); break;
            case THEME_OVERLAY_DUST: p->speed = 3 + rnd() * 5; p->size = 3 + rnd() * 3; break;
            case THEME_OVERLAY_STARS:   /* still, over the upper part where the sky is */
                p->speed = 0.6f + rnd() * 1.4f;     /* how fast it twinkles */
                p->size = 3 + rnd() * 3.5f;
                p->y = h * rnd() * rnd() * 0.85f;  /* more near the top */
                p->tint = (uint8_t) (rnd() * 4);
                break;
            default: p->speed = 26 + rnd() * 22; p->size = 9 + rnd() * 5; p->tint = (uint8_t) (rnd() * 3); break;
        }
    }
    debugf("overlay: %d of kind %d\n", count, kind);
}

#define RAIN_SLANT      (0.22f)     /* sideways per pixel fallen */

/* Storm: lightning every 6-18 s, a bright flash and a smaller one after it. 0-1 now. */
static float lightning (void) {
    static float next = 4.0f;
    if (seconds > next + 1.0f) {
        next = seconds + 6.0f + rnd() * 12.0f;
    }
    float t = seconds - next;
    if (t < 0.0f || t > 0.6f) {
        return 0.0f;
    }
    float first = (t < 0.04f) ? t / 0.04f : expf(-(t - 0.04f) / 0.07f);
    float second = (t < 0.2f) ? 0.0f : ((t < 0.23f) ? (t - 0.2f) / 0.03f : expf(-(t - 0.23f) / 0.12f)) * 0.7f;
    return (first > second) ? first : second;
}

/* Stars: a shooting star every 8-20 s, across the upper part, about 0.7 s long. */
static void shooting_star_draw (int bright) {
    static float next = 6.0f, from_x, from_y;
    if (seconds > next + 0.8f) {
        next = seconds + 8.0f + rnd() * 12.0f;
        from_x = display_get_width() * (0.35f + rnd() * 0.6f);
        from_y = display_get_height() * (0.05f + rnd() * 0.25f);
    }
    float t = seconds - next;
    if (!streak || t < 0.0f || t > 0.7f) {
        return;
    }
    const float dx = -0.87f, dy = 0.5f, speed = 620.0f;     /* down and to the left */
    float x = from_x + dx * speed * t, y = from_y + dy * speed * t;
    float a = (t < 0.1f) ? t / 0.1f : (0.7f - t) / 0.6f;   /* in quickly, out slowly */
    rdpq_set_prim_color(RGBA32(bright, bright, bright, (int) (230.0f * a)));
    rdpq_sprite_blit(streak, x, y, &(rdpq_blitparms_t) {
        .cx = streak->width / 2, .cy = streak->height,     /* its bright foot leads */
        .scale_x = 1.0f, .scale_y = 2.4f,
        .theta = atan2f(dx, dy),    /* the picture's length turns to (sin, cos): along the flight */
    });
}

/* The flash: the top of the background mixed toward a pale blue-white, fading out
   by 60% of the way down (the chip's adding blend overflows, so a see-through mix). */
static void flash_draw (float amount, int bright) {
    float w = display_get_width(), h = display_get_height() * 0.6f;
    float a = amount * 0.42f;
    float r = 0.91f * bright / 255.0f, g = 0.94f * bright / 255.0f, b = 1.0f * bright / 255.0f;
    float top_left[6] = { 0, 0, r, g, b, a }, top_right[6] = { w, 0, r, g, b, a };
    float low_right[6] = { w, h, r, g, b, 0 }, low_left[6] = { 0, h, r, g, b, 0 };
    rdpq_set_mode_standard();
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);
    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    rdpq_triangle(&TRIFMT_SHADE, top_left, top_right, low_right);
    rdpq_triangle(&TRIFMT_SHADE, top_left, low_right, low_left);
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
            case THEME_OVERLAY_RAIN:
            case THEME_OVERLAY_STORM:      /* falling fast, blown to the right (the slant drawn) */
                p->y += p->speed * dt;
                p->x += p->speed * RAIN_SLANT * dt;
                break;
            case THEME_OVERLAY_STARS:
                break;  /* they stay put */
            case THEME_OVERLAY_DUST:       /* wandering slowly, settling a little */
                p->x += cosf(p->phase + seconds * 0.11f) * p->speed * dt;
                p->y += (sinf(p->phase * 1.3f + seconds * 0.09f) * p->speed + 1.5f) * dt;
                break;
            case THEME_OVERLAY_CONFETTI:   /* fluttering down, a little to the side */
                p->y += p->speed * dt;
                p->x += 6.0f * dt;
                break;
            case THEME_OVERLAY_BUBBLES:    /* rising, the big ones faster */
                p->y -= p->speed * dt;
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
    if (made_for == THEME_OVERLAY_STORM) {
        float amount = lightning();
        if (amount > 0.01f) {
            rdpq_mode_push();
                flash_draw(amount, bright);
            rdpq_mode_pop();
        }
    }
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
                case THEME_OVERLAY_RAIN:
                case THEME_OVERLAY_STORM:
                    c = (color_t) { 0xC8, 0xD8, 0xF0, 0xFF };
                    theta = atanf(RAIN_SLANT);      /* along its fall: the picture's length turns to (sin, cos) */
                    alpha = (made_for == THEME_OVERLAY_STORM) ? 170 : 140;
                    break;
                case THEME_OVERLAY_DUST: {
                    c = (color_t) { 0xFF, 0xF0, 0xD0, 0xFF };
                    x += sinf(seconds * 0.5f + p->phase) * 6.0f;
                    y += sinf(seconds * 0.37f + p->phase * 2.0f) * 5.0f;
                    /* An unseen sunbeam slanting down from the top left: brighter inside it. */
                    float across_beam = (x - 0.55f * y) - (display_get_width() * 0.12f);
                    float lit = 1.0f - fabsf(across_beam) / 150.0f;
                    lit = (lit < 0.0f) ? 0.0f : lit;
                    alpha = (int) (40.0f + 170.0f * lit * lit + 25.0f * sinf(seconds * 1.1f + p->phase * 3.0f));
                    break;
                }
                case THEME_OVERLAY_CONFETTI:
                    c = CONFETTI_COLORS[p->tint % 6];
                    x += sinf(seconds * 1.6f + p->phase) * 18.0f;
                    theta = p->phase + seconds * (1.5f + (p->tint & 1));     /* spinning */
                    across = cosf(seconds * 3.2f + p->phase);                /* and flipping */
                    alpha = 235;
                    break;
                case THEME_OVERLAY_BUBBLES:
                    c = (color_t) { 0xD8, 0xF4, 0xFF, 0xFF };
                    x += sinf(seconds * 2.2f + p->phase) * (3.0f + p->size * 0.4f);     /* wobbling as they rise */
                    across = 1.0f + 0.08f * sinf(seconds * 5.0f + p->phase);            /* and a little squash */
                    alpha = 175;
                    break;
                case THEME_OVERLAY_STARS: {
                    static const color_t STAR_COLORS[4] = { { 0xFF, 0xFF, 0xFF, 0xFF }, { 0xE0, 0xEA, 0xFF, 0xFF }, { 0xFF, 0xF0, 0xD0, 0xFF }, { 0xFF, 0xFF, 0xFF, 0xFF } };
                    c = STAR_COLORS[p->tint & 3];
                    float twinkle = 0.5f + 0.5f * sinf(seconds * p->speed * 2.0f + p->phase);
                    alpha = (int) (70.0f + 170.0f * twinkle * twinkle);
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
            bool drop = (made_for == THEME_OVERLAY_RAIN || made_for == THEME_OVERLAY_STORM);
            rdpq_sprite_blit(picture, x, y, &(rdpq_blitparms_t) {
                .cx = pw / 2, .cy = ph / 2,
                .scale_x = drop ? 0.75f : k * fabsf(across), .scale_y = drop ? p->size / ph : k,     /* a raindrop: thin, its length */
                .theta = theta,
            });
        }
        if (made_for == THEME_OVERLAY_STARS) {
            shooting_star_draw(bright);
        }
    rdpq_mode_pop();
}
