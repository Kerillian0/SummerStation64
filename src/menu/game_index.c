/**
 * @file game_index.c
 * @brief A remembered list of which file is which game.
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <libdragon.h>

#include "game_index.h"
#include "folder_index.h"
#include "grow_table.h"
#include "hack_games.h"
#include "key_table.h"
#include "safe_file.h"

#define INDEX_PATH      "sd:/menu/gameindex.txt"
#define INDEX_TMP_PATH  "sd:/menu/gameindex.tmp"
#define INDEX_HEADER    "gameindex 2"   /* 2: each line has the day the game was first seen, after its date */
#define INDEX_HEADER_1  "gameindex 1"
#define INDEX_WIDE      " wide"         /* after the header: written by a menu that keeps MAX_GAMES, not OLD_MAX_GAMES */
#define INDEX_FILLING   " filling"      /* ... and the games on the card haven't all been noted yet */
#define OLD_MAX_GAMES   (768)       /* what menus up to v0.7 kept */
#define MAX_GAMES       (4096)      /* 20 bytes each and 4 to 8 to find it by, for as many as there are games, plus 3.5 KB for developers' names; the oldest notes are written over after that */
#define GROW_GAMES      (64)

#define FLAG_FACTS      (1 << 0)
#define FLAG_NEEDS      (1 << 1)
#define FLAG_LIKES      (1 << 2)
#define FLAG_SAVES      (1 << 3)
#define FLAG_DETAILS    (1 << 4)    /* the metadata pack was asked for this game's date */
#define FLAG_MAKER      (1 << 5)    /* ... and for its developer */

/* A note's paks: GAME_INDEX_PAK_... bits, and this one once they were looked
   for. Lists saved before then have none, so those games are looked up again. */
#define PAKS_KNOWN      (1 << 7)

/* Developers' names are kept once each; a game's note holds the number of
   its developer. About 120 different ones in a full metadata pack. */
#define MAX_MAKERS      (224)
#define MAKER_TEXT      (3072)
#define MAKER_LINE      (64)        /* the most of a name on a line of the file */

typedef struct {
    uint32_t key;       /* made from the file's full path; 0 = empty */
    uint32_t size;      /* the file's size, 0 if it was not known */
    char code[4];
    int8_t players;
    uint8_t flags;
    uint16_t date;      /* release date (see GAME_INDEX_DATE), 0 if not known */
    uint8_t maker;      /* which developer (1 = the first name kept), 0 if not known */
    uint8_t paks;       /* accessories (see PAKS_KNOWN); fits a spare byte, so a note is still 20 bytes */
    uint16_t added;     /* the day it was first seen (see today()), 0 = before the menu noted that; fits the last spare bytes */
} note_t;

static char maker_text[MAKER_TEXT];
static uint16_t maker_at[MAX_MAKERS];
static int maker_count = 0;
static int maker_text_used = 0;

/* The number for this developer's name, keeping the name if it is new.
   0 if there is no name or no room left. */
static uint8_t maker_number (const char *name) {
    if (!name || !name[0]) {
        return 0;
    }
    for (int i = 0; i < maker_count; i++) {
        if (strcasecmp(&maker_text[maker_at[i]], name) == 0) {
            return (uint8_t) (i + 1);
        }
    }
    int length = (int) strlen(name) + 1;
    if (maker_count >= MAX_MAKERS || maker_text_used + length > MAKER_TEXT) {
        return 0;
    }
    maker_at[maker_count] = (uint16_t) maker_text_used;
    memcpy(&maker_text[maker_text_used], name, length);
    maker_text_used += length;
    return (uint8_t) (++maker_count);
}

/* Spaces and line ends off both ends, in place. */
static char *trimmed (char *text) {
    while (*text == ' ' || *text == '\t') {
        text++;
    }
    int length = (int) strlen(text);
    while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r' || text[length - 1] == '\n')) {
        text[--length] = '\0';
    }
    return text;
}

static note_t *notes = NULL;
static key_table_t rows = { 0 };    /* finds a note by its key */
static int notes_room = 0;
static bool incomplete = false;     /* memory ran out reading the file: it is not written over */
static int count = 0;
static int next = 0;        /* where the next new note goes once the list is full */
static bool loaded = false;
static bool dirty = false;
static game_index_entry_t answer;

/* No list on the card at start, or one that hadn't got round to every game:
   the games noted now were there already, so none of them counts as newly
   added. Stays so until the menu starts again. */
static bool fresh = false;

/* Not every game on the card has been noted yet (game_index_filled()). Kept
   in the file, so the console can be switched off halfway. */
static bool filling = false;

/* Today as days since 2000-01-01, 0 if the clock isn't set (before 2020). */
static uint16_t today (void) {
    time_t now = time(NULL);
    if (now < 1577836800) {
        return 0;
    }
    return (uint16_t) ((now - 946684800) / 86400);
}

static uint32_t path_key (const char *path) {
    uint32_t h = 2166136261u;
    for (const unsigned char *c = (const unsigned char *) path; *c; c++) {
        h = (h ^ *c) * 16777619u;
    }
    return h ? h : 1;
}

static bool code_ok (const char *code) {
    for (int i = 0; i < 4; i++) {
        if (!isalnum((unsigned char) code[i])) {
            return false;
        }
    }
    return true;
}

/* Homebrew tools often leave the code's last place blank ("NED "), and some
   homebrew has no proper code at all, which the list can't keep: the first
   is kept with a 0 there, the second as NED0. Both still read as homebrew,
   whose art goes by title. */
static const char *kept_code (const char *code, char *fixed) {
    if (!game_index_is_homebrew(code)) {
        return code;
    }
    if (!(code[1] == 'E' && code[2] == 'D')) {
        memcpy(fixed, "NED0", 4);
        return fixed;
    }
    for (int i = 0; i < 4; i++) {
        fixed[i] = isalnum((unsigned char) code[i]) ? code[i] : '0';
    }
    return fixed;
}

static void load (void) {
    if (loaded) {
        return;
    }
    loaded = true;

    /* If power was cut between remove and rename, the temp file is the good copy. */
    bool from_tmp = false;
    FILE *f = fopen(INDEX_PATH, "r");
    if (!f) {
        f = fopen(INDEX_TMP_PATH, "r");
        from_tmp = true;
    }
    if (!f) {
        fresh = true;
        filling = true;
        return;
    }

    uint64_t began = get_ticks_ms();
    char line[128];
    bool wide = false;
    bool version_2 = false;
    if (fgets(line, sizeof(line), f) && ((version_2 = (strncmp(line, INDEX_HEADER, strlen(INDEX_HEADER)) == 0))
                                         || strncmp(line, INDEX_HEADER_1, strlen(INDEX_HEADER_1)) == 0)) {
        wide = (strstr(line, INDEX_WIDE) != NULL);
        filling = (strstr(line, INDEX_FILLING) != NULL);
        while (count < MAX_GAMES && fgets(line, sizeof(line), f)) {
            if (!grow_table(&notes, &notes_room, count, GROW_GAMES, MAX_GAMES, sizeof(note_t))) {
                incomplete = true;
                debugf("game index: no memory after %d games, the file is left as it is\n", count);
                break;
            }
            unsigned long key, size;
            char code[8];
            int players, flags;
            unsigned int date = 0;      /* lines saved before dates were noted have none */
            unsigned int added = 0;     /* version 1 lines: from before the day was noted */
            int used = 0;               /* the developer's name, if any, is the rest of the line */
            int got = version_2
                ? sscanf(line, "%lx %lu %4s %d %d %u %u%n", &key, &size, code, &players, &flags, &date, &added, &used)
                : sscanf(line, "%lx %lu %4s %d %d %u%n", &key, &size, code, &players, &flags, &date, &used);
            if (got >= 5 && key != 0 && strlen(code) == 4 && code_ok(code)) {
                note_t *n = &notes[count++];
                n->key = (uint32_t) key;
                n->size = (uint32_t) size;
                memcpy(n->code, code, 4);
                n->players = (int8_t) players;
                n->flags = (uint8_t) flags;
                n->paks = (uint8_t) (flags >> 8);     /* saved in the flags' second byte */
                n->date = (uint16_t) date;
                n->added = (uint16_t) added;
                n->maker = (used > 0) ? maker_number(trimmed(line + used)) : 0;
            }
        }
    }
    fclose(f);
    next = count % MAX_GAMES;
    key_table_build(&rows, notes, sizeof(note_t), count);
    if (!wide && count >= OLD_MAX_GAMES - 8) {
        /* Full, from a menu that kept fewer: it forgot games and then took
           them for new ones, so its days can't be trusted. All count as old,
           and so do the games it had no room for. */
        for (int i = 0; i < count; i++) {
            notes[i].added = 0;
        }
        filling = true;
        dirty = true;
        debugf("game index: was full, every game on the card now counts as old\n");
    }
    filling |= from_tmp;    /* it may stop halfway (the card's very first save): what it lacks isn't new */
    fresh = filling;
    int dated = 0;
    for (int i = 0; i < count; i++) {
        dated += notes[i].added ? 1 : 0;
    }
    debugf("game index: %d games remembered (%s%s) in %d ms, %d with the day first seen, today is day %u\n",
        count, version_2 ? "version 2" : "version 1", filling ? ", not all games yet" : "", (int) (get_ticks_ms() - began),
        dated, (unsigned int) today());
}

/* A note with this key; one of another size (the file was replaced) only if `any_size`. */
static note_t *find_note (uint32_t key, int64_t size, bool any_size) {
    int step = 0, row;
    while ((row = key_table_find(&rows, notes, sizeof(note_t), count, key, &step)) >= 0) {
        note_t *n = &notes[row];
        if (any_size || size <= 0 || n->size == 0 || n->size == (uint32_t) size) {
            return n;
        }
    }
    return NULL;
}

static note_t *find (uint32_t key, int64_t size) {
    return find_note(key, size, false);
}

/* The note for this file: the one it has, or a fresh one. */
static note_t *note_for (const char *path, int64_t size) {
    load();
    uint32_t key = path_key(path);

    note_t *known = find(key, size);
    if (known) {
        return known;
    }
    known = find_note(key, size, true);
    if (known) {
        unsigned long was = (unsigned long) known->size;
        memset(known, 0, sizeof(note_t));   /* replaced file: start again */
        known->key = key;
        known->added = fresh ? 0 : today();
        debugf("game index: %s changed size (%lu, was noted at %lu), noted again (day %u)\n", path,
            (unsigned long) size, was, (unsigned int) known->added);
        return known;
    }

    note_t *n;
    bool added_row = false, written_over = false;
    if (count < MAX_GAMES && grow_table(&notes, &notes_room, count, GROW_GAMES, MAX_GAMES, sizeof(note_t))) {
        n = &notes[count++];
        added_row = true;
    } else if (count < MAX_GAMES) {
        static note_t spare;    /* no memory for it: not kept, looked up again next time */
        n = &spare;
    } else {
        n = &notes[next];
        next = (next + 1) % MAX_GAMES;
        written_over = true;
    }
    memset(n, 0, sizeof(note_t));
    n->key = key;
    n->added = fresh ? 0 : today();     /* a game that wasn't on the card before */
    if (added_row) {
        key_table_added(&rows, notes, sizeof(note_t), count);
    } else if (written_over) {
        key_table_build(&rows, notes, sizeof(note_t), count);
    }
    if (!fresh) {       /* a whole library's first notes would push everything else out of the log */
        debugf("game index: first seen %s (day %u)\n", path, (unsigned int) n->added);
    }
    return n;
}

const game_index_entry_t *game_index_find (const char *path, int64_t size) {
    load();
    note_t *n = find(path_key(path), size);
    if (!n || !code_ok(n->code)) {
        return NULL;
    }
    /* A hack given a code of its own since it was noted: learn it again under that code. */
    char own[4];
    if (hack_games_code(path, size, own) && memcmp(own, n->code, 4) != 0) {
        memcpy(n->code, own, 4);
        n->flags &= ~(FLAG_FACTS | FLAG_DETAILS | FLAG_MAKER);
        n->paks &= ~PAKS_KNOWN;
        dirty = true;
    }
    memcpy(answer.code, n->code, 4);
    answer.has_facts = (n->flags & FLAG_FACTS) && (n->paks & PAKS_KNOWN);
    answer.players = n->players;
    answer.needs_expansion = (n->flags & FLAG_NEEDS) != 0;
    answer.likes_expansion = (n->flags & FLAG_LIKES) != 0;
    answer.saves = (n->flags & FLAG_SAVES) != 0;
    answer.paks = n->paks & ~PAKS_KNOWN;
    answer.has_details = (n->flags & FLAG_DETAILS) && (n->flags & FLAG_MAKER);
    answer.date = n->date;
    answer.developer = (n->maker > 0 && n->maker <= maker_count) ? &maker_text[maker_at[n->maker - 1]] : NULL;
    return &answer;
}

int game_index_added_days (const char *path, int64_t size) {
    load();
    uint16_t now = today();
    if (!now) {
        return -1;
    }
    note_t *n = find(path_key(path), size);
    if (!n) {
        return fresh ? -1 : 0;  /* not noted yet: it has only just turned up */
    }
    if (!n->added) {
        return -1;
    }
    return (now > n->added) ? (now - n->added) : 0;
}

void game_index_set_code (const char *path, int64_t size, const char *code) {
    char fixed[4];
    code = kept_code(code, fixed);
    if (!code_ok(code)) {
        return;
    }
    note_t *n = note_for(path, size);
    if (memcmp(n->code, code, 4) == 0 && (n->size != 0 || size <= 0)) {
        return;     /* nothing new */
    }
    memcpy(n->code, code, 4);
    if (size > 0) {
        n->size = (uint32_t) size;
    }
    dirty = true;
}

void game_index_set_facts (const char *path, int64_t size, const char *code, int players, bool needs_expansion, bool likes_expansion, bool saves, uint8_t paks) {
    char fixed[4];
    code = kept_code(code, fixed);
    if (!code_ok(code)) {
        return;
    }
    note_t *n = note_for(path, size);
    memcpy(n->code, code, 4);
    if (size > 0) {
        n->size = (uint32_t) size;
    }
    n->players = (int8_t) players;
    n->flags = (n->flags & (FLAG_DETAILS | FLAG_MAKER)) | FLAG_FACTS | (needs_expansion ? FLAG_NEEDS : 0) | (likes_expansion ? FLAG_LIKES : 0) | (saves ? FLAG_SAVES : 0);
    n->paks = PAKS_KNOWN | paks;
    dirty = true;
}

void game_index_set_details (const char *path, int64_t size, uint16_t date, const char *developer) {
    note_t *n = note_for(path, size);
    uint8_t maker = maker_number(developer);
    uint8_t looked = FLAG_DETAILS | FLAG_MAKER;
    if ((n->flags & looked) == looked && n->date == date && n->maker == maker) {
        return;     /* nothing new */
    }
    n->flags |= looked;
    n->date = date;
    n->maker = maker;
    dirty = true;
}

/* If the line is "key = value", the value with the spaces round it removed. */
static char *line_value (char *line, const char *key) {
    while (*line == ' ' || *line == '\t') {
        line++;
    }
    size_t length = strlen(key);
    if (strncmp(line, key, length) != 0) {
        return NULL;
    }
    line += length;
    while (*line == ' ' || *line == '\t') {
        line++;
    }
    return (*line == '=') ? trimmed(line + 1) : NULL;
}

void game_index_read_details (const char *metadata_ini, uint16_t *date, char *developer) {
    *date = 0;
    developer[0] = '\0';

    FILE *f = fopen(metadata_ini, "r");
    if (!f) {
        return;
    }
    /* Only two lines are wanted, so the file is not parsed in full. */
    bool have_date = false;
    bool have_developer = false;
    char line[160];
    while (!(have_date && have_developer) && fgets(line, sizeof(line), f)) {
        char *value;
        if ((value = line_value(line, "release-date"))) {
            int year, month, day;
            if (sscanf(value, "%d-%d-%d", &year, &month, &day) == 3 &&
                year >= 1981 && year <= 2107 && month >= 1 && month <= 12 && day >= 1 && day <= 31) {
                *date = GAME_INDEX_DATE(year, month, day);
            }
            have_date = true;
        } else if ((value = line_value(line, "author"))) {
            /* "Developer | Publisher": keep the developer. */
            char *bar = strchr(value, '|');
            if (bar) {
                *bar = '\0';
            }
            int length = 0;
            for (unsigned char *ch = (unsigned char *) value; *ch && length < GAME_INDEX_DEVELOPER_LENGTH - 1; ch++) {
                if (ch[0] == 0xC2 && ch[1] == 0xA0) {   /* a no-break space, which some entries use */
                    developer[length++] = ' ';
                    ch++;
                } else {
                    developer[length++] = (char) *ch;
                }
            }
            developer[length] = '\0';
            char *tidy = trimmed(developer);
            memmove(developer, tidy, strlen(tidy) + 1);
            have_developer = true;
        } else if (line[0] == '[' && strncmp(line, "[meta]", 6) != 0) {
            break;      /* past the section they live in */
        }
    }
    fclose(f);
}

#define ROM_HEADER_SIZE     (0x40)
#define ROM_TITLE_OFFSET    (0x20)
#define ROM_CODE_OFFSET     (0x3B)

/* ROM dumps come in three byte orders; put the header back in the native one. */
static void fix_header_byte_order (uint8_t *h) {
    if (h[0] == 0x37 && h[1] == 0x80) {         /* byte swapped (.v64) */
        for (int i = 0; i < ROM_HEADER_SIZE; i += 2) {
            uint8_t t = h[i]; h[i] = h[i + 1]; h[i + 1] = t;
        }
    } else if (h[0] == 0x40 && h[1] == 0x12) {  /* little endian (.n64) */
        for (int i = 0; i < ROM_HEADER_SIZE; i += 4) {
            uint8_t t = h[i]; h[i] = h[i + 3]; h[i + 3] = t;
            t = h[i + 1]; h[i + 1] = h[i + 2]; h[i + 2] = t;
        }
    }
}

bool game_index_read_header (const char *path, char *code, char *title) {
    uint8_t header[ROM_HEADER_SIZE];
    if (!folder_index_read(path, header, sizeof(header))) {    /* without searching a big folder (folder_index.h) */
        FILE *f = fopen(path, "rb");
        if (!f) {
            return false;
        }
        size_t read = fread(header, 1, sizeof(header), f);
        fclose(f);
        if (read != sizeof(header)) {
            return false;
        }
    }
    fix_header_byte_order(header);
    memcpy(title, &header[ROM_TITLE_OFFSET], GAME_INDEX_TITLE_LENGTH);
    title[GAME_INDEX_TITLE_LENGTH] = '\0';
    memcpy(code, &header[ROM_CODE_OFFSET], 4);
    hack_games_code(path, 0, code);     /* a hack with a code of its own (hacks.txt) */
    return true;
}

void game_index_filled (void) {
    load();
    if (filling) {
        filling = false;    /* `fresh` stays: folders added in this session were on the card already */
        dirty = true;
        debugf("game index: every game on the card is noted, later ones count as new from the next start\n");
    }
}

bool game_index_changed (void) {
    return dirty;
}

/* The save under way: a few lines a frame while the player is idle, or all
   of it at once. To a temporary file first, so a power cut can't leave half
   a file. Notes changed meanwhile are written by the save after it. */
#define SAVE_STEP_MS    (5)
#define SAVE_BUFFER     (8 * 1024)      /* the card is quicker with large pieces */
static struct {
    FILE *f;            /* NULL: no save under way */
    char *buffer;
    int at;             /* the line to write next */
    int steps;
    uint64_t spent, longest;
} saving;

/* A number's digits, returning where they end. Much quicker than fprintf(), which took most of a save's time. */
static char *put_number (char *out, uint32_t value) {
    char digits[10];
    int length = 0;
    do {
        digits[length++] = (char) ('0' + (value % 10));
        value /= 10;
    } while (value);
    while (length > 0) {
        *out++ = digits[--length];
    }
    return out;
}

/* "key size code players flags date added developer", as load() reads it. */
static void write_note (FILE *f, const note_t *n) {
    char line[48 + MAKER_LINE];
    char *out = line;
    for (int shift = 28; shift >= 0; shift -= 4) {
        *out++ = "0123456789abcdef"[(n->key >> shift) & 15];
    }
    *out++ = ' ';
    out = put_number(out, n->size);
    *out++ = ' ';
    memcpy(out, n->code, 4);
    out += 4;
    *out++ = ' ';
    if (n->players < 0) {
        *out++ = '-';
    }
    out = put_number(out, (uint32_t) (n->players < 0 ? -n->players : n->players));
    *out++ = ' ';
    out = put_number(out, n->flags | ((uint32_t) n->paks << 8));
    *out++ = ' ';
    out = put_number(out, n->date);
    *out++ = ' ';
    out = put_number(out, n->added);
    if (n->maker > 0 && n->maker <= maker_count) {
        const char *maker = &maker_text[maker_at[n->maker - 1]];
        size_t length = strnlen(maker, MAKER_LINE);
        *out++ = ' ';
        memcpy(out, maker, length);
        out += length;
    }
    *out++ = '\n';
    fwrite(line, 1, out - line, f);
}

static bool save_begin (void) {
    dirty = false;
    if (incomplete) {
        return false;
    }
    memset(&saving, 0, sizeof(saving));
    saving.f = fopen(INDEX_TMP_PATH, "w");
    if (!saving.f) {
        debugf("game index: could not write %s\n", INDEX_TMP_PATH);
        return false;
    }
    saving.buffer = malloc(SAVE_BUFFER);
    if (saving.buffer) {
        setvbuf(saving.f, saving.buffer, _IOFBF, SAVE_BUFFER);
    }
    fprintf(saving.f, "%s%s%s\n", INDEX_HEADER, INDEX_WIDE, filling ? INDEX_FILLING : "");
    return true;
}

/* Write on for this long (0: to the end), and put the file in place after its last line. */
static void save_step (uint64_t most_ms) {
    uint64_t began = get_ticks_ms();
    bool written = false;
    while (saving.at < count) {
        /* the oldest first: they make way first */
        const note_t *n = &notes[(count == MAX_GAMES) ? (next + saving.at) % MAX_GAMES : saving.at];
        if (n->key != 0 && code_ok(n->code)) {
            write_note(saving.f, n);
        }
        saving.at++;
        written = true;
        if (most_ms && (saving.at % 8) == 0 && (get_ticks_ms() - began) >= most_ms) {
            break;
        }
    }
    bool last = (saving.at >= count) && !(most_ms && written);     /* closing the file has a frame of its own */
    bool ok = true;
    if (last) {
        ok = !ferror(saving.f);
        ok = (fclose(saving.f) == 0) && ok;
        saving.f = NULL;
        free(saving.buffer);
        saving.buffer = NULL;
        ok = ok && safe_file_replace(INDEX_TMP_PATH, INDEX_PATH);
    }
    uint64_t took = get_ticks_ms() - began;
    saving.steps++;
    saving.spent += took;
    saving.longest = (took > saving.longest) ? took : saving.longest;
    if (!ok) {
        debugf("game index: could not save %s\n", INDEX_PATH);
    } else if (last) {
        debugf("game index: saved %d games in %d ms, %d steps, the longest %d ms\n", count, (int) saving.spent, saving.steps, (int) saving.longest);
    }
}

bool game_index_saving (void) {
    return saving.f != NULL;
}

void game_index_save_idle (void) {
    if (saving.f || (dirty && save_begin())) {
        save_step(SAVE_STEP_MS);
    }
}

void game_index_flush (void) {
    if (saving.f) {
        save_step(0);       /* begun while idle: the rest of it now */
    }
    if (dirty && save_begin()) {
        save_step(0);
    }
}

void game_index_rename (const char *old_path, const char *new_path, int64_t size) {
    load();
    note_t *n = find(path_key(old_path), size);
    if (n && !find(path_key(new_path), size)) {
        n->key = path_key(new_path);
        key_table_build(&rows, notes, sizeof(note_t), count);
        dirty = true;
        game_index_flush();
    }
}
