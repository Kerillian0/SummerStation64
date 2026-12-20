/**
 * @file cheat_text.c
 * @brief Reading and writing cheats as text (see cheat_text.h).
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "cheat_text.h"

#define CODE_DIGITS (12)

/* A code line: 8 hex digits, a space (or colon), 4 hex digits. `digits` gets the twelve, `name` what follows. */
static bool code_line (const char *s, char *digits, const char **name) {
    for (int i = 0; i < 8; i++) {
        if (!isxdigit((unsigned char) s[i])) return false;
        digits[i] = toupper((unsigned char) s[i]);
    }
    s += 8;
    while (*s == ' ' || *s == ':' || *s == '-' || *s == '\t') s++;
    for (int i = 0; i < 4; i++) {
        if (!isxdigit((unsigned char) s[i])) return false;
        digits[8 + i] = toupper((unsigned char) s[i]);
    }
    s += 4;
    while (*s == ' ' || *s == '\t') s++;
    *name = s;
    return true;
}

/* A line's code part, after any ": " that switches it off. */
static const char *code_part (const char *line, bool *off) {
    while (*line == ' ' || *line == '\t') line++;
    *off = (*line == ':');
    if (*off) {
        line++;
        while (*line == ' ' || *line == '\t') line++;
    }
    return line;
}

static bool is_must (const char *name) {
    const char *want = "must be on";
    for (; *name; name++) {
        int i = 0;
        while (want[i] && tolower((unsigned char) name[i]) == want[i]) i++;
        if (!want[i]) return true;
    }
    return false;
}

int cheat_text_lines (char *text, char **lines, int max) {
    int count = 0;
    for (char *s = text; *s && count < max; ) {
        lines[count++] = s;
        char *end = s + strcspn(s, "\r\n");
        if (*end == '\r' && end[1] == '\n') { *end = '\0'; s = end + 2; }
        else if (*end) { *end = '\0'; s = end + 1; }
        else s = end;
    }
    return count;
}

int cheat_text_read (char *const *lines, int line_count, file_cheat_t *cheats, int max) {
    int count = 0;
    for (int i = 0; i < line_count; i++) {
        bool off;
        const char *name;
        char digits[CODE_DIGITS];
        if (!code_line(code_part(lines[i], &off), digits, &name)) {
            continue;
        }
        /* A code line with a name starts a cheat; nameless ones join it. */
        if (name[0] || count == 0 || cheats[count - 1].first + cheats[count - 1].count != i) {
            if (count >= max) break;
            file_cheat_t *c = &cheats[count++];
            c->first = i;
            c->count = 1;
            c->on = !off;
            c->must = is_must(name);
            snprintf(c->name, CHEAT_NAME_LENGTH, "%s", name[0] ? name : "Cheat");
        } else {
            cheats[count - 1].count++;
        }
    }
    return count;
}

int cheat_text_list (char *text, cheat_item_t *items, int max, const char **must) {
    int count = 0;
    const char *group = "";
    *must = "";
    for (char *s = text; *s; ) {
        char *line = s;
        s += strcspn(s, "\n");
        if (*s) *s++ = '\0';
        if (line[0] == '!') {
            *must = line + 1;
        } else if (line[0] == '[') {
            group = line + 1;
        } else {
            char *tab = strchr(line, '\t');
            if (!tab || count >= max) continue;
            *tab = '\0';
            items[count++] = (cheat_item_t) { .group = group, .name = line, .codes = tab + 1, .count = strlen(tab + 1) / CODE_DIGITS };
        }
    }
    return count;
}

/* Does this cheat of the file have exactly these codes? */
static bool same_codes (char *const *lines, const file_cheat_t *c, const char *codes) {
    if (strlen(codes) != (size_t) c->count * CODE_DIGITS) {
        return false;
    }
    for (int i = 0; i < c->count; i++) {
        bool off;
        const char *name;
        char digits[CODE_DIGITS];
        if (!code_line(code_part(lines[c->first + i], &off), digits, &name) || memcmp(digits, codes + i * CODE_DIGITS, CODE_DIGITS) != 0) {
            return false;
        }
    }
    return true;
}

static bool must_here (char *const *lines, const file_cheat_t *c, const char *must) {
    return c->must || (must && must[0] && same_codes(lines, c, must));
}

/* The item this cheat of the file is, or NULL. */
static const cheat_item_t *item_of (char *const *lines, const file_cheat_t *c, const cheat_item_t *items, int items_count) {
    for (int i = 0; i < items_count; i++) {
        if (items[i].was && same_codes(lines, c, items[i].codes)) {
            return &items[i];
        }
    }
    return NULL;
}

void cheat_text_mark (char *const *lines, const file_cheat_t *cheats, int count, cheat_item_t *items, int items_count) {
    for (int i = 0; i < items_count; i++) {
        items[i].was = items[i].ticked = items[i].on = false;
        for (int c = 0; c < count; c++) {
            if (same_codes(lines, &cheats[c], items[i].codes)) {
                items[i].was = items[i].ticked = true;
                items[i].on |= cheats[c].on;
            }
        }
    }
}

int cheat_text_room (char *const *lines, const file_cheat_t *cheats, int count, const cheat_item_t *items, int items_count, const char *must) {
    int room = 0, needed = (must && must[0]) ? (int) (strlen(must) / CODE_DIGITS) : 0;
    for (int c = 0; c < count; c++) {
        if (must_here(lines, &cheats[c], must)) {
            needed = cheats[c].count;
            continue;
        }
        const cheat_item_t *item = item_of(lines, &cheats[c], items, items_count);
        room += (cheats[c].on && (!item || item->ticked)) ? cheats[c].count : 0;
    }
    for (int i = 0; i < items_count; i++) {
        room += (items[i].ticked && !items[i].was) ? items[i].count : 0;
    }
    return (room > 0) ? room + needed : 0;
}

typedef struct {
    char *out;
    size_t size, length;
} writer_t;

static void put (writer_t *w, const char *text, size_t length) {
    if (w->out && w->length + length < w->size) {
        memcpy(w->out + w->length, text, length);
        w->out[w->length + length] = '\0';
    }
    w->length += length;
}

static void put_line (writer_t *w, const char *a, const char *b) {
    put(w, a, strlen(a));
    put(w, b, strlen(b));
    put(w, "\n", 1);
}

static void put_codes (writer_t *w, const char *codes, const char *name) {
    for (const char *c = codes; strlen(c) >= CODE_DIGITS; c += CODE_DIGITS) {
        put(w, c, 8);
        put(w, " ", 1);
        put(w, c + 8, 4);
        if (c == codes) {
            put(w, " ", 1);
            put(w, name, strlen(name));
        }
        put(w, "\n", 1);
    }
}

size_t cheat_text_write (char *const *lines, int line_count, const file_cheat_t *cheats, int count,
                         const cheat_item_t *items, int items_count, const char *must, char *out, size_t size) {
    writer_t w = { .out = out, .size = size };
    bool any = false, any_on = false, have_must = false;
    for (int c = 0; c < count; c++) {
        if (must_here(lines, &cheats[c], must)) {
            have_must = true;
            continue;
        }
        const cheat_item_t *item = item_of(lines, &cheats[c], items, items_count);
        if (!item || item->ticked) {
            any = true;
            any_on |= cheats[c].on;
        }
    }
    for (int i = 0; i < items_count; i++) {
        if (items[i].ticked && !items[i].was) {
            any = any_on = true;
        }
    }
    if (must && must[0] && !have_must && any_on) {
        put_codes(&w, must, CHEAT_MUST_NAME);
    }
    int c = 0;
    bool more = false;      /* something worth a file besides the must-be-on code */
    for (int i = 0; i < line_count; i++) {
        while (c < count && i >= cheats[c].first + cheats[c].count) c++;
        if (c >= count || i < cheats[c].first) {
            put_line(&w, "", lines[i]);
            more |= lines[i][strspn(lines[i], " \t")] != '\0';
            continue;
        }
        bool on = cheats[c].on, off;
        if (must_here(lines, &cheats[c], must)) {
            if (!any && items_count > 0) {
                continue;               /* the last cheat was taken out */
            }
            on = any_on;
        } else {
            const cheat_item_t *item = item_of(lines, &cheats[c], items, items_count);
            if (item && !item->ticked) {
                continue;
            }
        }
        more = true;
        put_line(&w, on ? "" : ": ", code_part(lines[i], &off));
    }
    for (int i = 0; i < items_count; i++) {
        if (items[i].ticked && !items[i].was) {
            put_codes(&w, items[i].codes, items[i].name);
            more = true;
        }
    }
    return more ? w.length : 0;
}
