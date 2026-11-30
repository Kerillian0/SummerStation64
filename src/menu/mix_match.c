#include <libdragon.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "card_themes.h"
#include "menu_options.h"
#include "mix_match.h"
#include "utils/fs.h"

static const option_t value_option[MIX_KIND_COUNT] = { OPTION_MUSIC_FROM, OPTION_SOUNDS_FROM, OPTION_FONT_FROM };
static const option_t key_option[MIX_KIND_COUNT] = { OPTION_MUSIC_FROM_KEY, OPTION_SOUNDS_FROM_KEY, OPTION_FONT_FROM_KEY };

mix_kind_t mix_match_kind_of (const char *file_name) {
    if (!strcasecmp(file_name, "music.wav64") || !strcasecmp(file_name, "intro.wav64")) {
        return MIX_MUSIC;
    }
    if (!strcasecmp(file_name, "font.font64")) {
        return MIX_FONT;
    }
    return MIX_SOUNDS;
}

/* The card theme a row points at, found again by its folder name; -1 if it is not a card theme or the folder is gone. */
static int card_choice (mix_kind_t kind) {
    int value = options_get(value_option[kind]);
    if (value < MIX_CARD) {
        return -1;
    }
    int choice = card_themes_choice_of_key(options_get(key_option[kind]));
    if (choice < 0) {
        options_change(value_option[kind], MIX_THEMES);     /* its folder is gone: Theme's again */
    } else if (MIX_CARD + (choice - THEME_CHOICE_CARD) != value) {
        options_change(value_option[kind], MIX_CARD + (choice - THEME_CHOICE_CARD));     /* the list moved: follow the folder */
    }
    return choice;
}

bool mix_match_fixed (mix_kind_t kind, const char **folder) {
    int value = options_get(value_option[kind]);
    if (value == MIX_OWN) {
        if (folder) {
            *folder = NULL;
        }
        return true;
    }
    int choice = card_choice(kind);
    if (choice < 0) {
        return false;   /* Theme's, or its folder is gone: Theme's */
    }
    if (folder) {
        *folder = card_themes_folder_of(choice);
    }
    return true;
}

void mix_match_note (mix_kind_t kind) {
    int value = options_get(value_option[kind]);
    if (value >= MIX_CARD) {
        options_change(key_option[kind], card_themes_key_of(THEME_CHOICE_CARD + value - MIX_CARD));
    }
}

/* Which card themes have music, sounds or a font: one look in each folder, again after Settings reads the themes folder again. */
static uint8_t has[CARD_THEMES_MAX];
static int has_generation = -1;

static void look_in_folders (void) {
    int generation = card_themes_generation();
    if (generation == has_generation) {
        return;
    }
    uint32_t started = get_ticks_ms();
    memset(has, 0, sizeof(has));
    for (int i = 0; i < CARD_THEMES_MAX; i++) {
        const char *folder = card_themes_folder_of(THEME_CHOICE_CARD + i);
        if (!folder) {
            break;
        }
        char path[128];
        snprintf(path, sizeof(path), "%s", folder);
        dir_t info;
        int result = dir_findfirst(path, &info);
        while (result == 0) {
            const char *dot = strrchr(info.d_name, '.');
            if (info.d_type != DT_DIR && dot && (!strcasecmp(dot, ".wav64") || !strcasecmp(dot, ".font64"))) {
                has[i] |= 1 << mix_match_kind_of(info.d_name);
            }
            result = dir_findnext(path, &info);
        }
    }
    for (int k = 0; k < MIX_KIND_COUNT; k++) {
        card_choice(k);     /* rows pointing at a theme that moved in the list follow it */
    }
    has_generation = card_themes_generation();
    debugf("mix and match: looked in the theme folders in %d ms\n", (int) (get_ticks_ms() - started));
}

static const char *name_of (mix_kind_t kind, int value) {
    if (value == MIX_THEMES) {
        return "Theme's";
    }
    if (value == MIX_OWN) {
        return "Menu's Own";
    }
    look_in_folders();
    int i = value - MIX_CARD;
    if (i < 0 || i >= CARD_THEMES_MAX || !(has[i] & (1 << kind))) {
        return "";
    }
    return card_themes_choice_name(THEME_CHOICE_CARD + i);
}

const char *mix_match_music_name (int value) {
    return name_of(MIX_MUSIC, value);
}

const char *mix_match_sounds_name (int value) {
    return name_of(MIX_SOUNDS, value);
}

const char *mix_match_font_name (int value) {
    return name_of(MIX_FONT, value);
}
