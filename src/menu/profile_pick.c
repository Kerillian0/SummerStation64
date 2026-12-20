#include <libdragon.h>

#include "animations.h"
#include "avatars.h"
#include "bookkeeping.h"
#include "fonts.h"
#include "games_filter.h"
#include "tabs.h"
#include "volume.h"
#include "games_ui.h"
#include "intro.h"
#include "profile_pick.h"
#include "simple_mode.h"
#include "profiles.h"
#include "sound.h"
#include "theme.h"
#include "title_font.h"
#include "ui_components.h"
#include "ui_components/constants.h"

#define FADE_IN_MS      (400)
#define TITLE_Y         (104)
#define TITLE_HEIGHT    (40)
/* One card per player, side by side: the picture, the name under it. */
#define CARD_WIDTH      (124)
#define CARD_GAP        (16)
#define CARD_PAD        (14)
#define PICTURE         (96)
#define NAME_HEIGHT     (40)    /* a line of the title font: a shorter box and rdpq drops the text */
#define CARD_HEIGHT     (CARD_PAD + PICTURE + 6 + NAME_HEIGHT + 6)
#define CARDS_Y         (168)
#define RING            (4)

static bool showing = false;
static int selected = 0;
/* Showy: which card lifts (card_lift()) */
static int lifted = -1;             /* the card lifted, or lifting */
static int settling = -1;           /* the card going back down */
static uint64_t lift_since = 0, settle_since = 0;
static menu_mode_t after;
static uint64_t shown_at;
static bool started;

void profile_pick_begin (menu_t *menu) {
    if (!intro_power_on() || profiles_count() < 2 || simple_mode_on()) {    /* Simple Mode keeps the player it was turned on for */
        return;
    }
    after = intro_hold(menu);
    selected = profiles_current();
    lifted = settling = -1;     /* the card rises again each time this is shown */
    showing = true;
    started = false;
    debugf("profiles: asking who is playing (%d profiles, last %s)\n", profiles_count(), profiles_name(selected));
}

static void forget_items (bookkeeping_item_t *items, int n) {
    for (int i = 0; i < n; i++) {
        if (items[i].primary_path) {
            path_free(items[i].primary_path);
            items[i].primary_path = NULL;
        }
        if (items[i].secondary_path) {
            path_free(items[i].secondary_path);
            items[i].secondary_path = NULL;
        }
    }
}

void profile_pick_refresh (menu_t *menu) {
    static int lists_for = 0;   /* the player whose Recent and Favorites are in memory (menu.c loads the first) */
    if (lists_for == profiles_generation()) {
        return;
    }
    lists_for = profiles_generation();
    forget_items(menu->bookkeeping.history_items, HISTORY_COUNT);
    forget_items(menu->bookkeeping.favorite_items, FAVORITES_COUNT);
    bookkeeping_init((char *) profiles_file("history.ini"));
    bookkeeping_load(&menu->bookkeeping);
    for (int i = 0; i < FAVORITES_COUNT; i++) {     /* the file couldn't be read: empty lists, as the menu expects */
        bookkeeping_item_t *items[2] = { (i < HISTORY_COUNT) ? &menu->bookkeeping.history_items[i] : NULL, &menu->bookkeeping.favorite_items[i] };
        for (int k = 0; k < 2; k++) {
            if (items[k] && !items[k]->primary_path) {
                items[k]->primary_path = path_create("");
                items[k]->secondary_path = path_create("");
                items[k]->bookkeeping_type = BOOKKEEPING_TYPE_EMPTY;
            }
        }
    }
    theme_reload();                             /* the new player's look, sounds and volumes */
    sound_reload_files();
    fonts_restyle();
    volume_apply();
    menu->browser.reload = true;                /* hidden games, own collections, sort order: the new player's */
    games_filter_collections_changed(menu);
    debugf("profiles: lists of %s read\n", profiles_name(profiles_current()));
}

/* Showy (animations.h): the selected card lifts with a little bounce, and
   the one left settles back down. */
#define LIFT_PX         (10)
#define LIFT_MS         (280)

static void lift_moved (int from) {
    settling = from;
    settle_since = get_ticks_ms();
    lifted = selected;
    lift_since = settle_since;
}

static int card_lift (int i) {
    if (!animations_showy()) {
        return 0;
    }
    if (lifted < 0) {
        lifted = selected;      /* the first frame: the last player's card rises */
        lift_since = get_ticks_ms();
    }
    if (i == lifted) {
        float t = animations_progress(lift_since, LIFT_MS);
        return (int) (LIFT_PX * animations_ease_back(t)) & ~1;
    }
    if (i == settling) {
        float t = animations_progress(settle_since, LIFT_MS / 2);
        return (int) (LIFT_PX * (1.0f - animations_ease_out(t))) & ~1;
    }
    return 0;
}

static void process (menu_t *menu) {
    int count = profiles_count();
    if (menu->actions.go_up || menu->actions.go_left) {
        int from = selected;
        selected = (selected + count - 1) % count;
        lift_moved(from);
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down || menu->actions.go_right) {
        int from = selected;
        selected = (selected + 1) % count;
        lift_moved(from);
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter) {
        sound_play_effect(SFX_ENTER);
        if (selected != profiles_current()) {
            profiles_switch(selected);
            profile_pick_refresh(menu);
        }
        debugf("profiles: %s is playing\n", profiles_name(selected));
        showing = false;
        menu->next_mode = after;
        if (after == MENU_MODE_BROWSER || after == MENU_MODE_HISTORY || after == MENU_MODE_FAVORITE) {
            tabs_open(menu, tabs_first());  /* the chosen player's first tab */
        }
    }
}

static void draw (surface_t *display) {
    const theme_t *t = theme_get();
    int count = profiles_count();
    int x0 = DISPLAY_CENTER_X - (((count * CARD_WIDTH) + ((count - 1) * CARD_GAP)) / 2);

    rdpq_attach(display, NULL);
    ui_components_background_draw();

    const char *title = "Who's playing?";
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = DISPLAY_WIDTH,
        .height = TITLE_HEIGHT,
        .align = ALIGN_CENTER,
        .valign = VALIGN_CENTER,
        .style_id = STL_DEFAULT,
    }, title_font_pick(title, DISPLAY_WIDTH), 0, TITLE_Y, "%s", title);

    for (int i = 0; i < count; i++) {
        int x = x0 + (i * (CARD_WIDTH + CARD_GAP));
        int y = CARDS_Y - card_lift(i);
        if (i == selected) {
            games_ui_round_fill(x - RING, y - RING, x + CARD_WIDTH + RING, y + CARD_HEIGHT + RING, t->accent);
        }
        games_ui_round_fill(x, y, x + CARD_WIDTH, y + CARD_HEIGHT, RGBA32(t->panel.r, t->panel.g, t->panel.b, 0xFF));
        avatars_draw(profiles_picture(i), x + ((CARD_WIDTH - PICTURE) / 2), y + CARD_PAD, PICTURE, profiles_color(i), profiles_name(i));
        int name_width = CARD_WIDTH - 12;
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = name_width,
            .height = NAME_HEIGHT,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES,
            .style_id = STL_DEFAULT,
        }, title_font_pick(profiles_name(i), name_width), x + 6, y + CARD_PAD + PICTURE + 6, "%s", profiles_name(i));
    }

    games_ui_hints_backdrop_draw();
    int hint_x = DISPLAY_CENTER_X - (games_ui_hint_width("A", "Play") / 2);
    games_ui_hint_draw(hint_x, 1, "A", "Play");

    /* Up from black after the intro. */
    int t_ms = (int) (get_ticks_ms() - shown_at);
    if (t_ms < FADE_IN_MS) {
        int dark = 255 - ((t_ms * 255) / FADE_IN_MS);
        rdpq_mode_push();
            rdpq_set_mode_standard();
            rdpq_set_prim_color(RGBA32(0x00, 0x00, 0x00, dark));
            rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
            rdpq_fill_rectangle(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
        rdpq_mode_pop();
    }

    rdpq_detach_show();
}

bool profile_pick_display (menu_t *menu, surface_t *display) {
    if (!showing) {
        return false;
    }
    if (!started) {
        started = true;
        shown_at = get_ticks_ms();
    } else {
        process(menu);
    }
    intro_fade_wait();  /* the first tab's fade-in (and the music) start once someone is chosen */
    draw(display);
    return true;
}
