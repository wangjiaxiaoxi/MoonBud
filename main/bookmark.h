#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Runtime IDs are not written directly; see the stable six-byte format. */
typedef enum { BOOK_NONE, BOOK_FORK, BOOK_BOAT, BOOK_TRAIL } mb_checkpoint_t;
typedef struct {
    uint8_t enabled, point;
    bool failed;
} mb_bookmark_t;

static inline bool mb_book_has(const mb_bookmark_t *b)
{
    return b->enabled && !b->failed && b->point>=BOOK_FORK && b->point<=BOOK_TRAIL;
}
