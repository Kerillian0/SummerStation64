/**
 * @file grow_table.h
 * @brief A table in memory that starts small and grows as it fills, so a
 * small library doesn't pay for the largest one (the Jumper Pak's memory).
 *
 * Growing may move the table: don't keep a pointer to a row across it.
 * A table read from a file on the card that could not grow is incomplete,
 * and must not be written back: the rest of the file would be lost.
 */

#ifndef GROW_TABLE_H__
#define GROW_TABLE_H__

#include <stdbool.h>
#include <stdlib.h>

/**
 * Make sure there is room for one more row after the `count` in use.
 * @param rows  where the table's pointer is kept: NULL before its first row
 * @param room  how many rows it has room for now
 * @param step  how many rows to add when it is full
 * @param most  never more rows than this
 * @return false if it is at `most` already, or memory ran out (the table stays as it was).
 */
#define grow_table(rows, room, count, step, most, row_size) ({ \
    void *grown_ = *(rows); \
    bool fits_ = grow_table_rows(&grown_, (room), (count), (step), (most), (row_size)); \
    *(rows) = grown_; \
    fits_; \
})

static inline bool grow_table_rows (void **rows, int *room, int count, int step, int most, size_t row_size) {
    if (count < *room) {
        return true;
    }
    int more = (*room + step < most) ? *room + step : most;
    if (count >= more) {
        return false;
    }
    void *bigger = realloc(*rows, (size_t) more * row_size);
    if (!bigger) {
        return false;
    }
    *rows = bigger;
    *room = more;
    return true;
}

#endif /* GROW_TABLE_H__ */
