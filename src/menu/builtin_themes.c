/**
 * @file builtin_themes.c
 * @brief The themes that come with the menu.
 */

#include <string.h>

#include "builtin_themes.h"

#define RGB(hex)    { ((hex) >> 16) & 0xFF, ((hex) >> 8) & 0xFF, (hex) & 0xFF, 0xFF }

typedef struct {
    const char *name;
    color_t text, text_dim, accent, panel;
    color_t highlight, tab_active, tab_inactive;
    color_t border, tab_active_border, tab_inactive_border;    /* left out (all zero): the stock frame colors */
    theme_dir_t direction;
    color_t top, bottom, middle;    /* middle is used when has_middle is set */
    bool has_middle;
    bool ocean;                     /* the ocean background: top = water, bottom = foam */
    bool sky;                       /* the sky background: top = the glow at the bottom, bottom = the sky above, middle = the clouds */
    bool time_of_day;               /* sky: dawn, day and dusk by the clock; these colors at night */
    theme_overlay_t overlay;        /* what drifts over it when the player's Overlay is Theme's */
    theme_motion_t motion;          /* the pattern moving */
    int speed;                      /* its speed (0: the usual) */
    theme_effect_t effect;          /* drawn over the background (bg_effect.h) */
    bool palms;                     /* the horizon's palm trees */
    theme_pattern_t pattern;
    color_t pattern_color;
    int pattern_size;
    int pattern_opacity;
} look_t;

/* Backgrounds are kept on the dark side on purpose: some text sits straight
   on the background, and a composite TV smears light text on light colors. */
static const look_t looks[BUILTIN_THEME_COUNT] = {
    [BUILTIN_THEME_SUNSET] = {
        .name = "Sunset",
        .text = RGB(0xFFF4E6), .text_dim = RGB(0xE0B8C8), .accent = RGB(0xFFD23C), .panel = RGB(0x240C30),
        .highlight = RGB(0x9A3C6E), .tab_active = RGB(0x9A3C6E), .tab_inactive = RGB(0x4A1C50),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x1E0C4A), .middle = RGB(0x8A246E), .bottom = RGB(0xD8622C), .has_middle = true,
        .pattern = THEME_PATTERN_SCANLINES, .pattern_color = RGB(0xFFFFFF), .pattern_size = 8, .pattern_opacity = 6,
    },
    [BUILTIN_THEME_MIDNIGHT] = {       /* the owner's own theme, seen in the project's pictures; the default since 2026-10-21 (took Night Drive's place) */
        .name = "Midnight",
        .text = RGB(0xFFFFFF), .text_dim = RGB(0x999999), .accent = RGB(0xD336F2), .panel = RGB(0x262626),
        .highlight = RGB(0x7F7F7F), .tab_active = RGB(0x6F6F6F), .tab_inactive = RGB(0x3F3F3F),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x431B4B), .bottom = RGB(0x0B0E14),
        .pattern = THEME_PATTERN_GRID, .pattern_color = RGB(0xBF36AD), .pattern_size = 64, .pattern_opacity = 43,
    },
    [BUILTIN_THEME_BEACH] = {
        .name = "Beach",
        .text = RGB(0xFFFFF4), .text_dim = RGB(0xD8E8E8), .accent = RGB(0xFF7A50), .panel = RGB(0x0C243C),
        .highlight = RGB(0x1C6C8C), .tab_active = RGB(0x1C6C8C), .tab_inactive = RGB(0x103C5C),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x1A5C9A), .middle = RGB(0x127C80), .bottom = RGB(0xB08C52), .has_middle = true,
        .pattern = THEME_PATTERN_NONE, .pattern_color = RGB(0xFFFFFF), .pattern_size = 16, .pattern_opacity = 10,
    },
    [BUILTIN_THEME_MINT_GRID] = {      /* from the Theme Maker's presets */
        .name = "Mint Grid",
        .text = RGB(0xEAFBF6), .text_dim = RGB(0xA6D4C8), .accent = RGB(0x7FE0C3), .panel = RGB(0x10302C),
        .highlight = RGB(0x1F5A50), .tab_active = RGB(0x1F6A5C), .tab_inactive = RGB(0x0F3B36),
        .border = RGB(0x7FE0C3), .tab_active_border = RGB(0x7FE0C3), .tab_inactive_border = RGB(0x2C6A5E),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x0F3B36), .bottom = RGB(0x071A18),
        .pattern = THEME_PATTERN_GRID, .pattern_color = RGB(0x7FE0C3), .pattern_size = 32, .pattern_opacity = 12,
    },
    [BUILTIN_THEME_GRAPE] = {          /* from the Theme Maker's presets */
        .name = "Grape",
        .text = RGB(0xF4EEFF), .text_dim = RGB(0xC7B9E4), .accent = RGB(0xFF8AD8), .panel = RGB(0x24163D),
        .highlight = RGB(0x5A3A8C), .tab_active = RGB(0x6A3FA8), .tab_inactive = RGB(0x2E1B4E),
        .border = RGB(0xC7B9E4), .tab_active_border = RGB(0xFF8AD8), .tab_inactive_border = RGB(0x5A4580),
        .direction = THEME_DIR_RADIAL,
        .top = RGB(0x4A2A7A), .bottom = RGB(0x150B26),
        .pattern = THEME_PATTERN_CHECKER, .pattern_color = RGB(0xFFFFFF), .pattern_size = 24, .pattern_opacity = 5,
    },
    [BUILTIN_THEME_OCEAN] = {
        .name = "Ocean",
        .text = RGB(0xFFFFFF), .text_dim = RGB(0xD4F0F8), .accent = RGB(0xFFD84A), .panel = RGB(0x062448),
        .highlight = RGB(0x1870A8), .tab_active = RGB(0x1870A8), .tab_inactive = RGB(0x0A3C68),
        .ocean = true,      /* water and foam in place of top and bottom */
        .top = RGB(0x0C78BE), .bottom = RGB(0xA8E4EE), .middle = RGB(0x8CE6EE),
        .pattern = THEME_PATTERN_NONE, .pattern_color = RGB(0xFFFFFF), .pattern_size = 16, .pattern_opacity = 0,
    },
    [BUILTIN_THEME_OPEN_SKY] = {       /* the Theme Maker's Night Sky, following the clock */
        .name = "Open Sky",
        .text = RGB(0xFFFFFF), .text_dim = RGB(0xB8C8E8), .accent = RGB(0xF2D060), .panel = RGB(0x0A1A40),
        .highlight = RGB(0x2A4A9A), .tab_active = RGB(0x2A4A9A), .tab_inactive = RGB(0x14244C),
        .sky = true, .time_of_day = true,
        .top = RGB(0x2A44A8), .bottom = RGB(0x0B1328), .middle = RGB(0x6C86C8), .has_middle = true,
        .pattern = THEME_PATTERN_NONE, .pattern_color = RGB(0xFFFFFF), .pattern_size = 16, .pattern_opacity = 0,
    },
    [BUILTIN_THEME_FOREST] = {         /* deep greens, a faint slanted grain drifting down slowly */
        .name = "Forest",
        .text = RGB(0xF2F7EE), .text_dim = RGB(0xB5C9AE), .accent = RGB(0xE8B04A), .panel = RGB(0x12261A),
        .highlight = RGB(0x2E6A46), .tab_active = RGB(0x2E6A46), .tab_inactive = RGB(0x173A26),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x24563A), .bottom = RGB(0x0A1A12),
        .pattern = THEME_PATTERN_DIAGONAL, .pattern_color = RGB(0xA8E0A0), .pattern_size = 32, .pattern_opacity = 6,
        .motion = THEME_MOTION_DOWN_LEFT, .speed = 1,
    },
    [BUILTIN_THEME_CAMPFIRE] = {       /* a dark night warming to an ember glow at the bottom, sparks rising */
        .name = "Campfire",
        .text = RGB(0xFFF3E8), .text_dim = RGB(0xD8B8A8), .accent = RGB(0xFF9A3C), .panel = RGB(0x231210),
        .highlight = RGB(0x7A3220), .tab_active = RGB(0x7A3220), .tab_inactive = RGB(0x3A1A14),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x120A0E), .middle = RGB(0x3A1410), .bottom = RGB(0x8A3414), .has_middle = true,
        .overlay = THEME_OVERLAY_EMBERS,
        .pattern = THEME_PATTERN_NONE, .pattern_color = RGB(0xFFFFFF), .pattern_size = 16, .pattern_opacity = 0,
    },
    [BUILTIN_THEME_SYNTHWAVE] = {      /* a violet sky warming to hot pink, the banded sun, a pink grid, palms and stars */
        .name = "Synthwave",
        .text = RGB(0xFFFFFF), .text_dim = RGB(0xD8B8F0), .accent = RGB(0xFF3CC8), .panel = RGB(0x1A0830),
        .highlight = RGB(0x6A1E8A), .tab_active = RGB(0x6A1E8A), .tab_inactive = RGB(0x2E0E4A),
        .direction = THEME_DIR_VERTICAL,
        .top = RGB(0x12062C), .middle = RGB(0x4A125E), .bottom = RGB(0xB82A6E), .has_middle = true,
        .effect = THEME_EFFECT_HORIZON, .palms = true, .overlay = THEME_OVERLAY_STARS,
        .pattern = THEME_PATTERN_NONE, .pattern_color = RGB(0xFFFFFF), .pattern_size = 16, .pattern_opacity = 0,
    },
};

const char *builtin_theme_name (int choice) {
    if (choice <= BUILTIN_THEME_FROM_CARD || choice >= BUILTIN_THEME_COUNT) {
        return "From SD Card";
    }
    return looks[choice].name;
}

void builtin_theme_apply (theme_t *theme, int choice) {
    if (choice <= BUILTIN_THEME_FROM_CARD || choice >= BUILTIN_THEME_COUNT) {
        choice = BUILTIN_THEME_MIDNIGHT;     /* the default look */
    }
    const look_t *look = &looks[choice];

    strncpy(theme->name, look->name, sizeof(theme->name) - 1);
    theme->text = look->text;
    theme->text_dim = look->text_dim;
    theme->accent = look->accent;
    theme->panel = look->panel;
    theme->highlight = look->highlight;
    theme->tab_active = look->tab_active;
    theme->tab_inactive = look->tab_inactive;
    if (look->border.a) {
        theme->border = look->border;
        theme->tab_active_border = look->tab_active_border;
        theme->tab_inactive_border = look->tab_inactive_border;
    }
    theme->bg_type = look->ocean ? THEME_BG_OCEAN : look->sky ? THEME_BG_SKY : THEME_BG_GRADIENT;
    theme->time_of_day = look->time_of_day;
    theme->overlay = look->overlay;
    theme->effect = look->effect;
    theme->palms = look->palms;
    theme->pattern_motion = look->motion;
    if (look->speed > 0) {
        theme->pattern_speed = look->speed;
    }
    theme->direction = look->direction;
    theme->color1 = look->top;
    theme->color2 = look->bottom;
    theme->color3 = look->middle;
    theme->use_color3 = look->has_middle;
    theme->dither = true;
    theme->pattern = look->pattern;
    theme->pattern_color = look->pattern_color;
    theme->pattern_size = look->pattern_size;
    theme->pattern_opacity = look->pattern_opacity;
}
