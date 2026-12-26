#include <fatfs/ff.h>
#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#include "fonts.h"
#include "menu_options.h"
#include "safe_file.h"
#include "settings_backup.h"
#include "sound.h"
#include "ui_components.h"
#include "ui_components/constants.h"

#ifndef MENU_VERSION
#define MENU_VERSION "Unknown"
#endif

/* FatFs paths: the card without its "sd:" in front. */
#define MENU_DIR        "/menu"
#define BACKUPS_DIR     "/menu/backups"
#define KEEP            (5)
#define NAME_MAX_CHARS  (48)
#define FILES_MAX       (64)        /* files looked at in one folder */
#define PLAYERS_MAX     (8)
#define FILE_MOST       (256 * 1024)    /* a file larger than this is not one of ours */
#define MAGIC           "SS64 settings backup 1\n"

/* Ours: settings and lists (.ini, .txt) and the wallpaper; not the logs and
   reports the menu makes again, nor other menus' files (another's menu.bin). */
static bool wanted (const char *name) {
    if (!strcasecmp(name, "wallpaper.bin")) {
        return true;
    }
    const char *dot = strrchr(name, '.');
    if (!dot || (strcasecmp(dot, ".ini") && strcasecmp(dot, ".txt"))) {
        return false;
    }
    return strcasecmp(name, "log.txt") && strcasecmp(name, "crash-log.txt") && strcasecmp(name, "missingart.txt");
}

/* The names in a folder: files we keep (or, `dirs`, its folders; `ext`: files ending so). */
static int list_folder (const char *folder, bool dirs, const char *ext, char names[][NAME_MAX_CHARS + 1], int most) {
    DIR dir;
    FILINFO info;
    int n = 0;
    if (f_opendir(&dir, folder) != FR_OK) {
        return 0;
    }
    while (n < most && f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        bool is_dir = (info.fattrib & AM_DIR) != 0;
        size_t length = strlen(info.fname);
        if (info.fname[0] == '.' || is_dir != dirs || length > NAME_MAX_CHARS) {
            continue;
        }
        if (!dirs && (ext ? (length < strlen(ext) || strcasecmp(info.fname + length - strlen(ext), ext)) : !wanted(info.fname))) {
            continue;
        }
        snprintf(names[n++], NAME_MAX_CHARS + 1, "%s", info.fname);
    }
    f_closedir(&dir);
    return n;
}

/* A whole file into memory (free it); NULL if missing or too large. */
static uint8_t *read_whole (const char *path, long *size) {
    FIL in;
    if (f_open(&in, path, FA_READ) != FR_OK) {
        return NULL;
    }
    *size = (long) f_size(&in);
    uint8_t *data = (*size <= FILE_MOST) ? malloc(*size + 1) : NULL;
    UINT got = 0;
    if (data && (f_read(&in, data, *size, &got) != FR_OK || (long) got != *size)) {
        free(data);
        data = NULL;
    }
    f_close(&in);
    if (!data) {
        debugf("backup: %s left out (%ld bytes)\n", path, *size);
    }
    return data;
}

/* One file into the backup: its path from menu/, its size, then its bytes. */
static bool pack_file (FIL *out, const char *folder, const char *relative, long *bytes) {
    char path[200];
    snprintf(path, sizeof(path), "%s/%s", folder, relative);
    long size = 0;
    uint8_t *data = read_whole(path, &size);
    if (!data) {
        return false;
    }
    char head[160];
    int head_length = snprintf(head, sizeof(head), "%s\n%ld\n", relative, size);
    UINT put = 0, put_data = 0;
    bool ok = f_write(out, head, head_length, &put) == FR_OK && (int) put == head_length
        && (size == 0 || (f_write(out, data, size, &put_data) == FR_OK && (long) put_data == size));
    free(data);
    *bytes += size;
    return ok;
}

/* Pack menu/ and each player's folder; the number of files, or -1 if writing failed. */
static int pack_all_named (FIL *out, long *bytes, char names[][NAME_MAX_CHARS + 1]) {
    static char players[PLAYERS_MAX][NAME_MAX_CHARS + 1];
    int packed = 0;
    int n = list_folder(MENU_DIR, false, NULL, names, FILES_MAX);
    for (int i = 0; i < n; i++) {
        if (!pack_file(out, MENU_DIR, names[i], bytes)) {
            return -1;
        }
        packed++;
    }
    int p = list_folder(MENU_DIR "/profiles", true, NULL, players, PLAYERS_MAX);
    for (int k = 0; k < p; k++) {
        char folder[160];
        snprintf(folder, sizeof(folder), MENU_DIR "/profiles/%s", players[k]);
        n = list_folder(folder, false, NULL, names, FILES_MAX);
        for (int i = 0; i < n; i++) {
            char relative[120];
            snprintf(relative, sizeof(relative), "profiles/%s/%s", players[k], names[i]);
            if (!pack_file(out, MENU_DIR, relative, bytes)) {
                return -1;
            }
            packed++;
        }
    }
    return packed;
}

static int pack_all (FIL *out, long *bytes) {
    char (*names)[NAME_MAX_CHARS + 1] = malloc(FILES_MAX * sizeof(*names));     /* 3 KB, only while packing */
    int packed = names ? pack_all_named(out, bytes, names) : -1;
    free(names);
    return packed;
}

/* A path from a backup is only put back if it is one of ours: "name" or "profiles/<folder>/name". */
static bool safe_relative (const char *relative, char *player, size_t player_size) {
    player[0] = '\0';
    if (strstr(relative, "..") || strchr(relative, '\\') || relative[0] == '/' || relative[0] == '\0') {
        return false;
    }
    const char *name = relative;
    if (!strncmp(relative, "profiles/", 9)) {
        const char *slash = strchr(relative + 9, '/');
        if (!slash || slash == relative + 9 || (size_t) (slash - (relative + 9)) >= player_size || strchr(slash + 1, '/')) {
            return false;
        }
        snprintf(player, player_size, "%.*s", (int) (slash - (relative + 9)), relative + 9);
        name = slash + 1;
    } else if (strchr(relative, '/')) {
        return false;
    }
    return wanted(name);
}

/* Read one line from the backup (without its end); false at the end or on a fault. */
static bool read_line (FIL *in, char *line, int size) {
    int n = 0;
    char c;
    UINT got;
    while (f_read(in, &c, 1, &got) == FR_OK && got == 1) {
        if (c == '\n') {
            line[n] = '\0';
            return true;
        }
        if (n < size - 1) {
            line[n++] = c;
        }
    }
    return false;
}

/* Put every file of a backup back in menu/; the number put back. */
static int unpack_all (const char *backup, long *bytes) {
    FIL in;
    if (f_open(&in, backup, FA_READ) != FR_OK) {
        return 0;
    }
    char line[160];
    int restored = 0;
    if (!read_line(&in, line, sizeof(line)) || strncmp(line, MAGIC, strlen(MAGIC) - 1) != 0) {
        debugf("backup: %s is not a settings backup\n", backup);
        f_close(&in);
        return 0;
    }
    while (read_line(&in, line, sizeof(line))) {
        char relative[160], number[24], player[NAME_MAX_CHARS + 1];
        snprintf(relative, sizeof(relative), "%s", line);
        if (!read_line(&in, number, sizeof(number))) {
            break;
        }
        long size = atol(number);
        if (size < 0 || size > FILE_MOST) {
            break;
        }
        uint8_t *data = malloc(size + 1);
        UINT got = 0;
        if (!data || (size > 0 && (f_read(&in, data, size, &got) != FR_OK || (long) got != size))) {
            free(data);
            break;
        }
        if (safe_relative(relative, player, sizeof(player))) {
            char path[220];
            if (player[0]) {
                snprintf(path, sizeof(path), MENU_DIR "/profiles");
                f_mkdir(path);
                snprintf(path, sizeof(path), MENU_DIR "/profiles/%s", player);
                f_mkdir(path);
            }
            snprintf(path, sizeof(path), MENU_DIR "/%s", relative);
            FIL out;
            UINT put = 0;
            bool ok = f_open(&out, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
            if (ok) {
                ok = (size == 0 || (f_write(&out, data, size, &put) == FR_OK && (long) put == size));
                ok = (f_close(&out) == FR_OK) && ok;
            }
            if (ok) {
                restored++;
                *bytes += size;
            } else {
                debugf("backup: could not put back %s\n", path);
            }
        } else {
            debugf("backup: %s skipped (not one of the menu's files)\n", relative);
        }
        free(data);
    }
    f_close(&in);
    return restored;
}

/* The backups, oldest first (their names start with a number). */
static char backups[16][NAME_MAX_CHARS + 1];
static int backup_count = 0;
static bool scanned = false;

static int by_number (const void *a, const void *b) {
    return atoi((const char *) a) - atoi((const char *) b);
}

static void scan (void) {
    scanned = true;
    backup_count = list_folder(BACKUPS_DIR, false, ".bak", backups, 16);
    qsort(backups, backup_count, sizeof(backups[0]), by_number);
}

static void delete_backup (const char *name) {
    char path[120];
    snprintf(path, sizeof(path), "%s/%s", BACKUPS_DIR, name);
    f_unlink(path);
}

static void prune (void) {
    scan();
    while (backup_count > KEEP) {
        debugf("backup: removing the oldest, %s\n", backups[0]);
        delete_backup(backups[0]);
        memmove(backups[0], backups[1], (backup_count - 1) * sizeof(backups[0]));
        backup_count--;
    }
}

/* Make one; `why` goes at the end of its name ("" for one made by hand). False if there was nothing to keep. */
static bool make (const char *why, bool then_prune) {
    uint64_t started = get_ticks_ms();
    scan();
    int number = (backup_count > 0) ? atoi(backups[backup_count - 1]) + 1 : 1;
    time_t now = time(NULL);
    struct tm *t = (now > 0) ? localtime(&now) : NULL;
    char name[NAME_MAX_CHARS + 1];
    if (t && t->tm_year + 1900 >= 2020) {
        snprintf(name, sizeof(name), "%03d %04d-%02d-%02d %02d%02d%s%s.bak", number % 1000, (t->tm_year + 1900) % 10000, (t->tm_mon + 1) % 100,
            t->tm_mday % 100, t->tm_hour % 100, t->tm_min % 100, why[0] ? " " : "", why);
    } else {
        snprintf(name, sizeof(name), "%03d no date%s%s.bak", number % 1000, why[0] ? " " : "", why);
    }
    char path[120];
    snprintf(path, sizeof(path), "%s/%s", BACKUPS_DIR, name);
    f_mkdir(BACKUPS_DIR);
    FIL out;
    if (f_open(&out, path, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) {
        debugf("backup: could not make %s\n", path);
        return false;
    }
    UINT put = 0;
    long bytes = 0;
    bool ok = f_write(&out, MAGIC, strlen(MAGIC), &put) == FR_OK;
    int packed = ok ? pack_all(&out, &bytes) : -1;
    ok = (f_close(&out) == FR_OK) && packed > 0;
    if (!ok) {
        f_unlink(path);
        scan();
        debugf("backup: %s\n", (packed == 0) ? "nothing to keep yet" : "could not write it");
        return false;
    }
    if (then_prune) {
        prune();
    } else {
        scan();
    }
    debugf("backup: %s, %d files, %ld bytes in %d ms\n", name, packed, bytes, (int) (get_ticks_ms() - started));
    return true;
}

static int version_key (void) {
    uint32_t h = 2166136261u;
    for (const char *c = MENU_VERSION; *c; c++) {
        h = (h ^ (uint8_t) *c) * 16777619u;
    }
    return (int) (h & 0x7FFFFFFF) | 1;     /* never 0, the value before any backup */
}

void settings_backup_on_update (void) {
    int key = version_key();
    if (options_get(OPTION_BACKUP_VERSION) == key) {
        return;
    }
    debugf("backup: a new menu version (%s): backing up first\n", MENU_VERSION);
    make("new version", true);
    options_change(OPTION_BACKUP_VERSION, key);
    options_flush();
}

/* What a backup's name says, for people: "2026-11-30 16:42 new version". */
static const char *shown_name (const char *name) {
    static char out[NAME_MAX_CHARS + 8];
    const char *rest = name;
    while (*rest >= '0' && *rest <= '9') {
        rest++;
    }
    while (*rest == ' ') {
        rest++;
    }
    /* "2026-11-30 1642...": "2026-11-30 16:42...", without ".bak" */
    if (strlen(rest) >= 15 && rest[4] == '-' && rest[10] == ' ') {
        snprintf(out, sizeof(out), "%.13s:%s", rest, rest + 13);
    } else {
        snprintf(out, sizeof(out), "%s", rest);
    }
    char *dot = strrchr(out, '.');
    if (dot && !strcasecmp(dot, ".bak")) {
        *dot = '\0';
    }
    return out;
}

static const char *notice = NULL;   /* after Back Up Settings: how it went */

void settings_backup_now (menu_t *menu) {
    (void) menu;
    if (make("", true)) {
        notice = "Backed up.";
        sound_play_effect(SFX_SETTING);
    } else {
        notice = "Nothing was backed up.";
        sound_play_effect(SFX_ERROR);
    }
}

const char *settings_backup_newest (menu_t *menu) {
    (void) menu;
    if (!scanned) {
        scan();
    }
    return (backup_count > 0) ? shown_name(backups[backup_count - 1]) : "None yet";
}

/* ---------- Restore Backup... ---------- */

typedef enum { CLOSED, LISTING, ASKING, RESTORED, FAILED } stage_t;
static stage_t stage = CLOSED;
static int row = 0;

#define ROW_HEIGHT  (26)
#define LIST_WIDTH  (400)

void settings_backup_restore_open (menu_t *menu) {
    (void) menu;
    scan();
    stage = LISTING;
    row = backup_count - 1;     /* the newest, listed first */
}

bool settings_backup_restore_active (void) {
    return stage != CLOSED || notice != NULL;
}

static void restore (const char *name) {
    uint64_t started = get_ticks_ms();
    char chosen[NAME_MAX_CHARS + 1];
    snprintf(chosen, sizeof(chosen), "%s", name);
    make("before restore", false);     /* what is there now; pruned only after, so the chosen one stays */
    char path[120];
    snprintf(path, sizeof(path), "%s/%s", BACKUPS_DIR, chosen);
    long bytes = 0;
    int restored = unpack_all(path, &bytes);
    safe_file_freeze();     /* nothing in memory may write the old values back now */
    prune();
    debugf("backup: restored %s, %d files, %ld bytes in %d ms\n", chosen, restored, bytes, (int) (get_ticks_ms() - started));
    stage = (restored > 0) ? RESTORED : FAILED;
}

void settings_backup_restore_process (menu_t *menu) {
    if (notice) {
        if (menu->actions.enter || menu->actions.back) {
            notice = NULL;
        }
        return;
    }
    switch (stage) {
        case LISTING:
            if (backup_count == 0) {
                if (menu->actions.enter || menu->actions.back) {
                    stage = CLOSED;
                    sound_play_effect(SFX_EXIT);
                }
            } else if (menu->actions.go_up && row < backup_count - 1) {
                row++;
                sound_play_effect(SFX_CURSOR);
            } else if (menu->actions.go_down && row > 0) {
                row--;
                sound_play_effect(SFX_CURSOR);
            } else if (menu->actions.enter) {
                stage = ASKING;
                sound_play_effect(SFX_ENTER);
            } else if (menu->actions.back) {
                stage = CLOSED;
                sound_play_effect(SFX_EXIT);
            }
            break;
        case ASKING:
            if (menu->actions.enter) {
                restore(backups[row]);
                sound_play_effect(stage == RESTORED ? SFX_SETTING : SFX_ERROR);
            } else if (menu->actions.back) {
                stage = LISTING;
                sound_play_effect(SFX_EXIT);
            }
            break;
        case RESTORED:
        case FAILED:
            break;      /* only RESET from here: every save is stopped */
        default:
            break;
    }
}

void settings_backup_restore_draw (void) {
    if (notice) {
        ui_components_messagebox_draw("%s\n\nPress any button.", (char *) notice);
        return;
    }
    switch (stage) {
        case LISTING: {
            if (backup_count == 0) {
                ui_components_messagebox_draw("No backups yet.\n\nBack Up Settings makes one.\n\nPress any button.");
                break;
            }
            int height = 40 + (backup_count * ROW_HEIGHT) + 8;
            ui_components_dialog_draw(LIST_WIDTH, height);
            int x0 = DISPLAY_CENTER_X - (LIST_WIDTH / 2);
            int y0 = DISPLAY_CENTER_Y - (height / 2);
            rdpq_text_printf(&(rdpq_textparms_t) { .width = LIST_WIDTH, .height = 26, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
                .style_id = STL_GRAY }, FNT_DEFAULT, x0, y0 + 6, "Restore which backup?");
            for (int i = 0; i < backup_count; i++) {
                int b = backup_count - 1 - i;     /* newest first */
                int y = y0 + 34 + (i * ROW_HEIGHT);
                if (b == row) {
                    ui_components_box_draw(x0 + 8, y, x0 + LIST_WIDTH - 8, y + ROW_HEIGHT, CONTEXT_MENU_HIGHLIGHT_COLOR);
                }
                rdpq_text_printf(&(rdpq_textparms_t) { .width = LIST_WIDTH - 48, .height = ROW_HEIGHT, .valign = VALIGN_CENTER,
                    .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_DEFAULT, x0 + 24, y, "%s", shown_name(backups[b]));
            }
            break;
        }
        case ASKING:
            ui_components_messagebox_draw("Restore the backup from\n%s?\n\nYour settings now are backed up first, then replaced.\n\n^%02XA: Restore^00    ^%02XB: Back^00",
                (char *) shown_name(backups[row]), STL_GREEN, STL_RED);
            break;
        case RESTORED:
            ui_components_messagebox_draw("Restored.\n\nPress RESET (or switch the console off and on) to start with these settings.");
            break;
        case FAILED:
            ui_components_messagebox_draw("Nothing could be restored.\n\nPress RESET to start again.");
            break;
        default:
            break;
    }
}
