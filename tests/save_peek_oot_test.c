/* PC test for src/menu/save_peek_oot.c: sh tests/run.sh
 * Any .sav in tests/local-saves/ (the owner's own, never committed) is read
 * too, and its files printed. */
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include "../src/menu/save_peek_oot.h"

static int failed = 0, checks = 0;

static void check (bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

static uint8_t chip[OOT_SAVE_SIZE];

static void put16 (uint8_t *p, unsigned int v) { p[0] = (uint8_t) (v >> 8); p[1] = (uint8_t) v; }
static void put32 (uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v & 0xFFFF); }

/* A file as the game writes it, with its check number. */
static void make_file (uint8_t *f, const uint8_t name[8]) {
    memset(f, 0, OOT_FILE_BYTES);
    memcpy(f + 0x1C, "ZELDAZ", 6);
    put16(f + 0x22, 3);                 /* deaths */
    memcpy(f + 0x24, name, 8);
    put16(f + 0x2E, 14 * 16);           /* 14 hearts */
    put32(f + 0xA4, 0x0000000FUL | 0x001C0000UL | 0x00003FC0UL); /* 4 medallions, 3 stones, songs */
    put16(f + 0xD0, 52);                /* Gold Skulltulas */
    f[0x500] = 0x77;                    /* something else in the file */
    unsigned int sum = 0;
    for (int at = 0; at < OOT_FILE_BYTES; at += 2) {
        sum += ((unsigned int) f[at] << 8) | f[at + 1];
    }
    put16(f + 0x1352, sum & 0xFFFF);
}

static void read_card_saves (void) {
    DIR *dir = opendir("tests/local-saves");
    if (!dir) {
        return;
    }
    struct dirent *e;
    while ((e = readdir(dir))) {
        size_t n = strlen(e->d_name);
        if (n < 4 || strcmp(e->d_name + n - 4, ".sav") != 0) continue;
        char path[512];
        snprintf(path, sizeof(path), "tests/local-saves/%s", e->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        size_t got = fread(chip, 1, sizeof(chip), f);
        fclose(f);
        printf("  %s: %zu bytes, header %s\n", e->d_name, got,
            (got >= OOT_HEADER_SIZE && save_peek_oot_header_ok(chip)) ? "ok" : "not Ocarina of Time");
        if (got < OOT_SAVE_SIZE || !save_peek_oot_header_ok(chip)) continue;
        bool pal = strstr(e->d_name, "(E)") || strstr(e->d_name, "Europe") || strstr(e->d_name, "PAL");
        for (int i = 0; i < OOT_FILES; i++) {
            oot_file_t o;
            bool main_ok = save_peek_oot_file(chip + save_peek_oot_file_offset(i, false), pal, &o);
            bool ok = main_ok || save_peek_oot_file(chip + save_peek_oot_file_offset(i, true), pal, &o);
            if (!ok) {
                printf("    File %d: empty\n", i + 1);
                continue;
            }
            printf("    File %d%s: \"%s\" %d hearts, %d deaths, medallions %d/6, stones %d/3, Skulltulas %d\n",
                i + 1, main_ok ? "" : " (backup)", o.name, o.hearts, o.deaths, o.medallions, o.stones, o.skulltulas);
        }
    }
    closedir(dir);
}

int main (void) {
    check(save_peek_oot_file_offset(0, false) == 0x20, "file 1 at 0x20");
    check(save_peek_oot_file_offset(1, false) == 0x1470, "file 2 at 0x1470");
    check(save_peek_oot_file_offset(2, false) == 0x28C0, "file 3 at 0x28C0");
    check(save_peek_oot_file_offset(0, true) == 0x3D10, "backup 1 at 0x3D10");
    check(save_peek_oot_file_offset(2, true) + OOT_FILE_BYTES <= OOT_SAVE_SIZE, "backup 3 fits the chip");

    uint8_t header[16] = { 0, 0, 1, 0x98, 0x09, 0x10, 0x21, 'Z', 'E', 'L', 'D', 'A' };
    check(save_peek_oot_header_ok(header), "header mark");
    header[7] = 'z';
    check(!save_peek_oot_header_ok(header), "header mark wrong");

    /* NTSC "Link" + spaces (FILENAME_UPPERCASE('A') = 0xAB, lowercase from 0xC5, space 0xDF). */
    static const uint8_t ntsc_link[8] = { 0xAB + 'L' - 'A', 0xC5 + 'i' - 'a', 0xC5 + 'n' - 'a', 0xC5 + 'k' - 'a', 0xDF, 0xDF, 0xDF, 0xDF };
    static uint8_t f[OOT_FILE_BYTES];
    make_file(f, ntsc_link);
    oot_file_t o;
    check(save_peek_oot_file(f, false, &o), "NTSC file reads");
    check(strcmp(o.name, "Link") == 0, "NTSC name, spaces cut");
    check(o.hearts == 14, "hearts");
    check(o.deaths == 3, "deaths");
    check(o.medallions == 4, "medallions (songs not counted)");
    check(o.stones == 3, "stones");
    check(o.skulltulas == 52, "Skulltulas");

    /* PAL "ZE-1." (uppercase from 0x0A, space 0x3E, dash 0x3F, period 0x40). */
    static const uint8_t pal_name[8] = { 0x0A + 'Z' - 'A', 0x0A + 'E' - 'A', 0x3F, 1, 0x40, 0x3E, 0x3E, 0x3E };
    make_file(f, pal_name);
    check(save_peek_oot_file(f, true, &o) && strcmp(o.name, "ZE-1.") == 0, "PAL name");

    /* A kana name isn't shown, the file still is. */
    static const uint8_t kana[8] = { 0x81, 0x87, 0x61, 0xDF, 0xDF, 0xDF, 0xDF, 0xDF };
    make_file(f, kana);
    check(save_peek_oot_file(f, false, &o) && o.name[0] == '\0', "kana name left out");

    /* A wrong check number or an unused file is refused. */
    make_file(f, ntsc_link);
    f[0x600] ^= 1;
    check(!save_peek_oot_file(f, false, &o), "wrong check number");
    memset(f, 0, sizeof(f));
    check(!save_peek_oot_file(f, false, &o), "empty file");

    read_card_saves();
    printf("%d of %d checks passed\n", checks - failed, checks);
    return failed ? 1 : 0;
}
