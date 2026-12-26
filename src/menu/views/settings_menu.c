#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>

#include "../assistant.h"
#include "../attract.h"
#include "../screen_dim.h"
#include "../assistant_ask.h"
#include "../assistant_list.h"
#include "../cover_clip.h"
#include "../folders_ui.h"
#include "../game_info_ui.h"
#include "../fonts.h"
#include "../folder_memory.h"
#include "../font_choice.h"
#include "../intro.h"
#include "../game_start.h"
#include "../builtin_themes.h"
#include "../card_themes.h"
#include "../carousel.h"
#include "../wallpaper.h"
#include "../settings_help.h"
#include "../day_night.h"
#include "../mix_match.h"
#include "../menu_name.h"
#include "../theme_shuffle.h"
#include "../settings_backup.h"
#include "../overlay.h"
#include "../accent_follow.h"
#include "../theme_browse.h"
#include "../intro_logo.h"
#include "../art_tint.h"
#include "../games_folders.h"
#include "../debug_stats.h"
#include "../tabs.h"
#include "../games_ui.h"
#include "../games_filter.h"
#include "../region_pick.h"
#include "../screenshot.h"
#include "../clip.h"
#include "../art_report.h"
#include "../hidden_games.h"
#include "../box_motion.h"
#include "../carousel_art.h"
#include "../cover_grid.h"
#include "../simple_pick.h"
#include "../memory_note.h"
#include "../menu_features.h"
#include "../menu_options.h"
#include "../sort_order.h"
#include "../settings.h"
#include "../sound.h"
#include "../theme.h"
#include "../theme_editor.h"
#include "../tv_patterns.h"
#include "../pad_test.h"
#include "../library_stats.h"
#include "../setup_wizard.h"
#include "../whats_new.h"
#include "../versions_screen.h"
#include "../animations.h"
#include "../avatar_pick.h"
#include "../avatars.h"
#include "../letter_wheel.h"
#include "../name_keyboard.h"
#include "../profiles.h"
#include "../profile_pick.h"
#include "../video_preview.h"
#include "../volume.h"
#include "../settings_search.h"
#include "../tab_names.h"
#include "../log_file.h"
#include "../ui_components/constants.h"
#include "settings_menu.h"
#include "views.h"

/* ---------- what a row can be ---------- */

typedef enum {
    ITEM_SWITCH,    /* an On/Off value in settings_t */
    ITEM_FEATURE,   /* a menu feature: Default / On / Off */
    ITEM_CHOICE,    /* one of several named values; A moves to the next */
    ITEM_ACTION,    /* does something when A is pressed */
    ITEM_INFO,      /* shows a value, can't be changed here */
    ITEM_SLIDER,    /* a number from 0 to VOLUME_STEPS in an option; left and right move it */
} item_type_t;

typedef struct {
    const char *label;
    item_type_t type;
    size_t offset;                      /* ITEM_SWITCH: where the bool lives in settings_t */
    bool stock_default;                 /* ITEM_SWITCH: value on a fresh install */
    const char *on_text;                /* ITEM_SWITCH: shown instead of "On" (optional) */
    const char *off_text;               /* ITEM_SWITCH: shown instead of "Off" (optional) */
    void (*changed) (menu_t *menu);     /* ITEM_SWITCH, ITEM_CHOICE: optional extra work after a change */
    feature_t feature;                  /* ITEM_FEATURE */
    option_t option;                    /* ITEM_CHOICE: which option */
    int choice_count;                   /* ITEM_CHOICE: how many values it has */
    const char *(*choice_name) (int);   /* ITEM_CHOICE: label for a value */
    void (*action) (menu_t *menu);      /* ITEM_ACTION */
    const char *(*info) (menu_t *menu); /* ITEM_INFO */
} item_t;

typedef struct {
    const char *label;
    const item_t *items;
    int count;
} category_t;

typedef struct {
    const char *label;
    const category_t *pages;
    int count;
} group_t;

/* `about`, the help text, goes into rom:/settings_help.bin (settings_help.h), found by the row's name: no two rows may share one. */
#define SWITCH(text, field, def, hook, about) \
    { .label = text, .type = ITEM_SWITCH, .offset = offsetof(settings_t, field), .stock_default = def, .changed = hook }
#define CHOICE(text, field, def, off_name, on_name, hook, about) \
    { .label = text, .type = ITEM_SWITCH, .offset = offsetof(settings_t, field), .stock_default = def, \
      .off_text = off_name, .on_text = on_name, .changed = hook }
#define FEATURE(text, id, about) \
    { .label = text, .type = ITEM_FEATURE, .feature = id }
#define CHOICES(text, id, count, names, hook, about) \
    { .label = text, .type = ITEM_CHOICE, .option = id, .choice_count = count, .choice_name = names, .changed = hook }
#define ACTION(text, func, about) \
    { .label = text, .type = ITEM_ACTION, .action = func }
#define ACTION_INFO(text, func, info_func, about) \
    { .label = text, .type = ITEM_ACTION, .action = func, .info = info_func }
#define INFO(text, func, about) \
    { .label = text, .type = ITEM_INFO, .info = func }
#define SLIDER(text, id, hook, about) \
    { .label = text, .type = ITEM_SLIDER, .option = id, .changed = hook }
#define COUNT(list) ((int) (sizeof(list) / sizeof(list[0])))

/* ---------- extra work after some changes ---------- */

static bool confirm_reset = false;

/* Changes are kept in memory and written to the SD card once: when leaving
   this screen, or after a few seconds without a change (in case the console
   is switched off here). That spares the card a write per button press. */
#define IDLE_SAVE_MS    (5000)

static bool settings_dirty = false;
static bool unsaved = false;
static uint64_t changed_at = 0;

static void save_changes (menu_t *menu) {
    if (!unsaved) {
        return;
    }
    unsaved = false;
    if (settings_dirty) {
        settings_dirty = false;
        settings_save(&menu->settings);
    }
    features_user_flush();
    assistant_list_keep();      /* what was changed belongs to the assistant in use */
    options_flush();
}

static void reload_browser (menu_t *menu) {
    menu->browser.reload = true;
}

/* The list is rebuilt in the new order; keep the same game selected. */
static void resort_browser (menu_t *menu) {
    menu->browser.reload = true;
    folder_memory_reselect();
}

/* A newly chosen theme shows at once: colors, text and background. */
static void apply_theme (menu_t *menu) {
    (void) menu;
    card_themes_note_choice();
    theme_reload();
    sound_reload_files();   /* the theme's own sounds, or the menu's */
    fonts_restyle();
}

static const char *notice;  /* a note over Settings: defined with the profile rows below */

static void open_ask (menu_t *menu) {
    (void) menu;
    assistant_ask_open(false);
}

/* Fairy Name: typed with the keyboard or dial; an empty name gives it back its own. */
static void fairy_named (menu_t *menu, const char *name) {
    (void) menu;
    if (name) {
        char kept[ASSISTANT_NAME_MAX + 1];
        snprintf(kept, sizeof(kept), "%s", name);
        assistant_list_rename(kept);
        sound_play_effect(SFX_SETTING);
    }
}

static void rename_fairy (menu_t *menu) {
    (void) menu;
    letter_wheel_name_begin("Fairy's name", assistant_name(), fairy_named);
    letter_wheel_name_allow_empty();    /* empty: its usual name */
}

static const char *fairy_name_info (menu_t *menu) {
    (void) menu;
    return assistant_name();
}

/* Menu Name: the player's own name for the intro; empty brings back the menu's. */
static void menu_named (menu_t *menu, const char *name) {
    (void) menu;
    if (name) {
        char kept[MENU_NAME_MAX + 1];
        snprintf(kept, sizeof(kept), "%s", name);
        menu_name_set(kept);
        sound_play_effect(SFX_SETTING);
    }
}

static void rename_menu (menu_t *menu) {
    (void) menu;
    letter_wheel_name_begin("Menu's name", menu_name_is_own() ? menu_name_shown() : NULL, menu_named);
    letter_wheel_name_allow_empty();    /* empty: SummerStation64 again */
}

static const char *menu_name_info (menu_t *menu) {
    (void) menu;
    return menu_name_shown();
}

static void open_sub_page (const category_t *page);    /* with the page state, further down */

static const char *ask_info (menu_t *menu) {
    (void) menu;
    return assistant_name();    /* who answers */
}

static void reset_assistant (menu_t *menu) {
    (void) menu;
    assistant_reset();
    notice = "The assistant will start its tips over.";
}

static void open_theme_editor (menu_t *menu) {
    (void) menu;
    theme_editor_open();
}

static void new_theme (menu_t *menu) {
    (void) menu;
    theme_editor_new();
}

static void open_test_patterns (menu_t *menu) {
    (void) menu;
    assistant_note_used(ASSISTANT_USED_TEST_PATTERNS);
    tv_patterns_open();
}

static void open_whats_new (menu_t *menu) {
    whats_new_open(menu);
}

static void open_setup_wizard (menu_t *menu) {
    setup_wizard_open(menu);
}

static void open_library_stats (menu_t *menu) {
    library_stats_open(menu);
}

static void open_simple_mode (menu_t *menu) {
    simple_pick_open(menu);
}

static void open_pad_test (menu_t *menu) {
    (void) menu;
    assistant_note_used(ASSISTANT_USED_PAD_TEST);
    pad_test_open();
}

static void apply_video_previews (menu_t *menu) {
    video_preview_enable(menu->settings.video_previews_enabled);
}

static void apply_soundfx (menu_t *menu) {
    sound_use_sfx(menu->settings.soundfx_enabled);
}

static void apply_volume (menu_t *menu) {
    (void) menu;
    volume_apply();
}

static void apply_bgm (menu_t *menu) {
    sound_use_bgm(menu->settings.bgm_enabled);
}

/* PAL60 only exists on PAL consoles; switch the video timing straight away. */
static void apply_pal60 (menu_t *menu) {
    if (get_tv_type() != TV_PAL) {
        menu->settings.pal60_enabled = false;
        return;
    }
    vi_set_timing_preset(menu->settings.pal60_enabled ? &VI_TIMING_PAL60 : &VI_TIMING_PAL);
}

static void remove_background (menu_t *menu) {
    (void) menu;
    ui_components_background_clear();
}

/* Screens of the stock menu opened from here come back here (settings_menu_back_mode()). */
static bool tool_open = false;

static void open_tool (menu_t *menu, menu_mode_t mode) {
    tool_open = true;
    menu->next_mode = mode;
}
static void open_credits (menu_t *menu) { open_tool(menu, MENU_MODE_CREDITS); }
static void open_flashcart_info (menu_t *menu) { open_tool(menu, MENU_MODE_FLASHCART); }
static void open_system_info (menu_t *menu) { open_tool(menu, MENU_MODE_SYSTEM_INFO); }
static void open_controller_paks (menu_t *menu) { open_tool(menu, MENU_MODE_CONTROLLER_PAKFS); }
static void open_clock (menu_t *menu) { open_tool(menu, MENU_MODE_RTC); }

menu_mode_t settings_menu_back_mode (void) {
    return tool_open ? MENU_MODE_SETTINGS_EDITOR : MENU_MODE_BROWSER;
}

static void ask_reset (menu_t *menu) {
    (void) menu;
    confirm_reset = true;
}

static const char *default_folder (menu_t *menu) {
    return menu->settings.default_directory;
}

/* ---------- the menu itself ---------- */

/* ---------- profiles ---------- */

static int confirm_delete = -1;     /* the profile asked about, or -1 */
static const char *notice = NULL;     /* a short message shown over Settings until any button is pressed */
static int renaming = -1;           /* the profile being renamed, or -1 for a new one */
static char profiles_text[32];

static const char *playing_info (menu_t *menu) {
    (void) menu;
    return profiles_name(profiles_current());
}

static void next_profile (menu_t *menu) {
    if (profiles_count() < 2) {
        notice = "Add a profile first, with New Profile.";   /* stays on Settings (the error screen went back to the tabs) */
        return;
    }
    profiles_switch((profiles_current() + 1) % profiles_count());
    profile_pick_refresh(menu);
}

static const char *new_profile_info (menu_t *menu) {
    (void) menu;
    snprintf(profiles_text, sizeof(profiles_text), "%d of %d", profiles_count(), PROFILES_MAX);
    return profiles_text;
}

static void profile_named (menu_t *menu, const char *name) {
    if (name && name[0]) {
        if (renaming >= 0) {
            profiles_rename(renaming, name);
        } else if (profiles_add(name)) {
            profiles_switch(profiles_count() - 1);  /* the new player is the one setting it up */
            profile_pick_refresh(menu);
            avatar_pick_open(profiles_current());   /* and picks a picture next */
        }
        sound_play_effect(SFX_SETTING);
    }
}

static void new_profile (menu_t *menu) {
    if (profiles_count() >= PROFILES_MAX) {
        notice = "There are four profiles already.";
        return;
    }
    renaming = -1;
    letter_wheel_name_begin("New profile", NULL, profile_named);
}

static void rename_profile (menu_t *menu) {
    (void) menu;
    renaming = profiles_current();
    letter_wheel_name_begin("Rename", profiles_name(renaming), profile_named);
}

static const char *color_names[PROFILE_COLORS] = { "Blue", "Red", "Green", "Yellow" };

static const char *color_info (menu_t *menu) {
    (void) menu;
    return color_names[profiles_color_index(profiles_current())];
}

static void next_color (menu_t *menu) {
    (void) menu;
    profiles_next_color(profiles_current());
}

static const char *picture_info (menu_t *menu) {
    (void) menu;
    return avatars_label(profiles_picture(profiles_current()));
}

static void choose_picture (menu_t *menu) {
    (void) menu;
    avatar_pick_open(profiles_current());
}

static const char *shape_name (int shape) {
    return avatars_shape_name(shape);
}

static void shape_changed (menu_t *menu) {
    (void) menu;
    avatars_shape_changed();    /* each picture is cut to the new shape when next drawn */
}

static void delete_profile (menu_t *menu) {
    if (profiles_current() == 0) {
        notice = "The first profile can't be deleted: it keeps the saves the menu always had.";
        return;
    }
    confirm_delete = profiles_current();
}

static char games_folders_text[16];

static const char *memory_note_info (menu_t *menu) {
    (void) menu;
    return memory_note_value();
}

static const char *games_folders_info (menu_t *menu) {
    (void) menu;
    int n = games_folders_count();
    snprintf(games_folders_text, sizeof(games_folders_text), n == 0 ? "Start folder" : "Start + %d", n);
    return games_folders_text;
}

static void forget_games_folders (menu_t *menu) {
    games_folders_clear();
    menu->browser.valid = false; /* the Games tab reads its list again */
    sound_play_effect(SFX_SETTING);
}

static char hidden_text[16];

static const char *hidden_info (menu_t *menu) {
    (void) menu;
    int n = hidden_games_count();
    snprintf(hidden_text, sizeof(hidden_text), n == 0 ? "None" : "%d", n);
    return hidden_text;
}

static void show_hidden_games (menu_t *menu) {
    hidden_games_clear();
    menu->browser.reload = true;    // the Games list reads them again
}

static const char *clip_status_info (menu_t *menu) {
    return clip_status(menu);
}

static const char *art_report_info (menu_t *menu) {
    (void) menu;
    return art_report_status();
}

static void make_art_report (menu_t *menu) {
    art_report_start(menu);
}

/* A new Preferred Region: every game's own choice of copy is forgotten. */
static void change_preferred_region (menu_t *menu) {
    region_pick_forget_all();
    resort_browser(menu);
}

/* Night Theme changed: note which card theme it is, then show it if it's night. */
static void night_theme_changed (menu_t *menu) {
    card_themes_note_night();
    day_night_changed(menu);
}

/* Look > Theme > Mix and Match...: music, sounds and the font from another theme. */
static void mix_music_changed (menu_t *menu) {
    (void) menu;
    mix_match_note(MIX_MUSIC);
    sound_reload_files();
}

static void mix_sounds_changed (menu_t *menu) {
    (void) menu;
    mix_match_note(MIX_SOUNDS);
    sound_reload_files();
}

static void mix_font_changed (menu_t *menu) {
    (void) menu;
    mix_match_note(MIX_FONT);
}

static const item_t mix_items[] = {
    CHOICES("Music From", OPTION_MUSIC_FROM, MIX_CHOICE_COUNT, mix_match_music_name, mix_music_changed,
        "Where the music and the power-on tune come from. Theme's plays the theme in use's own. Menu's Own always plays the menu's. Or pick a theme on the card that has music: it plays whatever theme is in use."),
    CHOICES("Sounds From", OPTION_SOUNDS_FROM, MIX_CHOICE_COUNT, mix_match_sounds_name, mix_sounds_changed,
        "Where the button sounds come from: moving, choosing, going back, settings and tabs. Theme's uses the theme in use's own, Menu's Own always the menu's, or pick a theme on the card that has sounds."),
    CHOICES("Font From", OPTION_FONT_FROM, MIX_CHOICE_COUNT, mix_match_font_name, mix_font_changed,
        "Where the menu's text font comes from. Theme's uses the theme in use's font if it has one, Menu's Own always the menu's, or pick a theme on the card that has a font. Restart the console to apply."),
};
static const category_t mix_page = { "Mix and Match", mix_items, COUNT(mix_items) };

static void open_mix_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&mix_page);
}

/* Look > Theme > Night Theme...: the evening's theme and its hours. */
static const item_t night_items[] = {
    CHOICES("Night Theme", OPTION_NIGHT_THEME, THEME_CHOICE_COUNT + 1, day_night_theme_name, night_theme_changed,
        "A second theme for the evening: from Night From until Day From it takes over from the Theme row, with its own colors, background, sounds and music. Off keeps one theme all day. Needs the clock set."),
    CHOICES("Night From", OPTION_NIGHT_FROM, 24, day_night_hour_name, day_night_changed,
        "The hour the Night Theme takes over. It changes on the cover rows or Folders, never in the middle of Settings."),
    CHOICES("Day From", OPTION_DAY_FROM, 24, day_night_hour_name, day_night_changed,
        "The hour the Theme row's theme comes back."),
};
static const category_t night_page = { "Night Theme", night_items, COUNT(night_items) };

static void open_night_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&night_page);
}

static const item_t theme_items[] = {
    CHOICES("Theme", OPTION_THEME, THEME_CHOICE_COUNT, card_themes_choice_name, apply_theme,
        "The menu's colors and background: a built-in theme, or one of yours in menu/themes on the SD card (up to 32). From SD Card is the older menu/theme/theme.ini. A Night Theme (further down) can take over in the evening."),
    CHOICES("Theme Shuffle", OPTION_THEME_SHUFFLE, THEME_SHUFFLE_COUNT, theme_shuffle_name, NULL,
        "A different theme each time the menu starts (and for each player picked). All Themes picks from every theme; Marked Only from the ones you mark with Z in the Theme list. The Theme row shows the one picked."),
    ACTION("Night Theme...", open_night_row,
        "A second theme for the evening, with its own colors, background, sounds and music: Night Theme, and the hours it takes over (Night From) and hands back (Day From)."),
    ACTION("Mix and Match...", open_mix_row,
        "Keep the music, the button sounds or the font of one theme whatever theme is in use: one theme's music with another's colors, or the menu's own sounds with any theme."),
    ACTION("Edit Theme", open_theme_editor,
        "Change the theme in use: its colors, background and pattern, seen on the whole menu as you go. Save it as a theme of your own in menu/themes, under a name you choose."),
    ACTION("New Theme", new_theme,
        "Make a theme from scratch: pick a look to start from (a built-in one or plain dark), then change it the same way as Edit Theme and save it under a name you choose."),
    CHOICES("Wallpaper", OPTION_WALLPAPER, WALLPAPER_COUNT, wallpaper_name, NULL,
        "Theme: the theme's own background. Selected Cover: the selected game's, blurred, behind the rows of covers. Chosen Cover: one cover on every screen (Z on a game, Use as wallpaper). Picture: a PNG or JPG of yours; open it in the Folders tab, then press A to set it."),
    CHOICES("Overlay", OPTION_OVERLAY, OVERLAY_CHOICE_COUNT, overlay_choice_name, NULL,
        "Something drifting over the background, behind the covers: snow, falling leaves, rain, stars, bubbles and more. Storm adds lightning now and then. By Season picks one by the month. Theme's shows what the theme asks for, usually nothing."),
};

static const item_t boxes_items[] = {
    CHOICES("Tab Bar", OPTION_TAB_STYLE, TAB_STYLE_COUNT, games_ui_tab_style_name, NULL,
        "How the tabs along the top look. Filled puts each in a box, the selected one in the accent color. Underline shows the names with a bar under the selected one; Text Only just the names."),
    CHOICES("Clock Style", OPTION_CLOCK_STYLE, CLOCK_STYLE_COUNT, games_ui_clock_style_name, NULL,
        "The clock at the top right: in a box like the tabs, the time alone, or hidden, which makes room for a fifth tab. It shows only when the cart's clock is set; 12- or 24-hour is Console > Clock & Idle > Clock Format."),
    SLIDER("Tab Boxes", OPTION_TAB_BOXES, NULL,
        "How solid the boxes of the tabs and the clock are: 10 solid, lower more see-through, 0 no boxes, the names alone. With Tab Bar on Filled and Clock Style In a Box."),
    SLIDER("Title Box", OPTION_TITLE_BOX, NULL,
        "How solid the box with the game's name on the rows of covers is, and the band behind the button hints: 9 is the usual, 10 solid, 0 no box, the text alone."),
    SLIDER("Vee's Box", OPTION_VEE_BOX, NULL,
        "How solid the box round the assistant's words is: 10 solid, lower more see-through, 0 the words alone. The button hints under it make way while it talks."),
};
static const category_t boxes_page = { "Boxes", boxes_items, COUNT(boxes_items) };

static void open_boxes_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&boxes_page);
}

static const item_t style_items[] = {
    CHOICES("Cover Layout", OPTION_COVER_LAYOUT, COVER_LAYOUT_COUNT, cover_grid_layout_name, NULL,
        "How the cover tabs show your games. Row: one large cover in the middle. Grid: nine covers at once, no button hints; C-left and C-right turn a page. Shelf: 12 games' spines on a shelf, up and down change shelf; reads best in 480i or HD. Clips and the 3D box show in the row only."),
    CHOICES("Animations", OPTION_ANIMATIONS, ANIMATIONS_COUNT, animations_name, NULL,
        "Snappy keeps the menu quick and plain. Showy adds movement: covers, names and badges arrive in turn, the cover flies into Game info, highlights and tabs glide, pop-ups grow open and Settings rises in. Any button finishes an animation at once."),
    FEATURE("Rounded Corners", FEATURE_ROUNDED_CORNERS, "Round off the corners of the tabs, the clock, the title panel, the badges and the band behind the button hints. Off draws them square."),
    FEATURE("Button Icons", FEATURE_BUTTON_ICONS, "Show the buttons in the hints along the bottom in their own shapes and colors. Off shows them as plain boxes."),
    CHOICES("Accent From Cover", OPTION_ACCENT_FOLLOW, 2, accent_follow_name, NULL,
        "On the rows of covers, the theme's accent color (the selected tab, the ring, the position bar and badges) takes the selected cover's own color. A cover without a strong color keeps the theme's."),
    ACTION("Boxes...", open_boxes_row,
        "The tab bar and the clock, and how see-through the boxes are: the tabs and clock, the title box with the hints band, and Vee's words box."),
    CHOICES("Minimal", OPTION_MINIMAL, 2, games_ui_minimal_name, NULL,
        "On leaves the button hints and the position bar off the rows of covers, for players who know the buttons. Settings and the other screens keep their hints."),
    ACTION("Remove Background", remove_background, "Delete the picture of yours that Look > Theme > Wallpaper shows when it is on Picture. The PNG or JPG it was made from stays on the card."),
};

static const item_t cover_items[] = {
    FEATURE("Cover Art", FEATURE_COVER_ART, "Show box art on the selected cover."),
    CHOICES("Show Games As", OPTION_COVER_STYLE, COVER_STYLE_COUNT, carousel_art_style_name, NULL,
        "Boxes shows each game's box art. Cartridges shows its cartridge instead, for games the box art pack has one for; the others keep their box."),
    CHOICES("Cover Size", OPTION_COVER_SIZE, COVER_SIZE_COUNT, carousel_cover_size_name, NULL,
        "How big the covers are on the rows of covers. Large fills more of the screen; Small leaves more room around them. The covers' bottom edge stays where it is."),
    CHOICES("Selection Marker", OPTION_SELECTION, SELECTION_COUNT, games_ui_selection_name, NULL,
        "How the selected cover is marked, in a row or a grid: Corners puts a bracket at each corner, Ring a frame all round it. Off leaves it unmarked; a grid then dims the other covers more."),
    FEATURE("Trim Black Edges", FEATURE_TRIM_EDGES, "Box art from the SD card loses the thin black frame many scans have, so the picture reaches the box's edges. Only near-black lines across the whole edge, a few pixels at most."),
    FEATURE("Cover Slide", FEATURE_CAROUSEL_ANIMATION, "Covers slide into place when you move left or right."),
    CHOICES("Versions Column", OPTION_VERSIONS_LAYOUT, VERSIONS_LAYOUT_COUNT, versions_screen_layout_name, NULL,
        "A on a cover that stands for several versions of a game opens them as a column of covers. Left puts the column on the left with the names beside it; Centre puts it in the middle."),
    FEATURE("Scroll Long Names", FEATURE_NAME_SCROLL, "On the rows of covers, a name too long for the panel under them slides to its end and back after 2 seconds. Off cuts it short with ..."),
};

static const item_t box_items[] = {
    FEATURE("Previous/Next Covers", FEATURE_SIDE_COVERS, "Show smaller covers either side of the selected one."),
    CHOICES("Side Covers", OPTION_SIDE_COUNT, SIDE_COUNT_COUNT, carousel_side_count_name, NULL,
        "With Previous/Next Covers on (Look > Covers): one cover each side of the middle one, or two each side, drawn smaller so both fit on the screen."),
    FEATURE("See-through Side Covers", FEATURE_SEE_THROUGH_COVERS, "Let the background show through the previous and next covers. Off draws them solid."),
    FEATURE("Angled Side Covers", FEATURE_ANGLED_COVERS, "Turn the previous and next covers away toward the sides, like boxes on a shelf. Needs Previous/Next Covers on."),
    FEATURE("3D Box", FEATURE_BOX_3D, "Show the selected cover as a box with depth, turned slightly, with the top of the box from its box art where there is one."),
    FEATURE("3D Side Covers", FEATURE_SIDE_BOXES, "Draw the previous and next covers as boxes too, turned toward the middle when Angled Side Covers is on. Needs 3D Box and Previous/Next Covers on."),
    CHOICES("Box Hover", OPTION_BOX_HOVER, BOX_HOVER_COUNT, box_motion_hover_name, NULL,
        "How the 3D Box moves while it waits: Float bobs it up and down, Sway turns it gently from side to side. Hold B and use the stick or D-Pad to turn it yourself."),
    FEATURE("Fill Box Edges", FEATURE_FILL_BOX_EDGES, "On a 3D box missing its top label or a side picture, show the edge picture it does have there too, turned to fit. Off leaves those faces plain."),
};

/* Look > Badges > Title Panel Badges...: each of the title panel's badges shown or hidden. */
static const item_t panel_badge_items[] = {
    CHOICES("New", OPTION_BADGE_NEW, 2, games_ui_badge_shown_name, NULL, "The yellow New on games added in the last 30 days."),
    CHOICES("Players", OPTION_BADGE_PLAYERS, 2, games_ui_badge_shown_name, NULL, "How many can play: 1 player, 1-4 players."),
    CHOICES("Expansion Pak", OPTION_BADGE_EXPANSION, 2, games_ui_badge_shown_name, NULL, "Expansion Pak, Uses Expansion Pak and Needs Expansion Pak. Hidden leaves out the warning too; starting such a game still asks first."),
    CHOICES("Save Found", OPTION_BADGE_SAVE, 2, games_ui_badge_shown_name, NULL, "Save found, for games with a save on the card."),
    CHOICES("Hack", OPTION_BADGE_HACK, 2, games_ui_badge_shown_name, NULL, "The orange Hack on ROM hacks. The Hacks filter step and tab still find them."),
    CHOICES("Status", OPTION_BADGE_STATUS, 2, games_ui_badge_shown_name, NULL, "Your own mark: Playing, Backlog, Beaten or 100%. The status filter steps and Sort By Status still use it."),
    CHOICES("Accessory Badges", OPTION_PAK_BADGES, PAK_BADGES_COUNT, games_ui_pak_badges_name, NULL,
        "Show which accessories a game uses (Controller Pak, Rumble Pak, Transfer Pak) under its name. Colored puts each in its own colored box, like Save found; Plain shows them in grey. Known for most games from the menu's built-in list."),
};
static const category_t panel_badge_page = { "Title Panel Badges", panel_badge_items, COUNT(panel_badge_items) };

static void open_panel_badges_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&panel_badge_page);
}

static const item_t badge_items[] = {
    ACTION("Title Panel Badges...", open_panel_badges_row,
        "Pick which badges show under a game's name on the rows of covers: New, Players, Expansion Pak, Save Found, Hack, Status, and the Rumble, Controller and Transfer Pak badges."),
    FEATURE("Favorite Heart", FEATURE_FAVORITE_HEART, "Mark a favorite game with a heart beside its name. Off shows the word Favorite under the name."),
    CHOICES("Player", OPTION_PLAYER_SHOWN, PLAYER_SHOWN_COUNT, games_ui_player_shown_name, NULL,
        "With two or more profiles, who is playing shows under the tabs: their picture and name, the picture alone, or nothing."),
    FEATURE("Memory Badge", FEATURE_MEMORY_BADGE, "Show a small Expansion Pak or Jumper Pak under the clock, with the console's memory (8MB or 4MB)."),
    FEATURE("Controller Marks", FEATURE_CONTROLLER_MARKS, "With two or more controllers plugged in, show the four controller ports under the clock in place of the Memory Badge, lit for each one in use. C-up / C-down on the Games tab then also offer Party: the games for that many players."),
    FEATURE("Dump Check Marks", FEATURE_DUMP_MARKS, "A green check for a known good dump, an amber ? for a copy that differs from it, a red X for a bad dump. Needs menu/verified.txt from the Card Prep page."),
    FEATURE("Review Scores", FEATURE_REVIEW_SCORES, "A game's review score out of 10 beside its name and on Game info: green from 7.5, yellow from 5.0, red below. Adds Review Score to Sort By; hacks show none. The scores come only from menu/reviewscores.txt on the SD card."),
    FEATURE("Collection Progress", FEATURE_COLLECTION_PROGRESS, "On the Collections tab, a card says how many of its games are beaten (Beaten or 100%, from Game Status), with a green bar under its covers, and Complete once all of them are. Needs Game Status on (Games > Library)."),
};

/* Look > Game Info > Game Clips...: where a game's clip plays. */
static const item_t game_clips_items[] = {
    SWITCH("Video Previews", video_previews_enabled, true, apply_video_previews, "On Game info, once you rest a moment a short clip of the game plays in the box's or cover's place (a button brings it back), for games with a preview.h264 beside their box art on the card. Needs the Expansion Pak."),
    CHOICES("Clips on Covers", OPTION_COVER_CLIPS, 2, cover_clip_name, NULL,
        "With Video Previews on, the clip also plays on the rows of covers (Games, Recent, Favorites, collections) once a game's cover has rested for 2 seconds. Any button brings the cover back."),
};
static const category_t game_clips_page = { "Game Clips", game_clips_items, COUNT(game_clips_items) };

static void open_game_clips_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&game_clips_page);
}

static const char *save_panel_name (int choice) {
    return (choice == 0) ? "Off" : (choice == 1) ? "On" : "";
}

static const item_t game_info_items[] = {
    CHOICES("Layout", OPTION_GAME_INFO_LAYOUT, GAME_INFO_LAYOUT_COUNT, game_info_ui_layout_name, NULL,
        "How a game's info screen looks. Box: the game's box floats in a column on the left, the tabs under it. Hero: the front cover big at the top right in its ring, the title beside it and the tabs under them."),
    CHOICES("Backdrop", OPTION_INFO_BACKDROP, GAME_INFO_BACKDROP_COUNT, game_info_ui_backdrop_name, NULL,
        "What is behind a game's info screen. Cover: the game's own cover, blurred and dimmed. Theme: your theme's background, as on the other screens. The Hero layout always shows the theme's."),
    CHOICES("Save Panel", OPTION_SAVE_PANEL, 2, save_panel_name, NULL,
        "On Game info's Overview, show what is in your save, for games the menu can read (Ocarina of Time so far): each file's name, hearts and medallions. Off shows when you last played and the whole description instead."),
    FEATURE("Scroll Descriptions", FEATURE_DESC_SCROLL, "On Game info, a long description drifts up slowly after 10 seconds; the D-Pad or stick scrolls it by hand. Off cuts it short with ..."),
    ACTION("Game Clips...", open_game_clips_row,
        "Short clips of a game playing: on Game info, and on the rows of covers. Needs the Expansion Pak, and clips on the card."),
    FEATURE("Advanced Game Options", FEATURE_ADVANCED_OPTIONS, "Game info's Options (Z) also offers Set CIC Type, Set Save Type, Set TV Type, the Datel Code Editor and Clear RDRAM on boot. For games that need them; most never do. Choices already made stay in use when this is off."),
    CHOICES("Tint Ring From Art", OPTION_RING_TINT, RING_TINT_COUNT, art_tint_name, NULL,
        "Color the ring round the cover to match the cover. Game Info does it on a game's info screen; Everywhere also on the rows of covers. Off uses the theme's accent color."),
};

static void open_assistants_row (menu_t *menu);     /* with its rows, further down */

static const item_t assistant_items[] = {
    CHOICES("Assistant", OPTION_ASSISTANT, ASSISTANT_COUNT, assistant_often_name, NULL,
        "A fairy that pops in with tips, jokes and a word about the game you pause on (Chatty: any game), and stays to chat when the menu is left alone. Any button sends it away. Rarely, Now and Then or Chatty: how often it comes. Off: never."),
    ACTION_INFO("My Assistants...", open_assistants_row, ask_info,
        "Who the assistant is: its name, mood, color and how it moves. Keep up to eight of them and swap between them. A opens the page, with the fairy shown on it."),
    ACTION("Reset Assistant Tips", reset_assistant,
        "The assistant says each tip once, and skips tips about things you already use. This lets it say the ones it has said again."),
};

/* Help (its own heading, the owner 2026-11-14): the assistant's answers. */
static const item_t help_items[] = {
    ACTION_INFO("Ask a Question", open_ask, ask_info,
        "Questions about the menu, answered by the assistant: getting started, finding games, box art, themes, saves, hacks, 64DD, cheats and trouble. Works with the assistant on or off."),
};

static void swap_assistant (menu_t *menu) {
    (void) menu;
    assistant_list_open();
}

static void theme_assistants (menu_t *menu) {
    (void) menu;
    assistant_list_open_themes();
}

static const char *theme_assistants_info (menu_t *menu) {
    (void) menu;
    return assistant_list_themes_info();
}

/* The assistant in use, and the list to swap it (assistant_list.h): the rows from Fairy Name on are
   kept with the one in use. The page shows the fairy perched on the help panel. */
static const item_t fairy_items[] = {
    ACTION_INFO("Swap Assistant...", swap_assistant, ask_info,
        "Your saved assistants, up to eight: pick one, add a new one, or delete one with Z. The rows from Fairy Name down belong to the one in use, and are kept with it as you change them."),
    ACTION_INFO("Theme Assistants...", theme_assistants, theme_assistants_info,
        "Give a theme an assistant of its own: it comes on with the theme, also when a Night Theme, Theme Shuffle or a collection brings that theme. Themes without one have your usual assistant."),
    ACTION_INFO("Fairy Name", rename_fairy, fairy_name_info,
        "Give the assistant in use a name of your own. Erase it all and keep the empty name to give it back its usual one."),
    CHOICES("Assistant Mood", OPTION_ASSISTANT_MOOD, ASSISTANT_MOOD_COUNT, assistant_mood_name, NULL,
        "Eager is cheerful and keen to help. Snarky gives the same advice with an attitude."),
    CHOICES("Fairy Color", OPTION_ASSISTANT_COLOR, ASSISTANT_COLOR_COUNT, assistant_color_name, NULL,
        "The fairy's colour: the glow behind it, the edge of its text box, its sparkles and its name. Vee itself takes the colour too. Its Own is each fairy's usual colour; Theme Accent follows the theme."),
    CHOICES("Arrival", OPTION_ASSISTANT_ARRIVAL, ASSISTANT_ARRIVAL_COUNT, assistant_arrival_name, NULL,
        "How the fairy comes and goes. Fly In: from the right, and off up and away. Sparkle: it pops out of a burst of sparkles. Fade: it appears and fades away. Drop In: it drops from above with a little bounce. The fairy here shows it."),
    CHOICES("Idle Motion", OPTION_ASSISTANT_IDLE, ASSISTANT_IDLE_COUNT, assistant_idle_name, NULL,
        "How the fairy moves while it talks. Bob: gently up and down. Still: it stays put. Wander: a slow figure-eight round its perch. Bounce: little hops."),
    CHOICES("Glow Pulse", OPTION_ASSISTANT_GLOW, ASSISTANT_GLOW_COUNT, assistant_glow_name, NULL,
        "The glow behind the fairy can breathe, slowly growing brighter and dimmer. Off keeps it steady."),
};
static const category_t fairy_page = { "My Assistants", fairy_items, COUNT(fairy_items) };

/* A row that opens another page's rows in its place (Console > Assistant >
   My Assistants...); B goes back to the row it was opened from. */
static const category_t *sub_page = NULL;
static int sub_from_item = 0;

static void open_assistants_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&fairy_page);
}

static const item_t startup_items[] = {
    CHOICES("Intro", OPTION_INTRO, INTRO_CHOICE_COUNT, intro_choice_name, NULL,
        "The short intro with its tune. On shows it when the console is switched on. Both shows it after RESET as well. Any button skips it. The tune follows the Sound Effects setting."),
    CHOICES("Intro Logo", OPTION_INTRO_LOGO, INTRO_LOGO_COUNT, intro_logo_name, NULL,
        "The look of the spinning logo in the intro. Vaporwave has patterned sides. Classic is the console's own green, blue, red and yellow. Off leaves it out."),
    CHOICES("Intro Title", OPTION_INTRO_TITLE, INTRO_TITLE_COUNT, intro_title_name, NULL,
        "The menu's name under the logo in the intro, in plain letters. Off leaves it out. With the logo or the title off, the other sits in the middle."),
    ACTION_INFO("Menu Name", rename_menu, menu_name_info,
        "Give the menu a name of your own, shown under the logo in the intro and across the top in Simple Mode, in place of SummerStation64. One name for everyone on this console. Clear it to bring back SummerStation64."),
    CHOICES("Fade In", OPTION_FADE, FADE_COUNT, intro_fade_name, NULL,
        "When the menu starts, the picture comes up from black and the background music rises, over one or two seconds. Off shows the menu at once."),
    CHOICES("Game Start", OPTION_GAME_START, GAME_START_COUNT, game_start_name, NULL,
        "What shows while a game starts. Box Opens: the box opens and the cartridge comes out, spins and snaps into place while the game loads. Loading Bar is the plain bar. Spinning Logo: the intro's logo spins over a loading bar."),
};

/* Games > Library > Shown on Games...: kinds of game kept to tabs of their own, or on the Games tab as well. */
static const item_t shown_items[] = {
    CHOICES("Homebrew on Games", OPTION_HOMEBREW_ON_GAMES, HOMEBREW_ON_GAMES_COUNT, games_filter_homebrew_name, resort_browser,
        "Hide keeps homebrew off the Games tab and its filters, on the Homebrew tab only (add it in Settings > Games > Tabs). Folders, Recent, Favorites and your own collections still show it."),
    CHOICES("Hacks on Games", OPTION_HACKS_ON_GAMES, HACKS_ON_GAMES_COUNT, games_filter_homebrew_name, resort_browser,
        "Hide keeps ROM hacks off the Games tab, on the Hacks tab (add it in Settings > Games > Tabs) and the Hacks step only. Folders, Recent, Favorites and your own collections still show them."),
    CHOICES("Retro on Games", OPTION_RETRO_ON_GAMES, HOMEBREW_ON_GAMES_COUNT, games_filter_homebrew_name, resort_browser,
        "Show puts NES, SNES, Game Boy and other emulator games on the Games tab too, under All. Hide keeps them to the Retro tab (add it in Settings > Games > Tabs) and your own collections."),
};
static const category_t shown_page = { "Shown on Games", shown_items, COUNT(shown_items) };

static void open_shown_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&shown_page);
}

static const item_t library_items[] = {
    CHOICES("Sort By", OPTION_SORT_ORDER, SORT_COUNT, sort_order_name, resort_browser,
        "Type: folders, then each kind of file. Name A-Z or Z-A. Recently Played: your latest games first. Also Release Date and Developer (learned while the Games tab rests), Recently Added, Time Played, and Status and Review Score while those are switched on."),
    CHOICES("Game Versions", OPTION_GAME_VERSIONS, GAME_VERSIONS_COUNT, games_filter_versions_name, resort_browser,
        "Separate shows every file as its own cover. Grouped shows one cover per game: its hacks and other copies go under it, and A lists them to choose from. The Hacks filter still shows every hack."),
    CHOICES("Region Copies", OPTION_REGION_COPIES, REGION_COPIES_COUNT, region_pick_copies_name, resort_browser,
        "One Cover shows a game kept in several regions once under All; A lists its copies. Start another region's copy three times in a row and it becomes the cover. Fixed Cover always shows the Preferred Region's. Z on a cover, \"Cover\", picks one by hand."),
    CHOICES("Preferred Region", OPTION_PREFERRED_REGION, PREFERRED_COUNT, region_pick_preferred_name, change_preferred_region,
        "Whose copy gives a game's cover with Region Copies on One Cover or Fixed Cover. Changing it forgets the covers learned from play; covers you picked with Z stay."),
    ACTION("Shown on Games...", open_shown_row,
        "Which kinds of game the Games tab shows beside your N64 games: homebrew, ROM hacks, and retro games (NES, SNES, Game Boy). Each has a tab of its own as well."),
    FEATURE("Game Status", FEATURE_GAME_STATUS, "Mark games Playing, Beaten, 100% or Backlog with Z on a cover or in Game info's Options. The mark shows under the cover, C-up / C-down step to each, and Backlog and Beaten become collections. Off hides it all; marks are kept."),
    FEATURE("Shrink Wrap", FEATURE_SHRINK_WRAP, "A game new to the SD card that you haven't started yet shows its cover still in its plastic wrap. The first time you play it, the wrap comes off for good. Games already on the card when the menu was first set up have none."),
    FEATURE("Never Played Step", FEATURE_NEVER_PLAYED_STEP, "C-up and C-down on the Games tab also step to Never Played: the games (and 64DD disks) you haven't started yet, each version on its own."),
};

static const item_t name_items[] = {
    FEATURE("Hide Game Extensions", FEATURE_HIDE_EXTENSIONS, "Show games without the ending of the file name, such as .z64, and without the [!] good-dump marks and revision numbers, such as (V1.1). Other files keep theirs."),
    FEATURE("Tidy Game Titles", FEATURE_TIDY_TITLES, "Show names like \"Legend of Zelda, The\" as \"The Legend of Zelda\", and underscores as spaces. The files are not renamed."),
    FEATURE("Hide Region Tags", FEATURE_HIDE_TAGS, "Hide the region and version tags in brackets, such as (U) (V1.2) [!]. Two versions of one game then look the same in the list. A game's list of versions keeps the region tags."),
};

static const item_t folder_items[] = {
    INFO("Game Folders", games_folders_info, "Where the Games tab finds games: the start folder, plus folders added from the Folders tab (Z, \"Add this folder to Games\")."),
    INFO("Start Folder", default_folder, "The folder the menu opens in. To change it, open the Folders tab, go into the folder, press Z and choose \"Set current directory as default\"."),
    ACTION("Forget Added Folders", forget_games_folders, "The Games tab goes back to showing the start folder only, and no folder stays marked as hacks. No files are touched."),
    INFO("Hidden Games", hidden_info, "Games hidden from the cover tabs with Z, \"Hide this game\". They stay on the card and in the Folders tab, where Z, \"Unhide this game\", brings one back."),
    ACTION("Unhide All Games", show_hidden_games, "Bring every hidden game back to the cover tabs. No files are touched."),
    ACTION("Find Missing Metadata", make_art_report, "Check every N64 cartridge game on the Games tab for its cover, box back, top label, cartridge picture, description, date and developer; those lacking any go in menu/missingart.txt. Stay here until done. The Companion's Missing Metadata tab finds 64DD and Retro games too."),
    INFO("Missing Metadata", art_report_info, "How many N64 cartridge games lack something, from the last check. The Companion's Missing Metadata tab shows which and fills them in, along with the 64DD and Retro games it finds on the card."),
};

static const item_t play_items[] = {
    ACTION("Library Stats", open_library_stats, "A page about the games in your Games folders: how many, their size, your time played, the SD card's free space, your five most played, the developers and genres you have most of, and your status marks."),
    FEATURE("Back Up Saves", FEATURE_SAVE_BACKUPS, "When you start a game, keep its save from before, by date. Up to five per game, never the same one twice. A game's Saves tab in Game info has \"Restore save\" to go back to one."),
    FEATURE("Count Plays", FEATURE_PLAY_STATS, "Keep count of how often each game is started and when it was last played, shown on its info screen."),
    FEATURE("Remember Position", FEATURE_REMEMBER_SELECTION, "Going back into a folder returns to the game you had selected there, also after playing."),
};

/* Option console_type (setup_wizard.h): what the menu is played on. */
static const char *console_type_name (int value) {
    static const char *names[CONSOLE_TYPE_COUNT] = { "CRT TV", "HDMI Mod", "Analogue 3D", "ModRetro M64" };
    return (value >= 0 && value < CONSOLE_TYPE_COUNT) ? names[value] : names[0];
}

static const item_t video_items[] = {
    CHOICES("Played On", OPTION_CONSOLE_TYPE, CONSOLE_TYPE_COUNT, console_type_name, NULL,
        "What the menu is played on: an N64 on a CRT TV, an N64 with an HDMI mod or upscaler, the Analogue 3D or the ModRetro M64. On a CRT TV, or at 240p, the button pictures in hints are drawn to suit it; elsewhere in full detail."),
    CHOICE("Video Output", force_progressive_scan, false, "480i", "240p", NULL,
        "480i is sharper but can flicker. 240p is steady with softer text, and suits TVs that struggle with interlaced video. Restart the console to apply."),
    SWITCH("PAL60 Mode", pal60_enabled, false, apply_pal60,
        "PAL consoles only. The picture may go dark if your TV can't show it; to undo that, edit menu/config.ini on the SD card."),
    CHOICES("Character Set", OPTION_FONT, FONT_COUNT, font_choice_name, NULL,
        "Latin Only frees about 700 KB of memory but can't show Japanese names. Full needs the Expansion Pak: without one, Latin Only is used. Auto picks for you. Restart the console to apply."),
    CHOICES("Menu Font", OPTION_MENU_FONT, MENU_FONT_COUNT, menu_font_name, NULL,
        "The menu's own lettering. Firple has every letter the same width; Lexend is rounder and wider-spaced. A theme's own font still takes over (Mix and Match > Font From). Restart the console to apply."),
    CHOICES("Performance Overlay", OPTION_PERF_OVERLAY, 2, debug_stats_overlay_name, NULL,
        "For testing: a strip at the bottom of the screen shows the frame time (33.4 ms is on time), how long the graphics chip took, and free memory."),
};

static const item_t clip_items[] = {
    CHOICES("Clip Length", OPTION_CLIP_LENGTH, CLIP_LENGTH_COUNT, clip_length_name, NULL,
        "How long a clip lasts. Recording takes much longer than this: each frame is saved to the card as it is drawn."),
    CHOICES("Clip Size", OPTION_CLIP_SIZE, 2, screenshot_size_name, NULL,
        "Full keeps the menu's whole 640 x 480 picture, Half is 320 x 240. Half records about four times faster and makes a smaller GIF."),
    CHOICES("Clip Frame Rate", OPTION_CLIP_FPS, CLIP_FPS_COUNT, clip_fps_name, NULL,
        "30 is every frame the menu draws, the smoothest. 15 halves the frames to save and the size of the GIF."),
    CHOICES("Clip Dither", OPTION_CLIP_DITHER, 2, screenshot_dither_name, NULL,
        "Smooth evens out the console's fine dot pattern, which also makes the GIF smaller; Exact keeps every pixel as drawn."),
};
static const category_t clip_page = { "Clip Settings", clip_items, COUNT(clip_items) };

static void open_clip_row (menu_t *menu) {
    (void) menu;
    open_sub_page(&clip_page);
}

static const item_t capture_items[] = {
    FEATURE("Screenshots", FEATURE_SCREENSHOTS, "Hold the Screenshot Button for a second to save the screen as a picture in menu/screenshots on the SD card. The menu pauses a moment while it saves."),
    CHOICES("Screenshot Button", OPTION_SHOT_BUTTON, SCREENSHOT_BUTTON_COUNT, screenshot_button_name, NULL,
        "Hold START: a tap of START then works when it is let go. Hold L + R: for controllers whose START switches them off, such as the 8BitDo mod kit; L and R then work when let go."),
    CHOICES("Screenshot Size", OPTION_SHOT_SIZE, 2, screenshot_size_name, NULL,
        "Full keeps the menu's whole 640 x 480 picture. Half is 320 x 240, about what a 240p TV shows, with much smaller files."),
    CHOICES("Screenshot Dither", OPTION_SHOT_DITHER, 2, screenshot_dither_name, NULL,
        "The console draws in 16-bit color with a fine dot pattern that the TV hides. Smooth evens it out in the picture; Exact keeps every pixel as drawn (larger files)."),
    ACTION_INFO("Record Clip", clip_arm, clip_status_info, "Press A, then leave Settings: after three ticks the menu records a clip of what you do, frame by frame, into menu/clips on the SD card. The console runs slowly while it saves; the clip plays at full speed. The Companion turns it into a GIF. A again before leaving: never mind."),
    ACTION("Clip Settings...", open_clip_row,
        "How clips are recorded: their length, size, frame rate and dither."),
};


/* Console > Tools > Back Up Settings: changes made just now go in too. */
static void back_up_settings (menu_t *menu) {
    save_changes(menu);
    settings_backup_now(menu);
}

static const item_t tool_items[] = {
    ACTION("Controller Pak Manager", open_controller_paks, "The notes (game saves) on a Controller Pak: back them up to the SD card, restore one or a whole dump, delete one, or format the Pak."),
    ACTION("Test Patterns", open_test_patterns, "Pictures for setting up your TV: a grid with borders showing how much of the picture's edge it cuts off, and color bars with grey steps for brightness and color. A or right shows the next one, B comes back here."),
    ACTION("Controller Test", open_pad_test, "Each button lights up as you press it, and the stick's range shows how worn it is. Hold A for two seconds: all four ports, what is plugged into each, and a rumble test (short, long, pulse) for a Rumble Pak. Hold B for two seconds to come back here."),
    ACTION_INFO("Back Up Settings", back_up_settings, settings_backup_newest,
        "Copy everything the menu keeps about you to menu/backups on the SD card: every player's settings, tabs, collections, marks, play counts, Recent and Favorites. The last 5 are kept; a new menu version makes one by itself."),
    ACTION("Restore Backup...", settings_backup_restore_open,
        "Put back the settings from one of your backups, newest first. What you have now is backed up first, then replaced. Press RESET afterwards to start with them."),
    INFO("Memory", memory_note_info, "Free memory now. When memory runs short the menu leaves extras out instead of stopping; any left out since power-on are listed here."),
    FEATURE("Remember Settings Page", FEATURE_REMEMBER_SETTINGS, "Reopen Settings on the page and row you last used, until the console is switched off."),
    ACTION("Reset Settings", ask_reset, "Put the stock settings back to how they were on a fresh install."),
};

static const item_t clock_items[] = {
    ACTION("Set Clock", open_clock, "Set the date and time of the cart's clock, used for the clock on the tab bar, dated save backups and time played."),
    CHOICES("Clock Format", OPTION_CLOCK_24H, 2, games_ui_clock_name, NULL,
        "How times show: the clock on the tab bar and the dates of kept saves. 12-Hour reads 2:35 PM, 24-Hour reads 14:35. The time itself is set with Set Clock, just above."),
    CHOICES("Attract Mode", OPTION_ATTRACT, ATTRACT_COUNT, attract_wait_name, NULL,
        "Left alone on the covers this long, the menu puts on a show by itself, in the style below. The first button press stops it, on the game that was showing."),
    CHOICES("Attract Style", OPTION_ATTRACT_STYLE, ATTRACT_STYLE_COUNT, attract_style_name, NULL,
        "Drifting Covers: the row moves past, each game's clip playing as it goes by. Showcase: one random game at a time, its box, its clip (Expansion Pak) and a few facts. A grid of covers always has the Showcase."),
    CHOICES("Attract Direction", OPTION_ATTRACT_DIRECTION, ATTRACT_DIRECTION_COUNT, attract_direction_name, NULL,
        "Which way the covers drift in Attract Mode, with Attract Style on Drifting Covers."),
    CHOICES("Dim Screen", OPTION_SCREEN_DIM, SCREEN_DIM_COUNT, screen_dim_name, NULL,
        "Left alone this long, on any screen, the picture dims and the music goes quieter, so nothing bright sits still on a CRT. With Attract Mode on too, its show runs first. The first press wakes it."),
};

static const item_t control_items[] = {
    FEATURE("Quick Launch", FEATURE_QUICK_LAUNCH, "Tap A to start a game. Hold A to see its info instead."),
    FEATURE("Hold A To Launch", FEATURE_HOLD_LAUNCH, "Tap A to see a game's info. Hold A to start it."),
    FEATURE("Up/Down Also Scroll", FEATURE_UPDOWN_SCROLL, "Up and down move through the covers too. When this is off, up and down turn the game box over to show its back."),
    SWITCH("Wrap File List", wrap_file_list_scrolling, true, NULL, "Going past the last item jumps back to the first. On the cover rows the last game then sits to the left of the first."),
    CHOICES("Name Entry", OPTION_NAME_ENTRY, NAME_ENTRY_COUNT, name_keyboard_entry_name, NULL,
        "How names are typed (collections, profiles, themes, renaming files). Keyboard is an on-screen keyboard: A types, B erases, R is Shift, C-down a space, START or OK keeps the name. Dial spells it round a circle with the stick."),
    ACTION("Simple Mode...", open_simple_mode,
        "For a console others play on. Tick the games to show (N64, homebrew, retro), or none for the tab you came from. A starts a game at once; Settings, Options and the tabs are out of reach, also after power-off. Hold L + R + Z for 3 seconds to leave."),
};

static const item_t sound_items[] = {
    SWITCH("Sound Effects", soundfx_enabled, false, apply_soundfx, "Play sounds when moving around the menu."),
    SWITCH("Background Music", bgm_enabled, false, apply_bgm, "Play music in the menu."),
    SLIDER("Music Volume", OPTION_MUSIC_VOLUME, apply_volume, "How loud the menu's music plays. 5 is the usual level, 10 twice as loud. Left and right change it."),
    CHOICES("Music Boost", OPTION_MUSIC_BOOST, VOLUME_BOOST_STEPS, volume_boost_name, apply_volume,
        "Makes quiet music louder, on top of Music Volume. Each 3 dB step is about 1.4 times as loud; +12 dB about four times. Turn it down if the music crackles or distorts."),
    SLIDER("Sound Volume", OPTION_SOUND_VOLUME, apply_volume, "How loud the button sounds and the intro tune play. 5 is the usual level, 10 twice as loud. Left and right change it."),
};

static const item_t profile_items[] = {
    ACTION_INFO("Playing As", next_profile, playing_info, "Who is playing. Each profile has its own game saves: a new profile starts every game fresh. A switches to the next profile."),
    ACTION_INFO("New Profile", new_profile, new_profile_info, "Add a player (up to four), named with the letter dial. The new profile is switched to."),
    ACTION("Rename Profile", rename_profile, "Give the profile that is playing a new name. Its saves stay where they are."),
    ACTION_INFO("Profile Picture", choose_picture, picture_info, "The picture beside the player's name, in a ring of their color. A opens the pictures: any PNG in menu/avatars on the SD card (the Companion's Profile Pictures tab makes them). None shows the player's initial. Z there cuts one from a game manual, START renames one."),
    ACTION_INFO("Profile Color", next_color, color_info, "The color of the ring round the player's picture, and of their initial when they have none. A picks the next one."),
    CHOICES("Picture Shape", OPTION_AVATAR_SHAPE, AVATAR_SHAPE_COUNT, shape_name, shape_changed, "How every player's picture is cut: a circle or a rounded square."),
    ACTION("Delete Profile", delete_profile, "Take the profile that is playing off the list. Its saves stay on the SD card (in each saves folder, under its name), so nothing is lost. The first profile can't be deleted."),
};

/* Settings > Games > Tabs: a row per place on the bar, each opening a page
   of its own with what the tab shows and its name. One page serves all
   eight: its Shows row is pointed at the place when it opens. */
static const option_t tab_place_options[TABS_PLACES] = {
    OPTION_TAB1, OPTION_TAB2, OPTION_TAB3, OPTION_TAB4, OPTION_TAB5, OPTION_TAB6, OPTION_TAB7, OPTION_TAB8,
};
static const char *const tab_place_titles[TABS_PLACES] = {
    "First Tab", "Second Tab", "Third Tab", "Fourth Tab", "Fifth Tab", "Sixth Tab", "Seventh Tab", "Eighth Tab",
};
static int tab_place = 0;       /* the place whose page is open */

static void tab_named (menu_t *menu, const char *name) {
    (void) menu;
    if (name) {
        /* The usual name kept as it was is no name of its own. */
        bool usual = (strcmp(name, tabs_place_usual_name(tab_place)) == 0);
        tab_names_set(tab_place, usual ? "" : name);
        sound_play_effect(SFX_SETTING);
    }
}

static void rename_tab (menu_t *menu) {
    (void) menu;
    const char *own = tab_names_get(tab_place);
    letter_wheel_short_name_begin("Tab's name", own[0] ? own : tabs_place_usual_name(tab_place),
                                  TAB_NAME_MAX, tab_named);
    letter_wheel_name_allow_empty();    /* empty: its usual name */
}

static const char *tab_name_info (menu_t *menu) {
    (void) menu;
    const char *own = tab_names_get(tab_place);
    return own[0] ? own : "Usual";
}

/* The Shows list names the place's folder, if it has one (a folder tab made from the Folders tab). */
static const char *tab_shows_name (int choice) {
    return tabs_place_choice_name(tab_place, choice);
}

static const char *tab_layout_name (int choice) {
    return (choice == 0) ? "As in Style" : cover_grid_layout_name(choice - 1);
}

static void tab_shows_changed (menu_t *menu);

static item_t tab_place_items[] = {
    CHOICES("Shows", OPTION_TAB1, TAB_CHOICE_VALUES, tab_shows_name, tab_shows_changed,
        "What this tab holds: Games, Favorites, Folders, Recent, Homebrew, Collections, Retro, Hacks, any one collection, or a folder of its own (on the Folders tab, Z on a folder: Make ... a tab). None leaves it out."),
    ACTION_INFO("Name", rename_tab, tab_name_info,
        "Give this tab a name of your own, typed with the keyboard (up to 16 letters; about 10 fit on the tab). The name stays with this place on the bar. Erase it all and keep the empty name to give the tab back its usual one."),
    CHOICES("Tab Layout", OPTION_TAB1_LAYOUT, COVER_LAYOUT_COUNT + 1, tab_layout_name, NULL,
        "How this tab shows its covers: Row, Grid or Shelf. As in Style follows Look > Style > Cover Layout. The cards on the Collections tab have no shelf. It stays with this place on the bar."),    /* the last row: see tab_place_rows() */
};
static category_t tab_place_page = { "First Tab", tab_place_items, COUNT(tab_place_items) };

/* Tab Layout, the last row, is only there for a tab with a choice: Folders has a
   layout of its own (Games > Files > Folders Layout), Collections is always a
   grid for now (cover_layout_use_tab()), None has nothing. */
static void tab_place_rows (void) {
    int shows = options_get(tab_place_options[tab_place]);
    bool covers = (shows != TAB_CHOICE_NONE && shows != TAB_CHOICE_FOLDERS && shows != TAB_CHOICE_COLLECTIONS);
    tab_place_page.count = COUNT(tab_place_items) - (covers ? 0 : 1);
}

static void tab_shows_changed (menu_t *menu) {
    tab_place_rows();
    reload_browser(menu);
}

static void open_tab_place (int place) {
    tab_place = place;
    tab_place_items[0].option = tab_place_options[place];
    tab_place_items[2].option = (option_t) (OPTION_TAB1_LAYOUT + place);
    tab_place_page.label = tab_place_titles[place];
    tab_place_rows();
    open_sub_page(&tab_place_page);
}

#define TAB_PLACE_FUNCS(n) \
    static void open_tab_##n (menu_t *menu) { (void) menu; open_tab_place(n - 1); } \
    static const char *tab_info_##n (menu_t *menu) { (void) menu; return tabs_place_name(n - 1); }
TAB_PLACE_FUNCS(1)
TAB_PLACE_FUNCS(2)
TAB_PLACE_FUNCS(3)
TAB_PLACE_FUNCS(4)
TAB_PLACE_FUNCS(5)
TAB_PLACE_FUNCS(6)
TAB_PLACE_FUNCS(7)
TAB_PLACE_FUNCS(8)

static const item_t tab_items[] = {
    ACTION_INFO("First Tab", open_tab_1, tab_info_1,
        "The first place on the tab bar. The menu opens on this tab; L and R step through the tabs. A opens it: what it shows, and a name of your own."),
    ACTION_INFO("Second Tab", open_tab_2, tab_info_2,
        "The second place on the tab bar. A opens it: what it shows (None leaves it out), and a name of your own."),
    ACTION_INFO("Third Tab", open_tab_3, tab_info_3,
        "The third place on the tab bar. A opens it: what it shows (None leaves it out), and a name of your own."),
    ACTION_INFO("Fourth Tab", open_tab_4, tab_info_4,
        "The fourth place on the tab bar: Recent, Homebrew, Collections, Retro, Hacks or any one collection can go here. A opens it: what it shows, and a name of your own."),
    ACTION_INFO("Fifth Tab", open_tab_5, tab_info_5,
        "The fifth place on the tab bar. Four tabs show at a time: with more, the bar slides along as L and R move, and a ◀ or ▶ shows more tabs that way. A opens it."),
    ACTION_INFO("Sixth Tab", open_tab_6, tab_info_6,
        "The sixth place on the tab bar. A opens it: what it shows (None leaves it out), and a name of your own."),
    ACTION_INFO("Seventh Tab", open_tab_7, tab_info_7,
        "The seventh place on the tab bar. A opens it: what it shows (None leaves it out), and a name of your own."),
    ACTION_INFO("Eighth Tab", open_tab_8, tab_info_8,
        "The eighth place on the tab bar. A opens it: what it shows (None leaves it out), and a name of your own."),
};

static const item_t file_items[] = {
    CHOICES("Folders Layout", OPTION_FOLDERS_LAYOUT, FOLDERS_LAYOUT_COUNT, folders_ui_layout_name, NULL,
        "The Folders tab. List + Preview shows what is highlighted beside the list: a folder's covers and how many games it holds, a game's cover, a file's kind and size. Plain List gives long file names the whole width."),
    SWITCH("Show Hidden Files", show_protected_entries, false, reload_browser, "Show files and folders the menu normally hides."),
    SWITCH("Use Saves Folder", use_saves_folder, true, NULL, "Keep game saves in a separate saves folder."),
    SWITCH("Show Saves Folder", show_saves_folder, false, reload_browser, "Show saves folders in the file list."),
    SWITCH("Show Save Files", show_save_files, false, reload_browser, "Show save files in the file list."),
    SWITCH("Show Cheat Files", show_cheat_files, false, reload_browser, "Show cheat files in the file list."),
#ifdef FEATURE_AUTOLOAD_ROM_ENABLED
    SWITCH("ROM Loading Bar", loading_progress_bar_enabled, true, NULL, "Show a progress bar while a game loads."),
#else
    SWITCH("Fast Reboot ROM", rom_fast_reboot_enabled, false, NULL, "Press the console's Reset button to restart the last game."),
#endif
};

/* Save Log: the menu's last log lines to sd:/menu/log.txt, for a bug report (log_file.h). */
static int log_state = 0;   /* 0 not saved yet, 1 saved, 2 the card refused */

static void save_log (menu_t *menu) {
    log_state = log_file_save(menu->storage_prefix) ? 1 : 2;
    sound_play_effect((log_state == 1) ? SFX_SETTING : SFX_ERROR);
}

static const char *save_log_info (menu_t *menu) {
    (void) menu;
    if (log_state == 1) {
        return "Saved";
    }
    if (log_state == 2) {
        return "Card error";
    }
    return log_file_crash_saved() ? "Crash log saved" : "";
}

static const item_t information_items[] = {
    ACTION("What's New", open_whats_new, "What came with this version of the menu, with Vee: A on an item goes straight to its setting, and B comes back."),
    ACTION("Setup Wizard", open_setup_wizard, "Vee asks her setup questions again: your console and TV, the picture, where your games are, regions and names, the look, the start-up, and how she talks. Each starts on what you have now."),
    ACTION("Menu Information", open_credits, "The menu's version, the people and projects it is built on, and the music and sound credits."),
    ACTION("Flashcart Information", open_flashcart_info, "The SummerCart64's firmware version and what it supports."),
    ACTION("N64 Information", open_system_info, "The console: Expansion Pak or not, region, the controllers plugged in and whether a 64DD drive is attached."),
    ACTION_INFO("Save Log", save_log, save_log_info,
        "For a bug report: A saves the menu's last few hundred log lines to menu/log.txt on the SD card; attach it to your report. After a crash, press RESET and the lines from before it are saved as menu/crash-log.txt."),
};

static const category_t look_pages[] = {
    { "Theme", theme_items, COUNT(theme_items) },
    { "Style", style_items, COUNT(style_items) },
    { "Covers", cover_items, COUNT(cover_items) },
    { "Sides & 3D", box_items, COUNT(box_items) },
    { "Badges", badge_items, COUNT(badge_items) },
    { "Game Info", game_info_items, COUNT(game_info_items) },
    { "Start-up", startup_items, COUNT(startup_items) },
};

static const category_t games_pages[] = {
    { "Library", library_items, COUNT(library_items) },
    { "Game Names", name_items, COUNT(name_items) },
    { "Game Folders", folder_items, COUNT(folder_items) },
    { "Saves & Play", play_items, COUNT(play_items) },
    { "Tabs", tab_items, COUNT(tab_items) },
    { "Profiles", profile_items, COUNT(profile_items) },
    { "Files", file_items, COUNT(file_items) },
};

static const category_t console_pages[] = {
    { "Controls", control_items, COUNT(control_items) },
    { "Sound", sound_items, COUNT(sound_items) },
    { "TV & Video", video_items, COUNT(video_items) },
    { "Clock & Idle", clock_items, COUNT(clock_items) },
    { "Captures", capture_items, COUNT(capture_items) },
    { "Tools", tool_items, COUNT(tool_items) },
    { "Assistant", assistant_items, COUNT(assistant_items) },
    { "About", information_items, COUNT(information_items) },
};

static const category_t help_pages[] = {
    { "Questions", help_items, COUNT(help_items) },
};

/* The headings along the top, switched with L and R; each holds its pages. */
static const group_t groups[] = {
    { "Look", look_pages, COUNT(look_pages) },
    { "Games", games_pages, COUNT(games_pages) },
    { "Console", console_pages, COUNT(console_pages) },
    { "Help", help_pages, COUNT(help_pages) },
};

/* ---------- state ---------- */

static int group;
/* The Help heading shows the questions straight away. */
static bool help_heading (void);

static int group = 0;           /* the heading along the top: Look, Games, Console, Help */

static bool help_heading (void) {
    return groups[group].pages == help_pages;
}
static int category = 0;        /* the page within that heading */
static int item = 0;
static bool in_items = false;   /* false: choosing a page, true: inside one */
static int first_row = 0;       /* first setting shown, when a category has more than fit */

static void open_sub_page (const category_t *page) {
    sub_from_item = item;
    sub_page = page;
    item = 0;
    first_row = 0;
}

/* The page shown: a row's own page while one is open, else the chosen one. */
static const category_t *current_page (void) {
    return sub_page ? sub_page : &groups[group].pages[category];
}

/* ---------- search (Z): every row whose name, or name and help, holds the words typed ---------- */

#define SEARCH_MAX      (192)
#define SEARCH_LENGTH   (28)    /* the naming keyboard's longest name, and its end */

typedef struct {
    const item_t *it;
    int8_t group, page, row;        /* where the row is */
    const category_t *sub;          /* a row's own page (My Assistants) the row is on, or NULL */
    int8_t sub_row;
} search_hit_t;

static search_hit_t hits[SEARCH_MAX];
static int hit_count = 0;
static int hit_names = 0;           /* the first this many matched by name */
static int hit_row = 0, hit_first = 0;
static char search_query[SEARCH_LENGTH];
static bool search_view = false;    /* the list of what was found is showing */
static bool from_search = false;    /* a row was gone to from that list: B goes back to it */
static char no_match[SEARCH_LENGTH + 40];

/* Where Settings was before searching, for B on the list. */
static struct {
    int group, category, item, first_row, sub_from_item;
    bool in_items;
    const category_t *sub_page;
} before;

/* The page a row opens in its own place (My Assistants..., Title Panel Badges...), or NULL: search looks there too. */
static const category_t *row_sub_page (const item_t *it) {
    if (it->type != ITEM_ACTION && it->type != ITEM_INFO) {
        return NULL;
    }
    if (it->action == open_assistants_row) {
        return &fairy_page;
    }
    if (it->action == open_panel_badges_row) {
        return &panel_badge_page;
    }
    if (it->action == open_mix_row) {
        return &mix_page;
    }
    if (it->action == open_night_row) {
        return &night_page;
    }
    if (it->action == open_shown_row) {
        return &shown_page;
    }
    if (it->action == open_game_clips_row) {
        return &game_clips_page;
    }
    if (it->action == open_boxes_row) {
        return &boxes_page;
    }
    if (it->action == open_clip_row) {
        return &clip_page;
    }
    return NULL;
}

static void search_add (settings_search_match_t pass, const item_t *it, int g, int p, int r, const category_t *sub, int sub_row) {
    if (hit_count < SEARCH_MAX && settings_search_match(search_query, it->label, settings_help(it->label)) == pass) {
        hits[hit_count++] = (search_hit_t) { .it = it, .group = g, .page = p, .row = r, .sub = sub, .sub_row = sub_row };
    }
}

/* Names first, then help, each in the menu's own order; a row's own page's rows just after that row. */
static void search_build (void) {
    hit_count = 0;
    settings_search_match_t passes[2] = { SETTINGS_SEARCH_NAME, SETTINGS_SEARCH_HELP };
    for (int pass = 0; pass < 2; pass++) {
        for (int g = 0; g < COUNT(groups); g++) {
            for (int p = 0; p < groups[g].count; p++) {
                const category_t *page = &groups[g].pages[p];
                for (int r = 0; r < page->count; r++) {
                    const item_t *it = &page->items[r];
                    search_add(passes[pass], it, g, p, r, NULL, -1);
                    const category_t *own = row_sub_page(it);
                    for (int k = 0; own && k < own->count; k++) {
                        search_add(passes[pass], &own->items[k], g, p, r, own, k);
                    }
                }
            }
        }
        if (pass == 0) {
            hit_names = hit_count;
        }
    }
    hit_row = 0;
    hit_first = 0;
}

static void search_done (menu_t *menu, const char *typed) {
    (void) menu;
    if (!typed || !typed[0]) {
        return;     /* given up: stay where we were */
    }
    char old[SEARCH_LENGTH];
    snprintf(old, sizeof(old), "%s", search_query);
    snprintf(search_query, sizeof(search_query), "%s", typed);
    search_build();
    debugf("settings search: \"%s\", %d found (%d by name)\n", search_query, hit_count, hit_names);
    if (hit_count == 0) {
        snprintf(no_match, sizeof(no_match), "No settings match \"%s\".", typed);
        notice = no_match;
        snprintf(search_query, sizeof(search_query), "%s", old);    /* the list shown before stays */
        if (old[0]) {
            search_build();
        }
        return;
    }
    search_view = true;
    from_search = false;
    assistant_note_used(ASSISTANT_USED_SETTINGS_SEARCH);
    sound_play_effect(SFX_ENTER);
}

static void search_begin (void) {
    if (!search_view && !from_search) {
        before.group = group;
        before.category = category;
        before.item = item;
        before.first_row = first_row;
        before.sub_from_item = sub_from_item;
        before.in_items = in_items;
        before.sub_page = sub_page;
    }
    /* A new search starts empty; from the list (or a row found) the words typed last can be changed. */
    letter_wheel_name_begin("Search settings", (search_view || from_search) ? search_query : NULL, search_done);
    sound_play_effect(SFX_ENTER);
}

static void search_leave (void) {
    group = before.group;
    category = before.category;
    item = before.item;
    first_row = before.first_row;
    sub_from_item = before.sub_from_item;
    in_items = before.in_items;
    sub_page = before.sub_page;
    search_view = false;
    from_search = false;
}

/* What's new's "Show me": the row at "Look > Style > Animations" (a row's own page adds a part). */
static bool from_whats_new = false;
static struct {
    int group, category, item, first_row, sub_from_item;
    bool in_items;
    const category_t *sub_page;
} wn_before;

static void search_jump (const search_hit_t *h);

static bool show_path (const char *path) {
    char parts[4][40];
    int n = 0;
    const char *p = path;
    while (*p && n < 4) {
        const char *end = strstr(p, " > ");
        size_t length = end ? (size_t) (end - p) : strlen(p);
        snprintf(parts[n++], sizeof(parts[0]), "%.*s", (int) length, p);
        p = end ? end + 3 : p + length;
    }
    for (int g = 0; n >= 3 && g < COUNT(groups); g++) {
        if (strcmp(groups[g].label, parts[0]) != 0) {
            continue;
        }
        for (int pg = 0; pg < groups[g].count; pg++) {
            const category_t *page = &groups[g].pages[pg];
            if (strcmp(page->label, parts[1]) != 0) {
                continue;
            }
            for (int r = 0; r < page->count; r++) {
                if (strcmp(page->items[r].label, parts[2]) != 0) {
                    continue;
                }
                search_hit_t h = { .it = &page->items[r], .group = g, .page = pg, .row = r, .sub = NULL, .sub_row = -1 };
                const category_t *own = (n == 4) ? row_sub_page(&page->items[r]) : NULL;
                for (int k = 0; own && k < own->count; k++) {
                    if (strcmp(own->items[k].label, parts[3]) == 0) {
                        h.sub = own;
                        h.sub_row = k;
                    }
                }
                wn_before.group = group;
                wn_before.category = category;
                wn_before.item = item;
                wn_before.first_row = first_row;
                wn_before.sub_from_item = sub_from_item;
                wn_before.in_items = in_items;
                wn_before.sub_page = sub_page;
                search_jump(&h);
                from_search = false;
                from_whats_new = true;
                return true;
            }
        }
    }
    debugf("settings: no row at \"%s\"\n", path);
    return false;
}

static void whats_new_back (void) {
    group = wn_before.group;
    category = wn_before.category;
    item = wn_before.item;
    first_row = wn_before.first_row;
    sub_from_item = wn_before.sub_from_item;
    in_items = wn_before.in_items;
    sub_page = wn_before.sub_page;
    from_whats_new = false;
    whats_new_resume();
}

static void search_jump (const search_hit_t *h) {
    group = h->group;
    category = h->page;
    in_items = true;
    sub_page = NULL;
    item = h->row;
    first_row = 0;
    if (h->sub) {
        open_sub_page(h->sub);      /* B on it still comes back here, to the list */
        item = h->sub_row;
    }
    search_view = false;
    from_search = true;
}

static bool *switch_value (menu_t *menu, const item_t *it) {
    return (bool *) ((char *) &menu->settings + it->offset);
}

/* A choice with more than four values opens a list to pick from instead of
   stepping through them one A press at a time. */
#define PICK_DIRECT_MAX     (4)
#define PICK_VALUES_MAX     (128)
#define PICK_ROWS_SHOWN     (9)
#define PICK_ROW_HEIGHT     (26)
#define PICK_WIDTH          (360)

static const item_t *picking = NULL;    /* the setting whose list is open */
static int pick_values[PICK_VALUES_MAX];    /* its values in use (those with a name) */
static int pick_count = 0;
static int pick_row = 0, pick_first = 0;

/* The values of a choice that are in use. */
static int choice_values (const item_t *it, int *out, int most) {
    int n = 0;
    for (int v = 0; v < it->choice_count && n < most; v++) {
        if (it->choice_name(v)[0]) {
            out[n++] = v;
        }
    }
    return n;
}

static bool pick_open (const item_t *it) {
    pick_count = choice_values(it, pick_values, PICK_VALUES_MAX);
    if (pick_count <= PICK_DIRECT_MAX) {
        return false;
    }
    picking = it;
    if (it->option == OPTION_THEME) {
        theme_browse_open(pick_values, pick_count);     /* colour squares, and the theme under the cursor shown live */
    }
    pick_row = 0;
    for (int i = 0; i < pick_count; i++) {
        if (pick_values[i] == options_get(it->option)) {
            pick_row = i;
        }
    }
    pick_first = (pick_row >= PICK_ROWS_SHOWN) ? pick_row - (PICK_ROWS_SHOWN / 2) : 0;
    if (pick_first > pick_count - PICK_ROWS_SHOWN) {
        pick_first = pick_count - PICK_ROWS_SHOWN;
    }
    if (pick_first < 0) {
        pick_first = 0;     /* a list shorter than the window */
    }
    return true;
}

static void pick_process (menu_t *menu) {
    int step = menu->actions.go_fast ? PICK_ROWS_SHOWN : 1;
    if (menu->actions.go_up && pick_row > 0) {
        pick_row = (pick_row - step < 0) ? 0 : pick_row - step;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down && pick_row < pick_count - 1) {
        pick_row = (pick_row + step >= pick_count) ? pick_count - 1 : pick_row + step;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter) {
        if (picking->option == OPTION_THEME) {
            theme_browse_close(true);
        }
        options_change(picking->option, pick_values[pick_row]);
        if (picking->changed) {
            picking->changed(menu);
        }
        unsaved = true;
        changed_at = get_ticks_ms();
        picking = NULL;
        sound_play_effect(SFX_SETTING);
        return;
    } else if (menu->actions.lz_context && picking->option == OPTION_THEME) {
        theme_shuffle_toggle(pick_values[pick_row]);    /* Z: in or out of Theme Shuffle's picks */
        sound_play_effect(SFX_SETTING);
    } else if (menu->actions.back) {
        if (picking->option == OPTION_THEME) {
            theme_browse_close(false);  /* the theme in use comes back */
        }
        picking = NULL;
        sound_play_effect(SFX_EXIT);
        return;
    }
    if (pick_row < pick_first) {
        pick_first = pick_row;
    } else if (pick_row >= pick_first + PICK_ROWS_SHOWN) {
        pick_first = pick_row - PICK_ROWS_SHOWN + 1;
    }
    if (picking->option == OPTION_THEME) {
        theme_browse_step(pick_values[pick_row]);
    }
}

static void pick_draw (void) {
    if (!picking) {
        return;
    }
    bool themes = (picking->option == OPTION_THEME);   /* the Theme list carries colour squares */
    int width = themes ? (PICK_WIDTH + THEME_BROWSE_SWATCH_WIDTH + 16) : PICK_WIDTH;
    int shown = (pick_count < PICK_ROWS_SHOWN) ? pick_count : PICK_ROWS_SHOWN;
    int height = 40 + (shown * PICK_ROW_HEIGHT) + 8 + (themes ? PICK_ROW_HEIGHT + 4 : 0);   /* themes: a line for a theme's own font */
    ui_components_dialog_draw(width, height);
    int x0 = DISPLAY_CENTER_X - (width / 2);
    int y0 = DISPLAY_CENTER_Y - (height / 2);
    rdpq_text_printf(&(rdpq_textparms_t) { .width = width, .height = 26, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES, .style_id = STL_GRAY }, FNT_DEFAULT, x0, y0 + 6, "%s",
        themes ? "Theme  (Ⓩ marks for Shuffle)" : picking->label);
    int current = options_get(picking->option);
    static animations_glide_t pick_glide;
    int bar_y = animations_glide(&pick_glide, y0 + 34 + ((pick_row - pick_first) * PICK_ROW_HEIGHT));   /* Showy: the bar glides between rows */
    ui_components_box_draw(x0 + 8, bar_y, x0 + width - 8, bar_y + PICK_ROW_HEIGHT, CONTEXT_MENU_HIGHLIGHT_COLOR);
    for (int i = 0; i < shown; i++) {
        int r = pick_first + i;
        int y = y0 + 34 + (i * PICK_ROW_HEIGHT);
        if (themes) {
            theme_browse_swatch_draw(pick_values[r], x0 + width - 44 - THEME_BROWSE_SWATCH_WIDTH, y, PICK_ROW_HEIGHT);
            if (theme_shuffle_marked(pick_values[r])) {
                rdpq_text_printf(&(rdpq_textparms_t) { .width = 14, .height = PICK_ROW_HEIGHT, .valign = VALIGN_CENTER, .style_id = STL_YELLOW },
                    FNT_DEFAULT, x0 + 10, y, "*");     /* marked for Theme Shuffle */
            }
        }
        rdpq_text_printf(&(rdpq_textparms_t) { .width = PICK_WIDTH - 72, .height = PICK_ROW_HEIGHT, .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES, .style_id = (pick_values[r] == current) ? STL_GREEN : STL_DEFAULT },
            FNT_DEFAULT, x0 + 24, y, "%s", picking->choice_name(pick_values[r]));
    }
    if (pick_first > 0) {
        rdpq_text_printf(&(rdpq_textparms_t) { .width = 20, .height = PICK_ROW_HEIGHT, .valign = VALIGN_CENTER }, FNT_DEFAULT,
            x0 + width - 36, y0 + 34, "▲");
    }
    if (pick_first + shown < pick_count) {
        rdpq_text_printf(&(rdpq_textparms_t) { .width = 20, .height = PICK_ROW_HEIGHT, .valign = VALIGN_CENTER }, FNT_DEFAULT,
            x0 + width - 36, y0 + 34 + ((shown - 1) * PICK_ROW_HEIGHT), "▼");
    }
    if (themes) {
        theme_browse_sample_draw(x0 + 24, y0 + 34 + (shown * PICK_ROW_HEIGHT) + 4, width - 48, PICK_ROW_HEIGHT);
    }
    animations_dialog_end();
}

/* Rows with a value that left and right step through (A steps forward). */
static bool has_value (const item_t *it) {
    return it->type == ITEM_SWITCH || it->type == ITEM_FEATURE || it->type == ITEM_CHOICE;
}

/* dir: 1 the next value (A, right), -1 the one before (left). */
static void change_item (menu_t *menu, const item_t *it, int dir) {
    switch (it->type) {
        case ITEM_SWITCH: {
            bool *value = switch_value(menu, it);
            *value = !*value;
            if (it->changed) {
                it->changed(menu);
            }
            settings_dirty = true;
            break;
        }
        case ITEM_FEATURE: {
            /* Default -> On -> Off -> Default (left goes the other way) */
            int value = features_user_get(it->feature);
            int next = (dir > 0) ? ((value == FEATURE_UNSET) ? 1 : (value == 1) ? 0 : FEATURE_UNSET)
                                 : ((value == FEATURE_UNSET) ? 0 : (value == 0) ? 1 : FEATURE_UNSET);
            features_user_change(it->feature, next);
            if (it->feature == FEATURE_REVIEW_SCORES) {
                resort_browser(menu);   /* Sort By's Review Score comes and goes with it */
            }
            break;
        }
        case ITEM_CHOICE: {
            int next = options_get(it->option);
            for (int tries = 0; tries < it->choice_count; tries++) {
                next = (next + dir + it->choice_count) % it->choice_count;
                if (it->choice_name(next)[0]) {
                    break;      /* a value with no name is not in use (a tab for a collection there isn't) */
                }
            }
            options_change(it->option, next);
            if (it->changed) {
                it->changed(menu);
            }
            break;
        }
        case ITEM_ACTION:
            it->action(menu);
            break;
        case ITEM_INFO:
        case ITEM_SLIDER:
            break;
    }

    unsaved = true;
    changed_at = get_ticks_ms();
}

static void process (menu_t *menu) {
    if (picking) {
        pick_process(menu);     /* a setting's list of values is open */
        return;
    }
    if (assistant_list_process(menu)) {
        return;                 /* My Assistants is open */
    }
    if (notice) {
        if (menu->actions.enter || menu->actions.back || menu->actions.options || menu->actions.settings || menu->actions.lz_context
            || menu->actions.go_up || menu->actions.go_down || menu->actions.go_left || menu->actions.go_right) {
            notice = NULL;  /* any button */
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    if (letter_wheel_naming()) {
        letter_wheel_name_process(menu);    /* naming a profile or a theme */
        return;
    }
    if (theme_editor_active()) {
        theme_editor_process(menu);
        return;
    }
    if (tv_patterns_active()) {
        tv_patterns_process(menu);     /* Console > Tools > Test Patterns */
        return;
    }
    const char *go = whats_new_take_jump();
    if (go) {
        if (!show_path(go)) {
            whats_new_resume();     /* no such row: the list again */
        }
        return;
    }
    if (whats_new_active()) {
        whats_new_process(menu);       /* Console > About > What's New */
        return;
    }
    if (setup_wizard_active()) {
        setup_wizard_process(menu);    /* Console > About > Setup Wizard */
        return;
    }
    if (library_stats_active()) {
        library_stats_process(menu);   /* Games > Saves & Play > Library Stats */
        return;
    }
    if (pad_test_active()) {
        pad_test_process(menu);        /* Console > Tools > Controller Test */
        return;
    }
    /* The Help heading is the questions themselves (the owner, 2026-11-14:
       a row to press A on first was one step too many). L and R move on to
       the next heading; B on the topics leaves Settings, as on any heading. */
    if (help_heading()) {
        if (!assistant_ask_active()) {
            assistant_ask_open_help();
        }
        joypad_buttons_t pressed = screenshot_pressed();    /* as the headings read L and R below */
        if (pressed.l || pressed.r) {
            assistant_ask_close();
            group = (group + (pressed.r ? 1 : COUNT(groups) - 1)) % COUNT(groups);
            sub_page = NULL;
            category = item = 0;
            in_items = false;
            sound_play_effect(SFX_TAB);
            return;
        }
        if (menu->actions.back && assistant_ask_at_topics()) {
            assistant_ask_close();
            menu->next_mode = games_ui_origin();
            if (animations_showy()) {
                tabs_slide_begin(menu, -1);
            }
            sound_play_effect(SFX_EXIT);
            return;
        }
    }
    if (assistant_ask_active()) {
        assistant_ask_process(menu);   /* the Help heading, or "Ask Vee..." from a cover tab's Z */
        return;
    }
    if (settings_backup_restore_active()) {
        settings_backup_restore_process(menu);     /* Restore Backup...'s list, or a note */
        return;
    }
    if (avatar_pick_active()) {
        avatar_pick_process(menu);
        return;
    }
    if (confirm_delete >= 0) {
        if (menu->actions.enter) {
            profiles_delete(confirm_delete);
            profile_pick_refresh(menu);     /* deleting the player in use goes back to the first */
            confirm_delete = -1;
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back) {
            confirm_delete = -1;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    if (confirm_reset) {
        if (menu->actions.enter) {
            confirm_reset = false;
            settings_dirty = false; // don't write the old values back over the reset
            settings_reset_to_defaults();
            notice = "Reboot N64 to take effect!";
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back) {
            confirm_reset = false;
            sound_play_effect(SFX_EXIT);
        }
        return;
    }

    joypad_buttons_t pressed = screenshot_pressed();
    if (search_view) {
        /* The list of rows found. */
        if (pressed.z) {
            search_begin();     /* change the words */
        } else if (menu->actions.go_up && hit_row > 0) {
            hit_row--;
            sound_play_effect(SFX_CURSOR);
        } else if (menu->actions.go_down && hit_row < hit_count - 1) {
            hit_row++;
            sound_play_effect(SFX_CURSOR);
        } else if (menu->actions.enter) {
            search_jump(&hits[hit_row]);
            sound_play_effect(SFX_ENTER);
        } else if (menu->actions.back) {
            search_leave();
            sound_play_effect(SFX_EXIT);
        }
        return;
    }
    if (pressed.z) {
        search_begin();
        return;
    }

    /* L and R step through the headings, going round, back to their first page. */
    if (pressed.l || pressed.r) {
        from_search = false;
        from_whats_new = false;
        group = (group + (pressed.r ? 1 : COUNT(groups) - 1)) % COUNT(groups);
        sub_page = NULL;
        category = 0;
        item = 0;
        in_items = false;
        sound_play_effect(SFX_TAB);
        return;
    }

    const category_t *cat = current_page();

    if (!in_items) {
        if (menu->actions.go_up && category > 0) {
            category--;
            item = 0;
            sound_play_effect(SFX_CURSOR);
        } else if (menu->actions.go_down && category < groups[group].count - 1) {
            category++;
            item = 0;
            sound_play_effect(SFX_CURSOR);
        } else if (menu->actions.enter || menu->actions.go_right) {
            in_items = true;
            item = 0;
            sound_play_effect(SFX_ENTER);
        } else if (menu->actions.back) {
            menu->next_mode = games_ui_origin(); // back to the tab Settings was opened from
            if (animations_showy()) {
                tabs_slide_begin(menu, -1);     // Showy: the tab's covers come back in from the side
            }
            sound_play_effect(SFX_EXIT);
        }
        return;
    }

    if (menu->actions.go_up && item > 0) {
        item--;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down && item < cat->count - 1) {
        item++;
        sound_play_effect(SFX_CURSOR);
    } else if (cat->items[item].type == ITEM_SLIDER && (menu->actions.go_left || menu->actions.go_right)) {
        const item_t *it = &cat->items[item];
        int v = options_get(it->option) + (menu->actions.go_right ? 1 : -1);
        if (v >= 0 && v <= VOLUME_STEPS) {
            options_change(it->option, v);
            if (it->changed) {
                it->changed(menu);
            }
            unsaved = true;
            changed_at = get_ticks_ms();
            if (it->option == OPTION_SOUND_VOLUME) {
                sound_play_effect(SFX_SETTING);     /* heard at the new level; the music slider stays quiet so the music can be heard */
            }
        }
    } else if (menu->actions.enter) {
        if (cat->items[item].type == ITEM_SLIDER) {
            return;
        }
        if (cat->items[item].type == ITEM_CHOICE && pick_open(&cat->items[item])) {
            sound_play_effect(SFX_ENTER);   /* more than four values: a list to pick from */
            return;
        }
        change_item(menu, &cat->items[item], 1);
        sound_play_effect(SFX_SETTING);
    } else if (has_value(&cat->items[item]) && (menu->actions.go_left || menu->actions.go_right)) {
        change_item(menu, &cat->items[item], menu->actions.go_right ? 1 : -1);   /* the arrows beside the value */
        sound_play_effect(SFX_SETTING);
    } else if (from_whats_new && (menu->actions.back || menu->actions.go_left)) {
        whats_new_back();           /* back to What's new's list */
        sound_play_effect(SFX_EXIT);
    } else if (from_search && (menu->actions.back || menu->actions.go_left)) {
        from_search = false;
        sub_page = NULL;
        search_view = true;         /* back to the list of rows found */
        sound_play_effect(SFX_EXIT);
    } else if (menu->actions.back || menu->actions.go_left) {
        if (sub_page) {
            sub_page = NULL;            /* back to the row it was opened from */
            item = sub_from_item;
        } else {
            in_items = false;
        }
        sound_play_effect(SFX_EXIT);
    }
}

/* ---------- drawing ---------- */

#define ROW_HEIGHT      (26)
#define TITLE_Y         (VISIBLE_AREA_Y0 + 10)
#define ROWS_Y          (TITLE_Y + 32)
#define LEFT_X          (VISIBLE_AREA_X0 + TEXT_MARGIN_HORIZONTAL)
#define LEFT_WIDTH      (148)
#define DIVIDER_X       (LEFT_X + LEFT_WIDTH + 8)
#define ITEMS_X         (DIVIDER_X + 12)
#define ITEMS_WIDTH     (VISIBLE_AREA_X1 - TEXT_MARGIN_HORIZONTAL - ITEMS_X)
#define VISIBLE_ROWS    (8)     /* settings shown at once; longer lists scroll */
#define PANEL_PAD       (4)     /* the panels reach this far round their rows */
#define HELP_Y          (ROWS_Y + (VISIBLE_ROWS * ROW_HEIGHT) + PANEL_PAD + 6)  /* top of the help panel */
#define HELP_GAP        (4)     /* between the help panel and the hint band */
#define HELP_PAD        (8)     /* inside the help panel */
#define HELP_HEADING    (22)
#define ROW_PADDING     (6)
#define INFO_NAME_WIDTH (176)   /* an information row's name ("Missing Metadata"); its value gets the rest */
#define SCROLLBAR_X     (ITEMS_X + ITEMS_WIDTH + 3)
#define SCROLLBAR_WIDTH (4)

static void draw_fill (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_mode_push();
        rdpq_set_mode_fill(color);
        rdpq_fill_rectangle(x0, y0, x1, y1);
    rdpq_mode_pop();
}

/* The pane being used gets a solid bar; the other keeps a thin underline. */
static void draw_selection (int x, int y, int width, bool focused) {
    if (focused) {
        games_ui_round_fill(x, y, x + width, y + ROW_HEIGHT, FILE_LIST_HIGHLIGHT_COLOR);
    } else {
        draw_fill(x + 4, y + ROW_HEIGHT - 2, x + width - 4, y + ROW_HEIGHT, theme_get()->accent);
    }
}

static void draw_text (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *text) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width - (ROW_PADDING * 2),
        .height = ROW_HEIGHT,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, x + ROW_PADDING, y, "%s", text);
}

/* Each page's icon (rom:/settings_icons.sprite: 18 x 18 pictures side by
   side, made by make_icons.py), tinted in the text color. */
#define PAGE_ICON       (18)

static void draw_page_icon (int index, int x, int y) {
    static sprite_t *icons = NULL;
    if (!icons) {
        icons = sprite_load("rom:/menu/sprites/settings_icons.sprite");     /* 3.4 KB, kept */
    }
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (0,0,0,TEX0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_set_prim_color(theme_get()->text);
        rdpq_sprite_blit(icons, x, y, &(rdpq_blitparms_t) { .s0 = index * PAGE_ICON, .width = PAGE_ICON });
    rdpq_mode_pop();
}

#define FAIRY_PREVIEW   (42)    /* the fairy on the My Assistants page */
#define GROUP_TAB_WIDTH (100)
#define GROUP_TAB_GAP   (6)
#define GROUP_TAB_Y     (TITLE_Y - 2)
#define PLAYER_PICTURE  (24)    /* the player's picture at the top right, with 2+ profiles */

/* The headings as tabs, like the tab bar on the cover rows: the one in use
   an accent block with white letters (Showy: the block glides). */
static void draw_group_tabs (void) {
    const theme_t *t = theme_get();
    for (int i = 0; i < COUNT(groups); i++) {
        int x = LEFT_X + i * (GROUP_TAB_WIDTH + GROUP_TAB_GAP);
        games_ui_round_fill(x, GROUP_TAB_Y, x + GROUP_TAB_WIDTH, GROUP_TAB_Y + ROW_HEIGHT, t->tab_inactive);
    }
    static animations_glide_t block_glide;
    int block_x = animations_glide(&block_glide, LEFT_X + group * (GROUP_TAB_WIDTH + GROUP_TAB_GAP));
    games_ui_round_fill(block_x, GROUP_TAB_Y, block_x + GROUP_TAB_WIDTH, GROUP_TAB_Y + ROW_HEIGHT, t->accent);
    for (int i = 0; i < COUNT(groups); i++) {
        int x = LEFT_X + i * (GROUP_TAB_WIDTH + GROUP_TAB_GAP);
        rdpq_text_printf(&(rdpq_textparms_t) { .width = GROUP_TAB_WIDTH, .height = ROW_HEIGHT, .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER, .style_id = (i == group) ? STL_WHITE : STL_GRAY }, FNT_DEFAULT, x, GROUP_TAB_Y, "%s", groups[i].label);
    }
}

static const char *on_off (bool on) {
    return on ? "On" : "Off";
}

static const char *switch_text (const item_t *it, bool on) {
    const char *text = on ? it->on_text : it->off_text;
    return text ? text : on_off(on);
}

#define SLIDER_WIDTH    (150)
#define SLIDER_NUMBER   (36)    /* room for "10" after the bar */

/* A bar in ten steps, filled up to the value, and the value after it. */
static void draw_slider (const item_t *it, int y) {
    int v = options_get(it->option);
    char number[8];
    snprintf(number, sizeof(number), "%d", v);
    draw_text(ITEMS_X, y, ITEMS_WIDTH, ALIGN_LEFT, STL_DEFAULT, it->label);
    draw_text(ITEMS_X, y, ITEMS_WIDTH, ALIGN_RIGHT, STL_DEFAULT, number);
    int x1 = ITEMS_X + ITEMS_WIDTH - ROW_PADDING - SLIDER_NUMBER;
    int x0 = x1 - SLIDER_WIDTH;
    int step = SLIDER_WIDTH / VOLUME_STEPS;
    int y0 = y + (ROW_HEIGHT / 2) - 5;
    for (int i = 0; i < VOLUME_STEPS; i++) {
        int sx = x0 + i * step;
        draw_fill(sx, y0, sx + step - 4, y0 + 10, (i < v) ? theme_get()->accent : theme_get()->tab_inactive);
    }
}

#define PILL_WIDTH      (48)
#define PILL_HEIGHT     (20)
#define DOT_SIZE        (6)
#define DOT_STEP        (10)
#define DOTS_MOST       (6)     /* more values than this get no dots (themes, tabs, sort orders) */

/* On and Off as a small rounded pill at the row's right: green On, grey Off. */
static void draw_pill (int y, bool on) {
    int x1 = ITEMS_X + ITEMS_WIDTH - ROW_PADDING;
    int y0 = y + (ROW_HEIGHT - PILL_HEIGHT) / 2;
    games_ui_round_fill(x1 - PILL_WIDTH, y0, x1, y0 + PILL_HEIGHT, on ? RGBA32(0x14, 0x94, 0x34, 0xFF) : theme_get()->tab_inactive);
    rdpq_text_printf(&(rdpq_textparms_t) { .width = PILL_WIDTH, .height = PILL_HEIGHT, .align = ALIGN_CENTER, .valign = VALIGN_CENTER,
        .style_id = on ? STL_WHITE : STL_GRAY }, FNT_DEFAULT, x1 - PILL_WIDTH, y0, "%s", on_off(on));
}

/* A dot per value, the one in use in the accent color. @return The room they took. */
static int draw_dots (int y, int count, int current) {
    if (count < 2 || count > DOTS_MOST) {
        return 0;
    }
    int x1 = ITEMS_X + ITEMS_WIDTH - ROW_PADDING;
    int x = x1 - (count * DOT_STEP) + (DOT_STEP - DOT_SIZE);
    int y0 = y + (ROW_HEIGHT - DOT_SIZE) / 2;
    for (int i = 0; i < count; i++, x += DOT_STEP) {
        draw_fill(x, y0, x + DOT_SIZE, y0 + DOT_SIZE, (i == current) ? theme_get()->accent : theme_get()->tab_inactive);
    }
    return (count * DOT_STEP) + 4;
}

#define CHANGED_WIDTH   (4)     /* the accent bar beside a changed row */
#define CHANGED_HEIGHT  (14)

/* Whether the player has changed a row from how it comes: a switch from its
   stock value, a feature from Default, a choice or slider from its default. */
static bool is_changed (menu_t *menu, const item_t *it) {
    switch (it->type) {
        case ITEM_SWITCH:   return *switch_value(menu, it) != it->stock_default;
        case ITEM_FEATURE:  return features_user_get(it->feature) != FEATURE_UNSET;
        case ITEM_CHOICE:
        case ITEM_SLIDER:   return options_get(it->option) != options_default(it->option);
        default:            return false;
    }
}

static void draw_item (menu_t *menu, const item_t *it, int y, bool selected) {
    if (is_changed(menu, it)) {
        /* Changed: a short accent bar in the panel's margin beside the row. */
        int y0 = y + (ROW_HEIGHT - CHANGED_HEIGHT) / 2;
        draw_fill(ITEMS_X - PANEL_PAD, y0, ITEMS_X - PANEL_PAD + CHANGED_WIDTH, y0 + CHANGED_HEIGHT, theme_get()->accent);
    }

    const char *value = "";
    menu_font_style_t style = STL_DEFAULT;

    int dots = 0;       /* room the value's dots take at the right */
    bool arrows = false;

    switch (it->type) {
        case ITEM_SWITCH:
            if (!it->on_text && !it->off_text) {
                draw_text(ITEMS_X, y, ITEMS_WIDTH, ALIGN_LEFT, STL_DEFAULT, it->label);
                draw_pill(y, *switch_value(menu, it));
                return;
            }
            value = switch_text(it, *switch_value(menu, it));     /* two named values (480i / 240p) */
            dots = draw_dots(y, 2, *switch_value(menu, it) ? 1 : 0);
            arrows = selected;
            break;
        case ITEM_FEATURE: {
            int user = features_user_get(it->feature);
            if (user == FEATURE_UNSET) {
                /* Not chosen by the player: show what it comes out as, dimmed.
                   (Usually the theme's value; a launch mode shows Off while
                   the other launch mode is on.) */
                value = features_enabled(it->feature) ? "Default (On)" : "Default (Off)";
                style = STL_GRAY;
                arrows = selected;
            } else {
                draw_text(ITEMS_X, y, ITEMS_WIDTH, ALIGN_LEFT, STL_DEFAULT, it->label);
                draw_pill(y, user != 0);
                return;
            }
            break;
        }
        case ITEM_CHOICE: {
            int current = options_get(it->option);
            value = it->choice_name(current);
            if (!value[0]) {
                value = it->choice_name(0);     /* a value not in use now (Review Score with Review Scores off) works as the first */
                current = 0;
            }
            int values[DOTS_MOST + 1];
            int count = choice_values(it, values, DOTS_MOST + 1);
            int place = 0;
            for (int i = 0; i < count && i <= DOTS_MOST; i++) {
                if (values[i] == current) {
                    place = i;
                }
            }
            dots = draw_dots(y, count, place);
            arrows = selected;
            break;
        }
        case ITEM_ACTION:
            if (it->info) {
                value = it->info(menu);     /* an action that also says how it stands (Record Clip) */
                style = STL_GRAY;
            }
            break;
        case ITEM_INFO:
            value = it->info(menu);
            style = STL_GRAY;
            break;
        case ITEM_SLIDER:
            draw_slider(it, y);
            return;
    }

    if (it->type == ITEM_INFO) {
        /* Long values (folder paths) get most of the row. */
        draw_text(ITEMS_X, y, INFO_NAME_WIDTH, ALIGN_LEFT, STL_DEFAULT, it->label);
        draw_text(ITEMS_X + INFO_NAME_WIDTH, y, ITEMS_WIDTH - INFO_NAME_WIDTH, ALIGN_RIGHT, style, value);
    } else if (arrows) {
        /* The selected row: arrows say left and right change it. */
        char shown[96];
        snprintf(shown, sizeof(shown), "◀ %s ▶", value);
        draw_text(ITEMS_X, y, ITEMS_WIDTH, ALIGN_LEFT, STL_DEFAULT, it->label);
        draw_text(ITEMS_X, y, ITEMS_WIDTH - dots, ALIGN_RIGHT, style, shown);
    } else {
        draw_text(ITEMS_X, y, ITEMS_WIDTH, ALIGN_LEFT, STL_DEFAULT, it->label);
        draw_text(ITEMS_X, y, ITEMS_WIDTH - dots, ALIGN_RIGHT, style, value);
    }
}

/* The button hints: one row with the cover rows' icons, in the lower of
   their two places, on the same dark band (only round that row, so the
   help above keeps its room). */
static int hints_top (void) {
    int x0, y0, x1, y1;
    games_ui_hints_rect(&x0, &y0, &x1, &y1);
    return y0 + ((y1 - y0) / 2);
}

#define LEGEND_TEXT     (66)    /* "Changed" in the body font */

static void draw_hints (const char *a_action, bool slider, bool any_changed) {
    int x0, y0, x1, y1;
    games_ui_hints_rect(&x0, &y0, &x1, &y1);
    const theme_t *t = theme_get();
    games_ui_round_fill(x0, hints_top(), x1, y1, RGBA32(t->panel.r, t->panel.g, t->panel.b, 0xD8));
    int x = GAMES_UI_HINTS_X;
    if (slider) {
        x = games_ui_hint_draw(x, 1, "◀▶", "Change");
    } else if (a_action) {
        x = games_ui_hint_draw(x, 1, "A", a_action);
    }
    x = games_ui_hint_draw(x, 1, "B", "Back");
    /* "Change Tab" shortens to "Tab" when it wouldn't clear the Changed note. */
    int limit = any_changed ? (GAMES_UI_CONTENT_X1 - (CHANGED_WIDTH + 6 + LEGEND_TEXT) - 12) : GAMES_UI_CONTENT_X1;
    bool roomy = (x + games_ui_hint_width("Z", "Search") + 16 + games_ui_hint_width("L R", "Change Tab")) <= limit;
    x = games_ui_hint_draw(x, 1, "Z", "Search");
    games_ui_hint_draw(x, 1, "L R", roomy ? "Change Tab" : "Tab");

    /* What the accent bar beside a row means, against the right edge, while
       the page shown has one. Lined up with the hints' row. */
    if (any_changed) {
        int row = (y1 - y0 - 6) / 2;            /* a hint row's height (games_ui.c) */
        int row_y = y1 - 1 - row;               /* the lower row's top */
        int height = row - 4;                   /* a hint's own height */
        int lx = GAMES_UI_CONTENT_X1 - (CHANGED_WIDTH + 6 + LEGEND_TEXT);
        int bar_y = row_y + (height - CHANGED_HEIGHT) / 2;
        draw_fill(lx, bar_y, lx + CHANGED_WIDTH, bar_y + CHANGED_HEIGHT, theme_get()->accent);
        rdpq_text_printf(&(rdpq_textparms_t) { .width = LEGEND_TEXT + 4, .height = height, .valign = VALIGN_CENTER,
            .style_id = STL_GRAY }, FNT_DEFAULT, lx + CHANGED_WIDTH + 6, row_y, "Changed");
    }
}

/* The panel along the bottom: a heading, then the help in grey, the full
   width of both columns. */
#define HELP_BADGE_WIDTH (178)

static void draw_help_box (const char *heading, const char *help, const char *note, const char *badge) {
    int x0 = LEFT_X - PANEL_PAD, x1 = ITEMS_X + ITEMS_WIDTH + PANEL_PAD;
    int y1 = hints_top() - HELP_GAP;
    games_ui_round_fill(x0, HELP_Y, x1, y1, theme_get()->panel);
    rdpq_text_printf(&(rdpq_textparms_t) { .width = x1 - x0 - (HELP_PAD * 2), .height = HELP_HEADING, .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_DEFAULT, x0 + HELP_PAD, HELP_Y + 2, "%s", heading);
    if (badge) {
        /* A warning about the setting, in orange at the heading's right. */
        int bx1 = x1 - HELP_PAD, by0 = HELP_Y + 2 + (HELP_HEADING - PILL_HEIGHT) / 2;
        games_ui_round_fill(bx1 - HELP_BADGE_WIDTH, by0, bx1, by0 + PILL_HEIGHT, RGBA32(0xD8, 0x70, 0x10, 0xFF));
        rdpq_text_printf(&(rdpq_textparms_t) { .width = HELP_BADGE_WIDTH, .height = PILL_HEIGHT, .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER, .style_id = STL_WHITE }, FNT_DEFAULT, bx1 - HELP_BADGE_WIDTH, by0, "%s", badge);
    }
    /* Laid out once per text and kept; only drawn each frame (a long help
       text laid out every frame took up to 4.5 ms, 2026-11-27). */
    static char text[1024];
    static char laid_text[1024];
    static int laid_width = -1, laid_height = -1;
    static rdpq_paragraph_t *laid = NULL;
    int width = x1 - x0 - (HELP_PAD * 2);
    int height = y1 - (HELP_Y + 2 + HELP_HEADING) - 2;
    snprintf(text, sizeof(text), "%s%s", help, note);
    if (!laid || width != laid_width || height != laid_height || strcmp(text, laid_text) != 0) {
        if (laid) {
            rdpq_paragraph_free(laid);
        }
        int bytes = strlen(text);
        laid = rdpq_paragraph_build(&(rdpq_textparms_t) {
            .width = width,
            .height = height,
            .wrap = WRAP_WORD,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, text, &bytes);
        memcpy(laid_text, text, sizeof(laid_text));
        laid_width = width;
        laid_height = height;
    }
    rdpq_paragraph_render(laid, x0 + HELP_PAD, HELP_Y + 2 + HELP_HEADING);
}

/* On the page list: the page's name and what is on it. */
static void draw_page_help (const category_t *cat) {
    static char rows[512];
    int n = 0;
    rows[0] = '\0';
    for (int i = 0; i < cat->count && n < (int) sizeof(rows) - 1; i++) {
        n += snprintf(rows + n, sizeof(rows) - n, "%s%s", (i > 0) ? ", " : "", cat->items[i].label);
    }
    draw_help_box(cat->label, rows, "", NULL);
}

static void draw_help (menu_t *menu, const item_t *it) {
    const char *note = "";
    const char *badge = NULL;
    char stock[64];
    bool console = (it->type == ITEM_SWITCH) || (it->type == ITEM_CHOICE && (it->option == OPTION_FONT || it->option == OPTION_MENU_FONT || it->option == OPTION_AVATAR_SHAPE || it->option == OPTION_CONSOLE_TYPE))
        || (it->type == ITEM_INFO && it->info == default_folder);     /* config.ini and Character Set: not per profile */

    if (it->type == ITEM_SWITCH) {
        snprintf(stock, sizeof(stock), "\nStock value: %s%s", switch_text(it, it->stock_default),
            (profiles_count() >= 2) ? ". Same for every player." : "");
        note = stock;
    } else if (console && profiles_count() >= 2) {
        note = "\nSame for every player.";
    } else if (it->type == ITEM_FEATURE) {
        if (!features_available(it->feature)) {
            badge = "Needs Expansion Pak";
        } else {
            note = "\nDefault, On or Off with A or left / right.";
        }
    } else if (it->type == ITEM_INFO && it->info == memory_note_info) {
        note = memory_note_details();
    }
    if (it->type == ITEM_CHOICE && it->option == OPTION_THEME && day_night_is_night()) {
        note = "\nNight now: the Night Theme is showing.";
    }

    draw_help_box(it->label, settings_help(it->label), note, badge);
}

/* The list of rows found: each row's name, and where it is in grey at the right. */
static void search_draw (menu_t *menu) {
    const theme_t *t = theme_get();
    int x0 = LEFT_X, x1 = ITEMS_X + ITEMS_WIDTH;

    /* Along the top: "Search" as a heading's block, the words, and how many were found. */
    games_ui_round_fill(LEFT_X, GROUP_TAB_Y, LEFT_X + GROUP_TAB_WIDTH, GROUP_TAB_Y + ROW_HEIGHT, t->accent);
    rdpq_text_printf(&(rdpq_textparms_t) { .width = GROUP_TAB_WIDTH, .height = ROW_HEIGHT, .align = ALIGN_CENTER,
        .valign = VALIGN_CENTER, .style_id = STL_WHITE }, FNT_DEFAULT, LEFT_X, GROUP_TAB_Y, "Search");
    int words_x = LEFT_X + GROUP_TAB_WIDTH + 12;
    rdpq_text_printf(&(rdpq_textparms_t) { .width = x1 - words_x - 110, .height = ROW_HEIGHT, .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_DEFAULT, words_x, GROUP_TAB_Y, "\"%s\"", search_query);
    rdpq_text_printf(&(rdpq_textparms_t) { .width = 104, .height = ROW_HEIGHT, .align = ALIGN_RIGHT, .valign = VALIGN_CENTER,
        .style_id = STL_GRAY }, FNT_DEFAULT, x1 - 104, GROUP_TAB_Y, "%d found", hit_count);

    if (hit_row < hit_first) {
        hit_first = hit_row;
    } else if (hit_row >= hit_first + VISIBLE_ROWS) {
        hit_first = hit_row - VISIBLE_ROWS + 1;
    }
    games_ui_round_fill(x0 - PANEL_PAD, ROWS_Y - PANEL_PAD, x1 + PANEL_PAD, ROWS_Y + (VISIBLE_ROWS * ROW_HEIGHT) + PANEL_PAD, t->panel);
    static animations_glide_t hit_glide;
    draw_selection(x0, animations_glide(&hit_glide, ROWS_Y + ((hit_row - hit_first) * ROW_HEIGHT)), x1 - x0, true);
    for (int i = hit_first; i < hit_count && i < hit_first + VISIBLE_ROWS; i++) {
        const search_hit_t *h = &hits[i];
        int y = ROWS_Y + ((i - hit_first) * ROW_HEIGHT);
        char where[64];
        const char *page = groups[h->group].pages[h->page].label;
        if (h->sub) {
            snprintf(where, sizeof(where), "%s > %s > %s", groups[h->group].label, page, h->sub->label);
        } else {
            snprintf(where, sizeof(where), "%s > %s", groups[h->group].label, page);
        }
        rdpq_text_printf(&(rdpq_textparms_t) { .width = 250, .height = ROW_HEIGHT, .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_DEFAULT, x0 + ROW_PADDING, y, "%s", h->it->label);
        rdpq_text_printf(&(rdpq_textparms_t) { .width = x1 - x0 - 262 - ROW_PADDING, .height = ROW_HEIGHT, .align = ALIGN_RIGHT,
            .valign = VALIGN_CENTER, .wrap = WRAP_ELLIPSES, .style_id = STL_GRAY }, FNT_DEFAULT, x0 + 262, y, "%s", where);
    }
    if (hit_count > VISIBLE_ROWS) {
        int track = VISIBLE_ROWS * ROW_HEIGHT;
        int thumb = (track * VISIBLE_ROWS) / hit_count;
        int thumb_y = ROWS_Y + ((track - thumb) * hit_first) / (hit_count - VISIBLE_ROWS);
        draw_fill(SCROLLBAR_X, ROWS_Y, SCROLLBAR_X + SCROLLBAR_WIDTH, ROWS_Y + track, t->tab_inactive);
        draw_fill(SCROLLBAR_X, thumb_y, SCROLLBAR_X + SCROLLBAR_WIDTH, thumb_y + thumb, t->accent);
    }

    draw_help(menu, hits[hit_row].it);

    int hx0, hy0, hx1, hy1;
    games_ui_hints_rect(&hx0, &hy0, &hx1, &hy1);
    games_ui_round_fill(hx0, hints_top(), hx1, hy1, RGBA32(t->panel.r, t->panel.g, t->panel.b, 0xD8));
    int x = games_ui_hint_draw(GAMES_UI_HINTS_X, 1, "A", "Go to");
    x = games_ui_hint_draw(x, 1, "B", "Back");
    games_ui_hint_draw(x, 1, "Z", "New Search");
}

#define PAGE_SLIDE_MS   (180)
#define PAGE_SLIDE_PX   (24)
#define ROWS_RISE_MS    (240)
#define ROWS_RISE_PX    (40)
static bool rows_rise_pending = false;

static void draw (menu_t *menu, surface_t *d) {
    rdpq_attach(d, NULL);

    if (tv_patterns_active()) {
        tv_patterns_draw();     // the whole screen: no background under it
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    ui_components_background_draw();

    ui_components_layout_draw();

    if (letter_wheel_keyboard_showing()) {
        letter_wheel_draw();    // naming a profile or a theme: the keyboard hides the page, so it isn't drawn
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (whats_new_active()) {
        whats_new_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (setup_wizard_active()) {
        setup_wizard_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (library_stats_active()) {
        library_stats_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (pad_test_active()) {
        pad_test_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (theme_editor_active()) {
        theme_editor_draw();
        letter_wheel_draw();    // naming the theme
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (assistant_ask_active()) {
        if (help_heading()) {
            draw_group_tabs();      /* the Help heading: the headings stay on top */
        }
        assistant_ask_draw();
        animations_draw_late(menu->mode);
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (avatar_pick_active()) {
        avatar_pick_draw();
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    if (search_view) {
        search_draw(menu);
        letter_wheel_draw();    // changing the words
        if (notice) {
            ui_components_messagebox_draw("%s\n\nPress any button.", notice);
        }
        animations_draw_late(menu->mode);
        debug_stats_overlay_draw();
        rdpq_detach_show();
        return;
    }

    const category_t *cat = current_page();

    draw_group_tabs();
    if (profiles_count() >= 2) {
        /* Whose settings these are: the player's picture in a ring of their
           color at the top right, their name before it (as under the tabs). */
        int p = profiles_current();
        int x1 = ITEMS_X + ITEMS_WIDTH + PANEL_PAD;
        int name_x0 = LEFT_X + (COUNT(groups) * (GROUP_TAB_WIDTH + GROUP_TAB_GAP)) + 8;
        avatars_draw(profiles_picture(p), x1 - PLAYER_PICTURE, GROUP_TAB_Y + (ROW_HEIGHT - PLAYER_PICTURE) / 2, PLAYER_PICTURE,
                     profiles_color(p), profiles_name(p));
        rdpq_text_printf(&(rdpq_textparms_t) { .width = x1 - PLAYER_PICTURE - 8 - name_x0, .height = ROW_HEIGHT, .align = ALIGN_RIGHT,
            .valign = VALIGN_CENTER, .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_DEFAULT, name_x0, GROUP_TAB_Y, "%s", profiles_name(p));
    } else {
        draw_text(ITEMS_X, TITLE_Y, ITEMS_WIDTH, ALIGN_RIGHT, STL_GRAY, cat->label);
    }

    // Keep the selected setting inside the rows that fit above the description.
    if (!in_items || first_row > item) {
        first_row = in_items ? item : 0;
    } else if (item >= first_row + VISIBLE_ROWS) {
        first_row = item - VISIBLE_ROWS + 1;
    }
    int last_row = first_row + VISIBLE_ROWS;
    if (last_row > cat->count) {
        last_row = cat->count;
    }

    // Showy: on opening, both columns' rows rise into place, kept to the
    // rows' area.
    static uint64_t rise_since = 0;
    if (rows_rise_pending) {
        rows_rise_pending = false;
        rise_since = get_ticks_ms();    /* from the first frame drawn, not from opening: that can take a moment */
    }
    float rise_t = animations_progress(rise_since, ROWS_RISE_MS);
    int rise = (rise_t < 1.0f) ? (int) ((1.0f - animations_ease_out(rise_t)) * ROWS_RISE_PX) & ~1 : 0;
    if (rise != 0) {
        rdpq_set_scissor(LEFT_X, ROWS_Y, display_get_width(), ROWS_Y + (VISIBLE_ROWS * ROW_HEIGHT));
    }

    /* Rounded panels behind the page list and the rows, in the theme's panel color. */
    int panel_y0 = ROWS_Y - PANEL_PAD, panel_y1 = ROWS_Y + (VISIBLE_ROWS * ROW_HEIGHT) + PANEL_PAD;
    if (rise != 0) {
        rdpq_set_scissor(0, 0, display_get_width(), display_get_height());
    }
    games_ui_round_fill(LEFT_X - PANEL_PAD, panel_y0, LEFT_X + LEFT_WIDTH + PANEL_PAD, panel_y1, theme_get()->panel);
    games_ui_round_fill(ITEMS_X - PANEL_PAD, panel_y0, ITEMS_X + ITEMS_WIDTH + PANEL_PAD, panel_y1, theme_get()->panel);
    if (rise != 0) {
        rdpq_set_scissor(LEFT_X, ROWS_Y, display_get_width(), ROWS_Y + (VISIBLE_ROWS * ROW_HEIGHT));
    }

    static animations_glide_t category_glide, item_glide;
    /* A heading with more pages than fit: the page list scrolls, with a bar of its own. */
    static int first_page = 0;
    int page_count = groups[group].count;
    if (category < first_page) first_page = category;
    if (category >= first_page + VISIBLE_ROWS) first_page = category - VISIBLE_ROWS + 1;
    if (first_page > page_count - VISIBLE_ROWS) first_page = page_count - VISIBLE_ROWS;
    if (first_page < 0) first_page = 0;
    draw_selection(LEFT_X, animations_glide(&category_glide, ROWS_Y + ((category - first_page) * ROW_HEIGHT)) + rise, LEFT_WIDTH, !in_items);   /* Showy: glides */
    int first_icon = 0;     /* the icons are in page order, heading by heading */
    for (int g = 0; g < group; g++) {
        first_icon += groups[g].count;
    }
    for (int i = first_page; i < groups[group].count && i < first_page + VISIBLE_ROWS; i++) {
        int y = ROWS_Y + ((i - first_page) * ROW_HEIGHT) + rise;
        /* Tight round the icon, and no padding at the name's end: "Game Folders" just fits. */
        int name_x = LEFT_X + 4 + PAGE_ICON + 4;
        draw_page_icon(first_icon + i, LEFT_X + 4, y + (ROW_HEIGHT - PAGE_ICON) / 2);
        rdpq_text_printf(&(rdpq_textparms_t) { .width = LEFT_X + LEFT_WIDTH - name_x, .height = ROW_HEIGHT, .valign = VALIGN_CENTER,
            .wrap = WRAP_ELLIPSES, .style_id = STL_DEFAULT }, FNT_DEFAULT, name_x, y, "%s", groups[group].pages[i].label);
    }

    if (page_count > VISIBLE_ROWS) {
        int track = VISIBLE_ROWS * ROW_HEIGHT;
        int thumb = (track * VISIBLE_ROWS) / page_count;
        int thumb_y = ROWS_Y + ((track - thumb) * first_page) / (page_count - VISIBLE_ROWS);
        int bx = LEFT_X + LEFT_WIDTH;
        draw_fill(bx, ROWS_Y, bx + 3, ROWS_Y + track, theme_get()->tab_inactive);
        draw_fill(bx, thumb_y, bx + 3, thumb_y + thumb, theme_get()->accent);
    }

    // A page with more rows than fit gets a bar showing how far down you are.
    if (cat->count > VISIBLE_ROWS) {
        int track = VISIBLE_ROWS * ROW_HEIGHT;
        int thumb = (track * VISIBLE_ROWS) / cat->count;
        int thumb_y = ROWS_Y + ((track - thumb) * first_row) / (cat->count - VISIBLE_ROWS);
        draw_fill(SCROLLBAR_X, ROWS_Y, SCROLLBAR_X + SCROLLBAR_WIDTH, ROWS_Y + track, theme_get()->tab_inactive);
        draw_fill(SCROLLBAR_X, thumb_y, SCROLLBAR_X + SCROLLBAR_WIDTH, thumb_y + thumb, theme_get()->accent);
    }

    // Showy: another category's rows slide in from the way the selection
    // went, kept to the rows' area.
    static int shown_category = -1;
    static uint64_t category_since = 0;
    static int category_dir = 1;
    int page_key = (group * 32) + category + (sub_page ? 16 : 0);     /* pages are numbered heading by heading; a row's page after its own */
    if (page_key != shown_category) {
        if (shown_category >= 0) {
            category_dir = (page_key > shown_category) ? 1 : -1;
            category_since = get_ticks_ms();
        }
        shown_category = page_key;
    }
    float page_t = animations_progress(category_since, PAGE_SLIDE_MS);
    int page_shift = (page_t < 1.0f) ? ((int) ((1.0f - animations_ease_out(page_t)) * PAGE_SLIDE_PX) & ~1) * category_dir : 0;
    if (page_shift != 0) {
        rdpq_set_scissor(ITEMS_X - PANEL_PAD, ROWS_Y, display_get_width(), ROWS_Y + (VISIBLE_ROWS * ROW_HEIGHT));   /* the changed marks slide too */
    }
    if (in_items) {
        draw_selection(ITEMS_X, animations_glide(&item_glide, ROWS_Y + ((item - first_row) * ROW_HEIGHT)) + rise, ITEMS_WIDTH, true);
    }
    for (int i = first_row; i < last_row; i++) {
        int y = ROWS_Y + ((i - first_row) * ROW_HEIGHT) + page_shift + rise;
        draw_item(menu, &cat->items[i], y, in_items && i == item);
    }
    if (page_shift != 0 || rise != 0) {
        rdpq_set_scissor(0, 0, display_get_width(), display_get_height());
    }

    if (in_items) {
        draw_help(menu, &cat->items[item]);
    } else {
        draw_page_help(cat);
    }
    if (cat->items == fairy_items && !assistant_list_active()) {
        /* The fairy as chosen, perched on the help panel's top right corner. */
        assistant_portrait_draw(ITEMS_X + ITEMS_WIDTH + PANEL_PAD - (FAIRY_PREVIEW / 2) - 6, HELP_Y - 4, FAIRY_PREVIEW);
    } else if (!assistant_list_active()) {     /* the list shows the fairy itself */
        assistant_portrait_free();
    }

    bool any_changed = false;
    for (int i = 0; i < cat->count; i++) {
        any_changed |= is_changed(menu, &cat->items[i]);
    }
    if (in_items) {
        const item_t *it = &cat->items[item];
        draw_hints((it->type == ITEM_ACTION) ? "Select" : (it->type == ITEM_INFO) ? NULL : "Change", it->type == ITEM_SLIDER, any_changed);
    } else {
        draw_hints("Open", false, any_changed);
    }

    pick_draw();
    assistant_list_draw();

    if (confirm_delete >= 0) {
        ui_components_messagebox_draw("Delete this profile?\n\n%s\n\n^%02XA: Delete^00    ^%02XB: Keep^00\nIts saves stay on the SD card.",
                                      profiles_name(confirm_delete), STL_RED, STL_GREEN);
    }

    letter_wheel_draw();    // naming a profile

    if (confirm_reset) {
        ui_components_messagebox_draw(
            "Reset settings?\n\n"
            "A: Yes, B: Back"
        );
    }

    if (notice) {
        ui_components_messagebox_draw("%s\n\nPress any button.", notice);
    }

    settings_backup_restore_draw();     /* Restore Backup...'s list, or a note */

    animations_draw_late(menu->mode);  // Showy: a pop-up just closed shrinks away
    debug_stats_overlay_draw(); // Performance Overlay, if it is on

    rdpq_detach_show();
}

void view_settings_menu_init (menu_t *menu) {
    (void) menu;
    confirm_reset = false;
    confirm_delete = -1;
    notice = NULL;
    picking = NULL;
    assistant_list_close();
    theme_browse_close(false);  /* in case Settings was left with a theme shown from the list */
    bool back_from_tool = tool_open;
    tool_open = false;
    rows_rise_pending = !back_from_tool;   /* Showy: the rows rise into place (draw()) */
    card_themes_rescan();   /* theme folders added on the PC since */

    // Start from the top, unless the player wants to come back to where they were
    // (or comes back from a screen opened here).
    if (!features_enabled(FEATURE_REMEMBER_SETTINGS) && !back_from_tool) {
        group = 0;
        category = 0;
        sub_page = NULL;
        item = 0;
        in_items = false;
        first_row = 0;
    }
    if (!back_from_tool && (search_view || from_search)) {
        search_leave();     /* a search is left with the screen */
        if (!features_enabled(FEATURE_REMEMBER_SETTINGS)) {
            group = category = item = first_row = 0;
            in_items = false;
            sub_page = NULL;
        }
    }
}

void view_settings_menu_display (menu_t *menu, surface_t *display) {
    process(menu);
    if (menu->next_mode != MENU_MODE_SETTINGS_EDITOR) {
        assistant_portrait_free();  // the My Assistants page's fairy
        art_report_cancel();    // leaving before the report is done
    }
    art_report_step(menu);      // one game a frame while a report is under way

    if (settings_backup_restore_active()) {
        /* Restore Backup... is open: after a restore nothing in memory may be written over the files put back. */
    } else if (menu->next_mode != MENU_MODE_SETTINGS_EDITOR || (unsaved && !assistant_list_active() && (get_ticks_ms() - changed_at) >= IDLE_SAVE_MS)) {
        save_changes(menu);
    }

    draw(menu, display);
    if (menu->next_mode != MENU_MODE_SETTINGS_EDITOR) {
        settings_help_forget(); // the rows' help texts, read when Settings opened
    }
    avatar_pick_poll();         // a manual's pages, for a profile picture from one
}
