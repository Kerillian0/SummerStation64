/**
 * @file games_filter.c
 * @brief Shows only one region's games, or only 64DD disks, on the Games tab,
 *        and only homebrew on the Homebrew tab.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <libdragon.h>

#include "assistant.h"
#include "game_index.h"
#include "games_filter.h"
#include "game_marks.h"
#include "games_folders.h"
#include "path.h"
#include "menu_options.h"
#include "region_pick.h"
#include "collections.h"
#include "game_data.h"
#include "party.h"
#include "play_stats.h"
#include "game_status.h"
#include "menu_features.h"
#include "retro.h"
#include "retro_compat.h"
#include "folder_index.h"
#include "rom_hacks.h"
#include "simple_mode.h"
#include "sort_order.h"

typedef enum {
    FILTER_ALL,
    FILTER_USA,
    FILTER_JAPAN,
    FILTER_EUROPE,
    FILTER_64DD,
    FILTER_HACKS,
    FILTER_PARTY,               /* games for at least as many players as there are controllers (party.h): not a mark */
    FILTER_NEVER_PLAYED,        /* games never started (play_stats.h), each version on its own; marked when the list loads */
    FILTER_PLAYING,             /* the status marks (game_status.h), each version on its own */
    FILTER_BEATEN,
    FILTER_COMPLETE,
    FILTER_BACKLOG,
    FILTER_STEPS,               /* C-up / C-down step through the ones above */
    FILTER_HOMEBREW = FILTER_STEPS,     /* the Homebrew tab's shelf */
    FILTER_COLLECTION,                  /* the Collections tab's shelf: one collection (collections.h), not a mark */
    FILTER_RETRO,                       /* the Retro tab's shelf: emulator games, one system or all (retro.h) */
    FILTER_FOLDER,                      /* a folder tab's shelf (tabs.h): every game in one folder, not a mark */
    FILTER_COUNT
} filter_t;

static const char *names[FILTER_COUNT] = { "All", "USA", "Japan", "Europe", "64DD", "Hacks", "Party", "Never Played",
    "Playing", "Beaten", "100%", "Backlog", "Homebrew", "Collection", "Retro", "Folder" };
#define STATUS_BITS     ((1u << FILTER_PLAYING) | (1u << FILTER_BEATEN) | (1u << FILTER_COMPLETE) | (1u << FILTER_BACKLOG))
static int status_generation = -1;  /* game_status_generation() the marks were worked out for */
static int collection = -1;     /* the collection the Collections tab shows, by its number (collections_id()) */
static retro_system_t retro_step = RETRO_OTHER;     /* on the Retro shelf: RETRO_OTHER for all, else one system */

/* Which filters a game belongs to, one bit each (bit FILTER_ALL always set). */
static uint32_t *marks = NULL;   /* indexed by entry->index, the order the folder was read in */
static int marks_count = 0;
static int list_loads = 0;      /* goes up each time the marks are made for a newly read list */
static uint8_t *players = NULL;     /* by entry->index: how many can play it at once (0 not known) */
static int party = 0;               /* the controllers the Party step was worked out for */
static int total = 0;           /* entries in the list, shown and hidden */

/* Game Versions: Grouped. Files sharing a game code (an original, its hacks
   and copies of it) show as one cover; the others are folded under it. */
#define MARK_FOLDED     (1u << 15)   /* in marks: folded under another file's cover (after the filters' own bits) */
static int16_t *group = NULL;       /* by entry->index: the index of its cover's file, or -1 */

/* Region Copies: One Cover. A game's copies from other regions (the same
   first three letters of the code) show under All as one cover, chosen by
   region_pick. Hacks are never folded this way. */
#define MARK_REGION_FOLDED  (1u << 16)   /* in marks: folded under another region's cover */
static int16_t *rgroup = NULL;      /* by entry->index: the index of its cover's file, or -1 */

/* Folder tabs (tabs.h). A folder that is a tab but not one of the Games
   folders is read with them; its games show on their own tab only (and in
   the player's collections), not on Games, its steps or the other shelves. */
#define MARK_TAB_ONLY   (1u << 17)
static int tab_only_from = 0x7FFF;  /* entries read from here on (by entry->index) came from such folders */
static char folder_prefix[160];     /* the folder tab showing: "Utilities/" as the list's names begin */

const char *games_filter_versions_name (int choice) {
    static const char *versions_names[GAME_VERSIONS_COUNT] = { "Separate", "Grouped" };
    return (choice >= 0 && choice < GAME_VERSIONS_COUNT) ? versions_names[choice] : "";
}

const char *games_filter_homebrew_name (int choice) {
    static const char *homebrew_names[HOMEBREW_ON_GAMES_COUNT] = { "Show", "Hide" };
    return (choice >= 0 && choice < HOMEBREW_ON_GAMES_COUNT) ? homebrew_names[choice] : "";
}

/* Whether folded files are left out for this filter: with Grouped on, except
   on the Hacks step, which shows every hack. */
static bool folding (filter_t f) {
    return f != FILTER_HACKS && f != FILTER_FOLDER     /* a folder tab shows each of its files */ && f != FILTER_NEVER_PLAYED && !(STATUS_BITS & (1u << f))
        && options_get(OPTION_GAME_VERSIONS) == GAME_VERSIONS_GROUPED;   /* those steps show each version on its own */
}
static filter_t current = FILTER_ALL;

/* Whether other regions' copies are left out for this filter: under All, and in a collection. */
static bool region_folding (filter_t f) {
    return (f == FILTER_ALL || f == FILTER_COLLECTION) && options_get(OPTION_REGION_COPIES) != REGION_COPIES_SEPARATE;
}
static filter_t stepped = FILTER_ALL;   /* the Games tab's step, kept while the shelf shows */
static bool shelf = false;              /* the Homebrew or Retro tab is showing */
static int (*stock_compare) (const void *, const void *) = NULL;   /* the browser's own sort, for the Type order */

static uint8_t from_code_letter (char c) {
    switch (toupper((unsigned char) c)) {
        case 'E': case 'N': return 1 << FILTER_USA;              /* USA, Canada */
        case 'J': return 1 << FILTER_JAPAN;
        case 'P': case 'D': case 'F': case 'I': case 'S': case 'U':
        case 'X': case 'Y': case 'H': case 'W': case 'L':
            return 1 << FILTER_EUROPE;                          /* PAL countries */
        case 'A': return (1 << FILTER_USA) | (1 << FILTER_JAPAN) | (1 << FILTER_EUROPE);
        default: return 0;
    }
}

/* Tags in brackets: "(U)", "(J)", "(E)", "(JU)", "(USA)", "(Japan)", "(Europe)", "(PAL)". */
static uint8_t from_file_name (const char *name) {
    uint8_t found = 0;
    const char *open = name;
    while ((open = strchr(open, '(')) != NULL) {
        const char *close = strchr(open, ')');
        if (!close) {
            break;
        }
        int length = (int) (close - open - 1);
        char tag[24];
        if (length > 0 && length < (int) sizeof(tag)) {
            memcpy(tag, open + 1, length);
            tag[length] = '\0';
            if (!strcasecmp(tag, "USA") || !strcasecmp(tag, "US")) found |= 1 << FILTER_USA;
            else if (!strcasecmp(tag, "Japan") || !strcasecmp(tag, "JP")) found |= 1 << FILTER_JAPAN;
            else if (!strcasecmp(tag, "Europe") || !strcasecmp(tag, "EU") || !strcasecmp(tag, "PAL")
                  || !strcasecmp(tag, "Germany") || !strcasecmp(tag, "France") || !strcasecmp(tag, "Spain")
                  || !strcasecmp(tag, "Italy") || !strcasecmp(tag, "UK") || !strcasecmp(tag, "Australia")) found |= 1 << FILTER_EUROPE;
            else if (length <= 3) {
                /* GoodN64 style: one letter per region, "JU" for both. */
                bool letters = true;
                for (int i = 0; i < length; i++) letters = letters && isupper((unsigned char) tag[i]);
                for (int i = 0; letters && i < length; i++) {
                    char c = tag[i];
                    if (c == 'U') found |= 1 << FILTER_USA;
                    else if (c == 'J') found |= 1 << FILTER_JAPAN;
                    else if (c == 'E' || c == 'G' || c == 'F' || c == 'S' || c == 'I' || c == 'A') found |= 1 << FILTER_EUROPE;
                }
            }
        }
        open = close + 1;
    }
    return found;
}

static uint32_t classify (menu_t *menu, entry_t *e) {
    uint32_t m = 1 << FILTER_ALL;
    if (e->type == ENTRY_TYPE_DISK) {
        return m | (1 << FILTER_64DD);
    }
    if (e->type == ENTRY_TYPE_EMULATOR) {
        return 1 << FILTER_RETRO;   /* under All only with Retro on Games (matches()) */
    }
    if (e->type != ENTRY_TYPE_ROM) {
        return m;
    }
    path_t *path = path_clone_push(menu->browser.directory, e->name);
    const game_index_entry_t *known = game_index_find(path_get(path), e->size);
    path_free(path);
    if (known && game_index_is_homebrew(known->code)) {
        return m | (1 << FILTER_HOMEBREW) | from_file_name(e->name);  /* its code's last letter says nothing */
    }
    uint8_t region = known ? from_code_letter(known->code[3]) : 0;
    if (!region) {
        region = from_file_name(e->name);
    }
    return m | region;
}

/* Never Played: games (cartridges and disks) never started, by play_stats.
   Worked out when the list loads: starting a game restarts the menu, so it
   can't change while the list is shown. */
static void note_never_played (menu_t *menu) {
    for (int i = 0; i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        if (e->index < 0 || e->index >= marks_count || !(marks[e->index] & (1 << FILTER_ALL))
            || (e->type != ENTRY_TYPE_ROM && e->type != ENTRY_TYPE_DISK)) {
            continue;
        }
        path_t *path = path_clone_push(menu->browser.directory, e->name);
        if (play_stats_get(path_get(path), NULL) == 0) {
            marks[e->index] |= 1 << FILTER_NEVER_PLAYED;
        }
        path_free(path);
    }
}

/* The status marks (game_status.h), each file its own. Worked out when the
   list loads, and again when a status changes (games_filter_status_check()). */
static void note_status (menu_t *menu) {
    status_generation = game_status_generation();
    for (int i = 0; i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        if (e->index < 0 || e->index >= marks_count) {
            continue;
        }
        marks[e->index] &= ~STATUS_BITS;
        if (e->type != ENTRY_TYPE_ROM && e->type != ENTRY_TYPE_DISK && e->type != ENTRY_TYPE_EMULATOR) {
            continue;
        }
        path_t *path = path_clone_push(menu->browser.directory, e->name);
        switch (game_status_get(path_get(path))) {
            case GAME_STATUS_PLAYING: marks[e->index] |= 1u << FILTER_PLAYING; break;
            case GAME_STATUS_BEATEN: marks[e->index] |= 1u << FILTER_BEATEN; break;
            case GAME_STATUS_COMPLETE: marks[e->index] |= 1u << FILTER_COMPLETE; break;
            case GAME_STATUS_BACKLOG: marks[e->index] |= 1u << FILTER_BACKLOG; break;
            default: break;
        }
        path_free(path);
    }
}

/* How many can play each game, from the built-in table, else the game list. */
static void note_players (menu_t *menu) {
    for (int i = 0; players && i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        if (e->index < 0 || e->index >= marks_count) {
            continue;
        }
        players[e->index] = 0;
        if (e->type != ENTRY_TYPE_ROM) {
            continue;
        }
        path_t *path = path_clone_push(menu->browser.directory, e->name);
        const game_index_entry_t *known = game_index_find(path_get(path), e->size);
        path_free(path);
        if (known && !game_index_is_homebrew(known->code)) {
            const game_data_t *data = game_data_find(known->code);
            players[e->index] = (data && data->players) ? data->players : known->players;
        }
    }
}

static bool matches (const entry_t *e, filter_t f) {
    if (e->index >= 0 && e->index < marks_count && (marks[e->index] & MARK_TAB_ONLY) && f != FILTER_FOLDER && f != FILTER_COLLECTION) {
        return false;   /* a folder tab's own game */
    }
    if (f == FILTER_FOLDER) {
        return e->index >= 0 && e->index < marks_count && folder_prefix[0]
            && strncasecmp(e->name, folder_prefix, strlen(folder_prefix)) == 0;
    }
    if (f == FILTER_HOMEBREW && e->index >= 0 && e->index < marks_count && (marks[e->index] & (1 << FILTER_HACKS))) {
        return false;   /* a hack without a proper code is still a hack, not homebrew */
    }
    if (f == FILTER_RETRO && e->index >= 0 && e->index < marks_count && retro_step != RETRO_OTHER && retro_system(e->name) != retro_step) {
        return false;   /* another system's game */
    }
    if (f < FILTER_STEPS && f != FILTER_HACKS && e->index >= 0 && e->index < marks_count
        && options_get(OPTION_HACKS_ON_GAMES) == HACKS_ON_GAMES_HIDE && (marks[e->index] & (1 << FILTER_HACKS))) {
        return false;   /* hacks kept to the Hacks tab and the Hacks step */
    }
    if (f < FILTER_STEPS && e->index >= 0 && e->index < marks_count && options_get(OPTION_HOMEBREW_ON_GAMES) == HOMEBREW_ON_GAMES_HIDE
        && (marks[e->index] & ((1 << FILTER_HOMEBREW) | (1 << FILTER_HACKS))) == (1 << FILTER_HOMEBREW)) {
        return false;   /* homebrew kept to the Homebrew tab (a hack stays) */
    }
    bool in = (f == FILTER_COLLECTION) ? (collections_has(collection, e))
            : (f == FILTER_PARTY) ? (players && party >= 2 && e->index >= 0 && e->index < marks_count && players[e->index] >= party)
            : ((marks[e->index] & (1 << f)) != 0)
              || (f == FILTER_ALL && e->type == ENTRY_TYPE_EMULATOR && options_get(OPTION_RETRO_ON_GAMES) == HOMEBREW_ON_GAMES_SHOW);   /* retro games on the Games tab too */
    if (f == FILTER_COLLECTION && simple_mode_list()) {
        return in;      /* Simple Mode's ticked games: exactly those, no copy folded under another's cover */
    }
    return e->index >= 0 && e->index < marks_count && in
        && !((marks[e->index] & MARK_FOLDED) && folding(f))
        && !((marks[e->index] & MARK_REGION_FOLDED) && region_folding(f));
}

static int count_for (menu_t *menu, filter_t f) {
    int n = 0;
    for (int i = 0; i < total; i++) {
        n += matches(&menu->browser.list[i], f) ? 1 : 0;
    }
    return n;
}

/* Put the games that match first and show only those (sorted, if asked). */
static void apply (menu_t *menu, bool sort) {
    entry_t *list = menu->browser.list;
    int shown = 0;
    for (int i = 0; i < total; i++) {
        if (matches(&list[i], current)) {
            entry_t keep = list[i];
            list[i] = list[shown];
            list[shown] = keep;
            shown++;
        }
    }
    menu->browser.entries = shown;
    if (sort && stock_compare) {
        sort_order_apply(menu, stock_compare);
    }
}

/* Which games are hacks of others (rom_hacks.h): told from the file names
   and from games sharing a code in the remembered game list. The working
   lists are given back at once. */
/* Two copies whose codes share their first three letters are one game
   unless the game list knows both developers and they differ: Duke Nukem:
   Zero Hour (NDZE, Eurocom) and Dezaemon 3D (NDZJ, Athena) are not. One
   holding the other ("Nintendo", "Nintendo EAD") counts as the same. Names
   can't tell, being in each region's own language. */
static bool same_developer (const char *a, const char *b) {
    if (!a || !b || !a[0] || !b[0]) {
        return true;
    }
    size_t la = strlen(a), lb = strlen(b);
    const char *shorter = (la <= lb) ? a : b, *longer = (la <= lb) ? b : a;
    return strncasecmp(shorter, longer, strlen(shorter)) == 0;
}

game_kind_t games_filter_decide (const char *name, bool homebrew_code, bool found_hack) {
    bool hack = found_hack || games_folders_entry_in_hacks(name);
    bool homebrew = homebrew_code;
    int hack_mark = game_marks_get(GAME_MARK_HACK, name);
    int homebrew_mark = game_marks_get(GAME_MARK_HOMEBREW, name);
    if (hack_mark > 0) {
        return GAME_KIND_HACK;          /* the player's own word first */
    }
    if (homebrew_mark > 0) {
        return GAME_KIND_HOMEBREW;
    }
    if (hack_mark < 0) {
        hack = false;
    }
    if (homebrew_mark < 0) {
        homebrew = false;
    } else if (games_folders_entry_in_homebrew(name)) {
        return GAME_KIND_HOMEBREW;      /* a homebrew folder, over hack folders and the finder */
    }
    return hack ? GAME_KIND_HACK : (homebrew ? GAME_KIND_HOMEBREW : GAME_KIND_GAME);
}

static void mark_hacks (menu_t *menu) {
    const char **names = malloc(total * sizeof(char *));
    const char **developers = calloc(total, sizeof(char *));
    char (*codes)[4] = calloc(total, 4);
    bool *is_rom = malloc(total * sizeof(bool));
    bool *hack = malloc(total * sizeof(bool));
    long long *sizes = malloc(total * sizeof(long long));
    if (names && developers && codes && is_rom && hack && sizes) {
        for (int i = 0; i < total; i++) {
            entry_t *e = &menu->browser.list[i];
            names[i] = entry_file_name(e->name);
            is_rom[i] = (e->type == ENTRY_TYPE_ROM);
            sizes[i] = e->size;
            if (is_rom[i]) {
                path_t *path = path_clone_push(menu->browser.directory, e->name);
                const game_index_entry_t *known = game_index_find(path_get(path), e->size);
                if (known && !game_index_is_homebrew(known->code) && games_filter_decide(e->name, false, false) != GAME_KIND_HOMEBREW) {
                    memcpy(codes[i], known->code, 4);   /* unrelated homebrew shares one code: no hacks or versions by it */
                    developers[i] = known->developer;
                }
                path_free(path);
            }
        }
        rom_hacks_find(names, codes, is_rom, total, hack);
        /* Folders and the player's marks: one rule, games_filter_decide(), also used by the Folders tab's Z rows. */
        for (int i = 0; i < total; i++) {
            entry_t *e = &menu->browser.list[i];
            if (!is_rom[i]) {
                continue;
            }
            game_kind_t kind = games_filter_decide(e->name, (marks[e->index] & (1 << FILTER_HOMEBREW)) != 0, hack[i]);
            hack[i] = (kind == GAME_KIND_HACK);
            if (kind == GAME_KIND_HOMEBREW) {
                marks[e->index] |= 1 << FILTER_HOMEBREW;
            } else {
                marks[e->index] &= ~(1 << FILTER_HOMEBREW);     /* never both */
            }
        }
        int found = 0;
        for (int i = 0; i < total; i++) {
            if (hack[i]) {
                marks[menu->browser.list[i].index] |= 1 << FILTER_HACKS;
                found++;
            }
        }
        /* Versions: the files of each game code, under one cover. The cover
           is the original's (a file that isn't a hack, a "[!]" good dump
           first), or the first file if all of them are hacks. */
        if (group) {
            for (int i = 0; i < total; i++) {
                group[menu->browser.list[i].index] = -1;
            }
            for (int i = 0; i < total; i++) {
                if (!is_rom[i] || memcmp(codes[i], "\0\0\0\0", 4) == 0 || group[menu->browser.list[i].index] >= 0) {
                    continue;
                }
                int cover = i, best = -1;
                for (int j = i; j < total; j++) {
                    if (is_rom[j] && memcmp(codes[i], codes[j], 4) == 0) {
                        int score = (hack[j] ? 0 : 2) + (strstr(names[j], "[!]") ? 1 : 0);
                        if (score > best) {
                            best = score;
                            cover = j;
                        }
                    }
                }
                for (int j = i; j < total; j++) {
                    if (is_rom[j] && memcmp(codes[i], codes[j], 4) == 0) {
                        group[menu->browser.list[j].index] = menu->browser.list[cover].index;
                        if (j != cover) {
                            marks[menu->browser.list[j].index] |= MARK_FOLDED;
                        }
                    }
                }
            }
        }
        /* Region copies: the files that would each have a cover of their
           own (not hacks; with versions grouped, only each group's cover),
           gathered by the first three letters of their code. */
        if (rgroup) {
            bool versions = group && folding(FILTER_ALL);
            for (int i = 0; i < total; i++) {
                rgroup[menu->browser.list[i].index] = -1;
            }
            #define REGION_UNIT(k) (is_rom[k] && memcmp(codes[k], "\0\0\0\0", 4) != 0 && !hack[k] \
                && !(versions && (marks[menu->browser.list[k].index] & MARK_FOLDED)))
            int folded = 0;
            for (int i = 0; i < total; i++) {
                if (!REGION_UNIT(i) || rgroup[menu->browser.list[i].index] >= 0) {
                    continue;
                }
                int cover = i, best = -1, copies = 0;
                for (int j = i; j < total; j++) {
                    if (REGION_UNIT(j) && memcmp(codes[i], codes[j], 3) == 0 && same_developer(developers[i], developers[j])) {
                        copies++;
                        int score = region_pick_score(codes[j]) * 2 + (strstr(names[j], "[!]") ? 1 : 0);
                        if (score > best) {
                            best = score;
                            cover = j;
                        }
                    }
                }
                if (copies < 2) {
                    continue;
                }
                for (int j = i; j < total; j++) {
                    if (REGION_UNIT(j) && memcmp(codes[i], codes[j], 3) == 0 && same_developer(developers[i], developers[j])) {
                        rgroup[menu->browser.list[j].index] = menu->browser.list[cover].index;
                        if (j != cover) {
                            marks[menu->browser.list[j].index] |= MARK_REGION_FOLDED;
                            folded++;
                        }
                    }
                }
                debugf("games filter: %.3s in %d copies, cover %s\n", codes[i], copies, names[cover]);
            }
            #undef REGION_UNIT
            debugf("games filter: %d region copies under another cover\n", folded);
        }
        /* For checking the rules: every game code more than one file shares,
           with each file's size and what it was taken for. */
        for (int i = 0; i < total; i++) {
            bool first = is_rom[i] && memcmp(codes[i], "\0\0\0\0", 4) != 0;
            bool shared = false;
            for (int j = 0; first && j < total; j++) {
                if (j != i && is_rom[j] && memcmp(codes[i], codes[j], 4) == 0) {
                    if (j < i) first = false;
                    shared = true;
                }
            }
            if (!first || !shared) {
                continue;
            }
            for (int j = i; j < total; j++) {
                if (is_rom[j] && memcmp(codes[i], codes[j], 4) == 0) {
                    debugf("games filter: code %.4s: %s (%d KB)%s\n", codes[i], names[j], (int) (sizes[j] / 1024), hack[j] ? " - hack" : "");
                }
            }
        }
        for (int i = 0; i < total; i++) {
            if (hack[i] && rom_hacks_name_says(names[i])) {
                debugf("games filter: %s - hack, by its name\n", names[i]);
            }
        }
        debugf("games filter: %d hacks among %d games\n", found, total);
    }
    free(names);
    free(developers);
    free(codes);
    free(is_rom);
    free(hack);
    free(sizes);
}

/* Show the current set again, staying on the game that was selected when
   it is still in the set. */
static void reapply (menu_t *menu) {
    const char *was = menu->browser.entry ? menu->browser.entry->name : NULL;
    menu->browser.entries = total;
    apply(menu, true);

    menu->browser.selected = (menu->browser.entries > 0) ? 0 : -1;
    for (int i = 0; was && i < menu->browser.entries; i++) {
        if (menu->browser.list[i].name == was) {
            menu->browser.selected = i;
            break;
        }
    }
    menu->browser.entry = (menu->browser.selected >= 0) ? &menu->browser.list[menu->browser.selected] : NULL;
}

void games_filter_recheck_hacks (menu_t *menu) {
    if (total <= 0 || !marks) {
        return;
    }
    for (int i = 0; i < marks_count; i++) {
        marks[i] &= ~((1 << FILTER_HACKS) | MARK_FOLDED | MARK_REGION_FOLDED);
    }
    mark_hacks(menu);   /* the whole list, hidden games included */
    collections_build(menu);    /* newly learned codes put games in their collections */
    note_players(menu);
    debugf("games filter: %d homebrew games known\n", count_for(menu, FILTER_HOMEBREW));
    if (current == FILTER_HACKS || current == FILTER_PARTY || current == FILTER_HOMEBREW || current == FILTER_COLLECTION) {
        reapply(menu);          /* the Hacks or Party step or a shelf is showing: show the new set */
    }
    /* With Game Versions grouped, newly learned codes fold more files: done
       at the next load, so the row doesn't change under the player. */
}

bool games_filter_is_hack (const entry_t *e) {
    return matches(e, FILTER_HACKS);
}

bool games_filter_is_homebrew (const entry_t *e) {
    return marks && e && e->index >= 0 && e->index < marks_count
        && (marks[e->index] & ((1 << FILTER_HOMEBREW) | (1 << FILTER_HACKS))) == (1 << FILTER_HOMEBREW);
}

/* The Games list's entry for a full path ("sd:/..."), or NULL. */
static const entry_t *find_path (menu_t *menu, const char *path) {
    if (!marks || !path || strncmp(path, "sd:/", 4) != 0 || !menu->browser.list) {
        return NULL;
    }
    int all = games_filter_all_entries(menu->browser.entries);
    for (int i = 0; i < all; i++) {
        if (strcmp(menu->browser.list[i].name, path + 4) == 0) {
            return &menu->browser.list[i];
        }
    }
    return NULL;
}

bool games_filter_is_hack_path (menu_t *menu, const char *path) {
    const entry_t *e = find_path(menu, path);
    return e && games_filter_is_hack(e);
}

bool games_filter_region_copies (menu_t *menu, const char *path) {
    const entry_t *e = find_path(menu, path);
    return e && rgroup && e->index >= 0 && e->index < marks_count && rgroup[e->index] >= 0;
}

/* The Games list parked while the Folders tab shows its own list (browser.c):
   its marks kept aside, so it comes back without being read and sorted out
   again. Meanwhile everything here sees no Games list, as before. */
static struct {
    bool held;
    uint32_t *marks;
    int marks_count, total;
    int16_t *group, *rgroup;
    uint8_t *players;
    /* What the list showed when it was parked: a tab switched on the way
       (a folder tab, a shelf or a collection, then Folders, then Games)
       changes the filter while the list is away, with nothing to show it on. */
    filter_t current;
    int collection;
    char folder_prefix[sizeof(folder_prefix)];
} parked;

void games_filter_park (void) {
    games_filter_drop_parked();
    parked.held = true;
    parked.marks = marks;
    parked.marks_count = marks_count;
    parked.total = total;
    parked.group = group;
    parked.rgroup = rgroup;
    parked.players = players;
    parked.current = current;
    parked.collection = collection;
    snprintf(parked.folder_prefix, sizeof(parked.folder_prefix), "%s", folder_prefix);
    marks = NULL;
    group = rgroup = NULL;
    players = NULL;
    marks_count = 0;
    total = 0;
    collections_park();
}

bool games_filter_unpark (void) {
    if (!parked.held) {
        return false;
    }
    bool changed = parked.current != current || parked.collection != collection
                || strcmp(parked.folder_prefix, folder_prefix) != 0;
    games_filter_forget();
    marks = parked.marks;
    marks_count = parked.marks_count;
    total = parked.total;
    group = parked.group;
    rgroup = parked.rgroup;
    players = parked.players;
    parked.held = false;
    collections_unpark();
    return changed;
}

void games_filter_show_again (menu_t *menu) {
    if (total > 0) {
        reapply(menu);
    }
}

int games_filter_drop_parked (void) {
    if (!parked.held) {
        return 0;
    }
    free(parked.marks);
    free(parked.group);
    free(parked.rgroup);
    free(parked.players);
    parked.held = false;
    collections_drop_parked();
    return parked.total;
}

void games_filter_forget (void) {
    free(marks);
    marks = NULL;
    free(group);
    group = NULL;
    free(rgroup);
    rgroup = NULL;
    free(players);
    players = NULL;
    retro_compat_forget();
    folder_index_forget();     /* the list is read again: files may have moved (folder_index.h) */
    collections_forget();
    marks_count = 0;
    total = 0;
}

void games_filter_after_load (menu_t *menu, int (*compare) (const void *, const void *)) {
    stock_compare = compare;
    games_filter_forget();
    total = menu->browser.entries;
    if (total <= 0) {
        return;
    }
    marks = malloc(total * sizeof(uint32_t));
    if (!marks) {
        total = 0;
        return;
    }
    group = malloc(total * sizeof(int16_t));   /* without it, versions simply aren't grouped */
    rgroup = malloc(total * sizeof(int16_t));  /* nor region copies */
    players = malloc(total);                    /* nor the Party step offered */
    marks_count = total;
    list_loads++;
    for (int i = 0; i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        e->index = i;
        marks[i] = classify(menu, e) | ((i >= tab_only_from) ? MARK_TAB_ONLY : 0);
    }
    mark_hacks(menu);
    collections_build(menu);
    note_players(menu);
    note_never_played(menu);
    note_status(menu);
    retro_compat_build(menu);   /* how well each retro game plays (retro_compat.h) */
    party = party_players();
    debugf("games filter: %d homebrew games known\n", count_for(menu, FILTER_HOMEBREW));
    if (!shelf && current != FILTER_ALL && count_for(menu, current) == 0) {
        current = FILTER_ALL;   /* nothing of that kind any more */
    }
    apply(menu, false);     /* also under All: Hacks / Homebrew on Games may leave some out; the caller sorts next */
}

/* The Retro shelf's own steps: All, NES, SNES, Game Boy, Game Boy Color, skipping systems with no games. */
static bool retro_step_by (menu_t *menu, int direction) {
    retro_system_t was = retro_step, next = retro_step;
    for (int tries = 0; tries < RETRO_SYSTEMS; tries++) {
        next = (retro_system_t) ((next + direction + RETRO_SYSTEMS) % RETRO_SYSTEMS);
        retro_step = next;
        if (next == RETRO_OTHER || count_for(menu, FILTER_RETRO) > 0) {
            break;
        }
    }
    retro_step = next;
    if (next == was) {
        return false;
    }
    reapply(menu);
    debugf("games filter: Retro %s, %d games\n", retro_name(retro_step), (int) menu->browser.entries);
    return true;
}

bool games_filter_step (menu_t *menu, int direction) {
    if (total > 0 && shelf && current == FILTER_RETRO) {
        return retro_step_by(menu, direction);
    }
    if (total <= 0 || shelf) {
        return false;
    }
    party = party_players();
    filter_t next = current;
    for (int tries = 0; tries < FILTER_STEPS; tries++) {
        next = (filter_t) ((next + direction + FILTER_STEPS) % FILTER_STEPS);
        if (next == FILTER_NEVER_PLAYED && !features_enabled(FEATURE_NEVER_PLAYED_STEP)) {
            continue;   /* switched off in Settings */
        }
        if ((STATUS_BITS & (1u << next)) && !features_enabled(FEATURE_GAME_STATUS)) {
            continue;
        }
        if (next == FILTER_ALL || count_for(menu, next) > 0) {
            break;
        }
    }
    if (next == current) {
        return false;
    }

    current = next;
    reapply(menu);
    assistant_note_used(ASSISTANT_USED_FILTER);
    if (current == FILTER_NEVER_PLAYED) {
        assistant_note_used(ASSISTANT_USED_NEVER_PLAYED);
    }
    debugf("games filter: %s, %d games\n", names[current], (int) menu->browser.entries);
    return true;
}

void games_filter_note_code (const entry_t *e, const char *code) {
    if (e->index < 0 || e->index >= marks_count) {
        return;
    }
    if (game_index_is_homebrew(code)) {
        marks[e->index] |= 1 << FILTER_HOMEBREW;    /* on the shelf once the reader finishes (games_filter_recheck_hacks) */
        return;
    }
    uint8_t region_bits = (1 << FILTER_USA) | (1 << FILTER_JAPAN) | (1 << FILTER_EUROPE);
    if (!(marks[e->index] & region_bits)) {
        marks[e->index] |= from_code_letter(code[3]);
    }
}

void games_filter_status_check (menu_t *menu) {
    if (total <= 0 || !marks || game_status_generation() == status_generation) {
        return;
    }
    note_status(menu);
    games_filter_collections_changed(menu);     /* the Backlog and Beaten collections */
    bool step = !shelf && (STATUS_BITS & (1u << current));
    if (step && count_for(menu, current) == 0) {
        current = FILTER_ALL;   /* the last game of that status was changed */
    }
    if (step || (current != FILTER_COLLECTION && sort_order_current() == SORT_STATUS)) {
        reapply(menu);      /* shown again, and sorted again by status */
    }
}

void games_filter_party_check (menu_t *menu) {
    int now = party_players();
    if (now == party) {
        return;
    }
    debugf("games filter: %d controllers\n", now);
    party = now;
    if (current == FILTER_PARTY && !shelf && total > 0) {
        if (count_for(menu, FILTER_PARTY) == 0) {
            current = FILTER_ALL;   /* too few controllers now, or no game for so many */
        }
        reapply(menu);
    }
}

int games_filter_all_entries (int shown) {
    return (total > shown) ? total : shown;
}

const char *games_filter_label (void) {
    if (current == FILTER_COLLECTION) {
        return collections_name(collection);
    }
    if (current == FILTER_RETRO) {
        return (retro_step == RETRO_OTHER) ? NULL : retro_name(retro_step);
    }
    if (current == FILTER_PARTY && !shelf) {
        static char label[24];
        snprintf(label, sizeof(label), "Party: %d+", party);
        return label;
    }
    return (current == FILTER_ALL || shelf) ? NULL : names[current];
}

void games_filter_show_all (menu_t *menu) {
    bool filtered = (!shelf && current < FILTER_STEPS && current != FILTER_ALL) || stepped != FILTER_ALL || retro_step != RETRO_OTHER;
    if (filtered) {
        if (!shelf && current < FILTER_STEPS) {
            current = FILTER_ALL;
        }
        stepped = FILTER_ALL;
        retro_step = RETRO_OTHER;
        menu->browser.reload = true;    /* the list is made again when its tab opens */
    }
}

const char *games_filter_tag (void) {
    if (simple_mode_on()) {
        return NULL;    /* always All (simple_mode.h) */
    }
    const char *label = games_filter_label();
    if (!label && (current == FILTER_RETRO || (current == FILTER_ALL && !shelf))) {
        label = names[FILTER_ALL];
    }
    return label;
}

void games_filter_tab_only_from (int index) {
    tab_only_from = index;
}

void games_filter_folder (menu_t *menu, const char *folder, bool list_loaded) {
    if (folder) {
        if (current == FILTER_COLLECTION) {
            games_filter_collection(menu, -1, false);
        }
        const char *from = (folder[0] == '/') ? folder + 1 : folder;    /* the list's names have no leading slash */
        char wanted[sizeof(folder_prefix)];
        snprintf(wanted, sizeof(wanted), "%s/", from);
        if (shelf && current == FILTER_FOLDER && strcmp(wanted, folder_prefix) == 0) {
            return;
        }
        snprintf(folder_prefix, sizeof(folder_prefix), "%s", wanted);
        if (!shelf) {
            stepped = current;
        }
        shelf = true;
        current = FILTER_FOLDER;
    } else if (current == FILTER_FOLDER) {
        shelf = false;
        current = stepped;
        folder_prefix[0] = '\0';
    } else {
        return;
    }
    if (list_loaded && total > 0) {
        reapply(menu);
    }
}

void games_filter_collection (menu_t *menu, int which, bool list_loaded) {
    if (which >= 0) {
        if (!shelf) {
            stepped = current;
        }
        shelf = true;
        current = FILTER_COLLECTION;
        collection = which;
    } else if (current == FILTER_COLLECTION) {
        shelf = false;
        current = stepped;
        collection = -1;
    } else {
        return;
    }
    if (list_loaded && total > 0) {
        reapply(menu);
    }
}

void games_filter_collections_changed (menu_t *menu) {
    if (total <= 0 || !marks) {
        return;     /* the Games list isn't loaded: its next load works them out */
    }
    collections_build(menu);
    if (current == FILTER_COLLECTION) {
        reapply(menu);
    }
}

int games_filter_collection_covers (menu_t *menu, int which, entry_t **out, int most) {
    int n = 0;
    int saved = collection;
    collection = which;
    for (int i = 0; i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        if (matches(e, FILTER_COLLECTION)) {
            if (n < most) {
                out[n] = e;
            }
            n++;
        }
    }
    collection = saved;
    return n;
}

/* The cover a file shows under in a collection (as cover_of(), for FILTER_COLLECTION's folding). */
static int collection_cover_of (int k) {
    if (group && folding(FILTER_COLLECTION) && group[k] >= 0) {
        k = group[k];
    }
    if (rgroup && region_folding(FILTER_COLLECTION) && rgroup[k] >= 0) {
        k = rgroup[k];
    }
    return k;
}

int games_filter_collection_beaten (menu_t *menu, int which, int *covers) {
    /* Kept until another collection is asked about, a status changes or the list is read again. */
    static int kept_which = -1, kept_generation = -1, kept_loads = -1;
    static int kept_covers = 0, kept_beaten = 0;
    if (which == kept_which && status_generation == kept_generation && list_loads == kept_loads) {
        *covers = kept_covers;
        return kept_beaten;
    }
    *covers = 0;
    if (!marks || total <= 0) {
        return 0;
    }
    uint8_t *beaten_cover = calloc((marks_count + 7) / 8, 1);
    if (!beaten_cover) {
        return 0;
    }
    /* Every file marked Beaten or 100% makes its cover beaten (a folded hack counts for its original's cover). */
    for (int i = 0; i < total; i++) {
        int k = menu->browser.list[i].index;
        if (k >= 0 && k < marks_count && (marks[k] & ((1u << FILTER_BEATEN) | (1u << FILTER_COMPLETE)))) {
            int c = collection_cover_of(k);
            if (c >= 0 && c < marks_count) {
                beaten_cover[c / 8] |= (uint8_t) (1 << (c % 8));
            }
        }
    }
    int saved = collection;
    collection = which;
    int n = 0, beaten = 0;
    for (int i = 0; i < total; i++) {
        entry_t *e = &menu->browser.list[i];
        if (matches(e, FILTER_COLLECTION)) {
            n++;
            beaten += (beaten_cover[e->index / 8] & (1 << (e->index % 8))) ? 1 : 0;
        }
    }
    collection = saved;
    free(beaten_cover);
    kept_which = which;
    kept_generation = status_generation;
    kept_loads = list_loads;
    kept_covers = *covers = n;
    kept_beaten = beaten;
    return beaten;
}

void games_filter_shelf (menu_t *menu, games_shelf_t which, bool list_loaded) {
    if (current == FILTER_COLLECTION) {
        games_filter_collection(menu, -1, list_loaded && which == GAMES_SHELF_NONE);   /* from a collection straight to a shelf or Games */
    }
    filter_t wanted = (which == GAMES_SHELF_HOMEBREW) ? FILTER_HOMEBREW : (which == GAMES_SHELF_RETRO) ? FILTER_RETRO
                    : (which == GAMES_SHELF_HACKS) ? FILTER_HACKS : FILTER_ALL;
    if ((which != GAMES_SHELF_NONE) == shelf && (!shelf || current == wanted)) {
        return;
    }
    if (which != GAMES_SHELF_NONE) {
        if (!shelf) {
            stepped = current;
        }
        shelf = true;
        current = wanted;
    } else {
        shelf = false;
        current = stepped;
    }
    if (list_loaded && total > 0) {
        reapply(menu);
    }
}

/* Which cover a file shows under, by entry->index: its version group's
   cover, then that one's region cover, as far as the current filter folds. */
static int cover_of (int k) {
    if (k < 0 || k >= marks_count) {
        return -1;
    }
    if (group && folding(current) && group[k] >= 0) {
        k = group[k];
    }
    if (rgroup && region_folding(current) && rgroup[k] >= 0) {
        k = rgroup[k];
    }
    return k;
}

int games_filter_cover_index (const entry_t *e) {
    int k = (e && marks) ? cover_of(e->index) : -1;
    return (k >= 0) ? k : (e ? e->index : -1);
}

int games_filter_versions (menu_t *menu, const entry_t *e) {
    if (!e || e->index < 0 || e->index >= marks_count || !(folding(current) || region_folding(current))) {
        return 1;
    }
    int n = 0;
    int all = games_filter_all_entries(menu->browser.entries);
    for (int i = 0; i < all; i++) {
        n += (cover_of(menu->browser.list[i].index) == e->index) ? 1 : 0;
    }
    return (n > 0) ? n : 1;
}

int games_filter_region_list (menu_t *menu, const entry_t *e, entry_t **out, int most) {
    int n = 0;
    if (!e || !rgroup || !region_folding(current) || e->index < 0 || e->index >= marks_count) {
        return 0;
    }
    int all = games_filter_all_entries(menu->browser.entries);
    for (int i = 0; i < all && n < most; i++) {
        int k = menu->browser.list[i].index;
        if (k >= 0 && k < marks_count && rgroup[k] == e->index) {
            out[n++] = &menu->browser.list[i];
        }
    }
    return n;
}

int games_filter_version_list (menu_t *menu, const entry_t *e, entry_t **out, int most) {
    int n = 0;
    if (!e || e->index < 0 || e->index >= marks_count) {
        return 0;
    }
    int all = games_filter_all_entries(menu->browser.entries);
    for (int i = 0; i < all && n < most; i++) {
        if (cover_of(menu->browser.list[i].index) == e->index) {
            out[n++] = &menu->browser.list[i];
        }
    }
    return n;
}
