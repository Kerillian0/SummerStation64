/**
 * @file cheat_text.h
 * @brief The two texts cheats are kept in: a game's cheat file ("Game.datel"
 *        on the card) and its list in the menu (cheat_lists.h). No console
 *        code, so it is tested on the PC (tests/cheat_text_test.c).
 *
 * In the file a cheat is a line "81000000 0001 Its name", plus any nameless
 * code lines under it; switched off, its lines have ": " in front. A cheat
 * called "Must be on" holds what the game needs before any other works: it
 * isn't shown, and is on exactly while another cheat is.
 *
 * In the menu's list the codes are 12 hex digits each, one after the other:
 * "!codes" (the game's must-be-on code, if it has one), "[Group", then
 * "Name<tab>codes" for each cheat of the group.
 */

#ifndef CHEAT_TEXT_H__
#define CHEAT_TEXT_H__

#include <stdbool.h>
#include <stddef.h>

#define CHEAT_NAME_LENGTH   (48)
#define CHEAT_LINES_MOST    (64)    /* code lines a game can run at once: MAX_CHEAT_CODES (datel_codes.h) */
#define CHEAT_MUST_NAME     "Must be on"

/** A cheat of the file. */
typedef struct {
    int first;                      /* its first line */
    int count;                      /* its lines (the named one and those under it) */
    bool on;
    bool must;                      /* "Must be on" */
    char name[CHEAT_NAME_LENGTH];
} file_cheat_t;

/** A cheat of the menu's list. */
typedef struct {
    const char *group;
    const char *name;
    const char *codes;              /* 12 hex digits each */
    int count;                      /* how many */
    bool ticked;                    /* wanted in the file */
    bool was;                       /* in the file already */
    bool on;                        /* and switched on there */
} cheat_item_t;

/** Cut a text into its lines, in place. @return how many (at most `max`). */
int cheat_text_lines (char *text, char **lines, int max);

/** The cheats in a file's lines. @return how many (at most `max`). */
int cheat_text_read (char *const *lines, int line_count, file_cheat_t *cheats, int max);

/** The cheats of a menu list, cut up in place; `must` gets the must-be-on codes ("" if none). @return how many. */
int cheat_text_list (char *text, cheat_item_t *items, int max, const char **must);

/** Set `was`, `ticked` and `on` of the items that are in the file (told by their codes, whatever they are called there). */
void cheat_text_mark (char *const *lines, const file_cheat_t *cheats, int count, cheat_item_t *items, int items_count);

/** Code lines the game would run: the file's, with the items' ticks as they stand, and the must-be-on code. */
int cheat_text_room (char *const *lines, const file_cheat_t *cheats, int count, const cheat_item_t *items, int items_count, const char *must);

/**
 * The file as it should be now: cheats on or off as marked, items unticked
 * taken out, items newly ticked put at the end (on), the must-be-on code
 * first if it is needed and missing. Everything else in it is kept.
 * @param out NULL to only measure.
 * @return its length; 0 when no cheat and nothing else is left in it.
 */
size_t cheat_text_write (char *const *lines, int line_count, const file_cheat_t *cheats, int count,
                         const cheat_item_t *items, int items_count, const char *must, char *out, size_t size);

#endif /* CHEAT_TEXT_H__ */
