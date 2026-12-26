#include <errno.h>
#include <math.h>
#include <miniz.h>
#include <miniz_zip.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "../memory_log.h"
#include "../assistant.h"
#include "../attract.h"
#include "../assistant_ask.h"
#include "../cover_clip.h"
#include "../cover_pick.h"
#include "../cover_deal.h"
#include "../debug_stats.h"
#include "../cart_load.h"
#include "../fonts.h"
#include "../ui_components/constants.h"
#include "../zip_entry_count.h"
#include "utils/fs.h"
#include "views.h"
#include "../sound.h"
#include "../theme.h"
#include "../controls.h"
#include "../play_stats.h"
#include "../carousel_art.h"
#include "../safe_mode.h"
#include "../folder_memory.h"
#include "../animations.h"
#include "../art_tint.h"
#include "../games_folders.h"
#include "../folder_hint.h"
#include "../games_filter.h"
#include "../game_index.h"
#include "../game_data.h"
#include "../region_pick.h"
#include "../hidden_games.h"
#include "../game_marks.h"
#include "../rom_hacks.h"
#include "../letter_wheel.h"
#include "../collections_ui.h"
#include "../collections.h"
#include "../collection_edit.h"
#include "../dd_pair.h"
#include "../favorite_toggle.h"
#include "../file_rename.h"
#include "../retro.h"
#include "../game_learn.h"
#include "../sort_order.h"
#include "../menu_options.h"
#include "../display_name.h"
#include "../games_ui.h"
#include "../box_motion.h"
#include "../wallpaper.h"
#include "../overlay.h"
#include "../collection_theme.h"
#include "../avatar_crop.h"
#include "../accent_follow.h"
#include "../cover_list.h"
#include "../cover_grid.h"
#include "../simple_mode.h"
#include "../simple_pick.h"
#include "../showcase.h"
#include "../cover_grid_move.h"
#include "../cover_shelf.h"
#include "../carousel.h"
#include "../tabs.h"
#include "../memory_note.h"
#include "../folder_peek.h"
#include "../folders_ui.h"
#include "../intro.h"
#include "../versions_screen.h"
#include "../game_status.h"
#include "../ui_components/constants.h"

static const char *archive_extensions[] = { "zip", NULL };
static const char *cheat_extensions[] = {"cht", "cheats", "datel", "gameshark", NULL};
static const char *disk_extensions[] = { "ndd", NULL };
static const char *emulator_extensions[] = { "nes", "sfc", "smc", "gb", "gbc", "sms", "gg", "sg", "chf", "rzx", "mx1", "mx2", "emu", NULL };
static const char *image_extensions[] = { "png", "jpg", "jpeg", NULL };
static const char *music_extensions[] = { "mp3", NULL };
static const char *n64_rom_extensions[] = { "z64", "n64", "v64", "rom", NULL };
static const char *patch_extensions[] = { "bps", "ips", "aps", "ups", "xdelta", NULL };
static const char *save_extensions[] = { "sav", "eep", "sra", "srm", "fla", NULL };
static const char *text_extensions[] = { "txt", "ini", "yml", "yaml", NULL };
static const char *rom_meta_extensions[] = { "meta", "metadata", NULL };

#define ARCHIVE_MAX_ENTRIES_JUMPER_PAK 512
// Fixed cap keeps memory use predictable on 4MB systems when scanning huge folders.
#define DIRECTORY_MAX_ENTRIES_JUMPER_PAK 1024

// The browser screen is three tabs: Games (the games of the start folder, as
// covers), Homebrew (the same list, homebrew only) and Folders (everything,
// as a plain list). Each has its own place.
static bool folders_tab = false;
static bool homebrew_tab = false;           // the Games list on its homebrew shelf (games_filter_shelf)
static bool retro_tab = false;              // ... or on its Retro shelf: emulator games (retro.h)
static bool collections_tab = false;        // the Collections tab: its row of cards (collections_ui.h), or one collection on the Games list
static int collection_open = -1;            // ... the collection shown, by its number, or -1 while the cards show
static bool hacks_tab = false;              // the Games list on its Hacks shelf
static games_tab_t pinned_tab = GAMES_TAB_COUNT;    // a collection's own tab (tabs.h), showing collection_open; GAMES_TAB_COUNT for none
static bool pinned_folder = false;          // ... or a folder tab: the Games list showing one folder (games_filter_folder)
static path_t *folders_directory = NULL;    // where the Folders tab was left
static char left_on[14][256];   // the entry the Games [0], Folders [1], Homebrew [2], Collections [3], Retro [4], Hacks [5] and collection tabs [6-13] were left on, to go back to it (while the console is on)

static int tab_slot (void) {
    if (!folders_tab && pinned_tab != GAMES_TAB_COUNT) {
        return 6 + (pinned_tab - GAMES_TAB_PINNED1);
    }
    return folders_tab ? 1 : (homebrew_tab ? 2 : (collections_tab ? 3 : (retro_tab ? 4 : (hacks_tab ? 5 : 0))));
}

// The tab showing now.
static games_tab_t here_tab (void) {
    if (folders_tab) {
        return GAMES_TAB_FOLDERS;
    }
    if (pinned_tab != GAMES_TAB_COUNT) {
        return pinned_tab;
    }
    return homebrew_tab ? GAMES_TAB_HOMEBREW : (collections_tab ? GAMES_TAB_COLLECTIONS
         : (retro_tab ? GAMES_TAB_RETRO : (hacks_tab ? GAMES_TAB_HACKS : GAMES_TAB_GAMES)));
}

// The Collections tab's row of cards is showing (no collection open).
static bool cards_showing (void) {
    return collections_tab && collection_open < 0 && !folders_tab;
}

static bool archive_entry_limit_exceeded = false;
static bool archive_entry_precheck_failed = false;
static bool directory_entry_limit_exceeded = false;

// Without the Expansion Pak the Games list (every Games folder in one list)
// is not refused past the stock 1,024 files: the first 1,024 are always
// read (stopping only if memory is all but gone), and past them it carries
// on while 512 KB stays free. Either way it stops and keeps what it has
// (the start folder comes first), instead of failing with "too large for
// Jumper Pak". A fixed floor for every game was wrong: with a stored
// background (Grape) a Jumper Pak has under 300 KB free before a single
// game is read, and the list came up empty (2026-11-26).
// The floor was 128 KB until 2026-12-25: a console short of memory for
// another reason then showed no games at all. A game takes about 100 bytes.
#define GAMES_LIST_SAFE_FREE    (48 * 1024)     // below this, stop: nothing else could be loaded
#define GAMES_LIST_EXTRA_FREE   (512 * 1024)    // past the stock 1,024: only while this much stays free
static bool games_list_cut = false;     // this reading of the Games list was stopped for memory

static bool games_list_memory_short (int entries) {
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    int free_bytes = heap.total - heap.used;
    return free_bytes < ((entries < DIRECTORY_MAX_ENTRIES_JUMPER_PAK) ? GAMES_LIST_SAFE_FREE : GAMES_LIST_EXTRA_FREE);
}

static const char *hidden_root_paths[] = {
    "/menu.bin",
    "/menu",
    "/N64FlashcartMenu.n64",
    "/ED64",
    "/ED64P",
    "/sc64menu.n64",
    // Windows garbage
    "/System Volume Information",
    // macOS garbage
    "/.fseventsd",
    "/.Spotlight-V100",
    "/.Trashes",
    "/.VolumeIcon.icns",
    "/.metadata_never_index",
    NULL,
};

struct substr { const char *str; size_t len; };
#define substr(str) ((struct substr){ str, sizeof(str) - 1 })

static const struct substr hidden_basenames[] = {
    substr("desktop.ini"), // Windows Explorer settings
    substr("Thumbs.db"),   // Windows Explorer thumbnails
    substr(".DS_Store"),   // macOS Finder settings
};
#define HIDDEN_BASENAMES_COUNT (sizeof(hidden_basenames) / sizeof(hidden_basenames[0]))

static const struct substr hidden_prefixes[] = {
    substr("._"), // macOS "AppleDouble" metadata files
};
#define HIDDEN_PREFIXES_COUNT (sizeof(hidden_prefixes) / sizeof(hidden_prefixes[0]))

// static bool file_is_fat_hidden (const char *full_path) {
//     struct stat st;
    
//     if (stat(full_path, &st) == 0) {
//         return FAT_ATTR_IS_HID(&st);
//     }
    
//     return false;
// }

static bool path_is_hidden (path_t *path) {
    char *stripped_path = strip_fs_prefix(path_get(path));

    // Check for hidden files based on full path
    for (size_t i = 0; hidden_root_paths[i] != NULL; i++) {
        if (strcmp(stripped_path, hidden_root_paths[i]) == 0) {
            return true;
        }
    }

    char *basename = file_basename(stripped_path);
    size_t basename_len = strlen(basename);

    // Check for hidden files based on filename
    for (size_t i = 0; i < HIDDEN_BASENAMES_COUNT; i++) {
        if (basename_len == hidden_basenames[i].len &&
            strncmp(basename, hidden_basenames[i].str, hidden_basenames[i].len) == 0) {
            return true;
        }
    }
    
    // Check for hidden files based on filename prefix
    for (size_t i = 0; i < HIDDEN_PREFIXES_COUNT; i++) {
        if (basename_len > hidden_prefixes[i].len &&
            strncmp(basename, hidden_prefixes[i].str, hidden_prefixes[i].len) == 0) {
            return true;
        }
    }

    // if (file_is_fat_hidden(path_get(path))) {
    //     return true;
    // }

    return false;
}

static int compare_entry (const void *pa, const void *pb) {
    entry_t *a = (entry_t *) (pa);
    entry_t *b = (entry_t *) (pb);

    if (a->type != b->type) {
        if (a->type == ENTRY_TYPE_DIR) {
            return -1;
        } else if (b->type == ENTRY_TYPE_DIR) {
            return 1;
        } else if (a->type == ENTRY_TYPE_ARCHIVE) {
            return -1;
        } else if (b->type == ENTRY_TYPE_ARCHIVE) {
            return 1;
        } else if (a->type == ENTRY_TYPE_DISK) {
            return -1;
        } else if (b->type == ENTRY_TYPE_DISK) {
            return 1;
        } else if (a->type == ENTRY_TYPE_EMULATOR) {
            return -1;
        } else if (b->type == ENTRY_TYPE_EMULATOR) {
            return 1;
        } else if (a->type == ENTRY_TYPE_IMAGE) {
            return -1;
        } else if (b->type == ENTRY_TYPE_IMAGE) {
            return 1;
        } else if (a->type == ENTRY_TYPE_MUSIC) {
            return -1;
        } else if (b->type == ENTRY_TYPE_MUSIC) {
            return 1;
        } else if (a->type == ENTRY_TYPE_ROM) {
            return -1;
        } else if (b->type == ENTRY_TYPE_ROM) {
            return 1;
        } else if (a->type == ENTRY_TYPE_ROM_CHEAT) {
            return -1;
        } else if (b->type == ENTRY_TYPE_ROM_CHEAT) {
            return 1;
        } else if (a->type == ENTRY_TYPE_ROM_PATCH) {
            return -1;
        } else if (b->type == ENTRY_TYPE_ROM_PATCH) {
            return 1;
        } else if (a->type == ENTRY_TYPE_SAVE) {
            return -1;
        } else if (b->type == ENTRY_TYPE_SAVE) {
            return 1;
        } else if (a->type == ENTRY_TYPE_TEXT) {
            return -1;
        } else if (b->type == ENTRY_TYPE_TEXT) {
            return 1;
        } else if (a->type == ENTRY_TYPE_ROM_META) {
            return -1;
        } else if (b->type == ENTRY_TYPE_ROM_META) {
            return 1;
        }
    }

    return strcasecmp(entry_file_name(a->name), entry_file_name(b->name)); // by the file's name, not the Games tab's folder in front of it
}

static void browser_list_free (menu_t *menu) {
    if (menu->browser.archive) {
        mz_zip_reader_end(&menu->browser.zip);
    }
    menu->browser.archive = false;

    for (int i = games_filter_all_entries(menu->browser.entries) - 1; i >= 0; i--) { // the Games filter's hidden games too
        free(menu->browser.list[i].name);
    }
    games_filter_forget();
    letter_wheel_close();   // its names are of this list

    free(menu->browser.list);

    menu->browser.list = NULL;
    menu->browser.list_capacity = 0;
    menu->browser.entries = 0;
    menu->browser.entry = NULL;
    menu->browser.selected = -1;
}

// The Games list, parked while the Folders tab shows its own list, so that
// leaving Folders doesn't read and sort out every game again (it cost the
// owner's card about 280 ms a time). Kept only while memory allows, and
// given up whenever something on Folders could change what the Games list
// holds (its Z menu, a reload).
#define GAMES_PARK_MIN_FREE     (512 * 1024)

static struct {
    bool held;
    entry_t *list;
    int32_t capacity, entries, selected;
} parked_games;

static void games_list_drop (void) {
    if (!parked_games.held) {
        return;
    }
    int all = games_filter_drop_parked();
    if (all < parked_games.entries) {
        all = parked_games.entries;
    }
    for (int i = all - 1; i >= 0; i--) {
        free(parked_games.list[i].name);
    }
    free(parked_games.list);
    parked_games.held = false;
    debugf("browser: kept Games list given up\n");
}

static void games_list_park (menu_t *menu) {
    games_list_drop();
    if (!menu->browser.valid || !menu->browser.list || menu->browser.archive) {
        return;
    }
    heap_stats_t heap;
    sys_get_heap_stats(&heap);
    if ((heap.total - heap.used) < GAMES_PARK_MIN_FREE) {
        debugf("browser: Games list not kept (%d KB free)\n", (heap.total - heap.used) / 1024);
        return;
    }
    parked_games.held = true;
    parked_games.list = menu->browser.list;
    parked_games.capacity = menu->browser.list_capacity;
    parked_games.entries = menu->browser.entries;
    parked_games.selected = menu->browser.selected;
    games_filter_park();
    letter_wheel_close();   // its names are of this list
    menu->browser.list = NULL;
    menu->browser.list_capacity = 0;
    menu->browser.entries = 0;
    menu->browser.entry = NULL;
    menu->browser.selected = -1;
    debugf("browser: Games list kept (%d entries)\n", (int) parked_games.entries);
}

// Back from Folders: the kept Games list in place of the Folders one. False if none was kept.
static bool games_list_unpark (menu_t *menu) {
    if (!parked_games.held) {
        return false;
    }
    browser_list_free(menu);    // the Folders list
    bool refilter = games_filter_unpark();
    menu->browser.list = parked_games.list;
    menu->browser.list_capacity = parked_games.capacity;
    menu->browser.entries = parked_games.entries;
    menu->browser.selected = parked_games.selected;
    menu->browser.entry = (menu->browser.selected >= 0 && menu->browser.selected < menu->browser.entries)
                        ? &menu->browser.list[menu->browser.selected] : NULL;
    parked_games.held = false;
    if (refilter) {
        games_filter_show_again(menu);  // e.g. a folder tab, then Folders, then Games: not the folder's games
    }
    return true;
}

static bool browser_list_reserve(menu_t *menu, int32_t required) {
    if (required <= menu->browser.list_capacity) {
        return false;
    }

    int32_t new_capacity = menu->browser.list_capacity > 0 ? menu->browser.list_capacity : 32;
    while (new_capacity < required) {
        int32_t growth = new_capacity / 2;
        if (growth <= 0 || new_capacity > INT32_MAX - growth) {
            return true;
        }
        new_capacity += growth;
    }

    entry_t *grown = realloc(menu->browser.list, new_capacity * sizeof(entry_t));
    if (!grown) {
        return true;
    }

    menu->browser.list = grown;
    menu->browser.list_capacity = new_capacity;
    return false;
}

static bool load_archive (menu_t *menu) {
    browser_list_free(menu);
    archive_entry_limit_exceeded = false;
    archive_entry_precheck_failed = false;

    uint64_t prechecked_entries = 0;
    if (!zip_try_read_entry_count(path_get(menu->browser.directory), &prechecked_entries)) {
        archive_entry_precheck_failed = true;
        return true;
    }

    if (!is_memory_expanded() && prechecked_entries > ARCHIVE_MAX_ENTRIES_JUMPER_PAK) {
        archive_entry_limit_exceeded = true;
        return true;
    }

    mz_zip_zero_struct(&menu->browser.zip);
    if (!mz_zip_reader_init_file(&menu->browser.zip, path_get(menu->browser.directory), 0)) {
        return true;
    }

    menu->browser.archive = true;
    int32_t zip_entries = (int32_t)mz_zip_reader_get_num_files(&menu->browser.zip);

    if (!is_memory_expanded() && zip_entries > ARCHIVE_MAX_ENTRIES_JUMPER_PAK) {
        archive_entry_limit_exceeded = true;
        browser_list_free(menu);
        return true;
    }

    menu->browser.entries = 0;

    for (int32_t i = 0; i < zip_entries; i++) {
        if (browser_list_reserve(menu, menu->browser.entries + 1)) {
            browser_list_free(menu);
            return true;
        }

        entry_t *entry = &menu->browser.list[menu->browser.entries];

        mz_zip_archive_file_stat info;
        if (!mz_zip_reader_file_stat(&menu->browser.zip, i, &info)) {
            browser_list_free(menu);
            return true;
        }

        entry->name = strdup(info.m_filename);
        if (!entry->name) {
            browser_list_free(menu);
            return true;
        }

        entry->type = ENTRY_TYPE_ARCHIVED;
        entry->size = info.m_uncomp_size;
        entry->index = i;
        menu->browser.entries++;
    }

    if (menu->browser.entries > 0) {
        menu->browser.selected = 0;
        menu->browser.entry = &menu->browser.list[menu->browser.selected];
    }

    qsort(menu->browser.list, menu->browser.entries, sizeof(entry_t), compare_entry);

    return false;
}

// "N64(JP)" + "Game.z64" -> "N64(JP)/Game.z64". The Games tab lists games from
// several folders, so each name carries its folder (see games_folders.h).
static char *name_with_prefix (const char *prefix, const char *name) {
    if (!prefix || !prefix[0]) {
        return strdup(name);
    }
    char *joined = malloc(strlen(prefix) + strlen(name) + 2);
    if (joined) {
        sprintf(joined, "%s/%s", prefix, name);
    }
    return joined;
}

// Add the entries of one folder to the list. Returns dir_findnext's last
// result (below -1 is a read error), or -2 if the list could not grow.
static int scan_folder (menu_t *menu, path_t *path, const char *prefix) {
    int result;
    dir_t info;

    result = dir_findfirst(path_get(path), &info);

    while (result == 0) {
        bool hide = false;

        if (!menu->settings.show_protected_entries) {
            path_push(path, info.d_name);
            hide = path_is_hidden(path);
            path_pop(path);
        }

        if (!menu->settings.show_saves_folder) {
            path_push(path, info.d_name);
            // Skip the "saves" directory if it is hidden (this is case sensitive)
            if (strcmp(info.d_name, SAVE_DIRECTORY_NAME) == 0) {
                hide = true;
            }
            path_pop(path);
        }

        if (!menu->settings.show_save_files) {
            path_push(path, info.d_name);
            // Skip save files if they are hidden (this is case sensitive)
            if (file_has_extensions(info.d_name, save_extensions)) {
                hide = true;
            }
            path_pop(path);
        }

        if (!menu->settings.show_cheat_files) {
            path_push(path, info.d_name);
            // Skip cheat files if they are hidden (this is case sensitive)
            if (file_has_extensions(info.d_name, cheat_extensions)) {
                hide = true;
            }
            path_pop(path);
        }

        if (!hide) {
            if (!folders_tab && !is_memory_expanded()) {
                // The Games list: by memory, checked every 64 games (cheap); stop, don't fail.
                if (games_list_cut || ((menu->browser.entries & 63) == 0 && games_list_memory_short((int) menu->browser.entries))) {
                    if (!games_list_cut) {
                        debugf("browser: Games list stopped at %d entries, memory short, reading %s\n", (int) menu->browser.entries, path_get(path));
                        memory_note_cut(MEMORY_CUT_GAMES_LIST);
                    }
                    games_list_cut = true;
                    return -1;
                }
            } else if (!is_memory_expanded() && menu->browser.entries >= DIRECTORY_MAX_ENTRIES_JUMPER_PAK) {
                directory_entry_limit_exceeded = true;
                debugf("browser: list full at %d entries (Jumper Pak limit), reading %s\n", (int) menu->browser.entries, path_get(path));
                return -2;
            }

            if (browser_list_reserve(menu, menu->browser.entries + 1)) {
                debugf("browser: no memory for entry %d, reading %s\n", (int) menu->browser.entries + 1, path_get(path));
                return -2;
            }

            entry_t *entry = &menu->browser.list[menu->browser.entries];

            entry->name = name_with_prefix(prefix, info.d_name);
            if (!entry->name) {
                debugf("browser: no memory for a name at entry %d, reading %s\n", (int) menu->browser.entries + 1, path_get(path));
                return -2;
            }

            if (info.d_type == DT_DIR) {
                entry->type = ENTRY_TYPE_DIR;
            } else if (file_has_extensions(entry->name, n64_rom_extensions)) {
                entry->type = ENTRY_TYPE_ROM;
            } else if (file_has_extensions(entry->name, disk_extensions)) {
                entry->type = ENTRY_TYPE_DISK;
            } else if (file_has_extensions(entry->name, patch_extensions)) {
                entry->type = ENTRY_TYPE_ROM_PATCH;
            } else if (file_has_extensions(entry->name, cheat_extensions)) {
                entry->type = ENTRY_TYPE_ROM_CHEAT;
            } else if (file_has_extensions(entry->name, emulator_extensions)) {
                entry->type = ENTRY_TYPE_EMULATOR;
            } else if (file_has_extensions(entry->name, save_extensions)) {
                entry->type = ENTRY_TYPE_SAVE;
            } else if (file_has_extensions(entry->name, image_extensions)) {
                entry->type = ENTRY_TYPE_IMAGE;
            } else if (file_has_extensions(entry->name, text_extensions)) {
                entry->type = ENTRY_TYPE_TEXT;
            } else if (file_has_extensions(entry->name, music_extensions)) {
                entry->type = ENTRY_TYPE_MUSIC;
            } else if (file_has_extensions(entry->name, archive_extensions)) {
                entry->type = ENTRY_TYPE_ARCHIVE;
            } else if (file_has_extensions(entry->name, rom_meta_extensions)) {
                entry->type = ENTRY_TYPE_ROM_META;
            } else {
                entry->type = ENTRY_TYPE_OTHER;
            }

            // The Games tab lists games only, and none the player hid (hidden_games.h).
            if (!folders_tab && ((entry->type != ENTRY_TYPE_ROM && entry->type != ENTRY_TYPE_DISK && entry->type != ENTRY_TYPE_EMULATOR)
                                 || hidden_games_name(entry->name))) {
                free(entry->name);
                entry->name = NULL;
                result = dir_findnext(path_get(path), &info);
                continue;
            }

            entry->size = info.d_size;
            entry->index = menu->browser.entries;
            menu->browser.entries++;
        }

        result = dir_findnext(path_get(path), &info);
    }

    if (result < -1) {
        debugf("browser: reading %s stopped with an error (errno %d) after %d entries\n", path_get(path), errno, (int) menu->browser.entries);
    }
    return result;
}

// The Games tab also reads the folders directly inside an added folder
// (one per game: "Games/Zelda/zelda.z64"), not deeper. Left out: folders
// the player added themselves (read once already), the menu's own and save
// folders, and hidden ones.
#define SUBFOLDERS_MAX  (64)

static int scan_subfolders (menu_t *menu, const char *folder, const char **added, int added_count) {
    char *names[SUBFOLDERS_MAX];
    int count = 0;
    path_t *path = path_init(menu->storage_prefix, (char *) folder);
    dir_t info;
    int result = dir_findfirst(path_get(path), &info);
    while (result == 0 && count < SUBFOLDERS_MAX) {
        if (info.d_type == DT_DIR && info.d_name[0] != '.'
            && strcasecmp(info.d_name, SAVE_DIRECTORY_NAME) != 0 && strcasecmp(info.d_name, "menu") != 0
            && strcasecmp(info.d_name, "backups") != 0) {
            path_push(path, info.d_name);
            bool hidden = !menu->settings.show_protected_entries && path_is_hidden(path);
            path_pop(path);
            if (!hidden && (names[count] = strdup(info.d_name)) != NULL) {
                count++;
            }
        }
        result = dir_findnext(path_get(path), &info);
    }
    path_free(path);

    int r = 0;
    for (int i = 0; i < count; i++) {
        char *sub = name_with_prefix(folder, names[i]);    // "/Games" + "Zelda" -> "/Games/Zelda"
        bool skip = !sub;
        for (int j = 0; j < added_count && !skip; j++) {
            skip = (strcasecmp(added[j], sub) == 0);
        }
        if (!skip && r != -2) {
            path_t *sub_path = path_init(menu->storage_prefix, sub);
            r = scan_folder(menu, sub_path, sub + 1);
            path_free(sub_path);
        }
        free(sub);
        free(names[i]);
    }
    return (r == -2) ? -2 : 0;
}

// A folder tab's folder (tabs.h) already read with the Games folders: one
// of them, or a folder right inside an added one (the start folder is read
// without the folders inside it).
static bool folder_read_already (const char *folder, const char **read, int count, int deep_from) {
    for (int i = 0; i < count; i++) {
        if (strcasecmp(folder, read[i]) == 0) {
            return true;
        }
        size_t length = strlen(read[i]);
        const char *rest = folder + length;
        if (i >= deep_from && strncasecmp(folder, read[i], length) == 0
            && (rest[0] == '/' || length == 1) && !strchr(rest + 1, '/')) {
            return true;
        }
    }
    return false;
}

static bool load_directory (menu_t *menu) {
    int result;
    uint64_t began_ms = get_ticks_ms();

    browser_list_free(menu);
    directory_entry_limit_exceeded = false;
    int memory_before = memory_log_used(); // what the list costs (memory_log.h)
    games_list_cut = false;

    if (folders_tab) {
        path_t *path = path_clone(menu->browser.directory);
        result = scan_folder(menu, path, "");
        path_free(path);
    } else {
        // The Games tab: the start folder and every folder added to it
        // (games_folders.c), all listed from the top of the card.
        const char *folders[GAMES_FOLDERS_MAX + 1];
        int count = games_folders_list(menu, folders);
        result = -1;
        for (int i = 0; i < count; i++) {
            int before = (int) menu->browser.entries;
            path_t *path = path_init(menu->storage_prefix, (char *) folders[i]);
            int r = scan_folder(menu, path, folders[i] + 1); // without the leading '/'
            if (r == -2 && !directory_exists(path_get(path))) {
                debugf("browser: Games folder %s not found, left out\n", folders[i]);
                r = -1;     // gone (renamed or deleted on a PC): not a reason to fail the whole list
            }
            path_free(path);
            if (i > 0 && r != -2) {
                r = scan_subfolders(menu, folders[i], folders, count); // an added folder: one level down too
            }
            debugf("browser: Games folder %s, %d games\n", folders[i], (int) menu->browser.entries - before);
            if (r == -2) {
                result = r;
                break;
            }
            // A folder that has gone missing is left out, not an error.
        }
        // Folder tabs whose folders aren't among those: read too, their games kept to their own tabs.
        games_filter_tab_only_from(menu->browser.entries);
        const char *tab_folders[TABS_PLACES];
        int tab_count = (result == -2) ? 0 : tabs_folders(tab_folders);
        const char *read[GAMES_FOLDERS_MAX + 1 + TABS_PLACES];
        int read_count = 0;
        for (int i = 0; i < count; i++) {
            read[read_count++] = folders[i];
        }
        for (int t = 0; t < tab_count; t++) {
            if (folder_read_already(tab_folders[t], read, read_count, 1)) {
                continue;
            }
            path_t *path = path_init(menu->storage_prefix, (char *) tab_folders[t]);
            int r = scan_folder(menu, path, tab_folders[t] + 1);
            if (r == -2 && !directory_exists(path_get(path))) {
                debugf("browser: folder tab's %s not found, left out\n", tab_folders[t]);
                path_free(path);
                continue;   // its tab shows nothing until the folder is back
            }
            path_free(path);
            if (r != -2) {
                r = scan_subfolders(menu, tab_folders[t], read, read_count);
            }
            if (r == -2) {
                result = r;
                break;
            }
            read[read_count++] = tab_folders[t];
        }
    }

    if (result < -1) {
        browser_list_free(menu);
        return true;
    }

    uint64_t read_ms = get_ticks_ms();
    if (!folders_tab) games_filter_after_load(menu, compare_entry); // Games: hide what the region filter leaves out
    uint64_t filtered_ms = get_ticks_ms();

    if (menu->browser.entries > 0) {
        menu->browser.selected = 0;
        menu->browser.entry = &menu->browser.list[menu->browser.selected];
    }

    sort_order_apply(menu, compare_entry); // the player's sort order; compare_entry is the stock one

    uint64_t now = get_ticks_ms();
    debugf("browser: %s list read in %d ms (%d entries), sorted out in %d ms, sorted in %d ms\n",
           folders_tab ? "Folders" : "Games", (int) (read_ms - began_ms), (int) menu->browser.entries,
           (int) (filtered_ms - read_ms), (int) (now - filtered_ms));
    memory_log_since(memory_before, folders_tab ? "Folders list" : "Games list, its marks and collections");
    return false;
}

static bool reload_directory (menu_t *menu) {
    int selected = menu->browser.selected;

    if (load_directory(menu)) {
        return true;
    }

    menu->browser.selected = selected;
    if (menu->browser.selected >= menu->browser.entries) {
        menu->browser.selected = menu->browser.entries - 1;
    }
    menu->browser.entry = menu->browser.selected >= 0 ? &menu->browser.list[menu->browser.selected] : NULL;

    return false;
}

static bool push_directory (menu_t *menu, char *directory, bool archive) {
    path_t *previous_directory = path_clone(menu->browser.directory);

    path_push(menu->browser.directory, directory);

    if (archive ? load_archive(menu) : load_directory(menu)) {
        path_free(menu->browser.directory);
        menu->browser.directory = previous_directory;
        return true;
    }

    path_free(previous_directory);

    return false;
}

static bool pop_directory (menu_t *menu) {
    path_t *previous_directory = path_clone(menu->browser.directory);

    path_pop(menu->browser.directory);

    if (load_directory(menu)) {
        path_free(menu->browser.directory);
        menu->browser.directory = previous_directory;
        return true;
    }

    for (uint16_t i = 0; i < menu->browser.entries; i++) {
        if (strcmp(menu->browser.list[i].name, path_last_get(previous_directory)) == 0) {
            menu->browser.selected = i;
            menu->browser.entry = &menu->browser.list[menu->browser.selected];
            break;
        }
    }

    path_free(previous_directory);

    return false;
}

static bool select_file (menu_t *menu, path_t *file) {
    path_t *previous_directory = path_clone(menu->browser.directory);

    path_free(menu->browser.directory);
    menu->browser.directory = path_clone(file);
    path_pop(menu->browser.directory);

    if (load_directory(menu)) {
        path_free(menu->browser.directory);
        menu->browser.directory = previous_directory;
        return true;
    }

    for (uint16_t i = 0; i < menu->browser.entries; i++) {
        if (strcmp(menu->browser.list[i].name, path_last_get(file)) == 0) {
            menu->browser.selected = i;
            menu->browser.entry = &menu->browser.list[menu->browser.selected];
            break;
        }
    }

    path_free(previous_directory);

    return false;
}

static void show_properties (menu_t *menu, void *arg) {
    menu->next_mode = menu->browser.entry->type == ENTRY_TYPE_ARCHIVED ? MENU_MODE_EXTRACT_FILE : MENU_MODE_FILE_INFO;
}

static void note_show (const char *text);

static void toggle_favorite (menu_t *menu, void *arg) {
    entry_t *e = menu->browser.entry;
    path_t *path = path_clone_push(menu->browser.directory, e->name);
    bool now = favorite_toggle(menu, path_get(path), e->type == ENTRY_TYPE_DISK);
    path_free(path);
    note_show(now ? "Added to Favorites." : "Removed from Favorites.");
}

static void show_game_info (menu_t *menu, void *arg) {
    if (menu->browser.entry->type == ENTRY_TYPE_ROM) {
        menu->next_mode = MENU_MODE_LOAD_ROM;
    } else if (menu->browser.entry->type == ENTRY_TYPE_DISK) {
        menu->next_mode = MENU_MODE_LOAD_DISK;
    } else if (menu->browser.entry->type == ENTRY_TYPE_EMULATOR) {
        menu->next_mode = MENU_MODE_LOAD_EMULATOR;
    } else {
        show_properties(menu, arg);
    }
}

static void delete_entry (menu_t *menu, void *arg) {
    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);

    game_facts_saves_changed();     // it may be a save
    if (remove(path_get(path))) {
        menu->browser.valid = false;
        if (menu->browser.entry->type == ENTRY_TYPE_DIR) {
            menu_show_error(menu, "Couldn't delete directory\nDirectory might not be empty");
        } else {
            menu_show_error(menu, "Couldn't delete file");
        }
        path_free(path);
        return;
    }

    path_free(path);

    if (reload_directory(menu)) {
        menu->browser.valid = false;
        menu_show_error(menu, "Couldn't refresh directory contents after delete operation");
    }
}

static void extract_entry (menu_t *menu, void *arg) {
    menu->load_pending.extract_file = true;
    menu->next_mode = MENU_MODE_EXTRACT_FILE;
}

static void note_show (const char *text);

static void set_default_directory (menu_t *menu, void *arg) {
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
        return;
    }
    free(menu->settings.default_directory);
    menu->settings.default_directory = strdup(strip_fs_prefix(path_get(menu->browser.directory)));
    settings_save(&menu->settings);
}

// A short note over the screen after a folder is added or removed.
static char note_text[192] = "";
static uint64_t note_until_ms = 0;

static void note_show (const char *text) {
    snprintf(note_text, sizeof(note_text), "%s", text);
    note_until_ms = get_ticks_ms() + 2000;
}

static void note_showf (const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(note_text, sizeof(note_text), format, args);
    va_end(args);
    note_until_ms = get_ticks_ms() + 2000;
}

static void note_draw (void) {
    if (note_text[0] && get_ticks_ms() < note_until_ms) {
        ui_components_messagebox_draw("%s", note_text);
    }
}

// The folder the Folders tab's folder rows act on: the highlighted folder,
// else the one shown. Free with path_free().
static path_t *folder_target (menu_t *menu) {
    entry_t *e = menu->browser.entry;
    if (e && e->type == ENTRY_TYPE_DIR) {
        return path_clone_push(menu->browser.directory, e->name);
    }
    return path_clone(menu->browser.directory);
}

static bool folder_is_start (menu_t *menu, path_t *path) {
    return path_is_root(path)
        || strcasecmp(path_get(path) + 3, menu->settings.default_directory ? menu->settings.default_directory : "") == 0;
}

// The Games tab's folders are all taken (games_folders.h).
static void folders_full_note (void) {
    note_showf("The Games tab already shows %d folders, the most it can.\nRemove one first: Z on it, Remove this folder from Games.", GAMES_FOLDERS_MAX);
}

static void add_games_folder (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (folder_is_start(menu, target) && !path_is_root(target)) {
        note_show("This is the start folder: the Games tab always shows it.");
    } else if (games_folders_add(path_get(target))) {
        if (games_folders_dropped()[0]) {
            note_showf("Added \"%s\": its games now show in the Games tab.\nForgot %s, no longer on the card.", path_last_get(target), games_folders_dropped());
        } else {
            note_showf("Added \"%s\".\nIts games, and those in the folders inside it,\nnow show in the Games tab.", path_last_get(target));
        }
    } else if (games_folders_count() >= GAMES_FOLDERS_MAX) {
        folders_full_note();
    } else {
        note_showf("\"%s\" is already in the Games tab.", path_last_get(target));
    }
    path_free(target);
}

static void remove_games_folder (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (games_folders_remove(path_get(target))) {
        note_showf("Removed \"%s\" from the Games tab.", path_last_get(target));
    } else {
        note_show("This folder was not added to the Games tab.\n(The start folder is always shown.)");
    }
    path_free(target);
}

// Folders tab, Options: mark a folder as holding hacks (games_folders.h).
static void mark_hacks_folder (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    const char *here = path_get(target);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (games_folders_is_hacks(here)) {
        note_show("This folder is already marked as hacks.");
    } else if (!games_folders_has(here) && !folder_is_start(menu, target) && !games_folders_add(here)) {
        folders_full_note();
    } else {
        games_folders_mark_hacks(here, true);
        note_showf("Marked \"%s\". Its games are hacks in the Games tab.", path_last_get(target));
    }
    path_free(target);
}

static void mark_homebrew_folder (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    const char *here = path_get(target);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (games_folders_is_homebrew(here)) {
        note_show("This folder is already marked as homebrew.");
    } else if (!games_folders_has(here) && !folder_is_start(menu, target) && !games_folders_add(here)) {
        folders_full_note();
    } else {
        games_folders_mark_homebrew(here, true);
        note_showf("Marked \"%s\". Its games go on the Homebrew tab.", path_last_get(target));
    }
    path_free(target);
}

static void unmark_homebrew_folder (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (games_folders_mark_homebrew(path_get(target), false)) {
        note_show("No longer marked as homebrew.");
    } else {
        note_show("This folder was not marked as homebrew.");
    }
    path_free(target);
}

static void unmark_hacks_folder (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (games_folders_mark_hacks(path_get(target), false)) {
        note_show("No longer marked as hacks.");
    } else {
        note_show("This folder was not marked as hacks.");
    }
    path_free(target);
}

// Folders tab, Options: a folder as a tab of its own (tabs.h), its games
// as covers ("Utilities" for a folder of tools). It goes in the first place
// set to None; its games stay off the Games tab unless the folder is one of
// the Games folders.
static void make_folder_tab (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (path_is_root(target) || menu->browser.archive) {
        note_show("Only a folder on the SD card can be a tab\n(not the top of the card, nor one inside a zip).");
    } else if (tabs_folder_place(path_get(target)) >= 0) {
        note_showf("\"%s\" is already a tab.", path_last_get(target));
    } else if (tabs_add_folder(path_get(target)) >= 0) {
        note_showf("\"%s\" is now a tab: L and R find it.\nSettings > Games > Tabs can move\nor rename it.", path_last_get(target));
    } else {
        note_show("The tab bar is full (8 tabs).\nSet a tab to None in Settings > Games > Tabs first.");
    }
    path_free(target);
}

static void remove_folder_tab (menu_t *menu, void *arg) {
    path_t *target = folder_target(menu);
    if (!folders_tab) {
        note_show("Go to the folder in the Folders tab first.");
    } else if (tabs_folder_place(path_get(target)) >= 0) {
        tabs_remove_folder(path_get(target));
        note_showf("\"%s\" is no longer a tab.", path_last_get(target));
    } else {
        note_show("This folder is not a tab.");
    }
    path_free(target);
}

// Game Versions: Grouped, or Region Copies: One Cover. A on a cover that
// stands for several files (an original, its other regions' copies, its
// hacks) lists them: the cover's own copy first (as Region Copies chose
// it), then the other copies, played last first, then those never played
// (USA, Europe, Japan), then the hacks, played last first. The one played
// last is picked already. Choosing one carries on as A would have (info,
// or starting it).
#define VERSIONS_MAX    (12)
#define NEW_BADGE_DAYS  (30)    // how long a newly added game has its New badge
static entry_t *version_entries[VERSIONS_MAX];
static char version_names[VERSIONS_MAX][64];
static int version_default = 0;
static bool version_launch = false;     // the A press asked to start the game straight away

static void pick_version (menu_t *menu, void *arg) {
    menu->browser.entry = (entry_t *) arg;
    menu->next_mode = MENU_MODE_LOAD_ROM;
    controls_request_launch(version_launch);
}

static int versions_default_row (menu_t *menu) {
    (void) menu;
    return version_default;
}

static component_context_menu_t versions_menu = {
    .row_selected = -1,     // hidden until versions_open() shows it (0 would draw an empty list)
    .get_default_selection = versions_default_row,
    .list = {
        {0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}, {0},
        COMPONENT_CONTEXT_MENU_LIST_END,
    }
};

// A row's name: tidied as the covers' names are, keeping the region tags,
// which tell the copies apart (display_name_version()).
static void version_name (char *out, size_t size, const char *name, bool hack) {
    snprintf(out, size, "%s%s", display_name_version(name), hack ? "  (hack)" : "");
}

// Opens the versions if this cover stands for several files: as the column of
// covers (versions_screen.c); with `screen` false the same column chooses one
// to hide instead. @return true if it did.
static void hide_picked_version (menu_t *menu, entry_t *e);
static void hide_version_row (menu_t *menu, void *arg);

static bool versions_open (menu_t *menu, entry_t *cover, bool screen) {
    if (folders_tab || cover->type != ENTRY_TYPE_ROM || games_filter_versions(menu, cover) < 2) {
        return false;
    }
    int n = games_filter_version_list(menu, cover, version_entries, VERSIONS_MAX);
    int rank[VERSIONS_MAX];     // 0 the cover, 1 copies, 2 hacks
    time_t played[VERSIONS_MAX];
    int region[VERSIONS_MAX];
    for (int i = 0; i < n; i++) {
        entry_t *e = version_entries[i];
        rank[i] = (e == cover) ? 0 : games_filter_is_hack(e) ? 2 : 1;
        path_t *path = path_clone_push(menu->browser.directory, e->name);
        played[i] = 0;
        play_stats_get(path_get(path), &played[i]);
        const game_index_entry_t *known = game_index_find(path_get(path), e->size);
        region[i] = region_pick_list_order(known ? known->code : NULL);
        path_free(path);
    }
    for (int i = 1; i < n; i++) {
        for (int j = i; j > 0; j--) {
            bool before = rank[j] < rank[j - 1]
                || (rank[j] == rank[j - 1] && played[j] > played[j - 1])
                || (rank[j] == rank[j - 1] && played[j] == 0 && played[j - 1] == 0 && region[j] < region[j - 1]);
            if (!before) {
                break;
            }
            entry_t *e = version_entries[j]; version_entries[j] = version_entries[j - 1]; version_entries[j - 1] = e;
            int r = rank[j]; rank[j] = rank[j - 1]; rank[j - 1] = r;
            time_t t = played[j]; played[j] = played[j - 1]; played[j - 1] = t;
            int g = region[j]; region[j] = region[j - 1]; region[j - 1] = g;
        }
    }
    time_t latest = 0;
    version_default = 0;
    for (int i = 0; i < n; i++) {
        version_name(version_names[i], sizeof(version_names[i]), entry_file_name(version_entries[i]->name), games_filter_is_hack(version_entries[i]));
        versions_menu.list[i].text = version_names[i];
        versions_menu.list[i].action = pick_version;
        versions_menu.list[i].arg = version_entries[i];
        if (played[i] > latest) {
            latest = played[i];
            version_default = i;
        }
    }
    versions_menu.list[n].text = NULL;
    version_launch = controls_consume_launch_request();
    if (!versions_screen_fits(menu, version_entries, n)) {
        // Too little memory for the column (a Jumper Pak): the plain list, A starts or hides the version.
        for (int i = 0; !screen && i < n; i++) {
            versions_menu.list[i].action = hide_version_row;
        }
        ui_components_context_menu_init(&versions_menu);
        ui_components_context_menu_show(&versions_menu);
        return true;
    }
    if (screen) {
        const char *names[VERSIONS_MAX];
        for (int i = 0; i < n; i++) {
            names[i] = version_names[i];
        }
        versions_screen_open(menu, version_entries, names, n, version_default, version_launch);
        return true;
    }
    // Not the column: choosing one to hide (Z > Hide > Hide one version...), in the column too.
    const char *names[VERSIONS_MAX];
    for (int i = 0; i < n; i++) {
        names[i] = version_names[i];
    }
    versions_screen_open_pick(menu, version_entries, names, n, version_default, "Hide", hide_picked_version);
    return true;
}

// Options > "Random game" on the Games tab: jump to any other game in the row
// (within the filter in use). The row is a few dozen to a few hundred games,
// so the console's own random numbers are plenty.
// Options > "Ask Vee..." on the cover tabs: the assistant's questions
// (a page of Settings; B there comes back to this tab).
static char ask_text[40];
static void ask_assistant (menu_t *menu, void *arg) {
    assistant_ask_open(true);
    menu->next_mode = MENU_MODE_SETTINGS_EDITOR;
}

static void random_game (menu_t *menu, void *arg) {
    assistant_note_used(ASSISTANT_USED_RANDOM);
    if (menu->browser.entries < 2) {
        return;
    }
    int pick = (int) (getentropy32() % (uint32_t) (menu->browser.entries - 1));
    if (pick >= menu->browser.selected) {
        pick++;     // never the game already selected
    }
    menu->browser.selected = pick;
    menu->browser.entry = &menu->browser.list[pick];
}

// Hide from the cover tabs (hidden_games.h). On a cover, Z Options asks
// first; a cover standing for several versions asks which: all of them, or
// one picked from the version list. The Folders tab hides and shows a game
// again straight away (it stays in that list either way).
static const char *hide_names[VERSIONS_MAX];    // the list's names, to hide once A is pressed
static int hide_count = 0;

static void hide_ask (entry_t **entries, int n) {
    hide_count = 0;
    for (int i = 0; i < n && i < VERSIONS_MAX; i++) {
        hide_names[hide_count++] = entries[i]->name;
    }
}

static void hide_picked_version (menu_t *menu, entry_t *e) {
    (void) menu;
    hide_ask(&e, 1);    // asked once the column has folded back
}

// The plain list's row, when the column didn't fit: hide that version (asked first).
static void hide_version_row (menu_t *menu, void *arg) {
    hide_picked_version(menu, (entry_t *) arg);
}

static void hide_all_versions (menu_t *menu, void *arg) {
    hide_ask(version_entries, games_filter_version_list(menu, menu->browser.entry, version_entries, VERSIONS_MAX));
}

static void hide_one_version (menu_t *menu, void *arg) {
    versions_open(menu, menu->browser.entry, false);   // the column, with A to hide
}

static char hide_all_text[32];
static component_context_menu_t hide_menu = {
    .row_selected = -1,     // hidden until shown
    .list = {
        { .text = hide_all_text, .action = hide_all_versions },
        { .text = "Hide one version...", .action = hide_one_version },
        COMPONENT_CONTEXT_MENU_LIST_END,
    }
};

static void hide_game (menu_t *menu, void *arg) {
    entry_t *e = menu->browser.entry;
    int versions = games_filter_versions(menu, e);
    if (versions > 1) {
        snprintf(hide_all_text, sizeof(hide_all_text), "Hide all %d versions", versions);
        ui_components_context_menu_init(&hide_menu);
        ui_components_context_menu_show(&hide_menu);
        return;
    }
    hide_ask(&e, 1);
}

static void hide_now (menu_t *menu) {
    for (int i = 0; i < hide_count; i++) {
        path_t *path = path_clone_push(menu->browser.directory, (char *) hide_names[i]);
        if (!hidden_games_set(path_get(path), true)) {
            note_show("The most games are hidden already.");
        }
        path_free(path);
    }
    hide_count = 0;
    // Read the list again now, as deleting a file does (a reload request
    // only counts when the screen opens); the next game takes its place.
    carousel_art_reset();
    if (reload_directory(menu)) {
        menu->browser.valid = false;
        menu_show_error(menu, "Couldn't refresh the list after hiding");
    }
}

// Z on a game: mark it as homebrew (onto the Homebrew tab) or as a ROM
// hack (Hack badge, Hacks tab), or take it off again (game_marks.h). What
// it would be without a mark: its code, or a folder marked as homebrew or
// as hacks (the Folders tab can't run the hack finder, so only the folder).
static const char *from_card_top (const char *path) {
    const char *colon = strstr(path, ":/");
    return colon ? colon + 2 : path;
}

// What a game counts as: on a cover tab, what the Games list made of it; on
// the Folders tab, the same rule worked out for the one file (the hack
// finder's shared-code test needs the whole list, so only its name test).
static game_kind_t kind_now (menu_t *menu, entry_t *e, const char *path) {
    if (!folders_tab) {
        return games_filter_is_hack(e) ? GAME_KIND_HACK : (games_filter_is_homebrew(e) ? GAME_KIND_HOMEBREW : GAME_KIND_GAME);
    }
    const game_index_entry_t *known = game_index_find(path, e->size);
    return games_filter_decide(from_card_top(path), known && game_index_is_homebrew(known->code), rom_hacks_name_says(entry_file_name(e->name)));
}

// After a mark: a cover tab reads its list again now (as hiding does), and the next game takes the moved one's place.
static void marked_reload (menu_t *menu) {
    if (!folders_tab) {
        carousel_art_reset();
        if (reload_directory(menu)) {
            menu->browser.valid = false;
            menu_show_error(menu, "Couldn't refresh the list");
        }
    }
}

// Marked one way or the other for good (+1 / -1): the Folders tab can't
// always tell what the Games list would make of a file without a mark.
static void toggle_kind (menu_t *menu, game_mark_kind_t mark_kind, game_kind_t kind) {
    entry_t *e = menu->browser.entry;
    path_t *path = path_clone_push(menu->browser.directory, e->name);
    bool want = (kind_now(menu, e, path_get(path)) != kind);
    if (!game_marks_set(mark_kind, path_get(path), want ? 1 : -1)) {
        note_show("The most games are marked already.");
    } else if (kind == GAME_KIND_HOMEBREW) {
        note_show(want ? "Marked as homebrew: it shows on the Homebrew tab." : "Removed from Homebrew: it shows on the Games tab.");
        marked_reload(menu);
    } else {
        note_show(want ? "Marked as a ROM hack: it shows on the Hacks tab and step." : "Removed from Hacks.");
        marked_reload(menu);
    }
    path_free(path);
}

static void toggle_homebrew (menu_t *menu, void *arg) {
    toggle_kind(menu, GAME_MARK_HOMEBREW, GAME_KIND_HOMEBREW);
}

static void toggle_hack (menu_t *menu, void *arg) {
    toggle_kind(menu, GAME_MARK_HACK, GAME_KIND_HACK);
}

// Rename a file (file_rename.h): its save, settings and everything the menu keeps by its name go along.
static void rename_entry (menu_t *menu, void *arg) {
    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);
    file_rename_begin(menu, path_get(path), menu->browser.entry->size);
    path_free(path);
}

static void folders_hide (menu_t *menu, void *arg) {
    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);
    bool hide = !hidden_games_is(path_get(path));
    if (!hidden_games_set(path_get(path), hide)) {
        note_show("The most games are hidden already.");
    } else {
        note_show(hide ? "Hidden from the cover tabs.\nZ here unhides it." : "Back on the cover tabs.");
    }
    path_free(path);
}

// The player's own collections (my_collections.h, collection_edit.h): Z on a
// game puts it in or out of them (a tick per collection).
static void add_to_collection (menu_t *menu, void *arg) {
    path_t *path = path_clone_push(menu->browser.directory, menu->browser.entry->name);
    collection_edit_pick(path_get(path));
    path_free(path);
}

// Z on the Collections tab's cards: a new collection; rename or delete the player's own.
static void card_new (menu_t *menu, void *arg) {
    collection_edit_new();
}
static void card_rename (menu_t *menu, void *arg) {
    collection_edit_rename(collections_mine(collections_ui_selected()));
}
static void card_delete (menu_t *menu, void *arg) {
    collection_edit_delete(collections_mine(collections_ui_selected()));
}
static void card_theme (menu_t *menu, void *arg) {
    collection_theme_pick(collections_ui_selected());   // already the collection's number
}
static component_context_menu_t card_menu = {
    .row_selected = -1,     // hidden until shown
    .list = {
        { .text = "New collection", .action = card_new },
        { .text = "Theme for this collection...", .action = card_theme },
        { .text = "Rename", .action = card_rename },
        { .text = "Delete collection", .action = card_delete },
        COMPONENT_CONTEXT_MENU_LIST_END,
    }
};
static void card_menu_show (void) {
    bool mine = collections_mine(collections_ui_selected()) >= 0;
    card_menu.list[2].text = mine ? "Rename" : NULL;    // the list ends at the first row without text
    ui_components_context_menu_init(&card_menu);
    ui_components_context_menu_show(&card_menu);
}

// Z > "Status: ...": the row opens game_status_menu() (filled in entry_menu_fill()); this only marks the row.
static void status_row (menu_t *menu, void *arg) {
    (void) menu;
    (void) arg;
}

// Z > "Cover: USA": the row opens cover_pick_menu() (filled in entry_menu_fill()); this only marks the row.
static void region_cover_row (menu_t *menu, void *arg) {
    (void) menu;
    (void) arg;
}

// A cover was chosen there: read the list again and stay on that game, whichever copy shows it now.
static void cover_picked (menu_t *menu) {
    marked_reload(menu);
    cover_pick_select(menu);
    note_show(cover_pick_note());
}

// Z > "Use as wallpaper": this cover behind every screen (wallpaper.h).
static void use_as_wallpaper (menu_t *menu, void *arg) {
    if (wallpaper_use_cover(menu, cover_list_current(menu)->selected)) {
        note_show("Wallpaper set. Look > Theme > Wallpaper changes it.");
    } else {
        note_show("This game has no cover to use yet.");
    }
}

// Z > "Make profile picture": a square from this cover, framed by the player (avatar_crop.h).
static void make_avatar (menu_t *menu, void *arg) {
    if (!avatar_crop_open(menu, cover_list_current(menu)->selected)) {
        note_show("This game has no cover to use yet.");
    }
}

// Every row the Options menu can have. entry_menu_fill() copies the ones
// that suit the tab into entry_context_menu each time it is opened: on the
// cover tabs the first five (a game's own), on the Folders tab the rest.
#define ENTRY_MENU_ROWS \
        { .text = "Random game", .action = random_game }, \
        { .text = "Add to Favorites", .action = toggle_favorite }, \
        { .text = "Game info", .action = show_game_info }, \
        { .text = "Add to collection...", .action = add_to_collection }, \
        { .text = "Status", .action = status_row }, \
        { .text = "Cover", .action = region_cover_row }, \
        { .text = "Use as wallpaper", .action = use_as_wallpaper }, \
        { .text = "Make profile picture", .action = make_avatar }, \
        { .text = "Hide this game", .action = hide_game }, \
        { .text = "Mark as homebrew", .action = toggle_homebrew }, \
        { .text = "Mark as ROM hack", .action = toggle_hack }, \
        { .text = "Ask...", .action = ask_assistant }, \
        { .text = "Hide this game", .action = folders_hide }, \
        { .text = "Rename...", .action = rename_entry }, \
        { .text = "Show entry properties", .action = show_properties }, \
        { .text = "Delete selected entry", .action = delete_entry }, \
        { .text = "Set current directory as default", .action = set_default_directory }, \
        { .text = "Add this folder to Games", .action = add_games_folder }, \
        { .text = "Remove this folder from Games", .action = remove_games_folder }, \
        { .text = "Mark this folder as hacks", .action = mark_hacks_folder }, \
        { .text = "Unmark this folder as hacks", .action = unmark_hacks_folder }, \
        { .text = "Mark this folder as homebrew", .action = mark_homebrew_folder }, \
        { .text = "Unmark this folder as homebrew", .action = unmark_homebrew_folder }, \
        { .text = "Make this folder a tab", .action = make_folder_tab }, \
        { .text = "Remove this folder's tab", .action = remove_folder_tab }, \
        COMPONENT_CONTEXT_MENU_LIST_END,

static component_context_menu_t entry_menu_rows = { .list = { ENTRY_MENU_ROWS } };
static component_context_menu_t entry_context_menu = { .list = { ENTRY_MENU_ROWS } };

static void entry_menu_fill (menu_t *menu) {
    int rows = 0;
    entry_t *e = menu->browser.entry;
    bool game = e && (e->type == ENTRY_TYPE_ROM || e->type == ENTRY_TYPE_DISK || e->type == ENTRY_TYPE_EMULATOR);
    path_t *path = (game) ? path_clone_push(menu->browser.directory, e->name) : NULL;
    for (int i = 0; entry_menu_rows.list[i].text != NULL; i++) {
        __typeof__(entry_menu_rows.list[0]) row = entry_menu_rows.list[i];
        bool cover_row = (row.action == random_game || row.action == toggle_favorite || row.action == show_game_info
                          || row.action == add_to_collection || row.action == status_row || row.action == region_cover_row || row.action == hide_game || row.action == toggle_homebrew || row.action == toggle_hack
                          || row.action == ask_assistant || row.action == use_as_wallpaper || row.action == make_avatar);
        if (row.action == status_row && !features_enabled(FEATURE_GAME_STATUS)) {
            continue;   // Game Status switched off
        }
        if (row.action == region_cover_row) {
            if (folders_tab || !cover_pick_offer(menu, e, cover_picked)) {
                continue;   // only on a cover standing for copies from two regions or more
            }
            row.text = cover_pick_row_text();   // "Cover: USA", opening the list of regions
            row.submenu = cover_pick_menu();
            row.action = NULL;
        }
        if (!folders_tab) {
            // A cover tab: the game's own rows only.
            if (!cover_row || (row.action != random_game && row.action != ask_assistant && !game)
                || (row.action == toggle_favorite && !favorite_toggle_allowed(e))
                || ((row.action == toggle_homebrew || row.action == toggle_hack) && (e->type != ENTRY_TYPE_ROM || collections_tab))) {
                continue;
            }
        } else if ((cover_row && row.action != show_game_info && row.action != toggle_homebrew && row.action != toggle_hack)
                   || (row.action == folders_hide && !game)
                   || ((row.action == toggle_homebrew || row.action == toggle_hack) && (!e || e->type != ENTRY_TYPE_ROM))
                   || (row.action == rename_entry && (!e || e->type == ENTRY_TYPE_DIR))) {
            continue;   // the Folders tab: the file browser's rows, and hiding a game there
        }
        if (folders_tab && (row.action == add_games_folder || row.action == remove_games_folder
                            || row.action == mark_hacks_folder || row.action == unmark_hacks_folder
                            || row.action == mark_homebrew_folder || row.action == unmark_homebrew_folder
                            || row.action == make_folder_tab || row.action == remove_folder_tab)) {
            // Only the rows that apply to the folder they act on (the highlighted one, else this one).
            path_t *target = folder_target(menu);
            bool in_games = games_folders_has(path_get(target));
            bool hacks = games_folders_is_hacks(path_get(target));
            bool homebrew = games_folders_is_homebrew(path_get(target));
            bool start = folder_is_start(menu, target);
            bool root = path_is_root(target);
            bool tab = (tabs_folder_place(path_get(target)) >= 0);
            path_free(target);
            if ((row.action == add_games_folder && (in_games || start)) || (row.action == remove_games_folder && !in_games)
                || (row.action == mark_hacks_folder && hacks) || (row.action == unmark_hacks_folder && !hacks)
                || (row.action == mark_homebrew_folder && homebrew) || (row.action == unmark_homebrew_folder && !homebrew)
                || (row.action == make_folder_tab && (tab || root)) || (row.action == remove_folder_tab && !tab)) {
                continue;
            }
            if (e && e->type == ENTRY_TYPE_DIR) {
                static char texts[8][48];
                int k = (row.action == add_games_folder) ? 0 : (row.action == remove_games_folder) ? 1 : (row.action == mark_hacks_folder) ? 2
                      : (row.action == unmark_hacks_folder) ? 3 : (row.action == mark_homebrew_folder) ? 4
                      : (row.action == unmark_homebrew_folder) ? 5 : (row.action == make_folder_tab) ? 6 : 7;
                static const char *formats[8] = { "Add \"%.20s\" to Games", "Remove \"%.20s\" from Games",
                                                   "Mark \"%.20s\" as hacks", "Unmark \"%.20s\" as hacks",
                                                   "Mark \"%.20s\" as homebrew", "Unmark \"%.20s\" as homebrew",
                                                   "Make \"%.20s\" a tab", "Remove the \"%.20s\" tab" };
                snprintf(texts[k], sizeof(texts[k]), formats[k], entry_file_name(e->name));
                row.text = texts[k];
            }
        }
        if (row.action == toggle_favorite) {
            row.text = favorite_toggle_text(menu, path_get(path));
        }
        if ((row.action == toggle_homebrew || row.action == toggle_hack) && path) {
            game_kind_t kind = kind_now(menu, e, path_get(path));   // one answer for both rows: never "Remove" on both
            if (row.action == toggle_homebrew && kind == GAME_KIND_HOMEBREW) {
                row.text = "Remove from Homebrew";
            } else if (row.action == toggle_hack && kind == GAME_KIND_HACK) {
                row.text = "Remove from Hacks";
            }
        }
        if (row.action == ask_assistant) {
            snprintf(ask_text, sizeof(ask_text), "Ask %s...", assistant_name());
            row.text = ask_text;
        }
        if (row.action == status_row && path) {
            row.text = game_status_row_text(path_get(path));    // "Status: Beaten", opening the list of statuses
            row.submenu = game_status_menu(path_get(path));
            row.action = NULL;
        }
        if (row.action == folders_hide && hidden_games_is(path_get(path))) {
            row.text = "Unhide this game";
        }
        entry_context_menu.list[rows++] = row;
    }
    path_free(path);
    entry_context_menu.list[rows].text = NULL;
    ui_components_context_menu_init(&entry_context_menu);   // counts the rows again
}

static component_context_menu_t archive_context_menu = {
    .list = {
        { .text = "Show entry properties", .action = show_properties },
        { .text = "Extract selected entry", .action = extract_entry },
        COMPONENT_CONTEXT_MENU_LIST_END,
    }
};

static void set_menu_next_mode (menu_t *menu, void *arg) {
    menu_mode_t next_mode = (menu_mode_t) (arg);
    menu->next_mode = next_mode;
}

static component_context_menu_t settings_context_menu = {
    .list = {
        { .text = "Controller Pak manager", .action = set_menu_next_mode, .arg = (void *) (MENU_MODE_CONTROLLER_PAKFS) },
        { .text = "Menu settings", .action = set_menu_next_mode, .arg = (void *) (MENU_MODE_SETTINGS_EDITOR) },
        { .text = "Time (RTC) settings", .action = set_menu_next_mode, .arg = (void *) (MENU_MODE_RTC) },
        { .text = "Device information", .action = set_menu_next_mode, .arg = (void *) (MENU_MODE_CREDITS) },
        COMPONENT_CONTEXT_MENU_LIST_END,
    }
};

// Switch the browser between its two tabs. The list is loaded again by
// view_browser_init(), which sees that it is no longer valid.
static void browser_show_tab (menu_t *menu, bool folders) {
    if (folders == folders_tab) {
        return;
    }

    uint64_t began_ms = get_ticks_ms();
    carousel_art_reset();
    game_facts_reset();
    folders_ui_forget(); // the Folders list's kept text
    folder_peek_reset(); // and its panel's covers
    // Folder places are saved after a rest (folder_memory.h), not at every tab switch: it cost about 75 ms a time.

    if (folders_tab) {
        // Leaving Folders: remember where it was (a zip counts as its folder).
        if (menu->browser.archive) {
            path_pop(menu->browser.directory);
            menu->browser.archive = false;
        }
        if (folders_directory) {
            path_free(folders_directory);
        }
        folders_directory = path_clone(menu->browser.directory);
    }
    // Remember the entry this tab was on.
    snprintf(left_on[tab_slot()], sizeof(left_on[0]), "%s", (menu->browser.entry && !menu->browser.archive) ? menu->browser.entry->name : "");

    if (folders && !folders_tab) {
        games_list_park(menu);     // the Games list waits for the way back
    }
    bool kept = !folders && folders_tab && games_list_unpark(menu);

    folders_tab = folders;

    path_free(menu->browser.directory);
    if (folders && folders_directory) {
        menu->browser.directory = path_clone(folders_directory);
    } else if (folders) {
        menu->browser.directory = path_init(menu->storage_prefix, menu->settings.default_directory);
    } else {
        menu->browser.directory = path_init(menu->storage_prefix, "/"); // the Games tab lists its folders from the top of the card
    }
    if (!directory_exists(path_get(menu->browser.directory))) {
        path_free(menu->browser.directory);
        menu->browser.directory = path_init(menu->storage_prefix, "/");
    }

    menu->browser.valid = kept;     // a kept Games list needs no reading
    debugf("browser: switching to %s took %d ms%s\n", folders ? "Folders" : "Games", (int) (get_ticks_ms() - began_ms),
           kept ? " (Games list kept)" : "");
}

// Put the selection back on the entry this tab was left on, if it is in the list.
static void select_left_on (menu_t *menu) {
    const char *left = left_on[tab_slot()];
    for (int i = 0; left[0] && i < menu->browser.entries; i++) {
        if (strcmp(menu->browser.list[i].name, left) == 0) {
            menu->browser.selected = i;
            menu->browser.entry = &menu->browser.list[i];
            break;
        }
    }
}

// Switch the Games list between the Games, Homebrew and Retro tabs. The list
// stays; only what it shows changes, so nothing is read from the card.
static void browser_show_shelf (menu_t *menu, bool homebrew, bool retro, bool hacks) {
    if (homebrew == homebrew_tab && retro == retro_tab && hacks == hacks_tab) {
        return;
    }
    bool loaded = menu->browser.valid && !folders_tab;
    if (loaded) {
        carousel_art_reset();
        game_facts_reset();
        // folder places: saved after a rest, not at a tab switch
        snprintf(left_on[tab_slot()], sizeof(left_on[0]), "%s", menu->browser.entry ? menu->browser.entry->name : "");
    }
    homebrew_tab = homebrew;
    retro_tab = retro;
    hacks_tab = hacks;
    games_filter_shelf(menu, homebrew ? GAMES_SHELF_HOMEBREW : (retro ? GAMES_SHELF_RETRO : (hacks ? GAMES_SHELF_HACKS : GAMES_SHELF_NONE)), loaded);
    if (loaded) {
        select_left_on(menu);
    }
}

const char *carousel_side_count_name (int value) {
    return (value == SIDE_COUNT_ONE) ? "One Each Side" : (value == SIDE_COUNT_TWO) ? "Two Each Side" : "";
}

const char *carousel_cover_size_name (int value) {
    return (value == COVER_SIZE_SMALL) ? "Small" : (value == COVER_SIZE_NORMAL) ? "Normal" : (value == COVER_SIZE_LARGE) ? "Large" : "";
}

// The collection whose games are on the row (the Collections tab or a
// collection's own tab), or -1: for its theme (collection_theme.h).
int browser_collection_shown (void) {
    return (collections_tab && !folders_tab) ? collection_open : -1;
}

// Open a collection on the Collections tab (its number), or -1 to go back to the cards.
static void collection_show (menu_t *menu, int which) {
    carousel_art_reset();
    game_facts_reset();
    collections_ui_free();
    collection_open = which;
    games_filter_collection(menu, which, menu->browser.valid && !folders_tab);
}

// Switch to or from a collection's own tab (tabs.h): the Games list showing
// that one collection, with no cards to go back to.
static void browser_show_pinned (menu_t *menu, games_tab_t tab) {
    int id = tabs_pinned_collection(tab);
    const char *folder = tabs_pinned_folder(tab);
    if (tab == pinned_tab && (folder ? pinned_folder : (id < 0 || (collections_tab && collection_open == id)))) {
        return;
    }
    bool loaded = menu->browser.valid && !folders_tab;
    if (loaded && pinned_tab != GAMES_TAB_COUNT) {
        snprintf(left_on[tab_slot()], sizeof(left_on[0]), "%s", menu->browser.entry ? menu->browser.entry->name : "");
    }
    if (folder) {
        // A folder tab: the Games list showing one folder, like a shelf.
        if (collections_tab) {
            if (pinned_tab == GAMES_TAB_COUNT && loaded) {
                snprintf(left_on[3], sizeof(left_on[0]), "%s", menu->browser.entry ? menu->browser.entry->name : "");
            }
            collection_show(menu, -1);
            collections_ui_free();
            collections_tab = false;
        } else if (loaded) {
            carousel_art_reset();
            game_facts_reset();
            // folder places: saved after a rest, not at a tab switch
        }
        pinned_tab = tab;
        pinned_folder = true;
        games_filter_folder(menu, folder, loaded);
        if (loaded) {
            select_left_on(menu);
        }
    } else if (id >= 0) {
        pinned_folder = false;
        if (collections_tab && pinned_tab == GAMES_TAB_COUNT && loaded) {
            snprintf(left_on[3], sizeof(left_on[0]), "%s", menu->browser.entry ? menu->browser.entry->name : "");
        }
        collections_ui_free();
        pinned_tab = tab;
        collections_tab = true;
        collection_show(menu, id);
        if (loaded) {
            select_left_on(menu);
        }
    } else if (pinned_tab != GAMES_TAB_COUNT && pinned_folder) {
        pinned_tab = GAMES_TAB_COUNT;
        pinned_folder = false;
        if (loaded) {
            carousel_art_reset();
            game_facts_reset();
            // folder places: saved after a rest, not at a tab switch
        }
        games_filter_folder(menu, NULL, loaded);
        if (loaded) {
            select_left_on(menu);
        }
    } else if (pinned_tab != GAMES_TAB_COUNT) {
        pinned_tab = GAMES_TAB_COUNT;
        collection_show(menu, -1);
        collections_ui_free();
        collections_tab = false;
    }
}

// Switch to or from the Collections tab. The Games list stays.
static void browser_show_collections (menu_t *menu, bool on) {
    if (on == collections_tab || pinned_tab != GAMES_TAB_COUNT) {
        return;     // a collection's own tab is browser_show_pinned()'s
    }
    if (collection_open >= 0) {
        collection_show(menu, -1);
    }
    collections_ui_free();
    collections_tab = on;
}

// L or R: the tab before or after this one, in the player's order.
static void browser_step_tab (menu_t *menu, int direction) {
    games_tab_t here = here_tab();
    games_tab_t next = tabs_step(here, direction);
    if (next == here) {
        return;
    }
    sound_play_effect(SFX_TAB);
    tabs_open(menu, next);
    tabs_slide_begin(menu, direction); // the new tab's covers slide in from that side
    if (menu->next_mode == MENU_MODE_BROWSER) {
        view_browser_init(menu); // Games, Homebrew, Folders: the same screen with another list, or the same list on its shelf
    }
}

static void process (menu_t *menu) {
    if (simple_mode_take_left()) {
        tabs_open(menu, tabs_first());  // the ticked games' own tab went with Simple Mode
        if (menu->next_mode == MENU_MODE_BROWSER) {
            view_browser_init(menu);
        }
        return;
    }
    if (avatar_crop_process(menu)) {
        return;     // framing a profile picture on a cover (avatar_crop.h)
    }
    const char *crop_note = avatar_crop_take_note();
    if (crop_note) {
        note_show(crop_note);   // "Saved as ...", once the frame has closed
    }
    if (versions_screen_process(menu)) {
        return;     // the column of a game's versions
    }
    if (file_rename_process(menu)) {
        return;     // spelling a file's new name
    }
    if (dd_pair_process(menu)) {
        return;     // choosing a disk's cartridge
    }
    if (collection_theme_process(menu)) {
        return;     // the list of themes for a collection (collection_theme.h)
    }
    if (collection_edit_process(menu)) {
        return;     // putting a game in collections, naming one, or deleting one
    }
    if (ui_components_context_menu_process(menu, &card_menu)) {
        return;     // the Collections tab's card Options
    }
    if (folder_hint_process(menu)) {
        return;     // "Other folders on the card have games not shown here", until A
    }
    if (ui_components_context_menu_process(menu, menu->browser.archive ? &archive_context_menu : &entry_context_menu)) {
        return;
    }
    if (ui_components_context_menu_process(menu, &versions_menu)) {
        return;     // choosing which version of a game
    }
    if (ui_components_context_menu_process(menu, &hide_menu)) {
        return;     // hiding all versions or one
    }
    if (hide_count > 0) {
        // "Hide from the cover tabs?" is showing.
        if (menu->actions.enter) {
            hide_now(menu);
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back || menu->actions.options) {
            hide_count = 0;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }

    if (settings_context_menu.row_selected >= 0 && menu->actions.settings) menu->actions.back = true; // START again closes the START menu, like B
    if (ui_components_context_menu_process(menu, &settings_context_menu)) {
        return;
    }

    // The Collections tab: its row of cards, or a tap of B inside a collection to go back to them.
    if (cards_showing()) {
        switch (collections_ui_process(menu)) {
            case COLLECTIONS_UI_OPEN: collection_show(menu, collections_ui_selected()); break;
            case COLLECTIONS_UI_TAB_LEFT: browser_step_tab(menu, -1); break;
            case COLLECTIONS_UI_TAB_RIGHT: browser_step_tab(menu, 1); break;
            case COLLECTIONS_UI_SETTINGS:
                menu->next_mode = MENU_MODE_SETTINGS_EDITOR; // START opens Settings at once
                sound_play_effect(SFX_SETTING);
                break;
            case COLLECTIONS_UI_OPTIONS:
                card_menu_show();
                sound_play_effect(SFX_SETTING);
                break;
            default: break;
        }
        return;
    }
    if (collections_tab && pinned_tab == GAMES_TAB_COUNT && !folders_tab && collections_ui_back_tap()) {
        collection_show(menu, -1);
        sound_play_effect(SFX_EXIT);
        return;
    }

    controls_remap_tabs(menu, !folders_tab); // Games: left/right scroll the covers. Folders: up/down move down the list. L/R tabs, Z options
    int grid_rows = (!folders_tab && (cover_grid_on() || cover_shelf_on())) ? controls_grid_rows(menu) : 0; // a grid: up and down are a row, C-left and C-right a page; the shelf: a shelf
    if (!folders_tab && controls_consume_flip_request() && carousel_art_flip()) sound_play_effect(SFX_CURSOR); // up/down: turn the box over
    int filter_step = controls_consume_filter_step();
    if (!folders_tab && filter_step && games_filter_step(menu, filter_step)) sound_play_effect(SFX_CURSOR); // C-up/C-down: All, USA, Japan, Europe, 64DD, Hacks, Party
    if (!folders_tab) games_filter_party_check(menu); // a controller plugged in or out
    if (!folders_tab) games_filter_status_check(menu); // a game's status changed (here, or on Game info)

    int scroll_speed = menu->actions.go_fast ? 10 : 1;

    if (menu->browser.entries > 1) {
        int grid_to = cover_shelf_on()
            ? cover_grid_step_by(menu->browser.selected, menu->browser.entries, grid_rows, menu->settings.wrap_file_list_scrolling, COVER_SHELF_SPINES)
            : cover_grid_step(menu->browser.selected, menu->browser.entries, grid_rows, menu->settings.wrap_file_list_scrolling);
        if (grid_to != menu->browser.selected) {
            menu->browser.selected = grid_to;
            sound_play_effect(SFX_CURSOR);
        } else if (menu->actions.go_up) {
            menu->browser.selected -= scroll_speed;
            if (menu->settings.wrap_file_list_scrolling) {
                // Wrap around to end if we go past the beginning
                menu->browser.selected = (menu->browser.selected % menu->browser.entries + menu->browser.entries) % menu->browser.entries;
            } else {
                // Clamp to beginning
                if (menu->browser.selected < 0) {
                    menu->browser.selected = 0;
                }
            }
            sound_play_effect(SFX_CURSOR);
        } else if (menu->actions.go_down) {
            menu->browser.selected += scroll_speed;
            if (menu->settings.wrap_file_list_scrolling) {
                // Wrap around to beginning if we go past the end
                menu->browser.selected = menu->browser.selected % menu->browser.entries;
            } else {
                // Clamp to end
                if (menu->browser.selected >= menu->browser.entries) {
                    menu->browser.selected = menu->browser.entries - 1;
                }
            }
            sound_play_effect(SFX_CURSOR);
        }
        // Left alone: the covers drift on their own, the selection moving on silently (attract.h).
        int drift = folders_tab ? 0 : attract_frame(menu->browser.entries);
        if (drift) {
            menu->browser.selected = (menu->browser.selected + drift + menu->browser.entries) % menu->browser.entries;
        }
        menu->browser.entry = &menu->browser.list[menu->browser.selected];
    }

    if (menu->actions.enter && menu->browser.entry) {
        sound_play_effect(SFX_ENTER);
        switch (menu->browser.entry->type) {
            case ENTRY_TYPE_ARCHIVE:
                if (push_directory(menu, menu->browser.entry->name, true)) {
                    menu->browser.valid = false;
                    menu_show_error(
                        menu,
                        archive_entry_limit_exceeded
                            ? "Archive is too large for Jumper Pak\nUse a smaller archive or an Expansion Pak"
                            : archive_entry_precheck_failed
                                ? "Could not inspect archive safely\nTry another archive"
                            : "Couldn't open file archive"
                    );
                }
                break;
            case ENTRY_TYPE_ARCHIVED:
                menu->next_mode = MENU_MODE_EXTRACT_FILE;
                break;
            case ENTRY_TYPE_DIR:
                if (push_directory(menu, menu->browser.entry->name, false)) {
                    menu->browser.valid = false;
                    menu_show_error(
                        menu,
                        directory_entry_limit_exceeded
                            ? "Directory is too large for Jumper Pak\nUse an Expansion Pak"
                            : "Couldn't open next directory"
                    );
                }
                break;
            case ENTRY_TYPE_DISK:
                menu->next_mode = MENU_MODE_LOAD_DISK;
                break;
            case ENTRY_TYPE_EMULATOR:
                menu->next_mode = MENU_MODE_LOAD_EMULATOR;
                break;
            case ENTRY_TYPE_IMAGE:
                menu->next_mode = MENU_MODE_IMAGE_VIEWER;
                break;
            case ENTRY_TYPE_MUSIC:
                menu->next_mode = MENU_MODE_MUSIC_PLAYER;
                break;
            case ENTRY_TYPE_ROM:
                if (simple_mode_on() || !versions_open(menu, menu->browser.entry, true)) { // Simple Mode starts the cover's own file
                    menu->next_mode = MENU_MODE_LOAD_ROM;
                }
                break;
            case ENTRY_TYPE_ROM_CHEAT:
                menu->next_mode = MENU_MODE_FILE_INFO; // FIXME: Implement MENU_MODE_LOAD_ROM_CHEAT.
                break;
            case ENTRY_TYPE_ROM_PATCH:
                menu->next_mode = MENU_MODE_FILE_INFO; // FIXME: Implement MENU_MODE_LOAD_ROM_PATCH.
                break;
            case ENTRY_TYPE_TEXT:
                menu->text_viewer.return_mode = MENU_MODE_BROWSER;
                menu->text_viewer.content = NULL;
                menu->next_mode = MENU_MODE_TEXT_VIEWER;
                break;
            case ENTRY_TYPE_ROM_META:
                menu->next_mode = MENU_MODE_FILE_INFO; // FIXME: Implement MENU_MODE_LOAD_ROM_META.
                break;

            default:
                menu->next_mode = MENU_MODE_FILE_INFO;
                break;
        }
    } else if (menu->actions.back && folders_tab && !path_is_root(menu->browser.directory)) {
        if (pop_directory(menu)) {
            menu->browser.valid = false;
            menu_show_error(
                menu,
                directory_entry_limit_exceeded
                    ? "Directory is too large for Jumper Pak\nUse an Expansion Pak"
                    : "Couldn't open last directory"
            );
        }
        sound_play_effect(SFX_EXIT);
    } else if (menu->actions.options && menu->browser.entry) {
        if (folders_tab) games_list_drop(); // Folders' Z rows can change what the Games list holds (delete, rename, folders, marks)
        entry_menu_fill(menu); // "Random game" on the Games tab only; hiding as it suits the tab
        ui_components_context_menu_show(menu->browser.archive ? &archive_context_menu : &entry_context_menu);
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.settings) {
        menu->next_mode = MENU_MODE_SETTINGS_EDITOR; // START opens Settings at once; the stock START menu's screens are in Settings > Information
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.go_right) {
        browser_step_tab(menu, 1);
    } else if (menu->actions.go_left) {
        browser_step_tab(menu, -1);
    }
}

// --- Carousel prototype (step 1: placeholder boxes, no box art yet) ---
// Set to 0 to fall back to the stock file list.
#define BROWSER_CAROUSEL 1

#if BROWSER_CAROUSEL
// Look > Covers > Cover Size: the row drawn smaller or larger, its bottom
// edge kept where it is (the same gap above the title panel), so a larger row
// grows up into the room under the tab bar.
static float cover_size_k (void) {
    switch (options_get(OPTION_COVER_SIZE)) {
        case COVER_SIZE_SMALL: return 0.86f;
        case COVER_SIZE_LARGE: return 1.12f;
        default: return 1.0f;
    }
}
#define CAROUSEL_BOTTOM     260     // the middle cover's bottom edge, at every size
#define CAROUSEL_CENTER_W   ((int) (224 * cover_size_k()))
#define CAROUSEL_CENTER_H   ((int) (160 * cover_size_k()))
#define CAROUSEL_CENTER_Y   (CAROUSEL_BOTTOM - CAROUSEL_CENTER_H / 2)
#define CAROUSEL_SIDE_W     ((int) (144 * cover_size_k()))
#define CAROUSEL_SIDE_H     ((int) (104 * cover_size_k()))
#define CAROUSEL_GAP        ((int) (16 * cover_size_k()))

// Where the selected cover sits and how big it is: the middle one at the
// Cover Size in use, or a grid's (the versions column grows out of it).
void carousel_middle (int *center_x, int *center_y, int *w, int *h) {
    if (cover_grid_on()) {
        cover_grid_selected_place(center_x, center_y, w, h);
        return;
    }
    if (cover_shelf_on()) {
        cover_shelf_selected_place(center_x, center_y, w, h);
        return;
    }
    *center_x = DISPLAY_CENTER_X;
    *center_y = CAROUSEL_CENTER_Y;
    *w = CAROUSEL_CENTER_W;
    *h = CAROUSEL_CENTER_H;
}
#define CAROUSEL_ANGLED_W   (0.80f) // Angled Side Covers: a side cover's width when turned away...
#define CAROUSEL_ANGLED_FAR (0.90f) // ...and the height of its far edge, against the near one
#define CAROUSEL_SIDE_BOX_YAW (40.0f) // 3D Side Covers with Angled Side Covers on: degrees each box turns toward the middle

static const char *carousel_type_label (entry_type_t type) {
    switch (type) {
        case ENTRY_TYPE_DIR: return "FOLDER";
        case ENTRY_TYPE_ROM: return "N64";
        case ENTRY_TYPE_DISK: return "64DD";
        case ENTRY_TYPE_EMULATOR: return "EMU";
        case ENTRY_TYPE_ARCHIVE: return "ZIP";
        default: return "FILE";
    }
}

// Plain-language kind of entry, for the line under the title.
static const char *carousel_kind_label (entry_type_t type) {
    switch (type) {
        case ENTRY_TYPE_DIR: return "Folder";
        case ENTRY_TYPE_ROM: return "Nintendo 64 game";
        case ENTRY_TYPE_DISK: return "64DD disk";
        case ENTRY_TYPE_EMULATOR: return "Game for an emulator";
        case ENTRY_TYPE_ARCHIVE: return "Zip archive";
        case ENTRY_TYPE_IMAGE: return "Picture";
        case ENTRY_TYPE_MUSIC: return "Music";
        case ENTRY_TYPE_TEXT: return "Text";
        default: return "File";
    }
}

// Hollow frame: four thin bars, so whatever is behind stays visible. With
// Selection Marker on Corners, only a bracket at each corner.
static void carousel_ring (int x0, int y0, int x1, int y1, int thickness, color_t color) {
    rdpq_set_mode_fill(color);
    if (options_get(OPTION_SELECTION) == SELECTION_CORNERS) {
        int arm = ((x1 - x0) < (y1 - y0) ? (x1 - x0) : (y1 - y0)) / 7;    // each bracket's arms, along its two sides
        thickness += 1;                                                     // a little bolder, as there is less of it
        rdpq_fill_rectangle(x0, y0, x0 + arm, y0 + thickness);              // top left
        rdpq_fill_rectangle(x0, y0 + thickness, x0 + thickness, y0 + arm);
        rdpq_fill_rectangle(x1 - arm, y0, x1, y0 + thickness);              // top right
        rdpq_fill_rectangle(x1 - thickness, y0 + thickness, x1, y0 + arm);
        rdpq_fill_rectangle(x0, y1 - thickness, x0 + arm, y1);              // bottom left
        rdpq_fill_rectangle(x0, y1 - arm, x0 + thickness, y1 - thickness);
        rdpq_fill_rectangle(x1 - arm, y1 - thickness, x1, y1);              // bottom right
        rdpq_fill_rectangle(x1 - thickness, y1 - arm, x1, y1 - thickness);
        return;
    }
    rdpq_fill_rectangle(x0, y0, x1, y0 + thickness);
    rdpq_fill_rectangle(x0, y1 - thickness, x1, y1);
    rdpq_fill_rectangle(x0, y0 + thickness, x0 + thickness, y1 - thickness);
    rdpq_fill_rectangle(x1 - thickness, y0 + thickness, x1, y1 - thickness);
}

static float carousel_lerp (float a, float b, float t) {
    return a + (b - a) * t;
}

// Where the covers and the ring were drawn this frame, for the fade-in, which
// darkens only the parts of the screen that have something on them.
typedef struct { int x0, y0, x1, y1; } carousel_box_t;
static carousel_box_t drawn_covers[8];
static int drawn_count = 0;
static carousel_box_t drawn_center;     // the ring and the cover inside it
static bool drawn_moving = false;       // covers are sliding: their places overlap the ring's

// The fade-in's darkness for the next carousel_draw() only (0 = none). Covers
// that have their art are then drawn darkened, which is free, and left out of
// the places handed to the fade; only covers still without art, and their
// text, are darkened the costly way.
static int carousel_dark = 0;

static color_t carousel_dimmed (color_t c, int bright) {
    return RGBA32(c.r * bright / 255, c.g * bright / 255, c.b * bright / 255, c.a);
}

static void carousel_box_add (carousel_box_t *box, int x0, int y0, int x1, int y1) {
    if (x0 < box->x0) box->x0 = x0;
    if (y0 < box->y0) box->y0 = y0;
    if (x1 > box->x1) box->x1 = x1;
    if (y1 > box->y1) box->y1 = y1;
}

// Hand the fade the parts the covers take up; none overlap.
static void carousel_fade_rects (void (*rect) (int, int, int, int)) {
    if (drawn_moving) {
        carousel_box_t all = drawn_center;
        for (int i = 0; i < drawn_count; i++) {
            carousel_box_add(&all, drawn_covers[i].x0, drawn_covers[i].y0, drawn_covers[i].x1, drawn_covers[i].y1);
        }
        rect(all.x0, all.y0, all.x1, all.y1);
        return;
    }
    rect(drawn_center.x0, drawn_center.y0, drawn_center.x1, drawn_center.y1);
    for (int i = 0; i < drawn_count; i++) {
        rect(drawn_covers[i].x0, drawn_covers[i].y0, drawn_covers[i].x1, drawn_covers[i].y1);
    }
}

#define RING_SHAPE_MS   (180)   // how long the ring takes to change shape

// Shrink a cover's box to the shape of its art, keeping its middle.
static void carousel_fit_to_art (menu_t *menu, int index, int *w, int *h) {
    float aspect;
    if (!carousel_art_aspect(menu, index, &aspect) || aspect <= 0.0f) {
        const cover_list_t *covers = cover_list_current(menu);
        if (index < 0 || index >= covers->entries || covers->list[index].type != ENTRY_TYPE_EMULATOR) {
            return;
        }
        aspect = retro_aspect(retro_system(covers->list[index].name));  // an emulator game's box, until its picture arrives
    }
    if ((float) *w / *h > aspect) {
        *w = (int) (*h * aspect);
    } else {
        *h = (int) (*w / aspect);
    }
}

// A plain cover turned away (Angled Side Covers), for a game with no art yet.
static void carousel_angled_box (int x0, int y0, int w, int h, float left, float right, color_t color, int alpha) {
    float cy = y0 + h / 2.0f;
    float tl[2] = { x0, cy - h * left / 2.0f };
    float tr[2] = { x0 + w, cy - h * right / 2.0f };
    float br[2] = { x0 + w, cy + h * right / 2.0f };
    float bl[2] = { x0, cy + h * left / 2.0f };
    rdpq_mode_push();
    rdpq_set_mode_standard();
    rdpq_set_prim_color(RGBA32(color.r, color.g, color.b, alpha));
    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
    if (alpha < 255) {
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
    }
    rdpq_triangle(&TRIFMT_FILL, tl, tr, br);
    rdpq_triangle(&TRIFMT_FILL, tl, br, bl);
    rdpq_mode_pop();
}

// The ring's size: the selected cover's shape, eased so it changes smoothly.
static void carousel_ring_size (menu_t *menu, int selected, int *w, int *h) {
    static float ring_w = -1.0f, ring_h;
    static uint64_t last_ms = 0;
    uint64_t now = get_ticks_ms();

    int target_w = CAROUSEL_CENTER_W, target_h = CAROUSEL_CENTER_H;
    carousel_fit_to_art(menu, selected, &target_w, &target_h);

    if (ring_w < 0.0f || (now - last_ms) > 500) {
        ring_w = target_w; ring_h = target_h;   // first frame on this screen: no easing
    } else {
        float step = (float) (now - last_ms) / RING_SHAPE_MS;
        if (step > 1.0f) step = 1.0f;
        ring_w = carousel_lerp(ring_w, target_w, step);
        ring_h = carousel_lerp(ring_h, target_h, step);
    }
    last_ms = now;
    *w = (int) (ring_w + 0.5f);
    *h = (int) (ring_h + 0.5f);
}

#define RING_FADE_MS    (250)   // how long the ring takes to change to a new cover's color

#define RING_WAIT_MS    (400)   // how long the ring waits for a cover's color before settling for the accent

// The ring's color: the selected cover's own color when Tint Ring From Art is
// Everywhere, else the accent color; it fades from one to the next instead
// of jumping. While a cover's art is still on its way the ring keeps the
// color it has (so it does not flash the accent color between two covers),
// and when the screen has only just appeared it is not drawn at all for a
// moment (`*hide`), so it does not show the accent first and then change.
static color_t carousel_ring_color (menu_t *menu, int selected, color_t accent, bool *hide) {
    static float r = -1.0f, g, b;
    static uint64_t last_ms = 0;
    static uint64_t appeared_ms = 0;
    static bool settled = false;    // the ring has had a real color since the screen appeared
    uint64_t now = get_ticks_ms();
    *hide = false;

    if (r < 0.0f || (now - last_ms) > 500) {
        appeared_ms = now;          // first frame on this screen
        settled = false;
    }

    color_t target = accent;
    art_tint_state_t state = art_tint_on_covers() ? carousel_art_tint_state(menu, selected, &target) : ART_TINT_NONE;
    if (state == ART_TINT_PENDING && (now - appeared_ms) < RING_WAIT_MS * (settled ? 4 : 1)) {
        last_ms = now;
        if (!settled) {
            *hide = true;           // nothing to show yet
            return accent;
        }
        return RGBA32((int) r, (int) g, (int) b, 0xFF);    // keep the color it has
    }
    if (state == ART_TINT_PENDING) {
        target = accent;            // waited long enough
    }

    if (!settled) {
        r = target.r; g = target.g; b = target.b;   // its first color: no fade
        settled = true;
    } else {
        float step = (float) (now - last_ms) / RING_FADE_MS;
        if (step > 1.0f) step = 1.0f;
        r = carousel_lerp(r, target.r, step);
        g = carousel_lerp(g, target.g, step);
        b = carousel_lerp(b, target.b, step);
    }
    if (state != ART_TINT_PENDING) {
        appeared_ms = now;          // the wait for the next cover's color starts from the last one known
    }
    last_ms = now;
    return RGBA32((int) r, (int) g, (int) b, 0xFF);
}

#define CAROUSEL_SLIDE_MS   160     // how long a slide takes
#define CAROUSEL_TAB_SLIDE_PX   200 // how far to the side a newly opened tab's covers start
#define CAROUSEL_RAPID_MS   120     // moves closer together than this snap instead of sliding

static int slide_selected = -1;
static entry_t *slide_list = NULL;
static int slide_entries = 0;
static int slide_dir = 0;
static uint64_t slide_start_ms = 0;
static uint64_t slide_last_move_ms = 0;

// How far the covers still have to travel, in cover positions: +1 or -1 at
// the start of a slide, 0 at rest. Timed by the clock, not by frames, so it
// takes the same time at 50 and 60 Hz.
// Showy (animations.h): the cover you land on grows into place, running a
// little past its size and back. Not while a direction is held.
#define CAROUSEL_POP_MS     (280)
#define CAROUSEL_BACK_MS    (300)   // back from Game info: the cover flies into its place
#define CAROUSEL_POP_FROM   (0.88f)
static uint64_t landed_ms = 0;

static float carousel_pop (void) {
    float t = landed_ms ? animations_progress(landed_ms, CAROUSEL_POP_MS) : 1.0f;
    return (t >= 1.0f) ? 1.0f : CAROUSEL_POP_FROM + (1.0f - CAROUSEL_POP_FROM) * animations_ease_back(t);
}

static float carousel_slide (menu_t *menu) {
    const cover_list_t *covers = cover_list_current(menu);
    uint64_t now = get_ticks_ms();
    int selected = covers->selected;
    bool same_folder = (covers->list == slide_list) && (covers->entries == slide_entries);

    // Attract mode: the covers drift on their own, or ease back into place once woken (attract.h).
    float drifting = attract_slide();
    if (drifting != 0.0f || attract_running()) {
        if (same_folder && slide_selected >= 0 && selected != slide_selected) {
            int delta = selected - slide_selected;
            if (covers->entries > 2 && (delta == covers->entries - 1 || delta == 1 - covers->entries)) {
                delta = -delta;     // round the end of the row
            }
            animations_note_direction(delta);   // the name slides in from that side (Showy)
        }
        slide_list = covers->list;
        slide_entries = covers->entries;
        slide_selected = selected;
        slide_dir = 0;
        landed_ms = 0;
        return drifting;
    }

    if (!same_folder || slide_selected < 0) {
        slide_dir = 0;
    } else if (selected != slide_selected) {
        int delta = selected - slide_selected;
        bool rapid = (now - slide_last_move_ms) < CAROUSEL_RAPID_MS;
        // Wrapping from the last item to the first still counts as "next".
        if (menu->settings.wrap_file_list_scrolling && covers->entries > 2 && (delta == covers->entries - 1 || delta == 1 - covers->entries)) {
            delta = -delta;
        }
        animations_note_direction(delta);       // the name slides in from this side (Showy)
        landed_ms = rapid ? 0 : now;
        if (features_enabled(FEATURE_CAROUSEL_ANIMATION) && !rapid) {
            slide_dir = (delta > 0) ? 1 : -1;
            slide_start_ms = now;
        } else {
            slide_dir = 0; // holding the direction or fast scroll: keep up, don't slide
        }
        slide_last_move_ms = now;
    }

    slide_list = covers->list;
    slide_entries = covers->entries;
    slide_selected = selected;

    if (slide_dir == 0) {
        return 0.0f;
    }

    float progress = (float) (now - slide_start_ms) / CAROUSEL_SLIDE_MS;
    if (progress >= 1.0f) {
        slide_dir = 0;
        return 0.0f;
    }

    float remaining = (1.0f - progress) * (1.0f - progress); // fast at first, easing into place
    return slide_dir * remaining;
}

static void carousel_panel_draw (menu_t *menu);

// Not static: the Recent tab draws its covers with this too (see carousel.h).
void carousel_draw (menu_t *menu) {
    const theme_t *t = theme_get();
    const cover_list_t *covers = cover_list_current(menu);
    if (covers->entries <= 0 || covers->selected < 0 || covers->selected >= covers->entries) {
        return;
    }
    if (cover_grid_on()) {
        // A grid of covers (cover_grid.h), drawn darkened during the fade-in: nothing is left for the fade to darken.
        cover_deal_skip(menu);
        cover_grid_draw(menu, 255 - carousel_dark);
        carousel_dark = 0;
        drawn_count = 0;
        drawn_moving = false;
        drawn_center = (carousel_box_t) { 10000, 10000, -10000, -10000 };
        carousel_panel_draw(menu);
        return;
    }
    if (cover_shelf_on()) {
        // The shelf (cover_shelf.h): the pulled-out box and its facts stand in for the title panel.
        cover_shelf_draw(menu, 255 - carousel_dark);
        carousel_dark = 0;
        drawn_count = 0;
        drawn_moving = false;
        drawn_center = (carousel_box_t) { 10000, 10000, -10000, -10000 };
        return;
    }
    cover_deal_start(menu); // the first time: the covers will deal in, and back from a game its cover is selected (cover_deal.h)
    covers = cover_list_current(menu);
    const int screen_w = (int) display_get_width();
    const int cx = screen_w / 2;
    const bool side_covers = features_enabled(FEATURE_SIDE_COVERS);
    const bool see_through = features_enabled(FEATURE_SEE_THROUGH_COVERS);
    const bool angled = side_covers && features_enabled(FEATURE_ANGLED_COVERS);


    drawn_count = 0;
    drawn_center = (carousel_box_t) { 10000, 10000, -10000, -10000 };

    const float slide = carousel_slide(menu);
    const float pop = carousel_pop();
    // Showy: back from Game info, the cover flies from there into its place.
    static uint64_t back_since = 0;
    static int back_from[4];
    if (animations_cover_take(menu->mode, back_from)) {
        back_since = get_ticks_ms();
    }
    const float back = back_since ? animations_progress(back_since, CAROUSEL_BACK_MS) : 1.0f;
    const int tab_shift = (int) (tabs_slide() * CAROUSEL_TAB_SLIDE_PX); // just switched tab: the whole row comes in from the side
    // The menu has just started: the covers deal themselves in, once their art is in (cover_deal.h).
    int with_art = 0;
    float art_shape_now;
    for (int offset = -3; offset <= 3; offset++) {
        int i = cover_list_neighbor(menu, offset);
        if (i >= 0 && (offset == 0 || side_covers) && carousel_art_aspect(menu, i, &art_shape_now)) {
            if (offset >= -2 && offset <= 2) {
                with_art++;
            }
            if (cover_deal_running()) {
                color_t tint_now;
                carousel_art_tint_state(menu, i, &tint_now);    // worked out as its art arrives, not on its first frame in the deal
            }
        }
    }
    cover_deal_frame(carousel_art_aspect(menu, covers->selected, &art_shape_now), with_art, intro_fade_dark() == 0);
    const bool dealing = cover_deal_running();
    drawn_moving = (slide != 0.0f) || (tab_shift != 0);    // not the deal: its covers keep the cheap fade they have at rest
    const int bright = drawn_moving ? 255 : (255 - carousel_dark); // while covers slide, the fade darkens the whole row at once
    carousel_dark = 0;
    bool center_dimmed = false;
    // Look > Sides & 3D > Side Covers: Two each side shrinks them until two fit
    // beside the middle cover inside the safe area (one each side is all that
    // fits at their usual size; the next would cross the screen's edge).
    float side_k = 1.0f;
    if (side_covers && options_get(OPTION_SIDE_COUNT) == SIDE_COUNT_TWO) {
        int room = (DISPLAY_CENTER_X - VISIBLE_AREA_X0) - CAROUSEL_CENTER_W / 2 - 2 * CAROUSEL_GAP;
        float usual = angled ? CAROUSEL_SIDE_W * CAROUSEL_ANGLED_W : CAROUSEL_SIDE_W;
        side_k = fminf(1.0f, (room / 2.0f) / usual);
    }
    const int side_w = (int) ((angled ? CAROUSEL_SIDE_W * CAROUSEL_ANGLED_W : CAROUSEL_SIDE_W) * side_k); // turned covers take less room
    const int first = CAROUSEL_CENTER_W / 2 + CAROUSEL_GAP + side_w / 2;
    const int step = side_w + CAROUSEL_GAP;
    bool clip_on = false;       // the selected game's clip is in its cover's place (cover_clip.h)
    int clip_w = 0, clip_h = 0;

    // Draw outer covers first so the center one sits on top. While sliding,
    // every cover sits a fraction of a position away from where it will rest.
    for (int dist = 3; dist >= 0; dist--) {
        for (int sign = -1; sign <= 1; sign += 2) {
            if (dist == 0 && sign == 1) {
                continue; // center is drawn once
            }
            int offset = dist * sign;
            int i = cover_list_neighbor(menu, offset); // with Wrap File List on, the last game sits left of the first
            if (i < 0) {
                continue;
            }

            float pos = offset + slide;         // 0 = center, +1/-1 = next to it, ...
            float away = fabsf(pos);
            bool resting_center = (offset == 0) && (slide == 0.0f);

            // Solid in the center, more see-through the further out, so the
            // themed background shows through. Without side covers a cover
            // simply fades out as it leaves the center.
            float alpha;
            if (side_covers && !see_through) {
                // Solid side covers; they still fade out as they leave the row.
                alpha = (away < 2.0f) ? 255.0f : carousel_lerp(255.0f, 0.0f, away - 2.0f);
            } else if (side_covers) {
                if (away < 1.0f) alpha = carousel_lerp(255.0f, 176.0f, away);
                else if (away < 2.0f) alpha = carousel_lerp(176.0f, 112.0f, away - 1.0f);
                else alpha = carousel_lerp(112.0f, 0.0f, away - 2.0f);
            } else {
                alpha = carousel_lerp(255.0f, 0.0f, away);
            }
            if (alpha <= 0.0f) {
                continue;
            }
            int deal_dx = 0, deal_dy = 0;
            float deal_scale = 1.0f, deal_alpha = 1.0f;
            if (dealing && !cover_deal_place(offset, &deal_dx, &deal_dy, &deal_scale, &deal_alpha)) {
                continue; // not dealt in yet
            }
            if (offset == 0 && versions_screen_active()) {
                continue; // the versions column's flat cover is landing here; the box opens out from it once it has
            }
            alpha *= deal_alpha;

            // Size shrinks from the center size to the side size over the first position.
            float grow = (away < 1.0f) ? (1.0f - away) : 0.0f;
            int w = (int) carousel_lerp(CAROUSEL_SIDE_W * side_k, CAROUSEL_CENTER_W, grow);
            int h = (int) carousel_lerp(CAROUSEL_SIDE_H * side_k, CAROUSEL_CENTER_H, grow);
            carousel_fit_to_art(menu, i, &w, &h); // a tall Japanese box is drawn tall, without bars at its sides
            if (offset == 0) {
                w = (int) (w * pop * deal_scale);
                h = (int) (h * pop * deal_scale);
            }

            // Angled Side Covers: a cover turns away as it leaves the center,
            // its far edge (toward the screen's side) shorter than its near one.
            float turn = angled ? ((away < 1.0f) ? away : 1.0f) : 0.0f;
            float far = carousel_lerp(1.0f, CAROUSEL_ANGLED_FAR, turn);
            const int box_w = w;    // 3D Side Covers: a box narrows itself as it turns
            w = (int) (w * carousel_lerp(1.0f, CAROUSEL_ANGLED_W, turn));

            // Horizontal center of this cover.
            float mid = (away < 1.0f) ? (pos * first) : ((pos < 0.0f ? -1.0f : 1.0f) * (first + (away - 1.0f) * step));
            int x0 = cx + tab_shift + (int) mid - w / 2;
            int y0 = CAROUSEL_CENTER_Y - h / 2;
            // Box Hover's float: the side covers bob too, each in its own time,
            // less and less toward the middle, where the 3D Box has its own.
            // In 1-pixel steps for art, 2 for a cover showing text (which
            // would shimmer on 240p).
            float art_shape;
            float lift = box_motion_side_lift(i, (away < 1.0f) ? away : 1.0f);
            y0 += carousel_art_aspect(menu, i, &art_shape) ? (int) lroundf(lift) : ((int) lroundf(lift / 2.0f)) * 2;
            if (offset == 0 && slide == 0.0f) {
                animations_cover_note(menu->mode, x0, y0, x0 + w, y0 + h);    // where Game info's cover flies from (and back to)
                if (back < 1.0f) {
                    float e = animations_ease_out(back);
                    int from_w = back_from[2] - back_from[0], from_h = back_from[3] - back_from[1];
                    x0 = back_from[0] + (int) ((x0 - back_from[0]) * e);
                    y0 = back_from[1] + (int) ((y0 - back_from[1]) * e);
                    w = from_w + (int) ((w - from_w) * e);
                    h = from_h + (int) ((h - from_h) * e);
                }
            }
            if (dealing) {
                if (x0 < 0 || (x0 + w) > screen_w) {
                    continue; // off the edge at rest too: never dealt in
                }
                float back_turn;
                if (offset == 0 && cover_deal_back(x0, y0, w, h, &back_turn)) {
                    continue; // back from a game: its cartridge is in the middle
                }
                carousel_art_turn(offset == 0 ? back_turn : 0.0f);  // then the cover comes round in its place
                x0 += deal_dx;
                y0 += deal_dy;
                x0 = (x0 < 0) ? 0 : ((x0 + w > screen_w) ? screen_w - w : x0); // dealt in from the screen's edge, not past it
            }
            if (attract_running() || attract_slide() != 0.0f) {
                // Attract mode: a cover crosses the screen's edge, fading as it goes, so the
                // next one is already coming in (at rest a cover is drawn only when all of it shows).
                if (x0 >= screen_w || (x0 + w) <= 0) {
                    continue;
                }
                float inside = fminf((float) (screen_w - x0), (float) (x0 + w)) / (float) w;
                alpha *= (inside < 1.0f) ? inside : 1.0f;
                if (alpha < 1.0f) {
                    continue;
                }
            } else if (x0 < 0 || (x0 + w) > screen_w) {
                continue; // still off the edge of the screen
            }
            // During the fade-in a cover with its art is drawn already
            // darkened; one without (text on a plain box) is handed to the
            // fade to darken afterwards.
            float has_art_shape;
            bool dim_here = (bright < 255) && carousel_art_aspect(menu, i, &has_art_shape)
                && !(resting_center && carousel_art_flip_width() < 1.0f);
            int cover_bright = dim_here ? bright : 255;
            color_t panel = carousel_dimmed(t->panel, cover_bright);
            if (dim_here) {
                if (offset == 0) center_dimmed = true;
            } else if (offset == 0) {
                carousel_box_add(&drawn_center, x0, y0, x0 + w, y0 + h);
            } else if (drawn_count < 8) {
                drawn_covers[drawn_count++] = (carousel_box_t) { x0, y0, x0 + w, y0 + h };
            }
            carousel_art_brightness(cover_bright);

            // Attract mode: the game passing the middle plays its clip as it goes, flat on its cover.
            const bool attract_clip = (offset == 0) && attract_running() && back >= 1.0f && cover_clip_frame(menu, i) < 1.0f;

            // 3D Side Covers: every cover but the selected one at rest is a box
            // too, turned to face the middle with Angled Side Covers on. A cover
            // sliding into the middle turns round to the selected box's angle.
            if (!resting_center && !attract_clip) {
                float edge_turn = (away < 1.0f) ? away : 1.0f;
                float side_yaw = angled ? ((pos < 0.0f) ? -CAROUSEL_SIDE_BOX_YAW : CAROUSEL_SIDE_BOX_YAW) : CAROUSEL_BOX_YAW;
                float yaw = carousel_lerp(CAROUSEL_BOX_YAW, side_yaw, edge_turn);
                int bx0 = x0 + w / 2 - box_w / 2;
                if (carousel_art_draw_side_box(menu, i, bx0, y0, box_w, h, yaw, (int) alpha)) {
                    carousel_art_brightness(255);
                    continue;
                }
            }

            if (turn > 0.0f && !attract_clip) {
                float left = (pos < 0.0f) ? far : 1.0f;
                float right = (pos < 0.0f) ? 1.0f : far;
                if (!carousel_art_draw_angled(menu, i, x0, y0, w, h, left, right, (int) alpha)) {
                    carousel_angled_box(x0, y0, w, h, left, right, panel, (int) alpha); // no art yet: a plain box, no text
                }
                carousel_art_brightness(255);
                continue;
            }

            // Rested 2 seconds: the game's clip in the cover's place, the cover fading out over it.
            if (((resting_center && !drawn_moving) || attract_clip) && back >= 1.0f && carousel_art_flip_width() >= 1.0f) {
                float cover_left = cover_clip_frame(menu, i);
                // With 3D Box on, on the box's front, with its depth, hover and lean.
                if (cover_left < 1.0f && !attract_clip && features_enabled(FEATURE_BOX_3D) && carousel_art_draw_box_clip(menu, i, x0, y0, w, h, cover_left)) {
                    carousel_art_brightness(255);
                    continue;
                }
                // Flat: in the cover's box, or for a tall (Japanese) box in the usual
                // wide cover's size, so the clip isn't small.
                int clip_x0 = x0, clip_y0 = y0, clip_bw = w, clip_bh = h;
                if (h > w) {
                    clip_bw = CAROUSEL_CENTER_W;
                    clip_bh = CAROUSEL_CENTER_H;
                    clip_x0 = x0 + (w - clip_bw) / 2;
                    clip_y0 = y0 + (h - clip_bh) / 2;
                }
                cover_left = (cover_left < 1.0f) ? cover_clip_draw(menu, i, clip_x0, clip_y0, clip_bw, clip_bh, &clip_w, &clip_h, attract_clip) : 1.0f;
                if (cover_left < 1.0f) {
                    clip_on = true;
                    if (cover_left > 0.0f) {
                        carousel_art_draw(menu, i, x0, y0, w, h, (int) (cover_left * 255.0f), true);
                    }
                    carousel_art_brightness(255);
                    continue;
                }
            }

            if (resting_center && features_enabled(FEATURE_BOX_3D) && carousel_art_draw_box(menu, i, x0, y0, w, h)) {
                carousel_art_brightness(255);
                continue; // 3D Box: the cover as a box with depth
            }
            if (alpha >= 255.0f) {
                // While the box turns over, the cover is squashed sideways.
                int fw = resting_center ? (int) (w * carousel_art_flip_width()) : w;
                int fx0 = x0 + (w - fw) / 2;
                if (!carousel_art_cutout(menu, i)) {   // a cartridge stands on its own, without a box behind it
                    rdpq_set_mode_fill(panel);
                    rdpq_fill_rectangle(fx0, y0, fx0 + fw, y0 + h);
                }
                if (carousel_art_draw(menu, i, fx0, y0, fw, h, 255, resting_center)) {
                    carousel_art_brightness(255);
                    continue; // box art replaces the placeholder text
                }
            } else {
                if (!carousel_art_cutout(menu, i)) {
                    rdpq_set_mode_standard();
                    rdpq_set_prim_color(RGBA32(panel.r, panel.g, panel.b, (int) alpha));
                    rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
                    rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
                    rdpq_fill_rectangle(x0, y0, x0 + w, y0 + h);
                }
                if (carousel_art_draw(menu, i, x0, y0, w, h, (int) alpha, false)) {
                    carousel_art_brightness(255);
                    continue; // box art replaces the placeholder text
                }
            }
            carousel_art_brightness(255);

            // Text can't fade, so a cover that is fading out loses its text early.
            if (!side_covers && away >= 0.5f) {
                continue;
            }
            // Too small for its text: a cover flying back from Game info's top or
            // bottom label is about 22 px tall, and rdpq stops the menu on a text
            // box of negative height (a player's 4MB console, 2026-11-15).
            if (w < 40 || h < 40 + 20 || x0 < 0 || (x0 + w) > screen_w) {
                continue;   // ... or partly off the screen (attract mode)
            }

            entry_t *e = &covers->list[i];

            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = w - 16,
                .wrap = WRAP_ELLIPSES,
                .style_id = STL_GRAY,
            }, FNT_DEFAULT, x0 + 8, y0 + 18, "%s", (e->type == ENTRY_TYPE_EMULATOR) ? retro_short_name(retro_system(e->name)) : carousel_type_label(e->type));

            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = w - 16,
                .height = h - 40,
                .wrap = WRAP_WORD,
            }, FNT_DEFAULT, x0 + 8, y0 + 44, "%s", display_name(e));
        }
    }

    carousel_art_turn(0.0f);    // the welcome back's turn is for the middle cover only, this frame

    // The selection ring stays put in the center; covers slide through it.
    // It takes the selected cover's shape, changing smoothly between a wide
    // box and a tall one.
    int ring_w, ring_h;
    carousel_ring_size(menu, covers->selected, &ring_w, &ring_h);
    if (clip_on) {
        ring_w = clip_w;    // round the clip, not the cover it took the place of
        ring_h = clip_h;
    }
    ring_w = (int) (ring_w * pop);
    ring_h = (int) (ring_h * pop);
    bool ring_hidden;
    color_t ring_color = carousel_ring_color(menu, covers->selected, t->accent, &ring_hidden);
    ring_hidden = ring_hidden || (back < 1.0f) || cover_deal_hides_ring() || attract_running() || attract_slide() != 0.0f;    // the cover is still flying back into it, or being dealt in
    // Corner brackets stand a little further above and below the cover than the ring.
    const int ring_pad_y = (options_get(OPTION_SELECTION) == SELECTION_CORNERS) ? 9 : 5;
    if (!ring_hidden && options_get(OPTION_SELECTION) != SELECTION_OFF) {
        carousel_ring(
            cx - ring_w / 2 - 5, CAROUSEL_CENTER_Y - ring_h / 2 - ring_pad_y,
            cx + ring_w / 2 + 5, CAROUSEL_CENTER_Y + ring_h / 2 + ring_pad_y,
            3, carousel_dimmed(ring_color, center_dimmed ? bright : 255)
        );
    }
    if (!center_dimmed) {
        carousel_box_add(&drawn_center, cx - ring_w / 2 - 5, CAROUSEL_CENTER_Y - ring_h / 2 - ring_pad_y, cx + ring_w / 2 + 5, CAROUSEL_CENTER_Y + ring_h / 2 + ring_pad_y);
    }

    // Safe mode reminder, centered between the tabs and the cover.
    if (safe_mode_active()) {
        int top = GAMES_UI_TOPBAR_BOTTOM;
        int bottom = CAROUSEL_CENTER_Y - CAROUSEL_CENTER_H / 2 - 5;
        rdpq_text_print(&(rdpq_textparms_t) {
            .width = screen_w,
            .height = bottom - top,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .style_id = STL_ORANGE,
        }, FNT_DEFAULT, 0, top, "Safe Mode");
    }

    carousel_panel_draw(menu);
}

// Title panel and position bar under the covers.
static void carousel_panel_draw (menu_t *menu) {
    const cover_list_t *covers = cover_list_current(menu);
    entry_t *selected_entry = &covers->list[covers->selected];
    const char *title = display_name(selected_entry);
    // Sorted by developer or date: the line under the name starts with which, ahead of the badges.
    const char *detail = (covers->list == menu->browser.list) ? sort_order_detail(menu->browser.directory, selected_entry) : NULL;
    // Game Versions: Grouped. A cover standing for several files says how many.
    int versions = (covers->list == menu->browser.list) ? games_filter_versions(menu, selected_entry) : 1;
    static char lead_text[64];
    if (versions > 1) {
        if (detail) {
            snprintf(lead_text, sizeof(lead_text), "%s  %d versions", detail, versions);
        } else {
            snprintf(lead_text, sizeof(lead_text), "%d versions", versions);
        }
    }
    const char *lead = (versions > 1) ? lead_text : detail;
    bool hack = (covers->list == menu->browser.list) && games_filter_is_hack(selected_entry); // a changed copy of another game
    if (covers->list != menu->browser.list) { // Recent and Favorites: ask the Games list by path
        path_t *selected_path = covers->path(menu, covers->selected);
        hack = games_filter_is_hack_path(menu, path_get(selected_path));
        path_free(selected_path);
    }
    // First seen in the last 30 days (game_index_added_days()): a New badge.
    // A cover standing for several versions is as new as its newest.
    bool is_new = false;
    if (selected_entry->type == ENTRY_TYPE_ROM) {
        int days = -1;
        if (versions > 1) {
            entry_t *group[VERSIONS_MAX];   // not version_entries: the open version list uses those
            int n = games_filter_version_list(menu, selected_entry, group, VERSIONS_MAX);
            for (int i = 0; i < n; i++) {
                path_t *path = path_clone_push(menu->browser.directory, group[i]->name);
                int d = game_index_added_days(path_get(path), group[i]->size);
                path_free(path);
                if (d >= 0 && (days < 0 || d < days)) {
                    days = d;
                }
            }
            if (sort_order_current() == SORT_RECENTLY_ADDED) {
                const char *added = sort_order_added_text(days);
                if (added) {
                    snprintf(lead_text, sizeof(lead_text), "%s  %d versions", added, versions);
                    lead = lead_text;
                }
            }
        } else {
            path_t *selected_path = covers->path(menu, covers->selected);
            days = game_index_added_days(path_get(selected_path), (covers->list == menu->browser.list) ? selected_entry->size : 0);
            path_free(selected_path);
        }
        is_new = (days >= 0 && days < NEW_BADGE_DAYS);
    }
    if (games_ui_grid_here() && covers->list == menu->browser.list) {
        games_ui_filter_tag_draw(games_filter_tag());    // down the grid's left side
    }
    const char *with = (covers->list == menu->browser.list) ? dd_pair_with_text(menu, selected_entry) : NULL; // a 64DD disk's cartridge
    const char *kind = (selected_entry->type == ENTRY_TYPE_EMULATOR) ? retro_kind(retro_system(selected_entry->name)) : carousel_kind_label(selected_entry->type);
    // The review score. Its room is kept for every entry, so the name line
    // never changes width. It comes from the remembered game list, so it is
    // there at once, looked up once per selection; a game the list hasn't
    // learned yet gets it from game_facts once the selection has rested.
    // None for a hack: it is not the game that was scored.
    const game_facts_t *facts = game_facts_update(menu);
    int review = 0;
    if (selected_entry->type == ENTRY_TYPE_ROM && !hack && game_data_review_scores_shown()) {
        static struct { const entry_t *list; int selected; const char *name; int64_t size; int score; } looked_up = { .selected = -1 };
        if (looked_up.list != covers->list || looked_up.selected != covers->selected ||
            looked_up.name != selected_entry->name || looked_up.size != selected_entry->size) {
            path_t *selected_path = covers->path(menu, covers->selected);
            const game_index_entry_t *known = game_index_find(path_get(selected_path), (covers->list == menu->browser.list) ? selected_entry->size : 0);
            path_free(selected_path);
            looked_up.list = covers->list;
            looked_up.selected = covers->selected;
            looked_up.name = selected_entry->name;
            looked_up.size = selected_entry->size;
            looked_up.score = known ? game_data_review_score(known->code) : -1;     // -1: not learned yet
        }
        review = (looked_up.score >= 0) ? looked_up.score : (facts ? facts->review_score : 0);
    }
    // The player's status mark (game_status.h): looked up again when the selection, a mark or the switch changes.
    static const char *status_for = NULL;
    static int status_generation = -1, status = 0;
    static bool status_on = false;
    if (status_for != selected_entry->name || status_generation != game_status_generation() || status_on != features_enabled(FEATURE_GAME_STATUS)) {
        status_for = selected_entry->name;
        status_generation = game_status_generation();
        status_on = features_enabled(FEATURE_GAME_STATUS);
        path_t *selected_path = covers->path(menu, covers->selected);
        status = game_status_get(path_get(selected_path));
        path_free(selected_path);
    }
    games_ui_title_panel_draw(title, kind, lead, hack, is_new, with, facts, review, status);
    const char *letter_from = (sort_order_current() == SORT_REVIEW_SCORE) ? " " : !detail ? entry_file_name(selected_entry->name) : (sort_order_current() == SORT_DEVELOPER) ? detail : " "; // the letter of what the list is sorted by; none for dates or scores
    if (!games_ui_minimal()) {     // Look > Style > Minimal leaves it out
        games_ui_position_draw(letter_from, covers->selected, covers->entries, (covers->list == menu->browser.list) ? games_filter_label() : NULL); // the file name: that is what the list is sorted by
    }
}
#endif

#if BROWSER_CAROUSEL
// Button hints along the bottom: each button in a small box, then what it does.
static void carousel_hints_draw (menu_t *menu) {
    // Upper row: what A does. Lower row: back and options. Right side: the
    // two that are always there.
    int x = GAMES_UI_HINTS_X;

    games_ui_hints_backdrop_draw();

    if (menu->browser.entry) {
        const char *tap = "Info";
        const char *hold = NULL;
        switch (menu->browser.entry->type) {
            case ENTRY_TYPE_DIR: tap = "Open"; break;
            case ENTRY_TYPE_ROM: controls_rom_actions(&tap, &hold); break;
            case ENTRY_TYPE_DISK: tap = "Load"; break;
            case ENTRY_TYPE_IMAGE: tap = "Show"; break;
            case ENTRY_TYPE_TEXT: tap = "View"; break;
            case ENTRY_TYPE_MUSIC: tap = "Play"; break;
            case ENTRY_TYPE_ARCHIVE: tap = "Open"; break;
            default: break;
        }
        x = games_ui_hint_draw(x, 0, "A", tap);
        if (hold) {
            games_ui_hint_draw(x, 0, "Hold", hold);
        }
    }

    x = GAMES_UI_HINTS_X;
    if ((folders_tab && !path_is_root(menu->browser.directory)) || (collections_tab && !folders_tab)) {
        x = games_ui_hint_draw(x, 1, "B", "Back");  // in a collection: a tap goes back to the cards, holding still turns the box
    } else if (!folders_tab && menu->browser.entry && menu->browser.entry->type == ENTRY_TYPE_ROM && features_enabled(FEATURE_BOX_3D)) {
        x = games_ui_hint_draw(x, 1, "B", "Inspect");   // hold B to turn the 3D Box (box_motion.h)
    }
    if (menu->browser.entry) {
        games_ui_hint_draw(x, 1, "Z", "Options");
    }

    games_ui_hint_right_draw(0, "START", "Settings");
    if (homebrew_tab || collections_tab || hacks_tab) {
        games_ui_hint_right_draw(1, "C◀▶", "Scroll");
    } else {
        games_ui_hint_pair_right_draw(1, "C◀▶", "Scroll", "C▲▼", "Filter");
    } // the Homebrew, Hacks and Collections tabs have no filter steps (Retro steps through its systems)
}
#endif

static void draw (menu_t *menu, surface_t *d) {
    games_ui_set_grid(cover_grid_on() && !folders_tab && (cards_showing() ? collections_count() > 0 : menu->browser.entries > 0) && !versions_screen_covers_games()); // a grid of covers (cover_grid.h)
    versions_screen_capture(d);     // as it opens, a blurred copy of the Games screen still in this buffer
    if (versions_screen_covers_games()) {
        rdpq_attach(d, NULL);
        versions_screen_draw(menu);
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    rdpq_attach(d, NULL);

    // The fade-in. Darkening the whole screen with see-through black made the
    // fade run at half speed, so on the Games tab the background is drawn
    // already darkened and only the parts with something on them are
    // darkened afterwards. Anything that pops up over the screen, or any
    // other case, falls back to darkening everything.
    int fade_dark = intro_fade_dark();
    bool fade_parts = fade_dark > 0 && fade_dark < 255 && !folders_tab && !cards_showing() && menu->browser.entries > 0
        && !safe_mode_active() && get_ticks_ms() >= note_until_ms
        && entry_context_menu.row_selected < 0 && archive_context_menu.row_selected < 0 && settings_context_menu.row_selected < 0;
    if (fade_parts) {
        theme_background_dim(fade_dark);
    }

    if (!folders_tab && !cards_showing()) {
        wallpaper_cover_row(menu, cover_list_current(menu)->selected);  // Wallpaper: Selected Cover (wallpaper.h)
        accent_follow_cover_row(menu, cover_list_current(menu)->selected);  // Accent From Cover (accent_follow.h)
    }
    overlay_here();     // snow, leaves... behind the covers and the Folders list (overlay.h)
    ui_components_background_draw();
    if (fade_parts && !theme_background_dimmed()) {
        theme_background_dim(0); // the player's own picture was drawn instead: don't leave the request waiting
        fade_parts = false;
    }
    if (fade_parts) {
        games_ui_fade_rects(theme_background_draw_part, true); // not darkened twice where things sit straight on it
        carousel_dark = fade_dark; // covers with art are drawn darkened instead
    }

#if BROWSER_CAROUSEL
    if (folders_tab) {
        games_ui_topbar_draw(menu, GAMES_TAB_FOLDERS);
        if (!letter_wheel_keyboard_showing()) {
            folders_ui_draw(menu);      // under the naming keyboard it is hidden anyway: about 27 ms a frame saved
        }
    } else if (retro_tab && menu->browser.entries <= 0) {
        games_ui_topbar_draw(menu, GAMES_TAB_RETRO);
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = DISPLAY_WIDTH - (2 * GAMES_UI_CONTENT_X0),
            .height = 200,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_WORD,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, GAMES_UI_CONTENT_X0, 100,
            "No emulator games found.\n\n"
            "NES, SNES, Game Boy and Game Boy Color games show here. Put them in a folder the Games tab reads, "
            "and the emulators in menu/emulators (see the menu's guide).");
    } else if (hacks_tab && menu->browser.entries <= 0) {
        games_ui_topbar_draw(menu, GAMES_TAB_HACKS);
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = DISPLAY_WIDTH - (2 * GAMES_UI_CONTENT_X0),
            .height = 200,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_WORD,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, GAMES_UI_CONTENT_X0, 100,
            "No ROM hacks found.\n\n"
            "Hacks are found by their file names (\"hack\", \"redux\", [h1]) and by sharing a game's code with it. "
            "Any game can be marked as a hack with Z, or a whole folder in the Folders tab (Z).");
    } else if (homebrew_tab && menu->browser.entries <= 0) {
        games_ui_topbar_draw(menu, GAMES_TAB_HOMEBREW);
        rdpq_text_printf(&(rdpq_textparms_t) {
            .width = DISPLAY_WIDTH - (2 * GAMES_UI_CONTENT_X0),
            .height = 200,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .wrap = WRAP_WORD,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, GAMES_UI_CONTENT_X0, 100,
            game_learn_busy()
                ? "Looking for homebrew...\n\n"
                  "The menu is reading the games it doesn't know yet. Homebrew shows here when it has finished."
                : "No homebrew found.\n\n"
                  "Homebrew games are found by the game code homebrew tools give them. "
                  "Any other game can be marked as homebrew with Z, or a whole folder in the Folders tab (Z).");
    } else if (cards_showing()) {
        games_ui_topbar_draw(menu, GAMES_TAB_COLLECTIONS);
        if (!letter_wheel_keyboard_showing()) {
            collections_ui_draw(menu);  // the row of cards, with its own hints
        }
    } else {
        games_ui_topbar_draw(menu, here_tab());
        if (!letter_wheel_keyboard_showing()) {
            uint64_t covers_began = get_ticks_us();
            carousel_draw(menu);
            attract_time(ATTRACT_TIME_COVERS, (uint32_t) (get_ticks_us() - covers_began));
        }
        if (menu->browser.entries <= 0 && !letter_wheel_keyboard_showing()) {
            rdpq_text_printf(&(rdpq_textparms_t) {
                .width = DISPLAY_WIDTH - (2 * GAMES_UI_CONTENT_X0),
                .height = 200,
                .align = ALIGN_CENTER,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_WORD,
                .style_id = STL_GRAY,
            }, FNT_DEFAULT, GAMES_UI_CONTENT_X0, 100, "%s",
                collections_tab
                ? "This collection is empty.\n\n"
                  "On any game, press Z and choose \"Add to collection...\". Tap B to go back to the collections."
                : games_list_cut
                ? "Not enough memory to list your games.\n\n"
                  "Turn the console off and on, holding Z for Safe Mode. "
                  "If the games show there, a theme or setting is using the memory."
                : "No games found.\n\n"
                  "Open the Folders tab, go to a folder with games, press Z "
                  "and choose \"Add this folder to Games\". Games show from that "
                  "folder and the folders right inside it, not deeper.");
        }
    }
#else
    ui_components_tabs_common_draw(0);
    ui_components_layout_draw_tabbed();

    ui_components_file_list_draw(menu->browser.list, menu->browser.entries, menu->browser.selected, LIST_ENTRIES, true, NULL, NULL);
#endif

#if BROWSER_CAROUSEL
    if (!cards_showing() && !letter_wheel_keyboard_showing() && (folders_tab || (!games_ui_minimal() && !games_ui_grid_here()))) carousel_hints_draw(menu);   // Minimal, or a grid: none on the covers (Folders keeps them)
#else
    const char *action = NULL;

    if (menu->browser.entry) {
        switch (menu->browser.entry->type) {
            case ENTRY_TYPE_DIR: action = "A: Enter"; break;
            case ENTRY_TYPE_ROM: action = controls_rom_hint(); break;
            case ENTRY_TYPE_DISK: action = "A: Load"; break;
            case ENTRY_TYPE_IMAGE: action = "A: Show"; break;
            case ENTRY_TYPE_TEXT: action = "A: View"; break;
            case ENTRY_TYPE_MUSIC: action = "A: Play"; break;
            case ENTRY_TYPE_ARCHIVE: action = "A: Open"; break;
            default: action = "A: Info"; break;
        }
    }

    ui_components_actions_bar_text_draw(
        STL_DEFAULT,
        ALIGN_LEFT, VALIGN_TOP,
        "%s\n"
        "^%02XB: Back^00",
        menu->browser.entries == 0 ? "" : action,
        path_is_root(menu->browser.directory) ? STL_GRAY : STL_DEFAULT
    );

    ui_components_actions_bar_text_draw(
        STL_DEFAULT,
        ALIGN_RIGHT, VALIGN_TOP,
        "^%02XStart: Settings^00\n"
        "^%02XZ:  Options^00",
        menu->browser.entries == 0 ? STL_GRAY : STL_DEFAULT
    );

    if (menu->current_time >= 0) {
        ui_components_actions_bar_text_draw(
            STL_DEFAULT,
            ALIGN_CENTER, VALIGN_TOP,
            "C-▼/▲ Fast Scroll | ◀ Tabs ▶ \n"
            "%s",
            ctime(&menu->current_time)
        );
    } else {
        ui_components_actions_bar_text_draw(
            STL_DEFAULT,
            ALIGN_CENTER, VALIGN_TOP,
            "C-▼/▲ Fast Scroll | ◀ Tabs ▶ \n"
            "\n"
        );
    }
#endif

    ui_components_context_menu_draw(menu->browser.archive ? &archive_context_menu : &entry_context_menu);
    ui_components_context_menu_draw(&versions_menu);

    ui_components_context_menu_draw(&settings_context_menu);

    note_draw(); // "Added..." after a folder is added to Games
    folder_hint_draw(); // "Other folders on the card have games not shown here..."
    avatar_crop_draw();     // framing a profile picture on a cover
    letter_wheel_draw();    // Z held: the letter dial over the covers, or a name being spelled (a collection, a file's new name)
    ui_components_context_menu_draw(&card_menu);
    collection_edit_draw(); // the list of the player's collections, or "Delete this collection?"
    collection_theme_draw();    // the list of themes for a collection
    dd_pair_draw(); // a disk's cartridge being chosen
    ui_components_context_menu_draw(&hide_menu);
    if (hide_count == 1 && !versions_screen_active()) {   // after the column (hiding one version) has folded away
        ui_components_messagebox_draw("Hide from the cover tabs?\n\n%s\n\n^%02XA: Hide^00    ^%02XB: Keep^00\nZ in the Folders tab unhides it.",
                                      display_name_version(hide_names[0]), STL_RED, STL_GREEN);
    } else if (hide_count > 1) {
        ui_components_messagebox_draw("Hide from the cover tabs?\n\n%s (%d versions)\n\n^%02XA: Hide^00    ^%02XB: Keep^00\nZ in the Folders tab unhides them.",
                                      display_name(menu->browser.entry), hide_count, STL_RED, STL_GREEN);
    }
    if (fade_parts) {
        carousel_fade_rects(intro_fade_rect);
        games_ui_fade_rects(intro_fade_rect, false);
    } else {
        intro_fade_draw(); // the fade-in after the menu starts, over the whole screen
    }
    animations_draw_late(menu->mode);  // Showy: a pop-up just closed shrinks away
    if (!folders_tab) attract_draw_dim();  // attract mode: the tab bar, panel and hints dimmed
    assistant_draw(menu);   // the assistant's fairy and bubble, when it is talking
    simple_mode_draw();     // L + R + Z held: leaving Simple Mode
    if (versions_screen_active()) {
        versions_screen_draw(menu);     // the end of folding back: the flat cover lands on the real Games screen
    }
    debug_stats_overlay_draw(); // Performance Overlay, if it is on

    rdpq_detach_show();
}


void view_browser_init (menu_t *menu) {
    if (menu->browser.reload || !menu->browser.valid) carousel_art_reset(); // covers kept while Game info was open: the list they belong to is read again
    if (menu->browser.reload || !menu->browser.valid) games_list_drop(); // something changed (Settings, a profile, the Games folders): read the Games list afresh
    games_ui_set_origin(MENU_MODE_BROWSER); // where B on a game's info screen comes back to
    if (menu->browser.select_file) tabs_browser_show_folders(true); // being sent to a particular file: that is the Folders tab's job
    browser_show_tab(menu, tabs_browser_shows_folders());
    browser_show_shelf(menu, tabs_browser_shows_homebrew(), tabs_browser_shows_retro(), tabs_browser_shows_hacks()); // Games <-> Homebrew <-> Retro <-> Hacks: the same list, shown differently
    browser_show_pinned(menu, tabs_browser_pinned()); // ... a collection's own tab
    browser_show_collections(menu, tabs_browser_shows_collections()); // ... and Collections: its cards, or one collection
    if (!folders_tab) cover_layout_use_tab(here_tab()); // a row, a grid or a shelf (Settings > Games > Tabs)
    if (!folders_tab && !path_is_root(menu->browser.directory)) {
        // The Games tab reads its folders from the top of the card (games_folders.h).
        path_free(menu->browser.directory);
        menu->browser.directory = path_init(menu->storage_prefix, "/");
        menu->browser.valid = false;
    }
    if (!menu->browser.valid) {
        ui_components_context_menu_init(&entry_context_menu);
        ui_components_context_menu_init(&archive_context_menu);
        ui_components_context_menu_init(&settings_context_menu);
        ui_components_context_menu_init(&versions_menu);       // empty, so hidden
        versions_screen_close();
        ui_components_context_menu_init(&hide_menu);
        ui_components_context_menu_init(&card_menu);
        hide_count = 0;
        if (load_directory(menu)) {
            path_free(menu->browser.directory);
            menu->browser.directory = path_init(menu->storage_prefix, "");
            menu_show_error(
                menu,
                directory_entry_limit_exceeded
                    ? "Initial directory is too large for Jumper Pak\nUse an Expansion Pak"
                    : "Error while opening initial directory"
            );
        } else {
            menu->browser.valid = true;
            select_left_on(menu); // back on this tab: the entry it was left on
        }
    }

    if (menu->browser.select_file) {
        if (select_file(menu, menu->browser.select_file)) {
            menu->browser.valid = false;
            menu_show_error(
                menu,
                directory_entry_limit_exceeded
                    ? "Target directory is too large for Jumper Pak\nUse an Expansion Pak"
                    : "Error while navigating to file"
            );
        }
        path_free(menu->browser.select_file);
        menu->browser.select_file = NULL;
    }

    if (menu->browser.reload) {
        menu->browser.reload = false;
        if (reload_directory(menu)) {
            menu_show_error(
                menu,
                directory_entry_limit_exceeded
                    ? "Current directory is too large for Jumper Pak\nUse an Expansion Pak"
                    : "Error while reloading current directory"
            );
            menu->browser.valid = false;
        }
    }
}

void view_browser_display (menu_t *menu, surface_t *display) {
    if (simple_pick_frame(menu, display)) {
        return;     // Simple Mode's checklist (simple_pick.h)
    }
    process(menu);
    if (!folders_tab && !cards_showing() && menu->next_mode == MENU_MODE_BROWSER && showcase_frame(menu, display)) {
        return;     // Attract Mode's Showcase (showcase.h)
    }
    static char tab_key[8];
    snprintf(tab_key, sizeof(tab_key), "tab%d:", (int) (pinned_tab - GAMES_TAB_PINNED1) + 1);
    folder_memory_use_key(folders_tab ? NULL : (pinned_folder ? tab_key : (homebrew_tab ? "homebrew:" : (collections_tab ? "collections:" : (retro_tab ? "retro:" : (hacks_tab ? "hacks:" : "games:")))))); // the Games, Homebrew, Hacks, Collections and folder tabs keep their own places
    folder_memory_update(menu); // put the selection back where it was left in this folder

    draw(menu, display);

    if (versions_screen_active()) {
        if (menu->next_mode == MENU_MODE_BROWSER) {
            versions_screen_after_draw(menu);   // its covers, one a frame; the row's own loading waits
            return;
        }
        versions_screen_close();    // a version was picked and drawn one last time: Game info takes over
    }
    // Cover art is fetched here, after the picture has been handed to the graphics chip, so the chip draws while the art loads
    if (!folders_tab && !cards_showing() && menu->next_mode == MENU_MODE_BROWSER) carousel_art_update(menu, features_enabled(FEATURE_SIDE_COVERS));
    if (folders_tab && menu->next_mode == MENU_MODE_BROWSER) folders_ui_after_draw(menu); // the highlighted folder's games and covers, or the game's cover
    if (cards_showing() && menu->next_mode == MENU_MODE_BROWSER) collections_ui_after_draw(menu); // the selected card's covers
    if (!folders_tab && menu->next_mode == MENU_MODE_BROWSER) game_learn_update(menu); // while idle, read the headers of games not known yet
    if (!folders_tab && !simple_mode_on() && menu->next_mode == MENU_MODE_BROWSER) folder_hint_update(menu); // then, once: other folders with games the Games tab doesn't show?
    if (!folders_tab && !cards_showing() && menu->next_mode == MENU_MODE_BROWSER) dd_pair_after_draw(menu, menu->browser.entry); // a disk's ID, for "With ..." on its panel

    if (menu->next_mode != MENU_MODE_BROWSER) carousel_art_leave(menu); // free the covers before another screen loads its own, or keep them while Game info is open
    if (menu->next_mode != MENU_MODE_BROWSER) collections_ui_free();
    if (menu->next_mode != MENU_MODE_BROWSER) folder_peek_reset(); // the Folders panel's covers
    if (menu->next_mode != MENU_MODE_BROWSER && menu->next_mode != MENU_MODE_HISTORY && menu->next_mode != MENU_MODE_FAVORITE) folder_memory_flush(); // not for a tab switch: saved after a rest instead
    if (menu->next_mode != MENU_MODE_BROWSER) game_facts_reset(); // favorites may change while away
}
