/**
 * @file save_peek_oot.h
 * @brief Reads Ocarina of Time's save files for the Saves tab, apart from the
 *        card so the PC can test it (tests/save_peek_oot_test.c).
 *
 * Layout from the zeldaret/oot decompilation (github.com/zeldaret/oot:
 * include/sram.h, include/save.h, include/item.h, include/message.h,
 * src/code/z_sram.c). The save chip holds a 16-byte header, 16 spare bytes,
 * then 3 files and a backup of each, 0x1450 bytes apart. The game checks a
 * file by adding up its first 0x1354 bytes as 16-bit numbers (the check
 * number's own place counted as 0); if that fails it uses the backup.
 * Numbers are stored high byte first, as the N64 writes them.
 */

#ifndef SAVE_PEEK_OOT_H__
#define SAVE_PEEK_OOT_H__

#include <stdbool.h>
#include <stdint.h>

#define OOT_SAVE_SIZE       (0x8000)    /* SRAM_SIZE */
#define OOT_HEADER_SIZE     (0x10)      /* SRAM_HEADER_SIZE */
#define OOT_FILE_BYTES      (0x1354)    /* sizeof(Save): what the check number covers */
#define OOT_FILES           (3)

/** Where file 0-2 starts on the save chip; backup = true for its backup copy. */
uint32_t save_peek_oot_file_offset (int file, bool backup);

/** True if the 16-byte header carries the game's mark (98 09 10 21 "ZELDA" from its 4th byte). */
bool save_peek_oot_header_ok (const uint8_t *header);

typedef struct {
    char name[9];       /* the player's name, "" if its letters can't be shown (Japanese) */
    int hearts;         /* heart containers */
    int deaths;
    int medallions;     /* 0-6 */
    int stones;         /* spiritual stones, 0-3 */
    int skulltulas;     /* Gold Skulltula tokens */
} oot_file_t;

/**
 * Read one file's OOT_FILE_BYTES bytes.
 * @param pal  the PAL game (its name letters are numbered differently)
 * @return false if the file is empty or its check number is wrong
 */
bool save_peek_oot_file (const uint8_t *bytes, bool pal, oot_file_t *out);

#endif /* SAVE_PEEK_OOT_H__ */
