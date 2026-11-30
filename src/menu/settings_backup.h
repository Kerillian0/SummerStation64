/**
 * @file settings_backup.h
 * @brief Settings backup: everything the menu keeps about you, copied to a
 *        dated folder on the SD card and put back from there.
 *
 * A backup holds the small files the menu writes in menu/ and in each
 * player's menu/profiles/<folder>/: every .ini, .txt and .bin (settings,
 * tabs, collections, marks, hidden games, play counts, Recent and
 * Favorites, the wallpaper, Menu Name...), but not the logs, the missing-art
 * report, screenshots, clips, art, themes or game saves. Each goes in its own
 * folder, menu/backups/<number> <date> <time>[ why]/, and only the last 5
 * are kept.
 *
 * Console > Tools > Back Up Settings makes one by hand. The menu also makes
 * one by itself the first time a new menu version starts, before anything
 * else is saved. Restore Backup... lists them; picking one first backs up
 * what is there now ("before restore"), then copies the backup's files back
 * and stops every further save until RESET, so nothing in memory writes the
 * old values over the restored ones.
 */

#ifndef SETTINGS_BACKUP_H__
#define SETTINGS_BACKUP_H__

#include <stdbool.h>

#include "menu_state.h"

/** At start-up (menu.c), before anything is saved: back up once when this menu version is new. */
void settings_backup_on_update (void);

/** Settings' Back Up Settings row: make a backup now. */
void settings_backup_now (menu_t *menu);

/** Settings' row text: the newest backup's date, or "None yet". */
const char *settings_backup_newest (menu_t *menu);

/** Settings' Restore Backup... row: open the list of backups. */
void settings_backup_restore_open (menu_t *menu);

/** True while the list, its question or the "press RESET" note is showing: Settings hands its buttons to settings_backup_restore_process(). */
bool settings_backup_restore_active (void);

/** Read this frame's buttons. */
void settings_backup_restore_process (menu_t *menu);

/** Draw the list or its notes, over Settings. */
void settings_backup_restore_draw (void);

#endif /* SETTINGS_BACKUP_H__ */
