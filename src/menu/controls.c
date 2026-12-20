#include <string.h>
#include <libdragon.h>

#include "controls.h"
#include "cover_grid_move.h"
#include "screenshot.h"
#include "simple_mode.h"
#include "letter_wheel.h"
#include "menu_features.h"
#include "box_motion.h"

#define HOLD_TIME_MS    (500)

static bool launch_request = false;
static bool a_pending = false;
static uint64_t a_pressed_at;

static bool a_is_held (void) {
    JOYPAD_PORT_FOREACH (i) {
        // Current state; "held" would be false on the frame A goes down.
        if (joypad_get_buttons(i).a) {
            return true;
        }
    }
    return false;
}

/* Tells a tap of A from a hold, and turns either into a normal "enter". */
static void controls_tap_or_hold (menu_t *menu) {
    bool quick = features_enabled(FEATURE_QUICK_LAUNCH);
    bool hybrid = features_enabled(FEATURE_HOLD_LAUNCH);

    launch_request = false;

    if (simple_mode_on()) {
        launch_request = menu->actions.enter;   /* A starts the game: no info page (simple_mode.h) */
        a_pending = false;
        return;
    }
    if (!quick && !hybrid) {
        a_pending = false;
        return;
    }

    if (menu->actions.enter) {
        a_pending = true;
        a_pressed_at = get_ticks_ms();
    }

    if (!a_pending) {
        return;
    }

    /* Nothing else happens until we know which kind of press it is. */
    menu->actions = (typeof(menu->actions)) {0};

    bool held = a_is_held();
    bool long_press = held && ((get_ticks_ms() - a_pressed_at) >= HOLD_TIME_MS);

    if (long_press || !held) {
        a_pending = false;
        menu->actions.enter = true;
        launch_request = quick ? !long_press : long_press;
    }
}

const char *controls_rom_hint (void) {
    if (features_enabled(FEATURE_QUICK_LAUNCH)) {
        return "A: Start, Hold: Info";
    }
    if (features_enabled(FEATURE_HOLD_LAUNCH)) {
        return "A: Info, Hold: Start";
    }
    return "A: Load";
}

static bool flip_request = false;
static bool was_vertical = false;

static int filter_request = 0;

/* Up (-1) or down (+1) as the D-Pad or stick gave it, repeats included, before it was turned into "scroll". */
static int row_request = 0;

int controls_grid_rows (menu_t *menu) {
    int rows = row_request;
    row_request = 0;
    flip_request = false;
    if (rows == 0 && menu->actions.go_fast) {
        rows = menu->actions.go_down ? COVER_GRID_ROWS : (menu->actions.go_up ? -COVER_GRID_ROWS : 0);
    }
    if (rows != 0) {
        menu->actions.go_up = false;
        menu->actions.go_down = false;
    }
    return rows;
}

int controls_consume_filter_step (void) {
    int request = filter_request;
    filter_request = 0;
    return request;
}

/* C-up or C-down held: they step the Games filter, so they must not also scroll. */
static bool c_vertical_is_held (void) {
    JOYPAD_PORT_FOREACH (i) {
        joypad_8way_t dir = joypad_get_direction(i, JOYPAD_2D_C);
        if (dir == JOYPAD_8WAY_UP || dir == JOYPAD_8WAY_DOWN) {
            return true;
        }
    }
    return false;
}

bool controls_consume_flip_request (void) {
    bool request = flip_request;
    flip_request = false;
    return request;
}

/* Straight up or straight down only, so a sloppy sideways push doesn't flip the box. */
static bool vertical_is_held (void) {
    JOYPAD_PORT_FOREACH (i) {
        joypad_8way_t dir = joypad_get_direction(i, JOYPAD_2D_DPAD | JOYPAD_2D_STICK);
        if (dir == JOYPAD_8WAY_UP || dir == JOYPAD_8WAY_DOWN) {
            return true;
        }
    }
    return false;
}

void controls_rom_actions (const char **tap, const char **hold) {
    if (features_enabled(FEATURE_QUICK_LAUNCH)) {
        *tap = "Play";
        *hold = "Info";
    } else if (features_enabled(FEATURE_HOLD_LAUNCH)) {
        *tap = "Info";
        *hold = "Play";
    } else {
        *tap = "Info";
        *hold = NULL;
    }
}

void controls_request_launch (bool launch) {
    launch_request = launch;
}

bool controls_consume_launch_request (void) {
    bool request = launch_request;
    launch_request = false;
    return request;
}

void controls_remap_tabs (menu_t *menu, bool horizontal) {
    row_request = 0;
    /* Z held on the Games list's covers: the letter dial (letter_wheel.h). */
    letter_wheel_state_t wheel = (horizontal && !simple_mode_on()) ? letter_wheel_process(menu) : LETTER_WHEEL_IDLE;
    if (wheel == LETTER_WHEEL_BUSY) {
        memset(&menu->actions, 0, sizeof(menu->actions));
        filter_request = 0;
        flip_request = false;
        was_vertical = vertical_is_held();
        return;
    }
    if (horizontal && box_motion_process(menu)) {
        /* B is held: the stick turns the 3D Box, and nothing else happens.
           Up still held when B is let go doesn't turn the box over. */
        memset(&menu->actions, 0, sizeof(menu->actions));
        filter_request = 0;
        flip_request = false;
        was_vertical = vertical_is_held();
        return;
    }
    joypad_buttons_t pressed = screenshot_pressed();  /* as the menu sees them: "Hold L + R" holds L and R back */

    filter_request = pressed.c_up ? 1 : (pressed.c_down ? -1 : 0);

    if (horizontal) {
        if (!menu->actions.go_left && !menu->actions.go_right && !c_vertical_is_held()) {
            row_request = menu->actions.go_up ? -1 : (menu->actions.go_down ? 1 : 0);
        }
        bool updown = features_enabled(FEATURE_UPDOWN_SCROLL) && !c_vertical_is_held();
        bool previous = menu->actions.go_left || (updown && menu->actions.go_up);
        bool next = menu->actions.go_right || (updown && menu->actions.go_down);
        menu->actions.go_up = previous;
        menu->actions.go_down = next;

        /* One flip per press, however long the direction is held. */
        bool vertical = vertical_is_held();
        flip_request = !updown && vertical && !was_vertical;
        was_vertical = vertical;
    }

    menu->actions.go_left = pressed.l;
    menu->actions.go_right = pressed.r;
    menu->actions.options = (wheel == LETTER_WHEEL_TAP) || (wheel == LETTER_WHEEL_IDLE && pressed.z);  // a tap of Z, where it opens the dial when held
    menu->actions.lz_context = false;

    controls_tap_or_hold(menu);
    if (a_pending) {
        row_request = 0;    /* A is down: nothing else happens until it is a tap or a hold */
    }
}
