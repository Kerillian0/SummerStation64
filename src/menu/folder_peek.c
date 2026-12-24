/**
 * @file folder_peek.c
 * @brief What the highlighted line on the Folders tab is (see folder_peek.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>
#include <fatfs/ff.h>

#include "baked_art.h"
#include "cart_load.h"
#include "dd_pair.h"
#include "folder_peek.h"
#include "game_index.h"
#include "path.h"
#include "play_stats.h"
#include "png_decoder.h"
#include "retro.h"
#include "rom_info.h"
#include "utils/fs.h"

#define REST_MS         (150)       /* the highlight still this long first */
#define STEP_MS         (9)         /* reading a folder, or loading its covers: no new piece after this long in a frame */
#define CANDIDATES      (12)        /* games whose covers are tried, to fill the 6 places */
#define CARD_TRIES      (6)         /* pictures looked for on the card, not in the pack: a search each */
#define PACK_MIN_FREE   (288 * 1024)    /* the memory reserve plus a cover (as the shelf's spines) */
#define CARD_MIN_FREE   (512 * 1024)    /* a picture unpacked from the card is far larger */

/* The files that are games: browser.c's extensions. */
static const char *rom_extensions[] = { "z64", "n64", "v64", "rom", NULL };
static const char *disk_extensions[] = { "ndd", NULL };
static const char *emulator_extensions[] = { "nes", "sfc", "smc", "gb", "gbc", "sms", "gg", "sg", "chf", "rzx", "mx1", "mx2", "emu", NULL };

typedef struct {
    char *name;
    entry_type_t type;
    int64_t size;
    time_t played;
    char code[4];       /* a ROM's, if the game list knows it */
    bool packed;        /* its cover is in the pack: quick to have */
} candidate_t;

static folder_peek_t peek;
static uint32_t peek_key = 0;       /* the line `peek` is about, 0: none yet */
static uint32_t resting_key = 0;
static uint64_t resting_since = 0;

static candidate_t candidates[CANDIDATES];
static int candidate_count = 0, candidate_next = 0;
static int card_tries = 0;

static DIR dir;
static bool dir_open = false;
static uint32_t read_us = 0;        /* for the log */
static uint32_t read_frames = 0;

/* For the log: how long after the highlight stopped the pictures were here. */
static void settled_now (const char *what) {
    peek.settled = true;
    debugf("folder peek: %s: %d covers, %d ms after the highlight stopped\n", what, peek.covers, (int) (get_ticks_ms() - resting_since));
}

static uint32_t hash_more (uint32_t h, const char *s) {
    for (; s && *s; s++) {
        h = (h ^ (uint8_t) *s) * 16777619u;
    }
    return (h ^ '/') * 16777619u;
}

/* Which line is highlighted: its folder, name and size. 0: none, or inside a zip. */
static uint32_t line_key (menu_t *menu) {
    const entry_t *entry = menu->browser.entry;
    if (!entry || menu->browser.archive || menu->browser.entries <= 0) {
        return 0;
    }
    uint32_t h = hash_more(2166136261u, path_get(menu->browser.directory));
    h = hash_more(h ^ (uint32_t) entry->size, entry->name);
    return h ? h : 1;
}

static bool memory_free_for (int bytes) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    return (heap.total - heap.used) >= bytes;
}

static void drop (bool on_screen) {
    if (dir_open) {
        f_closedir(&dir);
        dir_open = false;
    }
    for (int i = 0; i < candidate_count; i++) {
        free(candidates[i].name);
    }
    memset(candidates, 0, sizeof(candidates));
    candidate_count = candidate_next = card_tries = 0;
    for (int i = 0; i < peek.covers; i++) {
        bool pack = on_screen ? baked_art_free(peek.cover[i]) : baked_art_free_unused(peek.cover[i]);
        if (!pack) {
            ui_components_boxart_free(peek.cover[i]);   /* also stops a picture being unpacked */
        }
    }
    memset(&peek, 0, sizeof(peek));
    peek_key = 0;
}

void folder_peek_reset (void) {
    drop(true);
    resting_key = 0;
}

const folder_peek_t *folder_peek_get (menu_t *menu) {
    return (peek_key != 0 && peek_key == line_key(menu)) ? &peek : NULL;
}

/* ---------- reading a folder ---------- */

/* Is `a` to be shown before `b`? Played last first, then those in the pack. */
static bool before (const candidate_t *a, const candidate_t *b) {
    if (a->played != b->played) {
        return a->played > b->played;
    }
    return a->packed && !b->packed;
}

static void candidate_add (const char *folder, const char *name, entry_type_t type, int64_t size) {
    candidate_t c = { .type = type, .size = size };
    path_t *path = path_create(folder);
    path_push(path, (char *) name);
    play_stats_get(path_get(path), &c.played);
    if (type == ENTRY_TYPE_ROM) {
        const game_index_entry_t *known = game_index_find(path_get(path), size);
        if (known && !game_index_is_homebrew(known->code)) {
            memcpy(c.code, known->code, 4);
            char code[5] = { c.code[0], c.code[1], c.code[2], c.code[3], '\0' };
            c.packed = baked_art_has(code, IMAGE_BOXART_FRONT);
        }
    }
    path_free(path);
    if (type == ENTRY_TYPE_ROM && !c.code[0]) {
        return;     /* not seen on a cover tab yet, or homebrew: its file would have to be read */
    }
    /* The same cover once (two versions of a game): the one played last. */
    for (int i = 0; c.code[0] && i < candidate_count; i++) {
        if (memcmp(candidates[i].code, c.code, 4) == 0) {
            if (!before(&c, &candidates[i])) {
                return;
            }
            free(candidates[i].name);
            memmove(&candidates[i], &candidates[i + 1], (candidate_count - i - 1) * sizeof(candidate_t));
            candidate_count--;
            break;
        }
    }
    int at = candidate_count;
    while (at > 0 && before(&c, &candidates[at - 1])) {
        at--;
    }
    if (at >= CANDIDATES || !(c.name = strdup(name))) {
        return;
    }
    if (candidate_count == CANDIDATES) {
        free(candidates[--candidate_count].name);
    }
    memmove(&candidates[at + 1], &candidates[at], (candidate_count - at) * sizeof(candidate_t));
    candidates[at] = c;
    candidate_count++;
}

static void folder_step (menu_t *menu, const char *folder) {
    static FILINFO info;
    uint32_t began = TICKS_READ();
    read_frames++;
    do {
        if (f_readdir(&dir, &info) != FR_OK || !info.fname[0]) {
            f_closedir(&dir);
            dir_open = false;
            peek.counted = true;
            read_us += TICKS_TO_US(TICKS_SINCE(began));
            debugf("folder peek: %s: %d games, %d folders, %d files, read in %d ms over %d frames\n", folder,
                   peek.games, peek.folders, peek.files, (int) (read_us / 1000), (int) read_frames);
            return;
        }
        if (!menu->settings.show_protected_entries && (info.fname[0] == '.' || (info.fattrib & (AM_HID | AM_SYS)))) {
            continue;
        }
        if (info.fattrib & AM_DIR) {
            if (menu->settings.show_saves_folder || strcmp(info.fname, SAVE_DIRECTORY_NAME) != 0) {
                peek.folders++;
            }
            continue;
        }
        entry_type_t type = file_has_extensions(info.fname, rom_extensions) ? ENTRY_TYPE_ROM
            : file_has_extensions(info.fname, disk_extensions) ? ENTRY_TYPE_DISK
            : file_has_extensions(info.fname, emulator_extensions) ? ENTRY_TYPE_EMULATOR : ENTRY_TYPE_OTHER;
        if (type == ENTRY_TYPE_OTHER) {
            peek.files++;
            continue;
        }
        peek.games++;
        candidate_add(folder, info.fname, type, (int64_t) info.fsize);
    } while (TICKS_TO_US(TICKS_SINCE(began)) < STEP_MS * 1000);
    read_us += TICKS_TO_US(TICKS_SINCE(began));
}

/* ---------- covers ---------- */

/* A game's front cover: from the pack, else (if `card`) from the card.
   `look` allows reading the game's own file when its code isn't known. */
static component_boxart_t *cover_load (menu_t *menu, path_t *path, entry_type_t type, int64_t size, bool small, bool card, bool look) {
    char code[5] = "", title[GAME_INDEX_TITLE_LENGTH + 1] = "";
    if (type == ENTRY_TYPE_EMULATOR) {
        return card ? retro_art_load(menu->storage_prefix, path_get(path), IMAGE_BOXART_FRONT) : NULL;
    }
    if (type == ENTRY_TYPE_DISK) {
        if (!dd_pair_disk_id(path, code)) {
            return NULL;
        }
    } else {
        const game_index_entry_t *known = game_index_find(path_get(path), size);
        if (known && !game_index_is_homebrew(known->code)) {
            memcpy(code, known->code, 4);
        } else if (!look || !game_index_read_header(path_get(path), code, title)) {
            return NULL;
        } else {
            game_index_homebrew_by_title(code);
        }
    }
    code[4] = '\0';
    component_boxart_t *art = baked_art_load_row(code, IMAGE_BOXART_FRONT, small);
    if (!art && card && baked_art_card_ok(menu->storage_prefix, code)) {
        art = ui_components_boxart_init(menu->storage_prefix, code, title, IMAGE_BOXART_FRONT);
    }
    return art;
}

/* One more cover of the folder, or none this frame. */
static void covers_step (menu_t *menu, const char *folder) {
    if (candidate_next >= candidate_count || peek.covers >= FOLDER_PEEK_COVERS || !memory_free_for(PACK_MIN_FREE)) {
        settled_now(folder);
        return;
    }
    candidate_t *c = &candidates[candidate_next];
    bool card = !c->packed && is_memory_expanded() && card_tries < CARD_TRIES && memory_free_for(CARD_MIN_FREE);
    if (card && png_decoder_busy()) {
        return;     /* it unpacks one picture at a time */
    }
    candidate_next++;
    if (!c->packed && c->type != ENTRY_TYPE_DISK && !card) {
        return;
    }
    if (!c->packed) {
        card_tries++;
    }
    path_t *path = path_create(folder);
    path_push(path, c->name);
    component_boxart_t *art = cover_load(menu, path, c->type, c->size, true, card, false);
    path_free(path);
    if (art) {
        peek.cover[peek.covers++] = art;
    }
}

void folder_peek_update (menu_t *menu) {
    uint32_t key = line_key(menu);
    if (key != resting_key) {
        resting_key = key;
        resting_since = get_ticks_ms();
    }
    if (peek_key != key && peek_key != 0) {
        drop(false);    /* the frame just drawn didn't use its pictures */
        return;
    }
    if (key == 0 || peek.settled || (get_ticks_ms() - resting_since) < REST_MS) {
        return;
    }
    const entry_t *entry = menu->browser.entry;
    path_t *path = path_clone_push(menu->browser.directory, entry->name);
    if (entry->type == ENTRY_TYPE_DIR) {
        if (peek_key == 0) {
            peek_key = key;
            read_us = read_frames = 0;
            dir_open = (f_opendir(&dir, strip_fs_prefix(path_get(path))) == FR_OK);
            peek.settled = !dir_open;
        } else if (dir_open) {
            folder_step(menu, path_get(path));
        } else {
            /* Two or three from the pack a frame; one from the card, which takes longer. */
            uint32_t began = TICKS_READ();
            int tries = card_tries;
            do {
                covers_step(menu, path_get(path));
            } while (!peek.settled && card_tries == tries && !png_decoder_busy() && TICKS_TO_US(TICKS_SINCE(began)) < STEP_MS * 1000);
        }
    } else if (entry->type == ENTRY_TYPE_ROM || entry->type == ENTRY_TYPE_DISK || entry->type == ENTRY_TYPE_EMULATOR) {
        if (!png_decoder_busy()) {      /* the picture before may still be unpacking */
            peek_key = key;
            component_boxart_t *art = memory_free_for(PACK_MIN_FREE) ? cover_load(menu, path, entry->type, entry->size, false, true, true) : NULL;
            if (art) {
                peek.cover[peek.covers++] = art;
            }
            settled_now(entry->name);
        }
    } else {
        peek_key = key;
        peek.settled = true;
    }
    path_free(path);
}
