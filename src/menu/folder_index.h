/**
 * @file folder_index.h
 * @brief Reads the start of a file on the SD card without searching its
 *        folder for it.
 *
 * Opening a file by name makes the card's file system read its folder from
 * the top until it finds the name: in a folder of 1,000 games that is about
 * 150 KB of the card for each game near the end, 80-200 ms (the owner's
 * "Lag Test" folder, 2026-12-16), paid for every game header the covers,
 * the badges and the idle reader need. So the first time a header is wanted
 * from a folder, the folder is read once, top to bottom, noting where each
 * file starts on the card; after that a header is one direct read of the
 * card, a millisecond or two (as baked_art.c reads art.pak).
 *
 * Each file's place is checked against what the file system reported for it
 * (size, attributes, short name); anything that doesn't fit, or a file not
 * in the index, returns false and the caller opens the file the usual way.
 * The indexes are forgotten whenever the game list is read again, so a file
 * the menu renamed or moved is never read from an old place.
 */

#ifndef FOLDER_INDEX_H__
#define FOLDER_INDEX_H__

#include <stdbool.h>
#include <stdint.h>

/**
 * Read the first `bytes` of a file ("sd:/Lag Test/Game.z64") into `out`,
 * at most one cluster of the card (4 KB or more on any SD card).
 * @return false if it couldn't: open the file the usual way.
 */
bool folder_index_read (const char *path, void *out, uint32_t bytes);

/**
 * Is this file surely not on the card? Looking for a file that isn't there
 * makes the card read its whole folder; Game info asks for half a dozen
 * beside every game (settings, details, cheats).
 * @return true only when its folder was read to the end and has no such
 *         file; false when it is there, or can't be told: look for it by name.
 */
bool folder_index_missing (const char *path);

/** A file was made or renamed: forget what its folder held. Call it after
    writing anything beside a game. */
void folder_index_changed (const char *path);

/** Forget every folder read (the game list was read again). games_filter.c calls it. */
void folder_index_forget (void);

#endif /* FOLDER_INDEX_H__ */
