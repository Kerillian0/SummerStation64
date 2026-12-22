#include <stdio.h>
#include <libdragon.h>

#include "font_choice.h"
#include "menu_features.h"
#include "menu_options.h"
#include "memory_note.h"

/* Each typeface comes in the same five files: <base>.font64 (full),
   -Latin, -Title, -Title20 and -Small (the Makefile's font rules). */
static const char *const BASES[MENU_FONT_COUNT] = { "Firple-Bold", "LexendSS64-Bold" };

const char *menu_font_name (int value) {
    static const char *const names[MENU_FONT_COUNT] = { "Firple", "Lexend" };
    return (value >= 0 && value < MENU_FONT_COUNT) ? names[value] : names[0];
}

static const char *base (void) {
    int value = options_get(OPTION_MENU_FONT);
    return BASES[(value >= 0 && value < MENU_FONT_COUNT) ? value : 0];
}

const char *font_choice_sized_path (const char *size) {
    static char path[3][64];
    static int next = 0;
    char *out = path[next];
    next = (next + 1) % 3;
    snprintf(out, sizeof(path[0]), "rom:/menu/fonts/%s-%s.font64", base(), size);
    return out;
}

const char *font_choice_name (int choice) {
    switch (choice) {
        case FONT_FULL: return "Full";
        case FONT_SMALL: return "Latin Only";
        default: return "Auto";
    }
}

const char *font_choice_path (void) {
    bool small;

    switch (options_get(OPTION_FONT)) {
        case FONT_FULL:
            /* The full set needs about 700 KB more. Since v0.5 the menu
               itself leaves too little for that on a console without the
               Expansion Pak (2,313 KB of heap, about 1,820 KB used at rest
               with Latin Only, measured 2026-11-14), so it would stop at
               start-up: use Latin Only there, and say so. */
            small = !features_expansion_pak();
            if (small) {
                memory_note_cut(MEMORY_CUT_FULL_FONT);
            }
            break;
        case FONT_SMALL:
            small = true;
            break;
        default:
            small = !features_expansion_pak();
            break;
    }

    static char path[64];
    if (small) {
        snprintf(path, sizeof(path), "rom:/menu/fonts/%s-Latin.font64", base());
    } else {
        snprintf(path, sizeof(path), "rom:/menu/fonts/%s.font64", base());
    }
    debugf("font: %s\n", path);
    return path;
}
