/**
 * @file theme_parse.c
 * @brief Reads a theme.ini file into a theme.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "theme_parse.h"

static char *trim (char *s) {
    while (isspace((unsigned char) *s)) {
        s++;
    }
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char) end[-1])) {
        end--;
    }
    *end = '\0';
    return s;
}

static bool parse_hex_color (const char *v, color_t *out) {
    if (*v == '#') {
        v++;
    }
    if (strlen(v) != 6) {
        return false;
    }
    char *end;
    unsigned long n = strtoul(v, &end, 16);
    if (*end != '\0') {
        return false;
    }
    *out = RGBA32((n >> 16) & 0xFF, (n >> 8) & 0xFF, n & 0xFF, 0xFF);
    return true;
}

static void parse_int (const char *v, int *out, int min, int max) {
    char *end;
    long n = strtol(v, &end, 10);
    if (end != v) {
        if (n < min) n = min;
        if (n > max) n = max;
        *out = (int) n;
    }
}

static void copy_str (char *dst, size_t size, const char *src) {
    strncpy(dst, src, size - 1);
    dst[size - 1] = '\0';
}

static void apply_key (theme_t *t, const char *section, const char *key, const char *v) {
    if (!strcasecmp(section, "theme")) {
        if (!strcasecmp(key, "name")) copy_str(t->name, sizeof(t->name), v);
        else if (!strcasecmp(key, "author")) copy_str(t->author, sizeof(t->author), v);
    } else if (!strcasecmp(section, "colors")) {
        if (!strcasecmp(key, "text")) parse_hex_color(v, &t->text);
        else if (!strcasecmp(key, "text_dim")) parse_hex_color(v, &t->text_dim);
        else if (!strcasecmp(key, "accent")) parse_hex_color(v, &t->accent);
        else if (!strcasecmp(key, "panel")) parse_hex_color(v, &t->panel);
        else if (!strcasecmp(key, "border")) parse_hex_color(v, &t->border);
        else if (!strcasecmp(key, "highlight")) parse_hex_color(v, &t->highlight);
        else if (!strcasecmp(key, "tab_active")) parse_hex_color(v, &t->tab_active);
        else if (!strcasecmp(key, "tab_inactive")) parse_hex_color(v, &t->tab_inactive);
        else if (!strcasecmp(key, "tab_active_border")) parse_hex_color(v, &t->tab_active_border);
        else if (!strcasecmp(key, "tab_inactive_border")) parse_hex_color(v, &t->tab_inactive_border);
    } else if (!strcasecmp(section, "background")) {
        if (!strcasecmp(key, "type")) {
            if (!strcasecmp(v, "solid")) t->bg_type = THEME_BG_SOLID;
            else if (!strcasecmp(v, "gradient")) t->bg_type = THEME_BG_GRADIENT;
            else if (!strcasecmp(v, "image")) t->bg_type = THEME_BG_IMAGE;
            else if (!strcasecmp(v, "ocean")) t->bg_type = THEME_BG_OCEAN;
            else if (!strcasecmp(v, "sky")) t->bg_type = THEME_BG_SKY;
        } else if (!strcasecmp(key, "overlay")) {
            for (int o = 0; o < THEME_OVERLAY_COUNT; o++) {
                if (!strcasecmp(v, theme_overlay_name(o))) {
                    t->overlay = (theme_overlay_t) o;
                }
            }
        } else if (!strcasecmp(key, "time_of_day")) {
            t->time_of_day = (atoi(v) != 0);
        } else if (!strcasecmp(key, "effect")) {
            for (int e = 0; e < THEME_EFFECT_COUNT; e++) {
                if (!strcasecmp(v, theme_effect_name(e))) {
                    t->effect = (theme_effect_t) e;
                }
            }
        } else if (!strcasecmp(key, "vignette")) {
            int n = atoi(v);
            t->vignette = (n < 0) ? 0 : ((n > THEME_VIGNETTE_MAX) ? THEME_VIGNETTE_MAX : n);
        } else if (!strcasecmp(key, "palms")) {
            t->palms = (atoi(v) != 0);
        } else if (!strcasecmp(key, "breathe")) {
            int b = atoi(v);
            t->breathe = (b < 0) ? 0 : ((b > THEME_BREATHE_MAX) ? THEME_BREATHE_MAX : b);
        } else if (!strcasecmp(key, "drift")) {
            int d = atoi(v);
            t->drift = (d < 0) ? 0 : ((d > THEME_DRIFT_MAX) ? THEME_DRIFT_MAX : d);
        } else if (!strcasecmp(key, "direction")) {
            if (!strcasecmp(v, "vertical")) t->direction = THEME_DIR_VERTICAL;
            else if (!strcasecmp(v, "horizontal")) t->direction = THEME_DIR_HORIZONTAL;
            else if (!strcasecmp(v, "diagonal")) t->direction = THEME_DIR_DIAGONAL;
            else if (!strcasecmp(v, "radial")) t->direction = THEME_DIR_RADIAL;
        } else if (!strcasecmp(key, "color1")) {
            parse_hex_color(v, &t->color1);
        } else if (!strcasecmp(key, "color2")) {
            parse_hex_color(v, &t->color2);
        } else if (!strcasecmp(key, "color3")) {
            t->use_color3 = parse_hex_color(v, &t->color3);
        } else if (!strcasecmp(key, "dither")) {
            t->dither = (atoi(v) != 0);
        } else if (!strcasecmp(key, "image")) {
            copy_str(t->image, sizeof(t->image), v);
        }
    } else if (!strcasecmp(section, "features")) {
        feature_t f = feature_from_key(key);
        if (f < FEATURE_COUNT) {
            t->features[f] = (atoi(v) != 0) ? 1 : 0;
        }
    } else if (!strcasecmp(section, "pattern")) {
        if (!strcasecmp(key, "style")) {
            if (!strcasecmp(v, "none")) t->pattern = THEME_PATTERN_NONE;
            else if (!strcasecmp(v, "stripes")) t->pattern = THEME_PATTERN_STRIPES;
            else if (!strcasecmp(v, "diagonal")) t->pattern = THEME_PATTERN_DIAGONAL;
            else if (!strcasecmp(v, "checker")) t->pattern = THEME_PATTERN_CHECKER;
            else if (!strcasecmp(v, "dots")) t->pattern = THEME_PATTERN_DOTS;
            else if (!strcasecmp(v, "grid")) t->pattern = THEME_PATTERN_GRID;
            else if (!strcasecmp(v, "scanlines")) t->pattern = THEME_PATTERN_SCANLINES;
            else if (!strcasecmp(v, "hexagons")) t->pattern = THEME_PATTERN_HEXAGONS;
            else if (!strcasecmp(v, "triangles")) t->pattern = THEME_PATTERN_TRIANGLES;
            else if (!strcasecmp(v, "waves")) t->pattern = THEME_PATTERN_WAVES;
            else if (!strcasecmp(v, "chevrons")) t->pattern = THEME_PATTERN_CHEVRONS;
            else if (!strcasecmp(v, "bricks")) t->pattern = THEME_PATTERN_BRICKS;
            else if (!strcasecmp(v, "zigzag")) t->pattern = THEME_PATTERN_ZIGZAG;
            else if (!strcasecmp(v, "plus")) t->pattern = THEME_PATTERN_PLUS;
            else if (!strcasecmp(v, "stars")) t->pattern = THEME_PATTERN_STARS;
            else if (!strcasecmp(v, "circuit")) t->pattern = THEME_PATTERN_CIRCUIT;
        } else if (!strcasecmp(key, "color")) {
            parse_hex_color(v, &t->pattern_color);
        } else if (!strcasecmp(key, "size")) {
            parse_int(v, &t->pattern_size, 2, 128);
        } else if (!strcasecmp(key, "opacity")) {
            parse_int(v, &t->pattern_opacity, 0, 100);
        } else if (!strcasecmp(key, "motion")) {
            for (int m = 0; m < THEME_MOTION_COUNT; m++) {
                if (!strcasecmp(v, theme_motion_name(m))) {
                    t->pattern_motion = (theme_motion_t) m;
                }
            }
        } else if (!strcasecmp(key, "speed")) {
            parse_int(v, &t->pattern_speed, 1, THEME_SPEED_MAX);
        }
    }
}

const char *theme_effect_name (int effect) {
    static const char *const names[THEME_EFFECT_COUNT] = { "none", "aurora", "horizon", "starfield", "planet", "nebula" };
    return (effect >= 0 && effect < THEME_EFFECT_COUNT) ? names[effect] : "none";
}

const char *theme_overlay_name (int overlay) {
    static const char *const names[THEME_OVERLAY_COUNT] = { "none", "snow", "leaves", "fireflies", "petals", "season", "embers", "rain", "storm", "stars", "bubbles", "confetti", "dust" };
    return (overlay >= 0 && overlay < THEME_OVERLAY_COUNT) ? names[overlay] : "none";
}

const char *theme_motion_name (int motion) {
    static const char *const names[THEME_MOTION_COUNT] = {
        "none", "left", "right", "up", "down", "up-left", "up-right", "down-left", "down-right"
    };
    return (motion >= 0 && motion < THEME_MOTION_COUNT) ? names[motion] : "none";
}

bool theme_parse_file (theme_t *t, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        return false;
    }

    char line[160];
    char section[32] = "";

    while (fgets(line, sizeof(line), f)) {
        char *s = trim(line);
        if (*s == '\0' || *s == ';' || *s == '#') {
            continue;
        }
        if (*s == '[') {
            char *end = strchr(s, ']');
            if (end) {
                *end = '\0';
                copy_str(section, sizeof(section), trim(s + 1));
            }
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        apply_key(t, section, trim(s), trim(eq + 1));
    }

    fclose(f);
    return true;
}

/* ---------- writing ---------- */

static void write_color (FILE *f, const char *key, color_t c) {
    fprintf(f, "%s = %02X%02X%02X\n", key, c.r, c.g, c.b);
}

static const char *bg_type_name (theme_bg_type_t type) {
    switch (type) {
        case THEME_BG_SOLID: return "solid";
        case THEME_BG_IMAGE: return "image";
        case THEME_BG_OCEAN: return "ocean";
        case THEME_BG_SKY: return "sky";
        case THEME_BG_GRADIENT:
        default: return "gradient";
    }
}

static const char *direction_name (theme_dir_t dir) {
    switch (dir) {
        case THEME_DIR_HORIZONTAL: return "horizontal";
        case THEME_DIR_DIAGONAL: return "diagonal";
        case THEME_DIR_RADIAL: return "radial";
        case THEME_DIR_VERTICAL:
        default: return "vertical";
    }
}

static const char *pattern_name (theme_pattern_t pattern) {
    switch (pattern) {
        case THEME_PATTERN_STRIPES: return "stripes";
        case THEME_PATTERN_DIAGONAL: return "diagonal";
        case THEME_PATTERN_CHECKER: return "checker";
        case THEME_PATTERN_DOTS: return "dots";
        case THEME_PATTERN_GRID: return "grid";
        case THEME_PATTERN_SCANLINES: return "scanlines";
        case THEME_PATTERN_HEXAGONS: return "hexagons";
        case THEME_PATTERN_TRIANGLES: return "triangles";
        case THEME_PATTERN_WAVES: return "waves";
        case THEME_PATTERN_CHEVRONS: return "chevrons";
        case THEME_PATTERN_BRICKS: return "bricks";
        case THEME_PATTERN_ZIGZAG: return "zigzag";
        case THEME_PATTERN_PLUS: return "plus";
        case THEME_PATTERN_STARS: return "stars";
        case THEME_PATTERN_CIRCUIT: return "circuit";
        case THEME_PATTERN_NONE:
        default: return "none";
    }
}

bool theme_write_file (const theme_t *t, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }

    fprintf(f, "; Made with the theme editor in SummerStation64's Settings.\n");
    fprintf(f, "[theme]\nname = %s\n", t->name);
    if (t->author[0]) {
        fprintf(f, "author = %s\n", t->author);
    }

    fprintf(f, "\n[colors]\n");
    write_color(f, "text", t->text);
    write_color(f, "text_dim", t->text_dim);
    write_color(f, "accent", t->accent);
    write_color(f, "panel", t->panel);
    write_color(f, "border", t->border);
    write_color(f, "highlight", t->highlight);
    write_color(f, "tab_active", t->tab_active);
    write_color(f, "tab_inactive", t->tab_inactive);
    write_color(f, "tab_active_border", t->tab_active_border);
    write_color(f, "tab_inactive_border", t->tab_inactive_border);

    fprintf(f, "\n[background]\ntype = %s\n", bg_type_name(t->bg_type));
    write_color(f, "color1", t->color1);
    write_color(f, "color2", t->color2);
    if (t->use_color3) {
        write_color(f, "color3", t->color3);
    } else {
        fprintf(f, "color3 = none\n");
    }
    fprintf(f, "direction = %s\ndither = %d\n", direction_name(t->direction), t->dither ? 1 : 0);
    if (t->bg_type == THEME_BG_SKY) {
        fprintf(f, "drift = %d\n", t->drift);
        if (t->time_of_day) {
            fprintf(f, "time_of_day = 1\n");
        }
    }
    if (t->image[0]) {
        fprintf(f, "image = %s\n", t->image);
    }
    if (t->overlay != THEME_OVERLAY_NONE) {
        fprintf(f, "overlay = %s\n", theme_overlay_name(t->overlay));
    }
    if (t->effect != THEME_EFFECT_NONE) {
        fprintf(f, "effect = %s\n", theme_effect_name(t->effect));
    }
    if (t->effect == THEME_EFFECT_HORIZON && t->palms) {
        fprintf(f, "palms = 1\n");
    }
    if (t->vignette > 0) {
        fprintf(f, "vignette = %d\n", t->vignette);
    }
    if (t->breathe > 0 && (t->bg_type == THEME_BG_SOLID || t->bg_type == THEME_BG_GRADIENT)) {
        fprintf(f, "breathe = %d\n", t->breathe);
    }

    fprintf(f, "\n[pattern]\nstyle = %s\n", pattern_name(t->pattern));
    write_color(f, "color", t->pattern_color);
    fprintf(f, "size = %d\nopacity = %d\n", t->pattern_size, t->pattern_opacity);
    if (t->pattern_motion != THEME_MOTION_NONE) {
        fprintf(f, "motion = %s\nspeed = %d\n", theme_motion_name(t->pattern_motion), t->pattern_speed);
    }

    bool any = false;
    for (int i = 0; i < FEATURE_COUNT; i++) {
        if (t->features[i] != FEATURE_UNSET) {
            if (!any) {
                fprintf(f, "\n[features]\n");
                any = true;
            }
            fprintf(f, "%s = %d\n", feature_key((feature_t) i), t->features[i] ? 1 : 0);
        }
    }

    bool ok = !ferror(f);
    return (fclose(f) == 0) && ok;
}
