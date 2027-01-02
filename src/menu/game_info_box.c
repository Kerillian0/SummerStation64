/**
 * @file game_info_box.c
 * @brief Game info's Box layout: the turning box or cartridge (see game_info_box.h).
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "baked_art.h"
#include "png_decoder.h"
#include "ui_components.h"
#include "box3d.h"
#include "carousel_art.h"
#include "cart_model.h"
#include "display_name.h"
#include "game_index.h"
#include "game_info_box.h"
#include "game_info_ui.h"
#include "menu_options.h"
#include "utils/fs.h"

/* Float and tilt: at rest turned to show its left side, seen a little from
   above; it bobs and rocks gently, each on its own timing, so the motion
   never quite repeats. */
#define REST_YAW        (20.0f)
#define REST_PITCH      (10.0f)
#define ROCK_YAW        (6.0f)      /* degrees either way */
#define ROCK_YAW_MS     (5300.0f)
#define TIP_PITCH       (3.0f)
#define TIP_PITCH_MS    (3900.0f)
#define BOB_PX          (4.0f)      /* up and down */
#define BOB_MS          (2900.0f)
#define SETTLE_MS       (300.0f)    /* flat for the clip, or back to a box */

static const file_image_type_t side_kinds[3] = { IMAGE_BOXART_TOP, IMAGE_BOXART_LEFT, IMAGE_BOXART_RIGHT };

static struct {
    bool open;
    bool cartridge;                 /* Cover Style: Cartridges */
    bool cart_loaded;
    surface_t *cover;               /* the cover this frame, for a plain cartridge's label */
    surface_t *labelled;            /* the cover the label has */
    char name[96];
    char code[5];
    char title[GAME_INDEX_TITLE_LENGTH + 1];    /* from the ROM's header: homebrew's pictures go by it */
    int next_side;                  /* the next side picture to try */
    component_boxart_t *sides[3];   /* top, left, right; NULL: plain */
    bool card_sides;                /* not in the pack: its sides may be on the card */
    uint32_t clock_ms;              /* the motion's own clock: stands still while `still` */
    uint32_t last_ms;
    float settled;                  /* 0 a box, 1 lying flat for the clip */
    uint32_t settle_ms;
} box;

void game_info_box_open (menu_t *menu) {
    game_info_box_close();
    if (game_info_ui_layout() != GAME_INFO_LAYOUT_BOX) {
        return;     /* Hero shows the flat cover: nothing to load */
    }
    box.open = true;
    box.cartridge = options_get(OPTION_COVER_STYLE) == COVER_STYLE_CARTRIDGES;
    memcpy(box.code, menu->load.rom_info.game_code, 4);
    box.code[4] = '\0';
    memcpy(box.title, menu->load.rom_info.title, GAME_INDEX_TITLE_LENGTH);
    box.title[GAME_INDEX_TITLE_LENGTH] = '\0';
    snprintf(box.name, sizeof(box.name), "%s", display_name_file(file_basename(path_get(menu->load.rom_path))));
    box.card_sides = !baked_art_has(box.code, IMAGE_BOXART_FRONT) && baked_art_card_ok("sd:/", box.code);
}

void game_info_box_poll (void) {
    if (!box.open) {
        return;
    }
    if (box.cartridge) {
        if ((!box.cart_loaded || !cart_model_ready()) && !png_decoder_busy()) {    /* after the cover: a card cartridge needs the decoder */
            cart_model_load(box.code, box.title);  /* again if a game start's preview let it go */
            box.cart_loaded = true;
            box.labelled = NULL;
            if (!box.cover) {
                cart_model_label(NULL, box.name);
            }
        }
        if (box.cover && box.cover != box.labelled) {
            cart_model_label(box.cover, box.name);
            box.labelled = box.cover;
        }
        box.cover = NULL;
        return;
    }
    while (box.next_side < 3) {
        int i = box.next_side;
        if (baked_art_has(box.code, side_kinds[i])) {
            box.next_side++;
            box.sides[i] = baked_art_load(box.code, side_kinds[i]);
            return;     /* one a frame */
        }
        if (box.card_sides) {
            if (png_decoder_busy()) {
                return;     /* the cover, or the side before: this one next frame */
            }
            box.next_side++;
            box.sides[i] = ui_components_boxart_init("sd:/", box.code, box.title, side_kinds[i]);
            if (box.sides[i]) {
                return;
            }
            continue;
        }
        box.next_side++;
    }
}

void game_info_box_close (void) {
    bool any = box.cart_loaded;
    for (int i = 0; i < 3; i++) {
        any = any || box.sides[i];
    }
    if (any) {
        rspq_wait();    /* the chip may still be drawing them */
    }
    for (int i = 0; i < 3; i++) {
        if (box.sides[i] && !baked_art_free(box.sides[i])) {
            baked_art_release(box.sides[i]);
        }
    }
    if (box.cart_loaded) {
        cart_model_free();
    }
    memset(&box, 0, sizeof(box));
}

float game_info_box_settle (bool flat) {
    uint32_t now = get_ticks_ms();
    uint32_t step = box.settle_ms ? now - box.settle_ms : 0;
    box.settle_ms = now;
    float move = ((step > 100) ? 100 : step) / SETTLE_MS;
    box.settled = flat ? fminf(1.0f, box.settled + move) : fmaxf(0.0f, box.settled - move);
    return box.settled;
}

float game_info_box_settled (void) {
    return box.settled;
}

static surface_t *ready (component_boxart_t *art) {
    return (art && !art->loading && art->image && art->image->width > 0) ? art->image : NULL;
}

bool game_info_box_draw (surface_t *front, int x, int y, int w, int h, float amount, color_t side, bool still) {
    uint32_t now = get_ticks_ms();
    if (!still && box.last_ms) {
        uint32_t step = now - box.last_ms;
        box.clock_ms += (step > 100) ? 100 : step;  /* a slow frame doesn't jump it */
    }
    box.last_ms = now;
    float t = (float) box.clock_ms, tau = 2.0f * (float) M_PI;
    float yaw = REST_YAW + ROCK_YAW * sinf(tau * t / ROCK_YAW_MS);

    box3d_pose_t pose = {
        .yaw = yaw,
        .pitch = REST_PITCH + TIP_PITCH * sinf(tau * t / TIP_PITCH_MS),
        .amount = amount,
        .fit_yaw = REST_YAW, .fit_pitch = REST_PITCH,   /* sized at rest: rocking it reaches a little into the gaps */
        .lift = BOB_PX * sinf(tau * t / BOB_MS) * amount,
    };
    box.cover = front;
    if (box.cartridge && cart_model_ready()) {
        cart_model_draw(&pose, x, y, w, h, yaw * amount, 255, 255);
        return true;
    }
    if (!front) {
        return false;
    }
    box3d_art_t art = {
        .front = front,
        .top = ready(box.sides[0]),
        .left = ready(box.sides[1]),
        .right = ready(box.sides[2]),
        .side = side,
        .bright = 255,
        .alpha = 255,
    };
    carousel_art_fill_edges(&art);  /* the sides borrow the top label, as on the cover rows */
    box3d_draw(&art, x, y, w, h, &pose);
    return true;
}
