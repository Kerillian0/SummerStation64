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

    /* themes with an assistant of their own */
    assistant_saved_clear(&s);
    check(s.usual == -1 && s.count == 0, "cleared");
    read(&s, "now 2"); read(&s, "own 0 0 0 0 0\tA"); read(&s, "own 0 1 0 0 0\tB"); read(&s, "own 0 2 0 0 0\tC");
    assistant_saved_settle(&s);
    check(s.usual == 2, "no usual line (an older file): the one in use");
    check(read(&s, "usual 1\r\n") && read(&s, "theme b 3 2\n") && read(&s, "theme c 1234567890 0\n") && read(&s, "theme b 0 1"), "their lines");
    check(!read(&s, "theme x 3 2") && !read(&s, "theme b 3"), "no such themes");
    read(&s, "theme b 7 5");
    assistant_saved_settle(&s);
    check(s.theme_count == 3 && s.usual == 1 && s.now == 2, "one past the list is dropped");
    check(assistant_saved_theme(&s, 'b', 3) == 2 && assistant_saved_theme(&s, 'c', 1234567890) == 0
          && assistant_saved_theme(&s, 'c', 3) == -1 && assistant_saved_theme(&s, 'b', 9) == -1, "found, or not");
    for (int i = 0; i < s.theme_count; i++) {
        char line[64];
        assistant_saved_theme_line(&s.themes[i], line, sizeof(line));
        assistant_saves_t again;
        assistant_saved_clear(&again);
        check(assistant_saved_read_line(&again, line) && again.themes[0].who == s.themes[i].who
              && again.themes[0].value == s.themes[i].value && again.themes[0].kind == s.themes[i].kind, "a theme, there and back");
    }
    check(assistant_saved_set_theme(&s, 'b', 3, 0) && s.theme_count == 3 && assistant_saved_theme(&s, 'b', 3) == 0, "changed, not doubled");
    check(assistant_saved_set_theme(&s, 'b', 3, 2), "and back");
    check(assistant_saved_remove(&s, 1) && s.now == 1 && s.usual == 0, "the usual one goes: the one before");
    check(assistant_saved_theme(&s, 'b', 0) == -1 && assistant_saved_theme(&s, 'b', 3) == 1
          && assistant_saved_theme(&s, 'c', 1234567890) == 0, "its theme has none, the others follow theirs");
    check(assistant_saved_set_theme(&s, 'b', 3, -1) && assistant_saved_theme(&s, 'b', 3) == -1 && s.theme_count == 1, "the usual one again");
    for (int i = 0; s.theme_count < ASSISTANT_THEMES_MAX; i++) assistant_saved_set_theme(&s, 'b', 100 + i, 0);
    check(!assistant_saved_set_theme(&s, 'b', 999, 0) && assistant_saved_set_theme(&s, 'b', 100, 1), "full: no more, but changes");

    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
