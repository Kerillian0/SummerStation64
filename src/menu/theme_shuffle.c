#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "builtin_themes.h"
#include "card_themes.h"
#include "menu_options.h"
#include "profiles.h"
#include "safe_file.h"
#include "safe_mode.h"
#include "theme_shuffle.h"

#define MARKS_PATH      profiles_file("shufflemarks.txt")
#define MARKS_TMP_PATH  profiles_file("shufflemarks.tmp")
#define MARKS_MAX       (BUILTIN_THEME_COUNT + CARD_THEMES_MAX)

/* A mark: 'b' and a built-in's number, or 'c' and a card theme's folder key (card_themes_key_of()). */
typedef struct {
    char kind;
    int value;
} mark_t;

static mark_t marks[MARKS_MAX];
static int mark_count = 0;
static int marks_for = -1;      /* the profiles_generation() they were read for */
static bool marks_changed = false;

const char *theme_shuffle_name (int value) {
    switch (value) {
        case THEME_SHUFFLE_OFF: return "Off";
        case THEME_SHUFFLE_ALL: return "All Themes";
        case THEME_SHUFFLE_MARKED: return "Marked Only";
        default: return "";
    }
}

static void load_marks (void) {
    if (marks_for == profiles_generation()) {
        return;
    }
    marks_for = profiles_generation();
    mark_count = 0;
    marks_changed = false;
    FILE *f = fopen(MARKS_PATH, "r");
    if (!f) {
        f = fopen(MARKS_TMP_PATH, "r");
    }
    if (!f) {
        return;
    }
    char line[32];
    while (mark_count < MARKS_MAX && fgets(line, sizeof(line), f)) {
        if ((line[0] == 'b' || line[0] == 'c') && line[1] == ' ') {
            marks[mark_count++] = (mark_t) { .kind = line[0], .value = atoi(line + 2) };
        }
    }
    fclose(f);
}

static bool mark_of (int choice, mark_t *out) {
    if (choice < THEME_CHOICE_CARD) {
        *out = (mark_t) { .kind = 'b', .value = choice };
        return true;
    }
    int key = card_themes_key_of(choice);
    *out = (mark_t) { .kind = 'c', .value = key };
    return key != 0;
}

static int find_mark (int choice) {
    mark_t m;
    if (!mark_of(choice, &m)) {
        return -1;
    }
    load_marks();
    for (int i = 0; i < mark_count; i++) {
        if (marks[i].kind == m.kind && marks[i].value == m.value) {
            return i;
        }
    }
    return -1;
}

bool theme_shuffle_marked (int choice) {
    return find_mark(choice) >= 0;
}

void theme_shuffle_toggle (int choice) {
    int at = find_mark(choice);
    if (at >= 0) {
        marks[at] = marks[--mark_count];
    } else {
        mark_t m;
        if (!mark_of(choice, &m) || mark_count >= MARKS_MAX) {
            return;
        }
        marks[mark_count++] = m;
    }
    marks_changed = true;
}

void theme_shuffle_flush (void) {
    if (!marks_changed) {
        return;
    }
    marks_changed = false;
    if (mark_count == 0) {
        safe_file_remove(MARKS_TMP_PATH, MARKS_PATH);
        return;
    }
    FILE *f = fopen(MARKS_TMP_PATH, "w");
    bool ok = f != NULL;
    for (int i = 0; ok && i < mark_count; i++) {
        ok = fprintf(f, "%c %d\n", marks[i].kind, marks[i].value) > 0;
    }
    if (f) {
        ok = (fclose(f) == 0) && ok;
    }
    if (!ok || !safe_file_replace(MARKS_TMP_PATH, MARKS_PATH)) {
        debugf("theme shuffle: could not save the marks\n");
    }
}

void theme_shuffle_start (void) {
    static int done_for = -1;
    if (done_for == profiles_generation()) {
        return;
    }
    done_for = profiles_generation();
    int how = options_get(OPTION_THEME_SHUFFLE);
    if (how == THEME_SHUFFLE_OFF || safe_mode_active()) {
        return;
    }
    int now = options_get(OPTION_THEME);
    int pool[MARKS_MAX];
    int n = 0;
    for (int choice = 0; choice < THEME_CHOICE_COUNT && n < MARKS_MAX; choice++) {
        if (choice >= THEME_CHOICE_CARD && card_themes_key_of(choice) == 0) {
            break;      /* past the last card theme */
        }
        bool marked = theme_shuffle_marked(choice);
        bool in = (how == THEME_SHUFFLE_ALL) ? (choice != BUILTIN_THEME_FROM_CARD || marked) : marked;
        if (in && choice != now) {
            pool[n++] = choice;
        }
    }
    if (n == 0) {
        debugf("theme shuffle: nothing to pick from\n");
        return;
    }
    /* The time since power-on hardly differs from one start to the next, so mix in the clock and the theme it was. */
    uint32_t seed = (uint32_t) get_ticks() ^ ((uint32_t) time(NULL) * 2654435761u) ^ ((uint32_t) now * 40503u);
    seed ^= seed >> 15;
    seed *= 2246822519u;
    seed ^= seed >> 13;
    int pick = pool[seed % (uint32_t) n];
    options_change(OPTION_THEME, pick);
    card_themes_note_choice();
    options_flush();
    debugf("theme shuffle: %s (from %d)\n", card_themes_choice_name(pick), n);
}
