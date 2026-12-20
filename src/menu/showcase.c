#include <math.h>
#include <stdio.h>
#include <string.h>
#include <libdragon.h>

#include "accent_follow.h"
#include "animations.h"
#include "attract.h"
#include "carousel_art.h"
#include "cover_clip.h"
#include "cover_list.h"
#include "debug_stats.h"
#include "display_name.h"
#include "fonts.h"
#include "game_data.h"
#include "game_index.h"
#include "games_filter.h"
#include "games_ui.h"
#include "overlay.h"
#include "retro.h"
#include "showcase.h"
#include "simple_mode.h"
#include "theme.h"
#include "title_font.h"
#include "ui_components.h"
#include "ui_components/constants.h"
#include "video_preview.h"
#include "wallpaper.h"

/* The box (or the clip) on one side, the words on the other; every other game the other way round. */
#define EDGE_X0         (VISIBLE_AREA_X0 + 16)
#define EDGE_X1         (VISIBLE_AREA_X1 - 16)
#define ART_W           (296)
#define ART_H           (232)
#define WORDS_W         (EDGE_X1 - EDGE_X0 - ART_W - 20)
#define MIDDLE_Y        (226)       /* between the name across the top and the line at the bottom */
#define NAME_MAX_H      (172)
#define FACT_H          (26)
#define FACTS_GAP       (14)
#define FACTS_MAX       (4)
#define HINT_Y          (388)

#define IN_MS           (520)       /* sliding in, each line of words a little after the one before */
#define LINE_AFTER_MS   (70)
#define OUT_MS          (320)
#define SLIDE_PX        (380)
#define CLIP_FROM_MS    (1800)      /* the box alone at least this long (the player waits 1.5 s more itself) */
#define CLIP_SHOW_MS    (10000)     /* the clip, once it is in view */
#define BOX_SHOW_MS     (7000)      /* a game without a clip */
#define CLIP_WAIT_MS    (9000)      /* a clip that hasn't come by now isn't coming (Video Previews off, a damaged file) */
#define ART_WAIT_MS     (2500)      /* its cover is waited for this long */
#define PASS_OVER_MAX   (6)         /* games without a cover are passed over, this many in a row at most */
#define LIT_MS          (1400)      /* "Press any button" blinks */
#define DARK_MS         (600)
#define LATELY          (16)        /* games not shown again for this many (half the list, in a short one) */

static enum { CLOSED, LOADING, SHOWING, LEAVING } stage = CLOSED;
static int target = -1;             /* the game being shown, or on its way */
static int move = 0;                /* showcase_take_move() */
static uint64_t since = 0;          /* when this stage began */
static bool waiting = false;        /* the selection has reached `target`: its cover is loading */
static bool clip_shown = false;
static bool mirrored = false;
static int passed_over = 0;
static int lately[LATELY];
static int lately_count = 0;

/* The words, laid out once a game. */
static rdpq_paragraph_t *words[1 + FACTS_MAX];
static int words_y[1 + FACTS_MAX];
static int words_count = 0;

static void words_free (void) {
    for (int i = 0; i < words_count; i++) {
        rdpq_paragraph_free(words[i]);
    }
    words_count = 0;
}

int showcase_take_move (void) {
    int now = move;
    move = 0;
    return now;
}

static bool shown_lately (int index, int entries) {
    int back = (lately_count < LATELY) ? lately_count : LATELY;
    back = (back > entries / 2) ? entries / 2 : back;
    for (int i = 1; i <= back; i++) {
        if (lately[(lately_count - i) % LATELY] == index) {
            return true;
        }
    }
    return false;
}

/* On to another game, at random. The selection follows on the next frame. */
static void next_game (const cover_list_t *covers) {
    target = (covers->selected + 1) % covers->entries;
    for (int tries = 0; tries < 24; tries++) {
        int pick = (int) (getentropy32() % (uint32_t) covers->entries);
        if (pick != covers->selected && !shown_lately(pick, covers->entries)) {
            target = pick;
            break;
        }
    }
    lately[lately_count % LATELY] = target;
    lately_count++;
    move = target - covers->selected;
    stage = LOADING;
    waiting = false;
    clip_shown = false;
    since = get_ticks_ms();
}

static void add_words (uint8_t font, menu_font_style_t style, int height, const char *text) {
    if (!text || !text[0] || words_count > FACTS_MAX) {
        return;
    }
    int bytes = strlen(text);
    words[words_count++] = rdpq_paragraph_build(&(rdpq_textparms_t) {
        .width = WORDS_W,
        .height = height,
        .align = mirrored ? ALIGN_RIGHT : ALIGN_LEFT,
        .wrap = (height > FACT_H) ? WRAP_WORD : WRAP_ELLIPSES,
        .style_id = style,
    }, font, text, &bytes);
}

/* Its name and what is known about it: what kind of game, the year, who made it, how many can play. */
static void write_words (menu_t *menu, const cover_list_t *covers) {
    words_free();
    const entry_t *entry = &covers->list[covers->selected];
    const char *name = display_name(entry);
    uint8_t font = title_font_pick(name, 4096);     /* the title font, if it has every letter */
    if (font == FNT_TITLE && strlen(name) > 44) {
        font = FNT_TITLE_MEDIUM;
    }
    add_words(font, STL_DEFAULT, NAME_MAX_H, name);

    if (entry->type == ENTRY_TYPE_EMULATOR) {
        add_words(FNT_DEFAULT, STL_GRAY, FACT_H, retro_kind(retro_system(entry->name)));
    } else if (entry->type == ENTRY_TYPE_DISK) {
        add_words(FNT_DEFAULT, STL_GRAY, FACT_H, "64DD");
    } else if (entry->type == ENTRY_TYPE_ROM) {
        path_t *path = covers->path(menu, covers->selected);
        const game_index_entry_t *known = game_index_find(path_get(path), 0);
        bool hack = games_filter_is_hack_path(menu, path_get(path));
        path_free(path);
        if (hack || (known && game_index_is_homebrew(known->code))) {
            add_words(FNT_DEFAULT, STL_GRAY, FACT_H, hack ? "ROM Hack" : "Homebrew");
        } else if (known) {
            const game_data_t *data = game_data_find(known->code);
            add_words(FNT_DEFAULT, STL_GRAY, FACT_H, data ? data->genre : NULL);
            if (known->date) {
                char year[8];
                snprintf(year, sizeof(year), "%d", (int) GAME_INDEX_DATE_YEAR(known->date));
                add_words(FNT_DEFAULT, STL_GRAY, FACT_H, year);
            }
            add_words(FNT_DEFAULT, STL_GRAY, FACT_H, known->developer);
            add_words(FNT_DEFAULT, STL_GRAY, FACT_H, game_data_players_text(data, true));
        }
    }

    /* The whole block in the middle of its side. */
    if (words_count == 0) {
        return;
    }
    int name_h = (int) (words[0]->bbox.y1 - words[0]->bbox.y0);
    int facts = words_count - 1;
    int height = name_h + (facts > 0 ? FACTS_GAP + facts * FACT_H : 0);
    words_y[0] = (MIDDLE_Y - height / 2) & ~1;
    for (int i = 1; i < words_count; i++) {
        words_y[i] = (words_y[0] + name_h + FACTS_GAP + (i - 1) * FACT_H) & ~1;
    }
}

/* How far out of its place something is, in pixels away from the middle: 0 once it has slid in. */
static float slid (uint64_t now, int after) {
    float t = (float) (int64_t) (now - since);
    if (stage == LEAVING) {
        t = fminf(1.0f, t / OUT_MS);
        return SLIDE_PX * t * t;
    }
    t = fmaxf(0.0f, fminf(1.0f, (t - after) / IN_MS));
    return SLIDE_PX * (1.0f - animations_ease_out(t));
}

/* The box, and over time its clip: the clip comes into view through the box. */
static void draw_art (menu_t *menu, const cover_list_t *covers, uint64_t now) {
    float out = slid(now, 0);
    int x = (mirrored ? EDGE_X1 - ART_W : EDGE_X0) + (int) (mirrored ? out : -out);
    int y = MIDDLE_Y - ART_H / 2;
    float box_left = 1.0f;
    int w, h;
    if (clip_shown || (stage == SHOWING && now - since >= CLIP_FROM_MS)) {
        box_left = cover_clip_frame(menu, covers->selected);
        if (box_left < 1.0f && video_preview_fit(ART_W, ART_H, &w, &h)) {
            clip_shown = true;
            int cx = x + (ART_W - w) / 2, cy = y + (ART_H - h) / 2;
            rdpq_set_mode_fill(theme_get()->accent);
            rdpq_fill_rectangle(cx - 4, cy - 4, cx + w + 4, cy + h + 4);
            video_preview_draw_moving(cx, cy, w, h);    /* also while it stands still: changing over as it slides away would cost a frame */
        } else {
            box_left = 1.0f;
        }
    }
    if (box_left > 0.02f) {
        carousel_art_box_alpha((int) (255 * box_left));
        carousel_art_draw_box(menu, covers->selected, x, y, ART_W, ART_H);
        carousel_art_box_alpha(255);
    }
}

static void draw (menu_t *menu, const cover_list_t *covers, uint64_t now) {
    wallpaper_cover_row(menu, covers->selected);
    accent_follow_cover_row(menu, covers->selected);
    overlay_here();
    ui_components_background_draw();
    simple_mode_name_draw();    /* the Menu Name, in Simple Mode or not */

    if (stage == SHOWING || stage == LEAVING) {
        draw_art(menu, covers, now);
        for (int i = 0; i < words_count; i++) {
            int out = (int) slid(now, (i + 1) * LINE_AFTER_MS) & ~1;    /* in steps of 2: text doesn't shimmer on 240p */
            rdpq_paragraph_render(words[i], mirrored ? EDGE_X0 - out : EDGE_X1 - WORDS_W + out, words_y[i]);
        }
    }
    if (now % (LIT_MS + DARK_MS) < LIT_MS) {
        rdpq_text_print(&(rdpq_textparms_t) {
            .width = DISPLAY_WIDTH,
            .height = 24,
            .align = ALIGN_CENTER,
            .valign = VALIGN_CENTER,
            .style_id = STL_GRAY,
        }, FNT_DEFAULT, 0, HINT_Y, "Press any button");
    }
}

/* On to the next stage when this one has had its time. */
static void step (menu_t *menu, const cover_list_t *covers, uint64_t now) {
    switch (stage) {
        case LOADING: {
            if (!waiting) {
                if (covers->selected != target) {
                    if (move == 0) {
                        next_game(covers);      /* the list changed under it */
                    }
                    return;
                }
                waiting = true;
                since = now;
                return;     /* the loader hears of the new selection after this frame */
            }
            float aspect;
            color_t tint;
            bool art = carousel_art_aspect(menu, covers->selected, &aspect);
            if (!art && now - since < ART_WAIT_MS) {
                if (carousel_art_tint_state(menu, covers->selected, &tint) == ART_TINT_PENDING) {
                    return;
                }
                if (passed_over < PASS_OVER_MAX) {
                    passed_over++;      /* it has no cover: another game */
                    next_game(covers);
                    return;
                }
            }
            passed_over = 0;
            mirrored = !mirrored;
            write_words(menu, covers);
            stage = SHOWING;
            since = now;
            break;
        }
        case SHOWING: {
            int shown = is_memory_expanded() ? cover_clip_shown_ms() : -1;     /* -1: it has no clip */
            uint64_t t = now - since;
            if ((shown < 0 && t >= BOX_SHOW_MS) || shown >= CLIP_SHOW_MS || (!clip_shown && t >= CLIP_WAIT_MS)) {
                stage = LEAVING;
                since = now;
            }
            break;
        }
        case LEAVING:
            if (now - since >= OUT_MS) {
                next_game(covers);
            }
            break;
        default:
            mirrored = true;    /* the first one has its box on the left */
            next_game(covers);
            break;
    }
}

bool showcase_frame (menu_t *menu, surface_t *display) {
    const cover_list_t *covers = cover_list_current(menu);
    if (!attract_showcase() || covers->entries < 2 || covers->selected < 0) {
        if (stage != CLOSED) {
            stage = CLOSED;     /* a press: the tab is back, on this game */
            move = 0;
            passed_over = 0;
            words_free();
        }
        return false;
    }
    uint64_t now = get_ticks_ms();
    step(menu, covers, now);

    rdpq_attach(display, NULL);
    draw(menu, covers, now);
    animations_draw_late(menu->mode);
    debug_stats_overlay_draw();
    rdpq_detach_show();

    carousel_art_update(menu, false);   /* this game's art and clip; the other covers are let go */
    return true;
}
