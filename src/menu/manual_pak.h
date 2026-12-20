/**
 * @file manual_pak.h
 * @brief Reads the head of a game's manual file (sd:/menu/manuals/NSME.pak,
 *        made by assets/manuals/make_manuals.py), and which pages lie side
 *        by side in the open booklet. No console calls: PC-tested.
 */

#ifndef MANUAL_PAK_H__
#define MANUAL_PAK_H__

#include <stdbool.h>
#include <stdint.h>

#define MANUAL_PAK_HEADER       (512)
#define MANUAL_PAK_RECORD       (32)
#define MANUAL_PAK_PAGES_MOST   (240)
#define MANUAL_PAK_PALETTE      (512)           /* 256 colours before a page's pictures */
#define MANUAL_SMALL_W_MOST     (272)
#define MANUAL_SMALL_H_MOST     (392)
#define MANUAL_BIG_W_MOST       (576)
#define MANUAL_PAGE_MOST        (640 * 1024)    /* a page with both its pictures */

/** One page: its colours, then a small picture (the open booklet) and a big one (a page filling the screen's width). */
typedef struct {
    uint32_t offset;            /* in the file, on a sector */
    uint16_t small_w, small_h;
    uint16_t big_w, big_h;
    uint32_t small_at, big_at;  /* from the page's start */
    uint32_t size;              /* the whole page, whole sectors */
} manual_page_t;

/** The pages in a file with this head (its first 512 bytes), or 0 if it isn't a manual this menu reads. */
int manual_pak_pages (const uint8_t *head, uint32_t file_bytes);

/** Bytes from the file's start to the end of the page records, in whole sectors. */
uint32_t manual_pak_head_bytes (int pages);

/** Read a page's record. @return false if it can't be right. */
bool manual_pak_page (const uint8_t *record, uint32_t file_bytes, manual_page_t *out);

/**
 * A game's name as the metadata pack writes it ("Super Mario⁶⁴ (USA | REVx)"), made plain
 * ("Super Mario 64"): no brackets, raised numbers as ordinary ones, "Name : Part" as "Name: Part".
 */
void manual_pak_name (const char *raw, char *out, int size);

/** The opening a page is in: the cover alone on the right, then pages 1 and 2 (counted from 0), 3 and 4... */
int manual_spread_of (int page);
/** The openings in a manual. */
int manual_spreads (int pages);
/** An opening's left and right page, -1 for none. */
int manual_spread_left (int spread, int pages);
int manual_spread_right (int spread, int pages);

#endif /* MANUAL_PAK_H__ */
