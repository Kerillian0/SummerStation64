#include <stdio.h>
#include <string.h>

#include "assistant_saved.h"

void assistant_saved_clear (assistant_saves_t *saves) {
    memset(saves, 0, sizeof(*saves));
    saves->usual = -1;
}

bool assistant_saved_read_line (assistant_saves_t *saves, char *line) {
    line[strcspn(line, "\r\n")] = '\0';
    int now;
    if (sscanf(line, "now %d", &now) == 1) {
        saves->now = now;
        return true;
    }
    if (sscanf(line, "usual %d", &now) == 1) {
        saves->usual = now;
        return true;
    }
    assistant_theme_t theme;
    if (sscanf(line, "theme %c %d %d", &theme.kind, &theme.value, &theme.who) == 3) {
        return (theme.kind == 'b' || theme.kind == 'c') && assistant_saved_set_theme(saves, theme.kind, theme.value, theme.who);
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
    if (saves->usual < 0 || saves->usual >= saves->count) {
        saves->usual = saves->now;
    }
    for (int i = saves->theme_count - 1; i >= 0; i--) {
        if (saves->themes[i].who < 0 || saves->themes[i].who >= saves->count) {
            saves->themes[i] = saves->themes[--saves->theme_count];
        }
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

static int after_removal (int place, int at) {
    return (place > at || (place == at && at > 0)) ? place - 1 : place;
}

bool assistant_saved_remove (assistant_saves_t *saves, int at) {
    if (saves->count <= 1 || at < 0 || at >= saves->count) {
        return false;
    }
    for (int i = at; i < saves->count - 1; i++) {
        saves->list[i] = saves->list[i + 1];
    }
    saves->count--;
    saves->now = after_removal(saves->now, at);
    saves->usual = after_removal(saves->usual, at);
    for (int i = saves->theme_count - 1; i >= 0; i--) {
        if (saves->themes[i].who == at) {
            saves->themes[i] = saves->themes[--saves->theme_count];
        } else if (saves->themes[i].who > at) {
            saves->themes[i].who--;
        }
    }
    return true;
}

static int find_theme (const assistant_saves_t *saves, char kind, int value) {
    for (int i = 0; i < saves->theme_count; i++) {
        if (saves->themes[i].kind == kind && saves->themes[i].value == value) {
            return i;
        }
    }
    return -1;
}

int assistant_saved_theme (const assistant_saves_t *saves, char kind, int value) {
    int at = find_theme(saves, kind, value);
    return (at >= 0) ? saves->themes[at].who : -1;
}

bool assistant_saved_set_theme (assistant_saves_t *saves, char kind, int value, int who) {
    int at = find_theme(saves, kind, value);
    if (who < 0) {
        if (at >= 0) {
            saves->themes[at] = saves->themes[--saves->theme_count];    /* order doesn't matter */
        }
        return true;
    }
    if (at < 0) {
        if (saves->theme_count >= ASSISTANT_THEMES_MAX) {
            return false;
        }
        at = saves->theme_count++;
    }
    saves->themes[at] = (assistant_theme_t) { .kind = kind, .value = value, .who = who };
    return true;
}

void assistant_saved_theme_line (const assistant_theme_t *one, char *out, int size) {
    snprintf(out, size, "theme %c %d %d\n", one->kind, one->value, one->who);
}
