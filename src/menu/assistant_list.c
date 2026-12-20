#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>

#include "animations.h"
#include "assistant.h"
#include "assistant_list.h"
#include "assistant_saved.h"
#include "card_themes.h"
#include "fonts.h"
#include "letter_wheel.h"
#include "menu_options.h"
#include "profiles.h"
#include "safe_file.h"
#include "safe_mode.h"
#include "sound.h"
#include "ui_components.h"
#include "ui_components/constants.h"

#define FILE_NAME       "assistants.txt"    /* per player: profiles_file() */
#define FILE_TMP_NAME   "assistants.tmp"

#define LIST_WIDTH      (472)
#define ROW_HEIGHT      (26)
#define ROWS_TOP        (34)        /* the rows, under the title */
#define SQUARE          (14)        /* the colour square before each name */
#define THEME_ROWS      (9)         /* themes shown at once */
#define FAIRY_SIZE_PX   (64)
#define FAIRY_WIDTH     (104)       /* the fairy's part of the list, at its right */

static assistant_saves_t saves;
static int loaded_for = -1;         /* profiles_generation() */
static bool open_now = false;
static bool asking = false;         /* "Delete this assistant?" */
static bool choosing = false;       /* a new one: which fairy? */
static assistant_saved_t draft;     /* the new one, until it has a name */
static int fairies[ASSISTANT_SKIN_COUNT];   /* the ones to choose from */
static int fairy_count = 0;
static bool theming = false;        /* the list of themes is open */
static bool themes_changed = false;
static int theme_rows[THEME_CHOICE_COUNT];  /* the themes there are, as Settings choices */
static int theme_row_count = 0;
static int theme_first = 0;
static int polled_choice = -1;      /* the theme last looked at by the poll; -1: look again */
static int row = 0;
static int shown = -1;              /* the assistant whose look is on the fairy now */
#define SHOWN_DRAFT     (100)       /* `shown` from here: a new one, as this fairy */

static const option_t look_options[SAVED_LOOKS] = {
    [SAVED_MOOD] = OPTION_ASSISTANT_MOOD,
    [SAVED_COLOR] = OPTION_ASSISTANT_COLOR,
    [SAVED_ARRIVAL] = OPTION_ASSISTANT_ARRIVAL,
    [SAVED_IDLE] = OPTION_ASSISTANT_IDLE,
    [SAVED_GLOW] = OPTION_ASSISTANT_GLOW,
};

/* ---------- the file ---------- */

static void start_with (void);

static void load (void) {
    if (loaded_for == profiles_generation()) {
        return;
    }
    loaded_for = profiles_generation();
    polled_choice = -1;
    assistant_saved_clear(&saves);
    FILE *f = fopen(profiles_file(FILE_NAME), "r");
    if (!f) {
        f = fopen(profiles_file(FILE_TMP_NAME), "r");   /* a save that was cut off */
    }
    if (!f) {
        return;
    }
    char line[96];
    while (fgets(line, sizeof(line), f)) {
        assistant_saved_read_line(&saves, line);
    }
    fclose(f);
    start_with();
}

static void save (void) {
    char path[256], tmp[256];
    snprintf(path, sizeof(path), "%s", profiles_file(FILE_NAME));
    snprintf(tmp, sizeof(tmp), "%s", profiles_file(FILE_TMP_NAME));
    FILE *f = fopen(tmp, "w");
    if (!f) {
        debugf("assistants: could not write %s\n", tmp);
        return;
    }
    fprintf(f, "%s\nnow %d\n", ASSISTANT_SAVED_HEADER, saves.now);
    for (int i = 0; i < saves.count; i++) {
        char line[96];
        assistant_saved_line(&saves.list[i], line, sizeof(line));
        fputs(line, f);
    }
    fprintf(f, "usual %d\n", saves.usual);
    for (int i = 0; i < saves.theme_count; i++) {
        char line[96];
        assistant_saved_theme_line(&saves.themes[i], line, sizeof(line));
        fputs(line, f);
    }
    if (fclose(f) != 0 || !safe_file_replace(tmp, path)) {
        debugf("assistants: could not replace %s\n", path);
    }
}

/* ---------- the fairy in use, and the saved ones ---------- */

/* The assistant in use as it is set now. */
static assistant_saved_t as_set (void) {
    assistant_saved_t one;
    memset(&one, 0, sizeof(one));
    int skin = options_get(OPTION_ASSISTANT_SKIN);
    snprintf(one.who, sizeof(one.who), "%s", assistant_skin_key(skin));
    snprintf(one.name, sizeof(one.name), "%s", assistant_given_name(skin));
    for (int i = 0; i < SAVED_LOOKS; i++) {
        one.look[i] = options_get(look_options[i]);
    }
    return one;
}

/* What was changed on the Settings pages goes to the one in use; true if anything was. Its name is kept here
   as it is given (assistant_list_rename()). */
static bool keep_changes (void) {
    load();
    assistant_saved_t one = as_set();
    if (saves.count == 0) {
        saves.now = saves.usual = assistant_saved_add(&saves, &one);    /* the first time: the player's own, as it is */
        options_change(OPTION_ASSISTANT_NOW, saves.now + 1);
        return true;
    }
    assistant_saved_t *kept = &saves.list[saves.now];
    memcpy(one.name, kept->name, sizeof(one.name));
    if (assistant_skin_of_key(kept->who) < 0) {
        memcpy(one.who, kept->who, sizeof(one.who));    /* a fairy this menu file lacks, shown as Vee: still that one */
    }
    if (assistant_saved_same(&one, kept)) {
        return false;
    }
    *kept = one;
    return true;
}

/* Show a look (in memory only); `id` tells it from the one shown before. */
static void wear_look (const assistant_saved_t *one, int id) {
    if (id == shown) {
        return;
    }
    shown = id;
    int skin = assistant_skin_of_key(one->who);
    options_change(OPTION_ASSISTANT_SKIN, (skin < 0) ? 0 : skin);   /* a fairy no longer in the menu file: Vee */
    for (int i = 0; i < SAVED_LOOKS; i++) {
        options_change(look_options[i], one->look[i]);
    }
}

static void wear (int at) {
    wear_look(&saves.list[at], at);
}

/* One comes into use: its look, its name, and the note of whose look the options hold (saved with them, in
   one file, so they can't disagree). In memory only. */
static void bring_on (int at) {
    shown = -1;
    wear(at);
    saves.now = at;
    options_change(OPTION_ASSISTANT_NOW, at + 1);
    assistant_name_use(saves.list[at].name);
    debugf("assistants: %d of %d in use, %s\n", at + 1, saves.count, assistant_name());
}

/* The file was read: is the look in the options that of one of them? */
static void start_with (void) {
    bool older = (saves.usual < 0);     /* a file from before themes had theirs */
    assistant_saved_settle(&saves);
    if (saves.count == 0) {
        return;
    }
    int at = options_get(OPTION_ASSISTANT_NOW) - 1;
    if (at >= 0 && at < saves.count) {
        saves.now = at;                 /* it is, with any later changes */
        assistant_name_use(saves.list[at].name);
    } else if (older) {
        saves.list[saves.now] = as_set();
        options_change(OPTION_ASSISTANT_NOW, saves.now + 1);
    } else {
        bring_on(saves.now);            /* not known (the options file was lost): as the list has it */
    }
}

/* A theme as the file knows it: a built-in by number, a card theme by its folder. */
static bool theme_id (int choice, char *kind, int *value) {
    *kind = (choice < THEME_CHOICE_CARD) ? 'b' : 'c';
    *value = (choice < THEME_CHOICE_CARD) ? choice : card_themes_key_of(choice);
    return *kind == 'b' || *value != 0;
}

/* The assistant of a theme's own, or -1. */
static int theme_who (int choice) {
    char kind;
    int value;
    return theme_id(choice, &kind, &value) ? assistant_saved_theme(&saves, kind, value) : -1;
}

/* The one the theme in use asks for. */
static int wanted (void) {
    int who = theme_who(card_themes_in_use_choice());
    return (who >= 0) ? who : saves.usual;
}

/* Everything to the card: the list first, then the options with the look in use. */
static void write_all (void) {
    save();
    options_flush();
}

/* The player picked one: it is the usual one from now on, or the theme in use's if that has its own. */
static void use (int at) {
    int choice = card_themes_in_use_choice();
    char kind;
    int value;
    if (theme_who(choice) >= 0 && theme_id(choice, &kind, &value)) {
        assistant_saved_set_theme(&saves, kind, value, at);
    } else {
        saves.usual = at;
    }
    bring_on(at);
    write_all();
}

void assistant_list_poll (void) {
    load();
    if (open_now || saves.count == 0 || safe_mode_active()) {
        return;
    }
    int choice = card_themes_in_use_choice();
    if (choice == polled_choice) {
        return;
    }
    polled_choice = choice;
    int at = wanted();
    if (at != saves.now) {
        if (keep_changes()) {
            save();
        }
        bring_on(at);       /* written with the next change to the settings: a start works it out again */
    }
}

void assistant_list_keep (void) {
    load();
    if (!open_now && saves.count > 0 && keep_changes()) {
        save();
    }
}

void assistant_list_rename (const char *name) {
    load();
    assistant_rename(name);
    if (saves.count > 0) {
        assistant_saved_t *one = &saves.list[saves.now];
        snprintf(one->name, sizeof(one->name), "%.*s", ASSISTANT_NAME_MAX, name ? name : "");
        save();
    }
}

static void named (menu_t *menu, const char *name) {
    (void) menu;
    if (!name || !name[0]) {
        return;
    }
    const char *usual = assistant_usual_name(assistant_skin_of_key(draft.who));
    snprintf(draft.name, sizeof(draft.name), "%.*s", ASSISTANT_NAME_MAX, strcasecmp(name, usual) ? name : "");
    int at = assistant_saved_add(&saves, &draft);
    if (at >= 0) {
        use(at);
        sound_play_effect(SFX_SETTING);
    }
}

/* The new one as fairy `skin`: a copy of the one in use, but another fairy comes in its own colour. */
static void draft_as (int skin) {
    draft = saves.list[saves.now];
    if (strcmp(draft.who, assistant_skin_key(skin)) != 0) {
        snprintf(draft.who, sizeof(draft.who), "%s", assistant_skin_key(skin));
        draft.look[SAVED_COLOR] = 0;
    }
}

/* Its name is asked; all but Vee start with their usual one (a skin's own lines go with that name). */
static void name_draft (void) {
    int skin = assistant_skin_of_key(draft.who);
    assistant_list_close();
    letter_wheel_short_name_begin("New assistant's name", (skin > 0) ? assistant_usual_name(skin) : NULL, ASSISTANT_NAME_MAX, named);
}

/* ---------- the list ---------- */

void assistant_list_open (void) {
    keep_changes();
    row = shown = saves.now;
    asking = choosing = theming = false;
    open_now = true;
}

void assistant_list_open_themes (void) {
    keep_changes();
    int now = card_themes_in_use_choice();
    theme_row_count = row = theme_first = 0;
    for (int c = 0; c < THEME_CHOICE_COUNT; c++) {
        if (card_themes_choice_name(c)[0]) {
            row = (c == now) ? theme_row_count : row;       /* it opens on the theme in use */
            theme_rows[theme_row_count++] = c;
        }
    }
    shown = saves.now;
    asking = choosing = themes_changed = false;
    theming = open_now = (theme_row_count > 0);
}

const char *assistant_list_themes_info (void) {
    static char info[24];
    load();
    if (saves.theme_count == 0) {
        return "None";
    }
    snprintf(info, sizeof(info), (saves.theme_count == 1) ? "1 theme" : "%d themes", saves.theme_count);
    return info;
}

bool assistant_list_active (void) {
    return open_now;
}

void assistant_list_close (void) {
    if (open_now) {
        wear(saves.now);
        open_now = asking = choosing = theming = false;
        polled_choice = -1;     /* the theme in use may have another now */
    }
}

/* The assistants, then "New Assistant..." while there is room; or the fairies to choose from. */
static int rows (void) {
    if (choosing) {
        return fairy_count;
    }
    return saves.count + (saves.count < ASSISTANT_SAVED_MAX ? 1 : 0);
}

/* Left, right and A step through the usual one and each of the saved ones. */
static void themes_process (menu_t *menu) {
    int step = menu->actions.go_fast ? THEME_ROWS : 1;
    int choice = theme_rows[row];
    if (menu->actions.go_up && row > 0) {
        row = (row - step < 0) ? 0 : row - step;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down && row < theme_row_count - 1) {
        row = (row + step >= theme_row_count) ? theme_row_count - 1 : row + step;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter || menu->actions.go_right || menu->actions.go_left) {
        int who = theme_who(choice) + (menu->actions.go_left ? -1 : 1);
        who = (who < -1) ? saves.count - 1 : (who >= saves.count) ? -1 : who;
        char kind;
        int value;
        if (theme_id(choice, &kind, &value) && assistant_saved_set_theme(&saves, kind, value, who)) {
            themes_changed = true;
            sound_play_effect(SFX_SETTING);
        } else {
            sound_play_effect(SFX_ERROR);
        }
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        theming = open_now = false;
        polled_choice = -1;
        bring_on(wanted());
        if (themes_changed) {
            write_all();
        }
        return;
    }
    if (row < theme_first) {
        theme_first = row;
    } else if (row >= theme_first + THEME_ROWS) {
        theme_first = row - THEME_ROWS + 1;
    }
    int who = theme_who(theme_rows[row]);
    wear((who >= 0) ? who : saves.usual);       /* the fairy shows the one this theme gets */
}

bool assistant_list_process (menu_t *menu) {
    if (!open_now) {
        return false;
    }
    if (theming) {
        themes_process(menu);
        return true;
    }
    if (asking) {
        if (menu->actions.enter) {
            assistant_saved_remove(&saves, row);
            bring_on(wanted());
            write_all();
            row = saves.now;
            asking = false;
            sound_play_effect(SFX_SETTING);
        } else if (menu->actions.back) {
            asking = false;
            sound_play_effect(SFX_EXIT);
        }
        return true;
    }
    if (menu->actions.go_up && row > 0) {
        row--;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.go_down && row < rows() - 1) {
        row++;
        sound_play_effect(SFX_CURSOR);
    } else if (menu->actions.enter) {
        if (choosing) {
            name_draft();
            sound_play_effect(SFX_ENTER);
        } else if (row == saves.count) {
            sound_play_effect(SFX_ENTER);
            choosing = true;        /* which fairy? the cursor starts on the one in use */
            fairy_count = assistant_fairies(fairies);
            int in_use = assistant_skin_of_key(saves.list[saves.now].who);
            row = 0;
            for (int i = 0; i < fairy_count; i++) {
                row = (fairies[i] == in_use) ? i : row;
            }
            draft_as(fairies[row]);
            wear_look(&draft, SHOWN_DRAFT + row);
        } else {
            if (row != saves.now || row != wanted()) {
                use(row);
            }
            open_now = false;
            polled_choice = -1;
            sound_play_effect(SFX_SETTING);
        }
        return true;
    } else if (menu->actions.lz_context && !choosing && row < saves.count) {
        if (saves.count > 1) {
            asking = true;
            sound_play_effect(SFX_ENTER);
        } else {
            sound_play_effect(SFX_ERROR);   /* the only one stays */
        }
    } else if (menu->actions.back) {
        sound_play_effect(SFX_EXIT);
        if (!choosing) {
            assistant_list_close();
            return true;
        }
        choosing = false;           /* back to the list, on New Assistant... */
        row = saves.count;
    }
    if (choosing) {
        draft_as(fairies[row]);
        wear_look(&draft, SHOWN_DRAFT + row);
        return true;
    }
    wear(row < saves.count ? row : saves.now);      /* the fairy shows the one under the cursor */
    return true;
}

static void text (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) { .width = width, .height = ROW_HEIGHT, .align = align, .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES, .style_id = style }, FNT_DEFAULT, x, y, "%s", string);
}

/* What it is called: the player's name for it, or its usual one. */
static const char *name_of (const assistant_saved_t *one) {
    int skin = assistant_skin_of_key(one->who);
    return one->name[0] ? one->name : assistant_usual_name((skin < 0) ? 0 : skin);
}

static void themes_draw (void) {
    int lines = (theme_row_count < THEME_ROWS) ? theme_row_count : THEME_ROWS;
    int height = ROWS_TOP + (lines * ROW_HEIGHT) + 8 + ROW_HEIGHT;
    ui_components_dialog_draw(LIST_WIDTH, height);
    int x0 = DISPLAY_CENTER_X - (LIST_WIDTH / 2), x1 = x0 + LIST_WIDTH;
    int y0 = DISPLAY_CENTER_Y - (height / 2);
    int rows_x1 = x1 - FAIRY_WIDTH;
    text(x0, y0 + 6, LIST_WIDTH, ALIGN_CENTER, STL_GRAY, "Theme Assistants");

    int bar_y = y0 + ROWS_TOP + ((row - theme_first) * ROW_HEIGHT);
    ui_components_box_draw(x0 + 8, bar_y, rows_x1, bar_y + ROW_HEIGHT, CONTEXT_MENU_HIGHLIGHT_COLOR);
    for (int i = 0; i < lines; i++) {
        int choice = theme_rows[theme_first + i], who = theme_who(choice);
        int y = y0 + ROWS_TOP + (i * ROW_HEIGHT);
        text(x0 + 18, y, 158, ALIGN_LEFT, STL_DEFAULT, card_themes_choice_name(choice));
        char has[40];
        snprintf(has, sizeof(has), (theme_first + i == row) ? "◀ %s ▶" : "%s", (who >= 0) ? name_of(&saves.list[who]) : "Usual");
        text(x0 + 176, y, rows_x1 - (x0 + 176) - 2, ALIGN_RIGHT, (who >= 0) ? STL_GREEN : STL_GRAY, has);
    }
    int arrow_x = rows_x1 + 4;
    if (theme_first > 0) {
        text(arrow_x, y0 + ROWS_TOP, 20, ALIGN_LEFT, STL_GRAY, "▲");
    }
    if (theme_first + lines < theme_row_count) {
        text(arrow_x, y0 + ROWS_TOP + ((lines - 1) * ROW_HEIGHT), 20, ALIGN_LEFT, STL_GRAY, "▼");
    }
    text(x0, y0 + height - ROW_HEIGHT - 4, LIST_WIDTH, ALIGN_CENTER, STL_GRAY,
         (saves.count < 2) ? "Swap Assistant can add more   Ⓑ Back" : "◀▶ Change   Ⓑ Done");
    assistant_portrait_draw(x1 - (FAIRY_WIDTH / 2), y0 + ROWS_TOP + (lines * ROW_HEIGHT / 2), FAIRY_SIZE_PX);
    animations_dialog_end();
}

void assistant_list_draw (void) {
    if (!open_now) {
        return;
    }
    if (theming) {
        themes_draw();
        return;
    }
    if (asking) {
        ui_components_messagebox_draw("Delete this assistant?\n\n%s\n\n^%02XA: Delete^00    ^%02XB: Keep^00",
                                      name_of(&saves.list[row]), STL_RED, STL_GREEN);
        return;
    }
    int count = rows();
    int lines = (count < 4) ? 4 : count;        /* room for the fairy beside a short list */
    int height = ROWS_TOP + (lines * ROW_HEIGHT) + 8 + ROW_HEIGHT;
    ui_components_dialog_draw(LIST_WIDTH, height);
    int x0 = DISPLAY_CENTER_X - (LIST_WIDTH / 2), x1 = x0 + LIST_WIDTH;
    int y0 = DISPLAY_CENTER_Y - (height / 2);
    int rows_x1 = x1 - FAIRY_WIDTH;
    char title[80];
    int theme = card_themes_in_use_choice();
    if (theme_who(theme) >= 0) {        /* a pick here is for this theme */
        snprintf(title, sizeof(title), "Assistant for %s", card_themes_choice_name(theme));
    } else {
        snprintf(title, sizeof(title), "My Assistants");
    }
    text(x0, y0 + 6, LIST_WIDTH, ALIGN_CENTER, STL_GRAY, choosing ? "Which fairy?" : title);

    int bar_y = y0 + ROWS_TOP + (row * ROW_HEIGHT);
    ui_components_box_draw(x0 + 8, bar_y, rows_x1, bar_y + ROW_HEIGHT, CONTEXT_MENU_HIGHLIGHT_COLOR);
    for (int i = 0; choosing && i < count; i++) {
        int y = y0 + ROWS_TOP + (i * ROW_HEIGHT);
        int sy = y + ((ROW_HEIGHT - SQUARE) / 2);
        ui_components_box_draw(x0 + 18, sy, x0 + 18 + SQUARE, sy + SQUARE, assistant_look_color(fairies[i], 0));
        text(x0 + 42, y, 300, ALIGN_LEFT, STL_DEFAULT, assistant_usual_name(fairies[i]));
    }
    for (int i = 0; !choosing && i < saves.count; i++) {
        const assistant_saved_t *one = &saves.list[i];
        int skin = assistant_skin_of_key(one->who);
        int y = y0 + ROWS_TOP + (i * ROW_HEIGHT);
        int sy = y + ((ROW_HEIGHT - SQUARE) / 2);
        ui_components_box_draw(x0 + 18, sy, x0 + 18 + SQUARE, sy + SQUARE,
                               assistant_look_color((skin < 0) ? 0 : skin, one->look[SAVED_COLOR]));
        text(x0 + 42, y, 156, ALIGN_LEFT, (i == saves.now) ? STL_GREEN : STL_DEFAULT, name_of(one));
        char about[48];
        snprintf(about, sizeof(about), "%s, %s", assistant_usual_name((skin < 0) ? 0 : skin), assistant_mood_name(one->look[SAVED_MOOD]));
        text(x0 + 200, y, rows_x1 - (x0 + 200) - 2, ALIGN_LEFT, STL_GRAY, about);
    }
    if (!choosing && count > saves.count) {
        text(x0 + 42, y0 + ROWS_TOP + (saves.count * ROW_HEIGHT), 300, ALIGN_LEFT, STL_DEFAULT, "New Assistant...");
    }
    text(x0, y0 + height - ROW_HEIGHT - 4, LIST_WIDTH, ALIGN_CENTER, STL_GRAY,
         choosing ? "Ⓐ Choose   Ⓑ Back" : (row < saves.count) ? "Ⓐ Use   Ⓩ Delete   Ⓑ Back" : "Ⓐ Name a new one   Ⓑ Back");
    assistant_portrait_draw(x1 - (FAIRY_WIDTH / 2), y0 + ROWS_TOP + (lines * ROW_HEIGHT / 2), FAIRY_SIZE_PX);
    animations_dialog_end();
}
