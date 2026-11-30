#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "card_themes.h"
#include "day_night.h"
#include "menu_options.h"
#include "utils/fs.h"

#define NAME_MAX_CHARS  (40)

static char names[CARD_THEMES_MAX][NAME_MAX_CHARS + 1];
static int count = 0;
static bool scanned = false;

static int key_of (const char *name) {
    uint32_t h = 2166136261u;
    for (const char *c = name; *c; c++) {
        h = (h ^ (uint8_t) *c) * 16777619u;
    }
    return (int) (h & 0x7FFFFFFF);
}

static bool theme_file (const char *name, char *out, size_t size) {
    snprintf(out, size, "%s/%s/theme.ini", CARD_THEMES_DIR, name);
    if (file_exists(out)) {
        return true;
    }
    snprintf(out, size, "%s/%s/theme.txt", CARD_THEMES_DIR, name);
    return file_exists(out);
}

static int by_name (const void *a, const void *b) {
    return strcasecmp((const char *) a, (const char *) b);
}

static int generation = 0;  /* goes up at every rescan (card_themes_generation()) */

void card_themes_rescan (void) {
    scanned = true;
    generation++;
    count = 0;
    if (!directory_exists(CARD_THEMES_DIR)) {
        return;
    }
    char found[CARD_THEMES_MAX][NAME_MAX_CHARS + 1];
    int n = 0;
    dir_t info;
    int result = dir_findfirst(CARD_THEMES_DIR, &info);
    while (result == 0 && n < CARD_THEMES_MAX) {
        if (info.d_type == DT_DIR && info.d_name[0] != '.' && strlen(info.d_name) <= NAME_MAX_CHARS) {
            snprintf(found[n++], NAME_MAX_CHARS + 1, "%s", info.d_name);
        }
        result = dir_findnext(CARD_THEMES_DIR, &info);
    }
    qsort(found, n, sizeof(found[0]), by_name);
    /* Only folders that hold a theme file. */
    char path[160];
    for (int i = 0; i < n; i++) {
        if (theme_file(found[i], path, sizeof(path))) {
            memcpy(names[count++], found[i], sizeof(names[0]));
        }
    }
    debugf("themes: %d on the card\n", count);
}

static void ensure_scanned (void) {
    if (!scanned) {
        card_themes_rescan();
    }
}

/* A collection's theme while it is open (collection_theme.h): it comes first. */
static int override_choice = -1;
static int override_key = 0;

void card_themes_override (int choice) {
    override_choice = choice;
    override_key = 0;
    int i = choice - THEME_CHOICE_CARD;
    if (i >= 0) {
        ensure_scanned();
        override_key = (i < count) ? key_of(names[i]) : 0;
    }
}

int card_themes_choice_of_name (const char *name) {
    ensure_scanned();
    for (int i = 0; i < count; i++) {
        if (!strcasecmp(names[i], name)) {
            return THEME_CHOICE_CARD + i;
        }
    }
    return -1;
}

/* The theme in use: a collection's, else the Theme row's, or the Night Theme's at night (day_night.h). */
int card_themes_in_use_choice (void) {
    if (override_choice >= 0) {
        return override_choice;
    }
    if (day_night_is_night()) {
        return options_get(OPTION_NIGHT_THEME) - 1;
    }
    return options_get(OPTION_THEME);
}

/* The list's place of the theme in use, found again by its folder name. */
static int slot_in_use (void) {
    if (override_choice >= 0) {
        if (override_choice < THEME_CHOICE_CARD) {
            return -1;
        }
        ensure_scanned();
        for (int i = 0; i < count; i++) {
            if (key_of(names[i]) == override_key) {
                override_choice = THEME_CHOICE_CARD + i;    /* the list moved: follow the folder */
                return i;
            }
        }
        return -1;
    }
    bool night = day_night_is_night();
    option_t which = night ? OPTION_NIGHT_THEME : OPTION_THEME;
    int choice = card_themes_in_use_choice();
    if (choice < THEME_CHOICE_CARD) {
        return -1;
    }
    ensure_scanned();
    int key = options_get(night ? OPTION_NIGHT_THEME_KEY : OPTION_THEME_KEY);
    for (int i = 0; i < count; i++) {
        if (key_of(names[i]) == key) {
            if (THEME_CHOICE_CARD + i != choice) {
                options_change(which, THEME_CHOICE_CARD + i + (night ? 1 : 0));    /* the list moved: follow the folder */
            }
            return i;
        }
    }
    return -1;
}

void card_themes_note_night (void) {
    int i = options_get(OPTION_NIGHT_THEME) - 1 - THEME_CHOICE_CARD;
    ensure_scanned();
    if (i >= 0 && i < count) {
        options_change(OPTION_NIGHT_THEME_KEY, key_of(names[i]));
    }
}

const char *card_themes_choice_name (int choice) {
    if (choice < THEME_CHOICE_CARD) {
        return builtin_theme_name(choice);
    }
    ensure_scanned();
    if (choice == options_get(OPTION_THEME) && slot_in_use() < 0) {
        return "Midnight (theme gone)";     /* its folder was removed on the PC */
    }
    int i = choice - THEME_CHOICE_CARD;
    return (i < count) ? names[i] : "";
}

void card_themes_note_choice (void) {
    int i = options_get(OPTION_THEME) - THEME_CHOICE_CARD;
    if (i >= 0 && i < count) {
        options_change(OPTION_THEME_KEY, key_of(names[i]));
    }
}

const char *card_themes_folder (void) {
    static char folder[120];
    int i = slot_in_use();
    if (i < 0) {
        return NULL;
    }
    snprintf(folder, sizeof(folder), "%s/%s", CARD_THEMES_DIR, names[i]);
    return folder;
}

const char *card_themes_path (void) {
    static char path[160];
    int i = slot_in_use();
    if (i < 0 || !theme_file(names[i], path, sizeof(path))) {
        return NULL;
    }
    return path;
}

const char *card_themes_name_in_use (void) {
    int i = slot_in_use();
    return (i < 0) ? NULL : names[i];
}

bool card_themes_exists (const char *name) {
    char path[160];
    return theme_file(name, path, sizeof(path));
}

bool card_themes_choose (const char *name) {
    card_themes_rescan();
    for (int i = 0; i < count; i++) {
        if (!strcasecmp(names[i], name)) {
            options_change(OPTION_THEME, THEME_CHOICE_CARD + i);
            options_change(OPTION_THEME_KEY, key_of(names[i]));
            return true;
        }
    }
    return false;
}

int card_themes_key_of (int choice) {
    ensure_scanned();
    int i = choice - THEME_CHOICE_CARD;
    return (i >= 0 && i < count) ? key_of(names[i]) : 0;
}

int card_themes_choice_of_key (int key) {
    ensure_scanned();
    for (int i = 0; i < count; i++) {
        if (key_of(names[i]) == key) {
            return THEME_CHOICE_CARD + i;
        }
    }
    return -1;
}

int card_themes_generation (void) {
    return generation;
}

const char *card_themes_path_of (int choice) {
    static char path[160];
    ensure_scanned();
    int i = choice - THEME_CHOICE_CARD;
    if (i < 0 || i >= count || !theme_file(names[i], path, sizeof(path))) {
        return NULL;
    }
    return path;
}

const char *card_themes_folder_of (int choice) {
    static char folder[120];
    ensure_scanned();
    int i = choice - THEME_CHOICE_CARD;
    if (i < 0 || i >= count) {
        return NULL;
    }
    snprintf(folder, sizeof(folder), "%s/%s", CARD_THEMES_DIR, names[i]);
    return folder;
}
