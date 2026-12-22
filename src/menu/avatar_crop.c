#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#include "avatar_crop.h"
#include "avatars.h"
#include "baked_art.h"
#include "carousel_art.h"
#include "cover_list.h"
#include "display_name.h"
#include "fonts.h"
#include "games_ui.h"
#include "profiles.h"
#include "safe_file.h"
#include "shot_png.h"
#include "sound.h"
#include "theme.h"
#include "ui_components.h"
#include "ui_components/constants.h"
#include "utils/fs.h"

#define OUT_SIZE        (64)            /* the picture made, as every profile picture */
#define AVATAR_DIR      "sd:/menu/avatars"
#define VIEW_SIZE       (280)           /* the cover shown at most this big */
#define VIEW_X          (DISPLAY_CENTER_X - 250)
#define VIEW_Y          (110)
#define PREVIEW_SIZE    (128)
#define PREVIEW_X       (DISPLAY_CENTER_X + 90)
#define MOVE_PER_S      (70.0f)         /* cover pixels a second, stick fully over */
#define SIZE_PER_S      (50.0f)
#define MIN_SIZE        (16.0f)
#define STICK_DEADZONE  (12)
#define HINTS_APART     (14)            /* the gap games_ui.c leaves after each hint (HINT_GAP) */

static bool open_now = false;
static surface_t pic;                   /* the cover, copied (16-bit) */
static float cx, cy, size;              /* the frame: its middle and side, in cover pixels */
static uint32_t last_ms = 0;
static char base_name[36];
static char game_name[96];
static char note[96];
static bool note_ready = false;

bool avatar_crop_active (void) {
    return open_now;
}

const char *avatar_crop_take_note (void) {
    if (!note_ready) {
        return NULL;
    }
    note_ready = false;
    return note;
}

static void close_frame (void) {
    if (pic.buffer) {
        rspq_wait();
        surface_free(&pic);
    }
    memset(&pic, 0, sizeof(pic));
    open_now = false;
}

/* A file name from the game's name: letters, digits, spaces and a few marks only. */
static void make_base_name (const char *game) {
    int n = 0;
    for (const char *c = game; *c && n < (int) sizeof(base_name) - 4; c++) {
        unsigned char ch = (unsigned char) *c;
        if (ch == 0xC3 && (unsigned char) c[1] == 0xA9) {
            ch = 'e';       /* Pokémon */
        }
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-' || ch == '_' || ch == '\'') {
            base_name[n++] = (char) ch;
        }
    }
    while (n > 0 && base_name[n - 1] == ' ') {
        n--;
    }
    base_name[n] = '\0';
    if (n == 0) {
        snprintf(base_name, sizeof(base_name), "Cover");
    }
}

bool avatar_crop_open (menu_t *menu, int index) {
    surface_t *image = NULL;
    uint32_t key = 0;
    if (carousel_art_picture(menu, index, true, &image, &key) != ART_TINT_KNOWN) {
        return false;
    }
    const uint16_t *palette = (surface_get_format(image) == FMT_CI8) ? baked_art_palette(image) : NULL;
    if (surface_get_format(image) != FMT_RGBA16 && !palette) {
        return false;
    }
    pic = surface_alloc(FMT_RGBA16, image->width, image->height);
    if (!pic.buffer) {
        return false;
    }
    for (int y = 0; y < image->height; y++) {
        const uint8_t *in = (const uint8_t *) image->buffer + y * image->stride;
        uint16_t *out = (uint16_t *) ((uint8_t *) pic.buffer + y * pic.stride);
        for (int x = 0; x < image->width; x++) {
            out[x] = palette ? palette[in[x]] : ((const uint16_t *) in)[x];
        }
    }
    size = (pic.width < pic.height) ? pic.width : pic.height;
    cx = pic.width / 2.0f;
    cy = pic.height / 2.0f;
    const cover_list_t *list = cover_list_current(menu);
    snprintf(game_name, sizeof(game_name), "%s", (index >= 0 && index < list->entries) ? display_name(&list->list[index]) : "Cover");
    last_ms = get_ticks_ms();
    open_now = true;
    return true;
}

static void clamp_frame (void) {
    float most = (pic.width < pic.height) ? pic.width : pic.height;
    if (size > most) size = most;
    if (size < MIN_SIZE) size = MIN_SIZE;
    float h = size / 2.0f;
    if (cx < h) cx = h;
    if (cy < h) cy = h;
    if (cx > pic.width - h) cx = pic.width - h;
    if (cy > pic.height - h) cy = pic.height - h;
}

/* ---------- making the picture ---------- */

/* One pixel of the cover as red, green and blue (0-255). */
static void cover_rgb (int x, int y, int *r, int *g, int *b) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= pic.width) x = pic.width - 1;
    if (y >= pic.height) y = pic.height - 1;
    uint16_t p = ((const uint16_t *) ((const uint8_t *) pic.buffer + y * pic.stride))[x];
    *r = ((p >> 11) & 0x1F) * 255 / 31;
    *g = ((p >> 6) & 0x1F) * 255 / 31;
    *b = ((p >> 1) & 0x1F) * 255 / 31;
}

/* A line of the 64 x 64 picture: each pixel the average of a few points in its part of the frame. */
static void picture_line (int y, uint8_t *rgb, void *context) {
    (void) context;
    float x0 = cx - size / 2.0f, y0 = cy - size / 2.0f, cell = size / OUT_SIZE;
    for (int x = 0; x < OUT_SIZE; x++) {
        int r = 0, g = 0, b = 0;
        for (int s = 0; s < 4; s++) {
            float sx = x0 + (x + 0.25f + 0.5f * (s & 1)) * cell, sy = y0 + (y + 0.25f + 0.5f * (s >> 1)) * cell;
            int pr, pg, pb;
            cover_rgb((int) sx, (int) sy, &pr, &pg, &pb);
            r += pr; g += pg; b += pb;
        }
        rgb[x * 3] = (uint8_t) (r / 4);
        rgb[x * 3 + 1] = (uint8_t) (g / 4);
        rgb[x * 3 + 2] = (uint8_t) (b / 4);
    }
}

bool avatar_crop_save (const char *game, int profile, shot_png_line_t line) {
    make_base_name(game);
    /* A name of its own: never over a picture already there (someone may be using it). */
    char file[48], path[96], temp[104];
    snprintf(file, sizeof(file), "%s.png", base_name);
    for (int n = 2; n < 100; n++) {
        snprintf(path, sizeof(path), "%s/%s", AVATAR_DIR, file);
        if (!file_exists(path)) {
            break;
        }
        snprintf(file, sizeof(file), "%s %d.png", base_name, n);
    }
    snprintf(path, sizeof(path), "%s/%s", AVATAR_DIR, file);
    snprintf(temp, sizeof(temp), "%s/picture.tmp", AVATAR_DIR);
    /* directory_create() returns true when it fails. */
    bool ok = directory_exists(AVATAR_DIR) || !directory_create(AVATAR_DIR);
    FILE *f = ok ? fopen(temp, "wb") : NULL;
    ok = (f != NULL) && shot_png_write(f, OUT_SIZE, OUT_SIZE, line, NULL);
    if (f) {
        ok = (fclose(f) == 0) && ok;
    }
    if (!ok || !safe_file_replace(temp, path)) {
        remove(temp);
        snprintf(note, sizeof(note), "Couldn't save the picture to the SD card.");
        note_ready = true;
        sound_play_effect(SFX_ERROR);
        return false;
    }
    char ref[PROFILE_PICTURE_LENGTH];
    snprintf(ref, sizeof(ref), "sd:%s", file);
    avatars_rescan();
    profiles_set_picture(profile, ref);
    snprintf(note, sizeof(note), "Saved as %s. It's your picture now.", file);
    note_ready = true;
    sound_play_effect(SFX_SETTING);
    debugf("avatar crop: saved %s\n", path);
    return true;
}

/* ---------- the frame ---------- */

bool avatar_crop_process (menu_t *menu) {
    if (!open_now) {
        return false;
    }
    if (menu->actions.back) {
        close_frame();
        sound_play_effect(SFX_EXIT);
        return true;
    }
    if (menu->actions.enter) {
        avatar_crop_save(game_name, profiles_current(), picture_line);
        close_frame();
        return true;
    }
    uint32_t now = get_ticks_ms();
    float dt = (float) (uint32_t) (now - last_ms) / 1000.0f;
    last_ms = now;
    if (dt > 0.1f) {
        dt = 0.1f;
    }
    /* The stick (any controller) or the D-Pad moves it; C-up / C-down size it. */
    float mx = 0.0f, my = 0.0f, grow = 0.0f;
    JOYPAD_PORT_FOREACH (port) {
        joypad_inputs_t in = joypad_get_inputs(port);
        joypad_buttons_t held = joypad_get_buttons(port);
        if (in.stick_x > STICK_DEADZONE || in.stick_x < -STICK_DEADZONE) mx += in.stick_x / 85.0f;
        if (in.stick_y > STICK_DEADZONE || in.stick_y < -STICK_DEADZONE) my -= in.stick_y / 85.0f;
        if (held.d_left) mx -= 1.0f;
        if (held.d_right) mx += 1.0f;
        if (held.d_up) my -= 1.0f;
        if (held.d_down) my += 1.0f;
        if (held.c_up) grow += 1.0f;
        if (held.c_down) grow -= 1.0f;
    }
    cx += mx * MOVE_PER_S * dt;
    cy += my * MOVE_PER_S * dt;
    size += grow * SIZE_PER_S * dt;
    clamp_frame();
    return true;
}

static void outline (int x0, int y0, int x1, int y1, color_t c) {
    rdpq_set_mode_fill(c);
    rdpq_fill_rectangle(x0, y0, x1, y0 + 2);
    rdpq_fill_rectangle(x0, y1 - 2, x1, y1);
    rdpq_fill_rectangle(x0, y0, x0 + 2, y1);
    rdpq_fill_rectangle(x1 - 2, y0, x1, y1);
}

void avatar_crop_draw (void) {
    if (!open_now) {
        return;
    }
    const theme_t *t = theme_get();
    ui_components_dialog_draw(560, 380);
    int top = DISPLAY_CENTER_Y - 190;
    rdpq_text_printf(&(rdpq_textparms_t) { .width = 560, .height = 26, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
        .style_id = STL_GRAY }, FNT_DEFAULT, DISPLAY_CENTER_X - 280, top + 8, "Make a profile picture");

    /* The cover, as big as fits, and the frame over it. */
    float k = (float) VIEW_SIZE / ((pic.width > pic.height) ? pic.width : pic.height);
    int vw = (int) (pic.width * k), vh = (int) (pic.height * k);
    int vx = VIEW_X + (VIEW_SIZE - vw) / 2, vy = VIEW_Y + (VIEW_SIZE - vh) / 2;
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    rdpq_tex_blit(&pic, vx, vy, &(rdpq_blitparms_t) { .scale_x = k, .scale_y = k });
    int fx0 = vx + (int) ((cx - size / 2) * k), fy0 = vy + (int) ((cy - size / 2) * k);
    int fs = (int) (size * k);
    outline(fx0 - 2, fy0 - 2, fx0 + fs + 2, fy0 + fs + 2, RGBA32(0, 0, 0, 0xFF));
    outline(fx0, fy0, fx0 + fs, fy0 + fs, t->accent);

    /* What the picture will look like. */
    int py = VIEW_Y + (VIEW_SIZE - PREVIEW_SIZE) / 2 - 20;
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    float pk = PREVIEW_SIZE / size;
    rdpq_tex_blit(&pic, PREVIEW_X, py, &(rdpq_blitparms_t) {
        .s0 = (int) (cx - size / 2), .t0 = (int) (cy - size / 2), .width = (int) size, .height = (int) size,
        .scale_x = pk, .scale_y = pk,
    });
    outline(PREVIEW_X - 2, py - 2, PREVIEW_X + PREVIEW_SIZE + 2, py + PREVIEW_SIZE + 2, t->accent);
    rdpq_text_printf(&(rdpq_textparms_t) { .width = PREVIEW_SIZE + 40, .height = 26, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
        .style_id = STL_GRAY }, FNT_DEFAULT, PREVIEW_X - 20, py + PREVIEW_SIZE + 8, "Your picture");

    rdpq_text_printf(&(rdpq_textparms_t) { .width = PREVIEW_SIZE + 40, .height = 48, .align = ALIGN_CENTER, .wrap = WRAP_WORD,
        .style_id = STL_GRAY }, FNT_DEFAULT, PREVIEW_X - 20, py + PREVIEW_SIZE + 40, "Move the frame with the stick.");

    /* The hints, with the button pictures as on the cover rows, in one row across the middle. */
    int hint_y = top + 380 - 34;
    int width = games_ui_hint_width("A", "Take") + games_ui_hint_width("B", "Cancel") + games_ui_hint_width("C\u25B2\u25BC", "Size") + (2 * HINTS_APART);
    int x = (DISPLAY_CENTER_X - (width / 2)) & ~1;
    x = games_ui_hint_draw_at(x, hint_y, "A", "Take");
    x = games_ui_hint_draw_at(x, hint_y, "B", "Cancel");
    games_ui_hint_draw_at(x, hint_y, "C\u25B2\u25BC", "Size");
}
