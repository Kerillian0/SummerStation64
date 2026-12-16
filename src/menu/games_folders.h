/**
 * @file games_folders.h
 * @brief Which folders the Games tab shows games from.
 *
 * Always the start folder, plus any the player adds from the Folders tab
 * (Z, "Add this folder to Games"), for example one folder per region and
 * one for 64DD disks. All of them show together in one row, sorted by name.
 * The added folders are kept in sd:/menu/gamefolders.txt.
 *
 * The Games tab lists its games from the top of the card, so each game's
 * name carries its folder ("N64(JP)/Game.z64"); entry_file_name() gives
 * the part after the folder.
 */

#ifndef GAMES_FOLDERS_H__
#define GAMES_FOLDERS_H__

#include <stdbool.h>
#include "menu_state.h"

/** Most folders the player can add (the start folder comes on top). 8 until 2026-12-16: the owner's card ran out. */
#define GAMES_FOLDERS_MAX   (16)

/**
 * The folders to show, start folder first, each written from the top of
 * the card ("/N64(US)"); the same folder never twice.
 * @return How many were put in `out` (room for GAMES_FOLDERS_MAX + 1).
 */
int games_folders_list (menu_t *menu, const char **out);

/** Whether a folder (a full path, "sd:/N64(JP)") is one of the added ones. */
bool games_folders_has (const char *path);

/**
 * Add or remove a folder (a full path). Saved to the card at once: this
 * happens rarely. Adding a new folder to a full list first forgets added
 * folders that are no longer on the card (games_folders_dropped() names
 * them); a full list is the only time that happens, so a card that reads
 * badly once can't lose them.
 * @return false if nothing changed (already there, not there, or full).
 */
bool games_folders_add (const char *path);
bool games_folders_remove (const char *path);

/** How many folders were added. */
int games_folders_count (void);

/** The folders the last games_folders_add() forgot because they were gone ("/64DD", comma-separated), or "". */
const char *games_folders_dropped (void);

/** Forget every added folder, and every folder marked as hacks or homebrew (Settings > Library). */
void games_folders_clear (void);

/**
 * Folders the player has marked as holding hacks (Folders tab, Z, "Mark
 * this folder as hacks"), kept in sd:/menu/hackfolders.txt. Every game in
 * one is a hack: the Hack badge and the Hacks filter step, whatever its
 * name says. The start folder or any added folder can be marked; marking
 * another folder adds it to the Games tab too.
 */
bool games_folders_is_hacks (const char *path);

/** Mark or unmark a folder (a full path) as holding hacks. @return false if nothing changed. */
bool games_folders_mark_hacks (const char *path, bool marked);

/** Whether a Games tab entry ("N64 Hacks/Game.z64") sits in a folder marked as hacks. */
bool games_folders_entry_in_hacks (const char *name);

/**
 * Folders the player has marked as holding homebrew (Folders tab, Z), kept
 * in sd:/menu/homebrewfolders.txt: every game in one goes on the Homebrew
 * tab, whatever its code says. A game's own mark (homebrew_marks.h) wins.
 * Marking a folder adds it to the Games tab too.
 */
bool games_folders_is_homebrew (const char *path);

/** Mark or unmark a folder (a full path) as holding homebrew. @return false if nothing changed. */
bool games_folders_mark_homebrew (const char *path, bool marked);

/** Whether a Games tab entry sits in a folder marked as homebrew (or one folder below it). */
bool games_folders_entry_in_homebrew (const char *name);

/** The file's own name, without the folder in front of it. */
const char *entry_file_name (const char *name);

#endif /* GAMES_FOLDERS_H__ */
