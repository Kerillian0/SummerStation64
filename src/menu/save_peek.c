/**
 * @file save_peek.c
 * @brief Save peek: reads the game's save file and the game's own icons from
 *        the card, then draws a panel with two lines for each file in use.
 */

#include <libdragon.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fonts.h"
#include "menu_options.h"
#include "save_backup.h"
#include "save_peek.h"
#include "save_peek_oot.h"

#define PATH_LENGTH     (320)
#define PAD             (10)
#define TOP             (6)     /* above the first file */
#define BOTTOM          (2)
#define LINE            (26)    /* one icon line */
#define FILE_HEIGHT     (LINE * 2)
#define ICON            (OOT_ICON_SIZE)
/* Line 1 across a 270 px panel: the name (8 letters), the heart and its count, the token and its count, the deaths. */
#define HEART_X         (78)
#define TOKEN_X         (132)
#define DEATHS_X        (186)

static struct {
    bool wanted;                    /* opened; the save not read yet */
    int count;                      /* files in use */
    int number[OOT_FILES];          /* each one's file number, 1-3 */
    oot_file_t files[OOT_FILES];
    uint8_t *icons;                 /* OOT_ICONS_BYTES of the game's icons, NULL if they couldn't be read */
} peek;

static bool is_ocarina (const rom_info_t *info) {
    return info->game_code[1] == 'Z' && info->game_code[2] == 'L';  /* NZLE, NZLP, NZLJ */
}

/* Reads `size` bytes at `at`; false if the file is shorter. */
static bool read_at (FILE *f, long at, uint8_t *into, size_t size) {
    return fseek(f, at, SEEK_SET) == 0 && fread(into, 1, size, f) == size;
}

static void read_save (menu_t *menu) {
    char path[PATH_LENGTH];
    if (!save_backup_save_file(menu, path, sizeof(path))) {
        return;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        return;     /* never saved */
    }
    uint8_t header[OOT_HEADER_SIZE];
    uint8_t *bytes = malloc(OOT_FILE_BYTES);
    if (bytes && read_at(f, 0, header, sizeof(header)) && save_peek_oot_header_ok(header)) {
        const char *code = menu->load.rom_info.game_code;
        bool pal = code[3] != 'E' && code[3] != 'J';
        for (int i = 0; i < OOT_FILES; i++) {
            oot_file_t *file = &peek.files[peek.count];
            bool ok = read_at(f, save_peek_oot_file_offset(i, false), bytes, OOT_FILE_BYTES)
                && save_peek_oot_file(bytes, pal, file);
            if (!ok) {  /* the game falls back to the file's backup the same way */
                ok = read_at(f, save_peek_oot_file_offset(i, true), bytes, OOT_FILE_BYTES)
                    && save_peek_oot_file(bytes, pal, file);
            }
            if (ok) {
                peek.number[peek.count++] = i + 1;
            }
        }
    } else if (bytes) {
        debugf("Save peek: not an Ocarina of Time save (or not in N64 byte order)\n");
    }
    free(bytes);
    fclose(f);
}

/* The ROM file, read in the N64's byte order whatever order the file is in. */
typedef struct {
    FILE *f;
    rom_endianness_t order;
} rom_file_t;

static uint32_t rom_read (void *context, uint32_t at, uint8_t *into, uint32_t size) {
    rom_file_t *rom = context;
    if (fseek(rom->f, (long) at, SEEK_SET) != 0) {
        return 0;
    }
    uint32_t got = (uint32_t) fread(into, 1, size, rom->f);
    if (rom->order == ENDIANNESS_BYTE_SWAP) {
        for (uint32_t i = 0; i + 1 < got; i += 2) {
            uint8_t t = into[i]; into[i] = into[i + 1]; into[i + 1] = t;
        }
    } else if (rom->order == ENDIANNESS_LITTLE) {
        for (uint32_t i = 0; i + 3 < got; i += 4) {
            uint8_t a = into[i], b = into[i + 1];
            into[i] = into[i + 3]; into[i + 1] = into[i + 2]; into[i + 2] = b; into[i + 3] = a;
        }
    }
    return got;
}

static void read_icons (menu_t *menu) {
    uint8_t *icons = memalign(16, OOT_ICONS_BYTES);
    if (!icons) {
        return;     /* the panel says it in words instead */
    }
    rom_file_t rom = { fopen(path_get(menu->load.rom_path), "rb"), menu->load.rom_info.endianness };
    bool ok = rom.f && save_peek_oot_icons(rom_read, &rom, icons);
    if (rom.f) {
        fclose(rom.f);
    }
    if (!ok) {
        debugf("Save peek: the game's icons weren't found in this copy\n");
        free(icons);
        return;
    }
    data_cache_hit_writeback(icons, OOT_ICONS_BYTES);   /* the chip reads them from memory */
    peek.icons = icons;
}

void save_peek_open (menu_t *menu) {
    save_peek_close();
    peek.wanted = options_get(OPTION_SAVE_PANEL) && menu->load.rom_path && is_ocarina(&menu->load.rom_info);
}

void save_peek_poll (menu_t *menu) {
    if (!peek.wanted) {
        return;
    }
    peek.wanted = false;
    uint32_t started = get_ticks_ms();
    read_save(menu);
    if (peek.count > 0) {
        read_icons(menu);
    }
    debugf("Save peek: %d file(s), icons %s, %lu ms\n", peek.count, peek.icons ? "read" : "none",
        (unsigned long) (get_ticks_ms() - started));
}

void save_peek_close (void) {
    if (peek.icons) {
        rspq_wait();    /* the chip may still be drawing them */
        free(peek.icons);
    }
    memset(&peek, 0, sizeof(peek));
}

bool save_peek_shown (void) {
    return peek.count > 0;
}

int save_peek_height (void) {
    return (peek.count > 0) ? TOP + peek.count * FILE_HEIGHT + BOTTOM : 0;
}

/* Counts and names are never cut short (WRAP_NONE: the "..." check counts a
   glyph's ink past its advance, and cut a heart count of "10" that fit). */
static void text (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width,
        .align = align,
        .wrap = WRAP_NONE,
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
}

static void icon (int index, int x, int y, bool have) {
    surface_t s = surface_make_linear(peek.icons + index * OOT_ICON_BYTES, FMT_RGBA32, ICON, ICON);
    rdpq_set_prim_color(have ? RGBA32(0xFF, 0xFF, 0xFF, 0xFF) : RGBA32(0x50, 0x50, 0x50, 0x90));   /* missing: a dim shape */
    rdpq_tex_blit(&s, x, y, NULL);
}

void save_peek_draw (int x0, int y0, int x1, color_t panel) {
    if (peek.count == 0) {
        return;
    }
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_set_prim_color(panel);
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_fill_rectangle(x0, y0, x1, y0 + save_peek_height());
    rdpq_mode_pop();

    int x = x0 + PAD;
    /* Line 1: name, heart containers, Gold Skulltulas, deaths. Line 2: the
       spiritual stones, then the medallions, as on the game's own file
       screen, each lit once it's gathered. */
    if (peek.icons) {
        rdpq_mode_push();
            rdpq_set_mode_standard();
            rdpq_mode_combiner(RDPQ_COMBINER1((TEX0, 0, PRIM, 0), (TEX0, 0, PRIM, 0)));
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
            for (int i = 0; i < peek.count; i++) {
                const oot_file_t *f = &peek.files[i];
                int y = y0 + TOP + i * FILE_HEIGHT;
                icon(OOT_ICON_HEART_CONTAINER, x + HEART_X, y, true);
                icon(OOT_ICON_GOLD_SKULLTULA, x + TOKEN_X, y, true);
                for (int s = 0; s < 3; s++) {
                    icon(OOT_ICON_KOKIRI_EMERALD + s, x + s * ICON, y + LINE, (f->quest >> (18 + s)) & 1);
                }
                for (int m = 0; m < 6; m++) {
                    icon(OOT_ICON_MEDALLION_FOREST + m, x + 3 * ICON + 10 + m * ICON, y + LINE, (f->quest >> m) & 1);
                }
            }
        rdpq_mode_pop();
    }

    for (int i = 0; i < peek.count; i++) {
        const oot_file_t *f = &peek.files[i];
        int y = y0 + TOP + i * FILE_HEIGHT;
        char buffer[32];
        if (f->name[0]) {
            text(x, y + 18, HEART_X - 4, ALIGN_LEFT, STL_DEFAULT, f->name);
        } else {
            snprintf(buffer, sizeof(buffer), "File %d", peek.number[i]);
            text(x, y + 18, HEART_X - 4, ALIGN_LEFT, STL_DEFAULT, buffer);
        }
        snprintf(buffer, sizeof(buffer), "%d death%s", f->deaths, f->deaths == 1 ? "" : "s");
        text(x + DEATHS_X, y + 18, x1 - PAD - (x + DEATHS_X), ALIGN_RIGHT, STL_GRAY, buffer);
        if (peek.icons) {
            snprintf(buffer, sizeof(buffer), "%d", f->hearts);
            text(x + HEART_X + ICON + 2, y + 18, TOKEN_X - HEART_X - ICON - 4, ALIGN_LEFT, STL_DEFAULT, buffer);
            snprintf(buffer, sizeof(buffer), "%d", f->skulltulas);
            text(x + TOKEN_X + ICON + 2, y + 18, DEATHS_X - TOKEN_X - ICON - 4, ALIGN_LEFT, STL_DEFAULT, buffer);
        } else {    /* no icons: the same in words */
            snprintf(buffer, sizeof(buffer), "%d hearts", f->hearts);
            text(x + HEART_X, y + 18, DEATHS_X - HEART_X - 4, ALIGN_LEFT, STL_DEFAULT, buffer);
            snprintf(buffer, sizeof(buffer), "Stones %d/3, Medallions %d/6", f->stones, f->medallions);
            text(x, y + LINE + 18, x1 - PAD - x, ALIGN_LEFT, STL_GRAY, buffer);
        }
    }
}
