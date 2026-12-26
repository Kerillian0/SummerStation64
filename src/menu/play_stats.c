#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "grow_table.h"
#include "menu_features.h"
#include "play_stats.h"
#include "play_years.h"
#include "profiles.h"
#include "safe_file.h"

/* Not profile-aware yet. */
#define STATS_PATH  profiles_file("playstats.txt")   /* the playing profile's */
#define STATS_TMP_PATH  profiles_file("playstats.tmp")

/* 16 bytes a game in memory. When full, the game played longest ago makes way. */
#define MAX_GAMES       (512)
#define GROW_GAMES      (32)

/* Longer than this, a session ended by RESET is taken for a power-off (or a clock that jumped). */
#define LONGEST_SESSION (12 * 60 * 60)

/* A session ended by the power switch counts only if the console was back on within this. */
#define LONGEST_AFTER_POWER_OFF (4 * 60 * 60)

#define PATH_LENGTH     (256)

typedef struct {
    uint32_t key;       /* hash of the full path */
    uint32_t count;
    uint32_t last;      /* seconds since 1970, 0 = not known */
    uint32_t seconds;   /* time played */
} stat_t;

static stat_t *stats = NULL;
static int stats_room = 0;
static int stat_count = 0;

/* Each game's starts and time played per year (play_years.h): 12 bytes a
   game and year. When full, the earliest year's least-played game makes way. */
#define MAX_YEAR_ROWS   (512)    /* a game's year is a row; when full, the earliest year's least played goes */
static play_years_t years = { .rows = NULL, .count = 0, .max = 0 };     /* max: the room it has now */
static bool incomplete = false;     /* memory ran out reading the file: it is not written over */
static bool loaded = false;
static int loaded_for = 0;     /* profiles_generation() when loaded */

/* The session settled at this start, for play_stats_settled(). */
static struct {
    bool known;
    char rom[PATH_LENGTH];
    uint32_t length;
    uint32_t count;
    uint32_t seconds;
} settled;

/* The session begun at the last game start, until the menu settles it. */
static struct {
    bool open;
    uint32_t start;
    char rom[PATH_LENGTH];
} session;

static uint32_t path_hash (const char *path) {
    uint32_t hash = 2166136261u;
    while (*path) {
        hash = (hash ^ (uint8_t) *path++) * 16777619u;
    }
    return hash;
}

static bool stats_grow (void) {
    return grow_table(&stats, &stats_room, stat_count, GROW_GAMES, MAX_GAMES, sizeof(stat_t));
}

/* Room for one more game's year. False only when memory ran out: a table at its largest makes room by itself. */
static bool years_grow (void) {
    return grow_table(&years.rows, &years.max, years.count, GROW_GAMES, MAX_YEAR_ROWS, sizeof(play_year_t))
        || years.max >= MAX_YEAR_ROWS;
}

/* The row for this game and year, made if there is none; NULL if there is no memory for it. */
static play_year_t *year_row_for (uint32_t key, int year) {
    play_year_t *y = play_years_find(&years, key, year);
    return (y || !years_grow()) ? y : play_years_add(&years, key, year);
}

/* One game per line: hash in hex, times started, time of the last start,
   seconds played (missing in files from before). Then each game's years,
   "y <hash> <year> <starts> <seconds>" (play_years.h; none in files from
   before, so years count from then). The open session, if any, on a line of
   its own: "session <start> <game path>" (a first build also wrote the
   save's path and a tab before the game's). */
static void load (void) {
    if (loaded && loaded_for == profiles_generation()) {
        return;
    }
    loaded = true;
    loaded_for = profiles_generation();   /* another player: forget the last one's */
    stat_count = 0;
    years.count = 0;
    session.open = false;
    incomplete = false;

    /* If power was cut between remove and rename, the temp file is the good copy. */
    FILE *f = fopen(STATS_PATH, "r");
    if (!f) {
        f = fopen(STATS_TMP_PATH, "r");
    }
    if (!f) {
        return;
    }

    char line[(PATH_LENGTH * 2) + 32];
    while (fgets(line, sizeof(line), f)) {
        unsigned long key, count, last, seconds = 0, start;
        int used = 0;
        play_year_t year_row;
        if (play_years_parse(line, &year_row)) {
            if (years_grow()) {
                play_years_load_row(&years, &year_row);
            } else {
                incomplete = true;
            }
        } else if (sscanf(line, "session %lu %n", &start, &used) == 1 && used > 0) {
            line[strcspn(line, "\r\n")] = '\0';
            char *tab = strchr(&line[used], '\t');
            session.open = true;
            session.start = (uint32_t) start;
            snprintf(session.rom, sizeof(session.rom), "%s", tab ? tab + 1 : &line[used]);
        } else if (stat_count < MAX_GAMES && sscanf(line, "%lx %lu %lu %lu", &key, &count, &last, &seconds) >= 3) {
            if (!stats_grow()) {
                incomplete = true;
                continue;
            }
            stats[stat_count].key = (uint32_t) key;
            stats[stat_count].count = (uint32_t) count;
            stats[stat_count].last = (uint32_t) last;
            stats[stat_count].seconds = (uint32_t) seconds;
            stat_count++;
        }
    }
    fclose(f);
    if (years.count > 0) {
        int list[8];
        int n = play_years_list(&years, list, 8);
        debugf("play stats: %d games, %d game years (%d to %d)\n", stat_count, years.count, list[n - 1], list[0]);
    }
}

/* Written to a temporary file first, so a power cut can't leave half a file. */
static void save (void) {
    if (incomplete) {
        debugf("play stats: not all read (no memory), so the file is left as it is\n");
        return;
    }
    FILE *f = fopen(STATS_TMP_PATH, "w");
    if (!f) {
        debugf("play stats: could not write %s\n", STATS_TMP_PATH);
        return;
    }
    for (int i = 0; i < stat_count; i++) {
        fprintf(f, "%08lx %lu %lu %lu\n", (unsigned long) stats[i].key, (unsigned long) stats[i].count,
            (unsigned long) stats[i].last, (unsigned long) stats[i].seconds);
    }
    char line[48];
    for (int i = 0; i < years.count; i++) {
        play_years_format(&years.rows[i], line, sizeof(line));
        fputs(line, f);
    }
    if (session.open) {
        fprintf(f, "session %lu %s\n", (unsigned long) session.start, session.rom);
    }
    bool ok = (fclose(f) == 0);

    if (!ok || !safe_file_replace(STATS_TMP_PATH, STATS_PATH)) {
        debugf("play stats: could not replace %s\n", STATS_PATH);
    }
}

static stat_t *find (uint32_t key) {
    for (int i = 0; i < stat_count; i++) {
        if (stats[i].key == key) {
            return &stats[i];
        }
    }
    return NULL;
}

void play_stats_record (const char *rom_path, time_t now) {
    if (!rom_path || !features_enabled(FEATURE_PLAY_STATS)) {
        return;
    }
    load();

    uint32_t key = path_hash(rom_path);
    stat_t *s = find(key);

    if (!s) {
        if (stat_count < MAX_GAMES) {
            if (!stats_grow()) {
                debugf("play stats: no memory to count %s\n", rom_path);
                return;
            }
            s = &stats[stat_count++];
        } else {
            /* Full: reuse the entry that was played longest ago. */
            s = &stats[0];
            for (int i = 1; i < stat_count; i++) {
                if (stats[i].last < s->last) {
                    s = &stats[i];
                }
            }
        }
        play_years_forget(&years, s->key);     /* an entry made over: its years were another game's */
        s->key = key;
        s->count = 0;
        s->last = 0;
        s->seconds = 0;
    }

    s->count++;
    if (now > 0) {
        s->last = (uint32_t) now;
    }
    int year = play_years_of((long) now);
    play_year_t *y = year ? year_row_for(key, year) : NULL;     /* no clock: the year isn't known */
    if (y && y->starts < 0xFFFF) {
        y->starts++;
    }

    /* A session left open (the menu never got to settle it) is dropped. */
    session.open = (now > 0 && strlen(rom_path) < PATH_LENGTH);
    if (session.open) {
        session.start = (uint32_t) now;
        snprintf(session.rom, sizeof(session.rom), "%s", rom_path);
    }

    save();
}

void play_stats_settle (bool power_on) {
    load();
    if (!session.open) {
        return;
    }
    session.open = false;
    time_t now = time(NULL);
    long length = (now > 0) ? (long) (now - (time_t) session.start) : -1;
    long most = power_on ? LONGEST_AFTER_POWER_OFF : LONGEST_SESSION;

    stat_t *s = find(path_hash(session.rom));
    if (s && length > 0 && length <= most && features_enabled(FEATURE_PLAY_STATS)) {
        s->seconds += (uint32_t) length;
        int year = play_years_of((long) session.start);    /* the year it was started in */
        play_year_t *y = year ? year_row_for(s->key, year) : NULL;
        if (y) {
            y->seconds += (uint32_t) length;
        }
        settled.known = true;
        snprintf(settled.rom, sizeof(settled.rom), "%s", session.rom);
        settled.length = (uint32_t) length;
        settled.count = s->count;
        settled.seconds = s->seconds;
        debugf("time played: %s, %ld min (%s), %lu min in all\n", session.rom, length / 60,
            power_on ? "power switch, back on soon" : "reset", (unsigned long) (s->seconds / 60));
    } else {
        debugf("time played: %s, session of %ld min not counted (%s)\n", session.rom, length / 60,
            power_on ? "power switch, off over 4 hours" : "no clock, or over 12 hours");
    }
    save();
}

bool play_stats_settled (const char **rom_path, uint32_t *length, uint32_t *count, uint32_t *seconds) {
    if (!settled.known) {
        return false;
    }
    *rom_path = settled.rom;
    *length = settled.length;
    *count = settled.count;
    *seconds = settled.seconds;
    return true;
}

void play_stats_totals (uint32_t *seconds, int *games) {
    load();
    *seconds = 0;
    *games = 0;
    for (int i = 0; i < stat_count; i++) {
        *seconds += stats[i].seconds;
        if (stats[i].count > 0) {
            (*games)++;
        }
    }
}

uint32_t play_stats_seconds (const char *rom_path) {
    if (!rom_path) {
        return 0;
    }
    load();
    stat_t *s = find(path_hash(rom_path));
    return s ? s->seconds : 0;
}

int play_stats_get (const char *rom_path, time_t *last) {
    if (last) {
        *last = 0;
    }
    if (!rom_path) {
        return 0;
    }
    load();

    stat_t *s = find(path_hash(rom_path));
    if (!s) {
        return 0;
    }
    if (last) {
        *last = (time_t) s->last;
    }
    return (int) s->count;
}

void play_stats_rename (const char *old_path, const char *new_path) {
    load();
    stat_t *s = find(path_hash(old_path));
    if (s && !find(path_hash(new_path))) {
        play_years_rekey(&years, s->key, path_hash(new_path));
        s->key = path_hash(new_path);
        save();
    }
}

int play_stats_years (int *list, int max) {
    load();
    return play_years_list(&years, list, max);
}

bool play_stats_year_get (const char *rom_path, int year, uint32_t *starts, uint32_t *seconds) {
    *starts = 0;
    *seconds = 0;
    if (!rom_path) {
        return false;
    }
    load();
    play_year_t *y = play_years_find(&years, path_hash(rom_path), year);
    if (!y) {
        return false;
    }
    *starts = y->starts;
    *seconds = y->seconds;
    return true;
}

void play_stats_year_totals (int year, uint32_t *seconds, uint32_t *starts, int *games) {
    load();
    play_years_totals(&years, year, seconds, starts, games);
}
