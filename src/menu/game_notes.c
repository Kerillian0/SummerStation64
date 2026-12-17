/**
 * @file game_notes.c
 * @brief A player's own notes on their games (see game_notes.h).
 */

#include <stdio.h>
#include <string.h>

#include <libdragon.h>

#include "game_notes.h"
#include "profiles.h"
#include "safe_file.h"

#define NOTES_PATH      profiles_file("notes.txt")     /* the playing profile's */
#define NOTES_TMP_PATH  profiles_file("notes.tmp")
#define LINE_MAX_BYTES  (640)   /* a path (up to ~400) + a time + a note */

/* The last game asked about, so changing tabs doesn't read the card again. */
static char cached_name[400];
static char cached_note[GAME_NOTES_MAX + 1];
static time_t cached_when = 0;
static bool cached = false;
static int cached_for = 0;      /* profiles_generation() then */

/* "sd:/N64(US)/Game.z64" -> "N64(US)/Game.z64"; other names as they are. */
static const char *from_top (const char *path) {
    const char *colon = strstr(path, ":/");
    return colon ? colon + 2 : path;
}

/* If power was cut between remove and rename, the temp file is the good copy. */
static FILE *open_notes (void) {
    FILE *f = fopen(NOTES_PATH, "r");
    if (!f) {
        f = fopen(NOTES_TMP_PATH, "r");
    }
    return f;
}

/* Read the file a line at a time; `line` is the next line, cut at its end. False at the end. */
static bool next_line (FILE *f, char *line, bool *header) {
    while (fgets(line, LINE_MAX_BYTES, f)) {
        size_t n = strcspn(line, "\r\n");
        bool whole = line[n] != '\0' || feof(f);
        line[n] = '\0';
        if (!whole) {
            /* Too long for a note line: skip the rest of it. */
            int c;
            while ((c = fgetc(f)) != EOF && c != '\n') { }
            continue;
        }
        if (!*header) {
            *header = (strcmp(line, GAME_NOTES_HEADER) == 0);
            if (!*header) {
                return false;   /* not a file the menu wrote */
            }
            continue;
        }
        return true;
    }
    return false;
}

static void remember (const char *name, const char *note, time_t when) {
    snprintf(cached_name, sizeof(cached_name), "%s", name);
    snprintf(cached_note, sizeof(cached_note), "%s", note);
    cached_when = when;
    cached = true;
    cached_for = profiles_generation();
}

bool game_notes_get (const char *path, char *note, size_t size, time_t *saved) {
    if (size) note[0] = '\0';
    if (saved) *saved = 0;
    if (!path) {
        return false;
    }
    const char *name = from_top(path);
    if (!(cached && cached_for == profiles_generation() && strcmp(cached_name, name) == 0)) {
        remember(name, "", 0);
        FILE *f = open_notes();
        if (f) {
            static char line[LINE_MAX_BYTES];
            bool header = false;
            while (next_line(f, line, &header)) {
                char *n, *t;
                long long when;
                if (game_notes_line_split(line, &n, &when, &t) && strcmp(n, name) == 0) {
                    remember(name, t, (time_t) when);
                    break;
                }
            }
            fclose(f);
        }
    }
    if (size) snprintf(note, size, "%s", cached_note);
    if (saved) *saved = cached_when;
    return cached_note[0] != '\0';
}

/* Write the file again, the game `old_name`'s line left out, then `new_name`'s
   (if a note is given) at the end. Through a temp file, so a power cut
   can't leave half a file. */
static bool rewrite (const char *old_name, const char *new_name, const char *note, time_t when) {
    FILE *in = open_notes();
    FILE *out = fopen(NOTES_TMP_PATH, "w");
    if (!out) {
        if (in) fclose(in);
        debugf("game notes: could not write %s\n", NOTES_TMP_PATH);
        return false;
    }
    fprintf(out, "%s\n", GAME_NOTES_HEADER);
    int kept = 0;
    if (in) {
        static char line[LINE_MAX_BYTES], copy[LINE_MAX_BYTES];
        bool header = false;
        while (next_line(in, line, &header)) {
            snprintf(copy, sizeof(copy), "%s", line);
            char *n, *t;
            long long w;
            if (!game_notes_line_split(copy, &n, &w, &t) || strcmp(n, old_name) == 0) {
                continue;
            }
            fprintf(out, "%s\n", line);
            kept++;
        }
        fclose(in);
    }
    if (note && note[0]) {
        fprintf(out, "%s\t%lld\t%s\n", new_name, (long long) when, note);
        kept++;
    }
    bool ok = (fclose(out) == 0) && safe_file_replace(NOTES_TMP_PATH, NOTES_PATH);
    debugf("game notes: %s %s, %d notes kept\n", ok ? "saved" : "could not save", NOTES_PATH, kept);
    return ok;
}

bool game_notes_set (const char *path, const char *note, time_t now) {
    if (!path) {
        return false;
    }
    char clean[GAME_NOTES_MAX + 1];
    snprintf(clean, sizeof(clean), "%s", note ? note : "");
    game_notes_clean(clean);
    const char *name = from_top(path);
    time_t when = (now > 0) ? now : 0;
    if (!clean[0] && !game_notes_get(path, NULL, 0, NULL)) {
        return true;    /* nothing there, nothing to take away */
    }
    if (!rewrite(name, name, clean, when)) {
        cached = false;
        return false;
    }
    remember(name, clean, clean[0] ? when : 0);
    return true;
}

void game_notes_rename (const char *old_path, const char *new_path) {
    char note[GAME_NOTES_MAX + 1];
    time_t when;
    if (!old_path || !new_path || !game_notes_get(old_path, note, sizeof(note), &when)) {
        return;
    }
    rewrite(from_top(old_path), from_top(new_path), note, when);
    cached = false;
}
