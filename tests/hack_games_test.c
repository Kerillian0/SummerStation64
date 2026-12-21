/* PC test for src/menu/hack_games.c and dump_check.c: sh tests/run.sh
 * Which files get a hack's own code from hacks.txt. fopen() is card_open()
 * here (run.sh), which looks in a folder given on the command line. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#undef fopen
extern FILE *fopen (const char *path, const char *mode);

#include "../src/menu/dump_check.h"
#include "../src/menu/hack_games.h"
#include "../src/menu/menu_features.h"
#include "../src/menu/rom_hacks.h"
#include "../src/menu/safe_file.h"

static const char *folder;

FILE *card_open (const char *path, const char *mode) {
    char on_pc[600];
    snprintf(on_pc, sizeof(on_pc), "%s/%s", folder, strrchr(path, '/') + 1);
    return fopen(on_pc, mode);
}

/* Not what is tested here. */
bool features_enabled (feature_t id) { (void) id; return true; }
bool rom_hacks_name_says (const char *name) { (void) name; return false; }
bool safe_file_replace (const char *from, const char *to) { (void) from; (void) to; return false; }

static int failed = 0, checks = 0;

static uint32_t key (const char *path) {
    uint32_t h = 2166136261u;
    for (const unsigned char *c = (const unsigned char *) path; *c; c++) h = (h ^ *c) * 16777619u;
    return h;
}

typedef struct { const char *path; long size; uint32_t crc; char result; } prepped_t;

#define HACK    "sd:/N64 Hacks/WrestleMania X.z64"
#define ENTRY   "33554432 1234abcd XWXE WrestleMania X.z64\n"

/* Each in a process of its own: the menu reads both files once. */
static void expect (const char *what, const char *hacks, const prepped_t *prep, int count, const char *path, long size, const char *code) {
    FILE *f = card_open("sd:/menu/hacks.txt", "w");
    fprintf(f, "hacks 1\n; size crc32 code file name\n%s", hacks);
    fclose(f);
    f = card_open("sd:/menu/verified.txt", "w");
    fprintf(f, "verified 1\n");
    for (int i = 0; i < count; i++) {
        fprintf(f, "%08x %ld %08x %c\n", (unsigned) key(prep[i].path), prep[i].size, (unsigned) prep[i].crc, prep[i].result);
    }
    fclose(f);
    fflush(stdout);
    pid_t child = fork();
    if (child == 0) {
        char own[5] = "";
        bool found = hack_games_code(path, size, own);
        _exit((code ? (found && strcmp(own, code) == 0) : !found) ? 0 : 1);
    }
    int status = 1;
    waitpid(child, &status, 0);
    checks++;
    if (status != 0) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

/* The name a hack is shown by (hacknames.txt). */
static void expect_name (const char *what, const char *names, const char *file, const char *want) {
    FILE *f = card_open("sd:/menu/hacks.txt", "w");
    fprintf(f, "hacks 1\n%s", ENTRY);
    fclose(f);
    f = card_open("sd:/menu/hacknames.txt", "w");
    fprintf(f, "%s", names);
    fclose(f);
    fflush(stdout);
    pid_t child = fork();
    if (child == 0) {
        const char *got = hack_games_name(file);
        _exit((want ? (got && strcmp(got, want) == 0) : !got) ? 0 : 1);
    }
    int status = 1;
    waitpid(child, &status, 0);
    checks++;
    if (status != 0) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

int main (int argc, char **argv) {
    folder = (argc > 1) ? argv[1] : ".";
    const long MB32 = 33554432, MB64 = 67108864;
    prepped_t as_set_up = { HACK, MB32, 0x1234abcd, 'M' };

    expect("as it was set up", ENTRY, &as_set_up, 1, HACK, MB32, "XWXE");
    expect("the size isn't known (Recent, Favorites)", ENTRY, &as_set_up, 1, HACK, 0, "XWXE");
    expect("without Card Prep", ENTRY, NULL, 0, HACK, MB32, "XWXE");
    expect("renamed, then Card Prep", ENTRY, &(prepped_t) { "sd:/N64 Hacks/WM X.z64", MB32, 0x1234abcd, 'M' }, 1, "sd:/N64 Hacks/WM X.z64", MB32, "XWXE");
    expect("updated, then Card Prep", ENTRY, &(prepped_t) { HACK, MB32, 0x99999999, 'M' }, 1, HACK, MB32, "XWXE");
    expect("updated to another size, then Card Prep", ENTRY, &(prepped_t) { HACK, MB64, 0x99999999, 'U' }, 1, HACK, MB64, "XWXE");
    expect("updated to another size", ENTRY, NULL, 0, HACK, MB64, "XWXE");
    expect("updated, its old line still in verified.txt", ENTRY,
        (prepped_t[]) { as_set_up, { HACK, MB64, 0x99999999, 'M' } }, 2, HACK, MB64, "XWXE");

    const char *original = "sd:/N64/WrestleMania X.z64";
    expect("an original with the hack's file name: a good dump", ENTRY, &(prepped_t) { original, MB32, 0x77777777, 'V' }, 1, original, MB32, NULL);
    expect("a file with the hack's name, the hack itself elsewhere", ENTRY,
        (prepped_t[]) { as_set_up, { original, MB32, 0x77777777, 'M' } }, 2, original, MB32, NULL);
    expect("another game", ENTRY, &as_set_up, 1, "sd:/N64/WWF WrestleMania 2000.z64", MB32, NULL);
    expect("the entry that fits exactly comes before one by name", "33554432 1111 XAAE WrestleMania X.z64\n" ENTRY, &as_set_up, 1, HACK, MB32, "XWXE");

    expect_name("its name", "hacknames 1\nXWXE WrestleMania X: Final\n", "WrestleMania X.z64", "WrestleMania X: Final");
    expect_name("a folder in front, another case", "hacknames 1\r\nXWXE WrestleMania X: Final\r\n", "N64 Hacks/wrestlemania x.Z64", "WrestleMania X: Final");
    expect_name("another file", "hacknames 1\nXWXE WrestleMania X: Final\n", "WWF WrestleMania 2000.z64", NULL);
    expect_name("no name for its code", "hacknames 1\nXAAE Something Else\n", "WrestleMania X.z64", NULL);
    expect_name("not the menu's file", "names\nXWXE WrestleMania X: Final\n", "WrestleMania X.z64", NULL);
    expect_name("an empty name", "hacknames 1\nXWXE \n", "WrestleMania X.z64", NULL);

    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
