/**
 * @file day_night.h
 * @brief A second theme for the night: Look > Theme > Night Theme... > Night Theme, with
 *        Night From and Day From hours (7 PM and 7 AM at first).
 *
 * The Theme row stays the day theme. From Night From until Day From the
 * Night Theme is the theme in use (card_themes.h asks here), with its
 * colours, background, sounds, music and font. The clock is looked at every
 * 10 seconds; the change is made on the cover rows or Folders, never in the
 * middle of Settings or a game's info. Without a set clock it stays day.
 */

#ifndef DAY_NIGHT_H__
#define DAY_NIGHT_H__

#include <stdbool.h>
#include "menu_state.h"

/** True while the Night Theme is the one in use. */
bool day_night_is_night (void);

/** Each frame (menu.c): switches between the two themes when the hour says so. */
void day_night_poll (menu_t *menu);

/** Settings changed a night row: look again now. */
void day_night_changed (menu_t *menu);

/** Names for Settings: the Night Theme row ("Off", then the themes) and the hour rows ("7 PM" or "19:00"). */
const char *day_night_theme_name (int value);
const char *day_night_hour_name (int value);

#endif /* DAY_NIGHT_H__ */
