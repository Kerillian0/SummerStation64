/**
 * @file title_logo.c
 * @brief The selected game's title logo, read while its cover rests (see title_logo.h).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "carousel_art.h"
#include "cover_list.h"
#include "title_logo.h"

#define LOGO_FILE       "logo.sprite"
#define MIN_FREE        (2560 * 1024)       /* above what keeps the covers loaded while Game info is open (carousel_art.c) */

static enum { ASK, FIND_OWN, FIND_ANY, READ, READY, NONE } state = ASK;
static char code[5];
static char path[96];
static FILE *file = NULL;
static int size = 0;
static uint32_t asked_at = 0;           /* for the log */
static sprite_t *logo = NULL;

bool title_logo_path (menu_t *menu, const char *c, int letters, char *out, size_t out_size) {
    for (int i = 0; i < 4; i++) {
        if (!((c[i] >= 'A' && c[i] <= 'Z') || (c[i] >= 'a' && c[i] <= 'z') || (c[i] >= '0' && c[i] <= '9'))) {
            return false;
        }
    }
    const char *prefix = menu->storage_prefix;
    const char *slash = (prefix[0] && prefix[strlen(prefix) - 1] == '/') ? "" : "/";
    if (letters == 4) {
        snprintf(out, out_size, "%s%smenu/metadata/%c/%c/%c/%c/" LOGO_FILE, prefix, slash, c[0], c[1], c[2], c[3]);
    } else {
        snprintf(out, out_size, "%s%smenu/metadata/%c/%c/%c/" LOGO_FILE, prefix, slash, c[0], c[1], c[2]);
    }
    return true;
}

void title_logo_drop (void) {
    if (file) {
        fclose(file);
        file = NULL;
    }
    if (logo) {
        sprite_free(logo);      /* never drawn while it is ours: nothing to wait for */
        logo = NULL;
    }
    state = ASK;
}

static bool memory_free_for (int bytes) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    return (heap.total - heap.used) >= bytes;
}

/* Opened at once, not looked up first: each search by name takes about 9 ms. */
static void look (menu_t *menu, int letters) {
    struct stat st;
    if (!title_logo_path(menu, code, letters, path, sizeof(path))) {
        state = NONE;
        return;
    }
    file = fopen(path, "rb");
    if (!file) {
        state = (letters == 4) ? FIND_ANY : NONE;
        return;
    }
    setbuf(file, NULL);
    if (fstat(fileno(file), &st) != 0 || st.st_size <= 0 || st.st_size > TITLE_LOGO_MAX_BYTES) {
        title_logo_drop();
        state = NONE;
        return;
    }
    size = (int) st.st_size;
    state = READ;
}

/* Whole: 10-30 ms, one late frame while nothing moves. In slices of 3 ms it
   took about a second, and the player had pressed A by then (2026-12-23). */
static void read_it (void) {
    uint32_t began = get_ticks_ms();
    void *buffer = asset_loadf(file, &size);
    logo = sprite_load_buf(buffer, size);
    logo->flags |= SPRITE_FLAGS_OWNEDBUFFER;    /* sprite_free frees the buffer */
    fclose(file);
    file = NULL;
    state = READY;
    debugf("title logo: %.4s ready, read in %d ms, %d ms after it was asked for\n", code,
        (int) (get_ticks_ms() - began), (int) (get_ticks_ms() - asked_at));
}

void title_logo_poll (menu_t *menu, int index) {
    switch (state) {
        case ASK: {
            const cover_list_t *covers = cover_list_current(menu);
            bool ask = is_memory_expanded() && memory_free_for(MIN_FREE) && index >= 0 && index < covers->entries
                && covers->list[index].type == ENTRY_TYPE_ROM && carousel_art_code(menu, index, code);
            state = ask ? FIND_OWN : NONE;
            asked_at = get_ticks_ms();
            break;
        }
        case FIND_OWN:
            look(menu, 4);
            break;
        case FIND_ANY:
            look(menu, 3);
            break;
        case READ:
            read_it();
            break;
        case READY:
        case NONE:
            break;
    }
}

sprite_t *title_logo_take (const char *wanted) {
    sprite_t *ready = NULL;
    if (state == READY && memcmp(code, wanted, 4) == 0) {
        ready = logo;
        logo = NULL;
    }
    title_logo_drop();
    return ready;
}
