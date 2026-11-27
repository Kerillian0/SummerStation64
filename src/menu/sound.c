/**
 * @file sound.c
 * @brief Sound component implementation
 * @ingroup ui_components
 */

#include <stdbool.h>
#include <string.h>
#include <libdragon.h>
#include "audio_player.h"
#include "card_music.h"
#include "sound.h"
#include "theme_pack.h"
#include "volume.h"

#define DEFAULT_FREQUENCY   (44100)
#define NUM_BUFFERS         (4)
#define NUM_CHANNELS        (16)

static wav64_t *sfx_cursor, *sfx_error, *sfx_enter, *sfx_exit, *sfx_setting;   // SummerStation64: loaded by theme_pack_effect()
static wav64_t *sfx_tab;    // SummerStation64: a theme's tab.wav64, else NULL (the cursor sound plays)
static wav64_t bgm;
static waveform_t *bgm_wave;     // SummerStation64: &bgm.wave, or a theme's music read ahead (card_music.h)
static bool bgm_card = false;

static bool sound_initialized = false;
static bool sfx_enabled = false;
static bool bgm_enabled = false;
static bgm_track_t bgm_track = BGM_TRACK_FLYING_DREAMS;
static bool sfx_opened = false;
static bool bgm_opened = false;
// SummerStation64 builds one menu song (bgm.wav64; the owner, 2026-11-27: upstream's
// four built-in tracks are left out to keep the menu file small). A card theme's
// music.wav64 replaces it. bgm_track (config.ini) is kept but changes nothing.

/**
 * @brief Reconfigure the sound system with the specified frequency.
 * 
 * @param frequency The audio frequency.
 */
static void sound_reconfigure (int frequency) {
    if ((frequency > 0) && (audio_get_frequency() != frequency)) {
        
        sound_deinit();

        audio_init(frequency, NUM_BUFFERS);
        mixer_init(NUM_CHANNELS);

        // Attempt to initialize wav64 compression level 1
        wav64_init_compression(1);

        // Ensure SFX channel can play standard 44.1 kHz effects even if the
        // global mixer/sample rate was reconfigured to a lower value for MP3.
        mixer_ch_set_limits(SOUND_SFX_CHANNEL, 16, DEFAULT_FREQUENCY, 0);

        // Initialize MP3/audioplayer mixer
        audioplayer_mixer_init();
        sound_initialized = true;

        if (sfx_enabled) {
            sound_init_sfx();
        }
        if (bgm_enabled) {
            sound_init_bgm();
            mixer_ch_play(SOUND_BGM_CHANNEL, bgm_wave);
        }
    }
}

/**
 * @brief Initialize the default sound system.
 */
void sound_init_default (void) {
    sound_reconfigure(DEFAULT_FREQUENCY);
}

/**
 * @brief Initialize the sound system for MP3 playback.
 */
void sound_init_audioplayer_playback (void) {
    // Temporarily disable BGM so it won't be restarted during audio reconfiguration.
    // BGM will be re-enabled when sound_init_default() is called on exit.
    bool bgm_was_enabled = bgm_enabled;
    bgm_enabled = false;
    mixer_ch_stop(SOUND_BGM_CHANNEL);
    sound_reconfigure(audioplayer_get_samplerate());
    bgm_enabled = bgm_was_enabled;
}

/**
 * @brief Initialize the sound effects.
 */
void sound_init_sfx (void) {
    mixer_ch_set_vol(SOUND_SFX_CHANNEL, volume_effects(), volume_effects());   // SummerStation64: Settings > Sound
    // SummerStation64: a card theme may bring its own sounds (theme_pack.h)
    sfx_cursor = theme_pack_effect("move.wav64", "rom:/menu/sounds/cursorsound.wav64");
    sfx_exit = theme_pack_effect("back.wav64", "rom:/menu/sounds/back.wav64");
    sfx_setting = theme_pack_effect("setting.wav64", "rom:/menu/sounds/settings.wav64");
    sfx_enter = theme_pack_effect("select.wav64", "rom:/menu/sounds/enter.wav64");
    sfx_error = theme_pack_effect("error.wav64", "rom:/menu/sounds/error.wav64");
    sfx_tab = theme_pack_effect_own("tab.wav64");
    sfx_enabled = true;
    sfx_opened = true;
}

/**
 * @brief Initialize the background music.
 */
static char bgm_path[160];  // SummerStation64: the music file open now, so a theme with the same song doesn't restart it

void sound_init_bgm (void) {
    const char *path = theme_pack_sound("music.wav64", "rom:/menu/sounds/bgm.wav64");
    snprintf(bgm_path, sizeof(bgm_path), "%s", path);
    bgm_card = strncmp(path, "rom:", 4) != 0 && card_music_open(path);
    if (bgm_card) {
        bgm_wave = card_music_wave();
    } else {
        wav64_open(&bgm, path);
        wav64_set_loop(&bgm, true);
        bgm_wave = &bgm.wave;
    }
    mixer_ch_set_vol(SOUND_BGM_CHANNEL, volume_music(), volume_music());   // SummerStation64: Settings > Sound
    bgm_opened = true;
}

static void sound_close_bgm (void) {
    if (bgm_card) {
        card_music_close();
        bgm_card = false;
    } else {
        wav64_close(&bgm);
    }
}

/**
 * @brief Select the background music track.
 *
 * Reopens the current track so the selection takes effect immediately.
 */
void sound_set_bgm_track(bgm_track_t track) {
    if ((unsigned int)track >= BGM_TRACK_AVAILABLE_COUNT) {
        debugf("[SOUND] Invalid background music track: %d\n", track);
        return;
    }
    if (bgm_track == track) {
        return;
    }

    bgm_track = track;  // SummerStation64: one song only (see above)
}

/**
 * @brief Enable or disable sound effects.
 * 
 * @param state True to enable, false to disable.
 */
void sound_use_sfx(bool state) {
    sfx_enabled = state;
}

/**
 * @brief Enable or disable background music.
 * 
 * @param state True to enable, false to disable.
 */
void sound_use_bgm(bool state) {
    bgm_enabled = state;
    if (bgm_enabled && bgm_opened) {
        mixer_ch_play(SOUND_BGM_CHANNEL, bgm_wave);
    } else {
        mixer_ch_stop(SOUND_BGM_CHANNEL);
    }
}

/**
 * @brief Play a sound effect.
 * 
 * @param sfx The sound effect to play.
 */
void sound_play_effect(sound_effect_t sfx) {
    if(sfx_enabled) {
        switch (sfx) {
            case SFX_CURSOR:
                wav64_play(sfx_cursor, SOUND_SFX_CHANNEL);
                break;
            case SFX_EXIT:
                wav64_play(sfx_exit, SOUND_SFX_CHANNEL);
                break;
            case SFX_SETTING:
                wav64_play(sfx_setting, SOUND_SFX_CHANNEL);
                break;
            case SFX_ENTER:
                wav64_play(sfx_enter, SOUND_SFX_CHANNEL);
                break;
            case SFX_ERROR:
                wav64_play(sfx_error, SOUND_SFX_CHANNEL);
                break;
            case SFX_TAB:
                wav64_play(sfx_tab ? sfx_tab : sfx_cursor, SOUND_SFX_CHANNEL);
                break;
            default:
                break;
        } 
    }
}

/**
 * @brief Open the sounds again, after the theme changed (SummerStation64).
 */
void sound_reload_files (void) {
    if (!sound_initialized) {
        return;
    }
    if (sfx_opened) {
        mixer_ch_stop(SOUND_SFX_CHANNEL);
        wav64_close(sfx_cursor);
        wav64_close(sfx_exit);
        wav64_close(sfx_setting);
        wav64_close(sfx_enter);
        wav64_close(sfx_error);
        if (sfx_tab) wav64_close(sfx_tab);
        bool was_enabled = sfx_enabled;
        sound_init_sfx();
        sfx_enabled = was_enabled;
    }
    if (bgm_opened && strcmp(theme_pack_sound("music.wav64", "rom:/menu/sounds/bgm.wav64"), bgm_path) != 0) {  // the same song keeps playing
        mixer_ch_stop(SOUND_BGM_CHANNEL);
        sound_close_bgm();
        sound_init_bgm();
        if (bgm_enabled) {
            mixer_ch_play(SOUND_BGM_CHANNEL, bgm_wave);
        }
    }
}

/**
 * @brief Deinitialize the sound system.
 */
void sound_deinit (void) {
    if (sound_initialized) {
        if (sfx_opened) {
            wav64_close(sfx_cursor);
            wav64_close(sfx_exit);
            wav64_close(sfx_setting);
            wav64_close(sfx_enter);
            wav64_close(sfx_error);
            if (sfx_tab) wav64_close(sfx_tab);
            sfx_opened = false;
        }
        if (bgm_opened) {
            sound_close_bgm();
            bgm_opened = false;
        }
        mixer_close();
        audio_close();
        sound_initialized = false;
    }
}

/**
 * @brief Poll the sound system to process audio playback.
 */
void sound_poll (void) {
    if (sound_initialized) {
        
        // Check whether one audio buffer is ready, otherwise wait for next
        // frame to perform mixing.
        uint64_t started = get_ticks_ms();  // SummerStation64: the time mixing takes is outside the frame's own figures
        if (bgm_card) {
            card_music_fill();
        }
        mixer_try_play();
        theme_pack_note_mixing((int) (get_ticks_ms() - started));
    }
}
