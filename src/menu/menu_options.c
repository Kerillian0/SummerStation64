#include <libdragon.h>
#include <stdio.h>

#include "ini_parser.h"
#include "menu_options.h"
#include "profiles.h"
#include "safe_file.h"

#define OPTIONS_PATH        profiles_file("options.ini")   /* the playing profile's */
#define OPTIONS_TMP_PATH    profiles_file("options.tmp")
#define SHARED_PATH         "sd:/menu/options.ini"         /* the first profile's, which also holds the console's own */
#define SHARED_TMP_PATH     "sd:/menu/options.tmp"

typedef struct {
    const char *key;
    int default_value;
} option_info_t;

static const option_info_t option_info[OPTION_COUNT] = {
    [OPTION_SORT_ORDER] = { "sort_order", 3 },     /* SORT_RECENT_FIRST: Recently Played (the owner, 2026-11-14) */
    [OPTION_FONT] = { "font", 0 },
    /* Not "frame_rate": that key was written while the setting was on trial, and
       a leftover 60 must not stay switched on now that the row is hidden. */
    [OPTION_FRAME_RATE] = { "frame_rate_experiment", 0 },
    [OPTION_INTRO] = { "intro", 1 },    /* INTRO_ON: at power-on */
    [OPTION_FADE] = { "fade", 2 },      /* FADE_2_SECONDS */
    [OPTION_THEME] = { "theme", 0 },            /* from the SD card, or Midnight */
    [OPTION_INTRO_LOGO] = { "intro_logo", 1 },  /* classic */
    [OPTION_TAB1] = { "tab1", 1 },      /* Games */
    [OPTION_TAB2] = { "tab2", 2 },      /* Favorites */
    [OPTION_TAB3] = { "tab3", 3 },      /* Folders */
    [OPTION_TAB4] = { "tab4", 0 },      /* nothing; Recent is the player's to add */
    [OPTION_TAB5] = { "tab5", 0 },
    [OPTION_TAB6] = { "tab6", 0 },
    [OPTION_TAB7] = { "tab7", 0 },
    [OPTION_TAB8] = { "tab8", 0 },
    [OPTION_CLOCK_24H] = { "clock_24h", 0 },
    [OPTION_MUSIC_BOOST] = { "music_boost", 0 }, /* off */
    [OPTION_WALLPAPER] = { "wallpaper", 0 },    /* the theme's background */
    [OPTION_WALLPAPER_MOVED] = { "wallpaper_moved", 0 },    /* not looked for yet */
    [OPTION_INFO_BACKDROP] = { "info_backdrop", 0 },    /* the cover */
    [OPTION_SAVE_PANEL] = { "save_panel", 1 },    /* on */
    [OPTION_TAB1_LAYOUT] = { "tab1_layout", 0 },    /* as on Look > Style */
    [OPTION_TAB2_LAYOUT] = { "tab2_layout", 0 },
    [OPTION_TAB3_LAYOUT] = { "tab3_layout", 0 },
    [OPTION_TAB4_LAYOUT] = { "tab4_layout", 0 },
    [OPTION_TAB5_LAYOUT] = { "tab5_layout", 0 },
    [OPTION_TAB6_LAYOUT] = { "tab6_layout", 0 },
    [OPTION_TAB7_LAYOUT] = { "tab7_layout", 0 },
    [OPTION_TAB8_LAYOUT] = { "tab8_layout", 0 },
    [OPTION_NIGHT_THEME] = { "night_theme", 0 },    /* off */
    [OPTION_NIGHT_THEME_KEY] = { "night_theme_key", 0 },
    [OPTION_NIGHT_FROM] = { "night_from", 19 },     /* 7 PM */
    [OPTION_DAY_FROM] = { "day_from", 7 },          /* 7 AM */
    [OPTION_OVERLAY] = { "overlay", 0 },            /* the theme's (usually none) */
    [OPTION_ACCENT_FOLLOW] = { "accent_follow", 0 },    /* off */
    [OPTION_COVER_SIZE] = { "cover_size", 1 },      /* Normal */
    [OPTION_SIDE_COUNT] = { "side_count", 0 },      /* one each side */
    [OPTION_MINIMAL] = { "minimal", 0 },            /* off */
    [OPTION_TAB_STYLE] = { "tab_style", 0 },        /* filled */
    [OPTION_CLOCK_STYLE] = { "clock_style", 0 },    /* in a box */
    [OPTION_BADGE_NEW] = { "badge_new", 0 },        /* the title panel's badges: 0 shown, 1 hidden */
    [OPTION_BADGE_PLAYERS] = { "badge_players", 0 },
    [OPTION_BADGE_EXPANSION] = { "badge_expansion", 0 },
    [OPTION_BADGE_SAVE] = { "badge_save", 0 },
    [OPTION_BADGE_HACK] = { "badge_hack", 0 },
    [OPTION_BADGE_STATUS] = { "badge_status", 0 },
    [OPTION_MUSIC_FROM] = { "music_from", 0 },    /* the theme's */
    [OPTION_MUSIC_FROM_KEY] = { "music_from_key", 0 },
    [OPTION_SOUNDS_FROM] = { "sounds_from", 0 },
    [OPTION_SOUNDS_FROM_KEY] = { "sounds_from_key", 0 },
    [OPTION_FONT_FROM] = { "font_from", 0 },
    [OPTION_FONT_FROM_KEY] = { "font_from_key", 0 },
    [OPTION_THEME_SHUFFLE] = { "theme_shuffle", 0 },  /* off */
    [OPTION_BACKUP_VERSION] = { "backup_version", 0 },  /* none yet */
    [OPTION_TAB_BOXES] = { "tab_boxes", 10 },  /* solid, as before */
    [OPTION_TITLE_BOX] = { "title_box", 9 },   /* 85%, as before */
    [OPTION_VEE_BOX] = { "vee_box", 10 },      /* solid, as before */
    [OPTION_PLAYER_SHOWN] = { "player_shown", 0 },    /* picture and name */
    [OPTION_FOLDER_HINT] = { "folder_hint", 0 },      /* none pointed out yet */
    [OPTION_GAME_INFO_LAYOUT] = { "game_info_layout", 0 },    /* Box */
    [OPTION_COVER_LAYOUT] = { "cover_layout", 0 },    /* a row */
    [OPTION_FOLDERS_LAYOUT] = { "folders_layout", 0 },    /* with the preview */
    [OPTION_SIMPLE_MODE] = { "simple_mode", 0 },      /* off */
    [OPTION_RETRO_ON_GAMES] = { "retro_on_games", 1 },    /* hide: the Retro tab has them */
    [OPTION_RING_TINT] = { "ring_tint", 1 },    /* on the Game info screen */
    [OPTION_PERF_OVERLAY] = { "perf_overlay", 0 },
    [OPTION_PAK_BADGES] = { "pak_badges", 2 },  /* colored */
    [OPTION_SELECTION] = { "selection", 2 },    /* off */
    [OPTION_BOX_HOVER] = { "box_hover", 3 },    /* float and sway */
    [OPTION_COVER_STYLE] = { "cover_style", 0 }, /* boxes */
    [OPTION_GAME_VERSIONS] = { "game_versions", 0 }, /* separate */
    [OPTION_REGION_COPIES] = { "region_copies", 0 }, /* separate */
    [OPTION_PREFERRED_REGION] = { "preferred_region", 0 }, /* USA */
    [OPTION_SHOT_SIZE] = { "shot_size", 0 }, /* full */
    [OPTION_SHOT_DITHER] = { "shot_dither", 0 }, /* smooth */
    [OPTION_SHOT_BUTTON] = { "shot_button", 0 }, /* hold START */
    [OPTION_CLIP_LENGTH] = { "clip_length", 1 }, /* 10 seconds */
    [OPTION_CLIP_SIZE] = { "clip_size", 1 }, /* half */
    [OPTION_CLIP_FPS] = { "clip_fps", 0 }, /* 15 a second */
    [OPTION_CLIP_DITHER] = { "clip_dither", 0 }, /* smooth */
    [OPTION_HOMEBREW_ON_GAMES] = { "homebrew_on_games", 0 }, /* show */
    [OPTION_HACKS_ON_GAMES] = { "hacks_on_games", 0 }, /* show */
    [OPTION_THEME_KEY] = { "theme_key", 0 },
    [OPTION_MUSIC_VOLUME] = { "music_volume", 5 }, /* the stock level */
    [OPTION_SOUND_VOLUME] = { "sound_volume", 5 },
    [OPTION_INTRO_TITLE] = { "intro_name", 0 }, /* Text (the picture title and its key intro_title are gone) */
    [OPTION_NAME_ENTRY] = { "name_entry", 0 }, /* the keyboard */
    [OPTION_AVATAR_SHAPE] = { "avatar_shape", 0 }, /* round */
    [OPTION_ANIMATIONS] = { "animations", 0 }, /* snappy: the menu as it always was */
    [OPTION_ASSISTANT] = { "assistant", 2 }, /* now and then */
    [OPTION_ASSISTANT_MOOD] = { "assistant_mood", 0 }, /* eager */
    [OPTION_ASSISTANT_SKIN] = { "assistant_skin", 0 }, /* Vee, the menu's own */
    [OPTION_ASSISTANT_COLOR] = { "assistant_color", 0 }, /* the fairy's own */
    [OPTION_ASSISTANT_ARRIVAL] = { "assistant_arrival", 0 }, /* flies in */
    [OPTION_ASSISTANT_IDLE] = { "assistant_idle", 0 }, /* bobs */
    [OPTION_ASSISTANT_GLOW] = { "assistant_glow", 0 }, /* steady */
    [OPTION_COVER_CLIPS] = { "cover_clips", 1 }, /* on */
    [OPTION_GAME_START] = { "game_start", 0 }, /* the box opens */
    [OPTION_PARTY_TEST] = { "party_test", 0 }, /* count the real controllers */
    [OPTION_VERSIONS_LAYOUT] = { "versions_layout", 0 }, /* on the left */
    [OPTION_CONSOLE_TYPE] = { "console_type", 0 }, /* an N64 on a CRT */
    [OPTION_WHATS_NEW_SEEN] = { "whats_new_seen", 0 }, /* none yet */
    [OPTION_ATTRACT] = { "attract_mode", 0 }, /* off */
    [OPTION_ATTRACT_DIRECTION] = { "attract_direction", 0 }, /* right to left */
    [OPTION_SCREEN_DIM] = { "screen_dim", 0 }, /* off */
    [OPTION_ATTRACT_STYLE] = { "attract_style", 0 }, /* drifting covers */
    [OPTION_ASSISTANT_NOW] = { "assistant_now", 0 }, /* not known */
    [OPTION_MENU_FONT] = { "menu_font", 0 }, /* Firple */
#ifdef RA_TEST
    [OPTION_RA_TEST] = { "ra_test", 0 }, /* off: the RetroAchievements experiment */
#endif
};

static int values[OPTION_COUNT];
static bool loaded = false;
static int loaded_for = 0;      /* profiles_generation() when loaded */
static bool dirty = false;
static bool shared_dirty = false;

/* Options that belong to the console, not the player: the same for every
   profile, kept in the first profile's file. Character Set applies at a
   restart, before anyone is asked who is playing. */
static bool shared (int option) {
    return option == OPTION_FONT || option == OPTION_FRAME_RATE || option == OPTION_PARTY_TEST
        || option == OPTION_AVATAR_SHAPE   /* the pictures show side by side on "Who's playing?" */
        || option == OPTION_CONSOLE_TYPE /* one console, whoever plays (setup_wizard.h) */
        || option == OPTION_MENU_FONT    /* loaded at start-up, like Character Set (font_choice.h) */
        || option == OPTION_WHATS_NEW_SEEN
        || option == OPTION_BACKUP_VERSION   /* settings_backup.h: one console, one backup per new version */
        || option == OPTION_FOLDER_HINT      /* folder_hint.h: the card's folders, whoever plays */
#ifdef RA_TEST
        || option == OPTION_RA_TEST      /* an experiment for the console, not a player */
#endif
        ;
}

static ini_t *shared_load (void) {
    ini_t *ini = ini_load(SHARED_PATH);
    return ini ? ini : ini_try_load(SHARED_TMP_PATH);
}

static void load (void) {
    if (loaded && loaded_for == profiles_generation()) {
        return;
    }
    loaded = true;
    loaded_for = profiles_generation();     /* another player: their own choices */

    /* If power was cut between remove and rename, the temp file is the good copy. */
    ini_t *ini = ini_load(OPTIONS_PATH);
    if (!ini) {
        ini = ini_try_load(OPTIONS_TMP_PATH);
    }
    for (int i = 0; i < OPTION_COUNT; i++) {
        values[i] = ini_get_int(ini, "options", option_info[i].key, option_info[i].default_value);
    }
    ini_free(ini);
    if (profiles_current() > 0) {
        ini_t *first = shared_load();
        for (int i = 0; i < OPTION_COUNT; i++) {
            if (shared(i)) {
                values[i] = ini_get_int(first, "options", option_info[i].key, option_info[i].default_value);
            }
        }
        ini_free(first);
    }
}

int options_default (option_t option) {
    return (option < 0 || option >= OPTION_COUNT) ? 0 : option_info[option].default_value;
}

int options_get (option_t option) {
    if (option < 0 || option >= OPTION_COUNT) {
        return 0;
    }
    load();
    return values[option];
}

void options_change (option_t option, int value) {
    if (option < 0 || option >= OPTION_COUNT) {
        return;
    }
    load();
    values[option] = value;
    dirty = true;
    if (shared(option) && profiles_current() > 0) {
        shared_dirty = true;
    }
}

void options_set (option_t option, int value) {
    options_change(option, value);
    options_flush();
}

/* Written to a temporary file first, so a power cut can't leave half a file. */
void options_flush (void) {
    if (!dirty) {
        return;
    }
    dirty = false;

    ini_t *ini = ini_create();
    for (int i = 0; i < OPTION_COUNT; i++) {
        ini_set_int(ini, "options", option_info[i].key, values[i]);
    }
    if (ini_save(ini, OPTIONS_TMP_PATH)) {
        if (!safe_file_replace(OPTIONS_TMP_PATH, OPTIONS_PATH)) {
            debugf("options: could not replace %s\n", OPTIONS_PATH);
        }
    } else {
        debugf("options: could not write %s\n", OPTIONS_TMP_PATH);
    }
    ini_free(ini);

    /* A console option changed by another player: into the first profile's file too. */
    if (shared_dirty) {
        shared_dirty = false;
        ini_t *first = shared_load();
        if (!first) {
            first = ini_create();
        }
        for (int i = 0; i < OPTION_COUNT; i++) {
            if (shared(i)) {
                ini_set_int(first, "options", option_info[i].key, values[i]);
            }
        }
        if (!ini_save(first, SHARED_TMP_PATH) || !safe_file_replace(SHARED_TMP_PATH, SHARED_PATH)) {
            debugf("options: could not write %s\n", SHARED_PATH);
        }
        ini_free(first);
    }
}
