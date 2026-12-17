/* PC test for src/menu/save_peek_oot.c: sh tests/run.sh
 * Any .sav in tests/local-saves/ (the owner's own, never committed) is read
 * too, and its files printed. */
#include <dirent.h>
#include <stdlib.h>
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

/* ---- The icons from a ROM ---- */

typedef struct { const uint8_t *bytes; uint32_t size; } rom_t;

static uint32_t rom_read (void *context, uint32_t at, uint8_t *into, uint32_t size) {
    rom_t *rom = context;
    if (at >= rom->size) return 0;
    if (size > rom->size - at) size = rom->size - at;
    memcpy(into, rom->bytes + at, size);
    return size;
}

static uint8_t fake[0x40000];
static uint8_t icons[OOT_ICONS_BYTES];
static uint8_t plain[0xB400];

static void put_entry (uint8_t *at, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    put32(at, a); put32(at + 4, b); put32(at + 8, c); put32(at + 12, d);
}

/* Yaz0 that the game would unpack: literal bytes, with a run copied back now and then
   (both the 2-byte and the 3-byte form). Returns its length. */
static uint32_t pack (const uint8_t *in, uint32_t size, uint8_t *out) {
    memcpy(out, "Yaz0", 4);
    put32(out + 4, size);
    memset(out + 8, 0, 8);
    uint32_t o = 16, i = 0;
    while (i < size) {
        uint32_t flag_at = o++;
        uint8_t flags = 0;
        for (int bit = 0; bit < 8 && i < size; bit++) {
            /* a copy of the 4 bytes 4 back (2-byte form) or 0x40 bytes 0x900 back (3-byte form) */
            if (i >= 0x900 && i + 0x40 <= size && memcmp(in + i, in + i - 0x900, 0x40) == 0) {
                uint32_t back = 0x900 - 1;
                out[o++] = (uint8_t) (back >> 8);
                out[o++] = (uint8_t) back;
                out[o++] = (uint8_t) (0x40 - 0x12);
                i += 0x40;
            } else if (i >= 4 && i + 4 <= size && memcmp(in + i, in + i - 4, 4) == 0) {
                uint32_t back = 4 - 1;
                out[o++] = (uint8_t) (((4 - 2) << 4) | (back >> 8));
                out[o++] = (uint8_t) back;
                i += 4;
            } else {
                flags |= (uint8_t) (0x80 >> bit);
                out[o++] = in[i++];
            }
        }
        out[flag_at] = flags;
    }
    return o - 16 + 16;
}

static void fake_rom (bool packed, uint32_t table_at, int icons_index) {
    memset(fake, 0, sizeof(fake));
    put_entry(fake + table_at, 0, 0x1060, 0, 0);
    put_entry(fake + table_at + 16, 0x1060, 0x7430, 0x1060, 0);
    for (int i = 2; i < icons_index; i++) {
        put_entry(fake + table_at + i * 16, 0x10000 * i, 0x10000 * i + 0x2000, 0, 0);
    }
    uint32_t rom_at = 0x20000;
    if (packed) {
        uint32_t length = pack(plain, sizeof(plain), fake + rom_at);
        put_entry(fake + table_at + icons_index * 16, 0x100000, 0x100000 + 0xB400, rom_at, rom_at + length);
    } else {
        memcpy(fake + rom_at, plain, sizeof(plain));
        put_entry(fake + table_at + icons_index * 16, 0x100000, 0x100000 + 0xB400, rom_at, 0);
    }
}

static void write_ppm (const char *path) {
    /* the 13 icons side by side over grey, for looking at */
    FILE *f = fopen(path, "wb");
    if (!f) return;
    int count = OOT_ICONS_BYTES / OOT_ICON_BYTES;
    fprintf(f, "P6 %d %d 255\n", OOT_ICON_SIZE * count, OOT_ICON_SIZE);
    for (int y = 0; y < OOT_ICON_SIZE; y++) {
        for (int n = 0; n < count; n++) {
            for (int x = 0; x < OOT_ICON_SIZE; x++) {
                const uint8_t *px = icons + n * OOT_ICON_BYTES + (y * OOT_ICON_SIZE + x) * 4;
                for (int c = 0; c < 3; c++) fputc((px[c] * px[3] + 0x60 * (255 - px[3])) / 255, f);
            }
        }
    }
    fclose(f);
}

static void rom_icons_tests (void) {
    for (uint32_t i = 0; i < sizeof(plain); i++) {
        plain[i] = (uint8_t) ((i % 0x900) * 7 + (i / 0x900 == 3 ? 0 : i / 0x900));   /* icons that repeat */
    }
    rom_t rom = { fake, sizeof(fake) };
    fake_rom(false, 0x7430, 9);
    check(save_peek_oot_icons(rom_read, &rom, icons) && memcmp(icons, plain, OOT_ICONS_BYTES) == 0, "unpacked icon file (NTSC 1.0 table)");
    fake_rom(true, 0x7960, 9);
    check(save_peek_oot_icons(rom_read, &rom, icons) && memcmp(icons, plain, OOT_ICONS_BYTES) == 0, "Yaz0 icon file (NTSC 1.2 table)");
    fake_rom(true, 0x7950, 8);
    check(save_peek_oot_icons(rom_read, &rom, icons) && memcmp(icons, plain, OOT_ICONS_BYTES) == 0, "Yaz0 icon file (PAL table, file 8)");
    fake_rom(true, 0x7430, 9);
    fake[0x20000] = 'X';
    check(!save_peek_oot_icons(rom_read, &rom, icons), "not Yaz0: refused");
    memset(fake, 0, sizeof(fake));
    check(!save_peek_oot_icons(rom_read, &rom, icons), "no table: refused");
}

/* The owner's own ROM in tests/local-saves/, if there: big-endian (.z64) only. */
static void read_card_rom (void) {
    DIR *dir = opendir("tests/local-saves");
    if (!dir) return;
    struct dirent *e;
    while ((e = readdir(dir))) {
        size_t n = strlen(e->d_name);
        if (n < 4 || strcmp(e->d_name + n - 4, ".z64") != 0) continue;
        char path[512];
        snprintf(path, sizeof(path), "tests/local-saves/%s", e->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        static uint8_t *bytes;
        bytes = malloc((size_t) size);
        if (bytes && fread(bytes, 1, (size_t) size, f) == (size_t) size) {
            rom_t rom = { bytes, (uint32_t) size };
            bool ok = save_peek_oot_icons(rom_read, &rom, icons);
            printf("  %s: icons %s\n", e->d_name, ok ? "read" : "NOT found");
            const char *dump = getenv("OOT_ICONS_PPM");
            if (ok && dump) write_ppm(dump);
        }
        free(bytes);
        fclose(f);
    }
    closedir(dir);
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

    rom_icons_tests();
    read_card_saves();
    read_card_rom();
    printf("%d of %d checks passed\n", checks - failed, checks);
    return failed ? 1 : 0;
}
