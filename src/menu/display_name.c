#include <string.h>
#include <strings.h>

#include "display_name.h"
#include "games_folders.h"
#include "hack_games.h"
#include "menu_features.h"

#define NAME_LENGTH (256)

static char shown[NAME_LENGTH];
static bool show_real = false;  /* game info screens: show the real file name */

static bool is_game (const entry_t *entry) {
    return entry->type == ENTRY_TYPE_ROM || entry->type == ENTRY_TYPE_DISK || entry->type == ENTRY_TYPE_EMULATOR;
}

/* "Name, The - Subtitle (U)" -> "The Name - Subtitle (U)". ROM sets put the
   article last so the files sort well; people read it the other way round. */
static void article_to_front (char *name) {
    static const char *const articles[] = { "The", "An", "A" };

    for (int i = 0; i < (int) (sizeof(articles) / sizeof(articles[0])); i++) {
        size_t article_length = strlen(articles[i]);

        for (char *comma = strchr(name, ','); comma; comma = strchr(comma + 1, ',')) {
            if (comma[1] != ' ' || strncasecmp(comma + 2, articles[i], article_length) != 0) {
                continue;
            }

            /* The article must be a whole word that ends this part of the title. */
            const char *after = comma + 2 + article_length;
            bool ends_title = (after[0] == '\0') ||
                (after[0] == ' ' && (after[1] == '-' || after[1] == '(' || after[1] == '['));
            if (!ends_title) {
                continue;
            }

            char moved[NAME_LENGTH];
            size_t front_length = comma - name;
            if (article_length + 1 + front_length + strlen(after) >= sizeof(moved)) {
                return;
            }
            memcpy(moved, comma + 2, article_length);       /* keep the file's own spelling */
            moved[article_length] = ' ';
            memcpy(moved + article_length + 1, name, front_length);
            strcpy(moved + article_length + 1 + front_length, after);
            strcpy(name, moved);
            return;
        }
    }
}

/* "Ocarina of Time _redux_patch" -> "Ocarina of Time redux patch": every
   underscore becomes a space, and runs of spaces become one. */
static void underscores_to_spaces (char *name) {
    char *out = name;
    bool space = true;      /* true at the start too, so leading spaces go */

    for (const char *in = name; *in; in++) {
        char c = (*in == '_') ? ' ' : *in;
        if (c == ' ' && space) {
            continue;
        }
        space = (c == ' ');
        *out++ = c;
    }
    if (out > name && out[-1] == ' ') {
        out--;
    }
    *out = '\0';
}

/* Which bracket groups strip_tags() drops. */
typedef enum {
    TAGS_MARKS,     /* the good-dump marks and revision numbers (Hide Game Extensions) */
    TAGS_SQUARE,    /* those and every [...] group, region tags kept (a game's versions) */
    TAGS_ALL,       /* every (...) and [...] group (Hide Region Tags) */
} tags_t;

/* "[!]", "(!)", "(V1.1)", "[v1.0]", "(Rev 1)", "(Rev A)": the group's inside. */
static bool is_mark (const char *inside, size_t length) {
    if (length == 1 && inside[0] == '!') {
        return true;
    }
    if (length >= 2 && (inside[0] == 'V' || inside[0] == 'v') && inside[1] >= '0' && inside[1] <= '9') {
        return true;
    }
    return length >= 4 && strncasecmp(inside, "Rev", 3) == 0 && (inside[3] == ' ' || (inside[3] >= '0' && inside[3] <= '9'));
}

/* "Name (U) (V1.2) [!]" -> "Name (U)" (TAGS_MARKS) or "Name" (TAGS_ALL). */
static void strip_tags (char *name, tags_t which) {
    char kept[NAME_LENGTH];
    size_t length = 0;

    for (const char *c = name; *c; c++) {
        if (*c == '(' || *c == '[') {
            const char *close = strchr(c, (*c == '(') ? ')' : ']');
            bool drop = close && ((which == TAGS_ALL) || (which == TAGS_SQUARE && *c == '[')
                || is_mark(c + 1, (size_t) (close - c - 1)));
            if (drop) {
                c = close; /* skip the whole group */
                continue;
            }
        }
        /* Don't leave two spaces where a group was cut out. */
        if (*c == ' ' && (length == 0 || kept[length - 1] == ' ')) {
            continue;
        }
        kept[length++] = *c;
    }
    while (length > 0 && kept[length - 1] == ' ') {
        length--;
    }
    kept[length] = '\0';

    /* A name that was nothing but tags stays as it is. */
    if (length > 0) {
        strcpy(name, kept);
    }
}

/* The tidied name; `versions` keeps the region tags even with Hide Region
   Tags on, for a game's list of versions, where they tell the copies apart. */
static const char *tidy_name (const char *filename, bool versions) {
    filename = entry_file_name(filename); // the Games tab's names carry their folder in front
    const char *own = versions ? NULL : hack_games_name(filename);
    if (own) {
        return own;     /* a hack set up in the Companion, by the name it was given */
    }

    bool hide_extension = features_enabled(FEATURE_HIDE_EXTENSIONS);
    bool tidy = features_enabled(FEATURE_TIDY_TITLES);
    bool hide_tags = features_enabled(FEATURE_HIDE_TAGS);
    if (!hide_extension && !tidy && !hide_tags) {
        return filename;
    }

    strncpy(shown, filename, sizeof(shown) - 1);
    shown[sizeof(shown) - 1] = '\0';

    /* Set the extension aside while the title is tidied. */
    char extension[16] = "";
    char *dot = strrchr(shown, '.');
    if (dot && dot != shown && strlen(dot) < sizeof(extension)) {
        strcpy(extension, dot);
        *dot = '\0';
    }

    if (hide_tags) {
        strip_tags(shown, versions ? TAGS_SQUARE : TAGS_ALL);
    } else if (hide_extension) {
        strip_tags(shown, TAGS_MARKS);  /* Hide Game Extensions takes the [!] marks and revisions too */
    }

    if (tidy) {
        article_to_front(shown);
        underscores_to_spaces(shown);
    }

    if (!hide_extension && (strlen(shown) + strlen(extension) < sizeof(shown))) {
        strcat(shown, extension);
    }

    return shown;
}

const char *display_name (const entry_t *entry) {
    if (!entry || !entry->name) {
        return "";
    }
    if (!is_game(entry)) {
        return entry->name;
    }
    return display_name_file(entry->name);
}

const char *display_name_info (const char *filename) {
    if (!filename) {
        return "";
    }
    return show_real ? filename : display_name_file(filename);
}

void display_name_toggle_real (menu_t *menu, void *arg) {
    (void) menu;
    (void) arg;
    show_real = !show_real;
}

const char *display_name_file (const char *filename) {
    return filename ? tidy_name(filename, false) : "";
}

const char *display_name_version (const char *filename) {
    return filename ? tidy_name(filename, true) : "";
}
