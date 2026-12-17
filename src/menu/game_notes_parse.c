/**
 * @file game_notes_parse.c
 * @brief The lines of the notes file (see game_notes_parse.h).
 */

#include <stdlib.h>
#include <string.h>

#include "game_notes_parse.h"

bool game_notes_line_split (char *line, char **name, long long *when, char **note) {
    char *tab1 = strchr(line, '\t');
    if (!tab1 || tab1 == line) {
        return false;
    }
    char *tab2 = strchr(tab1 + 1, '\t');
    if (!tab2 || !tab2[1]) {
        return false;
    }
    *tab1 = '\0';
    *tab2 = '\0';
    char *end = NULL;
    long long t = strtoll(tab1 + 1, &end, 10);
    *name = line;
    *when = (end && *end == '\0' && t > 0) ? t : 0;
    *note = tab2 + 1;
    return true;
}

void game_notes_clean (char *note) {
    for (char *p = note; *p; p++) {
        if (*p == '\t' || *p == '\r' || *p == '\n') {
            *p = ' ';
        }
    }
    size_t start = strspn(note, " ");
    if (start) {
        memmove(note, note + start, strlen(note + start) + 1);
    }
    size_t n = strlen(note);
    if (n > GAME_NOTES_MAX) {
        n = GAME_NOTES_MAX;
        note[n] = '\0';
    }
    while (n > 0 && note[n - 1] == ' ') {
        note[--n] = '\0';
    }
}
