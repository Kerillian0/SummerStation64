/**
 * @file retro_compat.c
 * @brief How well each retro game plays: the lists, and each listed game's row.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libdragon.h>

#include "retro.h"
#include "retro_compat.h"

static compat_list_t lists[RETRO_SYSTEMS];
static bool tried[RETRO_SYSTEMS];

/* By entry->index: the row's place in its system's list, or -1. 2 bytes a game. */
static int16_t *rows = NULL;
static int rows_count = 0;

/* A whole file, or NULL. */
static char *read_all (const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = (size >= 0 && size < 512 * 1024) ? malloc(size + 1) : NULL;
    if (text && fread(text, 1, size, f) != (size_t) size) {
        free(text);
        text = NULL;
    }
    fclose(f);
    if (text) {
        text[size] = '\0';
    }
    return text;
}

static compat_list_t *list_for (retro_system_t system) {
    if (system <= RETRO_OTHER || system >= RETRO_SYSTEMS) {
        return NULL;
    }
    if (!tried[system]) {
        tried[system] = true;
        char sd[64], rom[64];
        snprintf(sd, sizeof(sd), "sd:/menu/compat/%s.txt", retro_folder(system));
        snprintf(rom, sizeof(rom), "rom:/compat/%s.txt", retro_folder(system));
        const char *from = sd;
        char *text = read_all(sd);
        if (!text) {
            from = rom;
            text = read_all(rom);
        }
        if (text && compat_list_parse(&lists[system], text)) {
            debugf("compat: %s list from %s, %d games\n", retro_name(system), from, lists[system].count);
        }
    }
    return lists[system].count ? &lists[system] : NULL;
}

void retro_compat_forget (void) {
    free(rows);
    rows = NULL;
    rows_count = 0;
}

void retro_compat_build (menu_t *menu) {
    retro_compat_forget();
    int total = menu->browser.entries;
    if (total <= 0) {
        return;
    }
    uint32_t from = get_ticks_ms();
    int listed[RETRO_SYSTEMS] = { 0 }, matched[RETRO_SYSTEMS] = { 0 };
    for (int i = 0; i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        if (e->type != ENTRY_TYPE_EMULATOR) {
            continue;
        }
        retro_system_t system = retro_system(e->name);
        if (system == RETRO_OTHER) {
            continue;
        }
        listed[system]++;
        compat_list_t *list = list_for(system);
        const compat_row_t *row = list ? compat_list_find(list, e->name) : NULL;
        if (!row) {
            continue;
        }
        if (!rows) {
            rows = malloc(total * sizeof(int16_t));     /* only once some game is on a list */
            if (!rows) {
                return;
            }
            rows_count = total;
            for (int k = 0; k < total; k++) {
                rows[k] = -1;
            }
        }
        if (e->index >= 0 && e->index < rows_count) {
            rows[e->index] = (int16_t) (row - list->rows);
            matched[system]++;
        }
    }
    for (int s = RETRO_OTHER + 1; s < RETRO_SYSTEMS; s++) {
        if (listed[s]) {
            debugf("compat: %s, %d of %d games on the list\n", retro_name(s), matched[s], listed[s]);
        }
    }
    if (listed[RETRO_NES] + listed[RETRO_SNES] + listed[RETRO_GB] + listed[RETRO_GBC]) {
        debugf("compat: found in %d ms\n", (int) (get_ticks_ms() - from));
    }
}

const compat_row_t *retro_compat_row (const entry_t *e) {
    if (!rows || !e || e->index < 0 || e->index >= rows_count || rows[e->index] < 0) {
        return NULL;
    }
    retro_system_t system = retro_system(e->name);
    if (system <= RETRO_OTHER || system >= RETRO_SYSTEMS || rows[e->index] >= lists[system].count) {
        return NULL;
    }
    return &lists[system].rows[rows[e->index]];
}

compat_status_t retro_compat_status (const entry_t *e) {
    const compat_row_t *row = retro_compat_row(e);
    return row ? (compat_status_t) row->status : COMPAT_UNTESTED;
}
