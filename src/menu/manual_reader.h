/**
 * @file manual_reader.h
 * @brief Reads a game's manual on the screen: Game info's Manual tab, and
 *        the reader A opens from it.
 *
 * The manual opens as a booklet, two pages side by side, and turns over
 * page by page (L and R, or ◀▶). A goes into a page: the screen's width,
 * then 1.5 and 2 times that, the stick or the D-Pad moving over it; L and R
 * go on to the next page there too. B steps back out, and held on the booklet
 * closes the manual. Drawn in place of
 * Game info (views/load_rom.c), which keeps its state underneath.
 *
 * Manuals are files on the card, sd:/menu/manuals/NSME.pak (manual_file.h),
 * made from a player's own scans; a game without one has no Manual tab.
 * Without the Expansion Pak fewer pages are kept ready: a page turn may
 * change at once instead of turning over.
 */

#ifndef MANUAL_READER_H__
#define MANUAL_READER_H__

#include <stdbool.h>
#include "menu_state.h"

/** A game's page opens: @return whether the card has a manual for it. */
bool manual_reader_open (const char *game_code);

/** Leaving the page, or starting its game: everything given back. */
void manual_reader_close (void);

/** Show the reader, on the page last read. */
void manual_reader_start (void);
bool manual_reader_showing (void);

/** While it shows: the buttons, and the whole screen (between attach and detach). */
void manual_reader_process (menu_t *menu);
void manual_reader_draw (void);

/** L (-1) or R (1), pressed or held long enough to go again: turns a page here and in manual_crop.c. */
int manual_reader_turn_button (void);

/** The Manual tab, in the box (x0, y0, x1, y1): the manual's cover and what it holds. */
void manual_reader_tab_draw (int x0, int y0, int x1, int y1);

/** Once a frame, after it is drawn: read and copy pages. `tab`: the Manual tab is the one shown. */
void manual_reader_poll (bool tab);

#endif /* MANUAL_READER_H__ */
