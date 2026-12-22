#include <stdio.h>
#include <string.h>

#include "avatar_pick.h"
#include "avatars.h"
#include "fonts.h"
#include "games_ui.h"
#include "letter_wheel.h"
#include "manual_crop.h"
#include "profiles.h"
#include "screenshot.h"
#include "sound.h"
#include "theme.h"
#include "ui_components.h"
#include "ui_components/constants.h"

#define COLS            (5)
#define ROWS            (3)
#define PICTURE         (64)
#define STEP            (88)
#define HIGHLIGHT       (10)    /* the accent box round the chosen cell reaches this far past the picture */
#define TITLE_Y         (VISIBLE_AREA_Y0 + 10)
#define TITLE_HEIGHT    (26)
#define GRID_X          (DISPLAY_CENTER_X - ((COLS * STEP) / 2) + ((STEP - PICTURE) / 2))
#define GRID_Y          (TITLE_Y + TITLE_HEIGHT + 28)
#define LABEL_Y         (GRID_Y + (ROWS * STEP) - 8)

static bool open = false;
static int profile;
static int selected;
static int top_row;
static bool manuals;       /* the card has some */
static char renaming[PROFILE_PICTURE_LENGTH];   /* the picture being renamed */
static uint64_t failed_until = 0;               /* "Couldn't rename" shows until then */

void avatar_pick_open (int which) {
    avatars_rescan();
    profile = which;
    selected = avatars_find(profiles_picture(profile));
    top_row = 0;
    manuals = manual_crop_any();
    open = true;
}

bool avatar_pick_active (void) {
    return open;
}

static void close_grid (void) {
    open = false;
    avatars_forget_unused();    /* keep only the players' own pictures */
}

static void show_selected (void) {
    int row = selected / COLS;
    if (row < top_row) {
        top_row = row;
    } else if (row >= top_row + ROWS) {
        top_row = row - ROWS + 1;
    }
}

/* Only the card's pictures have a file to rename. */
static bool can_rename (void) {
    return strncmp(avatars_ref(selected), "sd:", 3) == 0;
}

static void renamed (menu_t *menu, const char *name) {
    (void) menu;
    if (!name) {
        return;     /* given up: nothing changed */
    }
    char tried[104], now[PROFILE_PICTURE_LENGTH];
    snprintf(tried, sizeof(tried), "%s", name);
    switch (avatars_rename(renaming, tried, now, sizeof(now))) {
        case AVATAR_RENAMED: {
            int at = avatars_find(now);
            selected = (at > 0) ? at : selected;
            show_selected();
            sound_play_effect(SFX_SETTING);
            return;
        }
        case AVATAR_RENAME_TAKEN:
            letter_wheel_file_name_begin("That name is taken", tried, renamed);
            break;
        case AVATAR_RENAME_LONG:
            letter_wheel_file_name_begin("40 letters at most", tried, renamed);
            break;
        case AVATAR_RENAME_EMPTY:
            letter_wheel_file_name_begin("Type a name", NULL, renamed);
            break;
        default:
            failed_until = get_ticks_ms() + 3000;
            break;
    }
    sound_play_effect(SFX_ERROR);
}

void avatar_pick_process (menu_t *menu) {
    if (manual_crop_active()) {
        if (manual_crop_process(menu)) {
            selected = avatars_find(profiles_picture(profile));     /* the new one, read in by then */
            show_selected();
        }
        return;
    }
    if (manuals && screenshot_pressed().z) {
        avatars_forget_unused();    /* a page needs the room */
        manual_crop_open(profile);
        return;
    }
    if (menu->actions.settings && can_rename()) {
        snprintf(renaming, sizeof(renaming), "%s", avatars_ref(selected));
        letter_wheel_file_name_begin("Rename picture", avatars_label(renaming), renamed);
        sound_play_effect(SFX_ENTER);
        return;
    }
    int count = avatars_count();
    int was = selected;
    if (menu->actions.go_left && selected > 0) {
        selected--;
    } else if (menu->actions.go_right && selected < count - 1) {
        selected++;
    } else if (menu->actions.go_up && selected >= COLS) {
        selected -= COLS;
    } else if (menu->actions.go_down && (selected / COLS) < ((count - 1) / COLS)) {
        selected = (selected + COLS < count) ? selected + COLS : count - 1;
    } else if (menu->actions.enter) {
        profiles_set_picture(profile, avatars_ref(selected));
        debugf("avatars: %s now has \"%s\"\n", profiles_name(profile), avatars_ref(selected));
        sound_play_effect(SFX_SETTING);
        close_grid();
        return;
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        close_grid();
        return;
    }
    if (selected != was) {
        sound_play_effect(SFX_CURSOR);
    }
    show_selected();
}

void avatar_pick_poll (void) {
    if (open && manual_crop_active()) {
        manual_crop_poll();
    }
}

static void text (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *s) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width,
        .height = TITLE_HEIGHT,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", s);
}

void avatar_pick_draw (void) {
    if (manual_crop_active()) {
        manual_crop_draw();
        return;
    }
    const theme_t *t = theme_get();
    int count = avatars_count();
    char title[64];
    snprintf(title, sizeof(title), "PICTURE FOR %s", profiles_name(profile));
    text(VISIBLE_AREA_X0, TITLE_Y, VISIBLE_AREA_WIDTH, ALIGN_CENTER, STL_GRAY, title);

    color_t color = profiles_color(profile);
    for (int i = top_row * COLS; i < count && i < (top_row + ROWS) * COLS; i++) {
        int x = GRID_X + ((i % COLS) * STEP);
        int y = GRID_Y + (((i / COLS) - top_row) * STEP);
        if (i == selected) {
            games_ui_round_fill(x - HIGHLIGHT, y - HIGHLIGHT, x + PICTURE + HIGHLIGHT, y + PICTURE + HIGHLIGHT, t->accent);
        }
        avatars_draw(avatars_ref(i), x, y, PICTURE, color, profiles_name(profile));
    }

    /* A thin bar at the right when there are more rows than fit. */
    int rows = (count + COLS - 1) / COLS;
    if (rows > ROWS) {
        int x = GRID_X + (COLS * STEP) - ((STEP - PICTURE) / 2) + 8;
        int height = ROWS * STEP - (STEP - PICTURE);
        int thumb = (height * ROWS) / rows;
        int at = GRID_Y + ((height - thumb) * top_row) / (rows - ROWS);
        games_ui_round_fill(x, GRID_Y, x + 4, GRID_Y + height, t->tab_inactive);
        games_ui_round_fill(x, at, x + 4, at + thumb, t->accent);
    }

    const char *label = avatars_label(avatars_ref(selected));
    if (count == 1) {
        label = "No pictures yet: put PNG files in menu/avatars on the SD card.";
    }
    text(VISIBLE_AREA_X0, LABEL_Y, VISIBLE_AREA_WIDTH, ALIGN_CENTER, STL_DEFAULT, label);

    /* The hints, with the button pictures as on the cover rows. */
    games_ui_hints_backdrop_draw();
    games_ui_hint_draw(GAMES_UI_HINTS_X, 0, "A", "Choose");
    games_ui_hint_draw(GAMES_UI_HINTS_X, 1, "B", "Back");
    if (can_rename()) {
        games_ui_hint_right_draw(0, "START", "Rename");
    }
    if (manuals) {
        games_ui_hint_right_draw(1, "Z", "From a manual");
    }
    letter_wheel_draw();    /* the new name being spelled */
    if (get_ticks_ms() < failed_until) {
        ui_components_messagebox_draw("Couldn't rename the picture\non the SD card.");
    }
}
