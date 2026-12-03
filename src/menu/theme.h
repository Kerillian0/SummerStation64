/**
 * @file theme.h
 * @brief Theme loading and background generation for the menu.
 *
 * Reads sd:/menu/theme/theme.ini (written by the SC64 Theme Maker) and
 * builds the background once at startup. Missing or invalid keys fall
 * back to the built-in default theme.
 */

#ifndef THEME_H__
#define THEME_H__

#include <stdbool.h>
#include <libdragon.h>

#include "menu_features.h"

#define THEME_INI_PATH  "sd:/menu/theme/theme.ini"
#define THEME_TXT_PATH  "sd:/menu/theme/theme.txt"  /* as saved by the Theme Maker */

typedef enum {
    THEME_BG_SOLID,
    THEME_BG_GRADIENT,
    THEME_BG_IMAGE,
    THEME_BG_OCEAN,     /* water seen from above with a net of foam lines: color1 water, color2 foam */
    THEME_BG_SKY,       /* a night sky with soft clouds drifting: color1 the glow at the bottom, color2 the sky above, color3 the clouds */
} theme_bg_type_t;

typedef enum {
    THEME_DIR_VERTICAL,
    THEME_DIR_HORIZONTAL,
    THEME_DIR_DIAGONAL,
    THEME_DIR_RADIAL,
} theme_dir_t;

typedef enum {
    THEME_PATTERN_NONE,
    THEME_PATTERN_STRIPES,
    THEME_PATTERN_DIAGONAL,
    THEME_PATTERN_CHECKER,
    THEME_PATTERN_DOTS,
    THEME_PATTERN_GRID,
    THEME_PATTERN_SCANLINES,
    THEME_PATTERN_HEXAGONS,     /**< a honeycomb (a little taller than true, so it repeats every 2 x size) */
    THEME_PATTERN_TRIANGLES,
    THEME_PATTERN_WAVES,
    THEME_PATTERN_CHEVRONS,
    THEME_PATTERN_BRICKS,
    THEME_PATTERN_ZIGZAG,
    THEME_PATTERN_PLUS,
    THEME_PATTERN_STARS,        /**< small four-pointed sparkles */
    THEME_PATTERN_CIRCUIT,      /**< traces and pads, repeating every 4 x size (the share code holds up to 15 patterns) */
} theme_pattern_t;

/** Which way a pattern moves (theme.ini [pattern] `motion`). */
typedef enum {
    THEME_MOTION_NONE,
    THEME_MOTION_LEFT,
    THEME_MOTION_RIGHT,
    THEME_MOTION_UP,
    THEME_MOTION_DOWN,
    THEME_MOTION_UP_LEFT,
    THEME_MOTION_UP_RIGHT,
    THEME_MOTION_DOWN_LEFT,
    THEME_MOTION_DOWN_RIGHT,
    THEME_MOTION_COUNT
} theme_motion_t;

/** A background effect (theme.ini [background] `effect`; bg_effect.h). New ones go last. */
typedef enum {
    THEME_EFFECT_NONE,
    THEME_EFFECT_AURORA,
    THEME_EFFECT_HORIZON,
    THEME_EFFECT_STARFIELD,
    THEME_EFFECT_PLANET,
    THEME_EFFECT_NEBULA,
    THEME_EFFECT_COUNT
} theme_effect_t;

/** Something drifting over the background (theme.ini [background] `overlay`; overlay.h). */
typedef enum {
    THEME_OVERLAY_NONE,
    THEME_OVERLAY_SNOW,
    THEME_OVERLAY_LEAVES,
    THEME_OVERLAY_FIREFLIES,
    THEME_OVERLAY_PETALS,
    THEME_OVERLAY_SEASON,       /**< the season's, by the clock's month */
    THEME_OVERLAY_EMBERS,       /**< orange sparks rising and fading (new kinds go last: their numbers are kept) */
    THEME_OVERLAY_RAIN,         /**< thin streaks falling at a slant */
    THEME_OVERLAY_STORM,        /**< heavier rain, and now and then lightning lights the sky */
    THEME_OVERLAY_STARS,        /**< still stars twinkling, and now and then a shooting star */
    THEME_OVERLAY_BUBBLES,      /**< bubbles rising and wobbling */
    THEME_OVERLAY_CONFETTI,     /**< colored scraps of paper tumbling down */
    THEME_OVERLAY_DUST,         /**< a few soft specks wandering, lit where an unseen sunbeam crosses */
    THEME_OVERLAY_COUNT
} theme_overlay_t;

#define THEME_SPEED_USUAL   (3)     /**< a moving pattern's usual speed: 12 pixels a second */
#define THEME_SPEED_MAX     (10)    /**< the fastest: 40 pixels a second */

#define THEME_DRIFT_USUAL   (3)     /**< the sky's usual drift: one screen width every two minutes */
#define THEME_DRIFT_MAX     (10)    /**< the fastest: a screen width every 36 seconds */
#define THEME_VIGNETTE_MAX  (10)    /**< the darkest corners: 91% dark at the very corner */
#define THEME_BREATHE_MAX   (10)    /**< color breathing's widest swing: the hue turns 60 degrees either way */

typedef struct {
    char name[41];
    char author[41];

    color_t text;
    color_t text_dim;
    color_t accent;
    color_t panel;

    /* Original frame, tabs and list highlight. */
    color_t border;
    color_t highlight;
    color_t tab_active;
    color_t tab_inactive;
    color_t tab_active_border;
    color_t tab_inactive_border;

    theme_bg_type_t bg_type;
    theme_dir_t direction;
    color_t color1;
    color_t color2;
    color_t color3;
    bool use_color3;
    bool dither;
    theme_overlay_t overlay;    /* what the theme asks to drift over its background (the player's Overlay setting decides) */
    theme_effect_t effect;      /* drawn over the background, under the overlay (theme.ini `effect`; bg_effect.h) */
    bool palms;         /* the horizon effect: palm silhouettes either side (theme.ini `palms`) */
    int vignette;       /* darker corners, 0 none to THEME_VIGNETTE_MAX (theme.ini `vignette`; bg_effect.h) */
    bool time_of_day;   /* sky: its colors follow the clock (theme.ini `time_of_day`); the theme's own are the night look */
    int drift;          /* sky: how fast the clouds drift (theme.ini `drift`), 0 still to THEME_DRIFT_MAX; THEME_DRIFT_USUAL by default */
    int breathe;        /* solid and gradient: the colors' hue swings slowly back and forth, 6 degrees each way per step (theme.ini `breathe`), 0 off to THEME_BREATHE_MAX */
    char image[64];

    theme_pattern_t pattern;
    color_t pattern_color;
    int pattern_size;
    int pattern_opacity; /* 0-100 */
    theme_motion_t pattern_motion;  /* which way the pattern moves (theme.ini `motion`), THEME_MOTION_NONE still */
    int pattern_speed;  /* 1 to THEME_SPEED_MAX, 4 pixels a second each (theme.ini `speed`) */

    int8_t features[FEATURE_COUNT]; /* FEATURE_UNSET, 0 or 1 */
} theme_t;

/** Load theme settings from the SD card. Safe to call more than once. */
void theme_init (void);

/**
 * Load the theme again, after the player picks another one in Settings.
 * The background is rebuilt on the next draw. Call fonts_restyle() too, so
 * the text takes the new colors.
 */
void theme_reload (void);

/**
 * Show `t` in place of the theme in use, until theme_reload() (the theme
 * editor). Call fonts_restyle() too.
 * @param background True: the background too, made again on the next draw.
 *                   False: only the colors of what is drawn over it.
 */
void theme_preview (const theme_t *t, bool background);

/** True when `t`'s background is drawn each frame: changing it costs nothing. False for ocean and pattern sizes that need a stored picture (300 KB, about half a second to make). */
bool theme_drawn_live (const theme_t *t);

/** Fill `t` with the defaults a theme.ini starts from (no features set). */
void theme_defaults (theme_t *t);

/**
 * Fill `t` with the theme of a Settings choice (a built-in, "From SD Card" or
 * a card theme), without using it. Reads the card for the last two.
 * @return true if a file on the card was read.
 */
bool theme_load_choice (theme_t *t, int choice);

/** Accent From Cover: use `c` as the accent until theme_accent_restore() (each frame starts with the theme's own). */
void theme_accent_override (color_t c);
void theme_accent_restore (void);

/** Current theme (defaults if nothing was loaded). */
const theme_t *theme_get (void);

/** True if theme.ini was found and read from the SD card. */
bool theme_loaded_from_sd (void);

/**
 * Draw the background darkened the next time it is drawn (once): `dark` is
 * 0 for as usual up to 255 for black. Used by the fade-in.
 * theme_background_dimmed() then says whether that happened; it does not
 * when the player's own background picture is shown instead.
 */
void theme_background_dim (int dark);
bool theme_background_dimmed (void);

/**
 * Draw one part of the background again at its usual brightness, over a
 * darkened one. For parts of the screen where things sit straight on the
 * background and will be darkened as a whole afterwards (the fade-in):
 * otherwise the background there would be darkened twice.
 */
void theme_background_draw_part (int x0, int y0, int x1, int y1);

/**
 * Draw one part of the background over what is there, `alpha` of 255 see
 * through: what sits there fades toward the background, and the background
 * itself is unchanged (attract mode's dimming, attract.h).
 */
void theme_background_fade_part (int x0, int y0, int x1, int y1, int alpha);

/** Draw the background (drawn live, or the pre-built picture). Call right after rdpq_attach(). */
void theme_background_draw (void);

/**
 * Give the background's memory (600 KB) back, for screens that need the
 * room, such as the image viewer. A plain color is drawn until
 * theme_background_resume() is called; the background is then rebuilt the
 * next time it is drawn.
 */
void theme_background_suspend (void);
void theme_background_resume (void);

#endif /* THEME_H__ */
