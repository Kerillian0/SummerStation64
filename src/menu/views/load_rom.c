#include "../assistant.h"
#include "../animations.h"
#include "../cheat_add.h" // the menu's own cheats to pick from
#include "../cheat_menu.h"
#include "../cheat_ready.h"
#include "../debug_stats.h"
#include "../bookkeeping.h"
#include "../cart_load.h"
#include "../datel_codes.h"
#include "../rom_info.h"
#include "../sound.h"
#include "boot/boot.h"
#include "boot/ra_hook.h"
#include "flashcart/sc64/sc64.h"
#include "../menu_options.h"
#include "../game_start.h"
#include "utils/fs.h"
#include "../games_ui.h"
#include "views.h"
#include "../controls.h"
#include "../simple_mode.h"
#include "../display_name.h"
#include "../game_info_ui.h"
#include "../game_info_box.h" // the game's box, floating in the cover's place
#include "../region_pick.h"
#include "../play_stats.h"
#include "../save_backup.h"
#include "../save_peek.h" // what's in the save's files, in a panel on Overview
#include "../game_status.h"
#include "../baked_art.h" // the cover comes from art baked into the menu when there is some
#include "../metadata_clear.h" // Options > "Clear Metadata...": the game's own pictures and details to the trash
#include "../baked_meta.h" // the full description, baked into the menu or from the card
#include "../game_index.h"
#include "../games_filter.h" // telling a hack from the game it was made from
#include "../games_folders.h"
#include "../hack_games.h"
#include "../rom_hacks.h"
#include "../memory_note.h" // a title logo left out for want of memory
#include "../video_preview.h" // the game's clip in the cover's place
#include "../achievements_ui.h" // L: the game's achievements
#include "../game_info_tabs.h" // the tabs: Overview, Details, Saves, Notes, Cheats
#include "../manual_reader.h" // the Manual tab and its reader
#include "../game_data.h"
#include "../dump_check.h"
#include "../game_notes.h" // the Notes tab: the player's own note on the game
#include "../letter_wheel.h"
#include <string.h>
#include <sys/stat.h>

static bool show_extra_info_message = false;
static bool advanced_homebrew_info_computed = false;   // upstream #484: libdragon homebrew shows its own SDK version
static rom_libdragon_version_t advanced_homebrew_libdragon_version;
static bool show_advanced_info_message = false;
static bool show_expansion_pak_warning = false;
static component_boxart_t *boxart;
static char *rom_filename = NULL;

static int16_t current_metadata_image_index = 0;
static const file_image_type_t metadata_image_filename_cache[] = {
    IMAGE_BOXART_FRONT,
    IMAGE_BOXART_BACK,
    IMAGE_BOXART_LEFT,
    IMAGE_BOXART_RIGHT,
    IMAGE_BOXART_TOP,
    IMAGE_BOXART_BOTTOM,
    IMAGE_GAMEPAK_FRONT,
    IMAGE_GAMEPAK_BACK
};
static const uint16_t metadata_image_filename_cache_length = sizeof(metadata_image_filename_cache) / sizeof(metadata_image_filename_cache[0]);
static bool metadata_image_available[sizeof(metadata_image_filename_cache) / sizeof(metadata_image_filename_cache[0])] = {false};
static bool metadata_images_scanned = false;

static void scan_metadata_images(menu_t *menu) {
    if (metadata_images_scanned) {
        return;
    }

    path_t *path = path_init(menu->storage_prefix, "menu/metadata"); // should be METADATA_BASE_DIRECTORY
    char game_code_path[50];

    if (menu->load.rom_info.game_code[1] == 'E' && menu->load.rom_info.game_code[2] == 'D') {
        // This is using a homebrew ROM ID, use the title for the file name instead.
        // Create a null-terminated copy of the title for safe string operations
        char safe_title[21];  // 20 chars + null terminator
        memcpy(safe_title, menu->load.rom_info.title, 20);
        safe_title[20] = '\0';
        
        snprintf(game_code_path, sizeof(game_code_path), "homebrew/%s", safe_title); // should be HOMEBREW_ID_SUBDIRECTORY
        path_push(path, game_code_path);
    }
    else {
        snprintf(game_code_path, sizeof(game_code_path), "%c/%c/%c/%c",
            menu->load.rom_info.game_code[0],
            menu->load.rom_info.game_code[1],
            menu->load.rom_info.game_code[2],
            menu->load.rom_info.game_code[3]);
        path_push(path, game_code_path);

        if (!directory_exists(path_get(path))) { // Allow boxart to not specify the region code.
            path_pop(path);
        }
    }

    bool dir_exists = directory_exists(path_get(path));

    if (dir_exists) {
        // Filenames array matches metadata_image_filename_cache order for indexed access
        // Note: This mapping is also present in boxart.c but duplicated here
        // for efficient scanning without calling into the component layer
        char *filenames[] = {
            "boxart_front.png",
            "boxart_back.png",
            "boxart_left.png",
            "boxart_right.png",
            "boxart_top.png",
            "boxart_bottom.png",
            "gamepak_front.png",
            "gamepak_back.png"
        };

        for (uint16_t i = 0; i < metadata_image_filename_cache_length; i++) {
            path_push(path, filenames[i]);
            metadata_image_available[i] = file_exists(path_get(path));
            path_pop(path);
        }
    } else {
        // No directory exists, mark all images as unavailable
        for (uint16_t i = 0; i < metadata_image_filename_cache_length; i++) {
            metadata_image_available[i] = false;
        }
    }

    /* SummerStation64: pictures in the box art file (menu/art.pak) count too.
       The card's folder may hold only a logo and a clip (the release's zip
       makes those folders), so without this none could be stepped through. */
    if (!(menu->load.rom_info.game_code[1] == 'E' && menu->load.rom_info.game_code[2] == 'D')) {
        for (uint16_t i = 0; i < metadata_image_filename_cache_length; i++) {
            if (!metadata_image_available[i] && baked_art_has(menu->load.rom_info.game_code, metadata_image_filename_cache[i])) {
                metadata_image_available[i] = true;
            }
        }
    }

    debugf("Metadata: Scanned metadata for ROM ID %s. \n", game_code_path);

    path_free(path);
    metadata_images_scanned = true;
}

static const char *format_rom_description(menu_t *menu) {
    const char *rom_description = baked_meta_own_description(path_get(menu->load.rom_path), menu->load.rom_info.meta.long_description_fn); // SummerStation64: the game's own file beside it
    if (!rom_description) rom_description = baked_meta_description(menu->load.rom_info.game_code); // SummerStation64: the full text; the pack's short-desc stops mid-sentence
    if (rom_description) {
        return rom_description;
    }

    if (menu->load.rom_info.meta.short_description != NULL && strlen(menu->load.rom_info.meta.short_description) > 0) {
        rom_description = menu->load.rom_info.meta.short_description;
    }

    return rom_description ? rom_description : "No description available.";
}

static char *convert_error_message (rom_err_t err) {
    switch (err) {
        case ROM_ERR_LOAD_IO: return "I/O error during loading ROM information and/or options";
        case ROM_ERR_SAVE_IO: return "I/O error during storing ROM options";
        case ROM_ERR_NO_FILE: return "Couldn't open ROM file";
        default: return "Unknown ROM info load error";
    }
}

static const char *format_rom_endianness (rom_endianness_t endianness) {
    switch (endianness) {
        case ENDIANNESS_BIG: return "Big (default)";
        case ENDIANNESS_LITTLE: return "Little (unsupported)";
        case ENDIANNESS_BYTE_SWAP: return "Byte swapped";
        default: return "Unknown";
    }
}

static const char *format_rom_media_type (rom_category_type_t media_type) {
    switch (media_type) {
        case N64_CART: return "Cartridge";
        case N64_DISK: return "Disk";
        case N64_CART_EXPANDABLE: return "Cartridge (Expandable)";
        case N64_DISK_EXPANDABLE: return "Disk (Expandable)";
        case N64_ALECK64: return "Aleck64";
        default: return "Unknown";
    }
}

static const char *format_rom_destination_market (rom_destination_type_t market_type) {
    // TODO: These are all assumptions and should be corrected if required.
    // From http://n64devkit.square7.ch/info/submission/pal/01-01.html
    switch (market_type) {
        case MARKET_JAPANESE_MULTI: return "Japanese & English"; // 1080 Snowboarding JPN
        case MARKET_BRAZILIAN: return "Brazilian (Portuguese)";
        case MARKET_CHINESE: return "Chinese";
        case MARKET_GERMAN: return "German";
        case MARKET_NORTH_AMERICA: return "American English";
        case MARKET_FRENCH: return "French";
        case MARKET_DUTCH: return "Dutch";
        case MARKET_ITALIAN: return "Italian";
        case MARKET_JAPANESE: return "Japanese";
        case MARKET_KOREAN: return "Korean";
        case MARKET_CANADIAN: return "Canadaian (English & French)";
        case MARKET_SPANISH: return "Spanish";
        case MARKET_AUSTRALIAN: return "Australian (English)";
        case MARKET_SCANDINAVIAN: return "Scandinavian";
        case MARKET_GATEWAY64_NTSC: return "LodgeNet/Gateway (NTSC)";
        case MARKET_GATEWAY64_PAL: return "LodgeNet/Gateway (PAL)";
        case MARKET_EUROPEAN_BASIC: return "PAL (includes English)"; // Mostly EU but is used on some Australian ROMs
        case MARKET_OTHER_X: return "Regional (non specific)"; // FIXME: AUS HSV Racing ROM's and Asia Top Gear Rally use this so not only EUR
        case MARKET_OTHER_Y: return "European (non specific)";
        case MARKET_OTHER_Z: return "Regional (unknown)";
        default: return "Unknown";
    }
}

static const char *format_rom_save_type (rom_save_type_t save_type, bool supports_cpak) {
    switch (save_type) {
        case SAVE_TYPE_NONE: return supports_cpak ? "Controller PAK" : "None";
        case SAVE_TYPE_EEPROM_4KBIT: return supports_cpak ?   "EEPROM 4kbit | Controller PAK" : "EEPROM 4kbit";
        case SAVE_TYPE_EEPROM_16KBIT: return supports_cpak ?  "EEPROM 16kbit | Controller PAK" : "EEPROM 16kbit";
        case SAVE_TYPE_SRAM_256KBIT: return supports_cpak ?   "SRAM 256kbit | Controller PAK" : "SRAM 256kbit";
        case SAVE_TYPE_SRAM_BANKED: return supports_cpak ?    "SRAM 768kbit / 3 banks | Controller PAK" : "SRAM 768kbit / 3 banks";
        case SAVE_TYPE_SRAM_1MBIT: return supports_cpak ?     "SRAM 1Mbit | Controller PAK" : "SRAM 1Mbit";
        case SAVE_TYPE_FLASHRAM_1MBIT: return supports_cpak ? "FlashRAM 1Mbit | Controller PAK" : "FlashRAM 1Mbit";
        case SAVE_TYPE_FLASHRAM_PKST2: return supports_cpak ? "FlashRAM (Pokemon Stadium 2) | Controller PAK" : "FlashRAM (Pokemon Stadium 2)";
        default: return "Unknown";
    }
}

static const char *format_rom_tv_type (rom_tv_type_t tv_type) {
    switch (tv_type) {
        case ROM_TV_TYPE_PAL: return "PAL";
        case ROM_TV_TYPE_NTSC: return "NTSC";
        case ROM_TV_TYPE_MPAL: return "MPAL";
        default: return "Unknown";
    }
}

static const char *format_rom_expansion_pak_info (rom_expansion_pak_t expansion_pak_info) {
    switch (expansion_pak_info) {
        case EXPANSION_PAK_REQUIRED: return "Required"; // This ROM requires the Expansion Pak to run.
        case EXPANSION_PAK_RECOMMENDED: return "Recommended"; // This ROM will run without the Expansion Pak, but will have limited functionality or performance.
        case EXPANSION_PAK_UNUSED: return "Not used"; // This ROM will does not use the Expansion Pak.
        case EXPANSION_PAK_FAULTY: return "May require ROM patch";
        default: return "Unspecified"; // This ROM will probably run without the Expansion Pak, and will have full functionality.
    }
}

static const char *format_rom_pak_feature_info (bool pak_feature_info) {
    if (pak_feature_info) {
        return "Supported";
    } else {
        return "Not used";
    }
}

static const char *format_cic_type (rom_cic_type_t cic_type) {
    switch (cic_type) {
        case ROM_CIC_TYPE_5101: return "5101";
        case ROM_CIC_TYPE_5167: return "5167";
        case ROM_CIC_TYPE_6101: return "6101";
        case ROM_CIC_TYPE_7102: return "7102";
        case ROM_CIC_TYPE_x102: return "6102 / 7101";
        case ROM_CIC_TYPE_x103: return "6103 / 7103";
        case ROM_CIC_TYPE_x105: return "6105 / 7105";
        case ROM_CIC_TYPE_x106: return "6106 / 7106";
        case ROM_CIC_TYPE_8301: return "8301";
        case ROM_CIC_TYPE_8302: return "8302";
        case ROM_CIC_TYPE_8303: return "8303";
        case ROM_CIC_TYPE_8401: return "8401";
        case ROM_CIC_TYPE_8501: return "8501";
        default: return "Unknown";
    }
}

static const char *format_age_rating (uint32_t age_rating) {
    if (age_rating >= 18) {
        return "Adults Only";
    }
    else if (age_rating >= 17) {
        return "Mature";
    }
    else if (age_rating >= 13) {
        return "Teen";
    }
    else if (age_rating >= 10) {
        return "Everyone 10+";
    }
    else if (age_rating > 0) {
        return "Everyone";
    }
    else if (age_rating == 0) {
        return "None";
    }
    else {
        return "Unknown";
    }
}

static inline const char *format_boolean_type (bool bool_value) {
    return bool_value ? "On" : "Off";
}

// Forward declarations for default selection helpers (defined after context menu structs)
static int get_rom_cic_override_current_selection (menu_t *menu);
static int get_rom_save_override_current_selection (menu_t *menu);
static int get_rom_tv_override_current_selection (menu_t *menu);
static int get_rom_cheat_override_current_selection (menu_t *menu);
#ifdef FEATURE_PATCHER_GUI_ENABLED
static int get_rom_patch_override_current_selection (menu_t *menu);
#endif

static void set_cic_type (menu_t *menu, void *arg) {
    rom_cic_type_t cic_type = (rom_cic_type_t) (arg);
    rom_err_t err = rom_config_override_cic_type(menu->load.rom_path, &menu->load.rom_info, cic_type);
    if (err != ROM_OK) {
        menu_show_error(menu, convert_error_message(err));
    }
    menu->browser.reload = true;
}

static void set_save_type (menu_t *menu, void *arg) {
    rom_save_type_t save_type = (rom_save_type_t) (arg);
    rom_err_t err = rom_config_override_save_type(menu->load.rom_path, &menu->load.rom_info, save_type);
    if (err != ROM_OK) {
        menu_show_error(menu, convert_error_message(err));
    }
    menu->browser.reload = true;
}

static void set_tv_type (menu_t *menu, void *arg) {
    rom_tv_type_t tv_type = (rom_tv_type_t) (arg);
    rom_err_t err = rom_config_override_tv_type(menu->load.rom_path, &menu->load.rom_info, tv_type);
    if (err != ROM_OK) {
        menu_show_error(menu, convert_error_message(err));
    }
    menu->browser.reload = true;
}
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
static void set_autoload_type (menu_t *menu, void *arg) {
    // Save the ROM this screen shows. From the History or Favorites tab, the browser's
    // directory and entry can be another file. The path is rebuilt from the storage
    // prefix first: bookkeeping loads its paths with path_create(), and path_pop() on
    // one of those would cut a ROM in the root folder back to "sd:".
    path_t *rom = path_init(menu->storage_prefix, strip_fs_prefix(path_get(menu->load.rom_path)));
    free(menu->settings.rom_autoload_filename);
    menu->settings.rom_autoload_filename = strdup(path_last_get(rom));
    path_pop(rom);
    free(menu->settings.rom_autoload_path);
    menu->settings.rom_autoload_path = strdup(strip_fs_prefix(path_get(rom)));
    path_free(rom);
    // FIXME: add a confirmation box here! (press start on reboot)
    menu->settings.rom_autoload_enabled = true;
    settings_save(&menu->settings);
    menu->browser.reload = true;
}
#endif

static void set_cheat_option(menu_t *menu, void *arg) {
    debugf("Load Rom: setting cheat option to %d\n", (int)arg);
    if (!is_memory_expanded()) {
        // If the Expansion pak is not installed, we cannot use cheats, and force it to off (just incase).
        rom_config_setting_set_cheats(menu->load.rom_path, &menu->load.rom_info, false);
        menu_show_error(menu, "Datel Cheats require an Expansion Pak");
        menu->browser.reload = true;
    }
    else {
        bool enabled = (bool)arg;
        rom_config_setting_set_cheats(menu->load.rom_path, &menu->load.rom_info, enabled);
        menu->browser.reload = true;
    }
}

static void open_datel_code_editor (menu_t *menu, void *arg) {
    (void)arg;

    if (!is_memory_expanded()) {
        rom_config_setting_set_cheats(menu->load.rom_path, &menu->load.rom_info, false);
        menu_show_error(menu, "Datel Cheats require an Expansion Pak");
        menu->browser.reload = true;
        return;
    }

    menu->next_mode = MENU_MODE_DATEL_CODE_EDITOR;
}

#ifdef FEATURE_PATCHER_GUI_ENABLED
static void set_patcher_option(menu_t *menu, void *arg) {
    bool enabled = (bool)arg;
    rom_config_setting_set_patches(menu->load.rom_path, &menu->load.rom_info, enabled);
    menu->browser.reload = true;
}
#endif

static void set_clear_rdram_option(menu_t *menu, void *arg) {
    bool enabled = (bool)arg;
    rom_config_setting_set_clear_rdram(menu->load.rom_path, &menu->load.rom_info, enabled);
    menu->browser.reload = true;
}

static void add_favorite (menu_t *menu, void *arg) {
    bookkeeping_favorite_add(&menu->bookkeeping, menu->load.rom_path, NULL, BOOKKEEPING_TYPE_ROM);
}

static void iterate_metadata_image(menu_t *menu, int direction) {
    scan_metadata_images(menu);
    bool has_available_image = false;   // upstream: nothing to step through
    for (uint16_t i = 0; i < metadata_image_filename_cache_length; i++) {
        if (metadata_image_available[i]) {
            has_available_image = true;
            break;
        }
    }
    if (!has_available_image) return;

    bool low_memory_mode = !is_memory_expanded();
    int16_t previous_metadata_image_index = current_metadata_image_index;

    // Transverse to next/previous available image based on direction (1 = next, -1 = previous)
    int16_t start_metadata_image_index = current_metadata_image_index;
    int16_t new_metadata_image_index = (current_metadata_image_index + direction + metadata_image_filename_cache_length) % metadata_image_filename_cache_length;

    // Find next available image from our cached list
    while (new_metadata_image_index != start_metadata_image_index) {
        if (metadata_image_available[new_metadata_image_index]) {
            if (low_memory_mode && boxart != NULL) {
                // On Jumper Pak, avoid holding old and new boxart textures at once.
                baked_art_release(boxart);
                boxart = NULL;
            }

            // ui_components_boxart_init returns NULL if PNG decoder is busy
            component_boxart_t *new_boxart = baked_art_open(
                menu->storage_prefix,
                menu->load.rom_info.game_code,
                menu->load.rom_info.title,
                metadata_image_filename_cache[new_metadata_image_index]
            );

            if (new_boxart != NULL) {
                // Only free old boxart after successful new allocation
                if (!low_memory_mode) {
                    baked_art_release(boxart);
                }
                boxart = new_boxart;
                current_metadata_image_index = new_metadata_image_index;
                sound_play_effect(SFX_SETTING);
                break;
            } else if (low_memory_mode) {
                // Best effort restore of previous image after a failed low-memory swap.
                if (metadata_image_available[previous_metadata_image_index]) {
                    boxart = baked_art_open(
                        menu->storage_prefix,
                        menu->load.rom_info.game_code,
                        menu->load.rom_info.title,
                        metadata_image_filename_cache[previous_metadata_image_index]
                    );
                }
                if (boxart == NULL) {
                    menu_show_error(menu, "Could not swap boxart image");
                }
                break;
            }
        }
        new_metadata_image_index = (new_metadata_image_index + direction + metadata_image_filename_cache_length) % metadata_image_filename_cache_length;
    }
}

static component_context_menu_t set_cic_type_context_menu = {
    .get_default_selection = get_rom_cic_override_current_selection,
    .list = {
    {.text = "Automatic", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_AUTOMATIC) },
    {.text = "CIC-6101", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_6101) },
    {.text = "CIC-7102", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_7102) },
    {.text = "CIC-6102 / CIC-7101", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_x102) },
    {.text = "CIC-6103 / CIC-7103", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_x103) },
    {.text = "CIC-6105 / CIC-7105", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_x105) },
    {.text = "CIC-6106 / CIC-7106", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_x106) },
    {.text = "Aleck64 CIC-5101", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_5101) },
    {.text = "64DD ROM conversion CIC-5167", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_5167) },
    {.text = "NDDJ0 64DD IPL", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_8301) },
    {.text = "NDDJ1 64DD IPL", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_8302) },
    {.text = "NDDJ2 64DD IPL", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_8303) },
    {.text = "NDXJ0 64DD IPL", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_8401) },
    {.text = "NDDE0 64DD IPL", .action = set_cic_type, .arg = (void *) (ROM_CIC_TYPE_8501) },
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

static component_context_menu_t set_save_type_context_menu = {
    .get_default_selection = get_rom_save_override_current_selection,
    .list = {
    { .text = "Automatic", .action = set_save_type, .arg = (void *) (SAVE_TYPE_AUTOMATIC) },
    { .text = "None", .action = set_save_type, .arg = (void *) (SAVE_TYPE_NONE) },
    { .text = "EEPROM 4kbit", .action = set_save_type, .arg = (void *) (SAVE_TYPE_EEPROM_4KBIT) },
    { .text = "EEPROM 16kbit", .action = set_save_type, .arg = (void *) (SAVE_TYPE_EEPROM_16KBIT) },
    { .text = "SRAM 256kbit", .action = set_save_type, .arg = (void *) (SAVE_TYPE_SRAM_256KBIT) },
    { .text = "SRAM 768kbit / 3 banks", .action = set_save_type, .arg = (void *) (SAVE_TYPE_SRAM_BANKED) },
    { .text = "SRAM 1Mbit", .action = set_save_type, .arg = (void *) (SAVE_TYPE_SRAM_1MBIT) },
    { .text = "FlashRAM 1Mbit", .action = set_save_type, .arg = (void *) (SAVE_TYPE_FLASHRAM_1MBIT) },
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

static component_context_menu_t set_tv_type_context_menu = {
    .get_default_selection = get_rom_tv_override_current_selection,
    .list = {
    { .text = "Automatic", .action = set_tv_type, .arg = (void *) (ROM_TV_TYPE_AUTOMATIC) },
    { .text = "PAL", .action = set_tv_type, .arg = (void *) (ROM_TV_TYPE_PAL) },
    { .text = "NTSC", .action = set_tv_type, .arg = (void *) (ROM_TV_TYPE_NTSC) },
    { .text = "MPAL", .action = set_tv_type, .arg = (void *) (ROM_TV_TYPE_MPAL) },
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

static component_context_menu_t set_cheat_options_menu = {
    .get_default_selection = get_rom_cheat_override_current_selection,
    .list = {
    { .text = "Enabled", .action = set_cheat_option, .arg = (void *) (true)},
    { .text = "Disabled", .action = set_cheat_option, .arg = (void *) (false)},
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

#ifdef FEATURE_PATCHER_GUI_ENABLED
static component_context_menu_t set_patcher_options_menu = {
    .get_default_selection = get_rom_patch_override_current_selection,
    .list = {
    { .text = "Enabled", .action = set_patcher_option, .arg = (void *) (true)},
    { .text = "Disabled", .action = set_patcher_option, .arg = (void *) (false)},
    COMPONENT_CONTEXT_MENU_LIST_END,
}};
#endif

static int get_rom_clear_rdram_current_selection (menu_t *menu);

static component_context_menu_t set_clear_rdram_options_menu = {
    .get_default_selection = get_rom_clear_rdram_current_selection,
    .list = {
    { .text = "Enabled", .action = set_clear_rdram_option, .arg = (void *) (true)},
    { .text = "Disabled", .action = set_clear_rdram_option, .arg = (void *) (false)},
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

static component_context_menu_t restore_save_context_menu = { .list = { // filled in by save_backup_menu_fill(): the kept saves by date
    { .text = "" }, { .text = "" }, { .text = "" }, { .text = "" }, { .text = "" }, // SAVE_BACKUPS_KEPT rows
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

// "Status: ...": options_menu_fill() gives the row game_status_menu(); this only marks it.
static void status_row (menu_t *menu, void *arg) {
    (void) menu;
    (void) arg;
}

// "Clear Metadata...": options_menu_fill() gives the row metadata_clear_menu(); this only marks it.
static void clear_metadata_row (menu_t *menu, void *arg) {
    (void) menu;
    (void) arg;
}

// Every row Game info's Options can have; options_menu_fill() copies them
// into options_context_menu when it opens, leaving out the advanced ones
// unless Settings asks for them (FEATURE_ADVANCED_OPTIONS).
static component_context_menu_t options_menu_rows = { .list = {
    { .text = "Set CIC Type", .submenu = &set_cic_type_context_menu },
    { .text = "Set Save Type", .submenu = &set_save_type_context_menu },
    { .text = "Set TV Type", .submenu = &set_tv_type_context_menu },
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    { .text = "Set ROM to autoload", .action = set_autoload_type },
#endif
    { .text = "Use Cheats", .submenu = &set_cheat_options_menu },
    { .text = "Datel Code Editor", .action = open_datel_code_editor },
#ifdef FEATURE_PATCHER_GUI_ENABLED
    { .text = "Use Patches", .submenu = &set_patcher_options_menu },
#endif
    { .text = "Clear RDRAM on boot", .submenu = &set_clear_rdram_options_menu },
    { .text = "Restore save", .submenu = &restore_save_context_menu },
    { .text = "Clear Metadata...", .action = clear_metadata_row },
    { .text = "Status", .action = status_row },
    { .text = "Add to favorites", .action = add_favorite },
    { .text = "Show/hide real file name", .action = display_name_toggle_real },
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

static component_context_menu_t options_context_menu = { .list = {
    { .text = "Set CIC Type", .submenu = &set_cic_type_context_menu },
    { .text = "Set Save Type", .submenu = &set_save_type_context_menu },
    { .text = "Set TV Type", .submenu = &set_tv_type_context_menu },
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    { .text = "Set ROM to autoload", .action = set_autoload_type },
#endif
    { .text = "Use Cheats", .submenu = &set_cheat_options_menu },
    { .text = "Datel Code Editor", .action = open_datel_code_editor },
#ifdef FEATURE_PATCHER_GUI_ENABLED
    { .text = "Use Patches", .submenu = &set_patcher_options_menu },
#endif
    { .text = "Clear RDRAM on boot", .submenu = &set_clear_rdram_options_menu },
    { .text = "Restore save", .submenu = &restore_save_context_menu },
    { .text = "Clear Metadata...", .action = clear_metadata_row },
    { .text = "Status", .action = status_row },
    { .text = "Add to favorites", .action = add_favorite },
    { .text = "Show/hide real file name", .action = display_name_toggle_real },
    COMPONENT_CONTEXT_MENU_LIST_END,
}};

static void options_menu_fill (menu_t *menu) {
    bool advanced = features_enabled(FEATURE_ADVANCED_OPTIONS);
    int rows = 0;
    for (int i = 0; options_menu_rows.list[i].text != NULL; i++) {
        __typeof__(options_menu_rows.list[0]) row = options_menu_rows.list[i];
        bool is_advanced = row.submenu == &set_cic_type_context_menu || row.submenu == &set_save_type_context_menu
            || row.submenu == &set_tv_type_context_menu || row.action == open_datel_code_editor
            || row.submenu == &set_clear_rdram_options_menu;
        if (is_advanced && !advanced) {
            continue;
        }
        if (row.submenu == &set_cheat_options_menu || row.submenu == &restore_save_context_menu) {
            continue; // on the Cheats and Saves tabs now (game_info_tabs.h)
        }
        if (row.action == status_row) {
            if (!features_enabled(FEATURE_GAME_STATUS)) {
                continue;
            }
            row.text = game_status_row_text(path_get(menu->load.rom_path));     // "Status: Beaten", opening the list
            row.submenu = game_status_menu(path_get(menu->load.rom_path));
            row.action = NULL;
        }
        if (row.action == clear_metadata_row) {
            row.submenu = metadata_clear_menu();    // Pictures and details / Pictures only / Details only
            row.action = NULL;
        }
        options_context_menu.list[rows++] = row;
    }
    options_context_menu.list[rows].text = NULL;
    ui_components_context_menu_init(&options_context_menu);   // counts the rows again
}

// Generic helper: search context menu for item matching a target argument value.
// Returns the index of the first matching item, or 0 if not found (default to first).
static int find_menu_item_index_by_arg (const component_context_menu_t *menu, void *target_arg) {
    for (int i = 0; menu->list[i].text != NULL; i++) {
        if (menu->list[i].arg == target_arg) {
            return i;
        }
    }
    return 0; // Not found; default to first item
}

// Default selection helpers: find the menu item matching the current override value
static int get_rom_cic_override_current_selection (menu_t *menu) {
    if (!menu->load.rom_info.boot_override.cic) {
        return 0;
    }
    return find_menu_item_index_by_arg(
        &set_cic_type_context_menu,
        (void *) (menu->load.rom_info.boot_override.cic_type));
}

static int get_rom_save_override_current_selection (menu_t *menu) {
    if (!menu->load.rom_info.boot_override.save) {
        return 0;
    }
    return find_menu_item_index_by_arg(
        &set_save_type_context_menu,
        (void *) (menu->load.rom_info.boot_override.save_type));
}

static int get_rom_tv_override_current_selection (menu_t *menu) {
    if (!menu->load.rom_info.boot_override.tv) {
        return 0;
    }
    return find_menu_item_index_by_arg(
        &set_tv_type_context_menu,
        (void *) (menu->load.rom_info.boot_override.tv_type));
}

static int get_rom_cheat_override_current_selection (menu_t *menu) {
    return find_menu_item_index_by_arg(
        &set_cheat_options_menu,
        (void *) (menu->load.rom_info.settings.cheats_enabled ? true : false));
}

#ifdef FEATURE_PATCHER_GUI_ENABLED
static int get_rom_patch_override_current_selection (menu_t *menu) {
    return find_menu_item_index_by_arg(
        &set_patcher_options_menu,
        (void *) (menu->load.rom_info.settings.patches_enabled ? true : false));
}
#endif

static int get_rom_clear_rdram_current_selection (menu_t *menu) {
    return find_menu_item_index_by_arg(
        &set_clear_rdram_options_menu,
        (void *) (menu->load.rom_info.settings.clear_rdram_enabled ? true : false));
}

static bool rom_requires_missing_expansion_pak (menu_t *menu) {
    return (menu->load.rom_info.features.expansion_pak == EXPANSION_PAK_REQUIRED) && !is_memory_expanded();
}

static char clip_path[256];             // the game's preview clip, or "" (found once, when the screen opens)
static uint32_t clip_rest_from;         // the last button press: the clip takes the box's place only after a rest
#define CLIP_REST_MS    (1500)

/* The clip shows on the rail, on the front picture, once no button has been pressed for a moment. */
static bool clip_rested (void) {
    return !game_info_tabs_inside() && (get_ticks_ms() - clip_rest_from) >= CLIP_REST_MS;
}

/* A hack carries its original's game code, so the original's logo and clip
   would show for it (plain Mario 64 for a hack that looks nothing like it). A
   hack shows its own name and cover instead, unless hacks.txt gave it a code
   of its own: then its logo and clip, if someone made them, are in that
   code's own folder. Hack or not is the menu's one rule (games_filter_decide()),
   so a game the player marked by hand counts the way they marked it. */
static bool passing = false;            // started from a row of covers (Simple Mode, quick launch): this page never shows, only the start
static uint64_t passing_since = 0;
#define PASSING_ART_MS  (1000)          // a cover still being read from the card is waited for this long

// The cover is there, or there is none to wait for.
static bool passing_ready (void) {
    return !(boxart && boxart->loading) || (get_ticks_ms() - passing_since) >= PASSING_ART_MS;
}

static bool own_code_art (menu_t *menu) {
    const char *path = path_get(menu->load.rom_path);
    char own[4];
    if (hack_games_code(path, 0, own)) {
        return true;
    }
    const char *name = strrchr(path, '/');
    name = name ? name + 1 : path;
    const char *on_card = strstr(path, ":/");   // "sd:/N64 Hacks/Game.z64" -> "N64 Hacks/Game.z64"
    on_card = on_card ? on_card + 2 : path;
    if (games_filter_is_hack_path(menu, path)) {
        return false;
    }
    return games_filter_decide(on_card, false, rom_hacks_name_says(name)) != GAME_KIND_HACK;
}

/* The game's title logo, shown in its name's place: logo.sprite from
   scripts/fetch_logos.py, beside the box art (the region's own folder, then
   the one for every region). Reading one whole took 40-60 ms, a visible hitch
   on every press of A, mostly in looking for it, so it is found in one frame
   and read in the next once the page is up (late_poll()), then the clip is
   looked for. Read it whole: unpacked in pieces it took 350-600 ms. */
#define LOGO_FILE           "logo.sprite"
#define LOGO_MAX_BYTES      (128 * 1024)    // read whole into memory; fetch_logos.py makes them at most 288 x 78, about 88 KB
#define LOGO_RESERVE_BYTES  (256 * 1024)    // left for the rest of the menu
static sprite_t *logo = NULL;

static enum { LATE_DONE, LATE_FIRST_FRAME, LATE_FIND_LOGO, LATE_READ_LOGO, LATE_FIND_CLIP } late = LATE_DONE;
static FILE *logo_file = NULL;              // found, not read yet
static int logo_size = 0;
static uint32_t late_began, late_longest;   // for the log
static int late_steps;

static void logo_read_end (void) {
    if (logo_file) {
        fclose(logo_file);
        logo_file = NULL;
    }
}

static void logo_free (void) {
    logo_read_end();
    late = LATE_DONE;
    if (logo) {
        rspq_wait(); // nothing may still be drawing from it
        sprite_free(logo);
        logo = NULL;
    }
}

// Find it and open it: logo_file is set if there is one to read.
static void logo_open (menu_t *menu) {
    const char *code = menu->load.rom_info.game_code;
    for (int i = 0; i < 4; i++) {
        char c = code[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) {
            return; // homebrew without a proper code: no folder to look in
        }
    }
    const char *prefix = menu->storage_prefix;
    const char *slash = (prefix[0] && prefix[strlen(prefix) - 1] == '/') ? "" : "/";
    for (int letters = 4; letters >= 3; letters--) {
        char path[96];
        if (letters == 4) {
            snprintf(path, sizeof(path), "%s%smenu/metadata/%c/%c/%c/%c/" LOGO_FILE, prefix, slash, code[0], code[1], code[2], code[3]);
        } else {
            snprintf(path, sizeof(path), "%s%smenu/metadata/%c/%c/%c/" LOGO_FILE, prefix, slash, code[0], code[1], code[2]);
        }
        struct stat st;
        logo_file = fopen(path, "rb"); // opened at once: each look for it by name costs several ms
        if (!logo_file) {
            continue;
        }
        setbuf(logo_file, NULL);
        if (fstat(fileno(logo_file), &st) != 0 || st.st_size <= 0 || st.st_size > LOGO_MAX_BYTES) {
            debugf("Load ROM: %s is too big for a title logo\n", path);
            logo_read_end();
            return;
        }
        logo_size = (int) st.st_size;
        // The loader stops the whole menu if it can't get memory.
        heap_stats_t heap;
        sys_get_heap_stats(&heap);
        if ((heap.total - heap.used) < (int) st.st_size + LOGO_RESERVE_BYTES) {
            memory_note_cut(MEMORY_CUT_TITLE_LOGO);
            logo_read_end();
            return;
        }
        return;
    }
}

static void logo_read (void) {
    void *buffer = asset_loadf(logo_file, &logo_size);
    logo = sprite_load_buf(buffer, logo_size);
    logo->flags |= SPRITE_FLAGS_OWNEDBUFFER; // sprite_free frees the buffer
    logo_read_end();
}

// What the page can do without at first, one step a frame after it is drawn.
static void late_poll (menu_t *menu) {
    uint32_t began = get_ticks_ms();
    switch (late) {
        case LATE_DONE:
            return;
        case LATE_FIRST_FRAME: // busy enough by itself
            late = LATE_FIND_LOGO;
            late_began = began;
            late_longest = 0;
            late_steps = 0;
            return;
        case LATE_FIND_LOGO:
            if (!own_code_art(menu)) {
                late = LATE_DONE; // neither would be this game's
                return;
            }
            logo_open(menu);
            late = logo_file ? LATE_READ_LOGO : LATE_FIND_CLIP;
            break;
        case LATE_READ_LOGO:
            logo_read();
            late = LATE_FIND_CLIP;
            break;
        case LATE_FIND_CLIP:
            if (!video_preview_find(menu->storage_prefix, menu->load.rom_info.game_code, clip_path, sizeof(clip_path))) {
                clip_path[0] = '\0'; // no clip: the cover stays, as it always did
            }
            video_preview_carry_on(clip_path); // the clip its cover was playing goes on from where it was (cover_clip.h)
            late = LATE_DONE;
            break;
    }
    uint32_t took = get_ticks_ms() - began;
    debugf("Game info: step %d after the page, %d ms\n", ++late_steps, (int) took);
    if (took > late_longest) {
        late_longest = took;
    }
    if (late == LATE_DONE) {
        debugf("Game info: logo %s, clip %s, %d ms after the page in %d steps, the longest %d ms\n", logo ? "read" : "none",
            clip_path[0] ? "found" : "none", (int) (get_ticks_ms() - late_began), late_steps, (int) late_longest);
    }
}

static int cheats_to_add = 0;          // how many cheats the menu has for this game (cheat_add.h)
static bool has_cheat_file = false;    // a cheat file beside the game: Z lists its cheats (cheat_menu.h); checked once, when the screen opens

// Z, not L: both come in as lz_context.
static bool z_pressed (void) {
    JOYPAD_PORT_FOREACH (port) {
        if (joypad_get_buttons_pressed(port).z) {
            return true;
        }
    }
    return false;
}

/* Upstream #484: the Advanced Homebrew ROM Header ID convention (xEDx) is
   only a hint; libdragon's embedded version entry decides. */
static bool rom_is_homebrew_id (menu_t *menu) {
    return (menu->load.rom_info.game_code[1] == 'E' && menu->load.rom_info.game_code[2] == 'D');
}

static void compute_advanced_homebrew_info (menu_t *menu) {
    if (advanced_homebrew_info_computed) {
        return;
    }
    advanced_homebrew_info_computed = true;
    rom_info_read_libdragon_version(menu->load.rom_path, &advanced_homebrew_libdragon_version);
}

// SummerStation64: the Game info tabs (game_info_tabs.h). The shown tab's rows, filled when it is opened
// and after one of its rows has opened something. Overview is drawn by game_info_ui.c itself.
enum { ROW_CHEATS_SWITCH = 1, ROW_RESTORE_SAVE, ROW_NOTE_EDIT, ROW_NOTE_CLEAR, ROW_CHEATS_ADD, ROW_CHEAT_FIRST = 100 }; // ROW_CHEAT_FIRST + n: cheat n
static bool tab_rows_stale = false;
static bool note_clear_asking = false;  // "Clear your note on this game?" is up

// The note typed on the keyboard (NULL: given up). An empty one takes the note away.
static void note_typed (menu_t *menu, const char *note) {
    if (!note) {
        return;
    }
    const char *path = path_get(menu->load.rom_path);
    if (!game_notes_set(path, note, menu->current_time)) {
        menu_show_error(menu, "Couldn't save the note");
    }
    game_info_tabs_grey(GAME_INFO_TAB_NOTES, !game_notes_get(path, NULL, 0, NULL));
    tab_rows_stale = true;
}

static void tab_row (const char *label, const char *value) {
    game_info_tabs_row(label, value, STL_DEFAULT, 0, NULL);
}

static void tab_rows_fill (menu_t *menu) {
    rom_info_t *info = &menu->load.rom_info;
    char text[96];
    game_info_tabs_rows_clear();
    if (game_info_tabs_current() != GAME_INFO_TAB_CHEATS) {
        cheat_menu_tab_close(menu); // left the Cheats tab: its changes written, the list let go
    }
    switch (game_info_tabs_current()) {
        case GAME_INFO_TAB_DETAILS: {
            assistant_note_used(ASSISTANT_USED_DETAILS); // Vee's tip about the details is done
            bool hack = games_filter_is_hack_path(menu, path_get(menu->load.rom_path));
            const game_data_t *data = game_data_find(info->game_code);
            if (info->meta.release_date && info->meta.release_date[0] && strcmp(info->meta.release_date, "Not specified") != 0) {
                game_info_ui_format_date(text, sizeof(text), info->meta.release_date);
                tab_row("Released", text);
            }
            if (info->meta.author && info->meta.author[0] && strcmp(info->meta.author, "Not specified") != 0) {
                tab_row("Made by", info->meta.author);
            }
            if (data && data->genre[0]) {
                tab_row("Genre", data->genre);
            }
            const char *together = game_data_players_text(data, false);
            if (together[0]) {
                tab_row("Players", together);
            } else {
                snprintf(text, sizeof(text), (info->meta.num_players > 1) ? "1-%d" : "1", (int) info->meta.num_players);
                tab_row("Players", text);
            }
            if (save_peek_shown()) { // the save panel is where Overview showed these
                char last[24];
                game_info_ui_played(menu, text, sizeof(text), last, sizeof(last));
                tab_row("Played", text);
                if (strcmp(text, "Never") != 0) {
                    tab_row("Last played", last);
                }
                int style = game_info_ui_score(menu, text, sizeof(text));
                if (style >= 0) {
                    game_info_tabs_row("Score", text, (menu_font_style_t) style, 0, NULL);
                }
            }
            tab_row("Save type", format_rom_save_type(rom_info_get_save_type(info), false));
            tab_row("Controller Pak", format_rom_pak_feature_info(info->features.controller_pak));
            tab_row("Expansion Pak", format_rom_expansion_pak_info(info->features.expansion_pak));
            tab_row("Rumble Pak", format_rom_pak_feature_info(info->features.rumble_pak));
            tab_row("Transfer Pak", format_rom_pak_feature_info(info->features.transfer_pak));
            tab_row("TV region", format_rom_tv_type(rom_info_get_tv_type(info)));
            dump_state_t dump = dump_check(path_get(menu->load.rom_path), -1, hack);
            if (dump != DUMP_NONE) {
                game_info_tabs_row("Dump check", dump_check_label(dump),
                    (dump == DUMP_VERIFIED) ? STL_GREEN : (dump == DUMP_BAD) ? STL_RED : STL_ORANGE, 0, NULL);
                if (dump == DUMP_UNVERIFIED) {
                    game_info_tabs_row(NULL, "Not a known good dump. If it", STL_GRAY, 0, NULL);
                    game_info_tabs_row(NULL, "misbehaves, find a copy that", STL_GRAY, 0, NULL);
                    game_info_tabs_row(NULL, "Card Prep verifies.", STL_GRAY, 0, NULL);
                }
            }
            tab_row("File", rom_filename);
            snprintf(text, sizeof(text), "%c%c%c%c", info->game_code[0], info->game_code[1], info->game_code[2], info->game_code[3]);
            tab_row("Game code", text);
            tab_row("Made for", format_rom_destination_market(info->destination_code));
            snprintf(text, sizeof(text), "%d", (int) info->version);
            tab_row("Version", text);
            tab_row("Media", format_rom_media_type(info->category_code));
            if (info->meta.age_rating > 0 && info->meta.age_rating < 100) {
                tab_row("Age rating", format_age_rating(info->meta.age_rating));
            }
            if (info->meta.website && info->meta.website[0] && strcmp(info->meta.website, "Not specified") != 0) {
                tab_row("Website", info->meta.website);
            }
            if (info->meta.osi_license && info->meta.osi_license[0] && strcmp(info->meta.osi_license, "Not specified") != 0) {
                tab_row("License", info->meta.osi_license);
            }
            tab_row("CIC", format_cic_type(rom_info_get_cic_type(info)));
            // Upstream #484: a libdragon homebrew game has no real SDK version, clock rate or check code.
            bool libdragon = false;
            if (rom_is_homebrew_id(menu)) {
                compute_advanced_homebrew_info(menu);
                libdragon = advanced_homebrew_libdragon_version.found;
            }
            if (libdragon) {
                snprintf(text, sizeof(text), "libdragon %s%s (%s, %.7s)",
                    advanced_homebrew_libdragon_version.branch,
                    advanced_homebrew_libdragon_version.dirty ? "*" : "",
                    advanced_homebrew_libdragon_version.commit_date,
                    advanced_homebrew_libdragon_version.hash);
                tab_row("SDK", text);
            } else {
                snprintf(text, sizeof(text), "%.1f%c", (info->libultra.version / 10.0f), info->libultra.revision);
                tab_row("SDK", text);
                snprintf(text, sizeof(text), "%.2f MHz", info->clock_rate);
                tab_row("Clock rate", text);
                snprintf(text, sizeof(text), "%016llX", info->check_code);
                tab_row("Check code", text);
            }
            snprintf(text, sizeof(text), "0x%08lX", info->boot_address);
            tab_row("Boot address", text);
            tab_row("Byte order", format_rom_endianness(info->endianness));
            break;
        }
        case GAME_INFO_TAB_SAVES: {
            tab_row("Save type", format_rom_save_type(rom_info_get_save_type(info), info->features.controller_pak));
            save_backup_menu_fill(menu, &restore_save_context_menu); // reads the game's kept saves from the card
            int kept = 0;
            for (int i = 0; restore_save_context_menu.list[i].text; i++) {
                if ((intptr_t) restore_save_context_menu.list[i].arg >= 0) kept++;
            }
            if (kept > 0) {
                snprintf(text, sizeof(text), "%d", kept);
                tab_row("Kept saves", text);
                tab_row("Newest", restore_save_context_menu.list[0].text);
                game_info_tabs_row(NULL, "Restore save...", STL_DEFAULT, ROW_RESTORE_SAVE, "Open");
            } else {
                tab_row("Kept saves", "None yet");
            }
            game_info_tabs_row(NULL, "A copy is kept every start;", STL_GRAY, 0, NULL);
            game_info_tabs_row(NULL, "the last 5 copies stay.", STL_GRAY, 0, NULL);
            break;
        }
        case GAME_INFO_TAB_NOTES: {
            char note[GAME_NOTES_MAX + 1];
            time_t saved = 0;
            if (game_notes_get(path_get(menu->load.rom_path), note, sizeof(note), &saved)) {
                game_info_tabs_text(note); // the note itself, wrapped, above the rows
                struct tm *when = (saved > 0) ? localtime(&saved) : NULL;
                static const char *months[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
                if (when) {
                    snprintf(text, sizeof(text), "Saved %s %d, %d \xC2\xB7 %d/%d", months[when->tm_mon % 12], when->tm_mday,
                        when->tm_year + 1900, (int) strlen(note), GAME_NOTES_MAX);
                } else {
                    snprintf(text, sizeof(text), "%d/%d characters", (int) strlen(note), GAME_NOTES_MAX);
                }
                game_info_tabs_row(NULL, text, STL_GRAY, 0, NULL);
                game_info_tabs_row(NULL, "Edit note...", STL_DEFAULT, ROW_NOTE_EDIT, "Edit");
                game_info_tabs_row(NULL, "Clear note...", STL_DEFAULT, ROW_NOTE_CLEAR, "Clear");
            } else {
                game_info_tabs_row(NULL, "Keep hints, codes or where", STL_GRAY, 0, NULL);
                game_info_tabs_row(NULL, "you stopped, just for you.", STL_GRAY, 0, NULL);
                game_info_tabs_row(NULL, "Write a note...", STL_DEFAULT, ROW_NOTE_EDIT, "Write");
            }
            break;
        }
        case GAME_INFO_TAB_CHEATS: {
            // The game's cheat file: each cheat a row, read once and kept while the tab shows (cheat_menu.h).
            int count = has_cheat_file ? cheat_menu_tab_open(menu) : 0;
            if (count > 0) {
                if (!is_memory_expanded()) {
                    game_info_tabs_row(NULL, "No Expansion Pak, no cheats;", STL_GRAY, 0, NULL);
                    game_info_tabs_row(NULL, "your choices are kept.", STL_GRAY, 0, NULL);
                } else {
                    snprintf(text, sizeof(text), "%d of %d", cheat_menu_tab_on_count(), count);
                    tab_row("Cheats on", text);
                }
                if (cheats_to_add) {
                    game_info_tabs_row(NULL, "Add cheats...", STL_DEFAULT, ROW_CHEATS_ADD, "Open");
                }
                for (int i = 0; i < count; i++) {
                    game_info_tabs_switch_row(cheat_menu_tab_name(i), cheat_menu_tab_on(i), ROW_CHEAT_FIRST + i);
                }
                break;
            }
            if (cheats_to_add && !has_cheat_file) {
                snprintf(text, sizeof(text), (cheats_to_add == 1) ? "1 cheat to pick from." : "%d cheats to pick from.", cheats_to_add);
                game_info_tabs_row(NULL, text, STL_GRAY, 0, NULL);
                game_info_tabs_row(NULL, "Add cheats...", STL_DEFAULT, ROW_CHEATS_ADD, "Open");
                break;
            }
            if (!is_memory_expanded()) {
                game_info_tabs_row("Use cheats", "Needs the Expansion Pak", STL_GRAY, 0, NULL);
            } else {
                game_info_tabs_row("Use cheats", info->settings.cheats_enabled ? "On" : "Off",
                    info->settings.cheats_enabled ? STL_ORANGE : STL_DEFAULT, ROW_CHEATS_SWITCH, "Switch");
            }
            if (has_cheat_file) {
                game_info_tabs_row(NULL, "Its cheat file couldn't be", STL_GRAY, 0, NULL);
                game_info_tabs_row(NULL, "read, or holds no cheats.", STL_GRAY, 0, NULL);
            } else {
                game_info_tabs_row(NULL, "No cheat list for it yet:", STL_GRAY, 0, NULL);
                game_info_tabs_row(NULL, "make one on the Companion.", STL_GRAY, 0, NULL);
            }
            break;
        }
        default:
            break;
    }
}

static void tab_row_do (menu_t *menu, int action) {
    switch (action) {
        case ROW_CHEATS_SWITCH:
            set_cheat_option(menu, (void *) (intptr_t) !menu->load.rom_info.settings.cheats_enabled);
            sound_play_effect(SFX_SETTING);
            break;
        case ROW_CHEATS_ADD:
            video_preview_stop(); // the list covers the page
            if (cheat_add_open(menu)) {
                sound_play_effect(SFX_ENTER);
            } else {
                menu_show_error(menu, "Couldn't read the cheats");
            }
            break;
        default:
            if (action >= ROW_CHEAT_FIRST) {
                if (cheat_menu_tab_switch(action - ROW_CHEAT_FIRST)) { // written when the tab is left
                    sound_play_effect(SFX_SETTING);
                } else {
                    sound_play_effect(SFX_ERROR); // more than a game can run at once
                }
            }
            break;
        case ROW_RESTORE_SAVE:
            ui_components_context_menu_init(&restore_save_context_menu); // the dates, filled when the tab opened
            ui_components_context_menu_show(&restore_save_context_menu);
            sound_play_effect(SFX_ENTER);
            break;
        case ROW_NOTE_EDIT: {
            char note[GAME_NOTES_MAX + 1];
            game_notes_get(path_get(menu->load.rom_path), note, sizeof(note), NULL);
            letter_wheel_note_begin("Your note on this game", note, note_typed);
            letter_wheel_name_allow_empty(); // keeping it empty takes the note away
            sound_play_effect(SFX_ENTER);
            break;
        }
        case ROW_NOTE_CLEAR:
            note_clear_asking = true;
            sound_play_effect(SFX_SETTING);
            break;
    }
    tab_rows_stale = true; // filled again once it has closed
}

static void process (menu_t *menu) {
    if (game_start_opening()) {
        return; // the game is starting (game_start.h)
    }
    if (menu->actions.go_up || menu->actions.go_down || menu->actions.go_left || menu->actions.go_right
        || menu->actions.enter || menu->actions.back || menu->actions.options || menu->actions.settings || menu->actions.lz_context) {
        clip_rest_from = get_ticks_ms(); // a button: the box comes back, the clip waits
    }
    if (manual_reader_showing()) { // reading the manual (manual_reader.h)
        manual_reader_process(menu);
        clip_rest_from = get_ticks_ms();
        return;
    }
    if (cheat_add_showing()) { // picking cheats (cheat_add.h)
        if (cheat_add_process(menu)) {
            has_cheat_file = cheat_menu_available(path_get(menu->load.rom_path));
            tab_rows_stale = false;
            tab_rows_fill(menu); // with the ones just ticked
        }
        clip_rest_from = get_ticks_ms();
        return;
    }
    if (letter_wheel_naming()) { // writing a note (Notes tab)
        letter_wheel_name_process(menu);
        return;
    }
    if (note_clear_asking) {
        if (menu->actions.enter) {
            note_clear_asking = false;
            note_typed(menu, ""); // an empty note takes it away
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back) {
            note_clear_asking = false;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    if (ui_components_context_menu_process(menu, &options_context_menu)) {
        return;
    }
    if (ui_components_context_menu_process(menu, &restore_save_context_menu)) { // Saves > Restore save...
        return;
    }
    if (save_backup_prompt_process(menu)) { // "Go back to the save from ...?" is up
        return;
    }
    if (metadata_clear_prompt_process(menu)) { // "Clear this game's ...?" is up
        return;
    }

    if (show_expansion_pak_warning) {
        if (menu->actions.enter) {
            show_expansion_pak_warning = false;
            menu->load_pending.rom_file = true;
        } else if (menu->actions.back) {
            show_expansion_pak_warning = false;
            sound_play_effect(SFX_EXIT);
            if (simple_mode_on()) menu->next_mode = games_ui_origin();
        }
        return;
    }

    if (simple_mode_on()) { // this page only passes by on the way to the game (simple_mode.h): start it, or go back
        if (menu->actions.enter) {
            menu->load_pending.rom_file = true;
        } else if (menu->actions.back) {
            sound_play_effect(SFX_EXIT);
            menu->next_mode = games_ui_origin();
        }
        return;
    }

    if (menu->actions.enter && game_info_tabs_current() == GAME_INFO_TAB_MANUAL) { // the tab is the way into the reader
        video_preview_stop(); // its memory for the pages; the clip starts again on the way back
        manual_reader_start();
        return;
    }
    bool tab_used = game_info_tabs_process(menu); // on the rail up/down pick a tab and A goes in; inside, B comes back out
    if (tab_rows_stale || game_info_tabs_wants_rows()) {
        tab_rows_stale = false;
        tab_rows_fill(menu);
    }
    if (tab_used) {
        return;
    }
    if (!show_extra_info_message && achievements_ui_process(menu)) { // L flips to the achievements page and back; it takes the D-Pad there
        return;
    }

    int row_action = menu->actions.enter ? game_info_tabs_action() : 0;
    if (row_action) {
        tab_row_do(menu, row_action); // A on a row of Saves or Cheats
    } else if (menu->actions.settings) { // START: play, from any tab (A works inside the tabs)
        cheat_menu_tab_close(menu); // the Cheats tab's changes written before the game reads them
        if (rom_requires_missing_expansion_pak(menu)) {
            show_expansion_pak_warning = true;
            sound_play_effect(SFX_ERROR);
        } else {
            menu->load_pending.rom_file = true;
        }
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        menu->next_mode = games_ui_origin(); // back to the tab this was opened from
    } else if (menu->actions.lz_context && z_pressed()) { // Z: Options (L and R are kept for later groups of tabs)
        options_menu_fill(menu); // the advanced rows only when Settings asks for them; the game's status
        ui_components_context_menu_show(&options_context_menu);
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.go_right) {
        iterate_metadata_image(menu, 1);
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_left) {
        iterate_metadata_image(menu, -1);
        sound_play_effect(SFX_CURSOR);
    }
}

static void draw (menu_t *menu, surface_t *d) {
    rdpq_attach(d, NULL);
    if (game_start_page_gone()) { // the game is starting: only its animation (game_start.h)
        game_start_draw(menu);
        rdpq_detach_show();
        return;
    }
    if (passing) { // no page: the start animation over the plain background, or the loading bar
        ui_components_background_draw();
        if (game_start_opening()) {
            game_start_draw(menu);
        } else if (passing_ready()) {
            ui_components_loader_draw(0.0f, "Loading ROM...");
        }
        rdpq_detach_show();
        return;
    }

    if (manual_reader_showing()) {
        manual_reader_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (cheat_add_showing()) {
        ui_components_background_draw();
        cheat_add_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (!game_info_ui_backdrop_ready(menu)) ui_components_background_draw(); // the backdrop covers the whole screen
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    if (menu->load_pending.rom_file && menu->settings.loading_progress_bar_enabled) {
        ui_components_loader_draw(0.0f, NULL);
    } else {
#endif
#if 1 // redesigned main page (game_info_ui.c); set to 0 for the stock one
        (void) format_rom_expansion_pak_info; // only the stock page uses these two
        (void) format_rom_pak_feature_info;
        if (achievements_ui_showing()) achievements_ui_draw(menu); else
        game_info_ui_draw(menu, boxart, &(game_info_view_t) {
            .name = display_name_info(rom_filename),
            .description = format_rom_description(menu),
            .save = format_rom_save_type(rom_info_get_save_type(&menu->load.rom_info), menu->load.rom_info.features.controller_pak),
            .tv = format_rom_tv_type(rom_info_get_tv_type(&menu->load.rom_info)),
            .cheats = menu->load.rom_info.settings.cheats_enabled,
            .patches = menu->load.rom_info.settings.patches_enabled,
            .clear_rdram = menu->load.rom_info.settings.clear_rdram_enabled,
            .front_picture = (current_metadata_image_index == 0),
            .logo = logo,
            .logo_coming = !logo && (late == LATE_FIRST_FRAME || late == LATE_FIND_LOGO || late == LATE_READ_LOGO),
            .clip = (clip_path[0] && clip_rested()) ? clip_path : NULL,
        });
#else
        ui_components_layout_draw();

        ui_components_main_text_draw(
            STL_DEFAULT,
            ALIGN_CENTER, VALIGN_TOP,
            "%s\n"
            "%.20s\n",
            display_name_info(rom_filename),
            menu->load.rom_info.title
        );

        ui_components_main_text_draw(
            STL_DEFAULT,
            ALIGN_LEFT, VALIGN_TOP,
            "\n\n\n\t%.120s\n",
            format_rom_description(menu)
            
        );

        ui_components_main_text_draw(
            STL_DEFAULT,
            ALIGN_LEFT, VALIGN_TOP,
            "\n\n\n\n\n\n\n\n\n\n\n"
            "Save type:\t\t%s\n"
            "TV region:\t\t%s\n"
            "\n"
            "Expansion PAK:\t%s\n"
            "Rumble PAK:\t\t%s\n"
            "Transfer PAK:\t\t%s\n"
            "\n"
            "Datel Cheats:\t\t%s\n"
            "Patches:\t\t\t%s\n"
            "Clear RDRAM:\t\t%s\n"
            ,
            
            format_rom_save_type(rom_info_get_save_type(&menu->load.rom_info), menu->load.rom_info.features.controller_pak),
            format_rom_tv_type(rom_info_get_tv_type(&menu->load.rom_info)),
            format_rom_expansion_pak_info(menu->load.rom_info.features.expansion_pak),
            format_rom_pak_feature_info(menu->load.rom_info.features.rumble_pak),
            format_rom_pak_feature_info(menu->load.rom_info.features.transfer_pak),
            format_boolean_type(menu->load.rom_info.settings.cheats_enabled),
            format_boolean_type(menu->load.rom_info.settings.patches_enabled),
            format_boolean_type(menu->load.rom_info.settings.clear_rdram_enabled)
        );

        ui_components_actions_bar_text_draw(
            STL_DEFAULT,
            ALIGN_LEFT, VALIGN_TOP,
            "A: Launch ROM\n"
            "B: Back\n"
        );

        ui_components_actions_bar_text_draw(
            STL_DEFAULT,
            ALIGN_CENTER, VALIGN_TOP,
            "Start: Adv. Info\n"
            "◀ Change game image ▶\n"
        );

        ui_components_actions_bar_text_draw(
            STL_DEFAULT,
            ALIGN_RIGHT, VALIGN_TOP,
            "L|Z: Extra Info\n"
            "R: Adv. Options\n"
        );

        if (boxart != NULL) {
            ui_components_boxart_draw(boxart);
        }
#endif

        if (show_expansion_pak_warning) {
            ui_components_messagebox_draw(
                "This ROM requires an Expansion Pak\n"
                "which was not detected.\n\n"
                "It may not run correctly without one.\n\n"
                "A: Continue anyway, B: Cancel\n"
            );
        }

        save_backup_prompt_draw(); // restoring a save: the question, or how it went
        metadata_clear_prompt_draw(); // clearing its pictures or details: the question, or how it went
        ui_components_context_menu_draw(&options_context_menu);
        ui_components_context_menu_draw(&restore_save_context_menu); // Saves > Restore save...
        if (note_clear_asking) {
            ui_components_messagebox_draw("Clear your note on this game?\n\n^%02XA: Clear^00    ^%02XB: Keep^00", STL_RED, STL_GREEN);
        }
        letter_wheel_draw(); // writing a note: the keyboard (or the dial) over the page
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    }
#endif

    if (game_start_opening()) { // the page fading out under the box
        game_start_draw(menu);
        rdpq_detach_show();
        return;
    }
    animations_draw_late(menu->mode);  // Showy: a pop-up just closed shrinks away
    assistant_draw(menu);   // the assistant's fairy and bubble, when it is talking
    debug_stats_overlay_draw(); // Performance Overlay, if it is on

    rdpq_detach_show();
}

static void draw_progress (float progress) {
    surface_t *d = (progress >= 1.0f) ? display_get() : display_try_get();

    if (d) {
        rdpq_attach(d, NULL);

        ui_components_background_draw();

        ui_components_loader_draw(progress, "Loading ROM...");

        rdpq_detach_show();
    }
}

static void draw_creating_save (float progress) {
    surface_t *d = display_get();

    if (d) {
        rdpq_attach(d, NULL);

        ui_components_background_draw();

        ui_components_loader_draw(progress, "Creating initial save file...");

        rdpq_detach_show();
    }
}

static void load (menu_t *menu) {
    debugf("Load ROM: load function called\n");
    manual_reader_close(); // the game is about to go over its cart memory
    video_preview_stop(); // its memory and the RSP back before the game is loaded
    logo_read_end(); // started before its logo was all there
    late = LATE_DONE;
    save_backup_before_launch(menu); // keep a copy of the save as it is before this session
    cart_load_err_t err;
    if (game_start_load_begin()) { // the cartridge goes into the console as it loads (game_start.h)
        err = cart_load_n64_rom_and_save(menu, game_start_progress, game_start_progress);
    } else {
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    if (!menu->settings.loading_progress_bar_enabled) {
        err = cart_load_n64_rom_and_save(menu, NULL, NULL);
    } else  {
        err = cart_load_n64_rom_and_save(menu, draw_progress, draw_creating_save);
    }
#else
    err = cart_load_n64_rom_and_save(menu, draw_progress, draw_creating_save);
#endif
    }

    if (err != CART_LOAD_OK) {
        game_start_end();
        menu_show_error(menu, cart_load_convert_error_message(err));
        return;
    }
    game_start_finish(); // the rest of the animation, ending on black
    game_start_end();

    bookkeeping_history_add(&menu->bookkeeping, menu->load.rom_path, NULL, BOOKKEEPING_TYPE_ROM);
    play_stats_record(path_get(menu->load.rom_path), menu->current_time); // times played, last played, the session for time played
    region_pick_launched(menu, path_get(menu->load.rom_path), menu->load.rom_info.game_code); // SummerStation64: a region's copy started three times running becomes the game's cover

    menu->next_mode = MENU_MODE_BOOT;

    menu->boot_params->device_type = BOOT_DEVICE_TYPE_ROM;
    menu->boot_params->detect_cic_seed = rom_info_get_cic_seed(&menu->load.rom_info, &menu->boot_params->cic_seed);
    switch (rom_info_get_tv_type(&menu->load.rom_info)) {
        case ROM_TV_TYPE_PAL: menu->boot_params->tv_type = BOOT_TV_TYPE_PAL; break;
        case ROM_TV_TYPE_NTSC: menu->boot_params->tv_type = BOOT_TV_TYPE_NTSC; break;
        case ROM_TV_TYPE_MPAL: menu->boot_params->tv_type = BOOT_TV_TYPE_MPAL; break;
        default: menu->boot_params->tv_type = BOOT_TV_TYPE_PASSTHROUGH; break;
    }

    // Handle cheat codes only if Expansion Pak is present and cheats are enabled
    if (is_memory_expanded() && menu->load.rom_info.settings.cheats_enabled) {
        cheat_ready_load(path_get(menu->load.rom_path)); // the game's cheat file, unless the editor has its codes (cheat_ready.h)
        uint32_t tmp_cheats[MAX_CHEAT_CODE_ARRAYLIST_SIZE];
        size_t cheat_item_count = generate_enabled_cheats_array(get_cheat_codes(), tmp_cheats);

        if (cheat_item_count > 2) { // account for at least one valid cheat code (address and value), excluding the last two 0s
            // Allocate memory for the cheats array
            uint32_t *cheats = malloc(cheat_item_count * sizeof(uint32_t));
            if (cheats) {
                memcpy(cheats, tmp_cheats, cheat_item_count * sizeof(uint32_t));
                for (size_t i = 0; i + 1 < cheat_item_count; i += 2) {
                    debugf("Cheat %u: Address: 0x%08lX, Value: 0x%08lX\n", i / 2, cheats[i], cheats[i + 1]);
                }
                debugf("Cheats enabled, %u cheats found\n", cheat_item_count / 2);
                menu->boot_params->cheat_list = cheats;
            } else {
                debugf("Failed to allocate memory for cheat list\n");
                menu->boot_params->cheat_list = NULL;
            }
        } else {
            debugf("Cheats enabled, but no cheats found\n");
            menu->boot_params->cheat_list = NULL;
        }
    } else {
        debugf("Cheats disabled or Expansion Pak not present\n");
        menu->boot_params->cheat_list = NULL;
    }

    // SummerStation64: the RetroAchievements experiment (boot/ra_hook.h): hidden option ra_test,
    // Super Mario 64 (USA) with the Expansion Pak only; the PC chooses what to copy each frame.
    bool ra_test = options_get(OPTION_RA_TEST) && is_memory_expanded() && (memcmp(menu->load.rom_info.game_code, "NSME", 4) == 0);
    ra_hook_arm(ra_test);
    sc64_keep_rom_write = ra_test;
    if (ra_test) {
        ra_hook_note_game(path_get(menu->load.rom_path), (uint32_t) file_get_size(path_get(menu->load.rom_path)), menu->load.rom_info.game_code);
    }
    debugf("ra test: option %d, Expansion Pak %d, game code %.4s -> %s\n", options_get(OPTION_RA_TEST), (int) is_memory_expanded(),
           menu->load.rom_info.game_code, ra_test ? "the copy loop is armed (list at 0x13B00000)" : "off");

    menu->boot_params->clear_rdram = menu->load.rom_info.settings.clear_rdram_enabled;
}

static void deinit (void) {
    game_start_end();
    manual_reader_close();
    achievements_ui_close();
    logo_free();
    video_preview_stop();
    clip_path[0] = '\0';
    baked_art_release(boxart);
    boxart = NULL;
    current_metadata_image_index = 0;
    metadata_images_scanned = false;

    // Clear availability cache
    for (uint16_t i = 0; i < metadata_image_filename_cache_length; i++) {
        metadata_image_available[i] = false;
    }
}


void view_load_rom_init (menu_t *menu) {
    bool launch = controls_consume_launch_request(); // quick launch, or Simple Mode
    passing = false;
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    if (!menu->settings.rom_autoload_enabled) {
#endif
        if (menu->load.rom_path) {
            rom_info_free_meta(&menu->load.rom_info);
            path_free(menu->load.rom_path);
        }
        advanced_homebrew_info_computed = false;
        memset(&advanced_homebrew_libdragon_version, 0, sizeof(advanced_homebrew_libdragon_version));

        if(menu->load.load_history_id != -1) {
            menu->load.rom_path = path_clone(menu->bookkeeping.history_items[menu->load.load_history_id].primary_path);
        } else if(menu->load.load_favorite_id != -1) {
            menu->load.rom_path = path_clone(menu->bookkeeping.favorite_items[menu->load.load_favorite_id].primary_path);
        } else {
            menu->load.rom_path = path_clone_push(menu->browser.directory, menu->browser.entry->name);
        }

        rom_filename = path_last_get(menu->load.rom_path);
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    }
#endif 

    if (show_extra_info_message) {
        show_extra_info_message = false;
    }
    if (show_advanced_info_message) {
        show_advanced_info_message = false;
    }
    show_expansion_pak_warning = false;

    debugf("Load ROM: loading ROM info from %s\n", path_get(menu->load.rom_path));
    uint32_t opened_at = get_ticks_ms(); // how long each part of opening takes, for the log
    rom_err_t err = rom_config_load(menu->load.rom_path, &menu->load.rom_info);
    if (err != ROM_OK) {
        rom_info_free_meta(&menu->load.rom_info);
        path_free(menu->load.rom_path);
        menu->load.rom_path = NULL;
        //disable the attempt at loading the favorite / history
        menu->load.load_history_id = -1;
        menu->load.load_favorite_id = -1;
        // FIXME: use bookkeeping_favorite_remove() here instead of just showing an error and leaving the broken favorite / history item in place
        menu_show_error(menu, convert_error_message(err));
        return;
    }
    game_index_homebrew_by_title(menu->load.rom_info.game_code); // SummerStation64: homebrew without a proper code finds its art by title

    if (!is_memory_expanded()) {
        menu->load.rom_info.settings.cheats_enabled = false;
    }

    if (menu->load.rom_info.meta.size_limit_exceeded) {
        menu_show_error(menu, "ROM metadata was skipped\nmetadata.ini exceeds size limit");
    }

    uint32_t details_at = get_ticks_ms();
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    if (!menu->settings.rom_autoload_enabled) {
#endif
        current_metadata_image_index = 0;
        boxart = baked_art_open(menu->storage_prefix, menu->load.rom_info.game_code, menu->load.rom_info.title, IMAGE_BOXART_FRONT);
        ui_components_context_menu_init(&options_context_menu);
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    }
#endif
    uint32_t cover_at = get_ticks_ms();
    has_cheat_file = cheat_menu_available(path_get(menu->load.rom_path));
    cheats_to_add = launch ? 0 : cheat_add_available(menu);
    game_info_tabs_open(); // the rows filled again; the tab shown stays (game_info_tabs.h)
    save_peek_open(menu); // the save panel: read once this page shows (save_peek.h)
    game_info_box_open(menu); // the box's side pictures or cartridge, after the first frame
    game_info_tabs_grey(GAME_INFO_TAB_NOTES, !game_notes_get(path_get(menu->load.rom_path), NULL, 0, NULL)); // a note: not greyed
    note_clear_asking = false;
    if (launch || !manual_reader_open(menu->load.rom_info.game_code)) {
        game_info_tabs_hide(GAME_INFO_TAB_MANUAL); // no manual on the card
    }
    game_info_tabs_grey(GAME_INFO_TAB_CHEATS, !has_cheat_file && !cheats_to_add && !menu->load.rom_info.settings.cheats_enabled);
    game_info_tabs_grey(GAME_INFO_TAB_SAVES, rom_info_get_save_type(&menu->load.rom_info) == SAVE_TYPE_NONE && !menu->load.rom_info.features.controller_pak);
    ui_components_context_menu_init(&restore_save_context_menu); // shut
    achievements_ui_open(path_get(menu->load.rom_path)); // which achievements the card holds for it (achievements.h)
    logo_free(); // back from the cheat code editor, which doesn't close this screen
    passing = launch && !rom_requires_missing_expansion_pak(menu);
    passing_since = get_ticks_ms();
    clip_path[0] = '\0';
    late = passing ? LATE_DONE : LATE_FIRST_FRAME; // its logo and clip, once the page is up (passing: they would never be seen)
    clip_rest_from = get_ticks_ms(); // the box first
    debugf("Game info: opened in %d ms (details %d, cover %d, tabs %d)\n", (int) (get_ticks_ms() - opened_at),
        (int) (details_at - opened_at), (int) (cover_at - details_at), (int) (get_ticks_ms() - cover_at));

    if (passing) {
        menu->load_pending.rom_file = true;
    } else if (launch && simple_mode_on()) {
        show_expansion_pak_warning = true; // asks at once: there is no page to stop at
    }
}

void view_load_rom_display (menu_t *menu, surface_t *display) {
    bool bar = false;
    if (!passing) {
        process(menu);
    } else if (menu->load_pending.rom_file && passing_ready()) {
        menu->load_pending.rom_file = false;
        game_info_ui_pass_by(menu, boxart); // the box leaves from the cover's place on the row
        bar = !game_start_begin(menu, boxart);
    }

    uint32_t draw_began = get_ticks_ms();
    draw(menu, display);
    if (late == LATE_FIRST_FRAME) {
        debugf("Game info: first frame drawn in %d ms\n", (int) (get_ticks_ms() - draw_began));
    }
    if (!passing) {
        if (!game_start_opening() && !menu->load_pending.rom_file) {
            late_poll(menu); // the title logo and the clip, a step a frame
        }
        save_peek_poll(menu); // the save and the game's icons, after the first frame is up
        game_info_box_poll(); // the box's pictures, one a frame
        if (!game_start_opening() && !menu->load_pending.rom_file) {
            manual_reader_poll(game_info_tabs_current() == GAME_INFO_TAB_MANUAL); // its pages, while the tab or the reader shows
        }
    }

    if (bar) {
        load(menu); // Loading Bar: no opening to wait for
    } else if (menu->load_pending.rom_file && !passing) {
        menu->load_pending.rom_file = false;
        if (!game_start_begin(menu, boxart)) { // Box Opens plays its opening first (game_start.h)
            load(menu);
        }
    } else if (game_start_ready()) {
        load(menu);
    }

    if (menu->next_mode != MENU_MODE_LOAD_ROM) {
        cheat_menu_tab_close(menu); // leaving Game info: the Cheats tab's changes written
        game_info_tabs_close();
        save_peek_close();
        game_info_box_close();
    }
    if (menu->next_mode != MENU_MODE_LOAD_ROM && menu->next_mode != MENU_MODE_DATEL_CODE_EDITOR) {
        menu->load.load_history_id = -1;
        menu->load.load_favorite_id = -1;
        deinit();
    }
}
