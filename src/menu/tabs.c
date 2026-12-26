/**
 * @file tabs.c
 * @brief Which tabs are on the tab bar, and in what order.
 */

#include <libdragon.h>
#include <string.h>
#include <strings.h>
#include "menu_features.h"
#include "menu_options.h"
#include "collections.h"
#include "tab_names.h"
#include "simple_mode.h"
#include "tabs.h"

static bool folders_wanted = false;
static bool homebrew_wanted = false;
static bool collections_wanted = false;
static bool retro_wanted = false;
static bool hacks_wanted = false;
static games_tab_t pinned_wanted = GAMES_TAB_COUNT;

static const option_t places[TABS_PLACES] = { OPTION_TAB1, OPTION_TAB2, OPTION_TAB3, OPTION_TAB4, OPTION_TAB5, OPTION_TAB6, OPTION_TAB7, OPTION_TAB8 };

const char *tabs_choice_name (int choice) {
    switch (choice) {
        case TAB_CHOICE_GAMES: return "Games";
        case TAB_CHOICE_FAVORITES: return "Favorites";
        case TAB_CHOICE_FOLDERS: return "Folders";
        case TAB_CHOICE_RECENT: return "Recent";
        case TAB_CHOICE_HOMEBREW: return "Homebrew";
        case TAB_CHOICE_COLLECTIONS: return "Collections";
        case TAB_CHOICE_RETRO: return "Retro";
        case TAB_CHOICE_HACKS: return "Hacks";
        case TAB_CHOICE_NONE: return "None";
        default: break;
    }
    int id = choice - TAB_CHOICE_COLLECTION;
    if (id < 0 || id >= COLLECTIONS_IDS) {
        return "";
    }
    /* Once the Games list has been read, only collections that have games (or are the player's own). */
    bool known = (collections_count() > 0) ? collections_exists(id) : (collections_name(id)[0] != '\0');
    return known ? collections_name(id) : "";
}

int tabs_pinned_collection (games_tab_t tab) {
    if (simple_mode_list()) {
        int k = simple_mode_collection();   /* the ticked games, in the first place whatever that holds (simple_mode.h) */
        return (tab == GAMES_TAB_PINNED1 && k >= 0) ? collections_mine_id(k) : -1;
    }
    if (tab < GAMES_TAB_PINNED1 || tab > GAMES_TAB_PINNED8) {
        return -1;
    }
    int id = options_get(places[tab - GAMES_TAB_PINNED1]) - TAB_CHOICE_COLLECTION;
    return (id >= 0 && id < COLLECTIONS_IDS) ? id : -1;
}

static games_tab_t tab_of (int place);

/* "/Games/Utilities" -> "Utilities". */
static const char *folder_last (const char *folder) {
    const char *slash = strrchr(folder, '/');
    return (slash && slash[1]) ? slash + 1 : folder;
}

/* A folder as kept here: from the top of the card, no "sd:", no slash at the end. */
static void tidy (char *out, size_t size, const char *folder) {
    const char *from = strstr(folder, ":/");
    from = from ? from + 1 : folder;
    snprintf(out, size, "%s", from);
    size_t length = strlen(out);
    while (length > 1 && out[length - 1] == '/') {
        out[--length] = '\0';
    }
}

const char *tabs_place_choice_name (int place, int choice) {
    if (choice == TAB_CHOICE_FOLDER) {
        const char *folder = tab_names_folder(place);
        return folder[0] ? folder_last(folder) : "";
    }
    return tabs_choice_name(choice);
}

const char *tabs_place_usual_name (int place) {
    if (place < 0 || place >= TABS_PLACES) {
        return "";
    }
    return tabs_place_choice_name(place, options_get(places[place]));
}

const char *tabs_pinned_folder (games_tab_t tab) {
    if (simple_mode_list() || tab < GAMES_TAB_PINNED1 || tab > GAMES_TAB_PINNED8) {
        return NULL;
    }
    int place = tab - GAMES_TAB_PINNED1;
    if (options_get(places[place]) != TAB_CHOICE_FOLDER) {
        return NULL;
    }
    const char *folder = tab_names_folder(place);
    return folder[0] ? folder : NULL;
}

int tabs_layout (games_tab_t tab) {
    if (simple_mode_list()) {
        return 0;   /* the ticked games: no place on the bar of their own */
    }
    for (int i = 0; i < TABS_PLACES; i++) {
        if (tab_of(i) == tab) {
            return options_get((option_t) (OPTION_TAB1_LAYOUT + i));
        }
    }
    return 0;
}

int tabs_folders (const char **out) {
    int count = 0;
    for (int i = 0; i < TABS_PLACES; i++) {
        /* Read from the options: while Simple Mode shows its ticked games there are no folder tabs, but some of the games may live there. */
        if (options_get(places[i]) == TAB_CHOICE_FOLDER && tab_names_folder(i)[0] && tab_of(i) != GAMES_TAB_COUNT) {
            out[count++] = tab_names_folder(i);
        }
    }
    return count;
}

int tabs_folder_place (const char *folder) {
    char tidied[TAB_FOLDER_MAX + 1];
    tidy(tidied, sizeof(tidied), folder);
    for (int i = 0; i < TABS_PLACES; i++) {
        if (options_get(places[i]) == TAB_CHOICE_FOLDER && strcasecmp(tab_names_folder(i), tidied) == 0) {
            return i;
        }
    }
    return -1;
}

int tabs_add_folder (const char *folder) {
    int place = tabs_folder_place(folder);
    if (place >= 0) {
        return place;
    }
    char tidied[TAB_FOLDER_MAX + 1];
    tidy(tidied, sizeof(tidied), folder);
    for (int i = 0; i < TABS_PLACES; i++) {
        if (options_get(places[i]) == TAB_CHOICE_NONE) {
            tab_names_set_folder(i, tidied);
            options_change(places[i], TAB_CHOICE_FOLDER);
            options_flush();
            return i;
        }
    }
    return -1;
}

void tabs_remove_folder (const char *folder) {
    int place;
    while ((place = tabs_folder_place(folder)) >= 0) {
        options_change(places[place], TAB_CHOICE_NONE);
        tab_names_set_folder(place, NULL);
        tab_names_set(place, NULL);
        options_change((option_t) (OPTION_TAB1_LAYOUT + place), 0);
    }
    options_flush();
}

const char *tabs_label (games_tab_t tab) {
    /* A name the player gave the place this tab is in. */
    for (int i = 0; i < TABS_PLACES; i++) {
        if (tab_of(i) == tab) {
            const char *own = tab_names_get(i);
            if (own[0]) {
                return own;
            }
            break;
        }
    }
    static const char *const labels[GAMES_TAB_PINNED1] = { "Games", "Recent", "Favorites", "Folders", "Homebrew", "Collections", "Retro", "Hacks" };
    if (tab >= 0 && tab < GAMES_TAB_PINNED1) {
        return labels[tab];
    }
    const char *folder = tabs_pinned_folder(tab);
    if (folder) {
        return folder_last(folder);
    }
    int id = tabs_pinned_collection(tab);
    return (id >= 0) ? collections_name(id) : "";
}

void tabs_collection_deleted (int id) {
    for (int i = 0; i < TABS_PLACES; i++) {
        int value = options_get(places[i]);
        int other = value - TAB_CHOICE_COLLECTION;
        if (value == TAB_CHOICE_FOLDER) {
            continue;
        }
        if (other == id) {
            options_change(places[i], TAB_CHOICE_NONE);
        } else if (other > id && collections_mine(other - 1) >= 0) {
            options_change(places[i], value - 1);   /* the player's own collections after it move up one */
        }
    }
    options_flush();
}

/* The tab a place on the bar holds, or GAMES_TAB_COUNT for none (None, a
   collection that is gone, or a collection already in an earlier place). */
static games_tab_t tab_of (int place) {
    int value = options_get(places[place]);
    switch (value) {
        case TAB_CHOICE_GAMES: return GAMES_TAB_GAMES;
        case TAB_CHOICE_FAVORITES: return GAMES_TAB_FAVORITES;
        case TAB_CHOICE_FOLDERS: return GAMES_TAB_FOLDERS;
        case TAB_CHOICE_RECENT: return GAMES_TAB_RECENT;
        case TAB_CHOICE_HOMEBREW: return GAMES_TAB_HOMEBREW;
        case TAB_CHOICE_COLLECTIONS: return GAMES_TAB_COLLECTIONS;
        case TAB_CHOICE_RETRO: return GAMES_TAB_RETRO;
        case TAB_CHOICE_HACKS: return GAMES_TAB_HACKS;
        default: break;
    }
    if (value == TAB_CHOICE_FOLDER) {
        const char *folder = tab_names_folder(place);
        if (!folder[0]) {
            return GAMES_TAB_COUNT;
        }
        for (int j = 0; j < place; j++) {
            if (options_get(places[j]) == TAB_CHOICE_FOLDER && strcasecmp(tab_names_folder(j), folder) == 0) {
                return GAMES_TAB_COUNT;     /* the same folder in two places counts once */
            }
        }
        return (games_tab_t) (GAMES_TAB_PINNED1 + place);
    }
    int id = value - TAB_CHOICE_COLLECTION;
    if (id < 0 || id >= COLLECTIONS_IDS || !collections_name(id)[0]) {
        return GAMES_TAB_COUNT;
    }
    for (int j = 0; j < place; j++) {
        if (options_get(places[j]) == value) {
            return GAMES_TAB_COUNT;     /* the same collection in two places counts once */
        }
    }
    return (games_tab_t) (GAMES_TAB_PINNED1 + place);
}

int tabs_list (games_tab_t *out) {
    if (simple_mode_on()) {
        out[0] = simple_mode_tab();     /* the only one (simple_mode.h) */
        return 1;
    }
    bool seen[GAMES_TAB_COUNT + 1] = { false };
    int count = 0;

    for (int i = 0; i < TABS_PLACES; i++) {
        games_tab_t tab = tab_of(i);
        if (tab != GAMES_TAB_COUNT && !seen[tab]) {
            seen[tab] = true;
            out[count++] = tab;
        }
    }

    /* Every place set to None would leave no way around the menu. */
    if (count == 0) {
        out[count++] = GAMES_TAB_GAMES;
        out[count++] = GAMES_TAB_FAVORITES;
        out[count++] = GAMES_TAB_FOLDERS;
    }

    return count;
}

const char *tabs_place_name (int place) {
    if (place < 0 || place >= TABS_PLACES) {
        return "";
    }
    const char *own = tab_names_get(place);
    if (own[0] && tab_of(place) != GAMES_TAB_COUNT) {
        return own;
    }
    const char *usual = tabs_place_usual_name(place);
    return usual[0] ? usual : "None";
}

games_tab_t tabs_first (void) {
    games_tab_t tabs[GAMES_TAB_COUNT];
    tabs_list(tabs);
    return tabs[0];
}

games_tab_t tabs_step (games_tab_t from, int direction) {
    games_tab_t tabs[GAMES_TAB_COUNT];
    int count = tabs_list(tabs);

    for (int i = 0; i < count; i++) {
        if (tabs[i] == from) {
            return tabs[(i + direction + count) % count];
        }
    }
    return tabs[0];     /* the screen we are on is not on the bar: go to the first tab */
}

#define TAB_SLIDE_MS    (200)

static int slide_direction = 0;
static bool slide_started = false;
static uint64_t slide_began_ms = 0;
static uint64_t slide_asked_ms = 0;

static menu_mode_t slide_screen;     /* the screen the slide is for */

static bool slide_for_folders;       /* ... and whether that is the Folders list or a row of covers */

void tabs_slide_begin (menu_t *menu, int direction) {
    slide_direction = features_enabled(FEATURE_CAROUSEL_ANIMATION) ? direction : 0;
    slide_for_folders = (menu->next_mode == MENU_MODE_BROWSER && folders_wanted);
    slide_screen = menu->next_mode;
    slide_started = false;
    slide_asked_ms = get_ticks_ms();
}

static float slide_now (bool folders) {
    /* The tab being left draws one more frame after L or R is pressed; it
       stays where it is. */
    if (slide_direction == 0 || folders != slide_for_folders || games_ui_origin() != slide_screen) {
        return 0.0f;
    }
    uint64_t now = get_ticks_ms();
    if (!slide_started) {
        /* Asked for a while ago and never drawn: too late to play it now. */
        if ((now - slide_asked_ms) > 500) {
            slide_direction = 0;
            return 0.0f;
        }
        slide_started = true;
        slide_began_ms = now;
    }
    float progress = (float) (now - slide_began_ms) / TAB_SLIDE_MS;
    if (progress >= 1.0f) {
        slide_direction = 0;
        return 0.0f;
    }
    float left = (1.0f - progress) * (1.0f - progress); /* fast at first, easing into place */
    return slide_direction * left;
}

float tabs_slide (void) {
    return slide_now(false);
}

float tabs_slide_folders (void) {
    return slide_now(true);
}

void tabs_open (menu_t *menu, games_tab_t tab) {
    folders_wanted = (tab == GAMES_TAB_FOLDERS);
    homebrew_wanted = (tab == GAMES_TAB_HOMEBREW);
    collections_wanted = (tab == GAMES_TAB_COLLECTIONS);
    retro_wanted = (tab == GAMES_TAB_RETRO);
    hacks_wanted = (tab == GAMES_TAB_HACKS);
    pinned_wanted = (tabs_pinned_collection(tab) >= 0 || tabs_pinned_folder(tab)) ? tab : GAMES_TAB_COUNT;
    switch (tab) {
        case GAMES_TAB_RECENT:
            menu->next_mode = MENU_MODE_HISTORY;
            break;
        case GAMES_TAB_FAVORITES:
            menu->next_mode = MENU_MODE_FAVORITE;
            break;
        default:
            menu->next_mode = MENU_MODE_BROWSER;    /* Games, Folders and the shelves are one screen */
            break;
    }
}

games_tab_t tabs_current (void) {
    switch (games_ui_origin()) {
        case MENU_MODE_HISTORY: return GAMES_TAB_RECENT;
        case MENU_MODE_FAVORITE: return GAMES_TAB_FAVORITES;
        default: break;
    }
    return folders_wanted ? GAMES_TAB_FOLDERS
        : (pinned_wanted != GAMES_TAB_COUNT) ? pinned_wanted
        : homebrew_wanted ? GAMES_TAB_HOMEBREW
        : collections_wanted ? GAMES_TAB_COLLECTIONS
        : retro_wanted ? GAMES_TAB_RETRO
        : hacks_wanted ? GAMES_TAB_HACKS : GAMES_TAB_GAMES;
}

bool tabs_browser_shows_folders (void) {
    return folders_wanted;
}

void tabs_browser_show_folders (bool folders) {
    folders_wanted = folders;
    if (folders) {
        homebrew_wanted = false;
        collections_wanted = false;
        retro_wanted = false;
        hacks_wanted = false;
        pinned_wanted = GAMES_TAB_COUNT;
    }
}

bool tabs_browser_shows_homebrew (void) {
    return homebrew_wanted && !folders_wanted;
}

bool tabs_browser_shows_collections (void) {
    return collections_wanted && !folders_wanted;
}

bool tabs_browser_shows_retro (void) {
    return retro_wanted && !folders_wanted;
}

bool tabs_browser_shows_hacks (void) {
    return hacks_wanted && !folders_wanted;
}

games_tab_t tabs_browser_pinned (void) {
    return folders_wanted ? GAMES_TAB_COUNT : pinned_wanted;
}
