/* PC test for src/menu/game_index.c and key_table.h with big libraries: sh tests/run.sh
 * Each step is a start of the menu: a process of its own, with the files the last one left.
 * fopen() is card_open() here (run.sh), which looks in a folder given on the command line. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#undef fopen
extern FILE *fopen (const char *path, const char *mode);

#include <libdragon.h>
#include "../src/menu/folder_index.h"
#include "../src/menu/game_index.h"
#include "../src/menu/hack_games.h"
#include "../src/menu/key_table.h"
#include "../src/menu/safe_file.h"

/* The menu's clock (run.sh): a millisecond later each time it is asked. */
uint64_t test_ticks (void) { static uint64_t now = 0; return now++; }

static const char *folder;

static void on_pc (const char *path, char *out, size_t size) {
    snprintf(out, size, "%s/%s", folder, strrchr(path, '/') + 1);
}

FILE *card_open (const char *path, const char *mode) {
    char real[600];
    on_pc(path, real, sizeof(real));
    return fopen(real, mode);
}

bool safe_file_replace (const char *from, const char *to) {
    char a[600], b[600];
    on_pc(from, a, sizeof(a));
    on_pc(to, b, sizeof(b));
    return rename(a, b) == 0;
}

/* Not what is tested here. */
bool folder_index_read (const char *path, void *buffer, uint32_t bytes) { (void) path; (void) buffer; (void) bytes; return false; }
bool hack_games_code (const char *path, int64_t size, char *code) { (void) path; (void) size; (void) code; return false; }

static int failed = 0, checks = 0;

static void check (const char *what, long got, long wanted) {
    checks++;
    if (got != wanted) {
        printf("  FAILED: %s: %ld, wanted %ld\n", what, got, wanted);
        failed++;
    }
}

static const char *game (int i) {
    static char path[64];
    snprintf(path, sizeof(path), "sd:/N64/Game %04d.z64", i);
    return path;
}

static void code_of (int i, char *code) {
    snprintf(code, 5, "N%c%cE", 'A' + (i / 26) % 26, 'A' + i % 26);
}

static void note (int i) {
    char code[8];
    code_of(i, code);
    game_index_set_code(game(i), 1000 + i, code);
}

/* How many of these games are known, under their own code. */
static int known (int from, int to) {
    int n = 0;
    for (int i = from; i < to; i++) {
        char code[8];
        code_of(i, code);
        const game_index_entry_t *e = game_index_find(game(i), 1000 + i);
        n += (e && memcmp(e->code, code, 4) == 0);
    }
    return n;
}

static int new_ones (int from, int to) {
    int n = 0;
    for (int i = from; i < to; i++) {
        n += (game_index_added_days(game(i), 1000 + i) >= 0);
    }
    return n;
}

static void fresh_card (void) {
    for (int i = 0; i < 2000; i++) note(i);
    check("2,000 games noted, all remembered", known(0, 2000), 2000);
    check("none of them is new on a first start", new_ones(0, 2000), 0);
    game_index_flush();     /* switched off before the reader was through */
}

static void halfway (void) {
    check("after a restart they are still there", known(0, 2000), 2000);
    check("the reader wasn't through: the rest isn't new either", new_ones(2000, 2500), 0);
    for (int i = 2000; i < 2500; i++) note(i);
    check("... nor once noted", new_ones(0, 2500), 0);
    game_index_filled();
    check("... nor for the rest of the session", new_ones(2500, 2510), 0);
    game_index_flush();
}

static void later (void) {
    check("2,500 games remembered", known(0, 2500), 2500);
    check("no old one is new", new_ones(0, 2500), 0);
    check("a game put on the card since is new", new_ones(2500, 2501), 1);
    note(2500);
    check("... also once noted", new_ones(2500, 2501), 1);
    game_index_set_details(game(7), 1007, 1234, "Nintendo");
    game_index_set_code(game(8), 5555, "NZZE");     /* replaced by another file */
    check("a replaced file isn't the old game", game_index_find(game(8), 1008) == NULL, 1);
    check("... but the new one", game_index_find(game(8), 5555) != NULL, 1);
    game_index_rename(game(9), "sd:/N64/Renamed.z64", 1009);
    check("a renamed game keeps its note", game_index_find("sd:/N64/Renamed.z64", 1009) != NULL, 1);
    check("... and leaves its old name", game_index_find(game(9), 1009) == NULL, 1);
    game_index_flush();
}

static void after_that (void) {
    check("the new game is still new", new_ones(2500, 2501), 1);
    const game_index_entry_t *e = game_index_find(game(7), 1007);
    check("details kept", e && e->date == 1234 && e->developer && strcmp(e->developer, "Nintendo") == 0, 1);
    check("the rename was saved", game_index_find("sd:/N64/Renamed.z64", 1009) != NULL, 1);
}

static void old_full_list (void) {
    check("the old list's games are known", known(0, 768), 768);
    check("none of its days is trusted", new_ones(0, 768), 0);
    check("a game it had no room for isn't new", new_ones(768, 1200), 0);
    for (int i = 768; i < 1200; i++) note(i);
    game_index_filled();
    game_index_flush();
}

static void old_full_list_later (void) {
    check("all 1,200 are kept now", known(0, 1200), 1200);
    check("none is new", new_ones(0, 1200), 0);
    check("a later one is", new_ones(1200, 1201), 1);
}

static void old_small_list (void) {
    check("a small old list keeps its days", new_ones(0, 100), 100);
    check("... and a game not in it is new", new_ones(100, 101), 1);
}

static void past_the_limit (void) {
    for (int i = 0; i < 4196; i++) note(i);
    check("over 4,096, the oldest make way", known(0, 100), 0);
    check("... and the rest stay", known(100, 4196), 4096);
    game_index_flush();
}

static void past_the_limit_later (void) {
    check("still so after a restart", known(100, 4196), 4096);
    note(4196);
    check("... where the next to go is the oldest", known(100, 101), 0);
    check("... and only that", known(101, 4197), 4096);
}

/* Saved a step a frame, with a game noted halfway. */
static void slowly (void) {
    for (int i = 0; i < 1000; i++) note(i);
    game_index_set_details(game(3), 1003, 777, "Rare");
    game_index_set_facts(game(4), 1004, "NAEE", -1, true, false, true, GAME_INDEX_PAK_RUMBLE);
    int steps = 0;
    game_index_save_idle();
    check("a save takes more than one step", game_index_saving(), 1);
    note(1000);
    game_index_set_details(game(5), 1005, 778, "Rare");     /* its line is written already */
    while (game_index_saving() && steps++ < 5000) game_index_save_idle();
    check("... and ends", game_index_saving(), 0);
    check("... with the change made meanwhile still to save", game_index_changed(), 1);
    while ((game_index_saving() || game_index_changed()) && steps++ < 5000) game_index_save_idle();
    check("... and then saved", game_index_changed(), 0);
}

static void slowly_later (void) {
    check("saved in steps: all there", known(0, 4) + known(5, 1001), 1000);
    const game_index_entry_t *e = game_index_find(game(3), 1003);
    check("details kept", e && e->date == 777 && e->developer && strcmp(e->developer, "Rare") == 0, 1);
    e = game_index_find(game(5), 1005);
    check("details from halfway kept", e && e->date == 778, 1);
    e = game_index_find(game(4), 1004);
    check("facts kept", e && e->has_facts && e->players == -1 && e->needs_expansion && !e->likes_expansion && e->saves && e->paks == GAME_INDEX_PAK_RUMBLE, 1);
    /* Left halfway for another screen: finished at once. */
    note(1001);
    game_index_save_idle();
    note(1002);
    game_index_flush();
    check("a flush halfway leaves nothing to save", game_index_saving() || game_index_changed(), 0);
}

static void slowly_last (void) {
    check("both games noted round the flush are there", known(1001, 1003), 2);
}

static void old_list (int games) {
    FILE *f = card_open("sd:/menu/gameindex.txt", "w");
    fprintf(f, "gameindex 2\n");
    for (int i = 0; i < games; i++) {
        uint32_t h = 2166136261u;
        for (const unsigned char *c = (const unsigned char *) game(i); *c; c++) h = (h ^ *c) * 16777619u;
        char code[8];
        code_of(i, code);
        fprintf(f, "%08x %d %s 0 0 0 9850\n", (unsigned) h, 1000 + i, code);
    }
    fclose(f);
}

static void start (void (*step) (void)) {
    fflush(stdout);
    pid_t child = fork();
    if (child == 0) {
        step();
        fflush(stdout);
        FILE *f = card_open("/counts", "w");
        fprintf(f, "%d %d", checks, failed);
        fclose(f);
        _exit(0);
    }
    int how = 0;
    waitpid(child, &how, 0);
    FILE *f = card_open("/counts", "r");
    if (how != 0 || !f || fscanf(f, "%d %d", &checks, &failed) != 2) {
        printf("  FAILED: a step crashed\n");
        failed++;
    }
    if (f) fclose(f);
}

static void forget (void) {
    char real[600];
    on_pc("/gameindex.txt", real, sizeof(real));
    remove(real);
}

/* The lookup by itself: the same key twice, and without memory for it. */
static void lookup (void) {
    struct { uint32_t key; int what; } rows[600];
    key_table_t t = { 0 }, none = { 0 };
    for (int i = 0; i < 600; i++) {
        rows[i].key = (uint32_t) (i % 599) * 65536u;    /* keys alike in their low bits */
        rows[i].what = i;
        key_table_added(&t, rows, sizeof(rows[0]), i + 1);
    }
    int step = 0;
    check("first row with a key", key_table_find(&t, rows, sizeof(rows[0]), 600, 0, &step), 0);
    check("the next one with it", key_table_find(&t, rows, sizeof(rows[0]), 600, 0, &step), 599);
    check("no more", key_table_find(&t, rows, sizeof(rows[0]), 600, 0, &step), -1);
    int same = 0;
    for (int i = 0; i < 700; i++) {
        int a = 0, b = 0;
        uint32_t key = (uint32_t) i * 65536u;
        same += key_table_find(&t, rows, sizeof(rows[0]), 600, key, &a) == key_table_find(&none, rows, sizeof(rows[0]), 600, key, &b);
    }
    check("the same answers without the lookup", same, 700);
    free(t.slots);
}

int main (int argc, char **argv) {
    (void) argc;
    folder = argv[1];
    lookup();
    forget();
    start(fresh_card);
    start(halfway);
    start(later);
    start(after_that);
    old_list(768);
    start(old_full_list);
    start(old_full_list_later);
    old_list(100);
    start(old_small_list);
    forget();
    start(past_the_limit);
    start(past_the_limit_later);
    forget();
    start(slowly);
    start(slowly_later);
    start(slowly_last);
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
