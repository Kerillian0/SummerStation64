/**
 * @file game_notes.h
 * @brief A player's own notes on their games (Game info's Notes tab).
 *
 * One note per game, up to 200 characters, each player's own: kept in
 * profiles_file("notes.txt"), one line a game (game_notes_parse.h). The file
 * is read when a game's page asks for its note and written only when a note
 * is saved, cleared or its game renamed; nothing stays in memory but the
 * last game's note.
 */

#ifndef GAME_NOTES_H__
#define GAME_NOTES_H__

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#include "game_notes_parse.h"

/**
 * The game's note.
 * @param path The game's full path ("sd:/N64/Game.z64").
 * @param saved When it was saved (0 if unknown); may be NULL.
 * @return false if it has none (`note` is then "").
 */
bool game_notes_get (const char *path, char *note, size_t size, time_t *saved);

/** Keep a note for the game (an empty one takes its note away). @return false if the card couldn't be written. */
bool game_notes_set (const char *path, const char *note, time_t now);

/** The game's file was renamed (file_rename.c): its note goes with it. */
void game_notes_rename (const char *old_path, const char *new_path);

#endif /* GAME_NOTES_H__ */
