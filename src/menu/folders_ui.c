/**
 * @file folders_ui.c
 * @brief The Folders tab: the file list, plain or with a panel beside it.
 */

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>

#include "animations.h"
#include "baked_art.h"
#include "folder_peek.h"
#include "folders_ui.h"
#include "tabs.h"
#include "fonts.h"
#include "game_index.h"
#include "games_folders.h"
#include "games_ui.h"
#include "menu_options.h"
#include "play_stats.h"
#include "retro.h"
#include "safe_mode.h"
#include "theme.h"
#include "title_font.h"
#include "ui_components/constants.h"
#include "utils/fs.h"

#define LIST_X0         (VISIBLE_AREA_X0 + 16)
#define LIST_X1         (VISIBLE_AREA_X1 - 16)
#define PATH_Y          (GAMES_UI_LIST_TOP)
#define ROW_HEIGHT      (20)
#define ROWS_Y          (PATH_Y + ROW_HEIGHT + 2)
#define ROWS            (15)
#define SIZE_WIDTH      (84)    /* room for "1023 MB" or "Folder" */
#define BAR_WIDTH       (4)
#define TEXT_INSET      (6)
#define TAB_SLIDE_PX    (200)   /* how far the list travels when the tab is switched to; the covers' distance */

/* With the panel: a narrower list of taller rows, each with an icon. */
#define SPLIT_ROWS      (11)
#define SPLIT_ROW       (26)
#define SPLIT_LIST_X1   (372)
#define ICON_X          (8)
#define NAME_X          (38)

#define PANEL_X0        (384)
#define PANEL_X1        (LIST_X1)
#define PANEL_Y0        (66)
#define PANEL_Y1        (376)       /* above the button hints */
#define PANEL_INSET     (12)
#define PANEL_W         (PANEL_X1 - PANEL_X0 - (2 * PANEL_INSET))
#define TILE_GAP        (8)         /* a folder's covers, two across and three down */
#define TILE_W          ((PANEL_W - TILE_GAP) / 2)
#define TILE_H          (62)
#define TILES_Y         (PANEL_Y0 + 66)
#define COVER_H         (150)       /* a game's own cover, at the top of the panel */

const char *folders_ui_layout_name (int value) {
    return (value == FOLDERS_LAYOUT_PREVIEW) ? "List + Preview" : (value == FOLDERS_LAYOUT_PLAIN) ? "Plain List" : "";
}

static bool split_on (void) {
    return options_get(OPTION_FOLDERS_LAYOUT) == FOLDERS_LAYOUT_PREVIEW && !safe_mode_active();
}

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    rdpq_mode_push();
        rdpq_set_mode_fill(color);
        rdpq_fill_rectangle(x0, y0, x1, y1);
    rdpq_mode_pop();
}

static void text (int x, int y, int width, rdpq_align_t align, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width,
        .height = ROW_HEIGHT,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
}

static const char *size_text (const entry_t *entry) {
    static char buffer[16];

    if (entry->type == ENTRY_TYPE_DIR) {
        return "Folder";
    }
    if (entry->size < 0) {
        return "";
    }
    if (entry->size < 1024) {
        snprintf(buffer, sizeof(buffer), "%d B", (int) entry->size);
    } else if (entry->size < (1024 * 1024)) {
        snprintf(buffer, sizeof(buffer), "%d KB", (int) (entry->size / 1024));
    } else {
        snprintf(buffer, sizeof(buffer), "%d MB", (int) (entry->size / (1024 * 1024)));
    }
    return buffer;
}

/* Laying text out is the costly part of drawing it, and this screen has up
   to 31 pieces of it. So each row's name and size are laid out once and
   kept for as long as that file stays on screen; moving the selection or
   scrolling one step lays out one new row at most. */
typedef struct {
    uint32_t key;               /* which file this is; 0 = free */
    bool used;                  /* drawn this frame */
    rdpq_paragraph_t *name;
    rdpq_paragraph_t *size;
} row_text_t;

static row_text_t rows_kept[ROWS];
static rdpq_paragraph_t *path_kept = NULL;
static uint32_t path_key = 0;

static uint32_t text_hash (uint32_t hash, const char *string) {
    while (*string) {
        hash = (hash ^ (uint8_t) *string++) * 16777619u;
    }
    return hash;
}

static rdpq_paragraph_t *layout (int width, rdpq_align_t align, menu_font_style_t style, const char *string) {
    int nbytes = strlen(string);
    return rdpq_paragraph_build(&(rdpq_textparms_t) {
        .width = width,
        .height = ROW_HEIGHT,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, string, &nbytes);
}

static void row_free (row_text_t *row) {
    if (row->name) rdpq_paragraph_free(row->name);
    if (row->size) rdpq_paragraph_free(row->size);
    memset(row, 0, sizeof(*row));
}

static void panel_forget (void);

void folders_ui_forget (void) {
    for (int i = 0; i < ROWS; i++) {
        row_free(&rows_kept[i]);
    }
    if (path_kept) {
        rdpq_paragraph_free(path_kept);
        path_kept = NULL;
    }
    path_key = 0;
    panel_forget();
}

static uint32_t row_key (const entry_t *entry) {
    uint32_t key = text_hash(2166136261u ^ (uint32_t) entry->type ^ ((uint32_t) entry->size * 31u), entry->name);
    return key ? key : 1;
}

/* The kept text for a file, laid out now if it is new on screen. Rows
   still on screen were marked `used` beforehand, so only the place of a
   file that has scrolled away is taken. */
static row_text_t *row_text (const entry_t *entry, int name_width, bool with_size) {
    uint32_t key = row_key(entry);
    row_text_t *spare = NULL;
    for (int i = 0; i < ROWS; i++) {
        if (rows_kept[i].key == key) {
            return &rows_kept[i];
        }
        if (!rows_kept[i].used && (!spare || rows_kept[i].key == 0)) {
            spare = &rows_kept[i];
        }
    }
    if (!spare) {
        return NULL;
    }
    row_free(spare);
    bool folder = (entry->type == ENTRY_TYPE_DIR);
    spare->key = key;
    spare->used = true;
    spare->name = layout(name_width, ALIGN_LEFT, folder ? STL_YELLOW : STL_DEFAULT, entry->name);
    if (with_size) spare->size = layout(SIZE_WIDTH - TEXT_INSET, ALIGN_RIGHT, STL_GRAY, size_text(entry));
    return spare;
}

/* ---------- the list with a panel beside it ---------- */

typedef enum { ICON_FOLDER, ICON_GAME, ICON_FILE } icon_t;

static bool is_game (const entry_t *entry) {
    return entry->type == ENTRY_TYPE_ROM || entry->type == ENTRY_TYPE_DISK || entry->type == ENTRY_TYPE_EMULATOR;
}

static icon_t icon_of (const entry_t *entry) {
    return (entry->type == ENTRY_TYPE_DIR) ? ICON_FOLDER : is_game(entry) ? ICON_GAME : ICON_FILE;
}

/* The icons are plain boxes on even lines, so 240p shows them whole: first
   the shapes, then (`holes`) what is cut out of them. 22 x 18, times `k`. */
static void icon_boxes (icon_t icon, int x, int y, int k, bool holes) {
    #define BOX(x0, y0, x1, y1) rdpq_fill_rectangle(x + (x0) * k, y + (y0) * k, x + (x1) * k, y + (y1) * k)
    switch (icon) {
        case ICON_FOLDER:
            if (!holes) {
                BOX(0, 2, 10, 4);
                BOX(0, 4, 22, 18);
            }
            break;
        case ICON_GAME:         /* a cartridge */
            if (!holes) {
                BOX(4, 0, 18, 2);
                BOX(2, 2, 20, 18);
            } else {
                BOX(6, 4, 16, 12);
            }
            break;
        case ICON_FILE:         /* a page with writing on it */
            if (!holes) {
                BOX(4, 0, 18, 18);
            } else {
                BOX(6, 4, 16, 6);
                BOX(6, 8, 16, 10);
                BOX(6, 12, 12, 14);
            }
            break;
    }
    #undef BOX
}

/* The panel's words, laid out once per file (and again when a folder has been counted). */
#define PANEL_TEXTS     (4)
static struct {
    uint32_t key;
    rdpq_paragraph_t *text[PANEL_TEXTS];
    int y[PANEL_TEXTS];
} panel;

static void panel_forget (void) {
    for (int i = 0; i < PANEL_TEXTS; i++) {
        if (panel.text[i]) {
            rdpq_paragraph_free(panel.text[i]);
        }
    }
    memset(&panel, 0, sizeof(panel));
}

static void panel_text (int i, int y, int height, rdpq_textwrap_t wrap, uint8_t font, menu_font_style_t style, const char *string) {
    if (!string[0]) {
        return;     /* an empty text can't be laid out */
    }
    int nbytes = strlen(string);
    panel.y[i] = y;
    panel.text[i] = rdpq_paragraph_build(&(rdpq_textparms_t) {
        .width = PANEL_W, .height = height, .valign = VALIGN_TOP, .wrap = wrap, .style_id = style,
    }, font, string, &nbytes);
}

static int count_text (char *out, size_t room, int used, int count, const char *one, const char *many) {
    if (count <= 0 || used >= (int) room) {
        return used;
    }
    return used + snprintf(out + used, room - used, "%s%d %s", used ? " \xC2\xB7 " : "", count, (count == 1) ? one : many);
}

/* What the menu uses a folder for, "" for nothing. */
static const char *folder_use (menu_t *menu, const char *path) {
    if (games_folders_is_hacks(path)) {
        return "Hacks folder";
    }
    if (games_folders_is_homebrew(path)) {
        return "Homebrew folder";
    }
    const char *top = strip_fs_prefix((char *) path);
    if (menu->settings.default_directory && strcasecmp(top, menu->settings.default_directory) == 0) {
        return "Start folder";
    }
    if (games_folders_has(path)) {
        return "On the Games tab";
    }
    const char *tabs[TABS_PLACES];
    int count = tabs_folders(tabs);
    for (int i = 0; i < count; i++) {
        if (strcasecmp(tabs[i], top) == 0) {
            return "Has its own tab";
        }
    }
    return "";
}

static const char *kind_text (const entry_t *entry) {
    switch (entry->type) {
        case ENTRY_TYPE_ROM: return "N64 game";
        case ENTRY_TYPE_DISK: return "64DD disk";
        case ENTRY_TYPE_EMULATOR: return retro_kind(retro_system(entry->name));
        case ENTRY_TYPE_ROM_PATCH: return "Patch";
        case ENTRY_TYPE_ROM_CHEAT: return "Cheats";
        case ENTRY_TYPE_SAVE: return "Save";
        case ENTRY_TYPE_IMAGE: return "Picture";
        case ENTRY_TYPE_TEXT: return "Text";
        case ENTRY_TYPE_MUSIC: return "Music";
        case ENTRY_TYPE_ARCHIVE: return "Zip";
        case ENTRY_TYPE_ARCHIVED: return "In this zip";
        default: return "File";
    }
}

static void panel_layout (menu_t *menu, const entry_t *entry, const folder_peek_t *peek, const char *use) {
    char line[96] = "";
    int top = PANEL_Y0 + 8;
    path_t *path = menu->browser.archive ? NULL : path_clone_push(menu->browser.directory, entry->name);

    if (entry->type == ENTRY_TYPE_DIR) {
        panel_text(0, top, 34, WRAP_ELLIPSES, title_font_pick(entry->name, PANEL_W), STL_DEFAULT, entry->name);
        if (peek && peek->counted) {
            int used = count_text(line, sizeof(line), 0, peek->games, "game", "games");
            used = count_text(line, sizeof(line), used, peek->folders, "folder", "folders");
            if (peek->games == 0) {
                used = count_text(line, sizeof(line), used, peek->files, "file", "files");
            }
            panel_text(1, top + 34, 20, WRAP_ELLIPSES, FNT_DEFAULT, STL_GRAY, used ? line : "Empty");
        }
        panel_text(2, PANEL_Y1 - 30, 20, WRAP_ELLIPSES, FNT_DEFAULT, STL_YELLOW, use);
    } else {
        /* The whole name, however long: the list cuts it short. */
        int y = top + COVER_H + 8;
        int run = 0, longest = 0;
        for (const char *c = entry->name; *c; c++) {
            run = (*c == ' ') ? 0 : run + 1;
            if (run > longest) longest = run;
        }
        bool broken = longest > PANEL_W / 9;    /* a word wider than the panel: WRAP_WORD would cut it off there */
        panel_text(0, y, 84, broken ? WRAP_CHAR : WRAP_WORD, FNT_DEFAULT, STL_DEFAULT, entry->name);
        y += (panel.text[0] ? (int) panel.text[0]->bbox.y1 : 16) + 8;
        y = (y + 1) & ~1;
        const char *size = size_text(entry);
        snprintf(line, sizeof(line), "%s%s%s", kind_text(entry), size[0] ? " \xC2\xB7 " : "", size);
        panel_text(1, y, 20, WRAP_ELLIPSES, FNT_DEFAULT, STL_GRAY, line);
        if (entry->type == ENTRY_TYPE_ROM && path) {
            const game_index_entry_t *known = game_index_find(path_get(path), entry->size);
            int year = known ? GAME_INDEX_DATE_YEAR(known->date) : 0;
            const char *maker = (known && known->developer) ? known->developer : "";
            line[0] = '\0';
            if (year && maker[0]) {
                snprintf(line, sizeof(line), "%d \xC2\xB7 %s", year, maker);
            } else if (year) {
                snprintf(line, sizeof(line), "%d", year);
            } else {
                snprintf(line, sizeof(line), "%s", maker);
            }
            if (y + 40 <= PANEL_Y1 - 4) {
                panel_text(2, y + 20, 20, WRAP_ELLIPSES, FNT_DEFAULT, STL_GRAY, line);
            }
        }
        if (is_game(entry) && path && y + 60 <= PANEL_Y1 - 4) {
            time_t last = 0;
            int times = play_stats_get(path_get(path), &last);
            if (times > 0) {
                snprintf(line, sizeof(line), (times == 1) ? "Played once" : "Played %d times", times);
                panel_text(3, y + (panel.text[2] ? 40 : 20), 20, WRAP_ELLIPSES, FNT_DEFAULT, STL_GRAY, line);
            }
        }
    }
    if (path) {
        path_free(path);
    }
}

/* A cover in the middle of a box, as large as fits. */
static void cover_in (const component_boxart_t *art, int x, int y, int w, int h) {
    surface_t *image = art->loading ? NULL : art->image;
    if (!image || image->width == 0 || image->height == 0) {
        return;
    }
    float sx = (float) w / image->width, sy = (float) h / image->height;
    float scale = (sx < sy) ? sx : sy;
    int px = x + (int) (w - image->width * scale) / 2, py = (y + (int) (h - image->height * scale) / 2) & ~1;
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        baked_art_tlut(image);
        rdpq_tex_blit(image, px, py, &(rdpq_blitparms_t) { .scale_x = scale, .scale_y = scale });
        rdpq_mode_tlut(TLUT_NONE);
    rdpq_mode_pop();
}

static void big_icon (icon_t icon, int x, int y, color_t color, color_t hole) {
    int k = 4;
    x += (PANEL_W - 22 * k) / 2;
    y += ((COVER_H - 18 * k) / 2) & ~1;
    rdpq_mode_push();
        rdpq_set_mode_fill(color);
        icon_boxes(icon, x, y, k, false);
        rdpq_set_fill_color(hole);
        icon_boxes(icon, x, y, k, true);
    rdpq_mode_pop();
}

static void panel_draw (menu_t *menu, int shift) {
    const theme_t *t = theme_get();
    const entry_t *entry = menu->browser.entry;
    const folder_peek_t *peek = folder_peek_get(menu);
    if (!entry) {
        return;
    }
    color_t back = t->panel;
    back.a = games_ui_box_alpha(OPTION_TITLE_BOX);
    if (back.a) {
        games_ui_round_fill(PANEL_X0 + shift, PANEL_Y0, PANEL_X1 + shift, PANEL_Y1, back);
    }
    bool folder = (entry->type == ENTRY_TYPE_DIR);
    /* Asked every frame: Z on the folder can change it. */
    const char *use = "";
    if (folder && !menu->browser.archive) {
        path_t *path = path_clone_push(menu->browser.directory, entry->name);
        use = folder_use(menu, path_get(path));
        path_free(path);
    }
    uint32_t key = text_hash(row_key(entry) ^ ((folder && peek && peek->counted) ? 0x5A5A5A5Au : 0), use);
    if (key != panel.key) {
        panel_forget();
        panel.key = key;
        panel_layout(menu, entry, peek, use);
    }
    int x = PANEL_X0 + PANEL_INSET + shift;
    if (folder) {
        for (int i = 0; peek && i < peek->covers; i++) {
            cover_in(peek->cover[i], x + (i % 2) * (TILE_W + TILE_GAP), TILES_Y + (i / 2) * (TILE_H + 6), TILE_W, TILE_H);
        }
    } else if (peek && peek->covers > 0 && (peek->cover[0]->loading || peek->cover[0]->image)) {
        cover_in(peek->cover[0], x, PANEL_Y0 + 10, PANEL_W, COVER_H);
    } else if (!is_game(entry) || (peek && peek->settled)) {
        color_t hole = t->panel;
        hole.a = 0xFF;
        big_icon(icon_of(entry), x, PANEL_Y0 + 10, t->tab_inactive, hole);     /* no picture of it */
    }
    for (int i = 0; i < PANEL_TEXTS; i++) {
        if (panel.text[i]) {
            rdpq_paragraph_render(panel.text[i], x, panel.y[i]);
        }
    }
}

static void split_draw (menu_t *menu) {
    const theme_t *t = theme_get();
    int entries = menu->browser.entries;
    int selected = menu->browser.selected;
    int shift = (int) (tabs_slide_folders() * TAB_SLIDE_PX);    /* just switched to this tab: it comes in from that side */
    int x0 = LIST_X0 + shift, x1 = SPLIT_LIST_X1 + shift;
    int name_width = SPLIT_LIST_X1 - LIST_X0 - NAME_X - BAR_WIDTH - TEXT_INSET;

    const char *where = path_get(menu->browser.directory);
    const char *slash = strchr(where, '/');
    const char *shown = (slash && slash[1]) ? slash + 1 : "SD card";
    uint32_t key = text_hash(2166136261u, shown);
    if (!path_kept || key != path_key) {
        if (path_kept) {
            rdpq_paragraph_free(path_kept);
        }
        path_kept = layout(SPLIT_LIST_X1 - LIST_X0 - TEXT_INSET, ALIGN_LEFT, STL_GRAY, shown);
        path_key = key;
    }
    rdpq_paragraph_render(path_kept, x0 + ICON_X, PATH_Y);

    if (entries <= 0) {
        text(x0, ROWS_Y + ROW_HEIGHT, LIST_X1 - LIST_X0, ALIGN_CENTER, STL_GRAY, "This folder is empty");
        return;
    }

    int first = 0;
    if (entries > SPLIT_ROWS) {
        first = selected - (SPLIT_ROWS / 2);
        if (first < 0) first = 0;
        if (first > entries - SPLIT_ROWS) first = entries - SPLIT_ROWS;
    }
    int rows = (entries - first < SPLIT_ROWS) ? (entries - first) : SPLIT_ROWS;
    const entry_t *list = &menu->browser.list[first];

    for (int i = 0; i < ROWS; i++) {
        rows_kept[i].used = false;
        for (int row = 0; rows_kept[i].key && row < rows; row++) {
            if (row_key(&list[row]) == rows_kept[i].key) {
                rows_kept[i].used = true;
                break;
            }
        }
    }

    static animations_glide_t bar_glide;
    int bar_y = animations_glide(&bar_glide, ROWS_Y + ((selected - first) * SPLIT_ROW));
    int bar_x1 = x1 - BAR_WIDTH - 2;

    /* Every plain box in one go, color by color. */
    color_t dim = t->text_dim, hole = t->panel;
    dim.a = hole.a = 0xFF;
    rdpq_mode_push();
        rdpq_set_mode_fill(t->highlight);
        rdpq_fill_rectangle(x0, bar_y, bar_x1, bar_y + SPLIT_ROW);
        rdpq_set_fill_color(t->accent);
        rdpq_fill_rectangle(x0, bar_y, x0 + 4, bar_y + SPLIT_ROW);
        for (int row = 0; row < rows; row++) {
            if (icon_of(&list[row]) == ICON_FOLDER) {
                icon_boxes(ICON_FOLDER, x0 + ICON_X, ROWS_Y + (row * SPLIT_ROW) + 4, 1, false);
            }
        }
        rdpq_set_fill_color(dim);
        for (int row = 0; row < rows; row++) {
            if (icon_of(&list[row]) != ICON_FOLDER) {
                icon_boxes(icon_of(&list[row]), x0 + ICON_X, ROWS_Y + (row * SPLIT_ROW) + 4, 1, false);
            }
        }
        rdpq_set_fill_color(hole);
        for (int row = 0; row < rows; row++) {
            icon_boxes(icon_of(&list[row]), x0 + ICON_X, ROWS_Y + (row * SPLIT_ROW) + 4, 1, true);
        }
        if (entries > SPLIT_ROWS) {
            int track = SPLIT_ROWS * SPLIT_ROW;
            int thumb = (track * SPLIT_ROWS) / entries;
            if (thumb < 8) thumb = 8;
            int thumb_y = ROWS_Y + ((track - thumb) * first) / (entries - SPLIT_ROWS);
            rdpq_set_fill_color(t->tab_inactive);
            rdpq_fill_rectangle(x1 - BAR_WIDTH, ROWS_Y, x1, ROWS_Y + track);
            rdpq_set_fill_color(t->accent);
            rdpq_fill_rectangle(x1 - BAR_WIDTH, thumb_y, x1, thumb_y + thumb);
        }
    rdpq_mode_pop();

    for (int row = 0; row < rows; row++) {
        int y = ROWS_Y + (row * SPLIT_ROW) + 2;
        row_text_t *kept = row_text(&list[row], name_width, false);
        if (kept) {
            rdpq_paragraph_render(kept->name, x0 + NAME_X, y);
        } else {
            text(x0 + NAME_X, y, name_width, ALIGN_LEFT, (list[row].type == ENTRY_TYPE_DIR) ? STL_YELLOW : STL_DEFAULT, list[row].name);
        }
    }

    panel_draw(menu, shift);
}

void folders_ui_after_draw (menu_t *menu) {
    if (split_on()) {
        folder_peek_update(menu);
    }
}

void folders_ui_draw (menu_t *menu) {
    static bool was_split = false;
    if (split_on() != was_split) {
        was_split = split_on();
        folders_ui_forget();    /* the names were laid out for the other width */
    }
    if (was_split) {
        split_draw(menu);
        return;
    }
    const theme_t *t = theme_get();
    int entries = menu->browser.entries;
    int selected = menu->browser.selected;
    int name_width = LIST_X1 - LIST_X0 - SIZE_WIDTH - BAR_WIDTH - (TEXT_INSET * 3);

    /* Just switched to this tab: the whole list comes in from that side. */
    int x0 = LIST_X0 + (int) (tabs_slide_folders() * TAB_SLIDE_PX);
    int x1 = x0 + (LIST_X1 - LIST_X0);

    /* Where we are. The "sd:/" at the front tells the player nothing. */
    const char *where = path_get(menu->browser.directory);
    const char *slash = strchr(where, '/');
    const char *shown = (slash && slash[1]) ? slash : "/";
    uint32_t key = text_hash(2166136261u, shown);
    if (!path_kept || key != path_key) {
        if (path_kept) {
            rdpq_paragraph_free(path_kept);
        }
        path_kept = layout(LIST_X1 - LIST_X0 - TEXT_INSET, ALIGN_LEFT, STL_GRAY, shown);
        path_key = key;
    }
    rdpq_paragraph_render(path_kept, x0 + TEXT_INSET, PATH_Y);

    if (entries <= 0) {
        text(x0, ROWS_Y + ROW_HEIGHT, LIST_X1 - LIST_X0, ALIGN_CENTER, STL_GRAY, "This folder is empty");
        return;
    }

    /* Keep the selected row near the middle while there is more to scroll to. */
    int first = 0;
    if (entries > ROWS) {
        first = selected - (ROWS / 2);
        if (first < 0) first = 0;
        if (first > entries - ROWS) first = entries - ROWS;
    }

    /* Mark the kept rows that are still on screen, so their places are not
       given away to new ones. */
    for (int i = 0; i < ROWS; i++) {
        rows_kept[i].used = false;
    }
    for (int row = 0; row < ROWS && (first + row) < entries; row++) {
        uint32_t key = row_key(&menu->browser.list[first + row]);
        for (int i = 0; i < ROWS; i++) {
            if (rows_kept[i].key == key) {
                rows_kept[i].used = true;
                break;
            }
        }
    }

    /* Showy: the bar glides between rows (animations.h). */
    static animations_glide_t bar_glide;
    int bar_y = animations_glide(&bar_glide, ROWS_Y + ((selected - first) * ROW_HEIGHT));
    fill(x0, bar_y, x1 - BAR_WIDTH - 2, bar_y + ROW_HEIGHT, t->highlight);
    fill(x0, bar_y + ROW_HEIGHT - 2, x1 - BAR_WIDTH - 2, bar_y + ROW_HEIGHT, t->accent);

    for (int row = 0; row < ROWS && (first + row) < entries; row++) {
        const entry_t *entry = &menu->browser.list[first + row];
        int y = ROWS_Y + (row * ROW_HEIGHT);

        row_text_t *kept = row_text(entry, name_width, true);
        if (kept) {
            rdpq_paragraph_render(kept->name, x0 + TEXT_INSET, y);
            rdpq_paragraph_render(kept->size, x1 - BAR_WIDTH - TEXT_INSET - SIZE_WIDTH, y);
        } else {
            /* Two files that look alike to the key: draw this one the plain way. */
            bool folder = (entry->type == ENTRY_TYPE_DIR);
            text(x0 + TEXT_INSET, y, name_width, ALIGN_LEFT, folder ? STL_YELLOW : STL_DEFAULT, entry->name);
            text(x1 - BAR_WIDTH - TEXT_INSET - SIZE_WIDTH, y, SIZE_WIDTH - TEXT_INSET, ALIGN_RIGHT, STL_GRAY, size_text(entry));
        }
    }

    if (entries > ROWS) {
        int track = ROWS * ROW_HEIGHT;
        int thumb = (track * ROWS) / entries;
        if (thumb < 8) thumb = 8;
        int thumb_y = ROWS_Y + ((track - thumb) * first) / (entries - ROWS);
        fill(x1 - BAR_WIDTH, ROWS_Y, x1, ROWS_Y + track, t->tab_inactive);
        fill(x1 - BAR_WIDTH, thumb_y, x1, thumb_y + thumb, t->accent);
    }
}
