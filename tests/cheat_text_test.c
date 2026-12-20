/* PC test for src/menu/cheat_text.c and the baked lists: sh tests/run.sh */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <miniz_tinfl.h>

#include "../src/menu/cheat_text.h"

static int failed = 0, checks = 0;

static void check (bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

static char text[4096], *lines[256], list[1024], out[4096];
static file_cheat_t cheats[32];
static cheat_item_t items[32];
static int line_count, count, items_count;
static const char *must;

static void file (const char *s) {
    snprintf(text, sizeof(text), "%s", s);
    line_count = cheat_text_lines(text, lines, 256);
    count = cheat_text_read(lines, line_count, cheats, 32);
}

static void menu_list (const char *s) {
    snprintf(list, sizeof(list), "%s", s);
    items_count = cheat_text_list(list, items, 32, &must);
    cheat_text_mark(lines, cheats, count, items, items_count);
}

static void written (const char *want, const char *what) {
    size_t size = cheat_text_write(lines, line_count, cheats, count, items, items_count, must, NULL, 0);
    memset(out, 0, sizeof(out));
    size_t again = cheat_text_write(lines, line_count, cheats, count, items, items_count, must, out, size + 1);
    check(size == again && size == strlen(want), what);
    check(size == 0 || strcmp(out, want) == 0, what);
    if (size && strcmp(out, want) != 0) printf("--- got\n%s--- wanted\n%s", out, want);
}

#define LIST "!F10000001111F10000022222\n[Stay alive\nInfinite Health\t801000000063\nNo Damage\t811000002400D01000020001\n[More\nMoon Jump\tD01000000020811000084000\n"
#define MUST "F1000000 1111 Must be on\nF1000002 2222\n"

static void baked (const char *path) {
    FILE *f = fopen(path, "rb");
    check(f != NULL, "cheats.bin opens");
    if (!f) return;
    static unsigned char all[1024 * 1024];
    size_t size = fread(all, 1, sizeof(all), f);
    fclose(f);
    check(memcmp(all, "SS64CHT1", 8) == 0, "its mark");
    int lists = all[8] << 24 | all[9] << 16 | all[10] << 8 | all[11];
    int total = 0, zelda = 0;
    for (int i = 0; i < lists; i++) {
        const unsigned char *r = all + 12 + i * 16;
        size_t packed = r[6] << 8 | r[7], plain = r[8] << 8 | r[9], at = (size_t) r[12] << 24 | r[13] << 16 | r[14] << 8 | r[15];
        check(i == 0 || memcmp(r - 16, r, 5) < 0, "in order, no version twice");
        check(at + packed <= size, "a list inside the file");
        static char t[65536];
        static cheat_item_t all_items[128];
        check(tinfl_decompress_mem_to_mem(t, plain, all + at, packed, TINFL_FLAG_PARSE_ZLIB_HEADER) == plain, "unpacks");
        t[plain] = '\0';
        const char *m;
        int n = cheat_text_list(t, all_items, 128, &m);
        check(n == r[5] && n > 0 && n <= 50, "as many cheats as it says, 50 at most");
        for (int k = 0; k < n; k++) {
            check(strlen(all_items[k].codes) % 12 == 0 && strspn(all_items[k].codes, "0123456789ABCDEF") == strlen(all_items[k].codes), "whole codes");
            check(all_items[k].name[0] && strlen(all_items[k].name) < CHEAT_NAME_LENGTH && all_items[k].group[0], all_items[k].name);
            check((int) strlen(m) / 12 + all_items[k].count <= CHEAT_LINES_MOST, "each cheat fits on its own");
        }
        /* One at a time, through the file and back. */
        line_count = count = 0;
        for (int k = 0; k < n; k++) {
            all_items[k].was = all_items[k].ticked = false;
        }
        all_items[n - 1].ticked = true;
        size_t len = cheat_text_write(lines, 0, cheats, 0, all_items, n, m, out, sizeof(out));
        check(len > 0 && len < sizeof(out), "written");
        file(out);
        cheat_text_mark(lines, cheats, count, all_items, n);
        check(all_items[n - 1].was && all_items[n - 1].on, "and found again");
        total += n;
        zelda = (memcmp(r, "CZLE", 5) == 0) ? n : zelda;
    }
    check(zelda == 50, "Ocarina of Time (USA) has its 50");
    printf("%d lists, %d cheats\n", lists, total);
}

int main (int argc, char **argv) {
    file("");
    menu_list(LIST);
    check(items_count == 3 && strcmp(items[1].group, "Stay alive") == 0 && items[1].count == 2 && strlen(must) == 24, "a list read");
    written("", "nothing ticked: no file");
    check(cheat_text_room(lines, cheats, count, items, items_count, must) == 0, "no room used");
    items[0].ticked = items[2].ticked = true;
    written(MUST "80100000 0063 Infinite Health\nD0100000 0020 Moon Jump\n81100008 4000\n", "two ticked, the needed code first");
    check(cheat_text_room(lines, cheats, count, items, items_count, must) == 5, "room: 2 + 1 + 2");

    file("# mine\r\n" MUST ": 80100000 0063 Lives forever\nD0100000 0020 Moon Jump\n81100008 4000\n80200000 0001 My own\n");
    check(count == 4 && cheats[0].must && !cheats[1].on && cheats[2].count == 2, "a file read");
    menu_list(LIST);
    check(items[0].was && !items[0].on && !items[1].was && items[2].was && items[2].on, "told by their codes");
    check(cheat_text_room(lines, cheats, count, items, items_count, must) == 5, "what is off takes no room");
    items[1].ticked = true;
    items[2].ticked = false;
    written("# mine\n" MUST ": 80100000 0063 Lives forever\n80200000 0001 My own\n81100000 2400 No Damage\nD0100002 0001\n", "one out, one in, the rest kept");

    items_count = 0;
    must = NULL;
    for (int c = 0; c < count; c++) cheats[c].on = false;
    written("# mine\n: F1000000 1111 Must be on\n: F1000002 2222\n: 80100000 0063 Lives forever\n: D0100000 0020 Moon Jump\n: 81100008 4000\n: 80200000 0001 My own\n", "all off: the needed code too");

    file(MUST "80100000 0063 Infinite Health\n");
    menu_list(LIST);
    items[0].ticked = false;
    written("", "the last one taken out: no file");

    file("F1000000 1111 Enable Code\nF1000002 2222\n: 80200000 0001 My own\n");
    menu_list(LIST);
    items[0].ticked = true;
    written("F1000000 1111 Enable Code\nF1000002 2222\n: 80200000 0001 My own\n80100000 0063 Infinite Health\n", "the needed code under another name: not twice");

    file(": 80200000 0001 My own\n");
    menu_list(LIST);
    written(": 80200000 0001 My own\n", "nothing on: the needed code can wait");

    if (argc > 1) baked(argv[1]);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
