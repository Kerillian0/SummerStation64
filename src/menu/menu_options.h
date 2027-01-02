/**
 * @file menu_options.h
 * @brief The player's own menu preferences that are not on/off switches.
 *
 * On/off switches that a theme may also set live in menu_features. These are
 * personal choices with more than two values, saved to options.ini.
 */

#ifndef MENU_OPTIONS_H__
#define MENU_OPTIONS_H__

typedef enum {
    OPTION_SORT_ORDER,  /**< a sort_order_t value */
    OPTION_FONT,        /**< a font_choice_t value */
    OPTION_FRAME_RATE,  /**< a frame_rate_t value */
    OPTION_INTRO,       /**< an intro_choice_t value (see intro.h) */
    OPTION_FADE,        /**< an intro_fade_t value (see intro.h) */
    OPTION_THEME,       /**< a builtin_theme_t value (see builtin_themes.h), or a card theme from THEME_CHOICE_CARD on (card_themes.h) */
    OPTION_INTRO_LOGO,  /**< an intro_logo_t value (see intro_logo.h) */
    OPTION_TAB1,        /**< first place on the tab bar: a tab_choice_t value (see tabs.h) */
    OPTION_TAB2,
    OPTION_TAB3,
    OPTION_TAB4,
    OPTION_RING_TINT,   /**< a ring_tint_t value (see art_tint.h) */
    OPTION_PERF_OVERLAY, /**< 1: show frame time and free memory on screen (see debug_stats.h) */
    OPTION_PAK_BADGES,  /**< a pak_badges_t value (see games_ui.h) */
    OPTION_SELECTION,   /**< a selection_style_t value (see games_ui.h) */
    OPTION_BOX_HOVER,   /**< a box_hover_t value (see box_motion.h) */
    OPTION_COVER_STYLE, /**< a cover_style_t value (see carousel_art.h) */
    OPTION_GAME_VERSIONS, /**< a game_versions_t value (see games_filter.h) */
    OPTION_REGION_COPIES, /**< a region_copies_t value (see region_pick.h) */
    OPTION_PREFERRED_REGION, /**< a preferred_region_t value (see region_pick.h) */
    OPTION_SHOT_SIZE,   /**< a screenshot_size_t value (see screenshot.h) */
    OPTION_SHOT_DITHER, /**< a screenshot_dither_t value (see screenshot.h) */
    OPTION_SHOT_BUTTON, /**< a screenshot_button_t value (see screenshot.h) */
    OPTION_CLIP_LENGTH, /**< a clip_length_t value (see clip.h) */
    OPTION_CLIP_SIZE,   /**< a screenshot_size_t value, for clips */
    OPTION_CLIP_FPS,    /**< a clip_fps_t value */
    OPTION_CLIP_DITHER, /**< a screenshot_dither_t value, for clips */
    OPTION_HOMEBREW_ON_GAMES, /**< a homebrew_on_games_t value (see games_filter.h) */
    OPTION_HACKS_ON_GAMES, /**< a hacks_on_games_t value (see games_filter.h) */
    OPTION_THEME_KEY,   /**< which card theme option `theme` means, by its folder name (see card_themes.h) */
    OPTION_MUSIC_VOLUME, /**< 0-10, see volume.h */
    OPTION_SOUND_VOLUME, /**< 0-10, see volume.h */
    OPTION_INTRO_TITLE, /**< an intro_title_t value (see intro.h) */
    OPTION_NAME_ENTRY,  /**< a name_entry_t value (see name_keyboard.h) */
    OPTION_AVATAR_SHAPE, /**< an avatar_shape_t value (see avatars.h); the same for every player */
    OPTION_ANIMATIONS,  /**< an animations_t value (see animations.h) */
    OPTION_ASSISTANT,   /**< an assistant_often_t value (see assistant.h) */
    OPTION_ASSISTANT_MOOD, /**< an assistant_mood_t value */
    OPTION_ASSISTANT_SKIN, /**< 0 Vee (the menu's own), 1 on a baked skin (see assistant.h) */
    OPTION_ASSISTANT_COLOR, /**< 0 the fairy's own, 1 the theme's accent, 2 on a named colour (assistant.c) */
    OPTION_ASSISTANT_ARRIVAL, /**< how the fairy comes and goes (assistant.c) */
    OPTION_ASSISTANT_IDLE, /**< how it moves while it stays */
    OPTION_ASSISTANT_GLOW, /**< its glow: steady, or breathing gently or strongly */
    OPTION_COVER_CLIPS, /**< 1: preview clips on the cover rows too (cover_clip.c) */
    OPTION_GAME_START,  /**< a game_start_t value: what shows while a game starts (game_start.h) */
    OPTION_PARTY_TEST,  /**< hidden, for testing: count this many controllers (see party.h); 0 counts the real ones */
    OPTION_VERSIONS_LAYOUT, /**< a versions_layout_t value: where the column of a game's versions sits (versions_screen.h) */
    OPTION_CONSOLE_TYPE, /**< a console_type_t value: what the menu is played on, asked by the setup wizard (setup_wizard.h); the same for every player */
    OPTION_WHATS_NEW_SEEN, /**< the newest version What's new has shown (500 = v0.5, see whats_new.h); the same for every player */
    OPTION_ATTRACT,     /**< an attract_wait_t value: how long the menu is left alone before the covers drift on their own (attract.h) */
    OPTION_ATTRACT_DIRECTION, /**< an attract_direction_t value */
    OPTION_SCREEN_DIM,  /**< a screen_dim_wait_t value: how long the menu is left alone before the screen dims (screen_dim.h) */
#ifdef RA_TEST
    OPTION_RA_TEST,     /**< hidden, for the RetroAchievements experiment: 1 copies Super Mario 64 (USA)'s memory to the cart while it runs (boot/ra_hook.h) */
#endif
    OPTION_TAB5,        /**< fifth to eighth places on the tab bar (OPTION_TAB1 ...) */
    OPTION_TAB6,
    OPTION_TAB7,
    OPTION_TAB8,
    OPTION_CLOCK_24H,   /**< 1: times as 14:35, 0: as 2:35 PM (games_ui_time()) */
    OPTION_MUSIC_BOOST, /**< 0-4: the music made louder by 0, 3, 6, 9 or 12 dB (see volume.h) */
    OPTION_WALLPAPER,   /**< a wallpaper_mode_t value: the theme's background, the selected cover or a chosen one (wallpaper.h) */
    OPTION_NIGHT_THEME, /**< 0 off, else a theme choice + 1: the theme from Night From until Day From (day_night.h) */
    OPTION_NIGHT_THEME_KEY, /**< which card theme the Night Theme is, by its folder name (like OPTION_THEME_KEY) */
    OPTION_NIGHT_FROM,  /**< the hour night starts, 0-23 (19) */
    OPTION_DAY_FROM,    /**< the hour day starts, 0-23 (7) */
    OPTION_OVERLAY,     /**< an overlay_choice_t value: snow, leaves... over the background (overlay.h) */
    OPTION_ACCENT_FOLLOW,   /**< 1: on the cover rows the accent takes the selected cover's color (accent_follow.h) */
    OPTION_COVER_SIZE,  /**< a cover_size_t value: the cover rows' covers smaller or larger (carousel.h) */
    OPTION_SIDE_COUNT,  /**< a side_count_t value: one or two covers each side of the middle one (carousel.h) */
    OPTION_MINIMAL,     /**< 1: the cover rows leave out the button hints and the position bar (games_ui.h) */
    OPTION_TAB_STYLE,   /**< a tab_style_t value: boxes, underline or names only (games_ui.h) */
    OPTION_CLOCK_STYLE, /**< a clock_style_t value: in a box, plain or hidden (games_ui.h) */
    OPTION_BADGE_NEW,   /**< the cover rows' title panel badges, 0 shown, 1 hidden (games_ui.h): New */
    OPTION_BADGE_PLAYERS,   /**< ...players */
    OPTION_BADGE_EXPANSION, /**< ...Expansion Pak (and its warning) */
    OPTION_BADGE_SAVE,  /**< ...Save found */
    OPTION_BADGE_HACK,  /**< ...Hack */
    OPTION_BADGE_STATUS,    /**< ...the player's status mark */
    OPTION_MUSIC_FROM,  /**< music and intro tune from: 0 the theme's, 1 the menu's own, 2+ a card theme (mix_match.h) */
    OPTION_MUSIC_FROM_KEY,  /**< which card theme, by its folder name (like OPTION_THEME_KEY) */
    OPTION_SOUNDS_FROM, /**< button sounds from, as OPTION_MUSIC_FROM */
    OPTION_SOUNDS_FROM_KEY,
    OPTION_FONT_FROM,   /**< the font from, as OPTION_MUSIC_FROM (after a restart) */
    OPTION_FONT_FROM_KEY,
    OPTION_THEME_SHUFFLE,   /**< a theme_shuffle_t value: a new theme at each start (theme_shuffle.h) */
    OPTION_BACKUP_VERSION,  /**< the menu version the settings were last backed up for, as a key (settings_backup.h); the same for every player */
    OPTION_TAB_BOXES,   /**< 0-10: how solid the tab and clock boxes are, 0 none, 10 solid (games_ui_box_alpha()) */
    OPTION_TITLE_BOX,   /**< 0-10: the title panel and the hint band, 9 the usual 85% */
    OPTION_VEE_BOX,     /**< 0-10: the assistant's words box, 10 solid (assistant.c) */
    OPTION_PLAYER_SHOWN,    /**< a player_shown_t value: the player's picture and name under the tabs (games_ui.h) */
    OPTION_FOLDER_HINT,     /**< 1: the player pressed A on "Other folders have games not shown here" (folder_hint.h); the same for every player */
    OPTION_GAME_INFO_LAYOUT,    /**< a game_info_layout_t value: Game info as Box or Hero (game_info_ui.h) */
    OPTION_COVER_LAYOUT,    /**< a cover_layout_t value: the cover tabs as a row or a grid (cover_grid.h) */
    OPTION_SIMPLE_MODE,     /**< 0 off, else the one tab Simple Mode shows (simple_mode.c) */
    OPTION_RETRO_ON_GAMES,  /**< emulator games on the Games tab too: a homebrew_on_games_t value (games_filter.h) */
    OPTION_ATTRACT_STYLE,   /**< an attract_style_t value: Attract Mode on the row of covers drifts, or shows one game at a time (attract.h) */
    OPTION_ASSISTANT_NOW,   /**< which saved assistant the assistant options above belong to, from 1 (0: not known; assistant_list.c) */
    OPTION_MENU_FONT,       /**< a menu_font_t value: the built-in typeface, Firple or Lexend (font_choice.h); the same for every player */
    OPTION_FOLDERS_LAYOUT,  /**< a folders_layout_t value: the Folders tab with a panel beside its list, or the plain list (folders_ui.h) */
    OPTION_WALLPAPER_MOVED, /**< 1: a background picture from before Wallpaper had its Picture choice was looked for (wallpaper.c) */
    OPTION_INFO_BACKDROP,   /**< a game_info_backdrop_t value: Game info over the game's blurred cover, or the theme's background (game_info_ui.h) */
    OPTION_SAVE_PANEL,      /**< 1: Overview shows what's in the game's save, for the games it knows (save_peek.h) */
    OPTION_TAB1_LAYOUT,     /**< first place on the tab bar: 0 Cover Layout as on Look > Style, else a cover_layout_t value + 1 (tabs_layout()) */
    OPTION_TAB2_LAYOUT,
    OPTION_TAB3_LAYOUT,
    OPTION_TAB4_LAYOUT,
    OPTION_TAB5_LAYOUT,
    OPTION_TAB6_LAYOUT,
    OPTION_TAB7_LAYOUT,
    OPTION_TAB8_LAYOUT,
    OPTION_COUNT
} option_t;

/** Current value of an option (its default if never set). */
int options_get (option_t option);

/** The value an option has until the player changes it. */
int options_default (option_t option);

/** Change an option and save it to the SD card. */
void options_set (option_t option, int value);

/** Change an option in memory only; options_flush() saves it later. */
void options_change (option_t option, int value);

/** Save changes made with options_change(), if there are any. */
void options_flush (void);

#endif /* MENU_OPTIONS_H__ */
