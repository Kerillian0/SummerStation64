/* The retro compatibility list reader (src/menu/retro_compat_parse.c):
   reading lines, tidying names, finding files by name and region.
   Run by tests/run.sh. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "retro_compat_parse.h"

static int checks = 0, failed = 0;

#define CHECK(cond) do { checks++; if (!(cond)) { failed++; printf("FAILED line %d: %s\n", __LINE__, #cond); } } while (0)

static void key_is (const char *name, bool file_name, const char *want) {
    char key[256];
    compat_key(name, file_name, key, sizeof(key));
    checks++;
    if (strcmp(key, want)) {
        failed++;
        printf("FAILED: key of \"%s\" is \"%s\", not \"%s\"\n", name, key, want);
    }
}

static compat_list_t read_list (const char *text) {
    compat_list_t list;
    char *copy = strdup(text);
    CHECK(compat_list_parse(&list, copy));
    return list;
}

int main (void) {
    /* Tidying names. */
    key_is("Super Mario World (USA).sfc", true, "supermarioworld");
    key_is("Legend of Zelda, The - A Link to the Past (USA).sfc", true, "legendofzeldaalinktothepast");
    key_is("The Legend of Zelda: A Link to the Past", false, "legendofzeldaalinktothepast");
    key_is("Super_Mario_Bros._3 (U) [!].nes", true, "supermariobros3");
    key_is("Super Mario Bros. 3", false, "supermariobros3");
    key_is("Pok\xC3\xA9mon - Red Version (USA, Europe).gb", true, "pokemonredversion");
    key_is("Pokemon - Red Version", false, "pokemonredversion");
    key_is("Ren & Stimpy Show, The - Buckeroo$! (USA).nes", true, "renandstimpyshowbuckeroo");
    key_is("Dr. Mario (Japan, USA).nes", true, "drmario");
    key_is("Dr. Mario", false, "drmario");                          /* a list title keeps its "." part */
    key_is("Adventure Island II (USA).nes", true, "adventureislandii");
    key_is("Wario Land - Super Mario Land 3 (World).gb", true, "warioland" "supermarioland3");
    key_is("", true, "");

    /* Regions from the tags. */
    CHECK(compat_region_of("Super Mario World (USA).sfc") == COMPAT_REGION_USA);
    CHECK(compat_region_of("Super Mario World (USA, Europe).sfc") == COMPAT_REGION_USA);
    CHECK(compat_region_of("Super Mario World (Europe) (Rev 1).sfc") == COMPAT_REGION_EUROPE);
    CHECK(compat_region_of("Super Mario World (J).sfc") == COMPAT_REGION_JAPAN);
    CHECK(compat_region_of("Super Mario World (Rev 1) (Japan).sfc") == COMPAT_REGION_JAPAN);
    CHECK(compat_region_of("Super Mario World.sfc") == COMPAT_REGION_ANY);
    CHECK(compat_region_of("Wario Land (World).gb") == COMPAT_REGION_ANY);

    /* Reading a list: comments, blanks, short lines, unknown statuses and regions. */
    compat_list_t list = read_list(
        "# SummerStation64 retro compatibility: SNES (sodium64)\n"
        "# title | status | note | region | tested with | tested on | by\n"
        "\n"
        "Super Mario World | works | | | sodium64 2026-11 | N64 NTSC | Kerillian0\r\n"
        "Star Fox | broken | SuperFX not supported | | sodium64 2026-11 | N64 NTSC | Kerillian0\n"
        "Donkey Kong Country | issues | slowdown in some levels | Europe | sodium64 2026-11 | N64 PAL | someone\n"
        "Donkey Kong Country | works | | USA | sodium64 2026-11 | N64 NTSC | someone\n"
        "Legend of Zelda, The - A Link to the Past|works\n"
        "F-Zero | maybe | | | | |\n"
        "Pilotwings | works | | Moon | | |\n"
        " | works | no title | | | |\n");
    CHECK(list.count == 5);

    const compat_row_t *row = compat_list_find(&list, "SNES/Super Mario World (USA).sfc");
    CHECK(row && row->status == COMPAT_WORKS && !strcmp(row->title, "Super Mario World")
          && !strcmp(row->tested_with, "sodium64 2026-11") && !strcmp(row->tested_on, "N64 NTSC") && !strcmp(row->by, "Kerillian0")
          && !strcmp(row->note, ""));
    row = compat_list_find(&list, "Star Fox (USA) (Rev 2).sfc");
    CHECK(row && row->status == COMPAT_BROKEN && !strcmp(row->note, "SuperFX not supported"));
    row = compat_list_find(&list, "Donkey Kong Country (Europe).sfc");
    CHECK(row && row->status == COMPAT_ISSUES);
    row = compat_list_find(&list, "Donkey Kong Country (USA) (Rev 2).sfc");
    CHECK(row && row->status == COMPAT_WORKS);
    row = compat_list_find(&list, "Donkey Kong Country (Japan).sfc");     /* only other regions' rows */
    CHECK(row == NULL);
    row = compat_list_find(&list, "Donkey Kong Country.sfc");             /* no tag: the title's first row */
    CHECK(row && row->region == COMPAT_REGION_EUROPE);
    row = compat_list_find(&list, "Zelda/Legend of Zelda, The - A Link to the Past (USA).smc");
    CHECK(row && row->status == COMPAT_WORKS && !strcmp(row->note, "") && !strcmp(row->by, ""));
    CHECK(compat_list_find(&list, "F-Zero (USA).sfc") == NULL);            /* "maybe" was skipped */
    CHECK(compat_list_find(&list, "Pilotwings (USA).sfc") == NULL);        /* an unknown region was skipped */
    CHECK(compat_list_find(&list, "Tetris (World).gb") == NULL);
    CHECK(compat_list_find(&list, "") == NULL);
    compat_list_free(&list);
    CHECK(list.count == 0 && list.rows == NULL);

    /* A title's region row before its every-region row, whatever the order in the file. */
    list = read_list("Contra | works | | | | |\nContra | broken | crashes on stage 2 | Japan | | |\n");
    row = compat_list_find(&list, "Contra (Japan).nes");
    CHECK(row && row->status == COMPAT_BROKEN);
    row = compat_list_find(&list, "Contra (USA).nes");
    CHECK(row && row->status == COMPAT_WORKS);
    compat_list_free(&list);

    /* Empty lists and nothing found in them. */
    list = read_list("# only a header\n");
    CHECK(list.count == 0);
    CHECK(compat_list_find(&list, "Contra (USA).nes") == NULL);
    compat_list_free(&list);
    CHECK(compat_list_find(NULL, "Contra (USA).nes") == NULL);

    /* Many rows: each one found (the sort and the search). */
    char *big = malloc(64 * 1000);
    big[0] = '\0';
    for (int i = 999; i >= 0; i--) {
        char line[64];
        snprintf(line, sizeof(line), "Game %d | %s\n", i, (i % 3 == 0) ? "works" : (i % 3 == 1) ? "issues" : "broken");
        strcat(big, line);
    }
    compat_list_parse(&list, big);
    CHECK(list.count == 1000);
    int found = 0;
    for (int i = 0; i < 1000; i++) {
        char name[64];
        snprintf(name, sizeof(name), "Game %d (USA).nes", i);
        row = compat_list_find(&list, name);
        found += (row && row->status == ((i % 3 == 0) ? COMPAT_WORKS : (i % 3 == 1) ? COMPAT_ISSUES : COMPAT_BROKEN));
    }
    CHECK(found == 1000);
    compat_list_free(&list);

    CHECK(!strcmp(compat_status_name(COMPAT_WORKS), "Works") && !strcmp(compat_status_name(COMPAT_UNTESTED), ""));

    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
