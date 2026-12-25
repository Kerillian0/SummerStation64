/**
 * @file folder_index.c
 * @brief Reads the start of a file on the SD card without searching its folder.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <libdragon.h>
#include <fatfs/ff.h>
#include <fatfs/diskio.h>

#include "folder_index.h"
#include "utils/fs.h"

#define FOLDERS         (24)        /* the folders kept at once: the Games tab mixes up to 17 and their subfolders (12 bytes a file each, only for folders read) */
#define MOST_FILES      (8192)      /* a folder with more is indexed up to here */
#define SECTOR          (512)
#define MOST_BYTES      (4096)      /* rom_info's header with the boot code */

typedef struct {
    uint32_t hash;      /* of the file's name */
    uint32_t cluster;   /* where it starts on the card, 0 if not known */
    uint32_t size;
} spot_t;

typedef struct {
    uint32_t hash;      /* of the folder's path, 0 for an unused slot */
    FATFS *fs;
    WORD fs_id;
    spot_t *spots;      /* sorted by hash */
    int count;
    uint32_t used;      /* when it was last asked for */
    bool complete;      /* read to its end: a name not in it isn't in the folder */
    bool checked;       /* its first read matched the file opened by name */
} folder_t;

static folder_t folders[FOLDERS];

static uint32_t hash_of (const char *s, size_t length) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char) s[i];
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';     /* the card's file names ignore case */
        }
        h = (h ^ c) * 16777619u;
    }
    return h ? h : 1;
}

static uint16_t word_at (const BYTE *p) {
    return (uint16_t) (p[0] | (p[1] << 8));
}

static uint32_t dword_at (const BYTE *p) {
    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

/* A FAT entry's short name ("GAME~1  Z64") as FatFs writes it ("GAME~1.Z64"). */
static void short_name (const BYTE *entry, char *out) {
    int n = 0;
    for (int i = 0; i < 8 && entry[i] != ' '; i++) {
        out[n++] = (char) ((i == 0 && entry[0] == 0x05) ? 0xE5 : entry[i]);
    }
    if (entry[8] != ' ') {
        out[n++] = '.';
        for (int i = 8; i < 11 && entry[i] != ' '; i++) {
            out[n++] = (char) entry[i];
        }
    }
    out[n] = '\0';
}

/* Where the file f_readdir() just gave starts, or 0 when that can't be told for sure.
   FAT: the file's short entry is still in the file system's window, just
   before where the folder now points (or at it, at the folder's end).
   exFAT: its entries are still in the file system's entry buffer. */
static uint32_t cluster_of (DIR *dir, const FILINFO *info) {
    FATFS *fs = dir->obj.fs;
    if (fs->fs_type == FS_EXFAT) {
        const BYTE *set = fs->dirbuf;
        if (!set || set[0] != 0x85 || set[32] != 0xC0) {
            return 0;
        }
        uint32_t low = dword_at(set + 32 + 24), high = dword_at(set + 32 + 28);
        if (high != 0 || low != (uint32_t) info->fsize) {
            return 0;
        }
        return dword_at(set + 32 + 20);
    }
    uint32_t places[2] = { (dir->dptr - 32) % SECTOR, dir->dptr % SECTOR };
    for (int i = (dir->dptr >= 32) ? 0 : 1; i < 2; i++) {
        const BYTE *entry = fs->win + places[i];
        if (entry[0] == 0x00 || entry[0] == 0xE5 || (entry[11] & 0x3F) == 0x0F) {
            continue;   /* empty, deleted or a long-name piece */
        }
        if ((entry[11] & 0x37) != (info->fattrib & 0x37) || dword_at(entry + 28) != (uint32_t) info->fsize) {
            continue;
        }
        char name[13];
        short_name(entry, name);
        const char *want = info->altname[0] ? info->altname : info->fname;
        if (strcasecmp(name, want) != 0) {
            continue;
        }
        uint32_t cluster = word_at(entry + 26);
        if (fs->fs_type == FS_FAT32) {
            cluster |= (uint32_t) word_at(entry + 20) << 16;
        }
        return cluster;
    }
    return 0;
}

static int by_hash (const void *a, const void *b) {
    uint32_t x = ((const spot_t *) a)->hash, y = ((const spot_t *) b)->hash;
    return (x < y) ? -1 : (x > y);
}

static void folder_free (folder_t *f) {
    free(f->spots);
    memset(f, 0, sizeof(*f));
}

/* Read a folder once, noting where each file starts. */
static bool folder_read (folder_t *f, const char *folder, uint32_t hash) {
    uint32_t began = get_ticks_ms();
    DIR dir;
    if (f_opendir(&dir, strip_fs_prefix((char *) folder)) != FR_OK) {
        return false;
    }
    f->hash = hash;
    f->fs = dir.obj.fs;
    f->fs_id = dir.obj.fs->id;
    int room = 0, unknown = 0;
    FILINFO info;
    while (f_readdir(&dir, &info) == FR_OK) {
        if (!info.fname[0]) {
            f->complete = true;
            break;
        }
        if (f->count == MOST_FILES) {
            break;
        }
        if (info.fattrib & AM_DIR) {
            continue;
        }
        if (f->count == room) {
            int more = room ? room * 2 : 32;
            spot_t *grown = realloc(f->spots, more * sizeof(spot_t));
            if (!grown) {
                break;  /* the files so far are still indexed */
            }
            f->spots = grown;
            room = more;
        }
        spot_t *s = &f->spots[f->count++];
        s->hash = hash_of(info.fname, strlen(info.fname));
        s->cluster = cluster_of(&dir, &info);
        s->size = (uint32_t) info.fsize;
        unknown += (s->cluster < 2);
    }
    f_closedir(&dir);
    if (f->count > 0 && f->count < room) {      /* only what the files need: a card with a folder a game keeps 24 of these */
        spot_t *trimmed = realloc(f->spots, f->count * sizeof(spot_t));
        if (trimmed) {
            f->spots = trimmed;
        }
    }
    qsort(f->spots, f->count, sizeof(spot_t), by_hash);
    for (int i = 1; i < f->count; i++) {
        if (f->spots[i].hash == f->spots[i - 1].hash) {
            f->spots[i].cluster = f->spots[i - 1].cluster = 0;  /* two names, one hash: open those by name */
        }
    }
    debugf("folder index: %s, %d files in %d ms (%d not placed)\n", folder, f->count, (int) (get_ticks_ms() - began), unknown);
    return true;
}

static folder_t *folder_for (const char *folder, size_t length) {
    static uint32_t clock = 0;
    uint32_t hash = hash_of(folder, length);
    folder_t *oldest = &folders[0];
    for (int i = 0; i < FOLDERS; i++) {
        if (folders[i].hash == hash) {
            folders[i].used = ++clock;
            return &folders[i];
        }
        if (folders[i].used < oldest->used) {
            oldest = &folders[i];
        }
    }
    folder_free(oldest);
    char path[256];
    if (length >= sizeof(path)) {
        return NULL;
    }
    memcpy(path, folder, length);
    path[length] = '\0';
    if (!folder_read(oldest, path, hash)) {
        folder_free(oldest);
        return NULL;
    }
    oldest->used = ++clock;
    return oldest;
}

/* How much of a file's path is its folder: "sd:/" for the top of the card. */
static size_t folder_part (const char *path, const char *slash) {
    return (slash == path + 3) ? 4 : (size_t) (slash - path);
}

bool folder_index_missing (const char *path) {
    const char *slash = strrchr(path, '/');
    if (!slash || strncmp(path, "sd:/", 4) != 0) {
        return false;
    }
    const char *name = slash + 1;
    for (const char *c = name; *c; c++) {
        if ((unsigned char) *c >= 0x80 || *c == '~') {
            return false;   /* accents, or perhaps a file's short name: the card's own search decides */
        }
    }
    folder_t *f = folder_for(path, folder_part(path, slash));
    if (!f || !f->complete || f->fs->fs_type == 0 || f->fs->id != f->fs_id) {
        return false;
    }
    spot_t want = { .hash = hash_of(name, strlen(name)) };
    return f->count == 0 || !bsearch(&want, f->spots, f->count, sizeof(spot_t), by_hash);
}

void folder_index_changed (const char *path) {
    const char *slash = strrchr(path, '/');
    if (!slash || strncmp(path, "sd:/", 4) != 0) {
        return;
    }
    uint32_t hash = hash_of(path, folder_part(path, slash));
    for (int i = 0; i < FOLDERS; i++) {
        if (folders[i].hash == hash) {
            folder_free(&folders[i]);
        }
    }
}

bool folder_index_read (const char *path, void *out, uint32_t bytes) {
    static uint8_t buffer[MOST_BYTES] __attribute__((aligned(16)));
    const char *slash = strrchr(path, '/');
    if (!slash || bytes == 0 || bytes > MOST_BYTES || strncmp(path, "sd:/", 4) != 0) {
        return false;
    }
    size_t folder_length = (slash == path + 3) ? 4 : (size_t) (slash - path);     /* "sd:/" for the top of the card */
    folder_t *f = folder_for(path, folder_length);
    if (!f || f->count == 0 || f->fs->fs_type == 0 || f->fs->id != f->fs_id) {
        return false;   /* not read, or the card was mounted again since */
    }
    const char *name = slash + 1;
    spot_t want = { .hash = hash_of(name, strlen(name)) };
    spot_t *s = bsearch(&want, f->spots, f->count, sizeof(spot_t), by_hash);
    if (!s || s->cluster < 2 || s->size < bytes) {
        return false;
    }
    FATFS *fs = f->fs;
    uint32_t sectors = (bytes + SECTOR - 1) / SECTOR;
    if (sectors > fs->csize || s->cluster - 2 >= fs->n_fatent - 2) {
        return false;   /* more than its first cluster, or not a place on this card */
    }
    LBA_t sector = fs->database + (LBA_t) (s->cluster - 2) * fs->csize;
    if (disk_read(fs->pdrv, buffer, sector, sectors) != RES_OK) {
        return false;
    }
    if (!f->checked) {
        /* The first read from a folder is checked against the file opened by
           name, once: if they ever differ, the folder is opened by name from then on. */
        uint32_t began = get_ticks_ms();
        FILE *file = fopen(path, "rb");
        bool same = file && fread(out, 1, bytes, file) == bytes && memcmp(out, buffer, bytes) == 0;
        if (file) {
            fclose(file);
        }
        if (!same) {
            debugf("folder index: CHECK FAILED for %s: its folder is read by name again\n", path);
            f->count = 0;
            f->complete = false;
            return false;
        }
        f->checked = true;
        debugf("folder index: checked %s (by name %d ms)\n", path, (int) (get_ticks_ms() - began));
    }
    memcpy(out, buffer, bytes);
    return true;
}

void folder_index_forget (void) {
    for (int i = 0; i < FOLDERS; i++) {
        folder_free(&folders[i]);
    }
}
