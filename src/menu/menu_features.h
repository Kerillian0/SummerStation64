/**
 * @file menu_features.h
 * @brief Optional menu features, Expansion Pak detection and toggles.
 *
 * Each feature is decided in layers, the most specific one winning:
 *   1. built-in default
 *   2. the theme's [features] section (theme.ini)
 *   3. the user's own setting (Settings screen, saved to features.ini)
 * Features that need the Expansion Pak are always off without one.
 */

#ifndef MENU_FEATURES_H__
#define MENU_FEATURES_H__

#include <stdbool.h>

typedef enum {
    FEATURE_QUICK_LAUNCH,
    FEATURE_BOOT_ANIMATION,
    FEATURE_CAROUSEL_ANIMATION,
    FEATURE_RUMBLE,
    FEATURE_MUSIC,
    FEATURE_CLOCK,
    FEATURE_ATTRACT_MODE,
    FEATURE_PREBUILT_BACKGROUND,
    FEATURE_SIDE_COVERS,
    FEATURE_UPDOWN_SCROLL,
    FEATURE_HOLD_LAUNCH,
    FEATURE_COVER_ART,
    FEATURE_SEE_THROUGH_COVERS,
    FEATURE_REMEMBER_SELECTION,
    FEATURE_HIDE_EXTENSIONS,
    FEATURE_TIDY_TITLES,
    FEATURE_HIDE_TAGS,
    FEATURE_REMEMBER_SETTINGS,
    FEATURE_PLAY_STATS,
    FEATURE_MEMORY_BADGE,
    FEATURE_BUTTON_ICONS,
    FEATURE_FAVORITE_HEART,
    FEATURE_ROUNDED_CORNERS,
    FEATURE_SAVE_BACKUPS,
    FEATURE_SCREENSHOTS,
    FEATURE_ANGLED_COVERS,
    FEATURE_DUMP_MARKS,
    FEATURE_DESC_SCROLL,
    FEATURE_BOX_3D,
    FEATURE_SIDE_BOXES,
    FEATURE_CONTROLLER_MARKS,
    FEATURE_FILL_BOX_EDGES,
    FEATURE_ADVANCED_OPTIONS,   /**< Game info's Options also offers CIC, save and TV type, the Datel editor, Clear RDRAM */
    FEATURE_NAME_SCROLL,        /**< a name too long for the cover rows' title panel slides to its end and back */
    FEATURE_TRIM_EDGES,         /**< box art read from the card loses the black frame some scans carry */
    FEATURE_REVIEW_SCORES,      /**< review scores from the player's file: on the title panel and Game info, and Sort By's Review Score */
    FEATURE_NEVER_PLAYED_STEP,  /**< C-up / C-down on the Games tab also offer Never Played */
    FEATURE_GAME_STATUS,        /**< status marks (game_status.h): badge, Options rows, filter steps, collections, Sort By Status */
    FEATURE_COLLECTION_PROGRESS,/**< a collection card says how many of its games are beaten, with a bar, and Complete when all are */
    FEATURE_SHRINK_WRAP,        /**< new games never started show their cover in shrink wrap (shrink_wrap.h) */
    FEATURE_COUNT
} feature_t;

#define FEATURE_UNSET   (-1)

/** Key used for this feature in theme.ini / settings, e.g. "quick_launch". */
const char *feature_key (feature_t feature);

/** Look up a feature by its key. Returns FEATURE_COUNT if unknown. */
feature_t feature_from_key (const char *key);

/** True if an Expansion Pak (8MB) is installed. */
bool features_expansion_pak (void);

/** True if this console can use the feature at all. */
bool features_available (feature_t feature);

/** True if the feature is currently turned on. */
bool features_enabled (feature_t feature);

/** What the feature would be without the user's own choice (built-in + theme). */
bool features_profile_default (feature_t feature);

/** The user's own choice: FEATURE_UNSET (follow the theme), 0 or 1. */
int features_user_get (feature_t feature);

/** Store the user's choice and save it to the SD card. */
void features_user_set (feature_t feature, int value);

/** Store the user's choice in memory only; features_user_flush() saves it later. */
void features_user_change (feature_t feature, int value);

/** Save choices made with features_user_change(), if there are any. */
void features_user_flush (void);

#endif /* MENU_FEATURES_H__ */
