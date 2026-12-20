/**
 * @file assistant_saved.h
 * @brief The player's saved assistants (assistant_list.h), apart from the
 *        card so the PC can test them (tests/assistant_saved_test.c).
 *
 * The file is a header, "now <n>" (the one in use, from 0), then a line for
 * each: the fairy's folder ("own" for Vee), its mood, color, arrival, idle
 * motion and glow as their settings' numbers, a tab, then the name the
 * player gave it (nothing for its usual name):
 * "own 1 3 0 2 1\tRex".
 *
 * Then "usual <n>", the one for themes without their own, and a line for
 * each theme that has one: "theme b <number> <n>" for a built-in theme,
 * "theme c <folder key> <n>" for one on the card.
 */

#ifndef ASSISTANT_SAVED_H__
#define ASSISTANT_SAVED_H__

#include <stdbool.h>

#define ASSISTANT_SAVED_MAX     (8)
#define ASSISTANT_THEMES_MAX    (64)
#define ASSISTANT_SAVED_HEADER  "assistants 1"

/** What makes up an assistant's look, in the file's order. */
enum { SAVED_MOOD, SAVED_COLOR, SAVED_ARRIVAL, SAVED_IDLE, SAVED_GLOW, SAVED_LOOKS };

typedef struct {
    char who[20];           /**< the fairy: "own", or a skin's folder */
    char name[17];          /**< the player's name for it, "" for its usual one */
    int look[SAVED_LOOKS];
} assistant_saved_t;

/** A theme with an assistant of its own. */
typedef struct {
    char kind;              /**< 'b' a built-in theme, 'c' one on the card */
    int value;              /**< its number, or its folder's key */
    int who;                /**< the assistant's place in the list */
} assistant_theme_t;

typedef struct {
    assistant_saved_t list[ASSISTANT_SAVED_MAX];
    int count;
    int now;                /**< the one in use */
    int usual;              /**< the one for themes without their own; -1 until the file says */
    assistant_theme_t themes[ASSISTANT_THEMES_MAX];
    int theme_count;
} assistant_saves_t;

/** An empty list, to read the file into. */
void assistant_saved_clear (assistant_saves_t *saves);

/** Read one line of the file (its line end may still be on) into `saves`; false if it isn't one. */
bool assistant_saved_read_line (assistant_saves_t *saves, char *line);

/** After the last line: keeps `now`, `usual` and the themes' ones inside the list. */
void assistant_saved_settle (assistant_saves_t *saves);

/** One assistant as a line of the file, with its line end. */
void assistant_saved_line (const assistant_saved_t *one, char *out, int size);

/** True if both are the same in everything. */
bool assistant_saved_same (const assistant_saved_t *a, const assistant_saved_t *b);

/** Add one at the end; its place, or -1 if the list is full. */
int assistant_saved_add (assistant_saves_t *saves, const assistant_saved_t *one);

/**
 * Take one out. The last one left can't go. `now` and `usual` stay on the
 * same assistant; if that was the one taken out, they move to the one before
 * it. Themes that had it have none of their own any more.
 */
bool assistant_saved_remove (assistant_saves_t *saves, int at);

/** The assistant a theme has (its place), or -1 for the usual one. */
int assistant_saved_theme (const assistant_saves_t *saves, char kind, int value);

/** Give a theme an assistant (-1: the usual one again); false if there is no room. */
bool assistant_saved_set_theme (assistant_saves_t *saves, char kind, int value, int who);

/** One theme's line of the file, with its line end. */
void assistant_saved_theme_line (const assistant_theme_t *one, char *out, int size);

#endif /* ASSISTANT_SAVED_H__ */
