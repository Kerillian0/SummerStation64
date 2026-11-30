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
#define PROFILES_DIR    "/menu/profiles"
#define BACKUPS_DIR     "/menu/backups"
#define KEEP            (5)
#define NAME_MAX_CHARS  (48)
#define FILES_MAX       (64)        /* files looked at in one folder */
#define FILE_MOST       (256 * 1024)    /* a file larger than this is not one of ours */

static bool wanted (const char *name) {
    const char *dot = strrchr(name, '.');
    if (!dot || (strcasecmp(dot, ".ini") && strcasecmp(dot, ".txt") && strcasecmp(dot, ".bin"))) {
        return false;
    }
    /* Logs and reports the menu makes again by itself. */
    return strcasecmp(name, "log.txt") && strcasecmp(name, "crash-log.txt") && strcasecmp(name, "missingart.txt");
}

/* The names in a folder: files we keep, or (dirs) its folders. */
static int list_folder (const char *folder, bool dirs, char names[][NAME_MAX_CHARS + 1], int most) {
    DIR dir;
    FILINFO info;
    int n = 0;
    if (f_opendir(&dir, folder) != FR_OK) {
        return 0;
    }
    while (n < most && f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        bool is_dir = (info.fattrib & AM_DIR) != 0;
        if (info.fname[0] == '.' || is_dir != dirs || strlen(info.fname) > NAME_MAX_CHARS || (!dirs && !wanted(info.fname))) {
            continue;
        }
        snprintf(names[n++], NAME_MAX_CHARS + 1, "%s", info.fname);
    }
    f_closedir(&dir);
    return n;
}

/* Copy one file whole. `safely`: through a temp file swapped in (restoring over files in use). */
static long copy_file (const char *from, const char *to, bool safely) {
    FIL in, out;
    if (f_open(&in, from, FA_READ) != FR_OK) {
        return -1;
    }
    long size = (long) f_size(&in);
    uint8_t *data = (size > 0 && size <= FILE_MOST) ? malloc(size) : NULL;
    UINT got = 0;
    bool ok = (size == 0) || (data && f_read(&in, data, size, &got) == FR_OK && (long) got == size);
    f_close(&in);
    char temp[200];
    snprintf(temp, sizeof(temp), "%s%s", to, safely ? ".rst" : "");
    if (ok) {
        UINT put = 0;
        ok = f_open(&out, temp, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
        if (ok) {
            ok = (size == 0 || (f_write(&out, data, size, &put) == FR_OK && (long) put == size));
            ok = (f_close(&out) == FR_OK) && ok;
        }
    }
    free(data);
    if (ok && safely) {
        FRESULT gone = f_unlink(to);
        ok = (gone == FR_OK || gone == FR_NO_FILE) && f_rename(temp, to) == FR_OK;
    }
    if (!ok) {
        debugf("backup: could not copy %s to %s (%ld bytes)\n", from, to, size);
    }
    return ok ? size : -1;
}

/* Copy our files from one folder to another; the number copied (bytes added to *bytes). */
static int copy_folder (const char *from, const char *to, bool safely, long *bytes) {
    static char names[FILES_MAX][NAME_MAX_CHARS + 1];
    int n = list_folder(from, false, names, FILES_MAX);
    int copied = 0;
    for (int i = 0; i < n; i++) {
        char a[200], b[200];
        snprintf(a, sizeof(a), "%s/%s", from, names[i]);
        snprintf(b, sizeof(b), "%s/%s", to, names[i]);
        long size = copy_file(a, b, safely);
        if (size >= 0) {
            copied++;
            *bytes += size;
        }
    }
    return copied;
}

/* Copy menu/ and each player's folder (top: the menu folder or a backup) into another such place. */
static int copy_all (const char *from_top, const char *to_top, bool safely, long *bytes) {
    int copied = copy_folder(from_top, to_top, safely, bytes);
    char from_profiles[160], to_profiles[160];
    snprintf(from_profiles, sizeof(from_profiles), "%s/profiles", from_top);
    snprintf(to_profiles, sizeof(to_profiles), "%s/profiles", to_top);
    static char players[8][NAME_MAX_CHARS + 1];
    int n = list_folder(from_profiles, true, players, 8);
    if (n > 0) {
        f_mkdir(to_profiles);
    }
    for (int i = 0; i < n; i++) {
        char a[200], b[200];
        snprintf(a, sizeof(a), "%s/%s", from_profiles, players[i]);
        snprintf(b, sizeof(b), "%s/%s", to_profiles, players[i]);
        f_mkdir(b);
        copied += copy_folder(a, b, safely, bytes);
    }
    return copied;
}

/* Delete a backup: its files, its players' folders, then itself. */
static void delete_backup (const char *name) {
    char top[160], profiles[200];
    snprintf(top, sizeof(top), "%s/%s", BACKUPS_DIR, name);
    snprintf(profiles, sizeof(profiles), "%s/profiles", top);
    static char names[FILES_MAX][NAME_MAX_CHARS + 1];
    static char players[8][NAME_MAX_CHARS + 1];
    int p = list_folder(profiles, true, players, 8);
    for (int i = 0; i < p; i++) {
        char folder[260];
        snprintf(folder, sizeof(folder), "%s/%s", profiles, players[i]);
        int n = list_folder(folder, false, names, FILES_MAX);
        for (int k = 0; k < n; k++) {
            char file[320];
            snprintf(file, sizeof(file), "%s/%s", folder, names[k]);
            f_unlink(file);
        }
        f_unlink(folder);
    }
    f_unlink(profiles);
    int n = list_folder(top, false, names, FILES_MAX);
    for (int k = 0; k < n; k++) {
        char file[260];
        snprintf(file, sizeof(file), "%s/%s", top, names[k]);
        f_unlink(file);
    }
    if (f_unlink(top) != FR_OK) {
        debugf("backup: %s not removed (something else is in it)\n", top);
    }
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
    backup_count = list_folder(BACKUPS_DIR, true, backups, 16);
    qsort(backups, backup_count, sizeof(backups[0]), by_number);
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
        snprintf(name, sizeof(name), "%03d %04d-%02d-%02d %02d%02d%s%s", number % 1000, (t->tm_year + 1900) % 10000, (t->tm_mon + 1) % 100,
            t->tm_mday % 100, t->tm_hour % 100, t->tm_min % 100, why[0] ? " " : "", why);
    } else {
        snprintf(name, sizeof(name), "%03d no date%s%s", number % 1000, why[0] ? " " : "", why);
    }
    char top[160];
    snprintf(top, sizeof(top), "%s/%s", BACKUPS_DIR, name);
    f_mkdir(BACKUPS_DIR);
    if (f_mkdir(top) != FR_OK) {
        debugf("backup: could not make %s\n", top);
        return false;
    }
    long bytes = 0;
    int copied = copy_all(MENU_DIR, top, false, &bytes);
    if (copied == 0) {
        delete_backup(name);
        scan();
        debugf("backup: nothing to keep yet\n");
        return false;
    }
    if (then_prune) {
        prune();
    } else {
        scan();
    }
    debugf("backup: %s, %d files, %ld bytes in %d ms\n", name, copied, bytes, (int) (get_ticks_ms() - started));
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
    /* "2026-11-30 1642..." -> "2026-11-30 16:42..." */
    if (strlen(rest) >= 15 && rest[4] == '-' && rest[10] == ' ') {
        snprintf(out, sizeof(out), "%.13s:%s", rest, rest + 13);
    } else {
        snprintf(out, sizeof(out), "%s", rest);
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
    char top[160];
    snprintf(top, sizeof(top), "%s/%s", BACKUPS_DIR, chosen);
    long bytes = 0;
    int copied = copy_all(top, MENU_DIR, true, &bytes);
    safe_file_freeze();     /* nothing in memory may write the old values back now */
    prune();
    debugf("backup: restored %s, %d files, %ld bytes in %d ms\n", chosen, copied, bytes, (int) (get_ticks_ms() - started));
    stage = (copied > 0) ? RESTORED : FAILED;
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
