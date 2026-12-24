/**
 * @file folder_peek.h
 * @brief What the highlighted line on the Folders tab is: how many games a
 *        folder holds and a few of their covers, or a game's own cover.
 *
 * Nothing is read until the highlight has rested for a moment. Then the
 * folder is read a few files at a time between frames, and its covers come
 * one a frame: the games played last first. Moving on drops it all.
 */

#ifndef FOLDER_PEEK_H__
#define FOLDER_PEEK_H__

#include "menu_state.h"
#include "ui_components.h"

#define FOLDER_PEEK_COVERS  (6)

typedef struct {
    bool counted;       /**< a folder: read to its end, the counts below are right */
    int games, folders, files;
    bool settled;       /**< every cover there will be is here */
    int covers;
    component_boxart_t *cover[FOLDER_PEEK_COVERS];  /**< one may still be loading (no `image` yet) */
} folder_peek_t;

/** What is known about the highlighted line so far, NULL before it has rested. */
const folder_peek_t *folder_peek_get (menu_t *menu);

/** Call after each frame of the Folders tab was handed to the graphics chip: does the next small step. */
void folder_peek_update (menu_t *menu);

/** Drop everything (leaving the Folders tab, or for another screen). */
void folder_peek_reset (void);

#endif /* FOLDER_PEEK_H__ */
