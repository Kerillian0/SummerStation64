#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>

#include "collection_theme.h"
#include "grow_table.h"
#include "card_themes.h"
#include "carousel.h"
#include "collections.h"
#include "fonts.h"
#include "profiles.h"
#include "safe_file.h"
#include "sound.h"
#include "theme.h"
#include "theme_browse.h"
#include "ui_components.h"
#include "ui_components/constants.h"

#define FILE_NAME       "collthemes.txt"
#define FILE_HEADER     "collthemes 1"
#define MAX_PAIRS       (64)
#define GROW_PAIRS      (8)
#define NAME_CHARS      (48)

/* ---------- the list on the card ---------- */

typedef struct {
    char collection[NAME_CHARS];
    bool card;                  /* a card theme (by folder name) or a built-in (by number) */
    int builtin;
    char folder[NAME_CHARS];
} pair_t;

static pair_t *pairs = NULL;    /* made with the first collection given a theme */
static int pairs_room = 0;
static bool incomplete = false; /* memory ran out reading the file: it is not written over */
static int pair_count = 0;
static int loaded_generation = -1;

static void load (void) {
    if (loaded_generation == profiles_generation()) {
        return;
    }
    loaded_generation = profiles_generation();
    pair_count = 0;
    incomplete = false;
    FILE *f = fopen(profiles_file(FILE_NAME), "r");
    if (!f) {
        return;
    }
    char line[160];
    while (fgets(line, sizeof(line), f) && pair_count < MAX_PAIRS) {
        line[strcspn(line, "\r\n")] = '\0';
        char *a = strchr(line, '\t');
        char *b = a ? strchr(a + 1, '\t') : NULL;
        if (!a || !b || (line[0] != 'b' && line[0] != 'c')) {
            continue;   /* the header, or a line this build doesn't know */
        }
        if (!grow_table(&pairs, &pairs_room, pair_count, GROW_PAIRS, MAX_PAIRS, sizeof(pair_t))) {
            incomplete = true;
            break;
        }
        *a = '\0';
        *b = '\0';
        pair_t *p = &pairs[pair_count++];
        p->card = (line[0] == 'c');
        p->builtin = p->card ? 0 : atoi(a + 1);
        snprintf(p->folder, sizeof(p->folder), "%s", p->card ? a + 1 : "");
        snprintf(p->collection, sizeof(p->collection), "%s", b + 1);
    }
    fclose(f);
}

static void save (void) {
    if (incomplete) {
        return;
    }
    char path[200], temp[200];
    snprintf(path, sizeof(path), "%s", profiles_file(FILE_NAME));
    snprintf(temp, sizeof(temp), "%s", profiles_file("collthemes.tmp"));
    FILE *f = fopen(temp, "w");
    if (!f) {
        debugf("collection theme: could not write %s\n", temp);
        return;
    }
    fprintf(f, "%s\n", FILE_HEADER);
    for (int i = 0; i < pair_count; i++) {
        if (pairs[i].card) {
            fprintf(f, "c\t%s\t%s\n", pairs[i].folder, pairs[i].collection);
        } else {
            fprintf(f, "b\t%d\t%s\n", pairs[i].builtin, pairs[i].collection);
        }
    }
    if (fclose(f) != 0 || !safe_file_replace(temp, path)) {
        debugf("collection theme: could not save %s\n", path);
    }
}

static pair_t *find (const char *collection) {
    load();
    for (int i = 0; i < pair_count; i++) {
        if (!strcasecmp(pairs[i].collection, collection)) {
            return &pairs[i];
        }
    }
    return NULL;
}

/* The theme a collection has, as a Settings choice, or -1 (none, or its folder is gone). */
static int theme_of (const char *collection) {
    pair_t *p = find(collection);
    if (!p) {
        return -1;
    }
    if (!p->card) {
        return (p->builtin >= 0 && p->builtin < THEME_CHOICE_CARD) ? p->builtin : -1;
    }
    return card_themes_choice_of_name(p->folder);
}

static void set_theme (const char *collection, int choice) {
    load();
    pair_t *p = find(collection);
    if (choice < 0) {
        if (p) {
            *p = pairs[--pair_count];   /* order doesn't matter */
        }
        save();
        return;
    }
    if (!p) {
        if (!grow_table(&pairs, &pairs_room, pair_count, GROW_PAIRS, MAX_PAIRS, sizeof(pair_t))) {
            return;
        }
        p = &pairs[pair_count++];
        snprintf(p->collection, sizeof(p->collection), "%s", collection);
    }
    p->card = (choice >= THEME_CHOICE_CARD);
    p->builtin = p->card ? 0 : choice;
    snprintf(p->folder, sizeof(p->folder), "%s", p->card ? card_themes_choice_name(choice) : "");
    save();
}

void collection_theme_rename (const char *old_name, const char *new_name) {
    pair_t *p = find(old_name);
    if (p) {
        snprintf(p->collection, sizeof(p->collection), "%s", new_name);
        save();
    }
}

/* ---------- switching while a collection is open ---------- */

static int active = -1;         /* the collection theme in use (a choice), -1 none */
static int inside = -1;         /* the collection open, -1 none */
static bool picking = false;

static void apply (int choice) {
    active = choice;
    card_themes_override(choice);
    theme_reload();
    sound_reload_files();   /* its music and sounds (the same song keeps playing) */
    fonts_restyle();
    debugf("collection theme: %d\n", choice);
}

void collection_theme_poll (menu_t *menu) {
    if (picking) {
        return;     /* the list shows its own previews */
    }
    switch (menu->mode) {
        case MENU_MODE_BROWSER: inside = browser_collection_shown(); break;
        case MENU_MODE_HISTORY:
        case MENU_MODE_FAVORITE: inside = -1; break;
        default: return;    /* Game info, Settings, a game starting...: as it was */
    }
    int want = (inside >= 0) ? theme_of(collections_name(inside)) : -1;
    if (want != active) {
        apply(want);
    }
}

/* ---------- the list of themes ---------- */

#define ROWS_SHOWN      (9)
#define ROW_HEIGHT      (26)
#define LIST_WIDTH      (360 + THEME_BROWSE_SWATCH_WIDTH + 16)

static int pick_id = -1;            /* the collection being given a theme */
static int choices[THEME_CHOICE_COUNT + 1];    /* row 0: "Your theme" (-1), then the themes */
static int row_count = 0, row = 0, first = 0;

void collection_theme_pick (int id) {
    pick_id = id;
    row_count = 0;
    choices[row_count++] = -1;
    for (int c = 0; c < THEME_CHOICE_COUNT; c++) {
        if (card_themes_choice_name(c)[0]) {
            choices[row_count++] = c;
        }
    }
    int now = theme_of(collections_name(id));
    row = 0;
    for (int i = 0; i < row_count; i++) {
        if (choices[i] == now) {
            row = i;
        }
    }
    first = (row >= ROWS_SHOWN) ? row - ROWS_SHOWN / 2 : 0;
    if (first > row_count - ROWS_SHOWN) first = row_count - ROWS_SHOWN;
    if (first < 0) first = 0;
    theme_browse_open(choices + 1, row_count - 1);   /* colour squares and the live preview */
    picking = true;
}

bool collection_theme_process (menu_t *menu) {
    if (!picking) {
        return false;
    }
    if (menu->actions.go_up && row > 0) {
        row--;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down && row < row_count - 1) {
        row++;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter || menu->actions.back) {
        if (menu->actions.enter) {
            set_theme(collections_name(pick_id), choices[row]);
            sound_play_effect(SFX_SETTING);
        } else {
            sound_play_effect(SFX_EXIT);
        }
        theme_browse_close(false);  /* the cards show the player's own theme again */
        picking = false;
        return true;
    }
    if (row < first) first = row;
    if (row >= first + ROWS_SHOWN) first = row - ROWS_SHOWN + 1;
    theme_browse_step(choices[row] >= 0 ? choices[row] : card_themes_in_use_choice());
    return true;
}

void collection_theme_draw (void) {
    if (!picking) {
        return;
    }
    int shown = (row_count < ROWS_SHOWN) ? row_count : ROWS_SHOWN;
    int height = 40 + shown * ROW_HEIGHT + 8;
    ui_components_dialog_draw(LIST_WIDTH, height);
    int x0 = DISPLAY_CENTER_X - LIST_WIDTH / 2, y0 = DISPLAY_CENTER_Y - height / 2;
    char title[80];
    snprintf(title, sizeof(title), "Theme for %s", collections_name(pick_id));
    rdpq_text_printf(&(rdpq_textparms_t) { .width = LIST_WIDTH, .height = 26, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES, .style_id = STL_GRAY }, FNT_DEFAULT, x0, y0 + 6, "%s", title);
    int now = theme_of(collections_name(pick_id));
    int bar_y = y0 + 34 + (row - first) * ROW_HEIGHT;
    ui_components_box_draw(x0 + 8, bar_y, x0 + LIST_WIDTH - 8, bar_y + ROW_HEIGHT, CONTEXT_MENU_HIGHLIGHT_COLOR);
    for (int i = 0; i < shown; i++) {
        int r = first + i, y = y0 + 34 + i * ROW_HEIGHT;
        int c = choices[r];
        if (c >= 0) {
            theme_browse_swatch_draw(c, x0 + LIST_WIDTH - 44 - THEME_BROWSE_SWATCH_WIDTH, y, ROW_HEIGHT);
        }
        rdpq_text_printf(&(rdpq_textparms_t) { .width = 288, .height = ROW_HEIGHT, .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES, .style_id = (c == now) ? STL_GREEN : STL_DEFAULT },
            FNT_DEFAULT, x0 + 24, y, "%s", (c < 0) ? "Your theme" : card_themes_choice_name(c));
    }
    if (first > 0) {
        rdpq_text_printf(&(rdpq_textparms_t) { .width = 20, .height = ROW_HEIGHT, .valign = VALIGN_CENTER }, FNT_DEFAULT,
            x0 + LIST_WIDTH - 36, y0 + 34, "▲");
    }
    if (first + shown < row_count) {
        rdpq_text_printf(&(rdpq_textparms_t) { .width = 20, .height = ROW_HEIGHT, .valign = VALIGN_CENTER }, FNT_DEFAULT,
            x0 + LIST_WIDTH - 36, y0 + 34 + (shown - 1) * ROW_HEIGHT, "▼");
    }
}
