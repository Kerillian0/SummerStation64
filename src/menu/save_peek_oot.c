/**
 * @file save_peek_oot.c
 * @brief Reads Ocarina of Time's save files (see save_peek_oot.h for the source).
 */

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
    out->medallions = bits_set(quest & MEDALLION_BITS);
    out->stones = bits_set(quest & STONE_BITS);
    int tokens = (int16_t) read16(bytes + AT_GS_TOKENS);
    out->skulltulas = (tokens > 0) ? tokens : 0;
    return true;
}
