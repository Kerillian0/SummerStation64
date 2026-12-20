#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>

#include "animations.h"
#include "carousel_art.h"
#include "collections.h"
#include "collections_ui.h"
#include "debug_stats.h"
#include "display_name.h"
#include "dump_check.h"
#include "fonts.h"
#include "game_facts.h"
#include "games_filter.h"
#include "games_folders.h"
#include "games_ui.h"
#include "my_collections.h"
#include "retro.h"
#include "screenshot.h"
#include "simple_mode.h"
#include "simple_pick.h"
#include "sound.h"
#include "tabs.h"
#include "theme.h"
#include "ui_components.h"
#include "ui_components/constants.h"
#include "views/views.h"

#define LIST_X0     (VISIBLE_AREA_X0 + 16)
#define LIST_X1     (VISIBLE_AREA_X1 - 16)
#define TITLE_Y     (30)
#define GROUPS_Y    (GAMES_UI_LIST_TOP - 4)
#define ROW_HEIGHT  (20)
#define ROWS_Y      (GROUPS_Y + ROW_HEIGHT + 6)
#define ROWS        (14)
#define BOX_SIZE    (14)
#define NAME_X      (LIST_X0 + 34)
#define BAR_WIDTH   (4)
#define GROUP_GAP   (18)
#define NOTE_MS     (2500)

enum { GROUP_N64, GROUP_HOMEBREW, GROUP_HACKS, GROUP_64DD, GROUP_NES, GROUP_SNES, GROUP_GB, GROUP_GBC, GROUP_OTHER, GROUP_COUNT };
static const char *const group_names[GROUP_COUNT] = { "N64", "Homebrew", "Hacks", "64DD", "NES", "SNES", "GB", "GBC", "Other" };

typedef struct {
    const char *name;       /* the Games list's: from the top of the card */
    uint8_t group;
    bool ticked;
    bool was;               /* ticked when the list opened */
} pick_t;

static bool wanted = false;         /* asked for, until the browser shows it */
static pick_t *picks = NULL;        /* every game, by group and name; NULL while it isn't showing */
static int picks_count = 0;
static int group_first[GROUP_COUNT + 1];    /* where each group starts in it */
static int group = 0;
static int row = 0;                 /* the selected game, in all of `picks` */
static int ticked = 0;
static int away = 0;                /* games of the collection that aren't on the card now: they stay in it */
static bool asking = false;         /* "Turn on Simple Mode?" */
static games_tab_t came_from = GAMES_TAB_GAMES;
static char note[96] = "";
static uint64_t note_until = 0;

/* Laying text out is the slow part: each row's name is kept while it is on screen (a row's place is its number, round the window). */
static struct { int pick; rdpq_paragraph_t *text; } kept[ROWS];

static void kept_free (void) {
    for (int i = 0; i < ROWS; i++) {
        if (kept[i].text) {
            rdpq_paragraph_free(kept[i].text);
        }
        kept[i].text = NULL;
        kept[i].pick = -1;
    }
}

static int group_of (const entry_t *e) {
    if (e->type == ENTRY_TYPE_DISK) {
        return GROUP_64DD;
    }
    if (e->type == ENTRY_TYPE_EMULATOR) {
        switch (retro_system(e->name)) {
            case RETRO_NES: return GROUP_NES;
            case RETRO_SNES: return GROUP_SNES;
            case RETRO_GB: return GROUP_GB;
            case RETRO_GBC: return GROUP_GBC;
            default: return GROUP_OTHER;
        }
    }
    return games_filter_is_hack(e) ? GROUP_HACKS : games_filter_is_homebrew(e) ? GROUP_HOMEBREW : GROUP_N64;
}

static int by_group_and_name (const void *a, const void *b) {
    const pick_t *pa = a, *pb = b;
    if (pa->group != pb->group) {
        return (int) pa->group - (int) pb->group;
    }
    return strcasecmp(entry_file_name(pa->name), entry_file_name(pb->name));
}

static void say (const char *text) {
    snprintf(note, sizeof(note), "%s", text);
    note_until = get_ticks_ms() + NOTE_MS;
    sound_play_effect(SFX_ERROR);
}

void simple_pick_open (menu_t *menu) {
    came_from = tabs_current();
    wanted = true;
    tabs_open(menu, GAMES_TAB_GAMES);   /* the screen that has the whole Games list */
}

static bool build (menu_t *menu) {
    int total = (int) games_filter_all_entries(menu->browser.entries);
    if (!menu->browser.valid || total <= 0) {
        return false;
    }
    picks = malloc(total * sizeof(pick_t));
    if (!picks) {
        return false;
    }
    carousel_art_reset();       /* their covers aren't in view here */
    int k = simple_mode_collection();
    picks_count = 0;
    ticked = 0;
    for (int i = 0; i < total; i++) {
        const entry_t *e = &menu->browser.list[i];
        if (e->type != ENTRY_TYPE_ROM && e->type != ENTRY_TYPE_DISK && e->type != ENTRY_TYPE_EMULATOR) {
            continue;
        }
        bool in = (k >= 0) && my_collections_has(k, e->name);
        picks[picks_count++] = (pick_t) { .name = e->name, .group = group_of(e), .ticked = in, .was = in };
        ticked += in ? 1 : 0;
    }
    away = (k >= 0) ? my_collections_games(k) - ticked : 0;
    qsort(picks, picks_count, sizeof(pick_t), by_group_and_name);
    int at = 0;
    for (int g = 0; g <= GROUP_COUNT; g++) {
        while (at < picks_count && picks[at].group < g) {
            at++;
        }
        group_first[g] = at;
    }
    for (group = 0; group < GROUP_COUNT - 1 && group_first[group] == group_first[group + 1]; group++) { }
    row = group_first[group];
    asking = false;
    note_until = 0;
    for (int i = 0; i < ROWS; i++) {
        kept[i].pick = -1;
    }
    debugf("simple mode: checklist of %d games, %d ticked\n", picks_count, ticked);
    return true;
}

/* The ticks go into the collection, in one write; then the list is given back. */
static void close_list (menu_t *menu) {
    bool changed = false;
    for (int i = 0; i < picks_count; i++) {
        changed = changed || (picks[i].ticked != picks[i].was);
    }
    if (changed) {
        my_collections_hold(true);
        int k = simple_mode_collection();
        if (k < 0) {
            k = my_collections_create(SIMPLE_MODE_COLLECTION);
        }
        for (int pass = 0; k >= 0 && pass < 2; pass++) {    /* the ones taken out first, to make room */
            for (int i = 0; i < picks_count; i++) {
                if (picks[i].ticked != picks[i].was && picks[i].ticked == (pass == 1)) {
                    my_collections_set(k, picks[i].name, picks[i].ticked);
                }
            }
        }
        if (k >= 0 && my_collections_games(k) == 0) {
            my_collections_delete(k);       /* nothing ticked: no empty card on the Collections tab */
            tabs_collection_deleted(collections_mine_id(k));
        }
        my_collections_hold(false);
    }
    free(picks);
    picks = NULL;
    picks_count = 0;
    kept_free();
    if (changed) {
        collections_ui_free();
        games_filter_collections_changed(menu);     /* may put the Games list in another order: the names above are done with */
    }
}

/* Back to a tab; the browser's own ones open here, as it is already showing. */
static void leave_to (menu_t *menu) {
    if (menu->next_mode == MENU_MODE_BROWSER) {
        view_browser_init(menu);
    }
    menu->actions = (typeof(menu->actions)) { 0 };  /* this press was for the checklist */
}

static void turn_on (menu_t *menu) {
    bool list = (ticked > 0);
    close_list(menu);
    if (list) {
        simple_mode_start_list(menu);
    } else {
        simple_mode_start(menu, came_from);
    }
    leave_to(menu);
}

static void show_group (int direction) {
    int next = group;
    do {
        next = (next + direction + GROUP_COUNT) % GROUP_COUNT;
    } while (group_first[next] == group_first[next + 1] && next != group);
    if (next != group) {
        group = next;
        row = group_first[group];
        sound_play_effect(SFX_TAB);
    }
}

static void process (menu_t *menu) {
    if (asking) {
        if (menu->actions.enter) {
            sound_play_effect(SFX_SETTING);
            turn_on(menu);
        } else if (menu->actions.back) {
            asking = false;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    joypad_buttons_t pressed = screenshot_pressed();
    int first = group_first[group], last = group_first[group + 1] - 1;
    int step = menu->actions.go_fast ? ROWS : 1;
    if (pressed.l || pressed.r) {
        show_group(pressed.r ? 1 : -1);
    } else if (menu->actions.go_up || menu->actions.go_down) {
        int to = row + (menu->actions.go_down ? step : -step);
        to = (to < first) ? first : (to > last) ? last : to;
        if (to != row) {
            row = to;
            sound_play_effect(SFX_CURSOR);
        }
    } else if (menu->actions.enter && last >= first) {
        if (!picks[row].ticked && ticked + away >= MY_COLLECTIONS_GAMES) {
            say("Simple Mode can show 128 games at most.");
            return;
        }
        if (!picks[row].ticked && simple_mode_collection() < 0 && my_collections_count() >= MY_COLLECTIONS_MAX) {
            say("The ticks need a collection of their own.\nThere are 32 already: delete one first.");
            return;
        }
        picks[row].ticked = !picks[row].ticked;
        ticked += picks[row].ticked ? 1 : -1;
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.settings) {
        if (ticked == 0 && came_from == GAMES_TAB_FOLDERS) {
            say("Tick the games to show first, with A.");
            return;
        }
        asking = true;
        sound_play_effect(SFX_ENTER);
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        close_list(menu);
        tabs_open(menu, came_from);
        leave_to(menu);
    }
}

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_set_mode_fill(color);
    rdpq_fill_rectangle(x0, y0, x1, y1);
}

static int text (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *string) {
    rdpq_textmetrics_t m = rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width,
        .height = ROW_HEIGHT,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = (width > 0) ? WRAP_ELLIPSES : WRAP_NONE,    /* libdragon stops the menu on a shortened text with no width */
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
    return (int) m.advance_x;
}

static void draw (void) {
    const theme_t *t = theme_get();
    char line[48];

    text(LIST_X0, TITLE_Y, 300, ALIGN_LEFT, STL_DEFAULT, "Simple Mode: pick the games");
    snprintf(line, sizeof(line), (ticked == 1) ? "1 game ticked" : "%d games ticked", ticked);
    text(LIST_X1 - 200, TITLE_Y, 200, ALIGN_RIGHT, (ticked > 0) ? STL_ORANGE : STL_GRAY, line);

    int x = LIST_X0;
    for (int g = 0; g < GROUP_COUNT; g++) {
        if (group_first[g] == group_first[g + 1]) {
            continue;       /* no such games on the card */
        }
        int width = text(x, GROUPS_Y, 0, ALIGN_LEFT, (g == group) ? STL_DEFAULT : STL_GRAY, group_names[g]);
        if (g == group) {
            fill(x, GROUPS_Y + ROW_HEIGHT - 2, x + width, GROUPS_Y + ROW_HEIGHT, t->accent);
        }
        x += width + GROUP_GAP;
    }

    int first = group_first[group], count = group_first[group + 1] - first;
    int top = row - first - ROWS / 2;       /* the selected row near the middle while there is more to scroll to */
    top = (top > count - ROWS) ? count - ROWS : top;
    top = first + ((top < 0) ? 0 : top);
    int shown = (count < ROWS) ? count : ROWS;

    int bar_y = ROWS_Y + (row - top) * ROW_HEIGHT;
    fill(LIST_X0, bar_y, LIST_X1 - BAR_WIDTH - 2, bar_y + ROW_HEIGHT, t->highlight);
    fill(LIST_X0, bar_y + ROW_HEIGHT - 2, LIST_X1 - BAR_WIDTH - 2, bar_y + ROW_HEIGHT, t->accent);
    for (int i = 0; i < shown; i++) {       /* the empty boxes, in one mode */
        if (!picks[top + i].ticked) {
            int y = ROWS_Y + i * ROW_HEIGHT + (ROW_HEIGHT - BOX_SIZE) / 2;
            fill(LIST_X0 + 9, y, LIST_X0 + 9 + BOX_SIZE, y + BOX_SIZE, t->tab_active);
            fill(LIST_X0 + 11, y + 2, LIST_X0 + 7 + BOX_SIZE, y + BOX_SIZE - 2, t->panel);
        }
    }
    if (count > ROWS) {
        int track = ROWS * ROW_HEIGHT;
        int thumb = (track * ROWS) / count;
        thumb = (thumb < 8) ? 8 : thumb;
        int thumb_y = ROWS_Y + ((track - thumb) * (top - first)) / (count - ROWS);
        fill(LIST_X1 - BAR_WIDTH, ROWS_Y, LIST_X1, ROWS_Y + track, t->tab_inactive);
        fill(LIST_X1 - BAR_WIDTH, thumb_y, LIST_X1, thumb_y + thumb, t->accent);
    }
    for (int i = 0; i < shown; i++) {
        int pick = top + i, place = pick % ROWS;
        int y = ROWS_Y + i * ROW_HEIGHT;
        if (kept[place].pick != pick) {
            if (kept[place].text) {
                rdpq_paragraph_free(kept[place].text);
            }
            const char *name = display_name_version(entry_file_name(picks[pick].name));     /* with its region: copies can be told apart */
            int bytes = strlen(name);
            kept[place].text = rdpq_paragraph_build(&(rdpq_textparms_t) {
                .width = LIST_X1 - BAR_WIDTH - 8 - NAME_X,
                .height = ROW_HEIGHT,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_ELLIPSES,
            }, FNT_DEFAULT, name, &bytes);
            kept[place].pick = pick;
        }
        rdpq_paragraph_render(kept[place].text, NAME_X, y);
        if (picks[pick].ticked) {
            games_ui_dump_mark_draw(LIST_X0 + 6, y, DUMP_VERIFIED);     /* the green check */
        }
    }

    games_ui_hints_backdrop_draw();
    int hint = games_ui_hint_draw(GAMES_UI_HINTS_X, 0, "A", "Tick");
    games_ui_hint_draw(hint, 0, "L R", "System");
    games_ui_hint_draw(GAMES_UI_HINTS_X, 1, "B", "Back");
    games_ui_hint_right_draw(0, "START", "Turn on");

    if (asking) {
        char what[96];
        if (ticked > 0) {
            snprintf(what, sizeof(what), (ticked == 1) ? "Only the game you ticked will show." : "Only the %d games you ticked will show.", ticked);
        } else {
            snprintf(what, sizeof(what), "No games ticked: the %s tab will show.", tabs_label(came_from));
        }
        ui_components_messagebox_draw("Turn on Simple Mode?\n\n%s\nA will start a game.\n\n"
                                      "To leave it, hold L + R + Z for 3 seconds.\n\n^%02XA: Turn on^00    ^%02XB: Not now^00",
                                      what, STL_GREEN, STL_RED);
    } else if (get_ticks_ms() < note_until) {
        ui_components_messagebox_draw("%s", note);
    }
}

bool simple_pick_frame (menu_t *menu, surface_t *display) {
    if (wanted) {
        wanted = false;
        if (!build(menu)) {
            return false;       /* no games, or no memory for the list: the Games tab says which */
        }
        menu->actions = (typeof(menu->actions)) { 0 };
    }
    if (!picks) {
        return false;
    }
    process(menu);
    if (!picks && menu->next_mode == MENU_MODE_BROWSER) {
        return false;
    }
    if (!picks) {
        rdpq_attach(display, NULL);     /* off to Favorites or Recent: not a frame of the Games tab first */
        ui_components_background_draw();
        rdpq_detach_show();
        game_facts_reset();
        return true;
    }
    rdpq_attach(display, NULL);
    ui_components_background_draw();
    draw();
    animations_draw_late(menu->mode);
    debug_stats_overlay_draw();
    rdpq_detach_show();
    return true;
}
