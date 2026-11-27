#include <libdragon.h>

#include "theme_browse.h"
#include "theme.h"
#include "card_themes.h"
#include "menu_options.h"
#include "fonts.h"

#define SQUARES         (5)
#define SQUARE_SIZE     (16)
#define SQUARE_GAP      (3)
#define REST_MS         (300)   /* on a row this long before its theme is shown */

static color_t swatch[THEME_CHOICE_COUNT][SQUARES];
static bool known[THEME_CHOICE_COUNT];
static int known_generation = -1;

static int list[THEME_CHOICE_COUNT];
static int list_count = 0;

static int hovered = -1;            /* the row's choice, and since when */
static uint32_t hovered_at = 0;
static int shown = -1;              /* the choice shown behind Settings, -1 = the one in use */

static bool valid (int choice) {
    return choice >= 0 && choice < THEME_CHOICE_COUNT;
}

static void note (int choice, const theme_t *t) {
    swatch[choice][0] = t->color1;
    swatch[choice][1] = (t->bg_type == THEME_BG_SOLID) ? t->color1 : t->color2;
    swatch[choice][2] = t->panel;
    swatch[choice][3] = t->accent;
    swatch[choice][4] = t->text;
    known[choice] = true;
}

static void forget_if_rescanned (void) {
    if (known_generation != card_themes_generation()) {
        known_generation = card_themes_generation();
        for (int i = 0; i < THEME_CHOICE_COUNT; i++) {
            known[i] = false;
        }
    }
}

void theme_browse_open (const int *choices, int count) {
    forget_if_rescanned();
    list_count = 0;
    for (int i = 0; i < count && list_count < THEME_CHOICE_COUNT; i++) {
        if (valid(choices[i])) {
            list[list_count++] = choices[i];
        }
    }
    /* The built-ins need no card: all at once. "From SD Card" and card themes wait for step(). */
    theme_t t;
    for (int i = 0; i < list_count; i++) {
        int c = list[i];
        if (!known[c] && c != BUILTIN_THEME_FROM_CARD && c < THEME_CHOICE_CARD) {
            theme_load_choice(&t, c);
            note(c, &t);
        }
    }
    hovered = -1;
    shown = -1;
}

static void show (int choice) {
    if (choice == options_get(OPTION_THEME)) {
        if (shown != -1) {
            theme_reload();     /* the one in use, exactly as chosen */
            fonts_restyle();
        }
        shown = -1;
        return;
    }
    theme_t t;
    theme_load_choice(&t, choice);
    note(choice, &t);
    theme_preview(&t, true);    /* background made on the next draw */
    fonts_restyle();
    shown = choice;
    debugf("theme browse: showing choice %d\n", choice);
}

void theme_browse_step (int choice) {
    if (!valid(choice)) {
        return;
    }
    uint32_t now = get_ticks_ms();
    if (choice != hovered) {
        hovered = choice;
        hovered_at = now;
    }
    int target = (choice == options_get(OPTION_THEME)) ? -1 : choice;
    if (target != shown && (now - hovered_at) >= REST_MS) {
        show(choice);
        return;     /* one card read a frame at most */
    }
    /* One unknown theme's colours a frame, the rows near the cursor first. */
    int at = 0;
    for (int i = 0; i < list_count; i++) {
        if (list[i] == choice) {
            at = i;
        }
    }
    for (int d = 0; d < list_count; d++) {
        for (int side = 0; side < 2; side++) {
            int i = side ? at - d : at + d;
            if (i < 0 || i >= list_count || known[list[i]]) {
                continue;
            }
            theme_t t;
            theme_load_choice(&t, list[i]);
            note(list[i], &t);
            return;
        }
    }
}

void theme_browse_swatch_draw (int choice, int x, int y, int row_height) {
    if (!valid(choice) || !known[choice]) {
        return;
    }
    int top = y + ((row_height - SQUARE_SIZE) / 2);
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
    for (int i = 0; i < SQUARES; i++) {
        int left = x + (i * (SQUARE_SIZE + SQUARE_GAP));
        rdpq_fill_rectangle(left, top, left + SQUARE_SIZE, top + SQUARE_SIZE);   /* a dark edge, so light and dark squares both stand out */
    }
    for (int i = 0; i < SQUARES; i++) {
        int left = x + (i * (SQUARE_SIZE + SQUARE_GAP));
        color_t c = swatch[choice][i];
        c.a = 255;
        rdpq_set_mode_fill(c);
        rdpq_fill_rectangle(left + 2, top + 2, left + SQUARE_SIZE - 2, top + SQUARE_SIZE - 2);
    }
    rdpq_set_mode_standard();
}

void theme_browse_close (bool kept) {
    if (!kept && shown != -1) {
        theme_reload();
        fonts_restyle();
    }
    shown = -1;
    hovered = -1;
}
