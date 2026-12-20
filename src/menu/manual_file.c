/**
 * @file manual_file.c
 * @brief A game's manual in cart memory (see manual_file.h).
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <libdragon.h>
#include <libcart/cart.h>
#include <fatfs/ff.h>
#include <fatfs/diskio.h>

#include "manual_file.h"
#include "utils/fs.h"

#define FOLDER          "sd:/menu/manuals/"
#define SECTOR          (512)
#define CHUNK           (64 * 1024)     /* about 4 ms of the card */
#define MAX_RUNS        (32)

/* Spare cart memory from 8 MB (the menu file is at most 6 MB) to 45.5 MB,
   under the crash log's copy (0x12FF0000, log_file.c) and the box art's
   index (0x13000000, baked_art.c). A page has a slot of its own size; in a
   manual of more pages than slots the far ones share. A game loaded over it
   starts straight away, and opening a manual starts empty. */
#define CACHE_PI        (0x10800000UL)
#define SLOTS           (60)

static struct {
    int page;           /* -1: empty */
    uint32_t got;       /* bytes of it here, from its start */
} slots[SLOTS];

static FIL file;
static int page_count = 0;
static manual_page_t *pages = NULL;
static bool failed = false;

/* Where the file lies on the card (as baked_art.c does it). */
static struct {
    uint32_t first, count, sector;
} runs[MAX_RUNS];
static int run_count = 0;   /* 0: not mapped, read through FatFs */

bool manual_file_find (const char *code, char *path, size_t size) {
    path[0] = '\0';
    if (cart_type != CART_SC || !code) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if (!isalnum((unsigned char) code[i])) {
            return false;
        }
    }
    for (int own = 1; own >= 0; own--) {
        char region = own ? code[3] : 'E';
        if (!own && code[3] == 'E') {
            break;
        }
        snprintf(path, size, FOLDER "%.3s%c.pak", code, region);
        FILINFO info;
        if (f_stat(strip_fs_prefix((char *) path), &info) == FR_OK && !(info.fattrib & AM_DIR)) {
            return true;
        }
    }
    path[0] = '\0';
    return false;
}

static void map_runs (void) {
    FATFS *fs = file.obj.fs;
    uint32_t cluster_bytes = (uint32_t) fs->csize * SECTOR;
    uint32_t clusters = ((uint32_t) f_size(&file) + cluster_bytes - 1) / cluster_bytes;
    run_count = 0;
    for (uint32_t c = 0; c < clusters; c++) {
        if (f_lseek(&file, c * cluster_bytes + SECTOR / 2) != FR_OK || file.clust < 2 || file.clust >= fs->n_fatent) {
            run_count = 0;
            return;
        }
        uint32_t sector = fs->database + (uint32_t) fs->csize * (file.clust - 2);
        if (run_count > 0 && runs[run_count - 1].sector + runs[run_count - 1].count * fs->csize == sector) {
            runs[run_count - 1].count++;
        } else if (run_count < MAX_RUNS) {
            runs[run_count].first = c;
            runs[run_count].count = 1;
            runs[run_count].sector = sector;
            run_count++;
        } else {
            run_count = 0;      /* in too many pieces: the slower way */
            return;
        }
    }
}

/* Whole sectors from the file into cart memory. */
static bool read_to_cart (uint32_t offset, uint32_t bytes, uint32_t to) {
    if (run_count == 0) {
        UINT got = 0;
        return f_lseek(&file, offset) == FR_OK && f_read(&file, (void *) to, bytes, &got) == FR_OK && got == bytes;
    }
    FATFS *fs = file.obj.fs;
    uint32_t sector = offset / SECTOR, left = bytes / SECTOR;
    while (left > 0) {
        uint32_t cluster = sector / fs->csize;
        int r = 0;
        while (r < run_count && !(cluster >= runs[r].first && cluster < runs[r].first + runs[r].count)) {
            r++;
        }
        if (r == run_count) {
            return false;
        }
        uint32_t into = sector - runs[r].first * fs->csize;
        uint32_t here = runs[r].count * fs->csize - into;
        uint32_t n = (left < here) ? left : here;
        if (disk_read(fs->pdrv, (BYTE *) to, runs[r].sector + into, n) != RES_OK) {
            return false;
        }
        sector += n;
        left -= n;
        to += n * SECTOR;
    }
    return true;
}

void manual_file_close (void) {
    if (page_count > 0) {
        f_close(&file);
    }
    page_count = 0;
    free(pages);
    pages = NULL;
    run_count = 0;
    failed = false;
}

bool manual_file_open (const char *path) {
    manual_file_close();
    uint64_t began = get_ticks_us();
    if (f_open(&file, strip_fs_prefix((char *) path), FA_READ) != FR_OK) {
        debugf("Manual: could not open %s\n", path);
        return false;
    }
    uint8_t sector[SECTOR] __attribute__((aligned(16)));
    UINT got = 0;
    uint32_t bytes = (uint32_t) f_size(&file);
    int count = (f_read(&file, sector, SECTOR, &got) == FR_OK && got == SECTOR) ? manual_pak_pages(sector, bytes) : 0;
    bool ok = (count > 0);
    if (ok) {
        pages = malloc(sizeof(manual_page_t) * count);
        ok = (pages != NULL);
    }
    const int in_sector = SECTOR / MANUAL_PAK_RECORD;
    for (int i = 0; ok && i < count; i++) {
        if (i % in_sector == 0) {
            ok = f_read(&file, sector, SECTOR, &got) == FR_OK && got == SECTOR;
        }
        ok = ok && manual_pak_page(sector + (i % in_sector) * MANUAL_PAK_RECORD, bytes, &pages[i]);
    }
    if (!ok) {
        debugf("Manual: %s is not one this menu reads\n", path);
        free(pages);
        pages = NULL;
        f_close(&file);
        return false;
    }
    page_count = count;
    for (int i = 0; i < SLOTS; i++) {
        slots[i].page = -1;
        slots[i].got = 0;
    }
    map_runs();
    debugf("Manual: %s, %d pages, %d KB, opened in %d ms, %d piece(s) on the card\n", path, count,
        (int) (bytes / 1024), (int) ((get_ticks_us() - began) / 1000), run_count);
    return true;
}

int manual_file_pages (void) {
    return page_count;
}

const manual_page_t *manual_file_page (int page) {
    return (page >= 0 && page < page_count) ? &pages[page] : NULL;
}

bool manual_file_failed (void) {
    return failed;
}

uint32_t manual_file_at (int page, uint32_t bytes) {
    if (page < 0 || page >= page_count) {
        return 0;
    }
    int s = page % SLOTS;
    return (slots[s].page == page && slots[s].got >= bytes) ? CACHE_PI + (uint32_t) s * MANUAL_PAGE_MOST : 0;
}

/* The nearest page within `far` of `near` that isn't here yet, whole or only its small picture. */
static int next_wanted (int near, int far, bool whole) {
    for (int d = 0; d <= far; d++) {
        for (int side = 0; side < 2; side++) {
            int page = side ? near - d : near + d;      /* ahead first */
            if (page >= 0 && page < page_count && !manual_file_at(page, whole ? pages[page].size : pages[page].big_at)) {
                return page;
            }
        }
    }
    return -1;
}

void manual_file_stream (int near, uint32_t us) {
    /* With more pages than slots, only as far as no two pages share one. */
    int reach = (page_count <= SLOTS) ? page_count : (SLOTS - 1) / 2;
    uint64_t began = get_ticks_us();
    while (page_count > 0 && !failed && (get_ticks_us() - began) < us) {
        bool whole = false;
        int page = next_wanted(near, (reach < 4) ? reach : 4, false);   /* the openings around this one */
        if (page < 0) {
            page = next_wanted(near, (reach < 2) ? reach : 2, true);    /* ready to be read close up */
            whole = true;
        }
        if (page < 0) {
            page = next_wanted(near, reach, false);
            whole = false;
        }
        if (page < 0) {
            page = next_wanted(near, reach, true);
            whole = true;
        }
        if (page < 0) {
            return;     /* all here */
        }
        int s = page % SLOTS;
        if (slots[s].page != page) {
            slots[s].page = page;
            slots[s].got = 0;
        }
        uint32_t need = (whole ? pages[page].size : pages[page].big_at) - slots[s].got;
        uint32_t bytes = (need < CHUNK) ? need : CHUNK;
        if (!read_to_cart(pages[page].offset + slots[s].got, bytes, CACHE_PI + (uint32_t) s * MANUAL_PAGE_MOST + slots[s].got)) {
            debugf("Manual: the card could not read page %d\n", page + 1);
            failed = true;
            return;
        }
        slots[s].got += bytes;
    }
}
