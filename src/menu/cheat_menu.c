/**
 * @file cheat_menu.c
 * @brief A game's cheats, for Game info's Cheats tab (see cheat_menu.h).
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libdragon.h>

#include "cheat_menu.h"
#include "cheat_ready.h"
#include "path.h"
#include "rom_info.h"
#include "safe_file.h"
#include "utils/fs.h"

#define FILE_MAX        (64 * 1024)     /* a cheat file larger than this is not opened */
#define CHEATS_MAX      (128)
#define NAME_LENGTH     (48)

static bool loaded = false;         /* the list is read, for the Cheats tab */
static bool changed = false;
static char file_path[256];
static char *text = NULL;           /* the file as read, one line each, '\0' at each line end */
static char **lines = NULL;         /* each line's start */
static int line_count = 0;
static struct cheat {
    int first;                      /* its first line */
    int count;                      /* its lines (the named one and those under it) */
    bool on;
    char name[NAME_LENGTH];
} *cheats = NULL;                   /* CHEATS_MAX of them, only while the tab shows them (7.5 KB) */
static int cheat_count = 0;

/* A file's path with another ending: "sd:/N64/Game.z64" -> "sd:/N64/Game.datel". */
static bool path_with (const char *rom_path, const char *ending, char *out, size_t size) {
    path_t *p = path_create(rom_path);
    path_ext_replace(p, (char *) ending);
    snprintf(out, size, "%s", path_get(p));
    path_free(p);
    return file_exists(out);
}

bool cheat_menu_available (const char *rom_path) {
    char p[256];
    return path_with(rom_path, "datel", p, sizeof(p)) || path_with(rom_path, "datel.txt", p, sizeof(p));
}

/* A code line: 8 hex digits, a space (or colon), 4 hex digits; `name` gets what follows. */
static bool code_line (const char *s, const char **name) {
    for (int i = 0; i < 8; i++) {
        if (!isxdigit((unsigned char) s[i])) return false;
    }
    s += 8;
    while (*s == ' ' || *s == ':' || *s == '-' || *s == '\t') s++;
    for (int i = 0; i < 4; i++) {
        if (!isxdigit((unsigned char) s[i])) return false;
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

static void forget (void) {
    free(text);
    free(lines);
    free(cheats);
    text = NULL;
    lines = NULL;
    cheats = NULL;
    line_count = 0;
    cheat_count = 0;
}

static bool read_file (void) {
    FILE *f = fopen(file_path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > FILE_MAX) {
        fclose(f);
        return false;
    }
    text = malloc(size + 1);
    lines = malloc(sizeof(char *) * (size / 2 + 2));
    cheats = malloc(sizeof(struct cheat) * CHEATS_MAX);
    bool ok = text && lines && cheats && fread(text, 1, size, f) == (size_t) size;
    fclose(f);
    if (!ok) {
        forget();
        return false;
    }
    text[size] = '\0';
    for (char *s = text; *s; ) {
        lines[line_count++] = s;
        char *end = s + strcspn(s, "\r\n");
        if (*end == '\r' && end[1] == '\n') { *end = '\0'; s = end + 2; }
        else if (*end) { *end = '\0'; s = end + 1; }
        else s = end;
    }
    /* Cheats: a code line with a name starts one; nameless code lines join it. */
    for (int i = 0; i < line_count; i++) {
        bool off;
        const char *name;
        if (!code_line(code_part(lines[i], &off), &name)) {
            continue;
        }
        if (name[0] || cheat_count == 0 || cheats[cheat_count - 1].first + cheats[cheat_count - 1].count != i) {
            if (cheat_count >= CHEATS_MAX) break;
            cheats[cheat_count].first = i;
            cheats[cheat_count].count = 1;
            cheats[cheat_count].on = !off;
            snprintf(cheats[cheat_count].name, NAME_LENGTH, "%s", name[0] ? name : "Cheat");
            cheat_count++;
        } else {
            cheats[cheat_count - 1].count++;
        }
    }
    return true;
}

static bool write_file (void) {
    char temp[260];
    snprintf(temp, sizeof(temp), "%s.tmp", file_path);
    FILE *f = fopen(temp, "w");
    if (!f) return false;
    int c = 0;
    for (int i = 0; i < line_count; i++) {
        while (c < cheat_count && i >= cheats[c].first + cheats[c].count) c++;
        bool in = (c < cheat_count && i >= cheats[c].first);
        if (in) {
            bool off;
            const char *code = code_part(lines[i], &off);
            fprintf(f, "%s%s\n", cheats[c].on ? "" : ": ", code);
        } else {
            fprintf(f, "%s\n", lines[i]);
        }
    }
    bool ok = (fclose(f) == 0);
    return ok && safe_file_replace(temp, file_path);
}

static int on_count (void) {
    int n = 0;
    for (int i = 0; i < cheat_count; i++) n += cheats[i].on ? 1 : 0;
    return n;
}

int cheat_menu_tab_open (menu_t *menu) {
    if (loaded) {
        return cheat_count;
    }
    forget();
    const char *rom = path_get(menu->load.rom_path);
    if (!path_with(rom, "datel", file_path, sizeof(file_path)) && !path_with(rom, "datel.txt", file_path, sizeof(file_path))) {
        return 0;
    }
    if (!read_file()) {
        debugf("cheats: could not read %s\n", file_path);
        return 0;
    }
    if (cheat_count == 0) {
        forget();
        return 0;
    }
    loaded = true;
    changed = false;
    debugf("cheats: %s, %d of %d on\n", file_path, on_count(), cheat_count);
    return cheat_count;
}

int cheat_menu_tab_count (void) {
    return loaded ? cheat_count : 0;
}

int cheat_menu_tab_on_count (void) {
    return loaded ? on_count() : 0;
}

const char *cheat_menu_tab_name (int i) {
    return (loaded && i >= 0 && i < cheat_count) ? cheats[i].name : "";
}

bool cheat_menu_tab_on (int i) {
    return loaded && i >= 0 && i < cheat_count && cheats[i].on;
}

void cheat_menu_tab_switch (int i) {
    if (loaded && i >= 0 && i < cheat_count) {
        cheats[i].on = !cheats[i].on;
        changed = true;
    }
}

void cheat_menu_tab_close (menu_t *menu) {
    if (!loaded) {
        return;
    }
    loaded = false;
    if (changed) {
        if (write_file()) {
            debugf("cheats: saved %s, %d of %d on\n", file_path, on_count(), cheat_count);
        } else {
            debugf("cheats: could not save %s\n", file_path);
        }
        cheat_ready_forget();   /* read again when the game starts */
        /* Any cheat on: Use Cheats on (it needs the Expansion Pak); none: off. */
        bool want = on_count() > 0 && is_memory_expanded();
        if (menu->load.rom_info.settings.cheats_enabled != want) {
            rom_config_setting_set_cheats(menu->load.rom_path, &menu->load.rom_info, want);
            menu->browser.reload = true;
        }
    }
    forget();
}
