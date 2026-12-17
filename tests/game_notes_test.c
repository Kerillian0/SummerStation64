/* PC test for src/menu/game_notes_parse.c: sh tests/run.sh */
#include <stdio.h>
#include <string.h>

#include "../src/menu/game_notes_parse.h"

static int failed = 0, checks = 0;

static void check (bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

static void split (const char *text, bool ok, const char *name, long long when, const char *note) {
    char line[512];
    snprintf(line, sizeof(line), "%s", text);
    char *n = NULL, *t = NULL;
    long long w = -1;
    bool got = game_notes_line_split(line, &n, &w, &t);
    check(got == ok, text);
    if (ok && got) {
        check(strcmp(n, name) == 0, "name");
        check(w == when, "when");
        check(strcmp(t, note) == 0, "note");
    }
}

static void clean (const char *text, const char *want) {
    char s[512];
    snprintf(s, sizeof(s), "%s", text);
    game_notes_clean(s);
    check(strcmp(s, want) == 0, text);
}

int main (void) {
    split("N64(US)/Game.z64\t1765900000\tWater Temple: raise the water", true, "N64(US)/Game.z64", 1765900000LL, "Water Temple: raise the water");
    split("Game.z64\t0\tNo clock", true, "Game.z64", 0, "No clock");
    split("Game.z64\tjunk\tBad time", true, "Game.z64", 0, "Bad time");
    split("Game.z64\t-5\tNegative", true, "Game.z64", 0, "Negative");
    split("Game.z64\t12\tA\ttab in the note stays", true, "Game.z64", 12, "A\ttab in the note stays");
    split("notes 1", false, NULL, 0, NULL);
    split("", false, NULL, 0, NULL);
    split("\t12\tNo name", false, NULL, 0, NULL);
    split("Game.z64\t12\t", false, NULL, 0, NULL);
    split("Game.z64\t12", false, NULL, 0, NULL);

    clean("  Hello  ", "Hello");
    clean("a\tb\nc\rd", "a b c d");
    clean("", "");
    clean("     ", "");
    char longer[300];
    memset(longer, 'x', 250);
    longer[250] = '\0';
    char want[GAME_NOTES_MAX + 1];
    memset(want, 'x', GAME_NOTES_MAX);
    want[GAME_NOTES_MAX] = '\0';
    clean(longer, want);
    char edge[300];
    memset(edge, 'y', GAME_NOTES_MAX - 1);
    edge[GAME_NOTES_MAX - 1] = ' ';
    strcpy(edge + GAME_NOTES_MAX, "zzz");
    char edge_want[GAME_NOTES_MAX + 1];
    memset(edge_want, 'y', GAME_NOTES_MAX - 1);
    edge_want[GAME_NOTES_MAX - 1] = '\0';
    clean(edge, edge_want);     /* cut at the limit, then the space before it goes */

    printf("game notes: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
