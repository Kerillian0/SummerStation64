/**
 * @file key_table.h
 * @brief Finds a row of a table by its key without looking through them all.
 *
 * The lists of games are asked about every game many times over (sorting,
 * filters, covers). Looking from the top each time is fine for a hundred
 * games and slow for thousands. This keeps, beside the table, which row
 * each key is in: 4 to 8 bytes a row.
 *
 * The rows stay the caller's (grow_table.h). Each starts with its key, a
 * uint32_t. If there is no memory for the lookup, rows are found from the
 * top as before, only slower. At most 65,535 rows.
 */

#ifndef KEY_TABLE_H__
#define KEY_TABLE_H__

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint16_t *slots;    /**< row + 1, 0 = empty; NULL = none yet, or no memory */
    int size;           /**< a power of two, at least twice the rows */
} key_table_t;

static inline uint32_t key_table_row_key (const void *rows, size_t row_size, int row) {
    uint32_t key;
    memcpy(&key, (const char *) rows + ((size_t) row * row_size), sizeof(key));
    return key;
}

static inline void key_table_put (key_table_t *t, uint32_t key, int row) {
    uint32_t at = key ^ (key >> 16);
    while (t->slots[at & (t->size - 1)]) {
        at++;
    }
    t->slots[at & (t->size - 1)] = (uint16_t) (row + 1);
}

/** Make the lookup afresh, after rows were read, or a row's key was changed. */
static inline void key_table_build (key_table_t *t, const void *rows, size_t row_size, int count) {
    int size = 128;
    while (size < count * 2) {
        size *= 2;
    }
    if (!t->slots || t->size != size) {
        free(t->slots);
        t->slots = malloc((size_t) size * sizeof(uint16_t));
        t->size = size;
    }
    if (!t->slots) {
        return;
    }
    memset(t->slots, 0, (size_t) size * sizeof(uint16_t));
    for (int i = 0; i < count; i++) {
        key_table_put(t, key_table_row_key(rows, row_size, i), i);
    }
}

/** The last of the `count` rows is new, its key filled in. */
static inline void key_table_added (key_table_t *t, const void *rows, size_t row_size, int count) {
    if (t->slots && count * 2 <= t->size) {
        key_table_put(t, key_table_row_key(rows, row_size, count - 1), count - 1);
    } else {
        key_table_build(t, rows, row_size, count);
    }
}

/**
 * The row with this key, -1 if there is none.
 * @param step 0 at first; ask again with the same one for the next row with this key.
 */
static inline int key_table_find (const key_table_t *t, const void *rows, size_t row_size, int count, uint32_t key, int *step) {
    if (!t->slots) {
        while (*step < count) {
            int row = (*step)++;
            if (key_table_row_key(rows, row_size, row) == key) {
                return row;
            }
        }
        return -1;
    }
    uint32_t from = key ^ (key >> 16);
    while (*step < t->size) {
        int slot = t->slots[(from + (uint32_t) (*step)++) & (t->size - 1)];
        if (!slot) {
            return -1;
        }
        if (key_table_row_key(rows, row_size, slot - 1) == key) {
            return slot - 1;
        }
    }
    return -1;
}

#endif /* KEY_TABLE_H__ */
