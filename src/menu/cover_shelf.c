/**
 * @file cover_shelf.c
 * @brief The cover tabs as a shelf of boxes (see cover_shelf.h).
 */

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#include "animations.h"
#include "baked_art.h"
#include "carousel_art.h"
#include "cover_deal.h"
#include "cover_grid.h"
#include "cover_list.h"
#include "cover_shelf.h"
#include "display_name.h"
#include "fonts.h"
#include "game_data.h"
#include "game_index.h"
#include "games_ui.h"
#include "menu_features.h"
#include "menu_options.h"
#include "safe_mode.h"
#include "theme.h"
#include "title_font.h"
#include "ui_components/constants.h"
#include "versions_screen.h"

#define SPINES          COVER_SHELF_SPINES

/* The pulled-out box: its cover, and the facts beside it. */
#define COVER_X         (80)
#define COVER_Y         (64)        /* 8 under the tab bar */
#define COVER_W         (158)
#define COVER_H         (112)       /* its ring clears the lifted spine's frame (y 180) */
#define RING            (3)
#define FACTS_X         (COVER_X + COVER_W + 18)
#define FACTS_W         (560 - FACTS_X)

/* The shelf (summerstation-notes/shelf/mock.py, look A): spines standing on
   a board, ending above the button hints (games_ui.c, y 383). */
#define SPINE_W         (36)
#define SPINE_H         (176)       /* tall: a label's letters run down it, and 240p keeps every other line */
#define SPINE_GAP       (4)
#define SHELF_X         (DISPLAY_CENTER_X - (SPINES * (SPINE_W + SPINE_GAP) - SPINE_GAP) / 2)
#define BOARD_Y         (368)       /* the spines stand on this line */
#define BOARD_H         (10)
#define BOARD_X0        (40)
#define BOARD_X1        (600)
#define LIFT            (8)         /* the selected spine, lifted out */
#define FRAME_X         (3)         /* its frame in the accent color */
#define FRAME_Y         (4)         /* (2 lines of a 240p picture) */
#define OTHERS_BRIGHT   (215)       /* of 255: the spines that aren't selected */

#define SELECT_MS       (120)       /* the spine lifting out, the one before settling back */
#define RAPID_MS        (120)       /* moves closer together than this: no lift, nothing loaded */
#define BACK_MS         (300)       /* back from Game info: the cover flies to its place (Showy) */

/* A spine without a top label in the pack: one of these, by its name, with the name down it. */
static const color_t PLAIN_SPINES[] = {
    { 0x4A, 0x2B, 0x2B, 0xFF }, { 0x2B, 0x5F, 0x7A, 0xFF }, { 0x7A, 0x6A, 0x2B, 0xFF }, { 0x6B, 0x2F, 0x2F, 0xFF },
    { 0x7A, 0x2B, 0x5B, 0xFF }, { 0x3B, 0x3B, 0x4A, 0xFF }, { 0x2F, 0x6B, 0x4F, 0xFF }, { 0x5B, 0x3B, 0x7A, 0xFF },
};
#define NAME_W          (SPINE_H)   /* the name's picture, lying down: stood up as it is drawn */
#define NAME_H          (SPINE_W)
#define SPINE_MIN_FREE  (288 * 1024)    /* the memory reserve plus room, as for side covers (carousel_art.c) */

typedef struct {
    const entry_t *entry;
    bool tried;
    component_boxart_t *top;    /* the box's top label from the pack */
    surface_t name;             /* or the name on its colour */
} spine_t;

static spine_t spines[SPINES];
static bool holding = false;            /* any spine holds a picture */
static const entry_t *shelf_list = NULL;
static int shelf_entries = -1;
static int shelf_number = -1;

static int seen_selected = -1;
static const entry_t *seen_list = NULL;
static int left_behind = -1;
static uint64_t select_since = 0;
static uint64_t last_move = 0;
static bool rapid = false;

static int back_from[4];
static uint64_t back_since = 0;     /* the cover flies back from Game info since then; 0: it doesn't */
static bool back_plain = false;     /* ... as a plain box: its picture is on the card, not in the pack */
static const entry_t *plain_entry = NULL;   /* the game that came back plain, and its cover's shape on Game info */
static float plain_aspect = 0.0f;

static int cover_x = COVER_X, cover_y = COVER_Y, cover_w = COVER_W, cover_h = COVER_H;

bool cover_shelf_on (void) {
    return options_get(OPTION_COVER_LAYOUT) == COVER_LAYOUT_SHELF && !safe_mode_active();
}

static bool memory_free_for (int bytes) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    return (heap.total - heap.used) >= bytes;
}

static uint32_t name_hash (const char *name) {
    uint32_t h = 2166136261u;
    for (; name && *name; name++) {
        h = (h ^ (uint8_t) *name) * 16777619u;
    }
    return h;
}

static color_t dimmed (color_t c, int bright) {
    return RGBA32(c.r * bright / 255, c.g * bright / 255, c.b * bright / 255, 0xFF);
}

static void box (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_mode_push();
        rdpq_set_mode_fill(color);
        rdpq_fill_rectangle(x0, y0, x1, y1);
    rdpq_mode_pop();
}

/* ---------- the spines' pictures ---------- */

void cover_shelf_reset (void) {
    if (holding) {
        rspq_wait();    /* nothing may still be drawing from them */
        for (int i = 0; i < SPINES; i++) {
            if (spines[i].top) {
                baked_art_free(spines[i].top);
            }
            if (spines[i].name.buffer) {
                surface_free(&spines[i].name);
            }
        }
        holding = false;
    }
    memset(spines, 0, sizeof(spines));
    shelf_list = NULL;
    shelf_entries = -1;
    shelf_number = -1;
}

/* The name on its colour, lying down, drawn by the chip into a small picture
   (it is stood up as the spine is drawn: text can't be turned). Its letters'
   soft edges may leave pixels marked see-through: the spine is drawn without
   the alpha test, so that doesn't matter. */
static bool name_make (spine_t *s, const entry_t *entry) {
    s->name = surface_alloc(FMT_RGBA16, NAME_W, NAME_H);
    if (!s->name.buffer) {
        return false;
    }
    color_t c = PLAIN_SPINES[name_hash(entry->name) % (sizeof(PLAIN_SPINES) / sizeof(PLAIN_SPINES[0]))];
    rdpq_attach(&s->name, NULL);
        rdpq_set_mode_fill(c);
        rdpq_fill_rectangle(0, 0, NAME_W, NAME_H);
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = NAME_W - 16, .height = NAME_H, .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES, .style_id = STL_WHITE,
        }, FNT_DEFAULT, 8, 0, "%s", display_name(entry));
    rdpq_detach();      /* the chip draws it in turn, before any frame that uses it */
    return true;
}

void cover_shelf_update (menu_t *menu) {
    const cover_list_t *covers = cover_list_current(menu);
    if (covers->entries <= 0 || covers->selected < 0 || covers->selected >= covers->entries) {
        return;
    }
    int shelf = covers->selected / SPINES;
    if (covers->list != shelf_list || covers->entries != shelf_entries || shelf != shelf_number) {
        cover_shelf_reset();    /* another shelf: let go of this one's spines */
        shelf_list = covers->list;
        shelf_entries = covers->entries;
        shelf_number = shelf;
    }
    if (rapid || !carousel_art_quiet()) {
        return;     /* the selected cover first; nothing while moves fly past */
    }
    /* One spine a frame, from the selected one outwards. */
    int along = covers->selected % SPINES;
    for (int d = 0; d < 2 * SPINES; d++) {
        int i = along + ((d & 1) ? (d + 1) / 2 : -(d / 2));
        int index = shelf * SPINES + i;
        if (i < 0 || i >= SPINES || index >= covers->entries || spines[i].tried) {
            continue;
        }
        spine_t *s = &spines[i];
        if (!memory_free_for(SPINE_MIN_FREE)) {
            return;     /* tried again once memory is freed; a plain spine meanwhile */
        }
        s->tried = true;
        s->entry = &covers->list[index];
        char code[5];
        if (carousel_art_code(menu, index, code) && baked_art_has(code, IMAGE_BOXART_TOP)) {
            s->top = baked_art_load(code, IMAGE_BOXART_TOP);
            if (s->top && (s->top->loading || !s->top->image)) {
                baked_art_free(s->top);
                s->top = NULL;
            }
        }
        if (!s->top) {
            name_make(s, s->entry);
        }
        holding = true;
        return;
    }
}

/* A picture lying down (a box's top label: its title at the left end) stood
   up on the spine, its left end at the top, the way a spine's words read.
   It is far larger than the chip's 4 KB of texture memory: it goes in bands
   of rows, as on the 3D box (box3d.c). @return false if it can't be drawn. */
static bool upright_draw (surface_t *image, int x, int y, int w, int h, int bright) {
    tex_format_t format = surface_get_format(image);
    if (format != FMT_RGBA16 && format != FMT_CI8) {
        return false;
    }
    int iw = image->width, ih = image->height;
    if (ih > iw) {
        /* Already standing up: as it is. */
        rdpq_mode_push();
            rdpq_set_mode_standard();
            rdpq_mode_filter(FILTER_BILINEAR);
            rdpq_set_prim_color(RGBA32(bright, bright, bright, 0xFF));
            rdpq_mode_combiner(RDPQ_COMBINER_TEX_FLAT);
            baked_art_tlut(image);
            rdpq_tex_blit(image, x, y, &(rdpq_blitparms_t) { .scale_x = (float) w / iw, .scale_y = (float) h / ih });
            rdpq_mode_tlut(TLUT_NONE);
        rdpq_mode_pop();
        return true;
    }
    int line_bytes = (format == FMT_CI8) ? ((iw + 7) & ~7) : (((iw * 2) + 7) & ~7);
    int capacity = (format == FMT_RGBA16) ? 4096 : 2048;
    int band = (capacity / line_bytes) - 1;
    if (band < 1) {
        return false;
    }
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_set_prim_color(RGBA32(bright, bright, bright, 0xFF));
        rdpq_mode_combiner(RDPQ_COMBINER_TEX_FLAT);
        baked_art_tlut(image);
        for (int t0 = 0; t0 < ih; t0 += band) {
            int t1 = (t0 + band < ih) ? (t0 + band) : ih;
            rdpq_tex_upload_sub(TILE0, image, NULL, 0, t0, iw, (t1 + 1 < ih) ? (t1 + 1) : ih);
            /* The picture's row t lands on the screen's column x + w - w * t / ih. */
            float xa = x + w - (float) w * t0 / ih, xb = x + w - (float) w * t1 / ih;
            float v0[5] = { xa, y, 0, t0, 1 };
            float v1[5] = { xa, y + h, iw, t0, 1 };
            float v2[5] = { xb, y + h, iw, t1, 1 };
            float v3[5] = { xb, y, 0, t1, 1 };
            rdpq_triangle(&TRIFMT_TEX, v0, v1, v2);
            rdpq_triangle(&TRIFMT_TEX, v0, v2, v3);
        }
        rdpq_mode_tlut(TLUT_NONE);
    rdpq_mode_pop();
    return true;
}

static void spine_draw (const entry_t *entry, int i, int x, int y, int bright) {
    spine_t *s = &spines[i];
    surface_t *image = NULL;
    if (s->entry == entry) {
        image = (s->top && s->top->image) ? s->top->image : (s->name.buffer ? &s->name : NULL);
    }
    if (image && upright_draw(image, x, y, SPINE_W, SPINE_H, bright)) {
        return;
    }
    color_t c = PLAIN_SPINES[name_hash(entry->name) % (sizeof(PLAIN_SPINES) / sizeof(PLAIN_SPINES[0]))];
    box(x, y, x + SPINE_W, y + SPINE_H, dimmed(c, bright));     /* its picture is on the way */
}

/* ---------- the pulled-out box ---------- */

/* The facts beside the cover, looked up once per selection. */
static const entry_t *facts_for = NULL;
static char facts_line[2][96];

static void facts_update (menu_t *menu, const cover_list_t *covers) {
    const entry_t *entry = &covers->list[covers->selected];
    if (facts_for == entry) {
        return;
    }
    facts_for = entry;
    facts_line[0][0] = facts_line[1][0] = '\0';
    if (entry->type != ENTRY_TYPE_ROM) {
        return;
    }
    path_t *path = covers->path(menu, covers->selected);
    const game_index_entry_t *known = game_index_find(path_get(path), (covers->list == menu->browser.list) ? entry->size : 0);
    path_free(path);
    if (!known) {
        return;
    }
    int year = GAME_INDEX_DATE_YEAR(known->date);
    if (year && known->developer && known->developer[0]) {
        snprintf(facts_line[0], sizeof(facts_line[0]), "%d \xC2\xB7 %s", year, known->developer);
    } else if (year) {
        snprintf(facts_line[0], sizeof(facts_line[0]), "%d", year);
    } else if (known->developer) {
        snprintf(facts_line[0], sizeof(facts_line[0]), "%s", known->developer);
    }
    char code[5] = { known->code[0], known->code[1], known->code[2], known->code[3], '\0' };
    const game_data_t *data = game_data_find(code);
    if (data) {
        const char *players = game_data_players_text(data, true);
        bool genre = data->genre && data->genre[0];
        if (players && players[0] && genre) {
            snprintf(facts_line[1], sizeof(facts_line[1]), "%s \xC2\xB7 %s", players, data->genre);
        } else if (players && players[0]) {
            snprintf(facts_line[1], sizeof(facts_line[1]), "%s", players);
        } else if (genre) {
            snprintf(facts_line[1], sizeof(facts_line[1]), "%s", data->genre);
        }
    }
}

static void words (int x, int y, int w, int h, uint8_t font, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = w, .height = h, .valign = VALIGN_TOP, .wrap = WRAP_ELLIPSES, .style_id = style,
    }, font, x, y, "%s", string);
}

/* The first letter of an entry's name, for the shelf's range. */
static char first_letter (const entry_t *entry) {
    const char *name = display_name(entry);
    for (; *name; name++) {
        if (isalnum((unsigned char) *name)) {
            return isalpha((unsigned char) *name) ? toupper((unsigned char) *name) : '#';
        }
    }
    return '#';
}

/* The selected cover on its way back from Game info. @return true while it flies. */
static bool back_draw (menu_t *menu, int index, int x, int y, int w, int h) {
    if (!back_since) {
        return false;
    }
    float t = animations_progress(back_since, BACK_MS);
    if (t >= 1.0f) {
        back_since = 0;
        return false;
    }
    float e = animations_ease_out(t);
    int x0 = back_from[0] + (int) ((x - back_from[0]) * e), y0 = back_from[1] + (int) ((y - back_from[1]) * e);
    int fw = (back_from[2] - back_from[0]) + (int) ((w - (back_from[2] - back_from[0])) * e);
    int fh = (back_from[3] - back_from[1]) + (int) ((h - (back_from[3] - back_from[1])) * e);
    if (fw > 4 && fh > 4 && !carousel_art_draw(menu, index, x0, y0, fw, fh, 255, false)) {
        box(x0, y0, x0 + fw, y0 + fh, theme_get()->panel);
    }
    return true;
}

static void cover_draw (menu_t *menu, const cover_list_t *covers, int bright) {
    int index = covers->selected;
    if (!versions_screen_active() && animations_cover_take(menu->mode, back_from)) {
        /* Back from Game info. In the pack: load it now, so no frame is without
           it. On the card: a plain box of its shape flies at once instead. */
        char code[5];
        float kept_aspect;
        back_plain = !carousel_art_aspect(menu, index, &kept_aspect)     /* kept while Game info was open */
            && !(carousel_art_code(menu, index, code) && baked_art_has(code, IMAGE_BOXART_FRONT));
        plain_entry = NULL;
        if (back_plain) {
            int bw = back_from[2] - back_from[0], bh = back_from[3] - back_from[1];
            if (bw > 0 && bh > 0) {
                plain_entry = &covers->list[index];
                plain_aspect = (float) bw / bh;
            }
        } else {
            carousel_art_load_now(menu);
            carousel_art_arrived(menu, index);      /* at full brightness from the start */
        }
        back_since = get_ticks_ms();
    }
    float aspect;
    bool art = carousel_art_aspect(menu, index, &aspect) && aspect > 0.0f;
    int w = COVER_W, h = COVER_H;
    if (!art && plain_entry == &covers->list[index]) {
        aspect = plain_aspect;      /* its picture comes in the same shape */
    }
    if (art || plain_entry == &covers->list[index]) {
        if ((float) COVER_W / COVER_H > aspect) {
            w = (int) (COVER_H * aspect);
        } else {
            h = (int) (COVER_W / aspect);
        }
    }
    int x = COVER_X, y = COVER_Y + ((COVER_H - h) / 2 & ~1);
    cover_x = x; cover_y = y; cover_w = w; cover_h = h;
    if (versions_screen_active() || back_draw(menu, index, x, y, w, h)) {
        return;     /* the versions column's cover is landing here, or it flies back from Game info */
    }
    /* Only now: noting it earlier would wipe out Game info's place before back_draw() has taken it. */
    animations_cover_note(menu->mode, x, y, x + w, y + h);     /* where Game info's cover flies from */
    color_t ring = dimmed(theme_get()->accent, bright);
    if (options_get(OPTION_SELECTION) != SELECTION_OFF) {
        box(x - RING, y - RING, x + w + RING, y + h + RING, ring);
    }
    if (art) {
        carousel_art_brightness(bright);
        carousel_art_draw(menu, index, x, y, w, h, 255, false);
        carousel_art_brightness(255);
        return;
    }
    box(x, y, x + w, y + h, dimmed(theme_get()->panel, bright));
    if (bright >= 255) {
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = w - 12, .height = h - 8, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
            .wrap = WRAP_WORD, .style_id = STL_DEFAULT,
        }, FNT_DEFAULT, x + 6, y + 4, "%s", display_name(&covers->list[index]));
    }
}

/* ---------- drawing ---------- */

/* Moves along the shelf: the spine lifting out, the one before settling. */
static void follow (const cover_list_t *covers) {
    uint64_t now = get_ticks_ms();
    if (covers->list != seen_list) {
        left_behind = -1;
        select_since = 0;
        rapid = false;
    } else if (covers->selected != seen_selected) {
        animations_note_direction(covers->selected - seen_selected);
        rapid = (now - last_move) < RAPID_MS;
        bool moves = !rapid && features_enabled(FEATURE_CAROUSEL_ANIMATION)
            && seen_selected / SPINES == covers->selected / SPINES;     /* on the same shelf */
        left_behind = moves ? seen_selected : -1;
        select_since = moves ? now : 0;
        last_move = now;
    } else if (rapid && now - last_move >= RAPID_MS) {
        rapid = false;      /* it has stopped: the spines load */
    }
    seen_list = covers->list;
    seen_selected = covers->selected;
}

static float lifting (void) {
    if (select_since == 0) {
        return 1.0f;
    }
    float t = (float) (get_ticks_ms() - select_since) / SELECT_MS;
    if (t >= 1.0f) {
        select_since = 0;
        left_behind = -1;
        return 1.0f;
    }
    return animations_ease_out(t);
}

void cover_shelf_draw (menu_t *menu, int bright) {
    const cover_list_t *covers = cover_list_current(menu);
    if (covers->entries <= 0 || covers->selected < 0 || covers->selected >= covers->entries) {
        return;
    }
    cover_deal_skip(menu);
    follow(covers);
    facts_update(menu, covers);
    const theme_t *t = theme_get();
    bool text = (bright >= 255);    /* text can't fade: it waits for the fade-in */

    if (text) {
        const char *name = display_name(&covers->list[covers->selected]);
        uint8_t font = title_font_pick(name, FACTS_W);
        words(FACTS_X, COVER_Y, FACTS_W, 36, font, STL_DEFAULT, name);
        int y = COVER_Y + 38;
        for (int i = 0; i < 2; i++) {
            if (facts_line[i][0]) {
                words(FACTS_X, y, FACTS_W, 20, FNT_DEFAULT, STL_GRAY, facts_line[i]);
                y += 20;
            }
        }
        int shelf = covers->selected / SPINES;
        int first = shelf * SPINES;
        int last = (first + SPINES < covers->entries) ? first + SPINES - 1 : covers->entries - 1;
        int shelves = (covers->entries + SPINES - 1) / SPINES;
        char where[48];
        snprintf(where, sizeof(where), "Shelf %d of %d \xC2\xB7 %c-%c", shelf + 1, shelves,
            first_letter(&covers->list[first]), first_letter(&covers->list[last]));
        words(FACTS_X, COVER_Y + COVER_H - 18, FACTS_W, 20, FNT_DEFAULT, STL_GRAY, where);
    }

    /* The board: the panel color, lit along its front edge, a shadow under it. */
    color_t panel = t->panel;
    color_t lit = RGBA32((panel.r * 2 + 14 > 255) ? 255 : panel.r * 2 + 14, (panel.g * 2 + 14 > 255) ? 255 : panel.g * 2 + 14,
        (panel.b * 2 + 14 > 255) ? 255 : panel.b * 2 + 14, 0xFF);
    color_t front = RGBA32((panel.r * 4 / 3 > 255) ? 255 : panel.r * 4 / 3, (panel.g * 4 / 3 > 255) ? 255 : panel.g * 4 / 3,
        (panel.b * 4 / 3 > 255) ? 255 : panel.b * 4 / 3, 0xFF);
    box(BOARD_X0, BOARD_Y, BOARD_X1, BOARD_Y + 2, dimmed(lit, bright));
    box(BOARD_X0, BOARD_Y + 2, BOARD_X1, BOARD_Y + BOARD_H, dimmed(front, bright));
    box(BOARD_X0, BOARD_Y + BOARD_H, BOARD_X1, BOARD_Y + BOARD_H + 2, RGBA32(0, 0, 0, 0xFF));

    /* The spines, the selected one lifted out in its frame. */
    float lift = lifting();
    int shelf = covers->selected / SPINES;
    int others = bright * OTHERS_BRIGHT / 255;
    for (int i = 0; i < SPINES; i++) {
        int index = shelf * SPINES + i;
        if (index >= covers->entries) {
            break;
        }
        int x = SHELF_X + i * (SPINE_W + SPINE_GAP);
        int up = 0;
        if (index == covers->selected) {
            up = (int) (LIFT * lift) & ~1;
        } else if (index == left_behind) {
            up = (int) (LIFT * (1.0f - lift)) & ~1;
        }
        int y = BOARD_Y - SPINE_H - up;
        if (index == covers->selected) {
            if (options_get(OPTION_SELECTION) != SELECTION_OFF) {
                box(x - FRAME_X, y - FRAME_Y, x + SPINE_W + FRAME_X, y + SPINE_H + FRAME_Y, dimmed(t->accent, bright));
            }
            spine_draw(&covers->list[index], i, x, y, bright);
        } else {
            spine_draw(&covers->list[index], i, x, y, others);
        }
    }

    cover_draw(menu, covers, bright);   /* last: flying back from Game info, it passes over the spines and the facts */
}

bool cover_shelf_loading_waits (void) {
    return back_plain && back_since && animations_progress(back_since, BACK_MS) < 1.0f;
}

void cover_shelf_selected_place (int *center_x, int *center_y, int *w, int *h) {
    *center_x = cover_x + cover_w / 2;
    *center_y = cover_y + cover_h / 2;
    *w = COVER_W;
    *h = COVER_H;
}
