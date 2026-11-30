#include <libdragon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "card_themes.h"
#include "mix_match.h"
#include "safe_mode.h"
#include "theme_pack.h"
#include "utils/fs.h"

#define WAV64_HEADER_SIZE   (32)
#define LOUDEST_FREQUENCY   (44100)     /* the sound effects' channel plays up to this */
#define FONT_MAX_4MB        (128 * 1024)
#define EFFECT_MAX_4MB      (48 * 1024)     /* each button sound is kept in memory: about 0.7 s at 32 kHz */
#define EFFECT_MAX_8MB      (128 * 1024)
#define FONT_MAX_8MB        (1024 * 1024)
#define INTRO_MAX_4MB       (160 * 1024)    /* the intro tune, kept in memory while it plays: about 1.8 s of 22 kHz stereo */
#define RESIDENT_MAX        (512 * 1024 - 4096)     /* libdragon plays a sound kept in memory only up to 512 KB */
#define INTRO_MAX_8MB       (768 * 1024)    /* the longest intro (8 s) at 22 kHz stereo */

/* The wav64 reader stops the menu on a file it doesn't like, so look at the
   header first and only hand over files it will take. */
static bool sound_ok (const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    uint8_t h[WAV64_HEADER_SIZE];
    bool read_all = fread(h, 1, sizeof(h), f) == sizeof(h);
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    if (!read_all) {
        return false;
    }
    #define BE32(p) ((int32_t) (((uint32_t) (p)[0] << 24) | ((uint32_t) (p)[1] << 16) | ((uint32_t) (p)[2] << 8) | (p)[3]))
    int version = h[4], format = h[5], channels = h[6], bits = h[7];
    int32_t freq = BE32(h + 8), len = BE32(h + 12), loop_len = BE32(h + 16);
    uint32_t start = (uint32_t) BE32(h + 24), state = (uint32_t) BE32(h + 28);
    #undef BE32
    bool good = memcmp(h, "WV64", 4) == 0 && version == 10
        && (format == 0 || format == 1)                 /* raw, or VADPCM (the only packing the menu sets up) */
        && channels >= 1 && channels <= 2
        && (bits == 16 || (bits == 8 && format == 0))
        && freq >= 8000 && freq <= LOUDEST_FREQUENCY
        && len > 0 && loop_len >= 0 && loop_len <= len
        && start >= WAV64_HEADER_SIZE && (long) start < size;
    if (good && format == 0) {
        good = state == 0 && (long) start + (long) len * channels * (bits / 8) <= size;
    }
    if (!good) {
        debugf("theme pack: %s is not a sound the menu can play, using its own\n", path);
    }
    if (good && loop_len > 0 && strstr(path, "/music.wav64") == NULL) {
        debugf("theme pack: %s asks to loop (%d of %d samples); only music should\n", path, (int) loop_len, (int) len);
    }
    return good;
}

static bool overriding = false;     /* the Theme list is previewing another theme's sounds and font */
static char override_folder[160];   /* "" = none (the menu's own) */

void theme_pack_preview_folder (const char *folder) {
    overriding = true;
    snprintf(override_folder, sizeof(override_folder), "%s", folder ? folder : "");
}

void theme_pack_preview_end (void) {
    overriding = false;
}

/* The folder one kind of a theme's files come from: Mix and Match's
   choice, else the one previewed, else the card theme in use. */
static const char *pack_folder (mix_kind_t kind) {
    if (safe_mode_active()) {
        return NULL;
    }
    const char *fixed;
    if (mix_match_fixed(kind, &fixed)) {
        return fixed;
    }
    if (overriding) {
        return override_folder[0] ? override_folder : NULL;
    }
    return card_themes_folder();
}

const char *theme_pack_sound (const char *file_name, const char *rom_path) {
    static char path[4][160];   /* a few in use at once (the five effects are opened one after another) */
    static int turn = 0;
    const char *folder = pack_folder(mix_match_kind_of(file_name));
    if (!folder) {
        return rom_path;
    }
    char *out = path[turn];
    turn = (turn + 1) % 4;
    snprintf(out, sizeof(path[0]), "%s/%s", folder, file_name);
    if (!file_exists(out) || !sound_ok(out)) {
        return rom_path;
    }
    debugf("theme pack: %s\n", out);
    return out;
}

static long file_size (const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    return size;
}

/* Reading a sound from the card bit by bit while it plays held up frames
   by 50-90 ms and made it crunch (the owner's logs, 2026-10-28), so a
   theme's button sounds and intro tune are read into memory once, whole.
   Too large for this console: the menu's own (`rom_path`; NULL: none). */
static wav64_t *load_whole (const char *file_name, const char *rom_path, long most_4mb, long most_8mb) {
    const char *path = theme_pack_sound(file_name, rom_path ? rom_path : "");
    if (path[0] && strncmp(path, "rom:", 4) != 0) {
        long most = (get_memory_size() > 0x400000) ? most_8mb : most_4mb;
        long size = file_size(path);
        if (size > 0 && size <= most) {
            wav64_t *wav = wav64_load(path, &(wav64_loadparms_t) { .streaming_mode = WAV64_STREAMING_NONE });
            if (wav) {
                return wav;
            }
        }
        debugf("theme pack: %s left out (%ld bytes, at most %ld kept in memory here)\n", path, size, most);
        path = rom_path;
    }
    return path && path[0] ? wav64_load(path, NULL) : NULL;
}

wav64_t *theme_pack_effect (const char *file_name, const char *rom_path) {
    return load_whole(file_name, rom_path, EFFECT_MAX_4MB, EFFECT_MAX_8MB);
}

wav64_t *theme_pack_effect_own (const char *file_name) {
    return load_whole(file_name, NULL, EFFECT_MAX_4MB, EFFECT_MAX_8MB);
}

/* The intro tune. libdragon plays a sound kept whole in memory straight
   from there, but counts its place in a way that only reaches 512 KB: a
   7.3 s stereo tune (641 KB) went back to its start after 5.9 s (the
   owner's, 2026-10-28). So a card tune is read into memory here and handed
   to the mixer a piece at a time, which has no such limit. */
static wav64_t *intro_wav = NULL;   /* the menu's tune, or a compressed card one */
static uint8_t *intro_data = NULL;  /* or a plain card tune's samples */
static int intro_frame_bytes;
static waveform_t intro_wave;

static void intro_read (void *ctx, samplebuffer_t *sbuf, int wpos, int wlen, bool seeking) {
    (void) ctx;
    (void) seeking;
    while (wlen > 0) {
        int n = (wlen < SAMPLEBUFFER_MARGIN_UNITS) ? wlen : SAMPLEBUFFER_MARGIN_UNITS;
        uint8_t *out = samplebuffer_append(sbuf, n);
        int have = intro_wave.len - wpos;
        have = (have < 0) ? 0 : ((have > n) ? n : have);
        memcpy(out, intro_data + ((size_t) wpos * intro_frame_bytes), have * intro_frame_bytes);
        memset(out + (have * intro_frame_bytes), 0, (n - have) * intro_frame_bytes);     /* past the end: silence */
        wpos += n;
        wlen -= n;
    }
}

static bool intro_from_card (const char *path, long most) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        return false;
    }
    uint8_t h[WAV64_HEADER_SIZE];
    bool ok = fread(h, 1, sizeof(h), f) == sizeof(h) && h[5] == 0 && h[7] == 16;    /* plain 16-bit (what the Companion makes) */
    #define BE32(p) ((int32_t) (((uint32_t) (p)[0] << 24) | ((uint32_t) (p)[1] << 16) | ((uint32_t) (p)[2] << 8) | (p)[3]))
    int channels = h[6];
    int32_t freq = BE32(h + 8), len = BE32(h + 12);
    uint32_t start = (uint32_t) BE32(h + 24);
    #undef BE32
    long bytes = (long) len * channels * 2;
    if (ok && bytes > most) {
        debugf("theme pack: %s left out (%ld bytes, at most %ld kept in memory here)\n", path, bytes, most);
        ok = false;
    }
    if (ok) {
        intro_data = malloc(bytes);
        ok = intro_data && fseek(f, start, SEEK_SET) == 0 && (long) fread(intro_data, 1, bytes, f) == bytes;
        if (!ok) {
            free(intro_data);
            intro_data = NULL;
        }
    }
    fclose(f);
    if (!ok) {
        return false;
    }
    intro_frame_bytes = channels * 2;
    memset(&intro_wave, 0, sizeof(intro_wave));
    intro_wave.name = "intro";
    intro_wave.bits = 16;
    intro_wave.channels = channels;
    intro_wave.frequency = freq;
    intro_wave.len = len;
    intro_wave.loop_len = 0;    /* once */
    intro_wave.read = intro_read;
    return true;
}

waveform_t *theme_pack_intro (void) {
    theme_pack_intro_free();
    const char *path = theme_pack_sound("intro.wav64", "rom:/menu/sounds/intro.wav64");
    if (strncmp(path, "rom:", 4) != 0) {
        long most = (get_memory_size() > 0x400000) ? INTRO_MAX_8MB : INTRO_MAX_4MB;
        if (intro_from_card(path, most)) {
            return &intro_wave;
        }
        long size = file_size(path);
        if (size > 0 && size <= most && size <= RESIDENT_MAX) {
            intro_wav = wav64_load(path, &(wav64_loadparms_t) { .streaming_mode = WAV64_STREAMING_NONE });   /* compressed: small */
        }
        if (!intro_wav) {
            path = "rom:/menu/sounds/intro.wav64";
        }
    }
    if (!intro_wav) {
        intro_wav = wav64_load(path, NULL);
    }
    wav64_set_loop(intro_wav, false);   /* once only, even if the file asks to loop */
    return &intro_wav->wave;
}

void theme_pack_intro_free (void) {
    if (intro_wav) {
        wav64_close(intro_wav);
        intro_wav = NULL;
    }
    if (intro_data) {
        rspq_highpri_sync();    /* the mixer may still be reading it */
        free(intro_data);
        intro_data = NULL;
    }
}

void theme_pack_note_mixing (int ms) {
    static int worst = 0;
    static uint64_t since = 0;
    if (ms > worst) {
        worst = ms;
    }
    uint64_t now = get_ticks_ms();
    if (now - since >= 1000) {
        if (worst >= 8) {
            debugf("sound: mixing took up to %d ms\n", worst);
        }
        worst = 0;
        since = now;
    }
}

const char *theme_pack_font (void) {
    static char path[160];
    const char *folder = pack_folder(MIX_FONT);
    if (!folder) {
        return NULL;
    }
    snprintf(path, sizeof(path), "%s/font.font64", folder);
    FILE *f = fopen(path, "rb");
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);
    /* A font is unpacked into memory, and running out of it stops the menu:
       keep a large one (a full Japanese set) for consoles with the Expansion Pak. */
    long most = (get_memory_size() > 0x400000) ? FONT_MAX_8MB : FONT_MAX_4MB;
    if (size <= 16 || size > most) {
        debugf("theme pack: %s left out (%ld bytes, at most %ld here)\n", path, size, most);
        return NULL;
    }
    debugf("theme pack: font %s\n", path);
    return path;
}
