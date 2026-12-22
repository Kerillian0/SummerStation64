#include <limits.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <libdragon.h>

#include "animations.h"
#include "assistant.h"
#include "avatars.h"
#include "profiles.h"
#include "fonts.h"
#include "dump_check.h"
#include "games_ui.h"
#include "party.h"
#include "simple_mode.h"
#include "tabs.h"
#include "game_index.h"
#include "game_data.h"
#include "game_status.h"
#include "menu_features.h"
#include "menu_options.h"
#include "setup_wizard.h"
#include "theme.h"
#include "title_font.h"
#include "ui_components/constants.h"

/* Tab bar. Kept well inside the picture: a CRT hides its outer edge, and the
   top-left corner most of all. */
#define TOPBAR_INSET    (16)
#define TOPBAR_Y        (34)
#define TOPBAR_HEIGHT   (GAMES_UI_TOPBAR_BOTTOM - TOPBAR_Y)
#define TOPBAR_TAB_WIDTH       (104)
#define TOPBAR_TAB_GAP         (6)
#define TABS_X          (VISIBLE_AREA_X0 + TOPBAR_INSET)
#define CLOCK_WIDTH     (100)

/* Title panel */
#define PANEL_Y_ROW     (272)
#define PANEL_Y_GRID    (390)   /* under a grid of covers, down to the safe area's edge */
#define PANEL_Y         (grid_here ? PANEL_Y_GRID : PANEL_Y_ROW)
#define PANEL_HEIGHT    (66)
#define PANEL_TITLE     (36)    /* height of the title line */
#define PANEL_LINE      (26)    /* height of the line under it */

/* Position bar */
#define POSITION_Y      (346)
#define POSITION_HEIGHT (20)
/* The whole bar (letter, track, count) takes the middle three quarters of
   the screen, clear of the edges a CRT hides. */
#define POSITION_WIDTH  (((VISIBLE_AREA_X1 - VISIBLE_AREA_X0) * 3) / 4)
#define POSITION_X0     (DISPLAY_CENTER_X - (POSITION_WIDTH / 2))
#define POSITION_X1     (DISPLAY_CENTER_X + (POSITION_WIDTH / 2))
#define TRACK_X0        (POSITION_X0 + 24)
#define TRACK_X1        (POSITION_X1 - 116)    /* room for "999 of 999" */
#define MARKER_SIZE     (10)

static void fill (int x0, int y0, int x1, int y1, color_t color) {
    if (color.a == 0) {
        return;     /* a box slid to none (Look > Style > Boxes...) */
    }
    rdpq_mode_push();
        if (color.a == 0xFF) {
            rdpq_set_mode_fill(color);
        } else {
            rdpq_set_mode_standard();
            rdpq_set_prim_color(color);
            rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
            rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        }
        rdpq_fill_rectangle(x0, y0, x1, y1);
    rdpq_mode_pop();
}

/* A filled box with rounded corners (feature `rounded_corners`). The four
   corners are the quarters of one small white disc (rom:/corner.sprite,
   128 bytes), tinted to the box's color; the rest is three plain boxes laid
   so that nothing is drawn twice, which matters for see-through colors.
   Boxes too small to round, or with the feature off, are drawn square. */
#define CORNER_RADIUS   (8)

static void round_fill (int x0, int y0, int x1, int y1, color_t color) {
    static sprite_t *disc = NULL;
    int r = CORNER_RADIUS;

    if (!features_enabled(FEATURE_ROUNDED_CORNERS) || (x1 - x0) < (2 * r) || (y1 - y0) < (2 * r) || color.a == 0) {
        fill(x0, y0, x1, y1, color);
        return;
    }
    if (!disc) {
        disc = sprite_load("rom:/menu/sprites/corner.sprite");
    }

    rdpq_mode_push();
        /* The disc's shades say how much of each pixel is covered, which
           gives the corner a smooth edge; the color comes from here. */
        rdpq_set_mode_standard();
        rdpq_set_prim_color(color);
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (TEX0,0,PRIM,0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_sprite_blit(disc, x0, y0, &(rdpq_blitparms_t) { .s0 = 0, .t0 = 0, .width = r, .height = r });
        rdpq_sprite_blit(disc, x1 - r, y0, &(rdpq_blitparms_t) { .s0 = r, .t0 = 0, .width = r, .height = r });
        rdpq_sprite_blit(disc, x0, y1 - r, &(rdpq_blitparms_t) { .s0 = 0, .t0 = r, .width = r, .height = r });
        rdpq_sprite_blit(disc, x1 - r, y1 - r, &(rdpq_blitparms_t) { .s0 = r, .t0 = r, .width = r, .height = r });
    rdpq_mode_pop();

    fill(x0 + r, y0, x1 - r, y0 + r, color);    /* between the top corners */
    if ((y1 - r) > (y0 + r)) {
        fill(x0, y0 + r, x1, y1 - r, color);    /* the full-width middle */
    }
    fill(x0 + r, y1 - r, x1 - r, y1, color);    /* between the bottom corners */
}

static bool grid_here = false;      /* games_ui_set_grid() */

static int tag_bottom;

void games_ui_set_grid (bool on) {
    grid_here = on;
    tag_bottom = 0;
}

bool games_ui_grid_here (void) {
    return grid_here;
}

static void text (int x, int y, int width, int height, rdpq_align_t align, menu_font_style_t style, const char *string) {
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = width,
        .height = height,
        .align = align,
        .valign = VALIGN_CENTER,
        .wrap = WRAP_ELLIPSES,
        .style_id = style,
    }, FNT_DEFAULT, x, y, "%s", string);
}

void games_ui_round_fill (int x0, int y0, int x1, int y1, color_t color) {
    round_fill(x0, y0, x1, y1, color);
}

/* A see-through box can't sit on a box of its edge's color (the edge would
   show through it), so then the edge is drawn round it: four strips and,
   with rounded corners, four quarters of rom:/edge_corner.sprite, which hold
   just the curved edge. Neither covers a pixel of the box. */
#define EDGE    (2)

void games_ui_edged_fill (int x0, int y0, int x1, int y1, color_t inside, color_t edge) {
    int r = CORNER_RADIUS;
    if (inside.a == 0xFF) {
        round_fill(x0 - EDGE, y0 - EDGE, x1 + EDGE, y1 + EDGE, edge);
        round_fill(x0, y0, x1, y1, inside);
        return;
    }
    round_fill(x0, y0, x1, y1, inside);
    if (!features_enabled(FEATURE_ROUNDED_CORNERS) || (x1 - x0) < (2 * r) || (y1 - y0) < (2 * r)) {
        fill(x0 - EDGE, y0 - EDGE, x1 + EDGE, y0, edge);
        fill(x0 - EDGE, y1, x1 + EDGE, y1 + EDGE, edge);
        fill(x0 - EDGE, y0, x0, y1, edge);
        fill(x1, y0, x1 + EDGE, y1, edge);
        return;
    }
    static sprite_t *corners = NULL;
    if (!corners) {
        corners = sprite_load("rom:/menu/sprites/edge_corner.sprite");
    }
    int q = r + EDGE;   /* a quarter's size */
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_set_prim_color(edge);
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (TEX0,0,PRIM,0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_sprite_blit(corners, x0 - EDGE, y0 - EDGE, &(rdpq_blitparms_t) { .s0 = 0, .t0 = 0, .width = q, .height = q });
        rdpq_sprite_blit(corners, x1 - r, y0 - EDGE, &(rdpq_blitparms_t) { .s0 = q, .t0 = 0, .width = q, .height = q });
        rdpq_sprite_blit(corners, x0 - EDGE, y1 - r, &(rdpq_blitparms_t) { .s0 = 0, .t0 = q, .width = q, .height = q });
        rdpq_sprite_blit(corners, x1 - r, y1 - r, &(rdpq_blitparms_t) { .s0 = q, .t0 = q, .width = q, .height = q });
    rdpq_mode_pop();
    fill(x0 + r, y0 - EDGE, x1 - r, y0, edge);
    fill(x0 + r, y1, x1 - r, y1 + EDGE, edge);
    fill(x0 - EDGE, y0 + r, x0, y1 - r, edge);
    fill(x1, y0 + r, x1 + EDGE, y1 - r, edge);
}

uint8_t games_ui_box_alpha (int option) {
    int level = options_get(option);
    return (level >= 10) ? 0xFF : (level <= 0) ? 0 : (uint8_t) (level * 24);  /* 9 = 0xD8, the panels' usual */
}

static color_t box_color (color_t c, int option) {
    c.a = games_ui_box_alpha(option);
    return c;
}

/* A small labelled box: a tab, a button badge or the clock. */
/* A tab's name, centred on the tab. Its box reaches past the tab's edges:
   "Collections" with the full character set is 102 of the tab's 104 px, and
   the text drawer wants a little room after the last letter, so a box the
   tab's own width cut the final "s" (the owner, 2026-11-14). */
#define TAB_LABEL_SPARE     (8)

static void tab_label (int x, int width, menu_font_style_t style, const char *label) {
    text(x - TAB_LABEL_SPARE, TOPBAR_Y, width + 2 * TAB_LABEL_SPARE, TOPBAR_HEIGHT, ALIGN_CENTER, style, label);
}

static void pill (int x, int width, const char *label, bool active) {
    const theme_t *t = theme_get();

    if (active) {
        /* The selected tab is filled with the accent color, a little larger
           than the others. Its label is always white: the font draws a
           dark edge round every letter, which keeps white readable even on
           a yellow accent, while black letters inside that black edge ran
           together into a blob. */
        round_fill(x - 2, TOPBAR_Y - 2, x + width + 2, TOPBAR_Y + TOPBAR_HEIGHT + 2, box_color(t->accent, OPTION_TAB_BOXES));
        tab_label(x, width, STL_WHITE, label);
        return;
    }
    round_fill(x, TOPBAR_Y, x + width, TOPBAR_Y + TOPBAR_HEIGHT, box_color(t->tab_inactive, OPTION_TAB_BOXES));
    tab_label(x, width, STL_GRAY, label);
}

/* Under the clock: what sits in the console's memory slot, and how much
   memory that gives: the Expansion Pak with its red lid, or the plain
   Jumper Pak that consoles shipped with. */
#define PAK_WIDTH       (24)
#define MEMORY_Y        (GAMES_UI_TOPBAR_BOTTOM + 6)
#define MEMORY_TEXT     (62)    /* room for "8MB" with "Detected" under it */

static void memory_badge_draw (void) {
    bool expanded = is_memory_expanded();
    int x1 = VISIBLE_AREA_X1 - TOPBAR_INSET;
    int x0 = x1 - MEMORY_TEXT - PAK_WIDTH;

    /* A small picture of the pak (drawn by assets/images/make_icons.py).
       Only the one this console has is ever loaded. */
    static sprite_t *pak = NULL;
    if (!pak) {
        pak = sprite_load(expanded ? "rom:/menu/sprites/expansion_pak.sprite" : "rom:/menu/sprites/jumper_pak.sprite");
    }
    x0 = x1 - MEMORY_TEXT - pak->width;
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_alphacompare(1);
        rdpq_sprite_blit(pak, x0, MEMORY_Y, NULL);
    rdpq_mode_pop();
    /* Two lines beside the pak: the amount, and in small green "Detected". */
    /* The boxes are taller than they look: text is dropped altogether when
       its box is lower than one line of its font, so they overlap a little. */
    text(x0 + pak->width, MEMORY_Y - 6, MEMORY_TEXT, 24, ALIGN_RIGHT, STL_GRAY, expanded ? "8MB" : "4MB");
    rdpq_text_printf(&(rdpq_textparms_t) {
        .width = MEMORY_TEXT,
        .height = 22,
        .align = ALIGN_RIGHT,
        .valign = VALIGN_CENTER,
        .style_id = STL_GREEN,
    }, FNT_SMALL, x0 + pak->width, MEMORY_Y + 9, "Detected");
}

/* Under the clock, in the memory badge's place while two or more
   controllers are in: the four controller ports (rom:/port.sprite, drawn by
   make_icons.py), each tinted the accent color while a controller is in
   it, grey while empty (party.h). With one controller the memory badge
   shows instead. */
#define PORT_WIDTH      (24)
#define PORT_HEIGHT     (20)
#define PORT_GAP        (6)
#define PORTS_WIDTH     ((4 * PORT_WIDTH) + (3 * PORT_GAP))
#define PORTS_Y         (MEMORY_Y + 2)

static bool ports_shown (void) {
    return features_enabled(FEATURE_CONTROLLER_MARKS) && party_players() >= 2;
}

static void controller_marks_draw (void) {
    static sprite_t *port_icon = NULL;
    if (!port_icon) {
        port_icon = sprite_load("rom:/menu/sprites/port.sprite");
    }
    const theme_t *t = theme_get();
    int x = VISIBLE_AREA_X1 - TOPBAR_INSET - PORTS_WIDTH;
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (0,0,0,TEX0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        for (int port = 0; port < 4; port++) {
            rdpq_set_prim_color(party_port_in_use(port) ? t->accent : t->tab_inactive);
            rdpq_sprite_blit(port_icon, x, PORTS_Y, NULL);
            x += PORT_WIDTH + PORT_GAP;
        }
    rdpq_mode_pop();
}

/* Under the tabs, on the left, while there are two or more profiles: who is
   playing, as their picture in a ring of their color and their name
   (profiles.h, avatars.h). */
#define PLAYER_Y        (GAMES_UI_TOPBAR_BOTTOM + 8)
#define PLAYER_DOT      (24)
#define PLAYER_WIDTH    (200)

static bool player_shown (void) {
    return profiles_count() >= 2 && options_get(OPTION_PLAYER_SHOWN) != PLAYER_SHOWN_HIDDEN;   /* Look > Badges > Player */
}

static void player_draw (void) {
    int p = profiles_current();
    avatars_draw(profiles_picture(p), TABS_X, PLAYER_Y - 4, PLAYER_DOT, profiles_color(p), profiles_name(p));
    if (options_get(OPTION_PLAYER_SHOWN) == PLAYER_SHOWN_PICTURE) {
        return;
    }
    text(TABS_X + PLAYER_DOT + 8, PLAYER_Y - 4, PLAYER_WIDTH - PLAYER_DOT - 8, 24, ALIGN_LEFT, STL_DEFAULT, profiles_name(p));
}

#define TAB_GLIDE_MS        (180)
#define TAB_GLIDE_FRESH_MS  (1000)  /* the new tab's screen can take a moment to come up */

static games_tab_t tab_shown = GAMES_TAB_GAMES;

games_tab_t games_ui_tab_shown (void) {
    return tab_shown;
}

/* With more than four tabs the bar scrolls: four show at a time, a little
   narrower so a ◀ and ▶ fit at its ends, and it slides along to keep the
   selected tab in view. The slide and the selected tab's block move with
   Snappy too, only quicker than with Showy. */
#define BAR_PLACES          (4)     /* tabs that fit beside the clock */
#define BAR_PLACES_NO_CLOCK (5)     /* ...and with no clock: the fifth goes where it would be (5 x 104 + 4 x 6 = the bar's 544 px) */
#define BAR_TAB_NARROW      (96)    /* a tab's width while the bar scrolls */
#define BAR_ARROW_WIDTH     (14)
#define BAR_ARROW_GAP       (4)
#define BAR_SLIDE_SHOWY_MS  (220)
#define BAR_SLIDE_SNAPPY_MS (130)
#define BAR_BLOCK_SNAPPY_MS (110)

typedef struct {
    bool set;
    int from, to;
    uint64_t since;     /* when it set off for `to`; 0 when it is there */
    uint64_t last;      /* when it was last asked: after a long gap it starts where it is wanted */
} bar_slide_t;

static int bar_slide_at (const bar_slide_t *slide, uint64_t now, int ms) {
    if (slide->since == 0) {
        return slide->to;
    }
    float progress = (float) (now - slide->since) / ms;
    if (progress >= 1.0f) {
        return slide->to;
    }
    float left = 1.0f - progress;
    float eased = 1.0f - (left * left * left);      /* fast at first, easing into place */
    return slide->from + (int) ((slide->to - slide->from) * eased);
}

static int bar_slide (bar_slide_t *slide, int target, int ms) {
    uint64_t now = get_ticks_ms();
    if (!slide->set || (now - slide->last) > TAB_GLIDE_FRESH_MS) {
        slide->set = true;
        slide->from = slide->to = target;
        slide->since = 0;
    }
    slide->last = now;
    if (target != slide->to) {
        slide->from = bar_slide_at(slide, now, ms);
        slide->to = target;
        slide->since = now;
    }
    return bar_slide_at(slide, now, ms);
}

static void bar_arrow (int x, const char *arrow) {
    text(x - 5, TOPBAR_Y, BAR_ARROW_WIDTH + 10, TOPBAR_HEIGHT, ALIGN_CENTER, STL_GRAY, arrow);
}

void games_ui_topbar_draw (menu_t *menu, games_tab_t selected) {
    tab_shown = selected;
    if (simple_mode_on()) {
        simple_mode_name_draw();    /* one tab, and nothing to switch to: the menu's name instead (simple_mode.h) */
        return;
    }
    games_tab_t shown[GAMES_TAB_COUNT];
    int count = tabs_list(shown);

    int tab_style = options_get(OPTION_TAB_STYLE);  /* Look > Style > Boxes... > Tab Bar */
    bool solid = (games_ui_box_alpha(OPTION_TAB_BOXES) == 0xFF);   /* ...Tab Boxes */
    int clock_style = options_get(OPTION_CLOCK_STYLE);
    bool clock_shown = (menu->current_time >= 0 && clock_style != CLOCK_STYLE_HIDDEN);
    int places = clock_shown ? BAR_PLACES : BAR_PLACES_NO_CLOCK;
    bool scrolls = (count > places);
    int width = scrolls ? BAR_TAB_NARROW : TOPBAR_TAB_WIDTH;
    int step = width + TOPBAR_TAB_GAP;
    int x0 = scrolls ? (TABS_X + BAR_ARROW_WIDTH + BAR_ARROW_GAP) : TABS_X;
    int x1 = x0 + (places * step) - TOPBAR_TAB_GAP;

    int here = -1;
    for (int i = 0; i < count; i++) {
        if (shown[i] == selected) {
            here = i;
        }
    }
    static int first = 0;       /* the first tab in view */
    if (here >= 0) {
        if (here < first) {
            first = here;
        } else if (here >= first + places) {
            first = here - places + 1;
        }
    }
    int most = scrolls ? (count - places) : 0;
    first = (first > most) ? most : ((first < 0) ? 0 : first);

    bool showy = animations_showy();
    static bar_slide_t scroll_slide;
    int scroll = bar_slide(&scroll_slide, first * step, showy ? BAR_SLIDE_SHOWY_MS : BAR_SLIDE_SNAPPY_MS) & ~1;

    if (scrolls) {
        /* Tabs sliding in or out are cut at the bar's ends (the block's edge reaches 2 px out). */
        rdpq_set_scissor(x0 - 2, TOPBAR_Y - 2, x1 + 2, TOPBAR_Y + TOPBAR_HEIGHT + 2);
    }

    /* The selected tab's block glides over from the tab that was selected,
       across the change of screen. The others are drawn first, so it passes
       over them; its label waits in its place. */
    int selected_x = -1;
    for (int i = 0; i < count; i++) {
        int x = x0 + (i * step) - scroll;
        if ((x + width) < (x0 - 2) || x > (x1 + 2)) {
            continue;   /* out of view */
        }
        if (i == here) {
            selected_x = x;
            if (tab_style == TAB_STYLE_FILLED && solid) {
                /* Under the block, until it arrives. Not when see-through: the block would show it. */
                round_fill(x, TOPBAR_Y, x + width, TOPBAR_Y + TOPBAR_HEIGHT, theme_get()->tab_inactive);
            }
        } else if (tab_style == TAB_STYLE_FILLED) {
            pill(x, width, tabs_label(shown[i]), false);    /* a long collection name ends in ... */
        } else {
            tab_label(x, width, STL_GRAY, tabs_label(shown[i]));   /* Underline, Text Only: no boxes */
        }
    }
    if (here >= 0) {
        static bar_slide_t block_slide;
        int block_x = x0 + bar_slide(&block_slide, here * step, showy ? TAB_GLIDE_MS : BAR_BLOCK_SNAPPY_MS) - scroll;
        if (tab_style == TAB_STYLE_FILLED) {
            round_fill(block_x - 2, TOPBAR_Y - 2, block_x + width + 2, TOPBAR_Y + TOPBAR_HEIGHT + 2, box_color(theme_get()->accent, OPTION_TAB_BOXES));
        } else if (tab_style == TAB_STYLE_UNDERLINE) {
            /* A bar under the name, gliding like the block. */
            round_fill(block_x + 12, TOPBAR_Y + TOPBAR_HEIGHT - 2, block_x + width - 12, TOPBAR_Y + TOPBAR_HEIGHT + 2, theme_get()->accent);
        }
        if (selected_x >= 0) {
            tab_label(selected_x, width, STL_WHITE, tabs_label(selected));
        }
    }

    if (scrolls) {
        rdpq_set_scissor(0, 0, display_get_width(), display_get_height());
        if (first > 0) {
            bar_arrow(TABS_X, "◀");
        }
        if (first < most) {
            bar_arrow(x1 + BAR_ARROW_GAP, "▶");
        }
    }

    /* The clock only shows when the cart's clock is working (and Look > Style > Boxes... > Clock Style isn't Hidden). */
    if (clock_shown) {
        struct tm *now = localtime(&menu->current_time);
        if (now) {
            char clock[16];
            games_ui_time(clock, sizeof(clock), now->tm_hour, now->tm_min);
            if (clock_style == CLOCK_STYLE_PLAIN) {
                tab_label(VISIBLE_AREA_X1 - TOPBAR_INSET - CLOCK_WIDTH, CLOCK_WIDTH, STL_DEFAULT, clock);
            } else {
                pill(VISIBLE_AREA_X1 - TOPBAR_INSET - CLOCK_WIDTH, CLOCK_WIDTH, clock, false);
            }
        }
    }

    /* Not on Folders, nor over a grid: they start right under the tab bar. */
    if (selected != GAMES_TAB_FOLDERS && !grid_here) {
        if (player_shown()) {
            player_draw();
        }
        if (ports_shown()) {
            controller_marks_draw();
        } else if (features_enabled(FEATURE_MEMORY_BADGE)) {
            memory_badge_draw();
        }
    }
}

const char *games_ui_badge_shown_name (int value) {
    return (value == 0) ? "Shown" : (value == 1) ? "Hidden" : "";
}

const char *games_ui_tab_style_name (int value) {
    return (value == TAB_STYLE_FILLED) ? "Filled" : (value == TAB_STYLE_UNDERLINE) ? "Underline" : (value == TAB_STYLE_TEXT) ? "Text Only" : "";
}

const char *games_ui_clock_style_name (int value) {
    return (value == CLOCK_STYLE_PILL) ? "In a Box" : (value == CLOCK_STYLE_PLAIN) ? "Plain" : (value == CLOCK_STYLE_HIDDEN) ? "Hidden" : "";
}

bool games_ui_minimal (void) {
    return options_get(OPTION_MINIMAL) != 0 || simple_mode_on();
}

const char *games_ui_minimal_name (int value) {
    return (value == 0) ? "Off" : (value == 1) ? "On" : "";
}

const char *games_ui_player_shown_name (int value) {
    return (value == PLAYER_SHOWN_BOTH) ? "Picture and Name" : (value == PLAYER_SHOWN_PICTURE) ? "Picture Only" : (value == PLAYER_SHOWN_HIDDEN) ? "Hidden" : "";
}

void games_ui_time (char *out, size_t size, int hour, int minute) {
    if (options_get(OPTION_CLOCK_24H)) {
        snprintf(out, size, "%d:%02d", hour, minute);
    } else {
        int hour12 = hour % 12;
        snprintf(out, size, "%d:%02d %s", hour12 ? hour12 : 12, minute, (hour < 12) ? "AM" : "PM");
    }
}

const char *games_ui_clock_name (int value) {
    return (value == 0) ? "12-Hour (2:35 PM)" : (value == 1) ? "24-Hour (14:35)" : "";
}

static menu_mode_t origin = MENU_MODE_BROWSER;

void games_ui_set_origin (menu_mode_t tab) {
    origin = tab;
}

menu_mode_t games_ui_origin (void) {
    return origin;
}

#define BADGE_HEIGHT    (20)
#define BADGE_PADDING   (6)
#define BADGE_SPACING   (8)

/* A word in a small box, as wide as its text. Returns where the next one goes. */
int games_ui_badge (int x, int y, const char *label, menu_font_style_t style, bool boxed) {
    int nbytes = strlen(label);
    rdpq_paragraph_t *layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
        .height = BADGE_HEIGHT,
        .valign = VALIGN_CENTER,
        .style_id = style,
    }, FNT_DEFAULT, label, &nbytes);

    int width = (int) (layout->bbox.x1 - layout->bbox.x0) + (BADGE_PADDING * 2);
    if (boxed) {
        round_fill(x, y, x + width, y + BADGE_HEIGHT, theme_get()->tab_inactive);
    }
    rdpq_paragraph_render(layout, x + BADGE_PADDING, y);
    rdpq_paragraph_free(layout);

    return x + width + BADGE_SPACING;
}

/* The heart that marks a favorite (feature `favorite_heart`): a small white
   shape (rom:/heart.sprite, 112 bytes) tinted here. */
#define HEART_WIDTH     (16)
#define HEART_HEIGHT    (14)
#define HEART_GAP       (8)

static void heart_draw (int x, int y) {
    static sprite_t *heart = NULL;
    if (!heart) {
        heart = sprite_load("rom:/menu/sprites/heart.sprite");
    }
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (0,0,0,TEX0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_set_prim_color(RGBA32(0xFF, 0x48, 0x68, 0xFF));
        rdpq_sprite_blit(heart, x, y, NULL);
    rdpq_mode_pop();
}

static int text_width (const char *string);    /* further down, with the hints */

void games_ui_dump_mark_draw (int x, int y, int state) {
    static sprite_t *disc = NULL, *check = NULL, *question = NULL, *cross = NULL;
    if (!disc) {
        disc = sprite_load("rom:/menu/sprites/button.sprite");
        check = sprite_load("rom:/menu/sprites/mark_check.sprite");
        question = sprite_load("rom:/menu/sprites/mark_question.sprite");
        cross = sprite_load("rom:/menu/sprites/mark_cross.sprite");
    }
    sprite_t *symbol;
    color_t color;
    switch (state) {
        case DUMP_VERIFIED:   symbol = check;    color = RGBA32(0x3C, 0xB8, 0x4A, 0xFF); break;
        case DUMP_UNVERIFIED: symbol = question; color = RGBA32(0xF0, 0xA0, 0x20, 0xFF); break;
        case DUMP_BAD:        symbol = cross;    color = RGBA32(0xE0, 0x40, 0x38, 0xFF); break;
        default: return;
    }
    rdpq_mode_push();
        /* A tinted disc, then the white symbol on it, both smooth-edged. */
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (0,0,0,TEX0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_set_prim_color(color);
        rdpq_sprite_blit(disc, x, y, NULL);
        rdpq_set_prim_color(RGBA32(0xFF, 0xFF, 0xFF, 0xFF));
        rdpq_sprite_blit(symbol, x, y, NULL);
    rdpq_mode_pop();
}

const char *games_ui_pak_badges_name (int choice) {
    static const char *names[PAK_BADGES_COUNT] = { "Off", "Plain", "Colored" };
    return (choice >= 0 && choice < PAK_BADGES_COUNT) ? names[choice] : "";
}

const char *games_ui_selection_name (int choice) {
    static const char *names[SELECTION_COUNT] = { "Ring", "Corners", "Off" };
    return (choice >= 0 && choice < SELECTION_COUNT) ? names[choice] : "";
}

static bool hints_under_words (void);   /* further down, with the hints */

/* How far a name too long for the title panel has slid, `ms` after it was
   first shown: it rests, slides left until its end shows, rests, slides
   back, and so on. Even steps only, so the letters don't shimmer on 240p. */
#define NAME_REST_MS        (2000)
#define NAME_END_REST_MS    (1500)
#define NAME_SPEED          (30)    /* pixels a second */

static int name_scroll_offset (uint64_t ms, int travel) {
    if (travel <= 0) {
        return 0;
    }
    uint64_t slide = ((uint64_t) travel * 1000) / NAME_SPEED;
    uint64_t t = ms % (NAME_REST_MS + slide + NAME_END_REST_MS + slide);
    int offset;
    if (t < NAME_REST_MS) {
        offset = 0;
    } else if ((t -= NAME_REST_MS) < slide) {
        offset = (int) ((t * NAME_SPEED) / 1000);
    } else if ((t -= slide) < NAME_END_REST_MS) {
        offset = travel;
    } else {
        offset = travel - (int) (((t - NAME_END_REST_MS) * NAME_SPEED) / 1000);
    }
    return offset & ~1;
}

menu_font_style_t games_ui_review_style (int review) {
    return (review >= 75) ? STL_GREEN : (review >= 50) ? STL_YELLOW : (review > 0) ? STL_RED : STL_GRAY;
}

/* Showy (animations.h): a new name and its badges slide in from the side the
   selection moved toward, in 2-pixel steps (text on 240p), kept inside the
   panel by a scissor while they move. */
#define TITLE_SLIDE_MS  (200)
#define BADGE_STEP_MS   (70)    /* Showy: between one badge turning up and the next */
#define TITLE_SLIDE_PX  (28)
static bool panel_clipped = false;
static int panel_clip_x0, panel_clip_x1;

static void panel_clip_restore (void) {
    if (panel_clipped) {
        rdpq_set_scissor(panel_clip_x0, PANEL_Y, panel_clip_x1, PANEL_Y + PANEL_HEIGHT);
    } else {
        rdpq_set_scissor(0, 0, display_get_width(), display_get_height());
    }
}

static void panel_clip_end (void) {
    if (panel_clipped) {
        panel_clipped = false;
        panel_clip_restore();
    }
}

/* A boxed badge the next title panel adds after its status badge (games_ui_title_panel_badge()). */
static const char *extra_label = NULL;
static menu_font_style_t extra_style = STL_DEFAULT;

void games_ui_title_panel_badge (const char *label, menu_font_style_t style) {
    extra_label = label;
    extra_style = style;
}

void games_ui_title_panel_draw (const char *title, const char *detail, const char *lead, bool hack, bool is_new, const char *with, const game_facts_t *facts, int review, int status) {
    if (grid_here && hints_under_words()) {
        return;     /* Vee's see-through words box is over a grid's panel */
    }
    const theme_t *t = theme_get();
    int x0 = GAMES_UI_CONTENT_X0;
    int x1 = GAMES_UI_CONTENT_X1;
    int line2_y = PANEL_Y + 2 + PANEL_TITLE;

    round_fill(x0, PANEL_Y, x1, PANEL_Y + PANEL_HEIGHT, box_color(t->panel, OPTION_TITLE_BOX));   /* Look > Style > Boxes... > Title Box */

    /* With the heart switched on, room for it is always kept after the
       name, so the name doesn't change size when the heart turns up. */
    bool heart = features_enabled(FEATURE_FAVORITE_HEART);
    bool marks = features_enabled(FEATURE_DUMP_MARKS);   /* room kept for the dump mark at the right, the same way */
    /* A game's review score sits at the right of the name line, before the
       dump mark. Its room is kept whether or not this game has a score, so
       nothing moves when one turns up (review < 0: not a game, no room). */
    bool scores = (review >= 0) && game_data_review_scores_shown();
    int score_width = scores ? text_width("10.0") : 0;
    int score_x1 = x1 - 12 - (marks ? (BADGE_HEIGHT + 8) : 0);
    int title_width = x1 - x0 - 24 - (heart ? (HEART_WIDTH + HEART_GAP) : 0) - (marks ? (BADGE_HEIGHT + 8) : 0) - (scores ? (score_width + 12) : 0);

    /* The big title font when the name fits on one line in it, the body font otherwise. */
    /* The name is laid out once and kept until another game is selected:
       choosing the font and laying the text out every frame was a good part
       of this screen's work. */
    static rdpq_paragraph_t *title_layout = NULL;
    static uint32_t title_key = 0;
    static int title_layout_width = 0;
    static bool title_scrolls = false;      /* laid out whole, too long for the panel: it slides (name_scroll) */
    static uint64_t title_since = 0;        /* when this name was first shown */
    bool scroll = features_enabled(FEATURE_NAME_SCROLL);
    uint32_t key = 2166136261u;
    for (const unsigned char *c = (const unsigned char *) title; *c; c++) {
        key = (key ^ *c) * 16777619u;
    }
    if (!title_layout || key != title_key || title_width != title_layout_width || (title_scrolls && !scroll)) {
        if (title_layout) {
            rdpq_paragraph_free(title_layout);
        }
        uint8_t font = title_font_pick(title, title_width);
        title_layout = NULL;
        title_scrolls = false;
        if (scroll && font == FNT_DEFAULT) {
            /* Laid out on one line as long as it is; kept only if it is too long. */
            int title_bytes = strlen(title);
            title_layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
                .height = PANEL_TITLE,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_NONE,
            }, font, title, &title_bytes);
            title_scrolls = (title_layout->bbox.x1 > title_width);
            if (!title_scrolls) {
                rdpq_paragraph_free(title_layout);
                title_layout = NULL;
            }
        }
        if (!title_layout) {
            int title_bytes = strlen(title);
            title_layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
                .width = title_width,
                .height = PANEL_TITLE,
                .valign = VALIGN_CENTER,
                .wrap = WRAP_ELLIPSES,
            }, font, title, &title_bytes);
        }
        title_key = key;
        title_layout_width = title_width;
        title_since = get_ticks_ms();
    }
    float slide_t = animations_progress(title_since, TITLE_SLIDE_MS);
    int shift = (slide_t < 1.0f) ? ((int) ((1.0f - animations_ease_out(slide_t)) * TITLE_SLIDE_PX) & ~1) * animations_direction() : 0;
    if (shift != 0) {
        panel_clipped = true;
        panel_clip_x0 = x0 + 4;
        panel_clip_x1 = x1 - 4;
        panel_clip_restore();
        x0 += shift;
        x1 += shift;
    }
    int title_end;
    if (title_scrolls) {
        int offset = name_scroll_offset(get_ticks_ms() - title_since, (int) title_layout->bbox.x1 - title_width);
        int clip_x0 = x0 + 12, clip_x1 = x0 + 12 + title_width;
        if (panel_clipped) {
            clip_x0 = (clip_x0 > panel_clip_x0) ? clip_x0 : panel_clip_x0;
            clip_x1 = (clip_x1 < panel_clip_x1) ? clip_x1 : panel_clip_x1;
        }
        rdpq_set_scissor(clip_x0, PANEL_Y, clip_x1, PANEL_Y + PANEL_HEIGHT);
        rdpq_paragraph_render(title_layout, x0 + 12 - offset, PANEL_Y + 2);
        panel_clip_restore();
        title_end = x0 + 12 + title_width;
    } else {
        rdpq_paragraph_render(title_layout, x0 + 12, PANEL_Y + 2);
        title_end = x0 + 12 + (int) title_layout->bbox.x1;
    }

    if (heart && facts && facts->favorite) {
        heart_draw(title_end + HEART_GAP, PANEL_Y + 2 + ((PANEL_TITLE - HEART_HEIGHT) / 2));
    }
    if (scores && review > 0) {
        char score[8];
        snprintf(score, sizeof(score), "%d.%d", review / 10, review % 10);
        text(score_x1 - score_width, PANEL_Y + 2, score_width, PANEL_TITLE, ALIGN_RIGHT, games_ui_review_style(review), score);
    }
    if (marks && facts) {
        /* A hack differs from the known dump on purpose: no amber mark. */
        int dump = (hack && facts->dump == DUMP_UNVERIFIED) ? DUMP_NONE : facts->dump;
        games_ui_dump_mark_draw(x1 - 12 - BADGE_HEIGHT, PANEL_Y + 2 + ((PANEL_TITLE - BADGE_HEIGHT) / 2), dump);
    }

    int x = x0 + 12 - BADGE_PADDING;
    int y = line2_y + (PANEL_LINE - BADGE_HEIGHT) / 2;

    if (!facts) {
        /* Not looked up yet: what is known at once. A hack and a new game say so from the start. */
        const char *extra = extra_label;
        extra_label = NULL;
        /* Look > Badges > Title Panel Badges...: the hidden ones aren't drawn here either. */
        hack = hack && options_get(OPTION_BADGE_HACK) == 0;
        is_new = is_new && options_get(OPTION_BADGE_NEW) == 0;
        if (options_get(OPTION_BADGE_STATUS) != 0) {
            status = 0;
        }
        if (hack || is_new || with || status > 0 || extra) {
            if (lead || with) {
                x = games_ui_badge(x, y, lead ? lead : detail, STL_DEFAULT, false);
            }
            if (with) {
                x = games_ui_badge(x, y, with, STL_BLUE, true);    /* a 64DD disk's cartridge (dd_pair.h) */
            }
            if (status > 0) {
                x = games_ui_badge(x, y, game_status_name(status), game_status_style(status), true);     /* the player's status mark */
            }
            if (extra) {
                x = games_ui_badge(x, y, extra, extra_style, true);
            }
            if (hack) {
                x = games_ui_badge(x, y, "Hack", STL_ORANGE, true);
            }
            if (is_new) {
                games_ui_badge(x, y, "New", STL_YELLOW, true);
            }
        } else {
            text(x0 + 12, line2_y, x1 - x0 - 24, PANEL_LINE, ALIGN_LEFT, STL_GRAY, lead ? lead : detail);
        }
        panel_clip_end();
        return;
    }

    int limit = x1 - 12 + BADGE_PADDING;

    /* Showy (animations.h): once a game's details arrive, its badges turn up
       one after another. */
    static uint32_t facts_key = 0;
    static uint64_t facts_since = 0;
    if (facts_key != title_key) {
        facts_key = title_key;
        facts_since = get_ticks_ms();
    }
    int badge_number = 0;

    /* What the row is sorted by (developer, year) comes first and always
       shows; a badge that would run past the panel's edge is left out. */
    #define PANEL_BADGE(label, style, boxed) \
        if (x + text_width(label) + (BADGE_PADDING * 2) <= limit \
            && animations_progress(facts_since, BADGE_STEP_MS * badge_number++) >= 1.0f) { \
            x = games_ui_badge(x, y, label, style, boxed); \
        }

    if (lead) {
        x = games_ui_badge(x, y, lead, STL_DEFAULT, false);
    }
    /* Look > Badges > Title Panel Badges...: each can be hidden (0 shown, 1 hidden). */
    #define BADGE_SHOWN(option) (options_get(option) == 0)
    if (status > 0 && BADGE_SHOWN(OPTION_BADGE_STATUS)) {
        x = games_ui_badge(x, y, game_status_name(status), game_status_style(status), true);  /* the player's own mark */
    }
    if (extra_label) {
        x = games_ui_badge(x, y, extra_label, extra_style, true);
        extra_label = NULL;
    }
    if (hack && BADGE_SHOWN(OPTION_BADGE_HACK)) {
        PANEL_BADGE("Hack", STL_ORANGE, true);
    }
    if (is_new && BADGE_SHOWN(OPTION_BADGE_NEW)) {
        PANEL_BADGE("New", STL_YELLOW, true);
    }
    if (facts->players > 0 && BADGE_SHOWN(OPTION_BADGE_PLAYERS)) {
        char players[24];
        snprintf(players, sizeof(players), (facts->players == 1) ? "1 player" : "1-%d players", facts->players);
        PANEL_BADGE(players, STL_GRAY, false);
    }
    if (!BADGE_SHOWN(OPTION_BADGE_EXPANSION)) {
        /* hidden: nor the warning */
    } else if (facts->needs_expansion) {
        if (is_memory_expanded()) {     /* a warning only when the console has none */
            PANEL_BADGE("Uses Expansion Pak", STL_GREEN, true);
        } else {
            PANEL_BADGE("Needs Expansion Pak", STL_ORANGE, true);
        }
    } else if (facts->likes_expansion) {
        PANEL_BADGE("Expansion Pak", STL_GREEN, true);
    }
    if (facts->save_found && BADGE_SHOWN(OPTION_BADGE_SAVE)) {
        PANEL_BADGE("Save found", STL_GREEN, true);
    }
    int paks = options_get(OPTION_PAK_BADGES);
    if (paks != PAK_BADGES_OFF) {
        bool colored = (paks == PAK_BADGES_COLORED);
        if (facts->paks & GAME_INDEX_PAK_RUMBLE) {
            PANEL_BADGE("Rumble Pak", colored ? STL_BLUE : STL_GRAY, colored);
        }
        if (facts->paks & GAME_INDEX_PAK_CONTROLLER) {
            PANEL_BADGE("Controller Pak", colored ? STL_BLUE : STL_GRAY, colored);
        }
        if (facts->paks & GAME_INDEX_PAK_TRANSFER) {
            PANEL_BADGE("Transfer Pak", colored ? STL_BLUE : STL_GRAY, colored);
        }
    }
    if (facts->favorite && !heart) {
        PANEL_BADGE("Favorite", STL_YELLOW, true);
    }
    #undef PANEL_BADGE
    #undef BADGE_SHOWN

    /* A game with nothing to flag still says what it is. */
    if (x == x0 + 12 - BADGE_PADDING) {
        text(x0 + 12, line2_y, x1 - x0 - 24, PANEL_LINE, ALIGN_LEFT, STL_GRAY, detail);
    }
    panel_clip_end();
}

/* Button hints */
#define HINTS_Y         (388)
#define HINT_ROW_HEIGHT (BADGE_HEIGHT + 4)

void games_ui_hints_rect (int *x0, int *y0, int *x1, int *y1) {
    *x0 = GAMES_UI_CONTENT_X0 - 8;
    if (grid_here) {
        *y0 = PANEL_Y;
        *x1 = GAMES_UI_CONTENT_X1 + 8;
        *y1 = PANEL_Y + PANEL_HEIGHT;
        return;
    }
    *y0 = HINTS_Y - 5;
    *x1 = GAMES_UI_CONTENT_X1 + 8;
    *y1 = HINTS_Y + (2 * HINT_ROW_HEIGHT) + 1;
}
#define HINT_GAP        (14)

/* The A and B buttons keep their well-known colors; the rest are plain. */
static menu_font_style_t button_style (const char *button) {
    if (strcmp(button, "A") == 0 || strcmp(button, "Hold") == 0) {
        return STL_BLUE;
    }
    if (strcmp(button, "B") == 0) {
        return STL_GREEN;
    }
    return STL_DEFAULT;
}

/* Button icons (feature `button_icons`): each button in its own color, the
   round ones as a disc and the rest as a longer rounded shape. All of them
   are made from one tiny white disc (rom:/button.sprite, 200 bytes), tinted
   and, for the long shapes, cut in half with a filled middle. */
static color_t button_color (const char *button) {
    if (strcmp(button, "A") == 0 || strcmp(button, "Hold") == 0) return RGBA32(0x1C, 0x54, 0xD8, 0xFF);
    if (strcmp(button, "B") == 0) return RGBA32(0x14, 0x94, 0x34, 0xFF);
    if (strcmp(button, "C") == 0) return RGBA32(0xD0, 0x9C, 0x08, 0xFF);
    if (strcmp(button, "START") == 0) return RGBA32(0xCC, 0x20, 0x28, 0xFF);
    return RGBA32(0x70, 0x70, 0x7A, 0xFF);   /* Z, L, R: grey */
}

static bool button_is_round (const char *button) {
    return (strlen(button) == 1) && (strcmp(button, "Z") != 0);
}

/* The buttons drawn after the controller's own (assets/images/make_button_icons.py,
   which prints this table): each one's place in rom:/menu/sprites/button_icons.sprite.
   "L R" is the two shoulder buttons side by side; the D-Pad hints are the
   cross with those arms lit. Others ("Hold") keep the tinted shape. */
typedef struct { const char *name; int x; int width; } button_picture_t;
static const button_picture_t BUTTON_ICONS[] = {
    { "A", 0, 20 },
    { "B", 20, 20 },
    { "C", 40, 22 },
    { "START", 62, 20 },
    { "Z", 82, 16 },
    { "L", 98, 20 },
    { "R", 118, 20 },
    { "\xE2\x97\x80\xE2\x96\xB6", 138, 20 },                         /* ◀▶ */
    { "\xE2\x96\xB2\xE2\x96\xBC", 158, 20 },                         /* ▲▼ */
    { "\xE2\x97\x80\xE2\x96\xB2\xE2\x96\xBC\xE2\x96\xB6", 178, 20 },     /* ◀▲▼▶ */
    { "C\xE2\x97\x80\xE2\x96\xB6", 198, 22 },                        /* C◀▶: C left and right lit */
    { "C\xE2\x96\xB2\xE2\x96\xBC", 220, 22 },                        /* C▲▼: C up and down lit */
};
#define PAIR_GAP    (2)     /* between L and R in "L R" */

static const button_picture_t *button_picture (const char *button) {
    for (int i = 0; i < (int) (sizeof(BUTTON_ICONS) / sizeof(BUTTON_ICONS[0])); i++) {
        if (strcmp(BUTTON_ICONS[i].name, button) == 0) {
            return &BUTTON_ICONS[i];
        }
    }
    return NULL;
}

/* Measuring a word means laying it out, which is slow, and the hints are
   the same few words every frame. So each word's width is remembered. */
#define WIDTHS_REMEMBERED   (32)

static int text_width (const char *string) {
    static struct { uint32_t key; int width; } remembered[WIDTHS_REMEMBERED];
    static int next = 0;

    uint32_t key = 2166136261u;
    for (const unsigned char *c = (const unsigned char *) string; *c; c++) {
        key = (key ^ *c) * 16777619u;
    }
    if (key == 0) key = 1;
    for (int i = 0; i < WIDTHS_REMEMBERED; i++) {
        if (remembered[i].key == key) {
            return remembered[i].width;
        }
    }

    int nbytes = strlen(string);
    rdpq_paragraph_t *layout = rdpq_paragraph_build(&(rdpq_textparms_t) { .height = BADGE_HEIGHT }, FNT_DEFAULT, string, &nbytes);
    int width = (int) (layout->bbox.x1 - layout->bbox.x0);
    rdpq_paragraph_free(layout);

    remembered[next].key = key;
    remembered[next].width = width;
    next = (next + 1) % WIDTHS_REMEMBERED;
    return width;
}

/* How wide the button part of a hint is. */
static int button_width (const char *button) {
    if (features_enabled(FEATURE_BUTTON_ICONS)) {
        const button_picture_t *picture = button_picture(button);
        if (picture) {
            return picture->width;
        }
        if (strcmp(button, "L R") == 0) {
            return button_picture("L")->width + PAIR_GAP + button_picture("R")->width;
        }
    }
    if (features_enabled(FEATURE_BUTTON_ICONS) && button_is_round(button)) {
        return BADGE_HEIGHT;
    }
    return text_width(button) + (BADGE_PADDING * 2);
}

/* Which strip suits the screen. At 240p the console shows only every other
   line, and on a CRT one-line details flicker in 480i: there the icons with
   every line doubled. The full-detail ones for an HDMI mod, the Analogue 3D
   or the M64 in 480i (Settings > Console > TV & Video > Played On). The VI
   says whether the picture is interlaced now (Video Output needs a restart). */
static bool button_lines_doubled (void) {
    bool interlaced = (*VI_CTRL & VI_CTRL_SERRATE) != 0;
    return !interlaced || options_get(OPTION_CONSOLE_TYPE) == CONSOLE_TYPE_CRT;
}

/* One button from the strip, its soft edges blended over what is behind. */
static void button_picture_draw (int x, int y, const button_picture_t *picture) {
    static sprite_t *strip = NULL;
    static bool strip_doubled = false;
    bool doubled = button_lines_doubled();
    if (strip && strip_doubled != doubled) {    /* Played On changed */
        rspq_wait();
        sprite_free(strip);
        strip = NULL;
    }
    if (!strip) {
        strip = sprite_load(doubled ? "rom:/menu/sprites/button_icons_240p.sprite" : "rom:/menu/sprites/button_icons.sprite");
        strip_doubled = doubled;
    }
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_sprite_blit(strip, x, y, &(rdpq_blitparms_t) { .s0 = picture->x, .width = picture->width });
    rdpq_mode_pop();
}

static void button_icon_draw (int x, int y, const char *button) {
    const button_picture_t *picture = button_picture(button);
    if (picture) {
        button_picture_draw(x, y, picture);
        return;
    }
    if (strcmp(button, "L R") == 0) {
        button_picture_draw(x, y, button_picture("L"));
        button_picture_draw(x + button_picture("L")->width + PAIR_GAP, y, button_picture("R"));
        return;
    }

    static sprite_t *disc = NULL;
    if (!disc) {
        disc = sprite_load("rom:/menu/sprites/button.sprite");
    }

    int width = button_width(button);
    int half = BADGE_HEIGHT / 2;
    color_t color = button_color(button);

    rdpq_mode_push();
        /* The disc's shades say how much of each pixel is covered, which
           gives it a smooth edge; the color comes from here. */
        rdpq_set_mode_standard();
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (0,0,0,TEX0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_set_prim_color(color);
        if (width <= BADGE_HEIGHT) {
            rdpq_sprite_blit(disc, x, y, NULL);
        } else {
            rdpq_sprite_blit(disc, x, y, &(rdpq_blitparms_t) { .s0 = 0, .width = half });
            rdpq_sprite_blit(disc, x + width - half, y, &(rdpq_blitparms_t) { .s0 = half, .width = half });
        }
    rdpq_mode_pop();

    if (width > BADGE_HEIGHT) {
        fill(x + half, y, x + width - half, y + BADGE_HEIGHT, color);
    }

    text(x, y, width, BADGE_HEIGHT, ALIGN_CENTER, STL_WHITE, button);
}

/* While Vee talks, its words box covers the hints. A see-through one would
   show them through its words, so then they aren't drawn at all. */
static bool hints_under_words (void) {
    return assistant_talking() && games_ui_box_alpha(OPTION_VEE_BOX) != 0xFF;
}

void games_ui_hints_backdrop_draw (void) {
    if (hints_under_words()) {
        return;
    }
    const theme_t *t = theme_get();
    round_fill(GAMES_UI_CONTENT_X0 - 8, HINTS_Y - 5, GAMES_UI_CONTENT_X1 + 8, HINTS_Y + (2 * HINT_ROW_HEIGHT) + 1,
        box_color(t->panel, OPTION_TITLE_BOX));     /* follows the Title Box slider */
}

int games_ui_hint_width (const char *button, const char *action) {
    return button_width(button) + BADGE_PADDING + text_width(action);
}

int games_ui_hint_draw (int x, int row, const char *button, const char *action) {
    if (hints_under_words()) {
        return x;
    }
    return games_ui_hint_draw_at(x, HINTS_Y + (row * HINT_ROW_HEIGHT), button, action);
}

int games_ui_hint_draw_at (int x, int y, const char *button, const char *action) {
    if (features_enabled(FEATURE_BUTTON_ICONS)) {
        button_icon_draw(x, y, button);
        x += button_width(button) + BADGE_PADDING;
    } else {
        x = games_ui_badge(x, y, button, button_style(button), true) - BADGE_SPACING + BADGE_PADDING;
    }

    int nbytes = strlen(action);
    rdpq_paragraph_t *layout = rdpq_paragraph_build(&(rdpq_textparms_t) {
        .height = BADGE_HEIGHT,
        .valign = VALIGN_CENTER,
    }, FNT_DEFAULT, action, &nbytes);
    int width = (int) (layout->bbox.x1 - layout->bbox.x0);
    rdpq_paragraph_render(layout, x, y);
    rdpq_paragraph_free(layout);

    return x + width + HINT_GAP;
}

void games_ui_hint_right_draw (int row, const char *button, const char *action) {
    games_ui_hint_draw(GAMES_UI_CONTENT_X1 - games_ui_hint_width(button, action), row, button, action);
}

void games_ui_hint_pair_right_draw (int row, const char *button1, const char *action1, const char *button2, const char *action2) {
    int x = GAMES_UI_CONTENT_X1 - games_ui_hint_width(button1, action1) - HINT_GAP - games_ui_hint_width(button2, action2);
    x = games_ui_hint_draw(x, row, button1, action1);
    games_ui_hint_draw(x, row, button2, action2);
}

void games_ui_hint_mark_draw (int row, int state, const char *label, int style) {
    if (hints_under_words()) {
        return;
    }
    int y = HINTS_Y + (row * HINT_ROW_HEIGHT);
    int width = BADGE_HEIGHT + BADGE_PADDING + text_width(label);
    int x = (GAMES_UI_CONTENT_X0 + GAMES_UI_CONTENT_X1 - width) / 2;
    games_ui_dump_mark_draw(x, y, state);
    text(x + BADGE_HEIGHT + BADGE_PADDING, y, width, BADGE_HEIGHT, ALIGN_LEFT, style, label);
    if (row > 0) {
        /* What the mark is about, in grey in the row above. */
        text(GAMES_UI_CONTENT_X0, y - HINT_ROW_HEIGHT, GAMES_UI_CONTENT_X1 - GAMES_UI_CONTENT_X0, BADGE_HEIGHT, ALIGN_CENTER, STL_GRAY, "Dump check");
    }
}

/* Left of a grid of covers: the filter's name, downwards. */
#define TAG_X0          (44)
#define TAG_X1          (74)
#define TAG_Y0          (64)
#define TAG_PAD         (6)
#define TAG_TALLEST     (310)   /* the grid's height, less the padding */
#define TAG_LETTERS     (40)
#define TAG_GAP         (3)     /* between one letter's outline and the next */
#define TAG_SPACE       (6)     /* and this much more between words */

static int tag_bottom = 0;      /* how far down it reached this frame; 0: none (games_ui_fade_rects()) */

/* Each letter on a line of its own, then moved: all from the same point, with
   even gaps. The font is monospaced, so its letters are drawn to line up that
   way; centering each one put some a pixel to the side of the others. */
static rdpq_paragraph_t *tag_build (const char *label, int letters, uint8_t font, menu_font_style_t style, int *tall) {
    const rdpq_font_t *glyphs = rdpq_text_get_font(font);
    char down[TAG_LETTERS * 5 + 1];
    int x[TAG_LETTERS], y[TAG_LETTERS];
    int n = 0, count = 0, edge = 0;
    rdpq_font_gmetrics_t o = { 0 };
    rdpq_font_get_glyph_metrics(glyphs, 'o', &o);
    const int start = (TAG_X1 - TAG_X0 - (o.x1 - o.x0)) / 2 - o.x0;
    for (int i = 0; label[i] && letters > 0; letters--) {
        int from = i;
        uint32_t code = (uint8_t) label[i++];
        if (code >= 0xC0) {     /* an accented letter: two to four bytes */
            code &= (code >= 0xF0) ? 0x07 : (code >= 0xE0) ? 0x0F : 0x1F;
            for (int more = 0; more < 3 && (label[i] & 0xC0) == 0x80; more++) {
                code = (code << 6) | (label[i++] & 0x3F);
            }
        }
        if (code == ' ') {
            edge += TAG_SPACE;
            continue;
        }
        rdpq_font_gmetrics_t ink;
        if (code == ':' || !rdpq_font_get_glyph_metrics(glyphs, code, &ink)) {
            continue;
        }
        bool wide = (ink.x1 - ink.x0) > (o.x1 - o.x0) + 3;     /* a Japanese one: twice the width */
        x[count] = wide ? (TAG_X1 - TAG_X0 - (ink.x1 - ink.x0)) / 2 - ink.x0 : start;
        y[count] = (edge - ink.y0 + 1) & ~1;    /* on even lines: each letter keeps its shape on 240p */
        edge = y[count] + ink.y1 + TAG_GAP;
        count++;
        memcpy(&down[n], &label[from], i - from);
        n += i - from;
        down[n++] = '\n';
    }
    *tall = (count > 0) ? edge - TAG_GAP : 0;
    n -= (n > 0);               /* none after the last letter */
    rdpq_paragraph_t *layout = rdpq_paragraph_build(&(rdpq_textparms_t) { .style_id = style }, font, down, &n);

    /* The letters are kept in the font's order, not the name's: the lines they were put on tell which is which. */
    int line[TAG_LETTERS], found = 0;
    for (int last = INT_MIN; found < count; found++) {
        int next = -1;
        for (int i = 0; i < layout->nchars; i++) {
            if (layout->chars[i].font_id != 0 && layout->chars[i].y > last && (next < 0 || layout->chars[i].y < layout->chars[next].y)) {
                next = i;
            }
        }
        if (next < 0) {
            break;
        }
        last = layout->chars[next].y;
        line[found] = next;
    }
    for (int i = 0; i < found; i++) {
        layout->chars[line[i]].x = x[i];
        layout->chars[line[i]].y = y[i];
    }
    layout->x0 = layout->y0 = 0;
    return layout;
}

void games_ui_filter_tag_draw (const char *label) {
    /* Laid out once and kept until the filter changes. */
    static rdpq_paragraph_t *layout = NULL;
    static int tall = 0;
    static char shown[64] = "";
    if (!label || !label[0]) {
        return;
    }
    if (!layout || strncmp(shown, label, sizeof(shown) - 1) != 0) {
        snprintf(shown, sizeof(shown), "%s", label);
        menu_font_style_t style = (strcmp(shown, "All") == 0) ? STL_GRAY : STL_ORANGE;
        if (layout) {
            rdpq_paragraph_free(layout);
        }
        layout = tag_build(shown, TAG_LETTERS, FNT_DEFAULT, style, &tall);
        /* A collection's long name: smaller letters, then fewer. */
        for (int letters = TAG_LETTERS; tall > TAG_TALLEST && letters > 4; letters -= 2) {
            rdpq_paragraph_free(layout);
            layout = tag_build(shown, letters, FNT_SMALL, style, &tall);
        }
    }
    tag_bottom = TAG_Y0 + tall + 2 * TAG_PAD;
    round_fill(TAG_X0, TAG_Y0, TAG_X1, tag_bottom, box_color(theme_get()->panel, OPTION_TITLE_BOX));
    rdpq_paragraph_render(layout, TAG_X0, TAG_Y0 + TAG_PAD);
}

/* Beside a grid of covers: the letter, and the marker on a track down the right side. */
#define SIDE_BAR_X0     (562)
#define SIDE_BAR_X1     (590)
#define SIDE_BAR_Y0     (64)
#define SIDE_BAR_Y1     (364)   /* above Vee's perch */

static void position_side_draw (const char *letter, int selected, int count) {
    const theme_t *t = theme_get();
    int middle = (SIDE_BAR_X0 + SIDE_BAR_X1) / 2;
    int track_y0 = SIDE_BAR_Y0 + POSITION_HEIGHT + 6;

    text(SIDE_BAR_X0, SIDE_BAR_Y0, SIDE_BAR_X1 - SIDE_BAR_X0, POSITION_HEIGHT, ALIGN_CENTER, STL_DEFAULT, letter);
    fill(middle - 2, track_y0, middle + 2, SIDE_BAR_Y1, t->tab_inactive);
    int marker_y = track_y0 + ((count > 1) ? ((SIDE_BAR_Y1 - track_y0 - MARKER_SIZE) * selected) / (count - 1) : 0);
    fill(middle - MARKER_SIZE / 2, marker_y, middle + MARKER_SIZE / 2, marker_y + MARKER_SIZE, t->accent);
}

void games_ui_position_draw (const char *title, int selected, int count, const char *label) {
    const theme_t *t = theme_get();

    if (count <= 0) {
        return;
    }

    /* The letter you are at, for finding your way through a long list. */
    char letter[2] = { (title && title[0]) ? (char) toupper((unsigned char) title[0]) : ' ', '\0' };
    if (grid_here) {
        position_side_draw(letter, selected, count);
        return;
    }
    text(POSITION_X0, POSITION_Y, 20, POSITION_HEIGHT, ALIGN_LEFT, STL_DEFAULT, letter);

    /* A filter in use (USA, Japan, ...) is named at the start of the track. */
    int track_x0 = TRACK_X0;
    if (label) {
        int width = text_width(label) + 8;
        text(TRACK_X0, POSITION_Y, width, POSITION_HEIGHT, ALIGN_LEFT, STL_ORANGE, label);
        track_x0 += width + 8;
    }

    int track_y = POSITION_Y + (POSITION_HEIGHT / 2) - 2;
    fill(track_x0, track_y, TRACK_X1, track_y + 4, t->tab_inactive);

    int travel = TRACK_X1 - track_x0 - MARKER_SIZE;
    int marker_x = track_x0 + ((count > 1) ? (travel * selected) / (count - 1) : 0);
    int marker_y = POSITION_Y + (POSITION_HEIGHT - MARKER_SIZE) / 2;
    fill(marker_x, marker_y, marker_x + MARKER_SIZE, marker_y + MARKER_SIZE, t->accent);

    char position[24];
    snprintf(position, sizeof(position), "%d of %d", selected + 1, count);
    text(TRACK_X1 + 8, POSITION_Y, POSITION_X1 - TRACK_X1 - 8, POSITION_HEIGHT, ALIGN_RIGHT, STL_GRAY, position);
}

void games_ui_fade_rects (void (*rect) (int, int, int, int), bool bare_only) {
    /* Drawn straight on the background: the tab bar with the clock, the
       memory badge under it, the position bar. */
    bool named = simple_mode_on();     /* the menu's name there, which is taller */
    rect(VISIBLE_AREA_X0 + TOPBAR_INSET - 2, named ? SIMPLE_MODE_NAME_Y0 : TOPBAR_Y - 2, VISIBLE_AREA_X1 - TOPBAR_INSET + 2,
         named ? SIMPLE_MODE_NAME_Y1 : GAMES_UI_TOPBAR_BOTTOM + 2);
    if (grid_here) {
        if (!games_ui_minimal()) {
            rect(SIDE_BAR_X0, SIDE_BAR_Y0, SIDE_BAR_X1, SIDE_BAR_Y1);
        }
        if (!bare_only && tag_bottom > 0) {
            rect(TAG_X0, TAG_Y0, TAG_X1, tag_bottom);
        }
        if (!bare_only) {
            rect(GAMES_UI_CONTENT_X0, PANEL_Y, GAMES_UI_CONTENT_X1, PANEL_Y + PANEL_HEIGHT);
        }
        return;
    }
    if (ports_shown()) {
        int x1 = VISIBLE_AREA_X1 - TOPBAR_INSET;
        rect(x1 - PORTS_WIDTH - 2, PORTS_Y - 2, x1 + 2, PORTS_Y + PORT_HEIGHT + 2);
    } else if (features_enabled(FEATURE_MEMORY_BADGE)) {
        int x1 = VISIBLE_AREA_X1 - TOPBAR_INSET;
        rect(x1 - MEMORY_TEXT - PAK_WIDTH - 4, GAMES_UI_TOPBAR_BOTTOM + 2, x1 + 2, GAMES_UI_MEMORY_BOTTOM);
    }
    if (player_shown()) {
        rect(TABS_X - 2, PLAYER_Y - 4, TABS_X + PLAYER_WIDTH, PLAYER_Y + PLAYER_DOT + 4);
    }
    bool minimal = games_ui_minimal();     /* Look > Style > Minimal: no position bar or hints there to darken */
    if (!minimal) {
        rect(POSITION_X0, POSITION_Y, POSITION_X1, POSITION_Y + POSITION_HEIGHT);
    }
    if (bare_only) {
        return;
    }
    /* With their own backing: the title panel and the band behind the hints. */
    rect(GAMES_UI_CONTENT_X0, PANEL_Y, GAMES_UI_CONTENT_X1, PANEL_Y + PANEL_HEIGHT);
    if (!minimal) {
        rect(GAMES_UI_CONTENT_X0 - 8, HINTS_Y - 5, GAMES_UI_CONTENT_X1 + 8, HINTS_Y + (2 * HINT_ROW_HEIGHT) + 1);
    }
}
