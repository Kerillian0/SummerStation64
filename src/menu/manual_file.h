/**
 * @file manual_file.h
 * @brief A game's manual, streamed from the SD card into spare cart memory.
 *
 * The same way box art is read (baked_art.c): the card fills the cart's own
 * memory at its full speed (about 17 MB a second), so a whole manual is there
 * in a second or two, and after that turning a page doesn't touch the card.
 * The reader (manual_reader.c) copies what it shows into the console's
 * memory from there. SummerCart64 only.
 */

#ifndef MANUAL_FILE_H__
#define MANUAL_FILE_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manual_pak.h"

/** Whether the card has a manual for a game: its own region's, else the American one. Writes its path. */
bool manual_file_find (const char *game_code, char *path, size_t size);

/** Open one (closing the last). @return false if it can't be read. */
bool manual_file_open (const char *path);
void manual_file_close (void);

/** Pages in the open manual, 0 if none is open. */
int manual_file_pages (void);
const manual_page_t *manual_file_page (int page);

/** Read on for about `us` microseconds: the pages nearest `near` first. Call once a frame, after it is drawn. */
void manual_file_stream (int near, uint32_t us);

/** Where the page's first `bytes` bytes are in cart memory, or 0 if they aren't all there yet. */
uint32_t manual_file_at (int page, uint32_t bytes);

/** The card stopped answering part way. */
bool manual_file_failed (void);

#endif /* MANUAL_FILE_H__ */
