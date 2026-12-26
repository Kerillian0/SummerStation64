/* PC-side tests for Settings' help texts read from their file (src/menu/settings_help.c),
   with the real file made from settings_menu.c. Run with tests/run.sh. */

#include <stdio.h>
#include <string.h>

#include "settings_help.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("  FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

int main (void) {
    CHECK(strncmp(settings_help("Theme"), "The menu's colors", 17) == 0, "the first page's row: \"%.30s\"", settings_help("Theme"));
    CHECK(strcmp(settings_help("Background Music"), "Play music in the menu.") == 0, "a short one: \"%s\"", settings_help("Background Music"));
    CHECK(strstr(settings_help("Night From"), "ight") != NULL, "going back up the list");
    CHECK(strlen(settings_help("Video Output")) > 20, "a two-way choice (CHOICE)");
    CHECK(strchr(settings_help("Game Folders"), '"') != NULL, "quotes are kept");
    CHECK(strstr(settings_help("Game Folders"), "\\\"") == NULL, "without their backslash");
    CHECK(settings_help("No Such Row")[0] == '\0', "an unknown row has none");
    const char *again = settings_help("Theme");
    CHECK(again == settings_help("Theme") && again[0], "the same row twice");
    settings_help_forget();
    CHECK(strncmp(settings_help("Theme"), "The menu's colors", 17) == 0, "read again after Settings was left");
    settings_help_forget();
    printf("settings help file: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
