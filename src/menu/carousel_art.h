/**
 * @file carousel_art.h
 * @brief Box art for the covers in the carousel.
 *
 * A small cache holds the art for the selected cover and, when the
 * previous/next covers are shown, for up to two covers either side. Moving
 * one step reuses what is already loaded, so only one new picture has to be
 * decoded. Pictures are decoded one at a time, a moment after the selection
 * stops moving, so scrolling stays smooth.
 *
 * Memory: the selected cover's art is always loaded. Art for the side covers
 * is only loaded while enough memory is free, so on a 4MB console with a
 * custom background picture they fall back to placeholders.
 *
 * The selected box can be flipped over to show its back. The front is let go
 * before the back is loaded, so flipping costs no extra memory.
 */

#ifndef CAROUSEL_ART_H__
#define CAROUSEL_ART_H__

#include <stdbool.h>

#include "box3d.h"
#include "menu_state.h"

/**
 * Call once per frame while the carousel is shown.
 * @param side_covers True if the previous/next covers are shown.
 */
void carousel_art_update (menu_t *menu, bool side_covers);

/**
 * Draw the art of list entry `index` scaled to fit inside the given cover area.
 * @param alpha 255 for solid, lower to let the background show through.
 * @param center True for the selected cover (it can be mid-flip).
 * @return False if there is no art (yet), so the caller draws its placeholder.
 */
/**
 * The ring color for list entry `index`, taken from its cover (see
 * art_tint.h), once its art has arrived.
 * @return false if there is none (yet): use the accent color.
 */
bool carousel_art_tint (menu_t *menu, int index, color_t *out);

/** The same, telling "no color in this cover" from "its art is still on the way". */
typedef enum {
    ART_TINT_PENDING,   /**< the art has not arrived yet: the color is not known */
    ART_TINT_NONE,      /**< no art, or no strong color in it: use the accent color */
    ART_TINT_KNOWN,     /**< `out` holds the color */
} art_tint_state_t;
art_tint_state_t carousel_art_tint_state (menu_t *menu, int index, color_t *out);

/**
 * Entry `index`'s cover picture as it is loaded (16-bit, or 256 colours with
 * baked_art_palette()), for the wallpaper; `key` tells covers apart.
 * PENDING while its art is on the way, or while the selected box is turned
 * over unless `any_side` (then the side showing).
 */
art_tint_state_t carousel_art_picture (menu_t *menu, int index, bool any_side, surface_t **image, uint32_t *key);

/**
 * The shape of entry `index`'s art (width divided by height), once it has
 * arrived: Japanese boxes are tall, US and European ones wide. The cover is
 * drawn in that shape, so there are no bars at its sides.
 * @return false if there is no art (yet): use the usual shape.
 */
bool carousel_art_aspect (menu_t *menu, int index, float *aspect);

/**
 * How bright the art is drawn from now on: 255 as it is, lower is darker.
 * For the fade-in, which darkens covers this way instead of laying
 * see-through black over them. Set it back to 255 afterwards.
 */
void carousel_art_brightness (int bright);

bool carousel_art_draw (menu_t *menu, int index, int x0, int y0, int w, int h, int alpha, bool center);

/**
 * Draw a side cover's art turned away from the viewer (Angled Side Covers):
 * the box x0..x0+w, with its left edge `left` times the full height h and
 * its right edge `right` times it (1 = full height), centered on the box's
 * middle line. @return false if there is no art (yet).
 */
bool carousel_art_draw_angled (menu_t *menu, int index, int x0, int y0, int w, int h, float left, float right, int alpha);

/**
 * Draw the selected cover as a box with depth (3D Box), fitted inside the
 * given area: it opens out from a flat cover over a quarter of a second
 * once it has come to rest, with the top and sides from the box art when
 * they have arrived, plain color until then.
 * @return false if there is no art (yet), or the box is turning over: draw
 *         the flat cover instead.
 */
bool carousel_art_draw_box (menu_t *menu, int index, int x0, int y0, int w, int h);

/** The selected box part see-through from now on (255: solid), for a clip coming into view behind it (showcase.c). Set it back after. */
void carousel_art_box_alpha (int alpha);

/**
 * Draw a cover that is not the selected one at rest as a box (3D Side
 * Covers), fitted inside the given area and turned `yaw` degrees (above 0
 * shows its left side). `alpha` below 255 lets the background show through.
 * @return false if there is no art (yet), or 3D Side Covers is off.
 */
bool carousel_art_draw_side_box (menu_t *menu, int index, int x0, int y0, int w, int h, float yaw, int alpha);

/** What the covers show (option `cover_style`). */
typedef enum {
    COVER_STYLE_BOXES,      /**< the box art (the default) */
    COVER_STYLE_CARTRIDGES, /**< the cartridge, where the pack has one; a box otherwise */
    COVER_STYLE_COUNT
} cover_style_t;

/** Name of a cover_style_t choice, for Settings. */
const char *carousel_art_style_name (int choice);

/** True if list entry `index` is showing a cartridge, whose picture has see-through edges. */
bool carousel_art_cutout (menu_t *menu, int index);

/** Entry `index`'s art shows at full brightness from now on, without fading in (Showy). */
void carousel_art_arrived (menu_t *menu, int index);

/** The selected box's resting turn, in degrees (3D Box). */
#define CAROUSEL_BOX_YAW        (24.0f)

/**
 * Turn the selected box over (front <-> back). Does nothing if no art is showing.
 * @return True if a flip started.
 */
bool carousel_art_flip (void);

/**
 * How wide the selected cover should be drawn right now: 1 normally,
 * shrinking to 0 and growing back while the box turns over.
 */
float carousel_art_flip_width (void);

/** Turn the selected cover `degrees` round its upright (0 at rest; -90 edge-on), until set back to 0: the welcome back. */
void carousel_art_turn (float degrees);

/** The selected cover opens out from flat into its 3D box again, as when it first arrives (a flat cover has just landed on it: the versions column folding back). */
void carousel_art_open_out (void);

/** Every cover on show has its art loaded and unpacked, or is known to have none (the deal waits for it). */
bool carousel_art_quiet (void);

/** Load the selected cover now, without waiting for the selection to rest: before the first
    frame back from Game info, so its cover can fly on without a gap. A cover from the pack is
    ready on return (about 12 ms); one from the card has only started. */
void carousel_art_load_now (menu_t *menu);

/** The log: which wanted cover keeps carousel_art_quiet() false, and why (for the cover deal's wait). */
void carousel_art_log_waiting (void);

/** The code a cover's pictures (and clip) go by, if the game list knows it already: no card read. */
bool carousel_art_code (menu_t *menu, int index, char code[5]);

/**
 * Fill Box Edges (feature `fill_box_edges`): a box missing its top or a side
 * borrows an edge picture it has (box3d.c turns it to fit). Most covers come
 * with a top label only, so their sides show it too. Nothing for a cartridge.
 */
void carousel_art_fill_edges (box3d_art_t *art);

/**
 * 3D Box with a clip (cover_clip.h): the selected box, its front showing the
 * clip's current picture, the cover over it at `cover_left` (1 to 0) as it
 * fades. False for a cartridge or a box turned over (the flat clip then).
 */
bool carousel_art_draw_box_clip (menu_t *menu, int index, int x0, int y0, int w, int h, float cover_left);

/** Free the picture a clip on the box is drawn into (the clip stopped). */
void carousel_art_clip_free (void);

/** Free all art, e.g. when leaving the browser. */
void carousel_art_reset (void);

/**
 * Leaving the covers for another screen (menu->next_mode). For Game info, with
 * the Expansion Pak and memory to spare, the loaded covers stay, so the way
 * back has nothing to load; otherwise all are freed. A kept cover is used
 * again only for the same game in the same place. Call carousel_art_reset()
 * when the list is read again or a game's pictures change meanwhile.
 */
void carousel_art_leave (menu_t *menu);

#endif /* CAROUSEL_ART_H__ */
