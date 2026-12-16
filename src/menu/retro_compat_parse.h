/**
 * @file retro_compat_parse.h
 * @brief Reading a retro compatibility list (assets/data/compat/<system>.txt)
 *        and finding a game in it by its file name. Plain C, PC-tested
 *        (tests/retro_compat_test.c); retro_compat.c loads the lists.
 *
 * One line per tested game, fields split by |, blank fields allowed:
 *   title | status | note | region | tested with | tested on | by
 * status: works, issues or broken (another word: the line is skipped);
 * region: blank for every region, else USA, Europe or Japan. Lines starting
 * with # are comments. Titles are No-Intro names without their tags.
 *
 * Names are matched tidied: without the extension, anything in ( ) or [ ],
 * case, punctuation and a leading "The" ("Legend of Zelda, The" is "The
 * Legend of Zelda"), accents as plain letters, & as "and". The same rules
 * as the Companion's LaunchBox matching (matchName()).
 */

#ifndef RETRO_COMPAT_PARSE_H__
#define RETRO_COMPAT_PARSE_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    COMPAT_UNTESTED,    /**< not on the list */
    COMPAT_WORKS,       /**< plays start to finish as far as tested */
    COMPAT_ISSUES,      /**< playable, with problems (sound, speed, graphics) */
    COMPAT_BROKEN,      /**< doesn't boot, crashes, or can't be played */
} compat_status_t;

typedef enum {
    COMPAT_REGION_ANY,
    COMPAT_REGION_USA,
    COMPAT_REGION_EUROPE,
    COMPAT_REGION_JAPAN,
} compat_region_t;

typedef struct {
    const char *key;            /**< the tidied title, what is matched */
    const char *title;          /**< as written in the list */
    const char *note;           /**< "" when there is none */
    const char *tested_with;    /**< the emulator and its version, "" if not given */
    const char *tested_on;      /**< N64 NTSC, N64 PAL, A3D, M64..., "" if not given */
    const char *by;             /**< who tested it, "" if not given */
    uint8_t status;             /**< a compat_status_t */
    uint8_t region;             /**< a compat_region_t */
} compat_row_t;

typedef struct {
    char *text;                 /**< the file's text, cut into the rows' fields */
    char *keys;                 /**< the tidied titles */
    compat_row_t *rows;         /**< sorted by key */
    int count;
} compat_list_t;

/**
 * Read a list from `text` (malloc'd; the list keeps it and cuts it up).
 * @return false if out of memory (the list is then empty and `text` freed).
 */
bool compat_list_parse (compat_list_t *list, char *text);

/** Free a list read by compat_list_parse(). It is empty after. */
void compat_list_free (compat_list_t *list);

/**
 * The tidied form of a title or file name into `out` (`size` bytes).
 * `file_name`: drop an extension at the end (titles in a list keep a ".").
 */
void compat_key (const char *name, bool file_name, char *out, size_t size);

/** The region a file name's tags give ("(USA)", "(Europe)", "(J)"...), else COMPAT_REGION_ANY. */
compat_region_t compat_region_of (const char *file_name);

/**
 * The row for a file (its name without the folder), or NULL. A row for the
 * file's own region comes first, then one for every region; a file without
 * a region tag takes the first row for its title.
 */
const compat_row_t *compat_list_find (const compat_list_t *list, const char *file_name);

/** "Works", "Issues", "Broken" ("" for untested). */
const char *compat_status_name (compat_status_t status);

#endif /* RETRO_COMPAT_PARSE_H__ */
