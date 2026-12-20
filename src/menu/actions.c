#include <libdragon.h>

#include "animations.h"
#include "attract.h"
#include "screen_dim.h"
#include "screenshot.h"
#include "simple_mode.h"
#include "actions.h"


/* Held-direction repeat, timed by the clock so it is the same at 30 and at 60
   frames a second: a pause after the first step, then one step every 30 ms.
   (Stock counted frames: 8 frames, then every frame, which doubles in speed
   at 60.) */
#define ACTIONS_REPEAT_FIRST_MS (266)
#define ACTIONS_REPEAT_NEXT_MS  (30)


static uint64_t dir_repeat_at_ms;
static joypad_8way_t last_dir = JOYPAD_8WAY_NONE;


static void actions_clear (menu_t *menu) {
    menu->actions.go_up = false;
    menu->actions.go_down = false;
    menu->actions.go_left = false;
    menu->actions.go_right = false;
    menu->actions.go_fast = false;

    menu->actions.enter = false;
    menu->actions.back = false;
    menu->actions.options = false;
    menu->actions.settings = false;
    menu->actions.lz_context = false;
}

static void actions_update_direction (menu_t *menu) {
    joypad_8way_t held_dir = JOYPAD_8WAY_NONE;
    joypad_8way_t fast_dir = JOYPAD_8WAY_NONE;

    JOYPAD_PORT_FOREACH (i) {
        held_dir = joypad_get_direction(i, JOYPAD_2D_DPAD | JOYPAD_2D_STICK);
        fast_dir = joypad_get_direction(i, JOYPAD_2D_C);
        if (held_dir != JOYPAD_8WAY_NONE || fast_dir != JOYPAD_8WAY_NONE) {
            break;
        }
    }

    if (fast_dir != JOYPAD_8WAY_NONE) {
        held_dir = fast_dir;
        menu->actions.go_fast = true;
    }

    joypad_8way_t final_dir = held_dir;

    uint64_t now_ms = get_ticks_ms();

    if ((last_dir != held_dir) && (last_dir == JOYPAD_8WAY_NONE)) {
        dir_repeat_at_ms = now_ms + ACTIONS_REPEAT_FIRST_MS;
    } else if (now_ms < dir_repeat_at_ms) {
        final_dir = JOYPAD_8WAY_NONE;
    } else if (held_dir != JOYPAD_8WAY_NONE) {
        dir_repeat_at_ms = now_ms + ACTIONS_REPEAT_NEXT_MS;
    }

    if (final_dir != JOYPAD_8WAY_NONE) {
        animations_note_press();
    }

    switch (final_dir) {
        case JOYPAD_8WAY_NONE:
            break;
        case JOYPAD_8WAY_RIGHT:
            menu->actions.go_right = true;
            break;
        case JOYPAD_8WAY_UP_RIGHT:
            menu->actions.go_up = true;
            menu->actions.go_right = true;
            break;
        case JOYPAD_8WAY_UP:
            menu->actions.go_up = true;
            break;
        case JOYPAD_8WAY_UP_LEFT:
            menu->actions.go_up = true;
            menu->actions.go_left = true;
            break;
        case JOYPAD_8WAY_LEFT:
            menu->actions.go_left = true;
            break;
        case JOYPAD_8WAY_DOWN_LEFT:
            menu->actions.go_down = true;
            menu->actions.go_left = true;
            break;
        case JOYPAD_8WAY_DOWN:
            menu->actions.go_down = true;
            break;
        case JOYPAD_8WAY_DOWN_RIGHT:
            menu->actions.go_down = true;
            menu->actions.go_right = true;
            break;
    }

    last_dir = held_dir;
}

static void actions_update_buttons (menu_t *menu) {    
    joypad_buttons_t pressed = {0};

    JOYPAD_PORT_FOREACH (i) {
        pressed = joypad_get_buttons_pressed(i);
        bool any = (pressed.raw != 0);
        bool simple = simple_mode_buttons(&pressed);
        if (simple && any) {
            animations_note_press();    // the buttons it keeps back still wake Attract Mode and Dim Screen
        }
        if (!simple && screenshot_button(i, &pressed)) { // Simple Mode keeps some buttons from the menu (simple_mode.h)
            pressed.raw = 0;    // kept from the menu: it takes a screenshot (screenshot.c)
            continue;
        }
        if (pressed.raw) {
            break;
        }
    }
    screenshot_note_pressed(pressed);   // what our own button readers see (screenshot.h)
    if (pressed.raw) {
        animations_note_press();        // finishes Showy's animations (animations.h)
    }

    if (pressed.a) {
        menu->actions.enter = true;
    } else if (pressed.b) {
        menu->actions.back = true;
    } else if (pressed.r) {
        menu->actions.options = true;
    } else if (pressed.start) {
        menu->actions.settings = true;
    } else if (pressed.l || pressed.z) {
        menu->actions.lz_context = true;
    }
}


void actions_init (void) {
    JOYPAD_PORT_FOREACH (port) {
        joypad_set_rumble_active(port, false);
    }
}

void actions_update (menu_t *menu) {
    joypad_poll();

    actions_clear(menu);
    actions_update_direction(menu);
    actions_update_buttons(menu);
    simple_mode_poll();     // L + R + Z held: leave Simple Mode
    bool woke = screen_dim_wake();     // Dim Screen (screen_dim.h)
    woke = attract_wake() || woke;     // attract mode (attract.h): both wake on the same press
    if (woke) {
        actions_clear(menu);    // the first press only wakes them
        screenshot_note_pressed((joypad_buttons_t) { 0 });
    }
}
