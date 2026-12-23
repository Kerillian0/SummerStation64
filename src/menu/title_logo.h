/**
 * @file title_logo.h
 * @brief The selected game's title logo, read while the player rests on its
 *        cover, so Game info can show it from its first frame.
 *
 * Reading a logo takes a few card searches and 10-30 ms. Done as Game info
 * opens it was a hitch; done just after, the logo came in late. So while the
 * selection rests and the covers are all in, the logo is found and then read,
 * a step a frame. Expansion Pak only; one logo at a time, let go
 * when the selection moves. Game info still reads it itself (views/load_rom.c)
 * when A is pressed before it is ready.
 */

#ifndef TITLE_LOGO_H__
#define TITLE_LOGO_H__

#include <stdbool.h>
#include <stddef.h>
#include <libdragon.h>

#include "menu_state.h"

#define TITLE_LOGO_MAX_BYTES    (128 * 1024)    /* fetch_logos.py makes them at most 288 x 78, about 88 KB unpacked */

/**
 * Where a game's logo would be: letters 4, the region's own folder; 3, the one
 * for every region.
 * @return false for homebrew without a proper code: no folder to look in
 */
bool title_logo_path (menu_t *menu, const char *code, int letters, char *path, size_t size);

/** One small step, for the game selected on a cover screen. Call once a frame
    after the drawing, once the selection has rested and nothing else is loading. */
void title_logo_poll (menu_t *menu, int index);

/** Let go of it: the selection moved, or the covers were left. */
void title_logo_drop (void);

/** Game info opens on the game with this code: its logo, now the caller's to
    sprite_free(), or NULL if it isn't ready. Lets go of any other. */
sprite_t *title_logo_take (const char *code);

#endif /* TITLE_LOGO_H__ */
