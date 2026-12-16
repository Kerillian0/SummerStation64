/**
 * @file retro_compat_parse.c
 * @brief Reading a retro compatibility list and finding a game in it.
 */

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "retro_compat_parse.h"

#define FIELDS  (7)

static char *trim (char *s) {
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    char *end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) {
        *--end = '\0';
    }
    return s;
}

static int status_of (const char *word) {
    if (!strcasecmp(word, "works")) return COMPAT_WORKS;
    if (!strcasecmp(word, "issues")) return COMPAT_ISSUES;
    if (!strcasecmp(word, "broken")) return COMPAT_BROKEN;
    return -1;
}

static int region_word (const char *word) {
    if (!word[0] || !strcasecmp(word, "any") || !strcasecmp(word, "world")) return COMPAT_REGION_ANY;
    if (!strcasecmp(word, "usa")) return COMPAT_REGION_USA;
    if (!strcasecmp(word, "europe")) return COMPAT_REGION_EUROPE;
    if (!strcasecmp(word, "japan")) return COMPAT_REGION_JAPAN;
    return -1;
}

/* The plain letter for a two-byte UTF-8 letter with an accent (é is 0xC3 0xA9), or 0. */
static char plain_letter (unsigned char second) {
    static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    if (second < 0x80 || second > 0xBF) {
        return 0;
    }
    char c = latin[second - 0x80];
    return isalpha((unsigned char) c) ? c : 0;
}

void compat_key (const char *name, bool file_name, char *out, size_t size) {
    if (size == 0) {
        return;
    }
    /* First a working copy: accents plain, no extension, no ( ) or [ ] groups, _ as a space. */
    size_t len = strlen(name);
    char *work = malloc(len + 1);
    if (!work) {
        out[0] = '\0';
        return;
    }
    size_t n = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char) name[i];
        if (c == 0xC3 && i + 1 < len) {
            char p = plain_letter((unsigned char) name[i + 1]);
            if (p) {
                work[n++] = p;
                i++;
                continue;
            }
        }
        work[n++] = (c == '_') ? ' ' : (char) c;
    }
    work[n] = '\0';
    if (file_name) {
        char *dot = strrchr(work, '.');
        if (dot && strlen(dot + 1) >= 1 && strlen(dot + 1) <= 4) {
            bool plain = true;
            for (char *p = dot + 1; *p; p++) {
                plain = plain && isalnum((unsigned char) *p);
            }
            if (plain) {
                *dot = '\0';
            }
        }
    }
    char *cut = work;
    for (char *p = work; *p; p++) {
        if (*p == '(' || *p == '[') {
            char close = (*p == '(') ? ')' : ']';
            char *end = strchr(p, close);
            if (end) {
                p = end;
                while (cut > work && cut[-1] == ' ') {
                    cut--;      /* the space before the group goes too */
                }
                continue;
            }
        }
        *cut++ = *p;
    }
    *cut = '\0';

    /* "Legend of Zelda, The - ..." as "The Legend of Zelda - ...": the first ", The" / ", A" / ", An". */
    char moved[512];
    const char *text = work;
    for (char *p = work; *p; p++) {
        if (p[0] != ',' || p[1] != ' ') {
            continue;
        }
        size_t word = 0;
        if (!strncasecmp(p + 2, "the", 3)) word = 3;
        else if (!strncasecmp(p + 2, "an", 2)) word = 2;
        else if (!strncasecmp(p + 2, "a", 1)) word = 1;
        if (word && !isalnum((unsigned char) p[2 + word])) {
            size_t before = (size_t) (p - work);
            if (word + 1 + before + strlen(p + 2 + word) < sizeof(moved)) {
                memcpy(moved, p + 2, word);
                moved[word] = ' ';
                memcpy(moved + word + 1, work, before);
                strcpy(moved + word + 1 + before, p + 2 + word);
                text = moved;
            }
            break;
        }
    }

    /* Lower case, & as "and", a leading article dropped, letters and digits only. */
    size_t start = 0;
    if (!strncasecmp(text, "the ", 4)) start = 4;
    else if (!strncasecmp(text, "an ", 3)) start = 3;
    else if (!strncasecmp(text, "a ", 2)) start = 2;
    size_t o = 0;
    for (const char *p = text + start; *p && o + 1 < size; p++) {
        unsigned char c = (unsigned char) *p;
        if (c == '&') {
            for (const char *a = "and"; *a && o + 1 < size; a++) {
                out[o++] = *a;
            }
        } else if (isalnum(c) && c < 0x80) {
            out[o++] = (char) tolower(c);
        }
    }
    out[o] = '\0';
    free(work);
}

compat_region_t compat_region_of (const char *file_name) {
    for (const char *p = strchr(file_name, '('); p; p = strchr(p + 1, '(')) {
        const char *end = strchr(p, ')');
        if (!end) {
            break;
        }
        size_t len = (size_t) (end - p - 1);
        const char *in = p + 1;
        /* No-Intro's "(USA)", "(USA, Europe)": the first name counts; GoodTools' "(U)", "(E)", "(J)". */
        if (!strncasecmp(in, "usa", 3) || (len == 1 && toupper((unsigned char) in[0]) == 'U')) return COMPAT_REGION_USA;
        if (!strncasecmp(in, "europe", 6) || (len == 1 && toupper((unsigned char) in[0]) == 'E')) return COMPAT_REGION_EUROPE;
        if (!strncasecmp(in, "japan", 5) || (len == 1 && toupper((unsigned char) in[0]) == 'J')) return COMPAT_REGION_JAPAN;
        if (!strncasecmp(in, "world", 5)) return COMPAT_REGION_ANY;
    }
    return COMPAT_REGION_ANY;
}

static int by_key (const void *a, const void *b) {
    const compat_row_t *x = a, *y = b;
    int c = strcmp(x->key, y->key);
    if (c) {
        return c;
    }
    return (x < y) ? -1 : (x > y);    /* the list's own order among a title's rows */
}

bool compat_list_parse (compat_list_t *list, char *text) {
    memset(list, 0, sizeof(*list));
    if (!text) {
        return false;
    }
    int lines = 1;
    for (char *p = text; *p; p++) {
        lines += (*p == '\n');
    }
    size_t text_len = strlen(text);
    list->rows = malloc(sizeof(compat_row_t) * lines);
    list->keys = malloc(text_len * 3 + (size_t) lines + 1);     /* a key is at most three times its title (& as "and") */
    if (!list->rows || !list->keys) {
        free(list->rows);
        free(list->keys);
        free(text);
        memset(list, 0, sizeof(*list));
        return false;
    }
    list->text = text;
    char *keys = list->keys;
    char *line = text;
    while (line) {
        char *next = strchr(line, '\n');
        if (next) {
            *next++ = '\0';
        }
        char *s = trim(line);
        line = next;
        if (!s[0] || s[0] == '#') {
            continue;
        }
        char *field[FIELDS] = { "", "", "", "", "", "", "" };
        int count = 0;
        for (char *f = s; f && count < FIELDS; count++) {
            char *bar = strchr(f, '|');
            if (bar) {
                *bar = '\0';
            }
            field[count] = trim(f);
            f = bar ? bar + 1 : NULL;
        }
        int status = status_of(field[1]);
        int region = region_word(field[3]);
        if (!field[0][0] || status < 0 || region < 0) {
            continue;   /* no title, or a status or region this reader doesn't know */
        }
        compat_row_t *row = &list->rows[list->count];
        char key[256];
        compat_key(field[0], false, key, sizeof(key));
        if (!key[0]) {
            continue;
        }
        strcpy(keys, key);
        row->key = keys;
        keys += strlen(keys) + 1;
        row->title = field[0];
        row->note = field[2];
        row->tested_with = field[4];
        row->tested_on = field[5];
        row->by = field[6];
        row->status = (uint8_t) status;
        row->region = (uint8_t) region;
        list->count++;
    }
    qsort(list->rows, list->count, sizeof(compat_row_t), by_key);
    return true;
}

void compat_list_free (compat_list_t *list) {
    free(list->rows);
    free(list->keys);
    free(list->text);
    memset(list, 0, sizeof(*list));
}

const compat_row_t *compat_list_find (const compat_list_t *list, const char *file_name) {
    if (!list || list->count == 0) {
        return NULL;
    }
    const char *base = strrchr(file_name, '/');
    base = base ? base + 1 : file_name;
    char key[256];
    compat_key(base, true, key, sizeof(key));
    if (!key[0]) {
        return NULL;
    }
    /* The first row with this key. */
    int lo = 0, hi = list->count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (strcmp(list->rows[mid].key, key) < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo >= list->count || strcmp(list->rows[lo].key, key) != 0) {
        return NULL;
    }
    compat_region_t region = compat_region_of(base);
    const compat_row_t *any = NULL;
    for (int i = lo; i < list->count && !strcmp(list->rows[i].key, key); i++) {
        const compat_row_t *row = &list->rows[i];
        if (region != COMPAT_REGION_ANY && row->region == region) {
            return row;
        }
        if (row->region == COMPAT_REGION_ANY && !any) {
            any = row;
        }
    }
    if (any) {
        return any;
    }
    return (region == COMPAT_REGION_ANY) ? &list->rows[lo] : NULL;   /* no region tag: the title's first row */
}

const char *compat_status_name (compat_status_t status) {
    switch (status) {
        case COMPAT_WORKS: return "Works";
        case COMPAT_ISSUES: return "Issues";
        case COMPAT_BROKEN: return "Broken";
        default: return "";
    }
}
