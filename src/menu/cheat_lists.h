/**
 * @file cheat_lists.h
 * @brief The cheats that come with the menu: rom:/cheats.bin, up to 50 for
 *        each version of a game, picked from libretro-database's lists
 *        (CC-BY-SA 4.0) by assets/data/make_cheats.py.
 *
 * The file, big-endian: "SS64CHT1", how many lists (4 bytes), then a 16-byte
 * record for each, in order of code and version: the game code (4), the ROM
 * version (1), how many cheats (1), packed size (2), plain size (2), unused
 * (2), where it starts in the file (4). A list is a text packed with zlib;
 * cheat_text.h has its layout.
 */

#ifndef CHEAT_LISTS_H__
#define CHEAT_LISTS_H__

#include <stdint.h>

/** How many cheats the menu has for this game code and ROM version (0: none). */
int cheat_lists_find (const char game_code[4], uint8_t version);

/** The text of the list last found, to free() after use; NULL if it can't be read. */
char *cheat_lists_load (void);

#endif /* CHEAT_LISTS_H__ */
