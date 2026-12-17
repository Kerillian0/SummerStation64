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
    uint32_t quest;     /* questItems: bit n = QuestItem n (medallions 0-5, stones 18-20) */
} oot_file_t;

/**
 * Read one file's OOT_FILE_BYTES bytes.
 * @param pal  the PAL game (its name letters are numbered differently)
 * @return false if the file is empty or its check number is wrong
 */
bool save_peek_oot_file (const uint8_t *bytes, bool pal, oot_file_t *out);

/*
 * The game's own icons, read from the player's copy of the game (nothing of
 * the game's is in the menu). The ROM's file table (dmadata, near 0x7000;
 * 16 bytes a file: where it unpacks to, its end, where it is in the ROM, its
 * end there or 0 if not packed) leads to icon_item_24_static, the only file
 * near the table's top 0xB400 bytes long: 24x24 icons, 4 bytes a pixel
 * (red, green, blue, alpha), 0x900 bytes each (assets/xml/textures/
 * icon_item_24_static.xml). Packed files are Yaz0 (src/boot/yaz0.c).
 */
#define OOT_ICON_SIZE       (24)
#define OOT_ICON_BYTES      (0x900)
#define OOT_ICONS_BYTES     (0x7500)    /* the file up to the heart container's end */

typedef enum {
    OOT_ICON_MEDALLION_FOREST = 0,      /* ...fire, water, spirit, shadow, light: 0-5 */
    OOT_ICON_KOKIRI_EMERALD = 6,
    OOT_ICON_GORON_RUBY = 7,
    OOT_ICON_ZORA_SAPPHIRE = 8,
    OOT_ICON_GOLD_SKULLTULA = 11,
    OOT_ICON_HEART_CONTAINER = 12,
} oot_icon_t;

/** Reads `size` bytes of the ROM at `at` (a multiple of 4), in the N64's byte order; returns how many it got. */
typedef uint32_t (*oot_rom_read_t) (void *context, uint32_t at, uint8_t *into, uint32_t size);

/** Fill `out` (OOT_ICONS_BYTES) with the icons; false if this ROM isn't laid out as expected. */
bool save_peek_oot_icons (oot_rom_read_t read, void *context, uint8_t *out);

#endif /* SAVE_PEEK_OOT_H__ */
