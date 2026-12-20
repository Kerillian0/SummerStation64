/* PC test for src/menu/assistant_saved.c: sh tests/run.sh */
#include <stdio.h>
#include <string.h>

#include "../src/menu/assistant_saved.h"

static int failed = 0, checks = 0;

static void check (bool ok, const char *what) {
    checks++;
    if (!ok) {
        failed++;
        printf("FAILED: %s\n", what);
    }
}

static bool read (assistant_saves_t *s, const char *text) {
    char line[128];
    snprintf(line, sizeof(line), "%s", text);
    return assistant_saved_read_line(s, line);
}

static assistant_saves_t three (int now) {
    assistant_saves_t s = { 0 };
    read(&s, "own 0 0 0 0 0\tA");
    read(&s, "own 0 1 0 0 0\tB");
    read(&s, "own 0 2 0 0 0\tC");
    s.now = now;
    return s;
}

int main (void) {
    assistant_saves_t s = { 0 };
    check(!read(&s, ASSISTANT_SAVED_HEADER "\n"), "the header is no assistant");
    check(read(&s, "now 1\r\n"), "now");
    check(read(&s, "own 1 3 0 2 1\tRex the 2nd\r\n"), "a line");
    check(read(&s, "navi 0 0 1 1 2\t\n"), "a line without a name");
    check(!read(&s, "own 1 3 0 2\tShort"), "a number missing");
    check(!read(&s, "own 1 3 0 2 1 Rex"), "no tab");
    check(!read(&s, ""), "an empty line");
    check(read(&s, "own 0 0 0 0 0\tA name that is far too long"), "a long name");
    check(s.count == 3 && s.now == 1, "three read");
    check(!strcmp(s.list[0].name, "Rex the 2nd") && !strcmp(s.list[0].who, "own"), "name and fairy");
    check(s.list[0].look[SAVED_MOOD] == 1 && s.list[0].look[SAVED_COLOR] == 3 && s.list[0].look[SAVED_ARRIVAL] == 0
          && s.list[0].look[SAVED_IDLE] == 2 && s.list[0].look[SAVED_GLOW] == 1, "its look");
    check(s.list[1].name[0] == '\0' && !strcmp(s.list[1].who, "navi"), "no name");
    check(strlen(s.list[2].name) == 16, "cut to 16");

    for (int i = 0; i < s.count; i++) {     /* written and read again: the same */
        char line[128];
        assistant_saved_line(&s.list[i], line, sizeof(line));
        assistant_saves_t again = { 0 };
        check(assistant_saved_read_line(&again, line) && assistant_saved_same(&again.list[0], &s.list[i]), "there and back");
    }
    assistant_saved_t other = s.list[0];
    other.look[SAVED_GLOW] = 0;
    check(!assistant_saved_same(&other, &s.list[0]), "another glow");
    other = s.list[0];
    strcpy(other.name, "Max");
    check(!assistant_saved_same(&other, &s.list[0]), "another name");

    s.now = 9;
    assistant_saved_settle(&s);
    check(s.now == 0, "now past the end");
    s.now = -2;
    assistant_saved_settle(&s);
    check(s.now == 0, "now before the start");

    while (s.count < ASSISTANT_SAVED_MAX) {
        check(assistant_saved_add(&s, &other) == s.count - 1, "added at the end");
    }
    check(assistant_saved_add(&s, &other) == -1, "full");
    check(!read(&s, "own 0 0 0 0 0\tOne more"), "full, from the file");

    s = three(1);
    check(assistant_saved_remove(&s, 0) && s.now == 0 && !strcmp(s.list[s.now].name, "B"), "one before it goes: the same stays");
    s = three(1);
    check(assistant_saved_remove(&s, 2) && s.now == 1 && !strcmp(s.list[s.now].name, "B"), "one after it goes: the same stays");
    s = three(1);
    check(assistant_saved_remove(&s, 1) && !strcmp(s.list[s.now].name, "A"), "itself: the one before");
    s = three(0);
    check(assistant_saved_remove(&s, 0) && s.now == 0 && !strcmp(s.list[s.now].name, "B"), "the first, in use: the next");
    check(!assistant_saved_remove(&s, 5) && !assistant_saved_remove(&s, -1), "no such place");
    check(assistant_saved_remove(&s, 0) && !assistant_saved_remove(&s, 0) && s.count == 1, "the last one stays");

    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
