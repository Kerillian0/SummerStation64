/**
 * @file manual_crop.c
 * @brief A profile picture from a manual's page (see manual_crop.h).
 */

#include <ctype.h>
#include <malloc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include <libdragon.h>
#include <libcart/cart.h>

#include "avatar_crop.h"
#include "fonts.h"
#include "games_ui.h"
#include "manual_crop.h"
#include "manual_file.h"
#include "manual_reader.h"
#include "screenshot.h"
#include "sound.h"
#include "theme.h"
#include "ui_components.h"

#define FOLDER          "sd:/menu/manuals"
#define MANUALS_MOST    (512)
#define NAME_LENGTH     (60)

/* The list. */
#define LIST_X0         (GAMES_UI_CONTENT_X0)
#define LIST_X1         (GAMES_UI_CONTENT_X1)
#define TITLE_Y         (30)
#define ROW_HEIGHT      (20)
#define ROWS_Y          (TITLE_Y + 30)
#define ROWS            (16)
#define BAR_WIDTH       (4)

/* A page at the size of its small picture, and the picture being made to its right. */
#define PAGE_X0         (GAMES_UI_CONTENT_X0)
#define PAGE_Y0         (20)
#define SIDE_X0         (PAGE_X0 + MANUAL_SMALL_W_MOST + 20)
#define SIDE_W          (GAMES_UI_CONTENT_X1 - SIDE_X0)
#define PREVIEW_SIZE    (128)
#define PREVIEW_X       (SIDE_X0 + (SIDE_W - PREVIEW_SIZE) / 2)
#define PREVIEW_Y       (150)
#define HINT_Y          (416)

#define OUT_SIZE        (64)            /* the picture made, as every profile picture */
#define FIRST_SIZE      (112.0f)        /* the frame's side, in pixels of the small picture */
#define MIN_SIZE        (24.0f)
#define SHARP_BELOW     (64.0f)         /* a frame smaller than this is cut from the big picture */
#define MOVE_PER_S      (170.0f)        /* stick fully over */
#define DPAD_SPEED      (0.5f)
#define SIZE_PER_S      (80.0f)
#define STICK_DEADZONE  (12)

/* The part of the big picture under a small frame: at most 64 x 2.41 pixels, and a little over. */
#define BLOCK_W         (176)
#define BLOCK_H         (160)

#define SMALL_BYTES     (MANUAL_PAK_PALETTE + (MANUAL_SMALL_W_MOST * MANUAL_SMALL_H_MOST) + 512)
#define COPY_CHUNK      (32 * 1024)     /* from cart memory: about 7 ms */
#define COPY_US         (9000)          /* spent copying, a frame */
#define STREAM_US       (3000)          /* spent reading the card, a frame */
#define NAMES_US        (6000)          /* spent finding names, a frame */
#define KEEP_FREE       (128 * 1024)
#define NOTE_MS         (3000)

typedef struct {
    char code[5];
    char name[NAME_LENGTH];
} manual_t;

static enum { CLOSED, LIST, PAGE } showing = CLOSED;
static int profile;

static manual_t *manuals = NULL;
static int count = 0, named = 0;        /* how many, and how many have their name */
static int row = 0;
static char last_code[5] = "";          /* the manual last opened, until the console is switched off */

static int page = 0;
static uint8_t *small = NULL;           /* the page's colours and small picture */
static uint32_t small_got = 0;
static uint8_t *block = NULL;
static surface_t picture;               /* what is being made, 64 x 64 */
static bool picture_made = false;
static bool picture_old = false;        /* the frame moved, or a better one can be made */
static bool picture_sharp = false;      /* as good as it gets for this frame */
static float cx, cy, size;              /* the frame: its middle and side, in pixels of the small picture */
static uint32_t last_ms = 0;

static char note[96] = "";
static uint64_t note_until = 0;

static void say (const char *what) {
    snprintf(note, sizeof(note), "%s", what);
    note_until = get_ticks_ms() + NOTE_MS;
    sound_play_effect(SFX_ERROR);
}

/* ---------- the manuals on the card ---------- */

/* "NSME.pak": the code, in capitals. */
static bool code_in (const char *file, char code[5]) {
    if (strlen(file) != 8 || strcasecmp(file + 4, ".pak") != 0) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        if (!isalnum((unsigned char) file[i])) {
            return false;
        }
        code[i] = (char) toupper((unsigned char) file[i]);
    }
    code[4] = '\0';
    return true;
}

bool manual_crop_any (void) {
    if (cart_type != CART_SC) {
        return false;       /* manual_file.c reads only its cart memory */
    }
    char code[5];
    dir_t info;
    for (int result = dir_findfirst(FOLDER, &info); result == 0; result = dir_findnext(FOLDER, &info)) {
        if (info.d_type != DT_DIR && code_in(info.d_name, code)) {
            return true;
        }
    }
    return false;
}

static void list_read (void) {
    int room = 0;
    dir_t info;
    char code[5];
    for (int result = dir_findfirst(FOLDER, &info); result == 0 && count < MANUALS_MOST; result = dir_findnext(FOLDER, &info)) {
        if (info.d_type == DT_DIR || !code_in(info.d_name, code)) {
            continue;
        }
        if (count == room) {
            manual_t *more = realloc(manuals, sizeof(manual_t) * (room + 64));
            if (!more) {
                break;
            }
            manuals = more;
            room += 64;
        }
        memcpy(manuals[count].code, code, sizeof(code));
        manuals[count].name[0] = '\0';
        count++;
    }
    debugf("Manual picture: %d manuals on the card\n", count);
}

/* A game's name from the details in the menu file (or, for another region's, the American game's), else its code. */
static void find_name (manual_t *m) {
    char line[128];
    const char *region = (m->code[3] == 'P') ? " (Europe)" : (m->code[3] == 'J') ? " (Japan)" : "";
    for (int own = 1; own >= 0 && !m->name[0]; own--) {
        char path[32];
        snprintf(path, sizeof(path), "rom:/meta/%c/%c/%.3s%c.ini", m->code[1], m->code[2], m->code, own ? m->code[3] : 'E');
        FILE *f = fopen(path, "r");
        while (f && fgets(line, sizeof(line), f)) {
            char *value = strchr(line, '=');
            if (value && strncmp(line, "name", 4) == 0) {
                char plain[NAME_LENGTH - 10];
                manual_pak_name(value + 1, plain, sizeof(plain));
                if (plain[0]) {
                    snprintf(m->name, sizeof(m->name), "%s%s", plain, region);
                }
                break;
            }
        }
        if (f) {
            fclose(f);
        }
    }
    if (!m->name[0]) {
        snprintf(m->name, sizeof(m->name), "%s", m->code);
    }
}

static int by_name (const void *a, const void *b) {
    return strcasecmp(((const manual_t *) a)->name, ((const manual_t *) b)->name);
}

/* ---------- opening and closing ---------- */

static void page_close (void) {
    if (small || block || picture.buffer) {
        rspq_wait();        /* nothing may still be drawing from them */
    }
    free(small);
    free(block);
    small = block = NULL;
    if (picture.buffer) {
        surface_free(&picture);
    }
    memset(&picture, 0, sizeof(picture));
    manual_file_close();
}

static void list_close (void) {
    page_close();
    free(manuals);
    manuals = NULL;
    count = named = 0;
    showing = CLOSED;
}

void manual_crop_open (int which) {
    profile = which;
    count = named = row = 0;
    note_until = 0;
    showing = LIST;
    list_read();
    sound_play_effect(SFX_ENTER);
}

bool manual_crop_active (void) {
    return showing != CLOSED;
}

static void show_page (int to) {
    page = to;
    small_got = 0;
    picture_made = false;
}

static void page_open (void) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    if ((heap.total - heap.used) < SMALL_BYTES + (BLOCK_W * BLOCK_H) + (OUT_SIZE * OUT_SIZE * 2) + KEEP_FREE) {
        say("Not enough memory free for a page.");
        return;
    }
    char path[48];
    snprintf(path, sizeof(path), FOLDER "/%s.pak", manuals[row].code);
    if (!manual_file_open(path)) {
        say("This manual's file can't be read.\nMake it again.");
        return;
    }
    small = memalign(16, SMALL_BYTES);
    block = memalign(16, BLOCK_W * BLOCK_H);
    picture = surface_alloc(FMT_RGBA16, OUT_SIZE, OUT_SIZE);
    if (!small || !block || !picture.buffer) {
        page_close();
        say("Not enough memory free for a page.");
        return;
    }
    memcpy(last_code, manuals[row].code, sizeof(last_code));
    show_page(0);
    const manual_page_t *p = manual_file_page(0);
    cx = p->small_w / 2.0f;
    cy = p->small_h / 2.0f;
    size = FIRST_SIZE;
    last_ms = get_ticks_ms();
    showing = PAGE;
    sound_play_effect(SFX_ENTER);
}

/* ---------- making the picture ---------- */

static uint32_t small_bytes (const manual_page_t *p) {
    return (p->small_at + (uint32_t) p->small_w * p->small_h + 15) & ~15UL;
}

static bool page_ready (void) {
    const manual_page_t *p = manual_file_page(page);
    return p && small_got >= small_bytes(p);
}

static void copy_in (uint8_t *to, uint32_t from, uint32_t bytes) {
    data_cache_hit_invalidate(to, bytes);
    dma_read(to, from, bytes);
}

static void clamp_frame (void) {
    const manual_page_t *p = manual_file_page(page);
    float most = (p->small_w < p->small_h) ? p->small_w : p->small_h;
    if (size > most) size = most;
    if (size < MIN_SIZE && most >= MIN_SIZE) size = MIN_SIZE;
    float h = size / 2.0f;
    if (cx > p->small_w - h) cx = p->small_w - h;
    if (cy > p->small_h - h) cy = p->small_h - h;
    if (cx < h) cx = h;
    if (cy < h) cy = h;
}

/* The points along one side of the frame, `n` to each pixel of the picture. */
static void sample_points (int *out, int n, float from, float length, int most) {
    float step = length / (OUT_SIZE * n);
    for (int i = 0; i < OUT_SIZE * n; i++) {
        int at = (int) (from + (i + 0.5f) * step);
        out[i] = (at < 0) ? 0 : (at >= most) ? most - 1 : at;
    }
}

/* Shrink what the frame holds to 64 x 64. While the frame moves, with fewer points to each pixel. */
static void make_picture (bool moving) {
    const manual_page_t *p = manual_file_page(page);
    const uint16_t *palette = (const uint16_t *) small;
    const uint8_t *from = small + p->small_at;
    int stride = p->small_w, w = p->small_w, h = p->small_h;
    float x = cx - size / 2.0f, y = cy - size / 2.0f, across = size, down = size;
    uint32_t big = (size < SHARP_BELOW) ? manual_file_at(page, p->size) : 0;
    if (big) {
        float kx = (float) p->big_w / p->small_w, ky = (float) p->big_h / p->small_h;
        x *= kx;
        y *= ky;
        across *= kx;
        down *= ky;
        int x0 = (int) x & ~1, y0 = (int) y;
        int x1 = (int) ceilf(x + across), y1 = (int) ceilf(y + down);
        if (x1 > p->big_w) x1 = p->big_w;
        if (y1 > p->big_h) y1 = p->big_h;
        if (x1 > x0 + BLOCK_W) x1 = x0 + BLOCK_W;
        if (y1 > y0 + BLOCK_H) y1 = y0 + BLOCK_H;
        data_cache_hit_invalidate(block, BLOCK_W * BLOCK_H);
        for (int r = y0; r < y1; r++) {
            dma_read(block + (r - y0) * BLOCK_W, big + p->big_at + (uint32_t) r * p->big_w + x0, (x1 - x0 + 1) & ~1);
        }
        from = block;
        stride = BLOCK_W;
        w = x1 - x0;
        h = y1 - y0;
        x -= x0;
        y -= y0;
    }
    int n = (int) ceilf(across / OUT_SIZE), most = moving ? 2 : 5;
    n = (n < 1) ? 1 : (n > most) ? most : n;
    static int xs[OUT_SIZE * 5], ys[OUT_SIZE * 5];
    sample_points(xs, n, x, across, w);
    sample_points(ys, n, y, down, h);
    int points = n * n, half = points / 2;
    for (int oy = 0; oy < OUT_SIZE; oy++) {
        uint16_t *out = (uint16_t *) ((uint8_t *) picture.buffer + oy * picture.stride);
        for (int ox = 0; ox < OUT_SIZE; ox++) {
            int r = half, g = half, b = half;
            for (int j = 0; j < n; j++) {
                const uint8_t *line = from + ys[oy * n + j] * stride;
                for (int i = 0; i < n; i++) {
                    uint16_t c = palette[line[xs[ox * n + i]]];
                    r += c >> 11;
                    g += (c >> 6) & 0x1F;
                    b += (c >> 1) & 0x1F;
                }
            }
            out[ox] = (uint16_t) (((r / points) << 11) | ((g / points) << 6) | ((b / points) << 1) | 1);
        }
    }
    picture_made = true;
    picture_old = false;
    picture_sharp = !moving && (big || size >= SHARP_BELOW);
}

static void picture_line (int y, uint8_t *rgb, void *context) {
    (void) context;
    const uint16_t *in = (const uint16_t *) ((const uint8_t *) picture.buffer + y * picture.stride);
    for (int x = 0; x < OUT_SIZE; x++) {
        rgb[x * 3] = (uint8_t) ((in[x] >> 11) * 255 / 31);
        rgb[x * 3 + 1] = (uint8_t) (((in[x] >> 6) & 0x1F) * 255 / 31);
        rgb[x * 3 + 2] = (uint8_t) (((in[x] >> 1) & 0x1F) * 255 / 31);
    }
}

/* ---------- the buttons ---------- */

static void list_process (menu_t *menu) {
    if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        list_close();
        return;
    }
    if (named < count || count == 0) {
        return;
    }
    joypad_buttons_t pressed = screenshot_pressed();
    int to = row, step = menu->actions.go_fast ? ROWS : 1;
    if (pressed.r) {        /* the next letter */
        while (to < count - 1 && toupper((unsigned char) manuals[to].name[0]) == toupper((unsigned char) manuals[row].name[0])) {
            to++;
        }
    } else if (pressed.l && row > 0) {      /* the first with this letter, or with the one before */
        char letter = (char) toupper((unsigned char) manuals[row - 1].name[0]);
        while (to > 0 && toupper((unsigned char) manuals[to - 1].name[0]) == letter) {
            to--;
        }
    } else if (menu->actions.go_down) {
        to += step;
    } else if (menu->actions.go_up) {
        to -= step;
    } else if (menu->actions.enter) {
        page_open();
        return;
    }
    to = (to < 0) ? 0 : (to >= count) ? count - 1 : to;
    if (to != row) {
        row = to;
        sound_play_effect(SFX_CURSOR);
    }
}

/* @return true if a picture was made. */
static bool page_process (menu_t *menu) {
    uint32_t now = get_ticks_ms();
    float dt = (float) (uint32_t) (now - last_ms) / 1000.0f;
    last_ms = now;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        page_close();
        showing = LIST;
        return false;
    }
    int to = page + manual_reader_turn_button();
    if (to != page && to >= 0 && to < manual_file_pages()) {
        show_page(to);
        sound_play_effect(SFX_CURSOR);
    }
    float mx = 0.0f, my = 0.0f, grow = 0.0f;
    JOYPAD_PORT_FOREACH (port) {
        joypad_inputs_t in = joypad_get_inputs(port);
        joypad_buttons_t held = joypad_get_buttons(port);
        if (in.stick_x > STICK_DEADZONE || in.stick_x < -STICK_DEADZONE) mx += in.stick_x / 85.0f;
        if (in.stick_y > STICK_DEADZONE || in.stick_y < -STICK_DEADZONE) my -= in.stick_y / 85.0f;
        if (held.d_left) mx -= DPAD_SPEED;
        if (held.d_right) mx += DPAD_SPEED;
        if (held.d_up) my -= DPAD_SPEED;
        if (held.d_down) my += DPAD_SPEED;
        if (held.c_up) grow += 1.0f;
        if (held.c_down) grow -= 1.0f;
    }
    float old_x = cx, old_y = cy, old_size = size;
    cx += mx * MOVE_PER_S * dt;
    cy += my * MOVE_PER_S * dt;
    size += grow * SIZE_PER_S * dt;
    clamp_frame();
    bool moving = (cx != old_x || cy != old_y || size != old_size);
    if (!page_ready()) {
        return false;
    }
    if (menu->actions.enter) {
        make_picture(false);
        bool saved = avatar_crop_save(manuals[row].name, profile, picture_line);
        const char *said = avatar_crop_take_note();
        if (!saved) {
            snprintf(note, sizeof(note), "%s", said ? said : "Couldn't save the picture.");
            note_until = get_ticks_ms() + NOTE_MS;
            return false;
        }
        debugf("Manual picture: %s page %d, frame %d at %d,%d\n", manuals[row].code, page + 1, (int) size, (int) cx, (int) cy);
        list_close();
        return true;
    }
    const manual_page_t *p = manual_file_page(page);
    bool sharper = !picture_sharp && !moving && (size >= SHARP_BELOW || manual_file_at(page, p->size));
    if (moving || !picture_made || picture_old || sharper) {
        static uint32_t slowest = 0;
        uint32_t began = get_ticks_us();
        make_picture(moving);
        uint32_t took = get_ticks_us() - began;
        if (took > slowest + 1000) {
            slowest = took;
            debugf("Manual picture: %d us to make it (frame %d)\n", (int) took, (int) size);
        }
    }
    return false;
}

bool manual_crop_process (menu_t *menu) {
    if (get_ticks_ms() < note_until) {
        if (menu->actions.enter || menu->actions.back) {
            note_until = 0;
        }
        return false;
    }
    if (showing == LIST) {
        list_process(menu);
    } else if (showing == PAGE) {
        return page_process(menu);
    }
    return false;
}

/* ---------- drawing ---------- */

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_set_mode_fill(color);
    rdpq_fill_rectangle(x0, y0, x1, y1);
}

static void text (int x, int y, int width, int height, rdpq_align_t align, rdpq_textwrap_t wrap, menu_font_style_t style, const char *string) {
    if (!string[0]) {
        return;
    }
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width, .height = height, .align = align, .valign = (wrap == WRAP_WORD) ? VALIGN_TOP : VALIGN_CENTER,
        .wrap = wrap, .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
}

static void outline (int x0, int y0, int x1, int y1, color_t c) {
    fill(x0, y0, x1, y0 + 2, c);
    fill(x0, y1 - 2, x1, y1, c);
    fill(x0, y0 + 2, x0 + 2, y1 - 2, c);
    fill(x1 - 2, y0 + 2, x1, y1 - 2, c);
}

static void list_draw (void) {
    const theme_t *t = theme_get();
    const int width = LIST_X1 - LIST_X0;
    text(LIST_X0, TITLE_Y, width, ROW_HEIGHT, ALIGN_LEFT, WRAP_ELLIPSES, STL_DEFAULT, "Picture from a manual");
    if (named < count || count == 0) {
        text(LIST_X0, ROWS_Y + ROW_HEIGHT, width, ROW_HEIGHT, ALIGN_LEFT, WRAP_ELLIPSES, STL_GRAY,
            count ? "Reading the manuals..." : "No manual could be read from the card.");
    } else {
        char line[24];
        snprintf(line, sizeof(line), "%d of %d", row + 1, count);
        text(LIST_X1 - 160, TITLE_Y, 160, ROW_HEIGHT, ALIGN_RIGHT, WRAP_ELLIPSES, STL_ORANGE, line);
        int top = row - ROWS / 2;   /* the selected row near the middle while there is more to scroll to */
        top = (top > count - ROWS) ? count - ROWS : top;
        top = (top < 0) ? 0 : top;
        int y = ROWS_Y + (row - top) * ROW_HEIGHT;
        fill(LIST_X0, y, LIST_X1 - BAR_WIDTH - 2, y + ROW_HEIGHT, t->highlight);
        fill(LIST_X0, y + ROW_HEIGHT - 2, LIST_X1 - BAR_WIDTH - 2, y + ROW_HEIGHT, t->accent);
        if (count > ROWS) {
            int track = ROWS * ROW_HEIGHT, thumb = (track * ROWS) / count;
            int thumb_y = ROWS_Y + ((track - thumb) * top) / (count - ROWS);
            fill(LIST_X1 - BAR_WIDTH, ROWS_Y, LIST_X1, ROWS_Y + track, t->tab_inactive);
            fill(LIST_X1 - BAR_WIDTH, thumb_y, LIST_X1, thumb_y + thumb, t->accent);
        }
        for (int i = top; i < count && i < top + ROWS; i++) {
            text(LIST_X0 + 8, ROWS_Y + (i - top) * ROW_HEIGHT, width - 24, ROW_HEIGHT, ALIGN_LEFT, WRAP_ELLIPSES, STL_DEFAULT, manuals[i].name);
        }
    }
    int x = games_ui_hint_draw_at(LIST_X0, HINT_Y, "A", "Open");
    x = games_ui_hint_draw_at(x, HINT_Y, "B", "Back");
    games_ui_hint_draw_at(x, HINT_Y, "L R", "Letter");
}

static void page_draw (void) {
    const theme_t *t = theme_get();
    const manual_page_t *p = manual_file_page(page);
    int x = PAGE_X0 + (MANUAL_SMALL_W_MOST - p->small_w) / 2;
    int y = (PAGE_Y0 + (MANUAL_SMALL_H_MOST - p->small_h) / 2) & ~1;
    if (page_ready()) {
        surface_t shown = surface_make_linear(small + p->small_at, FMT_CI8, p->small_w, p->small_h);
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
        rdpq_mode_tlut(TLUT_RGBA16);
        rdpq_tex_upload_tlut((uint16_t *) small, 0, 256);
        rdpq_tex_blit(&shown, x, y, NULL);
        rdpq_mode_tlut(TLUT_NONE);
    } else {
        fill(x, y, x + p->small_w, y + p->small_h, RGBA32(0xC0, 0xC0, 0xC0, 0xFF));     /* paper, until it is here */
    }
    int fx = x + (int) (cx - size / 2), fy = y + ((int) (cy - size / 2) & ~1), fs = (int) size & ~1;
    outline(fx - 2, fy - 2, fx + fs + 2, fy + fs + 2, RGBA32(0, 0, 0, 0xFF));
    outline(fx, fy, fx + fs, fy + fs, t->accent);

    char line[40];
    text(SIDE_X0, PAGE_Y0 + 12, SIDE_W, 72, ALIGN_CENTER, WRAP_WORD, STL_DEFAULT, manuals[row].name);
    snprintf(line, sizeof(line), manual_file_failed() ? "Card read error" : "Page %d of %d", page + 1, manual_file_pages());
    text(SIDE_X0, PAGE_Y0 + 92, SIDE_W, ROW_HEIGHT, ALIGN_CENTER, WRAP_ELLIPSES, STL_ORANGE, line);
    if (picture_made) {
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_mode_combiner(RDPQ_COMBINER_TEX);
        float k = (float) PREVIEW_SIZE / OUT_SIZE;
        rdpq_tex_blit(&picture, PREVIEW_X, PREVIEW_Y, &(rdpq_blitparms_t) { .scale_x = k, .scale_y = k, .filtering = true });
    } else {
        fill(PREVIEW_X, PREVIEW_Y, PREVIEW_X + PREVIEW_SIZE, PREVIEW_Y + PREVIEW_SIZE, t->panel);
    }
    outline(PREVIEW_X - 2, PREVIEW_Y - 2, PREVIEW_X + PREVIEW_SIZE + 2, PREVIEW_Y + PREVIEW_SIZE + 2, t->accent);
    text(SIDE_X0, PREVIEW_Y + PREVIEW_SIZE + 8, SIDE_W, ROW_HEIGHT, ALIGN_CENTER, WRAP_ELLIPSES, STL_GRAY, "Your picture");
    text(SIDE_X0, PREVIEW_Y + PREVIEW_SIZE + 48, SIDE_W, 48, ALIGN_CENTER, WRAP_WORD, STL_GRAY, "Move the frame with the stick.");

    int hint = games_ui_hint_draw_at(GAMES_UI_CONTENT_X0, HINT_Y, "A", "Take");
    hint = games_ui_hint_draw_at(hint, HINT_Y, "B", "Back");
    hint = games_ui_hint_draw_at(hint, HINT_Y, "L R", "Page");
    games_ui_hint_draw_at(hint, HINT_Y, "C", "▲▼ Size");
}

void manual_crop_draw (void) {
    if (showing == LIST) {
        list_draw();
    } else if (showing == PAGE) {
        page_draw();
    }
    if (get_ticks_ms() < note_until) {
        ui_components_messagebox_draw("%s", note);
    }
}

/* ---------- reading ---------- */

void manual_crop_poll (void) {
    uint64_t began = get_ticks_us();
    if (showing == LIST && named < count) {
        while (named < count && (get_ticks_us() - began) < NAMES_US) {
            find_name(&manuals[named++]);
        }
        if (named == count) {
            qsort(manuals, count, sizeof(manual_t), by_name);
            for (int i = 0; i < count; i++) {
                if (strcmp(manuals[i].code, last_code) == 0) {
                    row = i;
                }
            }
        }
        return;
    }
    if (showing != PAGE) {
        return;
    }
    manual_file_stream(page, STREAM_US);
    const manual_page_t *p = manual_file_page(page);
    uint32_t need = small_bytes(p), from = manual_file_at(page, p->big_at);
    while (from && small_got < need && (get_ticks_us() - began) < COPY_US) {
        uint32_t bytes = need - small_got;
        if (bytes > COPY_CHUNK) {
            bytes = COPY_CHUNK;
        }
        copy_in(small + small_got, from + small_got, bytes);
        small_got += bytes;
        picture_old = true;
    }
}
