/**
 * @file hack_games.c
 * @brief Hacks that act as games of their own.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>

#include "dump_check.h"
#include "hack_games.h"

#define HACKS_PATH      "sd:/menu/hacks.txt"
#define NAMES_PATH      "sd:/menu/hacknames.txt"
#define MAX_HACKS       (64)
#define NAME_LENGTH     (96)

typedef struct {
    uint32_t size;
    uint32_t crc;           /* 0: match by name */
    char code[4];
    char name[NAME_LENGTH]; /* the file's name, without its folder */
    bool told;              /* the log says once that it was found by its name alone */
    char *shown;            /* its name from hacknames.txt, or NULL */
} hack_t;
static hack_t *hacks = NULL;     /* grown 8 at a time as hacks.txt is read: most cards have none */
static int room = 0;
static int count = 0;
static bool loaded = false;

static bool code_ok (const char *code) {
    for (int i = 0; i < 4; i++) {
        if (!isalnum((unsigned char) code[i])) {
            return false;
        }
    }
    return true;
}

/* hacknames.txt: "code name" per line, under its header; each name goes to the hacks with that code. */
static void load_names (void) {
    if (count == 0) {
        return;
    }
    FILE *f = fopen(NAMES_PATH, "r");
    if (!f) {
        return;
    }
    char line[160];
    int named = 0;
    if (fgets(line, sizeof(line), f) && strncmp(line, "hacknames 1", 11) == 0) {
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strlen(line) < 6 || line[4] != ' ' || !code_ok(line)) {
                continue;
            }
            for (int i = 0; i < count; i++) {
                if (!hacks[i].shown && strncasecmp(hacks[i].code, line, 4) == 0) {
                    hacks[i].shown = strdup(&line[5]);
                    named += hacks[i].shown ? 1 : 0;
                }
            }
        }
    }
    fclose(f);
    debugf("hack games: %d named\n", named);
}

static void load (void) {
    if (loaded) {
        return;
    }
    loaded = true;
    FILE *f = fopen(HACKS_PATH, "r");
    if (!f) {
        debugf("hack games: no %s\n", HACKS_PATH);
        return;
    }
    char line[160];
    bool header = false;
    while (count < MAX_HACKS && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!header) {
            header = (strncmp(line, "hacks 1", 7) == 0);
            if (!header) {
                debugf("hack games: %s doesn't start with \"hacks 1\"\n", HACKS_PATH);
                break;      /* not a file this menu knows */
            }
            continue;
        }
        if (line[0] == ';' || line[0] == '\0') {
            continue;
        }
        unsigned long size, crc;
        char code[5];
        int used = 0;
        if (sscanf(line, "%lu %lx %4s %n", &size, &crc, code, &used) == 3 && used > 0 && code_ok(code) && line[used]) {
            if (count == room) {
                hack_t *more = realloc(hacks, (room + 8) * sizeof(hack_t));
                if (!more) {
                    break;
                }
                hacks = more;
                room += 8;
            }
            hacks[count].size = (uint32_t) size;
            hacks[count].crc = (uint32_t) crc;
            memcpy(hacks[count].code, code, 4);
            snprintf(hacks[count].name, NAME_LENGTH, "%s", &line[used]);
            hacks[count].told = false;
            hacks[count].shown = NULL;
            count++;
        }
    }
    fclose(f);
    debugf("hack games: %d hacks with codes of their own\n", count);
    load_names();
}

bool hack_games_code (const char *path, int64_t size, char *code) {
    load();
    if (count == 0 || !path) {
        return false;
    }
    uint32_t crc = 0;
    bool known_crc = dump_check_crc(path, size, &crc);
    const char *slash = strrchr(path, '/');
    const char *name = slash ? slash + 1 : path;
    int by_name = -1;
    for (int i = 0; i < count; i++) {
        bool size_ok = (size <= 0) || (hacks[i].size == (uint32_t) size);
        bool same_name = (strcasecmp(hacks[i].name, name) == 0);
        bool match = (known_crc && hacks[i].crc != 0)
            ? (hacks[i].crc == crc && size_ok)
            : (size_ok && same_name);
        if (same_name && by_name < 0) {
            by_name = i;
        }
        if (match) {
            memcpy(code, hacks[i].code, 4);
            return true;
        }
    }
    /* The same name with other contents: the hack was updated since it was set up. */
    if (by_name >= 0 && !dump_check_known_good(path, size)
            && !(hacks[by_name].crc != 0 && dump_check_crc_elsewhere(path, hacks[by_name].crc))) {
        if (!hacks[by_name].told) {
            hacks[by_name].told = true;
            debugf("hack games: %s has changed since it was set up, still %.4s by its name\n", name, hacks[by_name].code);
        }
        memcpy(code, hacks[by_name].code, 4);
        return true;
    }
    return false;
}

const char *hack_games_name (const char *file) {
    load();
    if (count == 0 || !file) {
        return NULL;
    }
    const char *slash = strrchr(file, '/');
    const char *name = slash ? slash + 1 : file;
    for (int i = 0; i < count; i++) {
        if (hacks[i].shown && hacks[i].shown[0] && strcasecmp(hacks[i].name, name) == 0) {
            return hacks[i].shown;
        }
    }
    return NULL;
}
