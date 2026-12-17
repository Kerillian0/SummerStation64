/**
 * @file save_peek.c
 * @brief Save peek: reads the game's save file from the card and adds a
 *        couple of rows for each file in it to Game info's Saves tab.
 */

#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>

#include "game_info_tabs.h"
#include "save_backup.h"
#include "save_peek.h"
#include "save_peek_oot.h"

#define PATH_LENGTH     (320)

static bool is_ocarina (const rom_info_t *info) {
    return info->game_code[1] == 'Z' && info->game_code[2] == 'L';  /* NZLE, NZLP, NZLJ */
}

static void note (const char *text) {
    game_info_tabs_row(NULL, text, STL_GRAY, 0, NULL);
}

/* Reads `size` bytes at `at`; false if the file is shorter. */
static bool read_at (FILE *f, long at, uint8_t *into, size_t size) {
    return fseek(f, at, SEEK_SET) == 0 && fread(into, 1, size, f) == size;
}

static void ocarina (FILE *f, bool pal) {
    uint8_t header[OOT_HEADER_SIZE];
    if (!read_at(f, 0, header, sizeof(header)) || !save_peek_oot_header_ok(header)) {
        debugf("Save peek: not an Ocarina of Time save (or not in N64 byte order)\n");
        note("No files saved yet");
        return;
    }
    uint8_t *bytes = malloc(OOT_FILE_BYTES);
    if (!bytes) {
        return;
    }
    int shown = 0;
    for (int i = 0; i < OOT_FILES; i++) {
        oot_file_t file;
        bool ok = read_at(f, save_peek_oot_file_offset(i, false), bytes, OOT_FILE_BYTES)
            && save_peek_oot_file(bytes, pal, &file);
        if (!ok) {  /* the game falls back to the file's backup the same way */
            ok = read_at(f, save_peek_oot_file_offset(i, true), bytes, OOT_FILE_BYTES)
                && save_peek_oot_file(bytes, pal, &file);
        }
        if (!ok) {
            continue;
        }
        char text[64];
        char who[16];
        if (file.name[0]) {
            snprintf(who, sizeof(who), "%s", file.name);
        } else {
            snprintf(who, sizeof(who), "File %d", i + 1);
        }
        snprintf(text, sizeof(text), "%s, %d heart%s, %d death%s", who,
            file.hearts, file.hearts == 1 ? "" : "s", file.deaths, file.deaths == 1 ? "" : "s");
        game_info_tabs_row(NULL, text, STL_DEFAULT, 0, NULL);
        /* Child Link gathers the stones, adult Link the medallions: show the one he's on. */
        if (file.medallions > 0 || file.stones == 3) {
            snprintf(text, sizeof(text), "Medallions %d/6, Skulltulas %d", file.medallions, file.skulltulas);
        } else {
            snprintf(text, sizeof(text), "Stones %d/3, Skulltulas %d", file.stones, file.skulltulas);
        }
        note(text);
        shown++;
    }
    free(bytes);
    if (shown == 0) {
        note("No files saved yet");
    }
}

void save_peek_fill (menu_t *menu) {
    const rom_info_t *info = &menu->load.rom_info;
    if (!is_ocarina(info)) {
        return;
    }
    char path[PATH_LENGTH];
    if (!save_backup_save_file(menu, path, sizeof(path))) {
        return;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        note("No files saved yet");
        return;
    }
    bool pal = info->game_code[3] != 'E' && info->game_code[3] != 'J';
    ocarina(f, pal);
    fclose(f);
}
