/**
 * @file main.c
 * @brief n64usb.exe: builds, logs and pictures over the USB cable, with the
 *        N64 on and the menu running. Run it through n64usb.bat.
 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ra_bridge/sc64_link.h"
#include "card.h"

#define BUILD       "output/sc64menu.n64"
#define LOGS        "output/logs"
#define PICTURES    "output/from-n64"

/* What send_build() returns when no menu answers: nothing on the card has
   changed, and n64usb.bat goes on with deploy-sd.bat, with the N64 off. */
#define NO_MENU     (3)
#define PROBE_MS    (1500)
#define ANSWER_MS   (5000)

static FILE *log_file;

static void show_log (const char *text, uint32_t length) {
    fwrite(text, 1, length, stdout);
    fflush(stdout);
    if (log_file) {
        fwrite(text, 1, length, log_file);
        fflush(log_file);       /* Ctrl+C ends this program at any moment */
    }
}

static void show_progress (uint64_t done, uint64_t total) {
    printf("\r  %3d%%  %llu of %llu KB ", total ? (int) (done * 100 / total) : 100,
        (unsigned long long) (done / 1024), (unsigned long long) (total / 1024));
    fflush(stdout);
    if (done == total) {
        printf("\n");
    }
}

static void show_step (const char *text) {
    printf("%s...\n", text);
}

static int trouble (const char *what, int result) {
    printf("\n%s: %s\n", what, card_error(result));
    if (result == CARD_LINK && sc64_error()[0]) {
        printf("  %s\n", sc64_error());
    }
    if (result == CARD_TOO_OLD) {
        printf("  Put this build on the card once with deploy-sd.bat; after that this works.\n");
    }
    return 1;
}

static bool save (const char *path, const uint8_t *data, uint64_t size) {
    FILE *f = fopen(path, "wb");
    bool good = f && fwrite(data, 1, size, f) == size;
    if (f && fclose(f)) {
        good = false;
    }
    if (!good) {
        printf("could not write %s on the PC\n", path);
    }
    return good;
}

static int follow_log (void) {
    SYSTEMTIME now;
    char path[128];
    GetLocalTime(&now);
    CreateDirectoryA("output", NULL);
    CreateDirectoryA(LOGS, NULL);
    snprintf(path, sizeof(path), LOGS "/log-%04d%02d%02d-%02d%02d%02d.txt",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    log_file = fopen(path, "wb");
    if (!log_file) {
        printf("could not make %s\n", path);
        return 1;
    }
    printf("\nThe menu's log, all of it, goes to %s\nCtrl+C stops.\n\n", path);
    for (;;) {
        static char text[1024 * 1024];
        int type = 0;
        uint32_t length = 0;
        int got = sc64_receive_data(&type, text, sizeof(text), &length, 1000);
        if (got < 0) {
            printf("\nthe log stopped: %s\n", sc64_error());
            return 1;
        }
        if (got > 0 && type == PACKET_TEXT) {
            show_log(text, length);
        }
    }
}

static int send_build (const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        printf("%s was not found. Build it first with: make sc64\n", path);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    uint8_t *data = malloc(size > 0 ? size : 1);
    bool good = data && size > 1024 * 1024 && fread(data, 1, size, f) == (size_t) size
        && memcmp(data, "\x80\x37\x12\x40", 4) == 0;
    fclose(f);
    if (!good) {
        printf("%s is not a menu build (empty, cut short, or another kind of file)\n", path);
        free(data);
        return 1;
    }
    card_link_t link = { sc64_send_data, sc64_receive_data, NULL, PROBE_MS };
    card_entry_t menu;
    printf("Looking for the menu on the N64...\n");
    card_use(&link);
    int result = card_stat(CARD_MENU, &menu);
    link.timeout_ms = ANSWER_MS;
    card_use(&link);
    if (result == CARD_SILENT || result == CARD_TOO_OLD) {
        printf("%s\n", (result == CARD_SILENT)
            ? "No menu is answering: the N64 is off, in a game, or stuck."
            : "The menu on the N64 is too old to take a build while it runs.");
        free(data);
        return NO_MENU;
    }
    DWORD started = GetTickCount();
    result = card_send_build(data, (uint64_t) size, show_step, show_progress);
    free(data);
    if (result != CARD_OK) {
        trouble("The build was not sent", result);
        card_entry_t entry;
        int there = (result == CARD_TOO_OLD) ? CARD_OK : card_stat(CARD_MENU, &entry);
        if (there == CARD_OK) {
            printf("The card still has a menu.\n");
        } else {
            printf("I could not check the card's menu. If the N64 doesn't start, copy output\\sc64menu.n64\n"
                "to the top of the card with a card reader. The menu before is on the card as " CARD_OLD_MENU "\n");
        }
        return 1;
    }
    printf("\nDone in %.1f seconds. Press RESET on the N64 to start the new build.\n", (GetTickCount() - started) / 1000.0);
    printf("The menu before it is on the card as " CARD_OLD_MENU "\n");
    return 0;
}

static int fetch (const char *from, const char *to) {
    uint8_t *data;
    uint64_t size;
    DWORD started = GetTickCount();
    printf("%s\n", from);
    int result = card_read(from, &data, &size, show_progress);
    if (result != CARD_OK) {
        return trouble(from, result);
    }
    bool saved = save(to, data, size);
    free(data);
    if (saved) {
        printf("  saved as %s (%.1f seconds)\n", to, (GetTickCount() - started) / 1000.0);
    }
    return saved ? 0 : 1;
}

static int fetch_file (const char *path) {
    char from[512], to[600];
    if (strncmp(path, "sd:", 3) == 0) {
        path += 3;
    }
    snprintf(from, sizeof(from), "%s%s", path[0] == '/' ? "" : "/", path);
    CreateDirectoryA("output", NULL);
    CreateDirectoryA(PICTURES, NULL);
    snprintf(to, sizeof(to), PICTURES "/%s", strrchr(from, '/') + 1);
    return fetch(from, to);
}

/* The files of a folder on the card that the PC doesn't have yet. */
static int fetch_folder (const char *name) {
    char from[512], to[512], folder[300];
    card_entry_t *entries;
    int count, fetched = 0, had = 0, failed = 0;
    snprintf(folder, sizeof(folder), "/menu/%s", name);
    int result = card_list(folder, &entries, &count);
    if (result == CARD_NO_PATH || result == CARD_NO_FILE) {
        printf("%s: none on the card\n", name);
        return 0;
    }
    if (result != CARD_OK) {
        return trouble(folder, result);
    }
    CreateDirectoryA("output", NULL);
    CreateDirectoryA(PICTURES, NULL);
    snprintf(to, sizeof(to), PICTURES "/%s", name);
    CreateDirectoryA(to, NULL);
    for (int i = 0; i < count && !failed; i++) {
        if (entries[i].folder) {
            continue;
        }
        snprintf(from, sizeof(from), "%s/%s", folder, entries[i].name);
        snprintf(to, sizeof(to), PICTURES "/%s/%s", name, entries[i].name);
        WIN32_FILE_ATTRIBUTE_DATA here;
        if (GetFileAttributesExA(to, GetFileExInfoStandard, &here)
                && (((uint64_t) here.nFileSizeHigh << 32) | here.nFileSizeLow) == entries[i].size) {
            had++;
        } else if (fetch(from, to) == 0) {
            fetched++;
        } else {
            failed = 1;
        }
    }
    free(entries);
    printf("%s: %d fetched, %d already here\n", name, fetched, had);
    return failed;
}

static int help (void) {
    printf("Files over the USB cable. Leave the N64 on, with the menu showing.\n\n"
        "  n64usb build        put output\\sc64menu.n64 on the card (N64 on or off)\n"
        "  n64usb build /d     the same, then follow the menu's log\n"
        "  n64usb log          follow the menu's log and keep all of it in output\\logs\n"
        "  n64usb pictures     fetch new screenshots and clips into output\\from-n64\n"
        "  n64usb get <file>   fetch one file, like /menu/crash-log.txt\n");
    return 2;
}

int main (int argc, char **argv) {
    const char *command = (argc > 1) ? argv[1] : "";
    bool build = strcmp(command, "build") == 0, log = strcmp(command, "log") == 0;
    bool pictures = strcmp(command, "pictures") == 0, get = strcmp(command, "get") == 0 && argc == 3;
    if (!build && !log && !pictures && !get) {
        return help();
    }
    char id[5];
    if (!sc64_open(NULL)) {
        printf("%s\n", sc64_error());
        return 1;
    }
    if (!sc64_identify(id) || strcmp(id, "SCv2") != 0) {
        printf("the port %s is not a SummerCart64: %s\n", sc64_port(), sc64_error());
        sc64_close();
        return 1;
    }
    card_link_t link = { sc64_send_data, sc64_receive_data, NULL, ANSWER_MS };
    card_use(&link);

    int result = 0;
    if (build) {
        result = send_build(BUILD);
        if (result == 0 && argc > 2 && _stricmp(argv[2], "/d") == 0) {
            result = follow_log();
        }
    } else if (log) {
        result = follow_log();
    } else if (pictures) {
        result = fetch_folder("screenshots");
        result |= fetch_folder("clips");
    } else {
        result = fetch_file(argv[2]);
    }
    sc64_close();
    return result;
}
