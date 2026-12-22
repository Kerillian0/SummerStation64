/**
 * @file font_choice.h
 * @brief Which built-in font to load: the full one or the small Latin one,
 *        in the typeface the player picked (Menu Font).
 *
 * The full font covers Japanese file names but takes about 760 KB of RAM.
 * The small one has Latin characters only and takes about 64 KB, which
 * matters on a console without the Expansion Pak.
 */

#ifndef FONT_CHOICE_H__
#define FONT_CHOICE_H__

typedef enum {
    FONT_AUTO,      /**< small without the Expansion Pak, full with it */
    FONT_FULL,
    FONT_SMALL,
    FONT_COUNT
} font_choice_t;

/** Label for the Settings screen. */
const char *font_choice_name (int choice);

/** Path of the built-in font to load, following the player's choice. */
const char *font_choice_path (void);

/** Option `menu_font`: the built-in typeface (Console > TV & Video > Menu Font).
    New ones go last: the numbers are kept in options.ini. */
typedef enum {
    MENU_FONT_FIRPLE,   /**< Firple Bold, letters all one width (the default) */
    MENU_FONT_LEXEND,   /**< Lexend SS64 Bold (assets/fonts/make_lexend_ss64.py) */
    MENU_FONT_COUNT
} menu_font_t;

/** Label for the Settings screen. */
const char *menu_font_name (int value);

/** Path of one of the other sizes of the built-in typeface: "Title" (26 px),
    "Title20", "Small" (12 px), e.g. rom:/menu/fonts/Firple-Bold-Title.font64. */
const char *font_choice_sized_path (const char *size);

#endif /* FONT_CHOICE_H__ */
