/**
 * @file settings_help.c
 * @brief The help texts of Settings' rows, in memory only while Settings is open.
 */

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>

#include "settings_help.h"

#ifndef HELP_PATH
#define HELP_PATH   "rom:/settings_help.bin"
#endif
#define HELP_MAGIC  "SS64HLP1"
#define HELP_MOST   (128 * 1024)

static char *data = NULL;       /* after the magic: name, 0, help, 0, name, 0 ... and one more 0 */
static bool tried = false;
static const char *next = NULL; /* where the last search stopped: rows are mostly asked for in order */

static void load (void) {
    tried = true;
    FILE *f = fopen(HELP_PATH, "rb");
    if (!f) {
        debugf("settings help: %s not found\n", HELP_PATH);
        return;
    }
    char magic[8];
    fseek(f, 0, SEEK_END);
    long size = ftell(f) - (long) sizeof(magic);
    fseek(f, 0, SEEK_SET);
    if (size > 0 && size <= HELP_MOST && fread(magic, sizeof(magic), 1, f) == 1 && memcmp(magic, HELP_MAGIC, sizeof(magic)) == 0) {
        data = malloc(size + 2);
        if (data && fread(data, size, 1, f) != 1) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    if (!data) {
        debugf("settings help: not read (%ld bytes)\n", size);
        return;
    }
    data[size] = '\0';          /* a file cut short still ends */
    data[size + 1] = '\0';
    next = data;
    debugf("settings help: %ld KB, while Settings is open\n", (size + 1023) / 1024);
}

const char *settings_help (const char *row_name) {
    if (!tried) {
        load();
    }
    if (!data) {
        return "";
    }
    /* From where the last search stopped to the end, then from the top to there. */
    const char *from = next;
    for (int pass = 0; pass < 2; pass++) {
        for (const char *name = pass ? data : from; *name && (!pass || name < from); ) {
            const char *help = name + strlen(name) + 1;
            const char *after = help + strlen(help) + 1;
            if (strcmp(name, row_name) == 0) {
                next = name;    /* the same row is asked for each frame it shows */
                return help;
            }
            name = after;
        }
    }
    return "";
}

void settings_help_forget (void) {
    free(data);
    data = NULL;
    next = NULL;
    tried = false;
}
