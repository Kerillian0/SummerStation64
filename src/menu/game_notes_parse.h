/**
 * @file game_notes_parse.h
 * @brief The lines of the notes file (game_notes.h), apart from the card so
 *        the PC can test them (tests/game_notes_test.c).
 *
 * A line is the game's path from the card's top, a tab, when the note was
 * saved (seconds since 1970, 0 if the console had no clock), a tab, then
 * the note: "N64(US)/Game.z64\t1765900000\tWater Temple: raise the water".
 */

#ifndef GAME_NOTES_PARSE_H__
#define GAME_NOTES_PARSE_H__

#include <stdbool.h>

#define GAME_NOTES_MAX      (200)   /* characters in a note */
#define GAME_NOTES_HEADER   "notes 1"

/**
 * Split a line (its line end already cut off) in place.
 * @return false if it isn't a note line (no tabs, an empty name or note).
 */
bool game_notes_line_split (char *line, char **name, long long *when, char **note);

/** Make a typed note fit a line: tabs and line ends become spaces, spaces at either end go, at most GAME_NOTES_MAX characters. */
void game_notes_clean (char *note);

#endif /* GAME_NOTES_PARSE_H__ */
