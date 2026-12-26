#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attract.h"
#include "folder_memory.h"
#include "ini_parser.h"
#include "menu_features.h"
#include "path.h"
#include "profiles.h"
#include "safe_file.h"

#define FOLDER_MEMORY_PATH  profiles_file("folders.ini")   /* the playing profile's */
#define FOLDER_MEMORY_TMP_PATH  profiles_file("folders.tmp")

/* Also save once the selection has rested this long, so switching the
   console off on the Files screen doesn't lose the position. */
#define IDLE_SAVE_MS    (3000)

#define MAX_FOLDERS     (16)    /* most recently used first */
#define MAX_TEXT        (256)

/* A text in just the memory it needs; kept for the next one that fits. */
typedef struct {
    char *text;     /* NULL before the first */
    int room;
} kept_text_t;

typedef struct {
    kept_text_t path;
    kept_text_t name;
} folder_t;

static folder_t folders[MAX_FOLDERS];
static int folder_count = 0;
static bool loaded = false;
static int loaded_for = 0;     /* profiles_generation() when loaded */
static bool dirty = false;

/* The folder being shown, and the selection last recorded for it. */
static char current_path[MAX_TEXT] = "";
static int current_selected = -1;
static bool reselect = false;
static uint64_t moved_at = 0;

static void copy_text (char *dst, const char *src) {
    strncpy(dst, src, MAX_TEXT - 1);
    dst[MAX_TEXT - 1] = '\0';
}

/* False if there is no memory for it (the old text stays). */
static bool keep_text (kept_text_t *kept, const char *src) {
    int length = strnlen(src, MAX_TEXT - 1);
    if (length + 1 > kept->room) {
        int room = (length + 1 + 31) & ~31;
        char *bigger = realloc(kept->text, room);
        if (!bigger) {
            return false;
        }
        kept->text = bigger;
        kept->room = room;
    }
    memcpy(kept->text, src, length);
    kept->text[length] = '\0';
    return true;
}

static void load (void) {
    if (loaded && loaded_for == profiles_generation()) {
        return;
    }
    loaded = true;
    loaded_for = profiles_generation();   /* another player: forget the last one's */
    folder_count = 0;
    dirty = false;

    /* If power was cut between remove and rename, the temp file is the good copy. */
    ini_t *ini = ini_load(FOLDER_MEMORY_PATH);
    if (!ini) {
        ini = ini_try_load(FOLDER_MEMORY_TMP_PATH);
    }

    /* One [folders] section with path0, selected0, path1, ...: the settings
       reader keeps at most 8 sections, so the older layout (a [folderN]
       section each) lost every place after the eighth. Read as a fallback. */
    bool one_section = ini_get_string(ini, "folders", "path0", "")[0] != '\0';
    for (int i = 0; i < MAX_FOLDERS; i++) {
        char section[16], path_key[16], name_key[16];
        snprintf(section, sizeof(section), one_section ? "folders" : "folder%d", i);
        snprintf(path_key, sizeof(path_key), one_section ? "path%d" : "path", i);
        snprintf(name_key, sizeof(name_key), one_section ? "selected%d" : "selected", i);
        const char *path = ini_get_string(ini, section, path_key, "");
        const char *name = ini_get_string(ini, section, name_key, "");
        if (path[0] != '\0' && name[0] != '\0' && keep_text(&folders[folder_count].path, path)
            && keep_text(&folders[folder_count].name, name)) {
            folder_count++;
        }
    }

    ini_free(ini);
}

static const char *lookup (const char *path) {
    for (int i = 0; i < folder_count; i++) {
        if (strcmp(folders[i].path.text, path) == 0) {
            return folders[i].name.text;
        }
    }
    return NULL;
}

/* Record the selection for a folder and move that folder to the front. */
static void remember (const char *path, const char *name) {
    int found = -1;
    for (int i = 0; i < folder_count; i++) {
        if (strcmp(folders[i].path.text, path) == 0) {
            found = i;
            break;
        }
    }

    if (found == 0) {
        if (strcmp(folders[0].name.text, name) != 0 && keep_text(&folders[0].name, name)) {
            dirty = true;
        }
        return;
    }

    /* Make room at the front; the oldest folder drops off the end if the list is full. */
    int last = (found > 0) ? found : ((folder_count < MAX_FOLDERS) ? folder_count : MAX_FOLDERS - 1);
    folder_t front = folders[last];     /* its texts' memory is used again */
    if (!keep_text(&front.path, path) || !keep_text(&front.name, name)) {
        /* No memory: that place is given up, the others stay as they were. */
        free(front.path.text);
        free(front.name.text);
        if (last < folder_count) {
            memmove(&folders[last], &folders[last + 1], (folder_count - last - 1) * sizeof(folder_t));
            folder_count--;
        }
        memset(&folders[folder_count], 0, sizeof(folder_t));
        return;
    }
    if (last == folder_count) {
        folder_count++;
    }
    memmove(&folders[1], &folders[0], last * sizeof(folder_t));
    folders[0] = front;
    dirty = true;
}

static const char *key_override = NULL;

void folder_memory_use_key (const char *key) {
    key_override = key;
}

void folder_memory_update (menu_t *menu) {
    if (!features_enabled(FEATURE_REMEMBER_SELECTION) || !menu->browser.directory) {
        return;
    }

    load();

    const char *path = key_override ? key_override : path_get(menu->browser.directory);

    if (strcmp(path, current_path) != 0 || reselect) {
        /* Just arrived in another folder. Only move the selection if nothing
           else has placed it (going back up already selects the folder left). */
        copy_text(current_path, path);
        current_selected = -1;

        const char *name = lookup(path);
        if (name && (menu->browser.selected == 0 || reselect)) {
            for (int i = 0; i < menu->browser.entries; i++) {
                if (strcmp(menu->browser.list[i].name, name) == 0) {
                    menu->browser.selected = i;
                    menu->browser.entry = &menu->browser.list[i];
                    break;
                }
            }
        }
        reselect = false;
    }

    if (menu->browser.entry && menu->browser.selected != current_selected) {
        current_selected = menu->browser.selected;
        remember(path, menu->browser.entry->name);
        moved_at = get_ticks_ms();
    }

    // Not while attract mode moves the covers: that would write the card every few seconds (attract.h).
    if (dirty && (get_ticks_ms() - moved_at) >= IDLE_SAVE_MS && !attract_running() && safe_file_idle_turn()) {  // one idle save at a time
        folder_memory_flush();
    }
}

void folder_memory_reselect (void) {
    reselect = true;
}

/* Written to a temporary file first, so a power cut can't leave half a file. */
void folder_memory_flush (void) {
    if (!dirty) {
        return;
    }
    dirty = false;

    ini_t *ini = ini_create();
    for (int i = 0; i < folder_count; i++) {
        char path_key[16], name_key[16];
        snprintf(path_key, sizeof(path_key), "path%d", i);
        snprintf(name_key, sizeof(name_key), "selected%d", i);
        ini_set_string(ini, "folders", path_key, folders[i].path.text);
        ini_set_string(ini, "folders", name_key, folders[i].name.text);
    }

    if (ini_save(ini, FOLDER_MEMORY_TMP_PATH)) {
        if (!safe_file_replace(FOLDER_MEMORY_TMP_PATH, FOLDER_MEMORY_PATH)) {
            debugf("folder memory: could not replace %s\n", FOLDER_MEMORY_PATH);
        }
    } else {
        debugf("folder memory: could not write %s\n", FOLDER_MEMORY_TMP_PATH);
    }

    ini_free(ini);
}
