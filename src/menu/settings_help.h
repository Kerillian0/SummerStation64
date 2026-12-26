/**
 * @file settings_help.h
 * @brief The help texts of Settings' rows, in memory only while Settings is open.
 *
 * They are written beside their rows in views/settings_menu.c; the build
 * copies them into rom:/settings_help.bin (assets/data/make_settings_help.py)
 * and leaves them out of the program, which is always in memory (about 27 KB:
 * room the Jumper Pak needs). No console code besides debugf, so it is tested
 * on the PC (tests/settings_help_test.c).
 */

#ifndef SETTINGS_HELP_H__
#define SETTINGS_HELP_H__

/** The help of the row with this name, "" if there is none. Reads the file the first time. */
const char *settings_help (const char *row_name);

/** Settings is left: give the memory back. */
void settings_help_forget (void);

#endif /* SETTINGS_HELP_H__ */
