/**
 * @file cheat_lists.c
 * @brief The cheats that come with the menu (see cheat_lists.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>
#include <miniz_tinfl.h>

#include "cheat_lists.h"

#define LISTS_PATH  "rom:/cheats.bin"

typedef struct {
    char code[4];
    uint8_t version, cheats;
    uint16_t packed, plain, unused;
    uint32_t at;
} record_t;
_Static_assert(sizeof(record_t) == 16, "cheats.bin's records are 16 bytes");

static record_t found;

static int order (const record_t *r, const char code[4], uint8_t version) {
    int c = memcmp(r->code, code, 4);
    return c ? c : (int) r->version - (int) version;
}

int cheat_lists_find (const char game_code[4], uint8_t version) {
    found.cheats = 0;
    FILE *f = fopen(LISTS_PATH, "rb");
    if (!f) {
        return 0;
    }
    struct { char magic[8]; uint32_t count; } head;
    if (fread(&head, sizeof(head), 1, f) == 1 && memcmp(head.magic, "SS64CHT1", 8) == 0) {
        int low = 0, high = (int) head.count - 1;
        while (low <= high) {
            int middle = (low + high) / 2;
            record_t r;
            if (fseek(f, sizeof(head) + middle * sizeof(r), SEEK_SET) != 0 || fread(&r, sizeof(r), 1, f) != 1) {
                break;
            }
            int o = order(&r, game_code, version);
            if (o == 0) {
                found = r;
                break;
            }
            if (o < 0) low = middle + 1; else high = middle - 1;
        }
    }
    fclose(f);
    return found.cheats;
}

char *cheat_lists_load (void) {
    if (!found.cheats) {
        return NULL;
    }
    char *packed = malloc(found.packed), *text = malloc(found.plain + 1);
    FILE *f = fopen(LISTS_PATH, "rb");
    bool ok = packed && text && f && fseek(f, found.at, SEEK_SET) == 0 && fread(packed, 1, found.packed, f) == found.packed;
    if (f) {
        fclose(f);
    }
    ok = ok && tinfl_decompress_mem_to_mem(text, found.plain, packed, found.packed, TINFL_FLAG_PARSE_ZLIB_HEADER) == found.plain;
    free(packed);
    if (!ok) {
        debugf("cheats: the menu's list can't be read\n");
        free(text);
        return NULL;
    }
    text[found.plain] = '\0';
    return text;
}
