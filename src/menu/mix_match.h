/**
 * @file mix_match.h
 * @brief Mix and match: music, sounds and the font from a theme other than
 *        the one in use.
 *
 * Look > Theme > Mix and Match... has three rows, each Theme's (whatever the
 * theme in use brings, as before), Menu's Own (the menu's built-in files,
 * whatever the theme) or a card theme in menu/themes that has such files:
 *   Music From   music.wav64 and the power-on tune intro.wav64
 *   Sounds From  the button sounds (move, select, back, setting, error, tab)
 *   Font From    font.font64 (after a restart, like any font)
 * A card theme is remembered by its folder name (a key beside each option),
 * so adding or removing themes on the PC doesn't swap it for another. If its
 * folder is gone, the row works as Theme's. theme_pack.c asks here first.
 */

#ifndef MIX_MATCH_H__
#define MIX_MATCH_H__

#include <stdbool.h>

#include "card_themes.h"

typedef enum {
    MIX_MUSIC,
    MIX_SOUNDS,
    MIX_FONT,
    MIX_KIND_COUNT
} mix_kind_t;

#define MIX_THEMES          (0)     /**< option value: the theme in use's own */
#define MIX_OWN             (1)     /**< option value: the menu's built-in files */
#define MIX_CARD            (2)     /**< option value of the first card theme (+ its place in the list) */
#define MIX_CHOICE_COUNT    (MIX_CARD + CARD_THEMES_MAX)

/** True if this kind is set to something other than Theme's; `folder` (may be NULL) gets the folder to use, NULL for the menu's own. */
bool mix_match_fixed (mix_kind_t kind, const char **folder);

/** Which kind a theme file belongs to (music.wav64 and intro.wav64 music, font.font64 the font, the rest sounds). */
mix_kind_t mix_match_kind_of (const char *file_name);

/** Names for Settings; "" for a card theme without such files (the list skips it). */
const char *mix_match_music_name (int value);
const char *mix_match_sounds_name (int value);
const char *mix_match_font_name (int value);

/** Note which card theme a row now points at (call after its option changes). */
void mix_match_note (mix_kind_t kind);

#endif /* MIX_MATCH_H__ */
