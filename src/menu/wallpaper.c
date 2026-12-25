#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#include "wallpaper.h"
#include "baked_art.h"
#include "carousel_art.h"
#include "menu_options.h"
#include "profiles.h"
#include "safe_file.h"
#include "safe_mode.h"
#include "ui_components.h"

#define TINY_WIDTH      (40)        /* about this many pixels across: blurred enough when stretched */
#define BRIGHT          (0x50)      /* drawn at about a third of its brightness, so what sits on it stays readable */
#define DIP_MS          (160)       /* down to dark, then up again with the next cover */
#define FILE_MAGIC      (0x53535750)    /* "SSWP" */
#define PICTURE_BRIGHT  (0x5F)      /* as dark as background.c makes the whole picture */
#define PICTURE_WIDTH   (160)       /* the small copy, at most: 38 KB */
#define PICTURE_HEIGHT  (120)
#define PICTURE_MAGIC   (0x424B4731)    /* background.c's file: this, width, height, size, then 16-bit pixels */

static const char *names[WALLPAPER_COUNT] = { "Theme", "Selected Cover", "Chosen Cover", "Picture" };

/* Selected Cover: the picture shown, and the next one waiting for the dip's middle. */
static surface_t shown_pic;
static surface_t next_pic;
static uint32_t wanted_key = 0;     /* the cover asked for last (0: none) */
static bool next_waiting = false;
static uint32_t dip_since = 0;      /* 0: not dipping */
static bool cover_row_frame = false;

/* Chosen Cover, read from the card once per player. */
static surface_t chosen_pic;
static int chosen_generation = -1;

/* Picture, without the Expansion Pak: its small copy, made once from the file. */
static surface_t picture_pic;
static bool picture_tried = false;

const char *wallpaper_name (int choice) {
    if (choice == WALLPAPER_PICTURE && !ui_components_background_has_picture()) {
        return "Picture (None Yet)";
    }
    return (choice >= 0 && choice < WALLPAPER_COUNT) ? names[choice] : "";
}

static int mode (void) {
    if (safe_mode_active()) {
        return WALLPAPER_THEME;
    }
    /* Up to v0.7 a background picture showed whatever Wallpaper said: a player
       who has one keeps it, once. */
    if (!options_get(OPTION_WALLPAPER_MOVED) && ui_components_background_has_picture()) {
        options_change(OPTION_WALLPAPER, WALLPAPER_PICTURE);
        options_change(OPTION_WALLPAPER_MOVED, 1);
    }
    return options_get(OPTION_WALLPAPER);
}

static void pic_free (surface_t *pic) {
    if (pic->buffer) {
        rspq_wait();    /* the chip may still be drawing from it */
        surface_free(pic);
    }
    memset(pic, 0, sizeof(*pic));
}

/* A tiny copy of a cover: each pixel the average of a block of it (see-through pixels left out). */
static surface_t shrink (const surface_t *image) {
    surface_t out = { 0 };
    const uint16_t *palette = (surface_get_format(image) == FMT_CI8) ? baked_art_palette(image) : NULL;
    if (surface_get_format(image) != FMT_RGBA16 && !palette) {
        return out;
    }
    int f = (image->width + TINY_WIDTH - 1) / TINY_WIDTH;
    if (f < 1) {
        f = 1;
    }
    int w = image->width / f, h = image->height / f;
    if (w < 1 || h < 1) {
        return out;
    }
    out = surface_alloc(FMT_RGBA16, w, h);
    if (!out.buffer) {
        return out;
    }
    for (int y = 0; y < h; y++) {
        uint16_t *dst = (uint16_t *) ((uint8_t *) out.buffer + y * out.stride);
        for (int x = 0; x < w; x++) {
            int r = 0, g = 0, b = 0, n = 0;
            for (int sy = 0; sy < f; sy++) {
                const uint8_t *line = (const uint8_t *) image->buffer + (y * f + sy) * image->stride;
                for (int sx = 0; sx < f; sx++) {
                    int at = x * f + sx;
                    uint16_t p = palette ? palette[line[at]] : ((const uint16_t *) line)[at];
                    if (!(p & 1)) {
                        continue;   /* see-through (a cartridge's cut-out edge) */
                    }
                    r += (p >> 11) & 0x1F;
                    g += (p >> 6) & 0x1F;
                    b += (p >> 1) & 0x1F;
                    n++;
                }
            }
            dst[x] = n ? (uint16_t) (((r / n) << 11) | ((g / n) << 6) | ((b / n) << 1) | 1) : 1;
        }
    }
    return out;
}

/* The tiny picture stretched to cover the screen, only within (x0, y0)-(x1, y1). */
static void draw_pic (const surface_t *pic, int x0, int y0, int x1, int y1, int bright, int alpha) {
    bool strips = pic->stride * pic->height > 4096;     /* too big for the chip's texture memory: drawn in strips, which must overlap */
    int sw = display_get_width(), sh = display_get_height();
    float scale_x = (float) sw / pic->width;
    float scale_y = (float) sh / pic->height;
    float scale = (scale_x > scale_y) ? scale_x : scale_y;
    int w = (int) (pic->width * scale);
    int h = (int) (pic->height * scale);
    int b = (bright * ((pic == &picture_pic) ? PICTURE_BRIGHT : BRIGHT)) / 255;

    rdpq_set_scissor(x0, y0, x1, y1);
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_set_prim_color(RGBA32(b, b, b, alpha));
        rdpq_mode_combiner(RDPQ_COMBINER_TEX_FLAT);
        if (alpha < 255) {
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        }
        if (strips) {
            rdpq_mode_dithering(DITHER_BAYER_NONE);
        }
        rdpq_tex_blit(pic, (sw - w) / 2, (sh - h) / 2, &(rdpq_blitparms_t) {
            .scale_x = scale,
            .scale_y = scale,
            .filtering = strips,
        });
    rdpq_mode_pop();
    rdpq_set_scissor(0, 0, sw, sh);
}

/* ---------- Chosen Cover ---------- */

static void chosen_load (void) {
    if (chosen_generation == profiles_generation()) {
        return;
    }
    chosen_generation = profiles_generation();
    pic_free(&chosen_pic);
    FILE *f = fopen(profiles_file("wallpaper.bin"), "rb");
    if (!f) {
        return;
    }
    uint32_t head[2];
    if (fread(head, sizeof(head), 1, f) == 1 && head[0] == FILE_MAGIC) {
        int w = head[1] >> 16, h = head[1] & 0xFFFF;
        if (w > 0 && w <= 128 && h > 0 && h <= 128) {
            chosen_pic = surface_alloc(FMT_RGBA16, w, h);
            if (chosen_pic.buffer) {
                bool ok = true;
                for (int y = 0; y < h && ok; y++) {
                    ok = fread((uint8_t *) chosen_pic.buffer + y * chosen_pic.stride, w * 2, 1, f) == 1;
                }
                if (!ok) {
                    pic_free(&chosen_pic);
                }
            }
        }
    }
    fclose(f);
}

bool wallpaper_use_cover (menu_t *menu, int index) {
    surface_t *image = NULL;
    uint32_t key = 0;
    if (carousel_art_picture(menu, index, true, &image, &key) != ART_TINT_KNOWN) {   /* the side showing, back included */
        return false;
    }
    surface_t pic = shrink(image);
    if (!pic.buffer) {
        return false;
    }
    char path[200], temp[200];
    snprintf(path, sizeof(path), "%s", profiles_file("wallpaper.bin"));
    snprintf(temp, sizeof(temp), "%s", profiles_file("wallpaper.tmp"));
    FILE *f = fopen(temp, "wb");
    bool ok = (f != NULL);
    if (ok) {
        uint32_t head[2] = { FILE_MAGIC, ((uint32_t) pic.width << 16) | pic.height };
        ok = fwrite(head, sizeof(head), 1, f) == 1;
        for (int y = 0; y < pic.height && ok; y++) {
            ok = fwrite((uint8_t *) pic.buffer + y * pic.stride, pic.width * 2, 1, f) == 1;
        }
        ok = (fclose(f) == 0) && ok;
    }
    if (!ok || !safe_file_replace(temp, path)) {
        debugf("wallpaper: could not save %s\n", path);
        surface_free(&pic);
        return false;
    }
    pic_free(&chosen_pic);
    chosen_pic = pic;
    chosen_generation = profiles_generation();
    options_change(OPTION_WALLPAPER, WALLPAPER_CHOSEN);
    debugf("wallpaper: chosen cover saved (%dx%d)\n", pic.width, pic.height);
    return true;
}

/* ---------- Picture ---------- */

/* The small copy: each pixel the average of a block of the whole picture, read
   a line at a time (the whole one doesn't fit in memory). */
static bool picture_shrink (FILE *f) {
    uint32_t head[4];
    if (fread(head, sizeof(head), 1, f) != 1 || head[0] != PICTURE_MAGIC) {
        return false;
    }
    int width = head[1], height = head[2];
    if (width < 1 || width > 640 || height < 1 || height > 480 || head[3] != (uint32_t) (width * height * 2)) {
        return false;
    }
    int f_x = (width + PICTURE_WIDTH - 1) / PICTURE_WIDTH;
    int f_y = (height + PICTURE_HEIGHT - 1) / PICTURE_HEIGHT;
    int block = (f_x > f_y) ? f_x : f_y;
    int w = width / block, h = height / block;
    if (w < 1 || h < 1) {
        return false;
    }
    uint16_t *lines = malloc(width * block * 2);
    picture_pic = surface_alloc(FMT_RGBA16, w, h);
    bool ok = lines && picture_pic.buffer;
    for (int y = 0; y < h && ok; y++) {
        ok = fread(lines, width * block * 2, 1, f) == 1;
        uint16_t *dst = (uint16_t *) ((uint8_t *) picture_pic.buffer + y * picture_pic.stride);
        for (int x = 0; x < w && ok; x++) {
            int r = 0, g = 0, b = 0;
            for (int sy = 0; sy < block; sy++) {
                for (int sx = 0; sx < block; sx++) {
                    uint16_t p = lines[(sy * width) + (x * block) + sx];
                    r += (p >> 11) & 0x1F;
                    g += (p >> 6) & 0x1F;
                    b += (p >> 1) & 0x1F;
                }
            }
            int n = block * block;
            dst[x] = (uint16_t) (((r / n) << 11) | ((g / n) << 6) | ((b / n) << 1) | 1);
        }
    }
    free(lines);
    if (!ok) {
        pic_free(&picture_pic);
    }
    return ok;
}

static void picture_load (void) {
    if (picture_tried) {
        return;
    }
    picture_tried = true;
    const char *path = ui_components_background_path();
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) {
        return;
    }
    uint32_t started = get_ticks_ms();
    bool ok = picture_shrink(f);
    fclose(f);
    debugf("wallpaper: small copy of the picture %s (%dx%d, %d ms)\n", ok ? "made" : "failed",
        picture_pic.width, picture_pic.height, (int) (get_ticks_ms() - started));
}

static void picture_forget (void) {
    pic_free(&picture_pic);
    picture_tried = false;
}

bool wallpaper_picture_wanted (void) {
    return mode() == WALLPAPER_PICTURE;
}

void wallpaper_picture_set (void) {
    picture_forget();
    options_change(OPTION_WALLPAPER, WALLPAPER_PICTURE);
    options_change(OPTION_WALLPAPER_MOVED, 1);
    options_flush();    /* the console may be switched off next */
}

void wallpaper_picture_removed (void) {
    picture_forget();
    if (options_get(OPTION_WALLPAPER) == WALLPAPER_PICTURE) {
        options_change(OPTION_WALLPAPER, WALLPAPER_THEME);
        options_flush();
    }
}

/* ---------- Selected Cover ---------- */

void wallpaper_frame_begin (void) {
    if (picture_pic.buffer && mode() != WALLPAPER_PICTURE) {
        picture_forget();
    }
    cover_row_frame = false;
}

void wallpaper_cover_row (menu_t *menu, int index) {
    cover_row_frame = true;
    if (mode() != WALLPAPER_SELECTED) {
        return;
    }
    surface_t *image = NULL;
    uint32_t key = 0;
    art_tint_state_t state = carousel_art_picture(menu, index, false, &image, &key);
    if (state == ART_TINT_PENDING) {
        return;     /* keep what is shown until the new cover's art is in */
    }
    if (state != ART_TINT_KNOWN) {
        key = 0;    /* no cover: the theme's background */
    }
    if (key == wanted_key) {
        return;
    }
    wanted_key = key;
    pic_free(&next_pic);
    if (key) {
        next_pic = shrink(image);
    }
    next_waiting = true;
    /* With nothing shown yet, no need to go down first: start halfway, coming up. */
    uint32_t now = get_ticks_ms();
    dip_since = shown_pic.buffer ? now : now - DIP_MS;
    if (dip_since == 0) {
        dip_since = 1;
    }
}

/* The brightness the dip asks for now (255 at rest), swapping pictures at its middle. */
static int dip_bright (void) {
    if (!dip_since) {
        return 255;
    }
    uint32_t t = get_ticks_ms() - dip_since;
    if (t < DIP_MS) {
        return 255 - (int) ((t * 255) / DIP_MS);
    }
    if (next_waiting) {
        pic_free(&shown_pic);
        shown_pic = next_pic;
        memset(&next_pic, 0, sizeof(next_pic));
        next_waiting = false;
    }
    if (t < 2 * DIP_MS) {
        return (int) (((t - DIP_MS) * 255) / DIP_MS);
    }
    dip_since = 0;
    return 255;
}

bool wallpaper_draw (int x0, int y0, int x1, int y1, int bright, int alpha) {
    switch (mode()) {
        case WALLPAPER_PICTURE:
            if (is_memory_expanded()) {
                return false;   /* background.c draws it whole; the theme's until it is read */
            }
            picture_load();
            if (!picture_pic.buffer) {
                return false;
            }
            draw_pic(&picture_pic, x0, y0, x1, y1, bright, alpha);
            return true;
        case WALLPAPER_CHOSEN:
            chosen_load();
            if (!chosen_pic.buffer) {
                return false;
            }
            draw_pic(&chosen_pic, x0, y0, x1, y1, bright, alpha);
            return true;
        case WALLPAPER_SELECTED: {
            if (!cover_row_frame) {
                return false;
            }
            int dip = dip_bright();
            if (!shown_pic.buffer) {
                return false;
            }
            draw_pic(&shown_pic, x0, y0, x1, y1, (bright * dip) / 255, alpha);
            return true;
        }
        default:
            return false;
    }
}
