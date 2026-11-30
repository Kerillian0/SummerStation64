/**
 * @file card_themes.h
 * @brief Themes kept on the SD card, one folder each.
 *
 * sd:/menu/themes/<name>/theme.ini (or theme.txt) is a theme; the folder's
 * name is what the player sees. Up to 32 are listed, A-Z, after the
 * built-in themes in Settings > Display > Theme. Later a theme's folder can
 * also hold its font and sounds. The old single sd:/menu/theme/theme.ini
 * is still the "From SD Card" choice.
 *
 * A card theme is option `theme` = THEME_CHOICE_CARD + its place in the
 * list, and option `theme_key` remembers its folder name (hashed), so a
 * theme added or removed on the PC doesn't swap the one in use for another.
 */

#ifndef CARD_THEMES_H__
#define CARD_THEMES_H__

#include <stdbool.h>

#include "builtin_themes.h"

#define CARD_THEMES_DIR     "sd:/menu/themes"
#define CARD_THEMES_MAX     (32)
#define THEME_CHOICE_CARD   (BUILTIN_THEME_COUNT)                       /**< the first card theme's option value */
#define THEME_CHOICE_COUNT  (BUILTIN_THEME_COUNT + CARD_THEMES_MAX)     /**< values for the Settings list */

/** Read the themes folder again (when Settings opens, so new folders show). */
void card_themes_rescan (void);

/** The name of a choice for Settings: a built-in theme, a card theme's folder, or "" if none. */
const char *card_themes_choice_name (int choice);

/** The theme in use as a Settings choice: the Theme row's, or the Night Theme's at night (day_night.h). */
int card_themes_in_use_choice (void);

/** A collection's theme in use from now on (a Settings choice), before the Night Theme and the Theme row; -1 ends it. Apply with theme_reload(). */
void card_themes_override (int choice);

/** The Settings choice of the card theme in this folder, or -1. */
int card_themes_choice_of_name (const char *name);

/** Note which card theme the Night Theme is (call after option `night_theme` changes). */
void card_themes_note_night (void);

/** Note which card theme was chosen (call after option `theme` changes). */
void card_themes_note_choice (void);

/** The folder of the card theme in use (sd:/menu/themes/<name>), or NULL if the choice is not a card theme or its folder is gone. */
const char *card_themes_folder (void);

/** The theme file of the card theme in use, or NULL if the choice is not a card theme or its folder is gone. */
const char *card_themes_path (void);

/** The folder name of the card theme in use, or NULL if the choice is not a card theme. */
const char *card_themes_name_in_use (void);

/** The theme file of any choice's card theme (not only the one in use), or NULL. The text is overwritten by the next call. */
const char *card_themes_path_of (int choice);

/** The folder of any choice's card theme (not only the one in use), or NULL. The text is overwritten by the next call. */
const char *card_themes_folder_of (int choice);

/** A key for any choice's card theme that stays with its folder name when the list moves (0: not a card theme). */
int card_themes_key_of (int choice);

/** The Settings choice of the card theme with this key, or -1 if its folder is gone. */
int card_themes_choice_of_key (int key);

/** Goes up each time the folder is read again, so lists made from it know to start over. */
int card_themes_generation (void);

/** True if a theme folder of this name holds a theme file (any case). */
bool card_themes_exists (const char *name);

/** Read the folder again and choose the theme of this name; false if it isn't there. Apply it with theme_reload(). */
bool card_themes_choose (const char *name);

#endif /* CARD_THEMES_H__ */
