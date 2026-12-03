/**
 * @file bg_effect.h
 * @brief A theme's background effect, drawn over its background and under
 *        the overlay and everything else.
 *
 * theme.ini [background] `effect`:
 *   none     nothing (the usual)
 *   aurora   a slow wavy curtain of green, teal and violet light across the
 *            top, brightest at its lower edge, its rays fading upward; 80
 *            small shaded triangles, part see-through (about a fifth of the
 *            screen: 2-3 ms of the chip)
 *   horizon  a synthwave horizon: a banded sun (yellow to magenta) rising from
 *            behind the covers, a dark ground below with a grid in the
 *            theme's accent color scrolling toward you; with `palms = 1`,
 *            palm silhouettes either side (palm.png)
 *   starfield  stars streaming toward you out of the middle of the screen,
 *            each a short streak that brightens and lengthens as it nears
 *            (64 stars, 128 small shaded triangles)
 *   planet   a ringed planet in Saturn's colours rising from the lower left,
 *            lit from the upper left, its cloud bands gently wavy, its ring
 *            passing behind and in front of it; a sprinkle of twinkling
 *            stars (about 370 shaded triangles recorded once, 36 KB, and
 *            replayed; the body solid, the ring see-through)
 *   nebula   soft purple, blue and pink clouds of light added to a plain,
 *            gradient or sky background, painted into its small stored
 *            picture (theme.c, bg_effect_nebula_light()), so free for the
 *            chip; drifting a screen width in 10 minutes on plain and top-
 *            to-bottom backgrounds without a pattern, with the clouds on a
 *            sky; with the planet's twinkling stars. With color breathing
 *            its colors turn with the background's. It shows wherever the
 *            background does.
 * and theme.ini [background] `vignette` (0-10): darker corners, each a
 * quarter-circle fan 170 px across, dark at the corner and clear at its edge
 * (about a quarter of the screen drawn see-through: up to 3 ms of the chip),
 * over the background and the effect.
 * Drawn where the overlay is (the cover rows and Folders, overlay_here()),
 * not over a cover wallpaper. Animated by the clock.
 */

#ifndef BG_EFFECT_H__
#define BG_EFFECT_H__

/** Draw the theme's effect over the background just drawn, at `bright` (0-255). theme.c calls it. */
void bg_effect_draw (int bright);

/** The nebula's light at u, v (0-1 across and down the screen; u repeats every 1), 0-1 each, to add to the background. */
void bg_effect_nebula_light (float u, float v, float light[3]);

#endif /* BG_EFFECT_H__ */
