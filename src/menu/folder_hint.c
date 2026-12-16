/**
 * @file folder_hint.c
 * @brief Tells the player when other folders on the card hold games the Games tab isn't showing.
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>

#include "folder_hint.h"
#include "game_learn.h"
#include "games_folders.h"
#include "games_ui.h"
#include "menu_options.h"
#include "tabs.h"
#include "ui_components.h"
#include "utils/fs.h"

#define REST_MS         (2000)      /* the Games tab still this long first */
#define SHOW_MS         (9000)
#define MOST_FOLDERS    (32)        /* top folders looked through */
#define MOST_INSIDE     (16)        /* folders looked into inside each, one level down */
#define NAME_LENGTH     FOLDER_HINT_NAME

/* The files the Games tab shows: browser.c's ROM, disk and emulator extensions. */
static const char *game_extensions[] = { "z64", "n64", "v64", "rom", "ndd", "nes", "sfc", "smc", "gb", "gbc",
    "sms", "gg", "sg", "chf", "rzx", "mx1", "mx2", "emu", NULL };

typedef enum { WAITING, LISTED, DONE } stage_t;

static stage_t stage = WAITING;
static char folders[MOST_FOLDERS][NAME_LENGTH];
static int folder_count = 0, next = 0;
static char found[3][NAME_LENGTH];
static int found_count = 0;
static uint32_t found_hash = 2166136261u;
static int selected = -1;
static uint64_t rested_since = 0;
static char note[256];
static uint64_t note_until = 0;

static uint32_t hash_more (uint32_t h, const char *s) {
    for (; *s; s++) {
        h = (h ^ (unsigned char) *s) * 16777619u;
    }
    return (h ^ '/') * 16777619u;
}

bool folder_hint_shown (menu_t *menu, const char *folder) {
    const char *listed[GAMES_FOLDERS_MAX + 1];
    int count = games_folders_list(menu, listed);
    for (int i = 0; i < count; i++) {
        if (!strcasecmp(listed[i], folder)) {
            return true;
        }
    }
    const char *tabs[TABS_PLACES];
    count = tabs_folders(tabs);
    for (int i = 0; i < count; i++) {
        if (!strcasecmp(tabs[i], folder)) {
            return true;
        }
    }
    return false;
}

static bool shown_already (menu_t *menu, const char *folder) {
    return folder_hint_shown(menu, folder);
}

static bool left_out (const char *name) {
    return name[0] == '.' || name[0] == '$' || !strcasecmp(name, "menu") || !strcasecmp(name, "saves")
        || !strcasecmp(name, "System Volume Information");
}

int folder_hint_top_folders (menu_t *menu, char (*out)[FOLDER_HINT_NAME], int most) {
    int count = 0;
    dir_t info;
    int result = dir_findfirst("sd:/", &info);
    while (result == 0 && count < most) {
        if (info.d_type == DT_DIR && !left_out(info.d_name) && strlen(info.d_name) + 2 < FOLDER_HINT_NAME) {
            snprintf(out[count], FOLDER_HINT_NAME, "/%s", info.d_name);
            if (!shown_already(menu, out[count])) {
                count++;
            }
        }
        result = dir_findnext("sd:/", &info);
    }
    return count;
}

/* The card's top folders not on the Games tab already. */
static void list_top (menu_t *menu) {
    folder_count = folder_hint_top_folders(menu, folders, MOST_FOLDERS);
}

int folder_hint_games_in (menu_t *menu, const char *folder, bool inside_too, int most) {
    char path[NAME_LENGTH + 8];
    snprintf(path, sizeof(path), "sd:%s", folder);
    char inside[MOST_INSIDE][NAME_LENGTH];
    int inside_count = 0, games = 0;
    dir_t info;
    int result = dir_findfirst(path, &info);
    while (result == 0 && games < most) {
        if (info.d_type == DT_DIR) {
            if (inside_too && inside_count < MOST_INSIDE && !left_out(info.d_name) && strlen(folder) + strlen(info.d_name) + 2 < NAME_LENGTH) {
                snprintf(inside[inside_count], NAME_LENGTH, "%s%s%s", folder, (folder[1] ? "/" : ""), info.d_name);
                if (!shown_already(menu, inside[inside_count])) {
                    inside_count++;     /* a folder the Games tab reads already isn't counted twice */
                }
            }
        } else if (file_has_extensions(info.d_name, game_extensions)) {
            games++;
        }
        result = dir_findnext(path, &info);
    }
    for (int i = 0; i < inside_count && games < most; i++) {
        char sub[NAME_LENGTH + 8];
        snprintf(sub, sizeof(sub), "sd:%s", inside[i]);
        result = dir_findfirst(sub, &info);
        while (result == 0 && games < most) {
            if (info.d_type != DT_DIR && file_has_extensions(info.d_name, game_extensions)) {
                games++;
            }
            result = dir_findnext(sub, &info);
        }
    }
    return games;
}

/* Whether a folder ("/SNES") holds a game, in it or one folder down (what adding it would show). */
static bool has_games (menu_t *menu, const char *folder) {
    return folder_hint_games_in(menu, folder, true, 1) > 0;
}

static void show_note (void) {
    char names[3 * NAME_LENGTH + 32] = "";
    int named = (found_count < 3) ? found_count : 3;
    for (int i = 0; i < named; i++) {
        size_t used = strlen(names);
        snprintf(names + used, sizeof(names) - used, "%s%s", i ? ", " : "", found[i] + 1);
    }
    if (found_count > 3) {
        size_t used = strlen(names);
        snprintf(names + used, sizeof(names) - used, " and %d more", found_count - 3);
    }
    snprintf(note, sizeof(note), "%s on the card %s games not shown here: %s.\n"
        "To show them: Folders tab, Z on the folder,\nAdd this folder to Games.",
        (found_count == 1) ? "A folder" : "Other folders", (found_count == 1) ? "has" : "have", names);
    note_until = get_ticks_ms() + SHOW_MS;
}

void folder_hint_update (menu_t *menu) {
    if (stage == DONE) {
        return;
    }
    uint64_t now = get_ticks_ms();
    if (menu->browser.selected != selected || games_ui_tab_shown() != GAMES_TAB_GAMES) {
        selected = menu->browser.selected;
        rested_since = now;
        return;
    }
    if (now - rested_since < REST_MS || game_learn_busy()) {
        return;     /* one card job at a time: the idle reader first */
    }
    if (stage == WAITING) {
        uint64_t began = get_ticks_ms();
        list_top(menu);
        stage = LISTED;
        next = 0;
        debugf("folder hint: %d top folders to look into (%d ms)\n", folder_count, (int) (get_ticks_ms() - began));
        return;
    }
    if (next < folder_count) {
        uint64_t began = get_ticks_ms();
        const char *folder = folders[next++];
        bool games = has_games(menu, folder);
        debugf("folder hint: %s %s (%d ms)\n", folder, games ? "has games" : "has none", (int) (get_ticks_ms() - began));
        if (games) {
            if (found_count < 3) {
                snprintf(found[found_count], NAME_LENGTH, "%s", folder);
            }
            found_count++;
            found_hash = hash_more(found_hash, folder);
        }
        return;
    }
    stage = DONE;
    int key = (int) (found_hash & 0x3FFFFFFF);
    if (found_count == 0 || options_get(OPTION_FOLDER_HINT) == key) {
        return;     /* nothing to point out, or this set was pointed out before */
    }
    options_set(OPTION_FOLDER_HINT, key);
    show_note();
}

void folder_hint_draw (void) {
    if (note_until && get_ticks_ms() < note_until) {
        ui_components_messagebox_draw("%s", note);
    }
}
