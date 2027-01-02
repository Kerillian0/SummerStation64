#include <math.h>
#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#include "baked_art.h"
#include "cart_model.h"
#include "fonts.h"
#include "game_index.h"
#include "png_decoder.h"
#include "ui_components.h"

#define MIN_FREE            (160 * 1024)    /* sprite_load stops the menu when memory runs out */
#define BACK_PATH           "rom:/menu/sprites/cart_back.sprite"
#define FRONT_PATH          "rom:/menu/sprites/cart_front.sprite"
#define BOTTOM_PATH         "rom:/menu/sprites/cart_bottom.sprite"
/* The shared back's grey plastic (make_icons.py draws it), and its label, which keeps its own colours. */
#define BACK_PLASTIC        (176)
#define LABEL_X0            (0.14f)
#define LABEL_X1            (0.86f)
#define LABEL_Y0            (0.28f)
#define LABEL_Y1            (0.84f)

/* The plain front's label (make_icons.py draws it), in its pixels. */
#define PLAIN_X0            (40)
#define PLAIN_X1            (118)
#define PLAIN_Y0            (11)
#define PLAIN_Y1            (98)
#define PLAIN_CORNER        (5)
#define PLAIN_RIM           ((14 << 11) | (14 << 6) | (15 << 1) | 1)    /* the grey round it */
#define PLAIN_COVER_H       (58)    /* the cover's part of it, at most */
#define PLAIN_NAME_Y        (52)    /* the name's part on the menu's own label, under the sun */
#define NAME_LONG           (20)    /* a longer name shows only what follows its " - " */
#define CARD_WAIT_MS        (600)   /* the longest a cartridge picture from the card is waited for */

static component_boxart_t *front_art = NULL;
static surface_t plain_front;           /* the front of a cartridge without a picture; its label gets painted */
static sprite_t *back_sprite = NULL;
static surface_t back_surface;
static sprite_t *pcb = NULL;
static surface_t pcb_surface;
static color_t body;

static bool memory_free_for (int bytes) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    return (heap.total - heap.used) >= bytes;
}

static sprite_t *sprite_from_rom (const char *path, surface_t *surface) {
    if (!memory_free_for(MIN_FREE)) {
        return NULL;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fclose(f);
    sprite_t *sprite = sprite_load(path);
    if (sprite) {
        *surface = sprite_get_pixels(sprite);
    }
    return sprite;
}

static surface_t *front (void) {
    if (front_art && front_art->image) {
        return front_art->image;
    }
    if (plain_front.buffer) {
        return &plain_front;
    }
    return back_sprite ? &back_surface : NULL;      /* memory was short */
}

/* The plastic's colour, from the picture's left grip (as the cover rows do). */
static color_t plastic_of (surface_t *image) {
    color_t grey = RGBA32(0x80, 0x80, 0x84, 0xFF);
    if (!image || surface_get_format(image) != FMT_RGBA16) {
        return grey;
    }
    int w = image->width, h = image->height;
    uint16_t *px = image->buffer;
    int stride = image->stride / 2;
    int r = 0, g = 0, b = 0, n = 0;
    for (int y = h * 35 / 100; y < h * 65 / 100; y += 2) {
        for (int x = w * 2 / 100; x < w * 10 / 100; x++) {
            uint16_t p = px[y * stride + x];
            if (p & 1) {
                r += (p >> 11) & 31; g += (p >> 6) & 31; b += (p >> 1) & 31; n++;
            }
        }
    }
    return n ? RGBA32(r * 255 / (31 * n), g * 255 / (31 * n), b * 255 / (31 * n), 0xFF) : grey;
}

/* The shared back's grey plastic in this cartridge's colour; its label keeps its own. */
static void back_tint (color_t colour) {
    surface_t *image = &back_surface;
    if (surface_get_format(image) != FMT_RGBA16) {
        return;
    }
    int tr = colour.r * 255 / BACK_PLASTIC, tg = colour.g * 255 / BACK_PLASTIC, tb = colour.b * 255 / BACK_PLASTIC;
    tr = (tr > 255) ? 255 : tr; tg = (tg > 255) ? 255 : tg; tb = (tb > 255) ? 255 : tb;
    int w = image->width, h = image->height;
    int lx0 = (int) (w * LABEL_X0), lx1 = (int) (w * LABEL_X1);
    int ly0 = (int) (h * LABEL_Y0), ly1 = (int) (h * LABEL_Y1);
    uint16_t *px = image->buffer;
    int stride = image->stride / 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint16_t p = px[y * stride + x];
            if (!(p & 1) || (x >= lx0 && x < lx1 && y >= ly0 && y < ly1)) {
                continue;
            }
            int r = (((p >> 11) & 31) * tr) / 255;
            int g = (((p >> 6) & 31) * tg) / 255;
            int b = (((p >> 1) & 31) * tb) / 255;
            px[y * stride + x] = (r << 11) | (g << 6) | (b << 1) | 1;
        }
    }
    data_cache_hit_writeback(image->buffer, image->stride * h);
}

/* The plain front into memory of its own, so its label can be painted. */
static void plain_load (void) {
    surface_t from;
    sprite_t *sprite = sprite_from_rom(FRONT_PATH, &from);
    if (!sprite) {
        return;
    }
    if (surface_get_format(&from) == FMT_RGBA16) {
        plain_front = surface_alloc(FMT_RGBA16, from.width, from.height);
        for (int y = 0; plain_front.buffer && y < from.height; y++) {
            memcpy((uint8_t *) plain_front.buffer + y * plain_front.stride, (uint8_t *) from.buffer + y * from.stride, from.width * 2);
        }
    }
    sprite_free(sprite);
}

/* Inside the label, its rounded corners left out. */
static bool on_label (int x, int y) {
    int dx = (x < PLAIN_X0 + PLAIN_CORNER) ? PLAIN_X0 + PLAIN_CORNER - x : (x >= PLAIN_X1 - PLAIN_CORNER) ? x - (PLAIN_X1 - PLAIN_CORNER - 1) : 0;
    int dy = (y < PLAIN_Y0 + PLAIN_CORNER) ? PLAIN_Y0 + PLAIN_CORNER - y : (y >= PLAIN_Y1 - PLAIN_CORNER) ? y - (PLAIN_Y1 - PLAIN_CORNER - 1) : 0;
    return dx * dx + dy * dy <= PLAIN_CORNER * PLAIN_CORNER;
}

/* The average colour of part of a cover (5 bits each); see-through pixels count as black. */
static void average (const surface_t *image, const uint16_t *palette, int x0, int y0, int x1, int y1, int *rgb) {
    int r = 0, g = 0, b = 0, n = 0;
    for (int y = y0; y < y1; y++) {
        const uint8_t *line = (const uint8_t *) image->buffer + y * image->stride;
        for (int x = x0; x < x1; x++) {
            uint16_t p = palette ? palette[line[x]] : ((const uint16_t *) line)[x];
            n++;
            if (p & 1) {
                r += (p >> 11) & 31; g += (p >> 6) & 31; b += (p >> 1) & 31;
            }
        }
    }
    rgb[0] = n ? r / n : 0;
    rgb[1] = n ? g / n : 0;
    rgb[2] = n ? b / n : 0;
}

/* The whole cover at the top of the label, the rest in a dark shade of its
   lower part. @return the line under the cover, or 0 for a picture it can't read. */
static int paint_cover (const surface_t *cover) {
    const uint16_t *palette = (surface_get_format(cover) == FMT_CI8) ? baked_art_palette(cover) : NULL;
    if ((surface_get_format(cover) != FMT_RGBA16 && !palette) || cover->width < 1 || cover->height < 1) {
        return 0;
    }
    int cw = cover->width, ch = cover->height;
    int w = PLAIN_X1 - PLAIN_X0, h = w * ch / cw;
    if (h > PLAIN_COVER_H) {
        h = PLAIN_COVER_H;      /* a tall cover: narrower, in the middle */
        w = h * cw / ch;
    }
    if (w < 1 || h < 1) {
        return 0;
    }
    int left = PLAIN_X0 + (PLAIN_X1 - PLAIN_X0 - w) / 2;
    int shade[3];
    average(cover, palette, 0, ch * 3 / 4, cw, ch, shade);
    for (int y = PLAIN_Y0; y < PLAIN_Y1; y++) {
        uint16_t *out = (uint16_t *) ((uint8_t *) plain_front.buffer + y * plain_front.stride);
        int dark = 128 - 64 * (y - PLAIN_Y0) / (PLAIN_Y1 - PLAIN_Y0);      /* half as bright, down to a quarter */
        int v = y - PLAIN_Y0;
        for (int x = PLAIN_X0; x < PLAIN_X1; x++) {
            if (!on_label(x, y)) {
                out[x] = PLAIN_RIM;     /* the rounded corner: none of the menu's label left there */
                continue;
            }
            int c[3] = { shade[0] * dark / 256, shade[1] * dark / 256, shade[2] * dark / 256 };
            int u = x - left;
            if (v < h && u >= 0 && u < w) {
                /* each pixel the average of the cover's pixels it stands for */
                int sx = u * cw / w, sy = v * ch / h, ex = (u + 1) * cw / w, ey = (v + 1) * ch / h;
                average(cover, palette, sx, sy, (ex > sx) ? ex : sx + 1, (ey > sy) ? ey : sy + 1, c);
            }
            out[x] = (c[0] << 11) | (c[1] << 6) | (c[2] << 1) | 1;
        }
    }
    return PLAIN_Y0 + h;
}

/* The name as the label has room for it: no tags; a long one only what follows its " - ". */
static void short_name (const char *name, char *out, size_t size) {
    snprintf(out, size, "%s", name ? name : "");
    char *tag = strpbrk(out, "([");
    if (tag && tag > out) {
        *tag = '\0';
    }
    size_t length = strlen(out);
    while (length > 0 && out[length - 1] == ' ') {
        out[--length] = '\0';
    }
    char *after = strstr(out, " - ");
    if (length > NAME_LONG && after && after[3]) {
        memmove(out, after + 3, strlen(after + 3) + 1);
    }
}

void cart_model_label (const surface_t *cover, const char *name) {
    if (cart_model_own() || !plain_front.buffer) {
        return;
    }
    uint64_t began = get_ticks_us();
    rspq_wait();    /* it may still be drawing this front */
    int under = (cover && cover->buffer) ? paint_cover(cover) : 0;
    int top = under ? under : PLAIN_NAME_Y;
    char text[96];
    short_name(name, text, sizeof(text));
    bool plain_letters = true;      /* the small font has English letters only */
    for (const char *c = text; *c; c++) {
        plain_letters = plain_letters && (unsigned char) *c < 0x80;
    }
    if (text[0]) {
        rdpq_attach(&plain_front, NULL);
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = PLAIN_X1 - PLAIN_X0 - 2, .height = PLAIN_Y1 - top, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
            .wrap = WRAP_WORD, .style_id = STL_WHITE,
        }, plain_letters ? FNT_SMALL : FNT_DEFAULT, PLAIN_X0 + 1, top, "%s", text);
        rdpq_detach_wait();
        /* The letters' soft edges may have marked pixels see-through. */
        for (int y = PLAIN_Y0; y < PLAIN_Y1; y++) {
            uint16_t *line = (uint16_t *) ((uint8_t *) plain_front.buffer + y * plain_front.stride);
            for (int x = PLAIN_X0; x < PLAIN_X1; x++) {
                line[x] |= 1;
            }
        }
    }
    debugf("cartridge: plain, label %s \"%s\" in %d ms\n", under ? "cover and name" : "name", text,
        (int) ((get_ticks_us() - began) / 1000));
}

void cart_model_free (void) {
    if (!front_art && !plain_front.buffer && !back_sprite && !pcb) {
        return;
    }
    rspq_wait();    /* nothing may still be drawing from them */
    if (front_art) {
        baked_art_release(front_art);   /* from the pack or the card */
        front_art = NULL;
    }
    if (plain_front.buffer) {
        surface_free(&plain_front);
        memset(&plain_front, 0, sizeof(plain_front));
    }
    if (back_sprite) {
        sprite_free(back_sprite);
        back_sprite = NULL;
    }
    if (pcb) {
        sprite_free(pcb);
        pcb = NULL;
    }
}

/* A game whose art isn't in the pack (a hack set up in the Companion,
   art from Missing Metadata, homebrew): its gamepak_front.png from the card,
   read whole here (a small picture; the decoder must be free). */
static component_boxart_t *card_cartridge (const char *code, const char *title) {
    if (game_index_is_homebrew(code) && (!title || !title[0])) {
        return NULL;    /* homebrew goes by its title, and it has none */
    }
    if (baked_art_has(code, IMAGE_BOXART_FRONT) || png_decoder_busy() || !memory_free_for(MIN_FREE)
            || !baked_art_card_ok("sd:/", code)) {
        return NULL;    /* a game in the pack had all its pictures packed */
    }
    uint64_t began = get_ticks_ms();
    component_boxart_t *art = ui_components_boxart_init("sd:/", code, title, IMAGE_GAMEPAK_FRONT);
    while (art && art->loading && get_ticks_ms() - began < CARD_WAIT_MS) {
        png_decoder_poll();
    }
    if (art && (art->loading || !art->image)) {
        ui_components_boxart_free(art);
        art = NULL;
    }
    debugf("cartridge: %s on the card (%d ms)\n", art ? "its picture" : "no picture", (int) (get_ticks_ms() - began));
    return art;
}

void cart_model_load (const char *code, const char *title) {
    cart_model_free();
    if (code && baked_art_has(code, IMAGE_GAMEPAK_FRONT)) {
        front_art = baked_art_load(code, IMAGE_GAMEPAK_FRONT);
    } else if (code) {
        front_art = card_cartridge(code, title);
    }
    if (!cart_model_own()) {
        plain_load();
    }
    back_sprite = sprite_from_rom(BACK_PATH, &back_surface);
    pcb = sprite_from_rom(BOTTOM_PATH, &pcb_surface);
    body = plastic_of(front());
    if (back_sprite && front() != &back_surface) {
        back_tint(body);
    }
}

bool cart_model_ready (void) {
    return front() != NULL;
}

bool cart_model_own (void) {
    return front_art && front_art->image;
}

float cart_model_shape (void) {
    surface_t *picture = front();
    return (picture && picture->width > 0) ? (float) picture->height / picture->width : 0.65f;
}

void cart_model_draw (const box3d_pose_t *pose, int x0, int y0, int w, int h, float turn, int light, int alpha) {
    surface_t *picture = front();
    if (!picture) {
        return;
    }
    turn = fmodf(turn, 360.0f);
    turn = (turn > 180.0f) ? turn - 360.0f : (turn < -180.0f) ? turn + 360.0f : turn;
    if (turn > 90.0f || turn < -90.0f) {
        picture = back_sprite ? &back_surface : picture;    /* its back */
        turn += (turn > 0.0f) ? -180.0f : 180.0f;
    }
    box3d_art_t art = {
        .front = picture,
        .side = body,
        .bright = light,
        .alpha = alpha,
        .cartridge = true,
        .bottom = pcb ? &pcb_surface : NULL,
    };
    box3d_pose_t p = *pose;
    p.yaw = turn;
    p.open = 0.0f;
    p.parts = 0;
    if (!p.world) {
        p.fit_yaw = 0.0f;       /* sized facing front, so it keeps one size as it turns */
        p.fit_pitch = p.pitch;
    }
    box3d_draw(&art, x0, y0, w, h, &p);
}
