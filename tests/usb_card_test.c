/* The PC tool's card code (pc/n64usb/card.c) against the menu's own USB
   commands (src/menu/usb_comm.c), joined by a pretend cable. The "card" is a
   folder. The cable can lose messages, or be cut after any number of them:
   whatever happens, a whole menu file must be left on the card. */

#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>

#include "fatfs/ff.h"
#include "menu_stub.h"
#include "usb.h"
#undef DIR
#include "../pc/n64usb/card.h"

static int checks, failed;
#define CHECK(what, ok) do { checks++; if (!(ok)) { failed++; printf("FAIL: %s (line %d)\n", what, __LINE__); } } while (0)

/* ---- the card, in a folder ---- */
static char top[512];
static int card_full_after = -1;    /* bytes that still fit, or -1 */

static const char *real (const char *path) {
    static char out[2][1200];
    static int turn;
    turn ^= 1;
    snprintf(out[turn], sizeof(out[turn]), "%s/%s", top, path);
    return out[turn];
}
static FRESULT why (void) {
    return errno == ENOENT ? FR_NO_FILE : errno == EEXIST ? FR_EXIST : FR_DENIED;
}
FRESULT f_open (FIL *f, const char *path, int mode) {
    f->f = fopen(real(path), !(mode & FA_WRITE) ? "rb" : (mode & FA_CREATE_ALWAYS) ? "w+b" : "r+b");
    return f->f ? FR_OK : why();
}
FRESULT f_close (FIL *f) { return fclose(f->f) ? FR_DISK_ERR : FR_OK; }
FRESULT f_lseek (FIL *f, uint64_t at) { return fseek(f->f, (long) at, SEEK_SET) ? FR_DISK_ERR : FR_OK; }
FRESULT f_read (FIL *f, void *data, UINT n, UINT *got) { *got = (UINT) fread(data, 1, n, f->f); return FR_OK; }
FRESULT f_write (FIL *f, const void *data, UINT n, UINT *put) {
    if (card_full_after >= 0 && n > (UINT) card_full_after) n = (UINT) card_full_after;
    if (card_full_after >= 0) card_full_after -= (int) n;
    *put = (UINT) fwrite(data, 1, n, f->f);
    return FR_OK;
}
static void fill (FILINFO *info, const char *name, const struct stat *s) {
    memset(info, 0, sizeof(*info));
    info->fsize = S_ISDIR(s->st_mode) ? 0 : (uint64_t) s->st_size;
    info->fattrib = S_ISDIR(s->st_mode) ? 0x10 : 0x20;
    snprintf(info->fname, sizeof(info->fname), "%s", name);
}
FRESULT f_stat (const char *path, FILINFO *info) {
    struct stat s;
    if (stat(real(path), &s)) return why();
    fill(info, strrchr(path, '/') + 1, &s);
    return FR_OK;
}
FRESULT f_unlink (const char *path) { return remove(real(path)) ? why() : FR_OK; }
FRESULT f_rename (const char *from, const char *to) {
    if (access(real(to), F_OK) == 0) return FR_EXIST;   /* unlike the PC's rename() */
    return rename(real(from), real(to)) ? why() : FR_OK;
}
FRESULT f_mkdir (const char *path) { return mkdir(real(path), 0777) ? why() : FR_OK; }
FRESULT f_opendir (DIR_STUB *d, const char *path) {
    snprintf(d->path, sizeof(d->path), "%s", path);
    d->d = opendir(real(path));
    return d->d ? FR_OK : FR_NO_PATH;
}
FRESULT f_readdir (DIR_STUB *d, FILINFO *info) {
    struct dirent *e;
    info->fname[0] = '\0';
    while ((e = readdir(d->d)) != NULL) {
        struct stat s;
        char full[1500];
        if (e->d_name[0] == '.') continue;
        snprintf(full, sizeof(full), "%s/%s", d->path, e->d_name);
        if (stat(real(full), &s)) return FR_DISK_ERR;
        fill(info, e->d_name, &s);
        break;
    }
    return FR_OK;
}
FRESULT f_closedir (DIR_STUB *d) { closedir(d->d); return FR_OK; }
FRESULT f_getfree (const char *path, DWORD *clusters, FATFS **fs) {
    static FATFS f = { .csize = 64, .n_fatent = 1002 };
    (void) path; *clusters = 500; *fs = &f;
    return FR_OK;
}

/* ---- the rest of the menu ---- */
static menu_t menu;
static int forgotten;
void sound_deinit (void) { }
void folder_index_forget (void) { forgotten++; }
struct path_s { char text[1200]; };
path_t *path_init (const char *prefix, char *path) { (void) prefix; path_t *p = malloc(sizeof(*p)); snprintf(p->text, sizeof(p->text), "%s", real(path)); return p; }
char *path_get (path_t *path) { return path->text; }
void path_free (path_t *path) { free(path); }

/* ---- the cable ---- */
typedef struct packet { struct packet *next; int type; uint32_t length; uint8_t data[]; } packet_t;
static packet_t *to_pc, **to_pc_end = &to_pc;
static uint8_t *in;
static uint32_t in_length, in_at;
static int in_type;

static int messages;            /* sent by the PC so far */
static int lose_request_every, lose_answer_every;
static int cut_after = -1;      /* the cable comes out after this many messages */
static bool cut_before_work;    /* ... and the last one never reaches the menu */
static bool chatter;            /* the menu logs while it works */
static bool old_menu;
static int late_answers;        /* answers held back until the next request */
static packet_t *held;

uint32_t usb_poll (void) { return in_at < in_length ? ((uint32_t) in_type << 24) | (in_length - in_at) : 0; }
void usb_read (void *buffer, int size) {
    uint32_t left = in_length - in_at, n = (uint32_t) size > left ? left : (uint32_t) size;
    memcpy(buffer, in + in_at, n);
    in_at += n;
}
void usb_purge (void) { in_at = in_length; }
static void queue (int type, const void *data, uint32_t size) {
    packet_t *p = malloc(sizeof(*p) + size);
    *p = (packet_t) { .type = type, .length = size };
    memcpy(p->data, data, size);
    *to_pc_end = p;
    to_pc_end = &p->next;
}
char usb_write (int type, const void *data, int size) {
    if (in_at < in_length) return 0;    /* as the real one: nothing goes out while there is input */
    if (chatter) queue(DATATYPE_TEXT, "stats: a line of the log\n", 25);
    queue(type, data, (uint32_t) size);
    return 1;
}
static void drop_all (void) {
    while (to_pc) { packet_t *p = to_pc; to_pc = p->next; free(p); }
    to_pc_end = &to_pc;
}
static bool cable_send (int type, const void *data, uint32_t length) {
    if (cut_after >= 0 && messages >= cut_after) return false;
    messages++;
    if (cut_after >= 0 && messages == cut_after && cut_before_work) return true;
    if (lose_request_every && messages % lose_request_every == 0) return true;
    if (old_menu) { queue(DATATYPE_TEXT, "Unknown command\n", 16); return true; }
    free(in);
    in = malloc(length);
    memcpy(in, data, length);
    in_type = type; in_length = length; in_at = 0;
    if (held) { *to_pc_end = held; while (*to_pc_end) to_pc_end = &(*to_pc_end)->next; held = NULL; }
    packet_t **mine = to_pc_end;
    usb_comm_poll(&menu);
    if (late_answers > 0) { late_answers--; held = *mine; *mine = NULL; to_pc_end = mine; }
    if (lose_answer_every && messages % lose_answer_every == 0) drop_all();
    return true;
}
static int cable_receive (int *type, void *data, uint32_t room, uint32_t *length, int timeout_ms) {
    (void) timeout_ms;
    if (cut_after >= 0 && messages >= cut_after) { drop_all(); return -1; }
    if (!to_pc) return 0;
    packet_t *p = to_pc;
    to_pc = p->next;
    if (!to_pc) to_pc_end = &to_pc;
    if (p->length > room) { free(p); return -1; }
    *type = p->type; *length = p->length;
    memcpy(data, p->data, p->length);
    free(p);
    return 1;
}
static int logged;
static void cable_log (const char *text, uint32_t length) { (void) text; (void) length; logged++; }

static void cable_well (void) {
    drop_all();
    messages = lose_request_every = lose_answer_every = late_answers = 0;
    cut_after = -1; cut_before_work = chatter = old_menu = false; card_full_after = -1;
}

/* ---- helpers ---- */
static uint8_t *made (uint32_t size, unsigned int seed) {
    uint8_t *d = malloc(size + 1);
    for (uint32_t i = 0; i < size; i++) { seed = seed * 1103515245u + 12345u; d[i] = (uint8_t) (seed >> 16); }
    return d;
}
static void put (const char *path, const uint8_t *data, uint32_t size) {
    FILE *f = fopen(real(path), "wb");
    fwrite(data, 1, size, f);
    fclose(f);
}
static bool holds (const char *path, const uint8_t *data, uint32_t size) {
    FILE *f = fopen(real(path), "rb");
    if (!f) return false;
    uint8_t *d = malloc(size + 1);
    size_t got = fread(d, 1, size + 1, f);
    fclose(f);
    bool same = (got == size) && memcmp(d, data, size) == 0;
    free(d);
    return same;
}
static void gone (const char *path) { remove(real(path)); }
static void quiet (const char *text) { (void) text; }

/* `usb_card_test <folder> serve`: be the cart and the menu, for the Companion's
   USB code (tests/companion_usb_test.js). Its bytes come in on stdin, ours go out on stdout. */
static uint32_t get32 (const uint8_t *p) { return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | p[3]; }
static void message_out (const char *kind, char id, const uint8_t *info, const void *data, uint32_t length) {
    uint32_t size = length + (info ? 4 : 0);
    uint8_t head[8] = { kind[0], kind[1], kind[2], (uint8_t) id, size >> 24, size >> 16, size >> 8, size };
    fwrite(head, 1, sizeof(head), stdout);
    if (info) fwrite(info, 1, 4, stdout);
    fwrite(data, 1, length, stdout);
}
static int serve (void) {
    static uint8_t data[1 << 20];
    uint8_t head[12];
    while (fread(head, 1, sizeof(head), stdin) == sizeof(head)) {
        uint32_t type = get32(head + 4), length = get32(head + 8);
        if (memcmp(head, "CMD", 3) != 0) return 1;
        if (head[3] == 'v') {
            message_out("CMP", 'v', NULL, "SCv2", 4);
        } else if (head[3] == 'U' && length <= sizeof(data) && fread(data, 1, length, stdin) == length) {
            cable_send((int) type, data, length);
            for (packet_t *p = to_pc; p; p = p->next) {
                uint8_t info[4] = { (uint8_t) p->type, p->length >> 16, p->length >> 8, p->length };
                message_out("PKT", 'U', info, p->data, p->length);
            }
            drop_all();
        } else {
            return 1;
        }
        fflush(stdout);
    }
    return 0;
}

int main (int argc, char **argv) {
    if (argc == 3 && strcmp(argv[2], "serve") == 0) {
        boot_params_t boot_too;
        menu.boot_params = &boot_too;
        chatter = true;
        snprintf(top, sizeof(top), "%s", argv[1]);
        return serve();
    }
    if (argc != 2) return 2;
    snprintf(top, sizeof(top), "%s/usb-card", argv[1]);
    mkdir(top, 0777);
    mkdir(real("/menu"), 0777);
    boot_params_t boot;
    menu.boot_params = &boot;
    card_link_t link = { cable_send, cable_receive, cable_log, 1000 };
    card_use(&link);

    enum { OLD = 300001, NEW = 400003 };
    uint8_t *old = made(OLD, 1), *new = made(NEW, 2), *back;
    uint64_t size;
    card_entry_t entry, *list;
    int count;

    /* plain copies, of sizes around a piece's */
    static const uint32_t sizes[] = { 0, 1, 4095, 4096, 65535, 65536, 65537, 131072, 300001 };
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        CHECK("write", card_write("/menu/a file.bin", old, sizes[i], NULL, NULL) == CARD_OK);
        CHECK("on the card", holds("/menu/a file.bin", old, sizes[i]));
        CHECK("read", card_read("/menu/a file.bin", &back, &size, NULL) == CARD_OK && size == sizes[i] && memcmp(back, old, size) == 0);
        free(back);
    }
    CHECK("the folder notes are dropped", forgotten > 0);
    CHECK("stat", card_stat("/menu/a file.bin", &entry) == CARD_OK && entry.size == OLD && !entry.folder && strcmp(entry.name, "a file.bin") == 0);
    CHECK("stat of a folder", card_stat("/menu", &entry) == CARD_OK && entry.folder);
    CHECK("no such file", card_read("/menu/none", &back, &size, NULL) == CARD_NO_FILE);
    CHECK("no such folder", card_list("/nowhere", &list, &count) == CARD_NO_PATH);

    /* a long folder, over many packets */
    mkdir(real("/many"), 0777);
    for (int i = 0; i < 300; i++) {
        char name[64];
        snprintf(name, sizeof(name), "/many/shot %03d with a longish name.png", i);
        put(name, old, (uint32_t) i);
    }
    CHECK("list", card_list("/many", &list, &count) == CARD_OK && count == 300);
    uint64_t sum = 0;
    for (int i = 0; i < count; i++) sum += list[i].size;
    CHECK("list sizes", sum == 299 * 300 / 2);
    free(list);

    /* a folder with things in it is never deleted */
    CHECK("full folder kept", card_delete("/many") == 7 && access(real("/many/shot 000 with a longish name.png"), F_OK) == 0);
    CHECK("top of the card kept", card_delete("/") > 0 && access(real("/menu"), F_OK) == 0);

    /* an open zip locks the card */
    menu.browser.archive = true;
    CHECK("zip open", card_write("/menu/b", old, 10, NULL, NULL) == 16);
    menu.browser.archive = false;

    /* the log mixed in, and lost and late messages */
    for (int kind = 0; kind < 4; kind++) {
        cable_well();
        chatter = true;
        if (kind == 1) lose_request_every = 3;
        if (kind == 2) lose_answer_every = 3;
        put(CARD_MENU, old, OLD); gone(CARD_NEW_MENU); gone(CARD_OLD_MENU);
        if (kind == 3) late_answers = 1;
        CHECK("build with a bad cable", card_send_build(new, NEW, quiet, NULL) == CARD_OK);
        CHECK("new menu in place", holds(CARD_MENU, new, NEW));
        CHECK("old menu kept", holds(CARD_OLD_MENU, old, OLD));
        CHECK("no leftover", access(real(CARD_NEW_MENU), F_OK) != 0);
        if (kind == 3) late_answers = 1;
        CHECK("read with a bad cable", card_read(CARD_MENU, &back, &size, NULL) == CARD_OK && size == NEW && memcmp(back, new, NEW) == 0);
        free(back);
    }
    CHECK("the log came through", logged > 0);

    /* again over an older spare, and onto a card with no menu */
    cable_well();
    CHECK("second build", card_send_build(old, OLD, quiet, NULL) == CARD_OK && holds(CARD_MENU, old, OLD) && holds(CARD_OLD_MENU, new, NEW));
    gone(CARD_MENU);
    CHECK("no menu before", card_send_build(new, NEW, quiet, NULL) == CARD_OK && holds(CARD_MENU, new, NEW));

    /* a menu without the commands, and a full card */
    put(CARD_MENU, old, OLD); gone(CARD_NEW_MENU); gone(CARD_OLD_MENU);
    old_menu = true;
    CHECK("too old", card_send_build(new, NEW, quiet, NULL) == CARD_TOO_OLD && holds(CARD_MENU, old, OLD));
    cable_well();
    card_full_after = 200000;
    CHECK("full card", card_send_build(new, NEW, quiet, NULL) == 7 && holds(CARD_MENU, old, OLD));
    CHECK("full card tidied", access(real(CARD_NEW_MENU), F_OK) != 0);

    /* the cable cut after every message of a send */
    cable_well();
    put(CARD_MENU, old, OLD); gone(CARD_NEW_MENU); gone(CARD_OLD_MENU);
    CHECK("whole send", card_send_build(new, NEW, quiet, NULL) == CARD_OK);
    int whole = messages, moments = 0;
    for (int cut = 0; cut <= whole; cut++) {
        for (int before = 0; before < 2; before++) {
            cable_well();
            put(CARD_MENU, old, OLD); gone(CARD_NEW_MENU); gone(CARD_OLD_MENU);
            cut_after = cut; cut_before_work = before;
            card_send_build(new, NEW, quiet, NULL);
            bool in_place = holds(CARD_MENU, old, OLD) || holds(CARD_MENU, new, NEW);
            bool aside = holds(CARD_OLD_MENU, old, OLD) && holds(CARD_NEW_MENU, new, NEW) && access(real(CARD_MENU), F_OK) != 0;
            CHECK("cable cut: a whole menu is left", in_place || aside);
            moments += aside;
        }
    }
    CHECK("only between the two renames is no menu in place", moments <= 2);

    free(old); free(new);
    printf("%d messages for a build; %d checks, %d failed\n", whole, checks, failed);
    return failed ? 1 : 0;
}
