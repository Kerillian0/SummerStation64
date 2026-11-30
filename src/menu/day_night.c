#include <stdio.h>
#include <time.h>
#include <libdragon.h>

#include "day_night.h"
#include "card_themes.h"
#include "fonts.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "sound.h"
#include "theme.h"

#define CHECK_MS    (10000)     /* how often the clock is looked at */

static bool night = false;
static bool decided = false;        /* night has been worked out at least once */
static uint32_t checked_at = 0;

/* What the clock says now: true at night. */
static bool night_by_clock (void) {
    if (safe_mode_active() || options_get(OPTION_NIGHT_THEME) == 0) {
        return false;
    }
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    if (!t || t->tm_year < 100) {
        return false;   /* the clock isn't set (before 2000): stay day */
    }
    int from = options_get(OPTION_NIGHT_FROM), to = options_get(OPTION_DAY_FROM);
    int h = t->tm_hour;
    if (from == to) {
        return false;
    }
    return (from < to) ? (h >= from && h < to) : (h >= from || h < to);   /* usually across midnight */
}

bool day_night_is_night (void) {
    if (!decided) {
        decided = true;
        night = night_by_clock();   /* at start-up, before the first theme is read */
        checked_at = get_ticks_ms();
        debugf("day/night: %s at start-up\n", night ? "night" : "day");
    }
    return night;
}

static void apply (bool now_night) {
    night = now_night;
    card_themes_note_night();
    theme_reload();
    sound_reload_files();   /* its sounds and music (the same song keeps playing) */
    fonts_restyle();
    debugf("day/night: now %s\n", night ? "night" : "day");
}

static bool may_switch (menu_t *menu) {
    return menu->mode == MENU_MODE_BROWSER || menu->mode == MENU_MODE_FAVORITE || menu->mode == MENU_MODE_HISTORY;
}

void day_night_poll (menu_t *menu) {
    day_night_is_night();
    uint32_t now = get_ticks_ms();
    if (now - checked_at < CHECK_MS) {
        return;
    }
    checked_at = now;
    bool want = night_by_clock();
    if (want != night && may_switch(menu)) {
        apply(want);
    }
}

void day_night_changed (menu_t *menu) {
    (void) menu;
    day_night_is_night();
    bool want = night_by_clock();
    if (want != night) {
        apply(want);
    } else if (night) {
        apply(true);    /* another Night Theme chosen while it's night: show it */
    }
}

const char *day_night_theme_name (int value) {
    if (value == 0) {
        return "Off";
    }
    return card_themes_choice_name(value - 1);
}

const char *day_night_hour_name (int value) {
    static char text[24][8];
    if (value < 0 || value > 23) {
        return "";
    }
    if (options_get(OPTION_CLOCK_24H)) {
        snprintf(text[value], sizeof(text[0]), "%d:00", value);
    } else {
        int h12 = value % 12;
        snprintf(text[value], sizeof(text[0]), "%d %s", h12 ? h12 : 12, (value < 12) ? "AM" : "PM");
    }
    return text[value];
}
