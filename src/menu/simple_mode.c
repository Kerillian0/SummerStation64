#include <string.h>
#include <libdragon.h>

#include "games_filter.h"
#include "menu_options.h"
#include "my_collections.h"
#include "safe_mode.h"
#include "simple_mode.h"
#include "sound.h"
#include "tabs.h"
#include "ui_components.h"

#define LEAVE_MS    (3000)      /* L + R + Z held this long turns it off */
#define SHOW_MS     (500)       /* the countdown shows from here: not for a brush of the buttons */
#define NOTE_MS     (2500)      /* "Simple Mode is off" */
#define PINNED      (100)       /* option simple_mode: 0 off, 1 + a games_tab_t, or this + a collection's or folder's place on the bar */
#define LIST        (200)       /* ... or the ticked games (simple_pick.h) */

static uint64_t held_since = 0;     /* 0: not held */
static uint64_t note_until = 0;
static bool letting_go = false;     /* just turned off: the buttons do nothing until they are let go */

static bool left_list = false;      /* simple_mode_take_left() */

bool simple_mode_on (void) {
    return options_get(OPTION_SIMPLE_MODE) != 0 && !safe_mode_active();
}

int simple_mode_collection (void) {
    for (int k = 0; k < my_collections_count(); k++) {
        if (strcmp(my_collections_name(k), SIMPLE_MODE_COLLECTION) == 0) {
            return k;
        }
    }
    return -1;
}

bool simple_mode_list (void) {
    return options_get(OPTION_SIMPLE_MODE) == LIST && !safe_mode_active();
}

bool simple_mode_take_left (void) {
    bool now = left_list;
    left_list = false;
    return now;
}

games_tab_t simple_mode_tab (void) {
    int value = options_get(OPTION_SIMPLE_MODE);
    games_tab_t tab = GAMES_TAB_GAMES;
    if (value == LIST) {
        return (my_collections_games(simple_mode_collection()) > 0) ? GAMES_TAB_PINNED1 : GAMES_TAB_GAMES;
    }
    if (value >= PINNED) {
        tab = (games_tab_t) (GAMES_TAB_PINNED1 + value - PINNED);
        if (tab > GAMES_TAB_PINNED8 || (tabs_pinned_collection(tab) < 0 && !tabs_pinned_folder(tab))) {
            tab = GAMES_TAB_GAMES;      /* its collection or folder is gone */
        }
    } else if (value > 0 && value <= GAMES_TAB_HACKS + 1 && value != GAMES_TAB_FOLDERS + 1) {
        tab = (games_tab_t) (value - 1);
    }
    return tab;
}

static void start (menu_t *menu, int value) {
    options_set(OPTION_SIMPLE_MODE, value);
    games_filter_show_all(menu);    /* C-up and C-down can't change it any more */
    held_since = 0;
    note_until = 0;
    left_list = false;
    tabs_open(menu, simple_mode_tab());
    debugf("simple mode: on (%d)\n", value);
}

void simple_mode_start (menu_t *menu, games_tab_t tab) {
    start(menu, (tab >= GAMES_TAB_PINNED1) ? PINNED + (tab - GAMES_TAB_PINNED1) : 1 + tab);
}

void simple_mode_start_list (menu_t *menu) {
    start(menu, LIST);
}

bool simple_mode_buttons (joypad_buttons_t *pressed) {
    if (!simple_mode_on() && !letting_go) {
        return false;
    }
    pressed->l = pressed->r = pressed->z = pressed->start = 0;
    pressed->c_up = pressed->c_down = 0;
    return true;
}

void simple_mode_poll (void) {
    if (!simple_mode_on() && !letting_go) {
        return;
    }
    bool any = false, all = false;
    JOYPAD_PORT_FOREACH (port) {
        joypad_buttons_t now = joypad_get_buttons(port);    /* "held" is false on the frame a button goes down */
        any = any || now.l || now.r || now.z || now.start;
        all = all || (now.l && now.r && now.z);
    }
    if (letting_go) {
        letting_go = any;
        return;
    }
    if (!all) {
        held_since = 0;
        return;
    }
    uint64_t now_ms = get_ticks_ms();
    if (held_since == 0) {
        held_since = now_ms;
    } else if (now_ms - held_since >= LEAVE_MS) {
        left_list = simple_mode_list();
        options_set(OPTION_SIMPLE_MODE, 0);
        held_since = 0;
        letting_go = true;
        note_until = get_ticks_ms() + NOTE_MS;
        sound_play_effect(SFX_SETTING);
        debugf("simple mode: off\n");
    }
}

void simple_mode_draw (void) {
    uint64_t now = get_ticks_ms();
    if (held_since != 0 && now - held_since >= SHOW_MS) {
        int left = (LEAVE_MS - (int) (now - held_since) + 999) / 1000;
        ui_components_messagebox_draw("Keep holding to leave Simple Mode: %d", (left < 1) ? 1 : left);
    } else if (now < note_until) {
        ui_components_messagebox_draw("Simple Mode is off.\n\nThe tabs, Options and Settings are back.");
    }
}
