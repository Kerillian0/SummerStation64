/* PC test for src/menu/manual_pak.c: sh tests/run.sh
 * Any manual in output/menu/manuals (made from scans, never committed) is
 * read too: every page's record must be right. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/menu/manual_pak.h"

static int failed = 0, checks = 0;

static void check (bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

static void put16 (uint8_t *p, unsigned v) { p[0] = (uint8_t) (v >> 8); p[1] = (uint8_t) v; }
static void put32 (uint8_t *p, uint32_t v) { put16(p, v >> 16); put16(p + 2, v & 0xFFFF); }

static void make_head (uint8_t *h, uint32_t pages) {
    memset(h, 0, 512);
    memcpy(h, "SS64MAN", 8);
    put32(h + 8, 1);
    put32(h + 12, pages);
    put32(h + 16, 32);
}

static void make_record (uint8_t *r) {
    memset(r, 0, 32);
    put32(r, 1024);
    put16(r + 4, 272); put16(r + 6, 392); put16(r + 8, 576); put16(r + 10, 840);
    put32(r + 12, 512);
    put32(r + 16, 512 + 107008);
    put32(r + 20, 512 + 107008 + 484352);
}

int main (int argc, char **argv) {
    uint8_t h[512], r[32];
    manual_page_t p;
    const uint32_t size = 1024 + 512 + 107008 + 484352;

    make_head(h, 1);
    check(manual_pak_pages(h, size) == 1, "a good head");
    h[0] = 'X';
    check(manual_pak_pages(h, size) == 0, "another kind of file");
    make_head(h, 1); put32(h + 8, 2);
    check(manual_pak_pages(h, size) == 0, "a later version");
    make_head(h, 0);
    check(manual_pak_pages(h, size) == 0, "no pages");
    make_head(h, 0xFFFFFFFF);
    check(manual_pak_pages(h, size) == 0, "far too many pages");
    make_head(h, 1);
    check(manual_pak_pages(h, 600) == 0, "a cut-off file");
    check(manual_pak_head_bytes(1) == 1024 && manual_pak_head_bytes(16) == 1024 && manual_pak_head_bytes(17) == 1536, "the records' size");

    static const char *names[][2] = {
        { " Super Mario\u2076\u2074 (USA | REVx)\r\n", "Super Mario 64" },
        { "The Legend of Zelda : Ocarina of Time\n", "The Legend of Zelda: Ocarina of Time" },
        { "Pok\u00e9mon Snap", "Pok\u00e9mon Snap" },
        { "Star Fox 64", "Star Fox 64" },
        { "", "" },
        { "  ", "" },
    };
    char name[50], tight[5];
    for (int i = 0; i < 6; i++) {
        manual_pak_name(names[i][0], name, sizeof(name));
        check(strcmp(name, names[i][1]) == 0, names[i][0]);
    }
    manual_pak_name("Pok\u00e9mon", tight, sizeof(tight));
    check(strcmp(tight, "Pok") == 0, "a name cut short in a letter");

    make_record(r);
    check(manual_pak_page(r, size, &p) && p.big_h == 840 && p.small_w == 272 && p.offset == 1024, "a good page");
    check(!manual_pak_page(r, size - 512, &p), "a page past the file's end");
    make_record(r); put32(r, 0xFFFFFE00);
    check(!manual_pak_page(r, size, &p), "a page far past the end");
    make_record(r); put16(r + 8, 580);
    check(!manual_pak_page(r, size, &p), "too wide");
    make_record(r); put16(r + 4, 270);
    check(!manual_pak_page(r, size, &p), "rows not of whole 8 bytes");
    make_record(r); put16(r + 10, 2000);
    check(!manual_pak_page(r, size, &p), "a picture bigger than its page");
    make_record(r); put32(r + 16, 600000);
    check(!manual_pak_page(r, size, &p), "a picture starting past its page");
    make_record(r); put16(r + 6, 0);
    check(!manual_pak_page(r, size, &p), "no rows");

    for (int pages = 1; pages <= 45; pages++) {
        int seen = 0;
        bool order = true;
        for (int s = 0; s < manual_spreads(pages); s++) {
            int left = manual_spread_left(s, pages), right = manual_spread_right(s, pages);
            if (left >= 0) { order &= (left == seen && manual_spread_of(left) == s); seen++; }
            if (right >= 0) { order &= (right == seen && manual_spread_of(right) == s); seen++; }
            order &= (left >= 0 || right >= 0);
        }
        check(order && seen == pages, "every page once, in order");
    }
    check(manual_spread_left(0, 10) == -1 && manual_spread_right(0, 10) == 0, "the cover alone on the right");

    DIR *dir = (argc > 1) ? opendir(argv[1]) : NULL;
    int read = 0;
    for (struct dirent *e; dir && (e = readdir(dir)); ) {
        if (!strstr(e->d_name, ".pak") || strstr(e->d_name, ".tmp")) continue;
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", argv[1], e->d_name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        uint32_t bytes = (uint32_t) ftell(f);
        rewind(f);
        bool ok = fread(h, 1, 512, f) == 512;
        int pages = ok ? manual_pak_pages(h, bytes) : 0;
        ok = pages > 0;
        for (int i = 0; ok && i < pages; i++) {
            ok = fread(r, 1, 32, f) == 32 && manual_pak_page(r, bytes, &p);
        }
        fclose(f);
        check(ok, e->d_name);
        read++;
    }
    if (dir) closedir(dir);
    printf("%d checks (%d manuals read), %d failed\n", checks, read, failed);
    return failed ? 1 : 0;
}
