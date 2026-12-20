/**
 * @file manual_pak.c
 * @brief The head of a manual file (see manual_pak.h).
 */

#include <string.h>

#include "manual_pak.h"

#define VERSION (1)

static uint32_t get32 (const uint8_t *p) {
    return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | p[3];
}

static uint16_t get16 (const uint8_t *p) {
    return (uint16_t) ((p[0] << 8) | p[1]);
}

void manual_pak_name (const char *raw, char *out, int size) {
    int n = 0;
    while (*raw == ' ') {
        raw++;
    }
    for (const unsigned char *c = (const unsigned char *) raw; *c && *c != '(' && *c != '\r' && *c != '\n' && n < size - 1; c++) {
        int digit = -1;
        if (c[0] == 0xE2 && c[1] == 0x81 && (c[2] == 0xB0 || (c[2] >= 0xB4 && c[2] <= 0xB9))) {     /* a raised 0, 4..9 */
            digit = c[2] - 0xB0;
            c += 2;
        }
        if (digit >= 0) {
            if (n > 0 && n < size - 2 && out[n - 1] != ' ' && !(out[n - 1] >= '0' && out[n - 1] <= '9')) {
                out[n++] = ' ';
            }
            out[n++] = (char) ('0' + digit);
        } else {
            if (*c == ':' && n > 0 && out[n - 1] == ' ') {
                n--;
            }
            out[n++] = (char) *c;
        }
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    if (*raw && n == size - 1) {        /* cut short: not in the middle of a letter */
        while (n > 0 && ((unsigned char) out[n - 1] & 0xC0) == 0x80) {
            n--;
        }
        if (n > 0 && (unsigned char) out[n - 1] >= 0xC0) {
            n--;
        }
    }
    out[n] = '\0';
}

uint32_t manual_pak_head_bytes (int pages) {
    uint32_t bytes = MANUAL_PAK_HEADER + (uint32_t) pages * MANUAL_PAK_RECORD;
    return (bytes + 511) & ~511UL;
}

int manual_pak_pages (const uint8_t *head, uint32_t file_bytes) {
    if (file_bytes < MANUAL_PAK_HEADER * 2 || memcmp(head, "SS64MAN", 8) != 0) {
        return 0;
    }
    uint32_t pages = get32(head + 12);
    if (get32(head + 8) != VERSION || get32(head + 16) != MANUAL_PAK_RECORD
            || pages == 0 || pages > MANUAL_PAK_PAGES_MOST || manual_pak_head_bytes((int) pages) > file_bytes) {
        return 0;
    }
    return (int) pages;
}

static bool picture_ok (int w, int h, int w_most, uint32_t at, uint32_t end) {
    return w >= 8 && w <= w_most && (w % 8) == 0 && h >= 1
        && at >= MANUAL_PAK_PALETTE && (at % 16) == 0 && at <= end && (uint32_t) w * (uint32_t) h <= end - at;
}

bool manual_pak_page (const uint8_t *r, uint32_t file_bytes, manual_page_t *out) {
    manual_page_t p = {
        .offset = get32(r),
        .small_w = get16(r + 4), .small_h = get16(r + 6),
        .big_w = get16(r + 8), .big_h = get16(r + 10),
        .small_at = get32(r + 12), .big_at = get32(r + 16),
        .size = get32(r + 20),
    };
    if ((p.offset % 512) != 0 || (p.size % 512) != 0 || p.size > MANUAL_PAGE_MOST
            || p.offset > file_bytes || p.size > file_bytes - p.offset
            || p.big_at > p.size || (p.big_at % 512) != 0 || p.small_h > MANUAL_SMALL_H_MOST
            || !picture_ok(p.small_w, p.small_h, MANUAL_SMALL_W_MOST, p.small_at, p.big_at)
            || !picture_ok(p.big_w, p.big_h, MANUAL_BIG_W_MOST, p.big_at, p.size)) {
        return false;
    }
    *out = p;
    return true;
}

int manual_spread_of (int page) {
    return (page + 1) / 2;
}

int manual_spreads (int pages) {
    return (pages > 0) ? manual_spread_of(pages - 1) + 1 : 0;
}

int manual_spread_left (int spread, int pages) {
    int page = spread * 2 - 1;
    return (page >= 0 && page < pages) ? page : -1;
}

int manual_spread_right (int spread, int pages) {
    int page = spread * 2;
    return (page >= 0 && page < pages) ? page : -1;
}
