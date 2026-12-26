/**
 * @file dump_check.c
 * @brief Whether a game file is a known good dump.
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#include "dump_check.h"
#include "grow_table.h"
#include "key_table.h"
#include "menu_features.h"
#include "rom_hacks.h"
#include "safe_file.h"

#define VERIFIED_PATH   "sd:/menu/verified.txt"
#define VERIFIED_TMP_PATH "sd:/menu/verified.tmp"
#define VERIFIED_HEADER "verified 1"
#define MAX_FILES       (4096)      /* 16 bytes each and 4 to 8 to find it by, for as many as the file has */
#define GROW_FILES      (64)

/* Allocated only when the card has a verified.txt (most don't). */
typedef struct {
    uint32_t key;       /* made from the file's full path; first, for key_table.h */
    uint32_t size;
    uint32_t crc;       /* the file's CRC-32, for hacks.txt (hack_games.c) */
    char result;        /* 'V', 'M' or 'U', as Card Prep wrote them */
} checked_t;
static checked_t *files = NULL;
static int files_room = 0;
static key_table_t rows = { 0 };
static int count = 0;
static bool loaded = false;

/* The same sum as the menu's game list and Card Prep use for a path. */
static uint32_t path_key (const char *path) {
    uint32_t h = 2166136261u;
    for (const unsigned char *c = (const unsigned char *) path; *c; c++) {
        h = (h ^ *c) * 16777619u;
    }
    return h ? h : 1;
}

static void load (void) {
    if (loaded) {
        return;
    }
    loaded = true;
    FILE *f = fopen(VERIFIED_PATH, "r");
    if (!f) {
        debugf("dump check: no verified.txt, nothing marked\n");
        return;
    }
    char line[256];
    if (fgets(line, sizeof(line), f) && strncmp(line, VERIFIED_HEADER, strlen(VERIFIED_HEADER)) == 0) {
        while (count < MAX_FILES && fgets(line, sizeof(line), f)) {
            unsigned long key, size, crc;
            char result;
            if (sscanf(line, "%lx %lu %lx %c", &key, &size, &crc, &result) == 4 && (result == 'V' || result == 'M' || result == 'U')) {
                if (!grow_table(&files, &files_room, count, GROW_FILES, MAX_FILES, sizeof(checked_t))) {
                    debugf("dump check: no memory for all of verified.txt\n");
                    break;
                }
                files[count] = (checked_t) { .key = (uint32_t) key, .size = (uint32_t) size, .crc = (uint32_t) crc, .result = result };
                count++;
            }
        }
    }
    fclose(f);
    key_table_build(&rows, files, sizeof(checked_t), count);
    debugf("dump check: %d files from verified.txt\n", count);
}

/* This file's row, NULL if it wasn't checked (or was replaced since). Recent and Favorites don't know sizes (0). */
static checked_t *find (const char *path, int64_t size) {
    load();
    int step = 0, row;
    uint32_t key = count ? path_key(path) : 0;
    while ((row = key_table_find(&rows, files, sizeof(checked_t), count, key, &step)) >= 0) {
        if (size <= 0 || files[row].size == (uint32_t) size) {
            return &files[row];
        }
    }
    return NULL;
}

bool dump_check_crc (const char *path, int64_t size, uint32_t *crc) {
    checked_t *file = path ? find(path, size) : NULL;
    if (!file) {
        return false;
    }
    *crc = file->crc;
    return true;
}

bool dump_check_known_good (const char *path, int64_t size) {
    checked_t *file = find(path, size);
    return file && file->result == 'V';
}

bool dump_check_crc_elsewhere (const char *path, uint32_t crc) {
    load();
    uint32_t key = path_key(path);
    for (int i = 0; i < count; i++) {
        if (files[i].crc == crc && files[i].key != key) {
            return true;
        }
    }
    return false;
}

/* Does the file name (any case) hold this? */
static bool name_has (const char *name, const char *part) {
    size_t n = strlen(part);
    for (const char *c = name; *c; c++) {
        if (strncasecmp(c, part, n) == 0) {
            return true;
        }
    }
    return false;
}

dump_state_t dump_check (const char *path, int64_t size, bool hack) {
    if (!path || !features_enabled(FEATURE_DUMP_MARKS)) {
        return DUMP_NONE;
    }
    checked_t *file = find(path, size);
    char result = file ? file->result : 0;
    if (result == 'V') {
        return DUMP_VERIFIED;
    }
    if (result != 'M' && result != 'U') {
        return DUMP_NONE;           /* not checked by Card Prep (or replaced since) */
    }

    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    if (name_has(name, "[b")) {
        return DUMP_BAD;            /* the dumper's own "bad dump" tag */
    }
    if (result == 'U') {
        return DUMP_NONE;           /* homebrew, prototypes: No-Intro can't say */
    }
    /* Changed on purpose, so a difference is expected: fixed [f], trainer
       or translation [t] / [T+Eng], hack [h], pirate [p], or said in words. */
    if (hack || rom_hacks_name_says(name) || name_has(name, "[f") || name_has(name, "[t") ||
        name_has(name, "[h") || name_has(name, "[p") || name_has(name, "patched") || name_has(name, "translat")) {
        return DUMP_NONE;
    }
    return DUMP_UNVERIFIED;
}

const char *dump_check_label (dump_state_t state) {
    switch (state) {
        case DUMP_VERIFIED: return "Verified";
        case DUMP_UNVERIFIED: return "Not verified";
        case DUMP_BAD: return "Bad dump";
        default: return NULL;
    }
}

/* verified.txt is Card Prep's, but its lines are keyed by the file's path:
   a renamed file keeps its mark by having its key changed in place. */
void dump_check_rename (const char *old_path, const char *new_path, uint32_t size) {
    uint32_t from = path_key(old_path), to = path_key(new_path);
    checked_t *file = find(old_path, size);
    if (!file) {
        return;
    }
    FILE *in = fopen(VERIFIED_PATH, "r");
    FILE *out = in ? fopen(VERIFIED_TMP_PATH, "w") : NULL;
    if (!out) {
        if (in) fclose(in);
        return;
    }
    char line[512];
    while (fgets(line, sizeof(line), in)) {
        unsigned long key, line_size;
        if (sscanf(line, "%lx %lu", &key, &line_size) == 2 && (uint32_t) key == from && (uint32_t) line_size == size) {
            fprintf(out, "%08lx%s", (unsigned long) to, line + 8);
        } else {
            fputs(line, out);
        }
    }
    fclose(in);
    if (fclose(out) == 0 && safe_file_replace(VERIFIED_TMP_PATH, VERIFIED_PATH)) {
        file->key = to;
        key_table_build(&rows, files, sizeof(checked_t), count);
    }
}
