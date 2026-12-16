/**
 * @file games_folders.c
 * @brief Which folders the Games tab shows games from.
 */

#include <libdragon.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "games_folders.h"
#include "safe_file.h"
#include "utils/fs.h"

#define FOLDERS_PATH        "sd:/menu/gamefolders.txt"
#define FOLDERS_TMP_PATH    "sd:/menu/gamefolders.tmp"
#define HACKS_PATH          "sd:/menu/hackfolders.txt"
#define HACKS_TMP_PATH      "sd:/menu/hackfolders.tmp"
#define HOMEBREW_PATH       "sd:/menu/homebrewfolders.txt"
#define HOMEBREW_TMP_PATH   "sd:/menu/homebrewfolders.tmp"
#define FOLDER_LENGTH       (128)

/* A list of folders kept in a file on the card, one per line. */
typedef struct {
    const char *path, *tmp_path, *what;
    char folders[GAMES_FOLDERS_MAX + 1][FOLDER_LENGTH];
    int count;
    bool loaded;
} folder_list_t;

static folder_list_t games = { .path = FOLDERS_PATH, .tmp_path = FOLDERS_TMP_PATH, .what = "game folders" };
static folder_list_t hacks = { .path = HACKS_PATH, .tmp_path = HACKS_TMP_PATH, .what = "hack folders" };
static folder_list_t homebrew = { .path = HOMEBREW_PATH, .tmp_path = HOMEBREW_TMP_PATH, .what = "homebrew folders" };

/* "sd:/N64(JP)/" -> "/N64(JP)": from the top of the card, no slash at the end. */
static void tidy (char *out, const char *path) {
    const char *from = strstr(path, ":/");
    from = from ? from + 1 : path;
    snprintf(out, FOLDER_LENGTH, "%s", (from[0] == '/') ? from : "/");
    size_t length = strlen(out);
    while (length > 1 && out[length - 1] == '/') {
        out[--length] = '\0';
    }
}

static void load (folder_list_t *list) {
    if (list->loaded) {
        return;
    }
    list->loaded = true;
    list->count = 0;
    FILE *f = fopen(list->path, "r");
    if (!f) {
        f = fopen(list->tmp_path, "r");     /* a save that was cut off */
    }
    if (!f) {
        return;
    }
    char line[FOLDER_LENGTH + 4];
    int most = (list == &games) ? GAMES_FOLDERS_MAX : GAMES_FOLDERS_MAX + 1;
    while (list->count < most && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '/') {
            tidy(list->folders[list->count++], line);
        }
    }
    fclose(f);
    debugf("%s: %d added\n", list->what, list->count);
}

static void save (folder_list_t *list) {
    FILE *f = fopen(list->tmp_path, "w");
    if (!f) {
        debugf("%s: could not write %s\n", list->what, list->tmp_path);
        return;
    }
    bool ok = true;
    for (int i = 0; i < list->count; i++) {
        ok = ok && (fprintf(f, "%s\n", list->folders[i]) > 0);
    }
    ok = (fclose(f) == 0) && ok;
    if (!ok || !safe_file_replace(list->tmp_path, list->path)) {
        debugf("%s: could not save %s\n", list->what, list->path);
    }
}

static int find (folder_list_t *list, const char *tidied) {
    for (int i = 0; i < list->count; i++) {
        if (!strcasecmp(list->folders[i], tidied)) {
            return i;
        }
    }
    return -1;
}

static bool list_add (folder_list_t *list, const char *path, int most) {
    load(list);
    char tidied[FOLDER_LENGTH];
    tidy(tidied, path);
    if (find(list, tidied) >= 0 || list->count >= most) {
        return false;
    }
    strcpy(list->folders[list->count++], tidied);
    save(list);
    return true;
}

static bool list_remove (folder_list_t *list, const char *path) {
    load(list);
    char tidied[FOLDER_LENGTH];
    tidy(tidied, path);
    int i = find(list, tidied);
    if (i < 0) {
        return false;
    }
    for (; i < list->count - 1; i++) {
        strcpy(list->folders[i], list->folders[i + 1]);
    }
    list->count--;
    save(list);
    return true;
}

int games_folders_list (menu_t *menu, const char **out) {
    load(&games);
    static char start[FOLDER_LENGTH];
    tidy(start, menu->settings.default_directory ? menu->settings.default_directory : "/");
    int n = 0;
    out[n++] = start;
    for (int i = 0; i < games.count; i++) {
        if (strcasecmp(games.folders[i], start) != 0) {
            out[n++] = games.folders[i];
        }
    }
    return n;
}

bool games_folders_has (const char *path) {
    load(&games);
    char tidied[FOLDER_LENGTH];
    tidy(tidied, path);
    return find(&games, tidied) >= 0;
}

static char dropped[FOLDER_LENGTH * 2];

const char *games_folders_dropped (void) {
    return dropped;
}

bool games_folders_add (const char *path) {
    dropped[0] = '\0';
    load(&games);
    if (games.count >= GAMES_FOLDERS_MAX && !games_folders_has(path)) {
        /* Full: forget added folders that are no longer on the card, to make room. */
        for (int i = games.count - 1; i >= 0; i--) {
            char full[FOLDER_LENGTH + 4];
            snprintf(full, sizeof(full), "sd:%s", games.folders[i]);
            if (directory_exists(full)) {
                continue;
            }
            debugf("game folders: %s is no longer on the card, forgotten to make room\n", games.folders[i]);
            size_t used = strlen(dropped);
            snprintf(dropped + used, sizeof(dropped) - used, "%s%s", used ? ", " : "", games.folders[i]);
            games_folders_remove(full);     /* and no longer marked hacks or homebrew */
        }
    }
    return list_add(&games, path, GAMES_FOLDERS_MAX);
}

bool games_folders_remove (const char *path) {
    list_remove(&hacks, path);  /* no longer in the Games tab: no longer marked either */
    list_remove(&homebrew, path);
    return list_remove(&games, path);
}

int games_folders_count (void) {
    load(&games);
    return games.count;
}

void games_folders_clear (void) {
    load(&games);
    if (games.count > 0) {
        games.count = 0;
        save(&games);
    }
    load(&hacks);
    if (hacks.count > 0) {
        hacks.count = 0;
        save(&hacks);
    }
    load(&homebrew);
    if (homebrew.count > 0) {
        homebrew.count = 0;
        save(&homebrew);
    }
}

bool games_folders_is_hacks (const char *path) {
    load(&hacks);
    char tidied[FOLDER_LENGTH];
    tidy(tidied, path);
    return find(&hacks, tidied) >= 0;
}

bool games_folders_mark_hacks (const char *path, bool marked) {
    return marked ? list_add(&hacks, path, GAMES_FOLDERS_MAX + 1) : list_remove(&hacks, path);
}

static bool entry_in (folder_list_t *list, const char *name) {
    load(list);
    if (!name || list->count == 0) {
        return false;
    }
    /* "N64 Hacks/Game.z64" -> "/N64 Hacks"; a name without a folder is in the top of the card. */
    char folder[FOLDER_LENGTH];
    const char *slash = strrchr(name, '/');
    int length = slash ? (int) (slash - name) : 0;
    if (length >= FOLDER_LENGTH - 2) {
        return false;
    }
    folder[0] = '/';
    memcpy(folder + 1, name, length);
    folder[length + 1] = '\0';
    if (length == 0) {
        folder[1] = '\0';
    }
    if (find(list, folder) >= 0) {
        return true;
    }
    /* A game one folder down ("N64 Hacks/Zelda/Game.z64"): its folder's folder may be marked. */
    char *up = strrchr(folder, '/');
    if (up && up != folder) {
        *up = '\0';
        return find(list, folder) >= 0;
    }
    return false;
}

bool games_folders_entry_in_hacks (const char *name) {
    return entry_in(&hacks, name);
}

bool games_folders_is_homebrew (const char *path) {
    load(&homebrew);
    char tidied[FOLDER_LENGTH];
    tidy(tidied, path);
    return find(&homebrew, tidied) >= 0;
}

bool games_folders_mark_homebrew (const char *path, bool marked) {
    return marked ? list_add(&homebrew, path, GAMES_FOLDERS_MAX + 1) : list_remove(&homebrew, path);
}

bool games_folders_entry_in_homebrew (const char *name) {
    return entry_in(&homebrew, name);
}

const char *entry_file_name (const char *name) {
    const char *slash = name ? strrchr(name, '/') : NULL;
    return slash ? slash + 1 : (name ? name : "");
}
