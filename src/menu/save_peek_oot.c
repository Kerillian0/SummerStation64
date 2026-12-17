/**
 * @file save_peek_oot.c
 * @brief Reads Ocarina of Time's save files (see save_peek_oot.h for the source).
 */

#include <stdlib.h>
#include <string.h>

#include "save_peek_oot.h"

#define SLOT_SIZE       (0x1450)    /* sizeof(SaveContext) + 0x28 */
#define FIRST_SLOT      (OOT_HEADER_SIZE + 0x10)

/* Places inside a file (SaveContext offsets in include/save.h). */
#define AT_NEWF         (0x1C)      /* "ZELDAZ" once the file is in use */
#define AT_DEATHS       (0x22)
#define AT_NAME         (0x24)      /* 8 letters */
#define AT_HEALTH_MAX   (0x2E)      /* 16 for each heart */
#define AT_QUEST_ITEMS  (0xA4)      /* inventory.questItems */
#define AT_GS_TOKENS    (0xD0)      /* inventory.gsTokens */
#define AT_CHECKSUM     (0x1352)

/* questItems bits (QuestItem in include/item.h): medallions 0-5, stones 18-20. */
#define MEDALLION_BITS  (0x0000003FUL)
#define STONE_BITS      (0x001C0000UL)

static unsigned int read16 (const uint8_t *p) {
    return ((unsigned int) p[0] << 8) | p[1];
}

static uint32_t read32 (const uint8_t *p) {
    return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | p[3];
}

static int bits_set (uint32_t value) {
    int count = 0;
    for (; value; value &= value - 1) {
        count++;
    }
    return count;
}

uint32_t save_peek_oot_file_offset (int file, bool backup) {
    return FIRST_SLOT + (uint32_t) (file + (backup ? OOT_FILES : 0)) * SLOT_SIZE;
}

bool save_peek_oot_header_ok (const uint8_t *header) {
    static const uint8_t mark[] = { 0x98, 0x09, 0x10, 0x21, 'Z', 'E', 'L', 'D', 'A' };
    return memcmp(header + 3, mark, sizeof(mark)) == 0;
}

/* One name letter (FILENAME_* in include/message.h); 0 if it can't be shown. */
static char letter (uint8_t c, bool pal) {
    if (c <= 9) {
        return (char) ('0' + c);
    }
    if (pal) {
        if (c >= 0x0A && c <= 0x23) return (char) ('A' + c - 0x0A);
        if (c >= 0x24 && c <= 0x3D) return (char) ('a' + c - 0x24);
        if (c == 0x3E) return ' ';
        if (c == 0x3F) return '-';
        if (c == 0x40) return '.';
        return 0;
    }
    if (c >= 0xAB && c <= 0xC4) return (char) ('A' + c - 0xAB);
    if (c >= 0xC5 && c <= 0xDE) return (char) ('a' + c - 0xC5);
    switch (c) {
        case 0xDF: return ' ';
        case 0xE1: return '?';
        case 0xE2: return '!';
        case 0xE3: return ':';
        case 0xE4: return '-';
        case 0xE5: return '(';
        case 0xE6: return ')';
        case 0xE9: return ',';
        case 0xEA: return '.';
        case 0xEB: return '/';
        default: return 0;  /* kana (0x0A-0xAA), marks */
    }
}

bool save_peek_oot_file (const uint8_t *bytes, bool pal, oot_file_t *out) {
    if (memcmp(bytes + AT_NEWF, "ZELDAZ", 6) != 0) {
        return false;
    }
    unsigned int sum = 0;
    for (int at = 0; at < OOT_FILE_BYTES; at += 2) {
        if (at != AT_CHECKSUM) {
            sum += read16(bytes + at);
        }
    }
    if ((sum & 0xFFFF) != read16(bytes + AT_CHECKSUM)) {
        return false;
    }

    memset(out, 0, sizeof(*out));
    int length = 0;
    bool shown = true;
    for (int i = 0; i < 8; i++) {
        char c = letter(bytes[AT_NAME + i], pal);
        if (!c) {
            shown = false;
            break;
        }
        out->name[length++] = c;
    }
    while (length > 0 && out->name[length - 1] == ' ') {
        length--;
    }
    out->name[shown ? length : 0] = '\0';

    int health = (int16_t) read16(bytes + AT_HEALTH_MAX);
    out->hearts = (health > 0) ? health / 16 : 0;
    out->deaths = (int) read16(bytes + AT_DEATHS);
    uint32_t quest = read32(bytes + AT_QUEST_ITEMS);
    out->quest = quest;
    out->medallions = bits_set(quest & MEDALLION_BITS);
    out->stones = bits_set(quest & STONE_BITS);
    int tokens = (int16_t) read16(bytes + AT_GS_TOKENS);
    out->skulltulas = (tokens > 0) ? tokens : 0;
    return true;
}

/* ---- The icons, from the player's ROM ---- */

#define ICONS_FILE_SIZE (0xB400)    /* icon_item_24_static unpacked */
#define SCAN_FROM       (0x1000)
#define SCAN_TO         (0x20000)
#define SCAN_STEP       (0x1000)
#define FIRST_FILES     (24)        /* icon_item_24_static is file 9 (8 in PAL copies) */
#define CHUNK           (1024)

/* The table starts with the first two files: makerom at 0-0x1060, boot from 0x1060. */
static bool table_start (const uint8_t *p) {
    static const uint8_t start[20] = { 0, 0, 0, 0, 0, 0, 0x10, 0x60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10, 0x60 };
    return memcmp(p, start, sizeof(start)) == 0;
}

/* Memory borrowed only while reading (none kept on the console). */
static uint32_t find_table (oot_rom_read_t read, void *context) {
    uint8_t *block = malloc(SCAN_STEP + 32);
    uint32_t found = 0;
    for (uint32_t at = SCAN_FROM; block && !found && at < SCAN_TO; at += SCAN_STEP) {
        uint32_t got = read(context, at, block, SCAN_STEP + 32);
        for (uint32_t i = 0; i + 20 <= got; i += 16) {
            if (table_start(block + i)) {
                found = at + i;
                break;
            }
        }
    }
    free(block);
    return found;
}

typedef struct {
    oot_rom_read_t read;
    void *context;
    uint32_t next, end;     /* the packed bytes still to read */
    uint8_t buffer[CHUNK];
    uint32_t have, used;
    bool short_read;
} packed_t;

static int next_byte (packed_t *p) {
    if (p->used == p->have) {
        if (p->next >= p->end) {
            p->short_read = true;
            return 0;
        }
        uint32_t want = p->end - p->next;
        if (want > CHUNK) want = CHUNK;
        want = (want + 3) & ~3u;
        if (want > CHUNK) want = CHUNK;
        p->have = p->read(p->context, p->next, p->buffer, want);
        p->next += want;
        p->used = 0;
        if (p->have == 0) {
            p->short_read = true;
            return 0;
        }
    }
    return p->buffer[p->used++];
}

/* Yaz0, as src/boot/yaz0.c unpacks it, stopped once `size` bytes are out. */
static bool unpack (packed_t *p, uint8_t *out, uint32_t size) {
    uint8_t magic[4];
    for (int i = 0; i < 4; i++) magic[i] = (uint8_t) next_byte(p);
    uint32_t total = 0;
    for (int i = 0; i < 4; i++) total = (total << 8) | (uint32_t) next_byte(p);
    for (int i = 0; i < 8; i++) next_byte(p);
    if (memcmp(magic, "Yaz0", 4) != 0 || total < size) {
        return false;
    }
    uint32_t done = 0;
    while (done < size && !p->short_read) {
        int flags = next_byte(p);
        for (int bit = 0; bit < 8 && done < size; bit++, flags <<= 1) {
            if (flags & 0x80) {
                out[done++] = (uint8_t) next_byte(p);
                continue;
            }
            int a = next_byte(p), b = next_byte(p);
            uint32_t back = (uint32_t) (((a & 0xF) << 8) | b) + 1;
            uint32_t count = (a >> 4) ? (uint32_t) (a >> 4) + 2 : (uint32_t) next_byte(p) + 0x12;
            if (back > done) {
                return false;
            }
            for (; count > 0 && done < size; count--, done++) {
                out[done] = out[done - back];
            }
        }
    }
    return done == size && !p->short_read;
}

bool save_peek_oot_icons (oot_rom_read_t read, void *context, uint8_t *out) {
    uint32_t table = find_table(read, context);
    if (!table) {
        return false;
    }
    uint8_t entry[16];
    for (int i = 3; i < FIRST_FILES; i++) {
        if (read(context, table + (uint32_t) i * 16, entry, 16) != 16) {
            return false;
        }
        uint32_t start = read32(entry), end = read32(entry + 4);
        uint32_t rom_start = read32(entry + 8), rom_end = read32(entry + 12);
        if (end == 0) {
            return false;   /* the table's end */
        }
        if (end - start != ICONS_FILE_SIZE || rom_start == 0xFFFFFFFFUL) {
            continue;
        }
        if (rom_end == 0) {     /* not packed */
            return read(context, rom_start, out, OOT_ICONS_BYTES) == OOT_ICONS_BYTES;
        }
        packed_t *packed = calloc(1, sizeof(packed_t));
        if (!packed) {
            return false;
        }
        packed->read = read;
        packed->context = context;
        packed->next = rom_start;
        packed->end = rom_end;
        bool ok = unpack(packed, out, OOT_ICONS_BYTES);
        free(packed);
        return ok;
    }
    return false;
}
