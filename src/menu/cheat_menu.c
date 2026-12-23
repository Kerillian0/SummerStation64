/**
 * @file cheat_menu.c
 * @brief A game's cheats, for Game info's Cheats tab (see cheat_menu.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>

#include "cheat_menu.h"
#include "folder_index.h"
#include "cheat_ready.h"
#include "cheat_text.h"
#include "path.h"
#include "rom_info.h"
#include "safe_file.h"
#include "utils/fs.h"
#include "views/views.h"

#define FILE_MAX        (64 * 1024)     /* a cheat file larger than this is not opened */

static bool loaded = false;         /* the file is read (it may hold no cheats yet) */
static bool changed = false;
static char file_path[256];
static char *text = NULL;           /* the file as read, cut into lines */
static char **lines = NULL;         /* each line's start */
static int line_count = 0;
static file_cheat_t *cheats = NULL; /* CHEAT_MENU_MOST of them, only while loaded (8 KB) */
static int cheat_count = 0;
static uint8_t *rows = NULL;        /* the ones the tab shows: all but "Must be on" */
static int row_count = 0;

/* A file's path with another ending: "sd:/N64/Game.z64" -> "sd:/N64/Game.datel". */
static bool path_with (const char *rom_path, const char *ending, char *out, size_t size) {
    path_t *p = path_create(rom_path);
    path_ext_replace(p, (char *) ending);
    snprintf(out, size, "%s", path_get(p));
    path_free(p);
    return !folder_index_missing(out) && file_exists(out);
}

bool cheat_menu_available (const char *rom_path) {
    char p[256];
    return path_with(rom_path, "datel", p, sizeof(p)) || path_with(rom_path, "datel.txt", p, sizeof(p));
}

static void forget (void) {
    free(text);
    free(lines);
    free(cheats);
    free(rows);
    text = NULL;
    lines = NULL;
    cheats = NULL;
    rows = NULL;
    line_count = cheat_count = row_count = 0;
    loaded = changed = false;
}

/* Read the file, or start with an empty one (`there` false). */
static bool read_file (bool there) {
    long size = 0;
    FILE *f = there ? fopen(file_path, "rb") : NULL;
    if (there) {
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (size < 0 || size > FILE_MAX) {
            fclose(f);
            return false;
        }
    }
    text = malloc(size + 1);
    lines = malloc(sizeof(char *) * (size + 1));
    cheats = malloc(sizeof(file_cheat_t) * CHEAT_MENU_MOST);
    rows = malloc(CHEAT_MENU_MOST);
    bool ok = text && lines && cheats && rows && (size == 0 || fread(text, 1, size, f) == (size_t) size);
    if (f) fclose(f);
    if (!ok) {
        forget();
        return false;
    }
    text[size] = '\0';
    line_count = cheat_text_lines(text, lines, size + 1);
    cheat_count = cheat_text_read(lines, line_count, cheats, CHEAT_MENU_MOST);
    for (int i = 0; i < cheat_count; i++) {
        if (!cheats[i].must) {
            rows[row_count++] = i;
        }
    }
    loaded = true;
    return true;
}

static int on_count (void) {
    int n = 0;
    for (int i = 0; i < row_count; i++) n += cheats[rows[i]].on ? 1 : 0;
    return n;
}

/* The file as it should be now, and Use Cheats with it: on when any cheat is (it needs the Expansion Pak). */
static void save (menu_t *menu, const cheat_item_t *items, int items_count, const char *must) {
    size_t size = cheat_text_write(lines, line_count, cheats, cheat_count, items, items_count, must, NULL, 0);
    bool ok = true;
    if (size == 0) {
        ok = !file_exists(file_path) || (remove(file_path) == 0);    /* nothing left in it */
    } else {
        char temp[260];
        snprintf(temp, sizeof(temp), "%s.tmp", file_path);
        char *out = malloc(size + 1);
        FILE *f = out ? fopen(temp, "wb") : NULL;
        ok = (f != NULL);
        if (ok) {
            cheat_text_write(lines, line_count, cheats, cheat_count, items, items_count, must, out, size + 1);
            ok = (fwrite(out, 1, size, f) == size);
            ok = (fclose(f) == 0) && ok && safe_file_replace(temp, file_path);
            folder_index_changed(file_path);    /* perhaps a new file */
        }
        free(out);
    }
    int running = cheat_text_room(lines, cheats, cheat_count, items, items_count, must);
    debugf("cheats: %s %s, %d code lines on\n", ok ? "saved" : "could not save", file_path, running);
    if (!ok) {
        menu_show_error(menu, "Couldn't save the cheats");
        return;
    }
    cheat_ready_forget();   /* read again when the game starts */
    bool want = (running > 0) && is_memory_expanded();
    if (menu->load.rom_info.settings.cheats_enabled != want) {
        rom_config_setting_set_cheats(menu->load.rom_path, &menu->load.rom_info, want);
        menu->browser.reload = true;
    }
}

int cheat_menu_tab_open (menu_t *menu) {
    if (loaded) {
        return row_count;
    }
    const char *rom = path_get(menu->load.rom_path);
    if (!path_with(rom, "datel", file_path, sizeof(file_path)) && !path_with(rom, "datel.txt", file_path, sizeof(file_path))) {
        return 0;
    }
    if (!read_file(true)) {
        debugf("cheats: could not read %s\n", file_path);
        return 0;
    }
    if (row_count == 0) {
        forget();
        return 0;
    }
    debugf("cheats: %s, %d of %d on\n", file_path, on_count(), row_count);
    return row_count;
}

int cheat_menu_tab_count (void) {
    return row_count;
}

int cheat_menu_tab_on_count (void) {
    return on_count();
}

const char *cheat_menu_tab_name (int i) {
    return (i >= 0 && i < row_count) ? cheats[rows[i]].name : "";
}

bool cheat_menu_tab_on (int i) {
    return i >= 0 && i < row_count && cheats[rows[i]].on;
}

bool cheat_menu_tab_switch (int i) {
    if (i < 0 || i >= row_count) {
        return true;
    }
    file_cheat_t *c = &cheats[rows[i]];
    c->on = !c->on;
    if (c->on && cheat_text_room(lines, cheats, cheat_count, NULL, 0, NULL) > CHEAT_LINES_MOST) {
        c->on = false;
        return false;
    }
    changed = true;
    return true;
}

void cheat_menu_tab_close (menu_t *menu) {
    if (loaded && changed) {
        save(menu, NULL, 0, NULL);
    }
    forget();
}

bool cheat_menu_pick_open (menu_t *menu, cheat_item_t *items, int count) {
    cheat_menu_tab_close(menu);     /* the tab's own changes first */
    const char *rom = path_get(menu->load.rom_path);
    bool there = path_with(rom, "datel", file_path, sizeof(file_path)) || path_with(rom, "datel.txt", file_path, sizeof(file_path));
    if (!there) {
        path_with(rom, "datel", file_path, sizeof(file_path));      /* a new one */
    }
    if (!read_file(there)) {
        return false;
    }
    cheat_text_mark(lines, cheats, cheat_count, items, count);
    return true;
}

bool cheat_menu_pick_fits (const cheat_item_t *items, int count, const char *must) {
    int more = 1;
    for (int i = 0; i < count; i++) more += (items[i].ticked && !items[i].was) ? 1 : 0;
    return cheat_count + more <= CHEAT_MENU_MOST
        && cheat_text_room(lines, cheats, cheat_count, items, count, must) <= CHEAT_LINES_MOST;
}

void cheat_menu_pick_close (menu_t *menu, const cheat_item_t *items, int count, const char *must) {
    bool differs = false;
    for (int i = 0; i < count; i++) differs |= (items[i].ticked != items[i].was);
    if (loaded && differs) {
        save(menu, items, count, must);
    }
    forget();
}
