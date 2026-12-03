/**
 * @file theme_parse.h
 * @brief Reads a theme.ini file into a theme.
 *
 * Kept apart from theme.c, which also draws the background, so the PC-side
 * tests (tests/) can build and check it without the console's libraries.
 */

#ifndef THEME_PARSE_H__
#define THEME_PARSE_H__

#include <stdbool.h>
#include "theme.h"

/**
 * Read `path` and apply each key it sets to `t`. Keys it leaves out, and
 * values that are not valid, leave `t` as it was (so fill in the defaults
 * first).
 * @return false if the file could not be opened.
 */
bool theme_parse_file (theme_t *t, const char *path);

/** An overlay's name as theme.ini spells it ("none", "snow", "leaves", "fireflies", "petals", "season"). */
const char *theme_overlay_name (int overlay);

/** The theme.ini name of an effect ("none", "aurora", "horizon", "starfield", "planet", "nebula"). */
const char *theme_effect_name (int effect);

/** A pattern motion's name as theme.ini spells it ("none", "left", ... "down-right"). */
const char *theme_motion_name (int motion);

/**
 * Write `t` to `path` as a theme.ini that theme_parse_file() reads back the
 * same (every key written, so nothing comes from Midnight's defaults).
 * Write to a temp file and swap it in with safe_file_replace().
 * @return false if the file could not be written.
 */
bool theme_write_file (const theme_t *t, const char *path);

#endif /* THEME_PARSE_H__ */
