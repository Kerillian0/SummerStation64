/**
 * @file background.c
 * @brief Implementation of the background UI component.
 * @ingroup ui_components
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ui_components.h"
#include "constants.h"
#include "utils/fs.h"
#include "../theme.h"
#include "../safe_mode.h"
#include "../wallpaper.h"

#define CACHE_METADATA_MAGIC    (0x424B4731)
#define BACKGROUND_CACHE_READ_CHUNK (32 * 1024)

/**
 * @brief Structure for background image cache metadata.
 */
typedef struct {
    uint32_t magic;    /**< Magic number for cache validation. */
    uint32_t width;    /**< Image width in pixels. */
    uint32_t height;   /**< Image height in pixels. */
    uint32_t size;     /**< Image buffer size in bytes. */
} cache_metadata_t;

/**
 * @brief Structure representing the background component.
 */
typedef struct {
    char *cache_location;      /**< Path to the cache file location. */
    surface_t decode_buffer;   /**< Reusable full-resolution decode buffer. */
    surface_t *image;          /**< Pointer to the loaded image surface. */
    rspq_block_t *image_display_list; /**< Display list for rendering the image. */
    FILE *cache_file;          /**< Cache being incrementally restored. */
    cache_metadata_t cache_metadata; /**< Metadata for the pending cache restore. */
    uint32_t cache_bytes_read;  /**< Bytes read from the pending cache. */
    bool has_picture;           /**< SummerStation64: the cache file is on the card. */
    bool wanted;                /**< SummerStation64: Wallpaper is on Picture. */
} component_background_t;

static component_background_t *background = NULL;

static void background_cache_cancel(component_background_t *c) {
    if (c->cache_file) {
        fclose(c->cache_file);
        c->cache_file = NULL;
    }
    c->cache_bytes_read = 0;
}

static void expand_cache_rows(component_background_t *c, const cache_metadata_t *metadata) {
    size_t row_size = metadata->width * 2;
    uint8_t *buffer = c->decode_buffer.buffer;
    for (uint32_t y = metadata->height; y-- > 0;) {
        memmove(buffer + y * c->decode_buffer.stride, buffer + y * row_size, row_size);
    }
}

/**
 * @brief Load background image from cache file if available.
 *
 * @param c Pointer to the background component structure.
 */
static void load_from_cache(component_background_t *c) {
    if (!c->cache_location || c->decode_buffer.buffer == NULL || safe_mode_active()) { // safe mode shows the theme background; don't hold both in RAM
        return;
    }

    FILE *f;

    if ((f = fopen(c->cache_location, "rb")) == NULL) {
        return;
    }

    cache_metadata_t cache_metadata;

    if (fread(&cache_metadata, sizeof(cache_metadata), 1, f) != 1) {
        fclose(f);
        return;
    }

    if (cache_metadata.magic != CACHE_METADATA_MAGIC
            || cache_metadata.width == 0 || cache_metadata.height == 0
            || cache_metadata.width > c->decode_buffer.width
            || cache_metadata.height > c->decode_buffer.height) {
        fclose(f);
        return;
    }

    uint32_t expected_size = cache_metadata.width * cache_metadata.height * 2;
    if (cache_metadata.size != expected_size) {
        fclose(f);
        return;
    }

    if (fread(c->decode_buffer.buffer, cache_metadata.size, 1, f) != 1) {
        fclose(f);
        return;
    }

    expand_cache_rows(c, &cache_metadata);

    c->image = calloc(1, sizeof(surface_t));
    if (c->image != NULL) {
        *c->image = surface_make(c->decode_buffer.buffer, FMT_RGBA16,
                                 cache_metadata.width, cache_metadata.height,
                                 c->decode_buffer.stride);
    }

    fclose(f);
}

/**
 * @brief Save background image to cache file.
 *
 * @param c Pointer to the background component structure.
 */
static void save_to_cache(component_background_t *c) {
    if (!c->cache_location || !c->image) {
        return;
    }

    FILE *f;

    if ((f = fopen(c->cache_location, "wb")) == NULL) {
        return;
    }

    cache_metadata_t cache_metadata = {
        .magic = CACHE_METADATA_MAGIC,
        .width = c->image->width,
        .height = c->image->height,
        .size = c->image->width * c->image->height * 2,
    };

    if (fwrite(&cache_metadata, sizeof(cache_metadata), 1, f) == 1) {
        for (int y = 0; y < c->image->height; y++) {
            uint8_t *row = (uint8_t *) c->image->buffer + y * c->image->stride;
            if (fwrite(row, c->image->width * 2, 1, f) != 1) break;
        }
    }

    fclose(f);
}

/**
 * SummerStation64: a picture of another size than the screen (a small one, or
 * one set without the Expansion Pak, which is kept smaller) is stretched until
 * it fills the screen, keeping its shape; what sticks out is cut off, the same
 * as the small copy in wallpaper.c.
 */
static void draw_filling(const surface_t *image) {
    float scale_x = (float) DISPLAY_WIDTH / image->width;
    float scale_y = (float) DISPLAY_HEIGHT / image->height;
    float scale = (scale_x > scale_y) ? scale_x : scale_y;
    rdpq_set_mode_standard();
    rdpq_mode_filter(FILTER_BILINEAR);
    rdpq_mode_dithering(DITHER_BAYER_NONE);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    rdpq_tex_blit(image, (DISPLAY_WIDTH - image->width * scale) / 2, (DISPLAY_HEIGHT - image->height * scale) / 2,
        &(rdpq_blitparms_t) { .scale_x = scale, .scale_y = scale, .filtering = true });
}

/**
 * @brief Prepare the background image for display (darken it, fill the screen).
 *
 * @param c Pointer to the background component structure.
 */
static void prepare_background(component_background_t *c) {
    if (!c->image || c->image->width == 0 || c->image->height == 0) {
        return;
    }

    // Darken the image
    rdpq_attach(c->image, NULL);
    rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_set_prim_color(BACKGROUND_OVERLAY_COLOR);
        rdpq_mode_combiner(RDPQ_COMBINER_FLAT);
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        rdpq_fill_rectangle(0, 0, c->image->width, c->image->height);
    rdpq_mode_pop();
    rdpq_detach();

    // Prepare display list
    rspq_block_begin();
    rdpq_mode_push();
        if ((c->image->width != DISPLAY_WIDTH) || (c->image->height != DISPLAY_HEIGHT)) {
            draw_filling(c->image);
        } else {
            rdpq_set_mode_copy(false);
            rdpq_tex_blit(c->image, 0, 0, NULL);
        }
    rdpq_mode_pop();
    c->image_display_list = rspq_block_end();
}

/**
 * @brief Free the display list for the background image.
 *
 * @param arg Pointer to the display list (rspq_block_t *).
 */
static void display_list_free(void *arg) {
    rspq_block_free((rspq_block_t *) (arg));
}

static void surface_image_free(void *arg) {
    surface_t *image = (surface_t *)(arg);
    surface_free(image);
    free(image);
}

static void begin_cache_restore(component_background_t *c) {
    if (!c->cache_location || c->decode_buffer.buffer == NULL || c->image || c->cache_file) {
        return;
    }

    FILE *f = fopen(c->cache_location, "rb");
    if (!f) {
        return;
    }

    cache_metadata_t metadata;
    if (fread(&metadata, sizeof(metadata), 1, f) != 1
            || metadata.magic != CACHE_METADATA_MAGIC
            || metadata.width == 0 || metadata.height == 0
            || metadata.width > c->decode_buffer.width
            || metadata.height > c->decode_buffer.height
            || metadata.size != metadata.width * metadata.height * 2) {
        fclose(f);
        return;
    }

    c->cache_file = f;
    c->cache_metadata = metadata;
    c->cache_bytes_read = 0;
}

static void poll_cache_restore(component_background_t *c) {
    if (!c->cache_file) {
        return;
    }

    uint32_t remaining = c->cache_metadata.size - c->cache_bytes_read;
    size_t chunk_size = remaining < BACKGROUND_CACHE_READ_CHUNK
        ? remaining : BACKGROUND_CACHE_READ_CHUNK;
    uint8_t *buffer = c->decode_buffer.buffer;
    if (fread(buffer + c->cache_bytes_read, chunk_size, 1, c->cache_file) != 1) {
        debugf("[Background] Failed to read background cache\n");
        background_cache_cancel(c);
        return;
    }
    c->cache_bytes_read += chunk_size;
    if (c->cache_bytes_read < c->cache_metadata.size) {
        return;
    }

    cache_metadata_t metadata = c->cache_metadata;
    background_cache_cancel(c);
    expand_cache_rows(c, &metadata);

    c->image = calloc(1, sizeof(surface_t));
    if (!c->image) {
        debugf("[Background] Unable to allocate cached image surface\n");
        return;
    }
    *c->image = surface_make(c->decode_buffer.buffer, FMT_RGBA16,
                             metadata.width, metadata.height,
                             c->decode_buffer.stride);
    prepare_background(c);
}

/**
 * SummerStation64: the 600 KB decode buffer is only reserved while the player
 * has a background picture (its cache file is on the card) and Wallpaper is
 * on Picture (wallpaper.h), never in safe mode. Otherwise the theme background is drawn and the memory stays free
 * (the Jumper Pak can't spare it); the image viewer then decodes into memory
 * of its own, as before.
 */
static bool reserve_decode_buffer(component_background_t *c) {
    if (c->decode_buffer.buffer != NULL) {
        return true;
    }
    if (!c->has_picture || !wallpaper_picture_wanted()) {
        return false;
    }
    if (!is_memory_expanded()) {
        /* 600 KB is all a Jumper Pak has left for the games and their covers
           (v0.7: "No games found" and "Out of memory"). wallpaper.c draws a
           small copy instead. */
        return false;
    }
    c->decode_buffer = surface_alloc(FMT_RGBA16, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    if (c->decode_buffer.buffer == NULL) {
        debugf("[Background] Unable to reserve decode buffer\n");
        return false;
    }
    return true;
}

/**
 * @brief Initialize the background component and load from cache.
 *
 * @param cache_location Path to the cache file location.
 */
void ui_components_background_init(char *cache_location) {
    if (!background) {
        background = calloc(1, sizeof(component_background_t));
        if (!background) {
            debugf("[Background] Unable to allocate component\n");
            return;
        }
        background->cache_location = strdup(cache_location);
        background->has_picture = file_exists(cache_location);
        background->wanted = wallpaper_picture_wanted();
        reserve_decode_buffer(background);
        load_from_cache(background);
        prepare_background(background);
    }
}

/**
 * @brief Free the background component and its resources.
 */
void ui_components_background_free(void) {
    if (background) {
        background_cache_cancel(background);
        rspq_wait();
        if (background->image) {
            surface_free(background->image);
            free(background->image);
            background->image = NULL;
        }
        surface_free(&background->decode_buffer);
        if (background->image_display_list) {
            rspq_block_free(background->image_display_list);
            background->image_display_list = NULL;
        }
        if (background->cache_location) {
            free(background->cache_location);
        }
        free(background);
        background = NULL;
    }
}

/* Lets go of the picture and its 600 KB; the file stays. */
static void forget_picture(void) {
    background_cache_cancel(background);
    // Free image and display list but keep the struct and cache_location so
    // a new background can be set without rebooting
    rspq_wait();
    if (background->image) {
        surface_free(background->image);
        free(background->image);
        background->image = NULL;
    }
    if (background->image_display_list) {
        rspq_block_free(background->image_display_list);
        background->image_display_list = NULL;
    }
    surface_free(&background->decode_buffer); // SummerStation64: no picture, no reserved 600 KB
    background->decode_buffer = (surface_t){0};
}

void ui_components_background_clear(void) {
    if (!background) {
        return;
    }
    forget_picture();
    if (background->cache_location) {
        remove(background->cache_location);
    }
    background->has_picture = false;
    background->wanted = false;
    wallpaper_picture_removed();
}

bool ui_components_background_has_picture(void) {
    return background && background->has_picture;
}

const char *ui_components_background_path(void) {
    return background ? background->cache_location : NULL;
}

/**
 * @brief Replace the background image and update cache/display list.
 *
 * @param image Pointer to the new background image surface.
 */
void ui_components_background_replace_image(surface_t *image) {
    if (background && !is_memory_expanded()) {  // SummerStation64: saved, not kept in memory whole; wallpaper.c draws a small copy
        background->image = image;
        save_to_cache(background);
        background->image = NULL;
        rspq_wait();
        surface_image_free(image);
        background->has_picture = true;
        wallpaper_picture_set();
        theme_background_resume();
        return;
    }
    theme_background_resume();
    if (!background) {
        return;
    }
    background_cache_cancel(background);

    if (background->image) {
        rdpq_call_deferred(surface_image_free, background->image);
        background->image = NULL;
    }

    if (background->image_display_list) {
        rdpq_call_deferred(display_list_free, background->image_display_list);
        background->image_display_list = NULL;
    }

    background->image = image;
    save_to_cache(background);
    prepare_background(background);
    background->has_picture = true;
    background->wanted = true;
    wallpaper_picture_set();
}

/**
 * @brief Draw the background image, or the theme background if none is set.
 *
 * A background image the user set from the image viewer takes priority.
 * Otherwise the theme's generated background is drawn on every screen.
 */
void ui_components_background_draw(void) {
    if (background && background->wanted != wallpaper_picture_wanted()) {   // SummerStation64: Wallpaper was changed
        background->wanted = !background->wanted;
        if (!background->wanted) {
            forget_picture();
        } else if (reserve_decode_buffer(background)) {
            begin_cache_restore(background);
        }
    }
    if (background && !safe_mode_active()) {
        poll_cache_restore(background);
    }
    if (background && background->image_display_list && !safe_mode_active()) {
        rspq_block_run(background->image_display_list);
    } else {
        theme_background_draw();
    }
}

surface_t *ui_components_background_get_image(void) {
    return background ? background->image : NULL;
}

void ui_components_background_reload(void) {
    theme_background_resume();
    if (!background || !background->cache_location) {
        return;
    }
    if (!reserve_decode_buffer(background)) {
        return;
    }
    if (!background->image && !background->cache_file) {
        begin_cache_restore(background);
    }
}

void ui_components_background_image_free_only(void) {
    theme_background_suspend(); // the theme background has to make room too
    if (!background) {
        return;
    }
    background_cache_cancel(background);
    // Free image and display list, keep struct+cache_location so it can be reloaded
    rspq_wait();
    if (background->image) {
        surface_free(background->image);
        free(background->image);
        background->image = NULL;
    }
    if (background->image_display_list) {
        rspq_block_free(background->image_display_list);
        background->image_display_list = NULL;
    }
}

surface_t *ui_components_background_get_decode_buffer(void) {
    if (!background || background->decode_buffer.buffer == NULL) {
        return NULL;
    }
    return &background->decode_buffer;
}
