#include <libdragon.h>
#include <stdio.h>
#include <string.h>

#include "menu_name.h"
#include "safe_file.h"

#define NAME_PATH       "sd:/menu/menuname.txt"
#define NAME_TMP_PATH   "sd:/menu/menuname.tmp"

static char own[MENU_NAME_MAX + 1];
static bool loaded = false;

static void load (void) {
    if (loaded) {
        return;
    }
    loaded = true;
    own[0] = '\0';
    FILE *f = fopen(NAME_PATH, "r");
    if (!f) {
        f = fopen(NAME_TMP_PATH, "r");  /* power went off between writing and swapping it in */
    }
    if (!f) {
        return;
    }
    char line[64];
    if (fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        snprintf(own, sizeof(own), "%s", line);
    }
    fclose(f);
}

const char *menu_name_shown (void) {
    load();
    return own[0] ? own : MENU_DISPLAY_NAME;
}

bool menu_name_is_own (void) {
    load();
    return own[0] != '\0';
}

void menu_name_set (const char *name) {
    load();
    snprintf(own, sizeof(own), "%s", name ? name : "");
    if (!own[0]) {
        safe_file_remove(NAME_TMP_PATH, NAME_PATH);
        return;
    }
    FILE *f = fopen(NAME_TMP_PATH, "w");
    bool ok = f && fprintf(f, "%s\n", own) > 0;
    if (f) {
        ok = (fclose(f) == 0) && ok;
    }
    if (!ok || !safe_file_replace(NAME_TMP_PATH, NAME_PATH)) {
        debugf("menu name: could not save %s\n", NAME_PATH);
    }
}
