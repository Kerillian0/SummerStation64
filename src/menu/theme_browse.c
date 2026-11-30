#include <libdragon.h>

#include "theme_browse.h"
#include "theme.h"
#include "card_themes.h"
#include "menu_options.h"
#include "fonts.h"
#include "sound.h"
#include "theme_pack.h"
#include "mix_match.h"
#include "theme_shuffle.h"
#include "utils/fs.h"

#define SQUARES         (5)
#define SQUARE_SIZE     (16)
#define SQUARE_GAP      (3)
#define REST_MS         (300)   /* on a row this long before its theme is shown */
#define MEDIA_REST_MS   (1000)  /* ...and this long before its music, sounds and font */
#define FONT_RESERVE    (256 * 1024)    /* left free after a sample font is loaded */

static color_t swatch[THEME_CHOICE_COUNT][SQUARES];
static bool known[THEME_CHOICE_COUNT];
static int known_generation = -1;

static int list[THEME_CHOICE_COUNT];
static int list_count = 0;

static int hovered = -1;            /* the row's choice, and since when */
static uint32_t hovered_at = 0;
static int shown = -1;              /* the choice shown behind Settings, -1 = the one in use */
static int sounding = -1;           /* the choice whose music and sounds are playing, -1 = the one in use's */
static int font_for = -1;           /* the choice the sample font was looked for (-1: none yet) */
static rdpq_font_t *sample_font = NULL;

static bool valid (int choice) {
    return choice >= 0 && choice < THEME_CHOICE_COUNT;
}

static void note (int choice, const theme_t *t) {
    swatch[choice][0] = t->color1;
    swatch[choice][1] = (t->bg_type == THEME_BG_SOLID) ? t->color1 : t->color2;
    swatch[choice][2] = t->panel;
    swatch[choice][3] = t->accent;
    swatch[choice][4] = t->text;
    known[choice] = true;
}

static void forget_if_rescanned (void) {
    if (known_generation != card_themes_generation()) {
        known_generation = card_themes_generation();
        for (int i = 0; i < THEME_CHOICE_COUNT; i++) {
            known[i] = false;
        }
    }
}

void theme_browse_open (const int *choices, int count) {
    forget_if_rescanned();
    list_count = 0;
    for (int i = 0; i < count && list_count < THEME_CHOICE_COUNT; i++) {
        if (valid(choices[i])) {
            list[list_count++] = choices[i];
        }
    }
    /* The built-ins need no card: all at once. "From SD Card" and card themes wait for step(). */
    theme_t t;
    for (int i = 0; i < list_count; i++) {
        int c = list[i];
        if (!known[c] && c != BUILTIN_THEME_FROM_CARD && c < THEME_CHOICE_CARD) {
            theme_load_choice(&t, c);
            note(c, &t);
        }
    }
    hovered = -1;
    shown = -1;
    sounding = -1;
    font_for = -1;
}

static void show (int choice) {
    if (choice == card_themes_in_use_choice()) {
        if (shown != -1) {
            theme_reload();     /* the one in use, exactly as chosen */
            fonts_restyle();
        }
        shown = -1;
        return;
    }
    theme_t t;
    theme_load_choice(&t, choice);
    note(choice, &t);
    theme_preview(&t, true);    /* background made on the next draw */
    fonts_restyle();
    shown = choice;
    debugf("theme browse: showing choice %d\n", choice);
}

static void sample_font_free (void) {
    if (sample_font) {
        rspq_wait();    /* nothing may still be drawing with it */
        rdpq_text_unregister_font(FNT_THEME_SAMPLE);
        rdpq_font_free(sample_font);
        sample_font = NULL;
    }
    font_for = -1;
}

/* The theme's music and button sounds, as if it were in use (a built-in: the menu's own). */
static void sound_as (int choice) {
    uint32_t start = get_ticks_ms();
    if (choice == -1) {
        theme_pack_preview_end();
    } else {
        theme_pack_preview_folder((choice >= THEME_CHOICE_CARD) ? card_themes_folder_of(choice) : NULL);
    }
    sound_reload_files();
    sounding = choice;
    debugf("theme browse: sounds and music of choice %d in %d ms\n", choice, (int) (get_ticks_ms() - start));
}

/* A card theme's own font, for the sample line: only with room to spare. */
static void font_as (int choice) {
    sample_font_free();
    font_for = choice;
    const char *folder = (choice >= THEME_CHOICE_CARD) ? card_themes_folder_of(choice) : NULL;
    if (!folder || mix_match_fixed(MIX_FONT, NULL)) {
        return;     /* none, or Mix and Match keeps one font whatever the theme */
    }
    char path[200];
    snprintf(path, sizeof(path), "%s/font.font64", folder);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    long free_now = heap.total - heap.used;
    if (size <= 16 || (size * 4) + FONT_RESERVE > free_now) {   /* unpacked it may take a few times its file size */
        debugf("theme browse: %s left out (%ld bytes, %ld free)\n", path, size, free_now);
        return;
    }
    uint32_t start = get_ticks_ms();
    sample_font = rdpq_font_load(path);
    if (!sample_font) {
        return;
    }
    rdpq_font_style(sample_font, STL_DEFAULT, &((rdpq_fontstyle_t) { .color = theme_get()->text, .outline_color = RGBA32(0, 0, 0, 255) }));
    rdpq_text_register_font(FNT_THEME_SAMPLE, sample_font);
    debugf("theme browse: sample font %s in %d ms\n", path, (int) (get_ticks_ms() - start));
}

void theme_browse_step (int choice) {
    if (!valid(choice)) {
        return;
    }
    uint32_t now = get_ticks_ms();
    if (choice != hovered) {
        hovered = choice;
        hovered_at = now;
        sample_font_free();     /* the last row's font: not kept while moving */
    }
    int target = (choice == card_themes_in_use_choice()) ? -1 : choice;
    if (target != shown && (now - hovered_at) >= REST_MS) {
        show(choice);
        return;     /* one card read a frame at most */
    }
    if (target == shown && (now - hovered_at) >= MEDIA_REST_MS) {
        if (sounding != target) {
            sound_as(target);
            return;
        }
        if (font_for != choice) {
            font_as(choice);
            return;
        }
    }
    /* One unknown theme's colours a frame, the rows near the cursor first. */
    int at = 0;
    for (int i = 0; i < list_count; i++) {
        if (list[i] == choice) {
            at = i;
        }
    }
    for (int d = 0; d < list_count; d++) {
        for (int side = 0; side < 2; side++) {
            int i = side ? at - d : at + d;
            if (i < 0 || i >= list_count || known[list[i]]) {
                continue;
            }
            theme_t t;
            theme_load_choice(&t, list[i]);
            note(list[i], &t);
            return;
        }
    }
}

void theme_browse_swatch_draw (int choice, int x, int y, int row_height) {
    if (!valid(choice) || !known[choice]) {
        return;
    }
    int top = y + ((row_height - SQUARE_SIZE) / 2);
    rdpq_set_mode_fill(RGBA32(0, 0, 0, 255));
    for (int i = 0; i < SQUARES; i++) {
        int left = x + (i * (SQUARE_SIZE + SQUARE_GAP));
        rdpq_fill_rectangle(left, top, left + SQUARE_SIZE, top + SQUARE_SIZE);   /* a dark edge, so light and dark squares both stand out */
    }
    for (int i = 0; i < SQUARES; i++) {
        int left = x + (i * (SQUARE_SIZE + SQUARE_GAP));
        color_t c = swatch[choice][i];
        c.a = 255;
        rdpq_set_mode_fill(c);
        rdpq_fill_rectangle(left + 2, top + 2, left + SQUARE_SIZE - 2, top + SQUARE_SIZE - 2);
    }
    rdpq_set_mode_standard();
}

void theme_browse_close (bool kept) {
    theme_shuffle_flush();      /* marks made with Z */
    sample_font_free();
    if (sounding != -1) {
        theme_pack_preview_end();
        if (!kept) {
            sound_reload_files();   /* the theme in use's music and sounds again (A: applying the new theme reloads them) */
        }
        sounding = -1;
    }
    if (!kept && shown != -1) {
        theme_reload();
        fonts_restyle();
    }
    shown = -1;
    hovered = -1;
}

bool theme_browse_sample_draw (int x, int y, int width, int height) {
    if (!sample_font || font_for != hovered) {
        return false;
    }
    rdpq_text_printf(&(rdpq_textparms_t) { .width = width, .height = height, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_THEME_SAMPLE, x, y, "The quick brown fox 0123");
    return true;
}
