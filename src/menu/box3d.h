/**
 * @file box3d.h
 * @brief Draws a game's cover as a box with depth (3D Box).
 *
 * The box is a real little 3D box, turned a few degrees and seen slightly
 * from above, then flattened onto the screen with perspective: the front is
 * the cover, the top is the box art's top strip where there is one, and the
 * sides are the side pictures where there are any, otherwise plain color.
 * Only the faces turned toward the viewer are drawn, so the box can turn
 * either way. Nothing is stored: it is worked out each frame from the
 * pictures already loaded.
 */

#ifndef BOX3D_H__
#define BOX3D_H__

#include <libdragon.h>

#define BOX3D_OUTLINE_MAX   (32)

typedef struct {
    surface_t *front;   /**< the cover; NULL for a moment in a flip: then front_w x front_h gives its size */
    int front_w, front_h;
    surface_t *top;     /**< the top strip, or NULL for plain color */
    surface_t *left;    /**< the left side, or NULL for plain color */
    surface_t *right;   /**< the right side, or NULL for plain color */
    color_t side;       /**< the color of faces without a picture */
    int bright;         /**< 255 as it is, lower is darker (the fade-in) */
    int alpha;          /**< 255 (or 0) solid, lower lets the background show through */
    bool cartridge;     /**< a cartridge: its outline pushed back to its thickness, and its
                             front picture has see-through edges */
    surface_t *bottom;  /**< a cartridge's bottom with its circuit board, or NULL */
    const float (*outline)[2];  /**< a cartridge's own outline across its picture, (0, 0) top left to
                                     (1, 1), clockwise from the bottom left, the last stretch the bottom;
                                     NULL for the N64 cartridge's */
    int outline_points;
    bool back;          /**< the back of the box is showing: the side pictures change places (the top
                             and bottom labels stay as they are, reading the right way up) */
} box3d_art_t;

typedef struct {
    float yaw;          /**< turn in degrees: above 0 shows the left side, below 0 the right */
    float pitch;        /**< degrees seen from above: above 0 shows the top, below 0 the bottom */
    float amount;       /**< 0 the plain flat cover, 1 the full box; in between eases from one to the other */
    float fit_yaw;      /**< the angles the box's size is worked out at, so it keeps */
    float fit_pitch;    /**< one size while it turns (the resting angles) */
    float lift;         /**< pixels to move it down (negative: up); between pixels is fine */
    /* A shared space (the game-start animation, game_start.c): several
       things drawn at one size and perspective instead of each fitted into
       its own box. Left at 0, none of this is used. */
    bool world;         /**< place it in the shared space: the fields below, not the fitting */
    float width;        /**< its front's width in pixels (height and depth follow its pictures) */
    float camera;       /**< the camera's distance in pixels, the same for everything in the space */
    float cx, cy;       /**< where the space's middle shows on the screen */
    float shift_x, shift_y, shift_z;    /**< its middle in the space, before the turn and tip (y down, z back) */
    float open;         /**< a box's top flap: 0 shut, 1 open (swung up and back on its back edge) */
    int parts;          /**< BOX3D_PART_BACK or _FRONT: draw half, for something to go inside; 0 all */
} box3d_pose_t;

/** The parts behind whatever is inside the box (its top, or the opening and
 *  the flap), and the parts in front of it (front, sides, bottom). */
#define BOX3D_PART_BACK     (1)
#define BOX3D_PART_FRONT    (2)

/** Draw the box fitted inside x0, y0, w, h (keeping its shape, centered), at the given pose. */
void box3d_draw (const box3d_art_t *art, int x0, int y0, int w, int h, const box3d_pose_t *pose);

/** Where the front of the box last drawn showed on the screen: top-left, top-right, bottom-right, bottom-left (shrink_wrap.h).
    @return false if its front wasn't drawn (turned away, or no front picture), or it was a cartridge. */
bool box3d_front_corners (float out[4][2]);

/** Where a point of the shared space (pose->world) shows on the screen, at the pose's turn and tip. */
void box3d_project (const box3d_pose_t *pose, float x, float y, float z, float *sx, float *sy);

#endif /* BOX3D_H__ */
