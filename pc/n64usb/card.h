/**
 * @file card.h
 * @brief Files on the N64's SD card, through the menu's USB commands.
 *
 * The menu (src/menu/usb_comm.c) answers a command with any data as binary
 * packets, then one text packet: "put-file:12:ok" or "put-file:12:error:4"
 * (a FatFs result code). Its log uses the same channel. Each request has its
 * own number here, so a late answer is never taken for another's.
 *
 * Nothing in this file is Windows only: tests/usb_card_test.c runs it against
 * the menu's own code.
 */

#ifndef CARD_H__
#define CARD_H__

#include <stdbool.h>
#include <stdint.h>

#define PACKET_TEXT     (1)
#define PACKET_BINARY   (2)

/** What a request came to: CARD_OK, a FatFs code above 0, or one of these. */
#define CARD_OK         (0)
#define CARD_NO_FILE    (4)     /* FatFs: no such file */
#define CARD_NO_PATH    (5)     /* FatFs: no such folder */
#define CARD_SILENT     (-1)    /* the menu didn't answer */
#define CARD_LINK       (-2)    /* the USB link failed */
#define CARD_TOO_OLD    (-3)    /* the menu doesn't know the command */
#define CARD_DIFFERENT  (-4)    /* what came back isn't what was sent */
#define CARD_NO_MEMORY  (-5)

/** The link to the menu. */
typedef struct {
    /** Send one packet. false: the link failed. */
    bool (*send) (int type, const void *data, uint32_t length);
    /** Wait for one packet: 1 got one, 0 none in time, -1 the link failed. */
    int (*receive) (int *type, void *data, uint32_t room, uint32_t *length, int timeout_ms);
    /** The menu's log text, met while waiting (may be NULL). */
    void (*log) (const char *text, uint32_t length);
    /** How long to wait for an answer. */
    int timeout_ms;
} card_link_t;

typedef struct {
    bool folder;
    uint64_t size;
    char name[256];
} card_entry_t;

/** Called as a copy goes on. */
typedef void card_progress_t (uint64_t done, uint64_t total);

void card_use (const card_link_t *link);

/** Words for a result. */
const char *card_error (int result);

int card_stat (const char *path, card_entry_t *entry);

/** A folder's entries, in memory to free(). */
int card_list (const char *path, card_entry_t **entries, int *count);

/** Read a whole file into memory to free(). */
int card_read (const char *path, uint8_t **data, uint64_t *size, card_progress_t *progress);

/** Write a whole file, then read it back and compare. */
int card_write (const char *path, const uint8_t *data, uint64_t size, card_progress_t *writing, card_progress_t *checking);

int card_delete (const char *path);
int card_rename (const char *from, const char *to);

/**
 * Put a menu build on the card. It is copied beside the menu in use and
 * checked first; only then do two renames swap it in. The menu it replaces
 * stays as CARD_OLD_MENU. On any failure the menu in use is left or put back.
 * `step` is told what it is doing.
 */
#define CARD_MENU       "/sc64menu.n64"
#define CARD_NEW_MENU   "/menu/sc64menu.new"
#define CARD_OLD_MENU   "/menu/sc64menu.old"
int card_send_build (const uint8_t *data, uint64_t size, void (*step) (const char *text), card_progress_t *progress);

#endif
