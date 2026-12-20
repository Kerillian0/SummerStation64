#include <stdio.h>
#include <string.h>

#include "assistant_saved.h"

bool assistant_saved_read_line (assistant_saves_t *saves, char *line) {
    line[strcspn(line, "\r\n")] = '\0';
    int now;
    if (sscanf(line, "now %d", &now) == 1) {
        saves->now = now;
        return true;
    }
    char *tab = strchr(line, '\t');
    if (!tab || saves->count >= ASSISTANT_SAVED_MAX) {
        return false;
    }
    assistant_saved_t one;
    memset(&one, 0, sizeof(one));
    if (sscanf(line, "%19s %d %d %d %d %d", one.who, &one.look[SAVED_MOOD], &one.look[SAVED_COLOR],
               &one.look[SAVED_ARRIVAL], &one.look[SAVED_IDLE], &one.look[SAVED_GLOW]) != 1 + SAVED_LOOKS) {
        return false;
    }
    snprintf(one.name, sizeof(one.name), "%.16s", tab + 1);
    saves->list[saves->count++] = one;
    return true;
}

void assistant_saved_settle (assistant_saves_t *saves) {
    if (saves->now < 0 || saves->now >= saves->count) {
        saves->now = 0;
    }
}

void assistant_saved_line (const assistant_saved_t *one, char *out, int size) {
    snprintf(out, size, "%s %d %d %d %d %d\t%s\n", one->who, one->look[SAVED_MOOD], one->look[SAVED_COLOR],
             one->look[SAVED_ARRIVAL], one->look[SAVED_IDLE], one->look[SAVED_GLOW], one->name);
}

bool assistant_saved_same (const assistant_saved_t *a, const assistant_saved_t *b) {
    for (int i = 0; i < SAVED_LOOKS; i++) {
        if (a->look[i] != b->look[i]) {
            return false;
        }
    }
    return strcmp(a->who, b->who) == 0 && strcmp(a->name, b->name) == 0;
}

int assistant_saved_add (assistant_saves_t *saves, const assistant_saved_t *one) {
    if (saves->count >= ASSISTANT_SAVED_MAX) {
        return -1;
    }
    saves->list[saves->count] = *one;
    return saves->count++;
}

bool assistant_saved_remove (assistant_saves_t *saves, int at) {
    if (saves->count <= 1 || at < 0 || at >= saves->count) {
        return false;
    }
    for (int i = at; i < saves->count - 1; i++) {
        saves->list[i] = saves->list[i + 1];
    }
    saves->count--;
    if (saves->now > at || (saves->now == at && at > 0)) {
        saves->now--;
    }
    return true;
}
