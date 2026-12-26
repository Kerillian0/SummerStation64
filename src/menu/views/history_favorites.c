#include "../wallpaper.h"
#include "../avatar_crop.h"
#include "../overlay.h"
#include "../accent_follow.h"
#include "../cover_list.h"
#include "../cover_grid.h"
#include <stdarg.h>
#include "../assistant.h"
#include "../attract.h"
#include "../assistant_ask.h"
#include "../animations.h"
#include "../debug_stats.h"
#include "../bookkeeping.h"
#include "../fonts.h"
#include "../ui_components/constants.h"
#include "../sound.h"
#include "../hidden_games.h"
#include "../collection_edit.h"
#include "../letter_wheel.h"
#include "views.h"
#include "../controls.h"
#include "utils/fs.h" // file_exists: a game whose file is gone
#include "../display_name.h"
#include "../games_ui.h"
#include "../cover_row.h"
#include "../tabs.h"
#include "../simple_mode.h"
#include "../showcase.h"
#include "../start_menu.h"
#include "../favorite_toggle.h"
#include "../game_status.h"
#include "../menu_features.h"


typedef enum {
    BOOKKEEPING_TAB_CONTEXT_HISTORY,
    BOOKKEEPING_TAB_CONTEXT_FAVORITE,
    BOOKKEEPING_TAB_CONTEXT_NONE
} bookkeeping_tab_context_t;


// Both tabs are rows of covers now. 0 brings the stock text lists back.
#define COVER_ROWS  (1)

static bookkeeping_tab_context_t tab_context = BOOKKEEPING_TAB_CONTEXT_NONE;
static int selected_item = -1;
static bookkeeping_item_t *item_list;
static uint16_t item_max = 0;

static bool confirm_remove = false;  // "Remove this favorite?" is showing
static bool confirm_hide = false;    // "Hide from the cover tabs?" is showing
static bool confirm_missing = false; // "This game's file is gone: remove it?" is showing

// Z on the cover rows: the same Options as on the Games tab.
static void row_random (menu_t *menu, void *arg) {
    cover_row_random();
}
static void row_wallpaper (menu_t *menu, void *arg) {
    sound_play_effect(wallpaper_use_cover(menu, cover_list_current(menu)->selected) ? SFX_SETTING : SFX_ERROR);   /* the wallpaper changes behind */
}
static void row_make_avatar (menu_t *menu, void *arg) {
    if (!avatar_crop_open(menu, cover_list_current(menu)->selected)) {
        sound_play_effect(SFX_ERROR);   /* no cover loaded */
    }
}
static void row_ask_hide (menu_t *menu, void *arg) {
    confirm_hide = true;
}
static void row_add_to_collection (menu_t *menu, void *arg);
static void row_favorite (menu_t *menu, void *arg);
static void row_game_info (menu_t *menu, void *arg);
static void row_ask (menu_t *menu, void *arg) {
    assistant_ask_open(true);     // the assistant's questions, a page of Settings; B comes back here
    menu->next_mode = MENU_MODE_SETTINGS_EDITOR;
}
static char row_ask_text[40];
// Every row the menu can have; row_menu_show() copies the ones that apply into row_context_menu.
#define ROW_MENU_ROWS \
    { .text = "Random game", .action = row_random }, \
    { .text = "Add to Favorites", .action = row_favorite }, \
    { .text = "Game info", .action = row_game_info }, \
    { .text = "Add to collection...", .action = row_add_to_collection }, \
    { .text = "Status" },   /* opens game_status_menu() */ \
    { .text = "Use as wallpaper", .action = row_wallpaper }, \
    { .text = "Make profile picture", .action = row_make_avatar }, \
    { .text = "Hide this game", .action = row_ask_hide }, \
    { .text = "Ask...", .action = row_ask }, \
    COMPONENT_CONTEXT_MENU_LIST_END,
static component_context_menu_t row_menu_rows = { .list = { ROW_MENU_ROWS } };
static component_context_menu_t row_context_menu = { .list = { ROW_MENU_ROWS } };
static void row_menu_show (menu_t *menu, bool favorites) {
    const char *path = path_get(item_list[selected_item].primary_path);
    int n = 0;
    for (int i = 0; row_menu_rows.list[i].text != NULL; i++) {
        __typeof__(row_menu_rows.list[0]) row = row_menu_rows.list[i];
        if (row.action == row_favorite) {
            // On Favorites every game is one, and taking it out asks first.
            row.text = favorites ? "Remove from Favorites" : favorite_toggle_text(menu, path);
        } else if (row.action == row_ask) {
            snprintf(row_ask_text, sizeof(row_ask_text), "Ask %s...", assistant_name());
            row.text = row_ask_text;
        } else if (row.action == NULL) {
            if (!features_enabled(FEATURE_GAME_STATUS)) {
                continue;   // Game Status switched off
            }
            row.text = game_status_row_text(path);  // "Status: Beaten", opening the list of statuses
            row.submenu = game_status_menu(path);
        }
        row_context_menu.list[n++] = row;
    }
    row_context_menu.list[n] = (__typeof__(row_context_menu.list[0])) COMPONENT_CONTEXT_MENU_LIST_END;
    ui_components_context_menu_init(&row_context_menu);     // counts the rows
    ui_components_context_menu_show(&row_context_menu);
}

static void open_selected (menu_t *menu);

static void row_game_info (menu_t *menu, void *arg) {
    if (selected_item != -1) {
        open_selected(menu);
    }
}

static void row_favorite (menu_t *menu, void *arg) {
    if (selected_item == -1) {
        return;
    }
    if (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
        confirm_remove = true;
        return;
    }
    favorite_toggle(menu, path_get(item_list[selected_item].primary_path), item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_DISK);
}

// Put the selected game in the player's own collections (collection_edit.h).
static void row_add_to_collection (menu_t *menu, void *arg) {
    if (selected_item != -1) {
        collection_edit_pick(path_get(item_list[selected_item].primary_path));
    }
}


static void item_reset_selected(menu_t *menu) {
    selected_item = -1;

    for(uint16_t i=0; i<item_max; i++) {
        if(item_list[i].bookkeeping_type != BOOKKEEPING_TYPE_EMPTY) {
            selected_item = i;
            break;
        }
    }  
}

static void item_move_next() {
    int last = selected_item;

    do
    {
        selected_item++;

        if(selected_item >= item_max) {
            selected_item = last;
            break;
        } else if(item_list[selected_item].bookkeeping_type != BOOKKEEPING_TYPE_EMPTY) {
            sound_play_effect(SFX_CURSOR);
            break;
        }
    } while (true);  
}

static void item_move_previous() {
    int last = selected_item;
    do
    {
        selected_item--;

        if(selected_item < 0) {
            selected_item = last;
            break;
        } else if(item_list[selected_item].bookkeeping_type != BOOKKEEPING_TYPE_EMPTY) {
            sound_play_effect(SFX_CURSOR);
            break;
        }
    } while (true);
}

static void open_selected (menu_t *menu) {
    // A file renamed or replaced since it was added: the stock menu went on to
    // "Couldn't open ROM file". Ask whether to take it off the list instead.
    if (item_list[selected_item].primary_path && !file_exists(path_get(item_list[selected_item].primary_path))) {
        debugf("recent/favorites: %s is no longer on the card\n", path_get(item_list[selected_item].primary_path));
        controls_consume_launch_request();  // a quick launch must not carry over to another game
        confirm_missing = !simple_mode_on();    // nothing is taken off the list there (simple_mode.h)
        sound_play_effect(SFX_ERROR);
        return;
    }
    if(tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
        menu->load.load_favorite_id = selected_item;
        menu->load.load_history_id = -1;
    } else if(tab_context == BOOKKEEPING_TAB_CONTEXT_HISTORY) {
        menu->load.load_history_id = selected_item;
        menu->load.load_favorite_id = -1;
    }           

    if(item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_DISK) {
        menu->next_mode = MENU_MODE_LOAD_DISK;
        sound_play_effect(SFX_ENTER);
    } else if(item_list[selected_item].bookkeeping_type == BOOKKEEPING_TYPE_ROM) {
        menu->next_mode = MENU_MODE_LOAD_ROM;
        sound_play_effect(SFX_ENTER);
    }
}

static void process(menu_t *menu) {
    if (avatar_crop_process(menu)) {
        return; // framing a profile picture on a cover (avatar_crop.h)
    }
    avatar_crop_take_note();    /* the picture changing on the tab bar says it */
    if (start_menu_process(menu)) {
        return; // the START menu is open
    }

    if (collection_edit_process(menu)) {
        return; // putting the game in collections, or naming a new one
    }
    if (COVER_ROWS && ui_components_context_menu_process(menu, &row_context_menu)) {
        return; // the Options menu is open
    }

    // Hiding a game asks first (hidden_games.h).
    if (confirm_hide) {
        if (menu->actions.enter && selected_item != -1) {
            confirm_hide = false;
            hidden_games_set(path_get(item_list[selected_item].primary_path), true);
            menu->browser.reload = true;    // the Games list leaves it out too
            if (COVER_ROWS) cover_row_open(menu, item_list, item_max); // the row changed: build it again
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back || menu->actions.options) {
            confirm_hide = false;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }

    // A game whose file is gone: take it off the list, or keep it.
    if (confirm_missing) {
        if (menu->actions.enter && selected_item != -1) {
            confirm_missing = false;
            if (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
                bookkeeping_favorite_remove(&menu->bookkeeping, selected_item);
            } else {
                bookkeeping_history_remove(&menu->bookkeeping, selected_item);
            }
            item_reset_selected(menu);
            if (COVER_ROWS) cover_row_open(menu, item_list, item_max); // the list changed: build the row again
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back || menu->actions.options) {
            confirm_missing = false;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }

    // Removing a favorite asks first.
    if (confirm_remove) {
        if (menu->actions.enter && selected_item != -1) {
            confirm_remove = false;
            bookkeeping_favorite_remove(&menu->bookkeeping, selected_item);
            item_reset_selected(menu);
            if (COVER_ROWS) cover_row_open(menu, item_list, item_max); // the list changed: build the row again
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back || menu->actions.options) {
            confirm_remove = false;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    if (COVER_ROWS) {
        // A row of covers: left/right move along it, L/R switch tabs.
        controls_remap_tabs(menu, true);
        selected_item = cover_row_process(menu);
        menu->actions.go_up = false;
        menu->actions.go_down = false;
    } else {
        controls_remap_tabs(menu, false); // L/R tabs, Z options
    }
    if(menu->actions.go_down) {
        item_move_next();   
    } else if(menu->actions.go_up) {
        item_move_previous();
    } else if(menu->actions.enter && selected_item != -1) {
        open_selected(menu);
    } else if (menu->actions.go_left || menu->actions.go_right) {
        // L and R: the tab before or after this one, in the player's order.
        games_tab_t here = (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) ? GAMES_TAB_FAVORITES : GAMES_TAB_RECENT;
        tabs_open(menu, tabs_step(here, menu->actions.go_right ? 1 : -1));
        tabs_slide_begin(menu, menu->actions.go_right ? 1 : -1); // the new tab's covers slide in from that side
        sound_play_effect(SFX_TAB);
    } else if (menu->actions.settings) {
        menu->next_mode = MENU_MODE_SETTINGS_EDITOR; // START opens Settings at once
        sound_play_effect(SFX_SETTING);
    } else if (COVER_ROWS && menu->actions.options && selected_item != -1) {
        row_menu_show(menu, tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE);
        sound_play_effect(SFX_SETTING);
    } else if (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE && menu->actions.options && selected_item != -1) {
        confirm_remove = true;
        sound_play_effect(SFX_SETTING);
    }
}

static void draw_list(menu_t *menu, surface_t *display) {
    if(selected_item != -1) {
        float highlight_y = GAMES_UI_LIST_TOP + (selected_item * 19 * 2);

        ui_components_box_draw(
            VISIBLE_AREA_X0,
            highlight_y,
            VISIBLE_AREA_X0 + FILE_LIST_HIGHLIGHT_WIDTH + LIST_SCROLLBAR_WIDTH,
            highlight_y + 39,
            FILE_LIST_HIGHLIGHT_COLOR
        );
    }

    char buffer[1024];
    buffer[0] = 0;

    for(uint16_t i=0; i < item_max; i++) {   
        if(path_has_value(item_list[i].primary_path)) {
            snprintf(buffer + strlen(buffer), sizeof(buffer) - strlen(buffer), "%d  : %s\n", (i+1), display_name_file(path_last_get(item_list[i].primary_path)));
        } else {
            snprintf(buffer + strlen(buffer), sizeof(buffer) - strlen(buffer), "%d  : \n", (i+1));
        }

        if(path_has_value(item_list[i].secondary_path)) {
            snprintf(buffer + strlen(buffer), sizeof(buffer) - strlen(buffer), "     %s\n", display_name_file(path_last_get(item_list[i].secondary_path)));
        } else {
            snprintf(buffer + strlen(buffer), sizeof(buffer) - strlen(buffer), "\n");
        }
    }

    int nbytes = strlen(buffer);
    rdpq_text_printn(
        &(rdpq_textparms_t) {
            .width = VISIBLE_AREA_WIDTH - (TEXT_MARGIN_HORIZONTAL * 2),
            .height = LAYOUT_ACTIONS_SEPARATOR_Y - OVERSCAN_HEIGHT - (TEXT_MARGIN_VERTICAL * 2),
            .align = ALIGN_LEFT,
            .valign = VALIGN_TOP,
            .wrap = WRAP_ELLIPSES,
            .line_spacing = TEXT_OFFSET_VERTICAL,
        },
        FNT_DEFAULT,
        VISIBLE_AREA_X0 + TEXT_MARGIN_HORIZONTAL,
        GAMES_UI_LIST_TOP,
        buffer,
        nbytes
    );           
}

static void draw(menu_t *menu, surface_t *display) {
    rdpq_attach(display, NULL);

    if (COVER_ROWS) games_ui_set_grid(cover_grid_on() && cover_list_current(menu)->entries > 0);    // a grid of covers (cover_grid.h)
    if (COVER_ROWS) wallpaper_cover_row(menu, cover_list_current(menu)->selected);  // Wallpaper: Selected Cover (wallpaper.h)
    overlay_here();     // snow, leaves... behind the covers (overlay.h)
    if (COVER_ROWS) accent_follow_cover_row(menu, cover_list_current(menu)->selected);  // Accent From Cover (accent_follow.h)
    ui_components_background_draw();

    if(tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
        games_ui_topbar_draw(menu, GAMES_TAB_FAVORITES);
    } else if(tab_context == BOOKKEEPING_TAB_CONTEXT_HISTORY) {
        games_ui_topbar_draw(menu, GAMES_TAB_RECENT);
    }

    // (the redesigned screens have no frame)

    if (COVER_ROWS) {
        if (letter_wheel_keyboard_showing()) {
            // the naming keyboard hides the covers: not drawing them saves about 30 ms a frame
        } else if (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) {
            cover_row_draw(menu, "No favorites yet\n\nAdd one from a game's info screen: Options", "Options");
        } else {
            cover_row_draw(menu, "No games played yet", "Options");
        }
        if (!letter_wheel_keyboard_showing()) {
            if (!games_ui_minimal() && !games_ui_grid_here()) games_ui_hint_right_draw(0, "START", "Settings");   // Look > Style > Minimal, or a grid: none
        }
        ui_components_context_menu_draw(&row_context_menu);
        letter_wheel_draw();    // naming a new collection
        collection_edit_draw();
        start_menu_draw();
        if (confirm_hide && selected_item != -1) {
            ui_components_messagebox_draw(
                "Hide from the cover tabs?\n\n"
                "%s\n\n"
                "^%02XA: Hide^00    ^%02XB: Keep^00\n"
                "Z in the Folders tab unhides it.",
                display_name_file(path_last_get(item_list[selected_item].primary_path)), STL_RED, STL_GREEN
            );
        }
        if (confirm_missing && selected_item != -1) {
            ui_components_messagebox_draw(
                "This game's file is no longer on the card:\n\n"
                "%s\n\n"
                "Remove it from %s?\n\n"
                "^%02XA: Remove^00    ^%02XB: Keep^00",
                path_last_get(item_list[selected_item].primary_path),
                (tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE) ? "Favorites" : "Recent", STL_RED, STL_GREEN
            );
        }
        if (confirm_remove && selected_item != -1) {
            ui_components_messagebox_draw(
                "Remove from Favorites?\n\n"
                "%s\n\n"
                "^%02XA: Remove^00    ^%02XB: Keep^00",
                display_name_file(path_last_get(item_list[selected_item].primary_path)), STL_RED, STL_GREEN
            );
        }
        avatar_crop_draw();     // framing a profile picture on a cover
        animations_draw_late(menu->mode);  // Showy: a pop-up just closed shrinks away
        attract_draw_dim();     // attract mode: the tab bar, panel and hints dimmed
        assistant_draw(menu);   // the assistant's fairy and bubble, when it is talking
        simple_mode_draw();     // L + R + Z held: leaving Simple Mode
        debug_stats_overlay_draw(); // Performance Overlay, if it is on
        rdpq_detach_show();
        return;
    }

    draw_list(menu, display);

    if(selected_item != -1) {
        ui_components_actions_bar_text_draw(
            STL_DEFAULT,
            ALIGN_LEFT, VALIGN_TOP,
            "%s\n"
            "\n",
            controls_rom_hint()
        );
        
        if(tab_context == BOOKKEEPING_TAB_CONTEXT_FAVORITE && selected_item != -1) {
            ui_components_actions_bar_text_draw(
                STL_DEFAULT,
                ALIGN_RIGHT, VALIGN_TOP,
                "Z: Remove item\n"
                "\n"
            );
        }
    }

    ui_components_actions_bar_text_draw(
        STL_DEFAULT,
        ALIGN_CENTER, VALIGN_TOP,
        "START: Settings\n"
        "\n"
    );    

    start_menu_draw();
    animations_draw_late(menu->mode);  // Showy: a pop-up just closed shrinks away
    assistant_draw(menu);   // the assistant's fairy and bubble, when it is talking
    debug_stats_overlay_draw(); // Performance Overlay, if it is on

    rdpq_detach_show();   
}

void view_favorite_init (menu_t *menu) {
    tab_context = BOOKKEEPING_TAB_CONTEXT_FAVORITE;
    confirm_remove = false;
    confirm_missing = false;
    start_menu_init();
    ui_components_context_menu_init(&row_context_menu); // closed until Z is pressed
    games_ui_set_origin(MENU_MODE_FAVORITE);
    cover_layout_use_tab(GAMES_TAB_FAVORITES);
    item_list = menu->bookkeeping.favorite_items;
    item_max = FAVORITES_COUNT;

    item_reset_selected(menu);
    if (COVER_ROWS) cover_row_open(menu, item_list, item_max);
}

void view_favorite_display (menu_t *menu, surface_t *display) {
    process(menu);
    if (COVER_ROWS && menu->next_mode == MENU_MODE_FAVORITE && showcase_frame(menu, display)) {
        return;     // Attract Mode's Showcase (showcase.h)
    }
    draw(menu, display); 
    if (COVER_ROWS && menu->next_mode == MENU_MODE_FAVORITE) cover_row_after_draw(menu);
    if (menu->next_mode != MENU_MODE_FAVORITE) cover_row_close(menu); // free the covers before another screen loads its own
}

void view_history_init (menu_t *menu) {
    tab_context = BOOKKEEPING_TAB_CONTEXT_HISTORY;
    confirm_missing = false;
    start_menu_init();
    ui_components_context_menu_init(&row_context_menu); // closed until Z is pressed
    games_ui_set_origin(MENU_MODE_HISTORY);
    cover_layout_use_tab(GAMES_TAB_RECENT);
    item_list = menu->bookkeeping.history_items;
    item_max = HISTORY_COUNT;

    item_reset_selected(menu);
    if (COVER_ROWS) cover_row_open(menu, item_list, item_max);
}

void view_history_display (menu_t *menu, surface_t *display) {
    process(menu);
    if (COVER_ROWS && menu->next_mode == MENU_MODE_HISTORY && showcase_frame(menu, display)) {
        return;     // Attract Mode's Showcase (showcase.h)
    }
    draw(menu, display); 
    if (COVER_ROWS && menu->next_mode == MENU_MODE_HISTORY) cover_row_after_draw(menu);
    if (menu->next_mode != MENU_MODE_HISTORY) cover_row_close(menu); // free the covers before another screen loads its own
}
