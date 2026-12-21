#pragma once
#include "ne_model.h"
enum { RECENT_MAX=8, RECENT_ROWS=4 };
typedef struct {
    uint64_t id,album;
    uint32_t seconds,duration;
    uint8_t owner,source,batch;
    char title[NE_NAME],artist[32];
} recent_item_t;
typedef struct { recent_item_t row[RECENT_MAX]; } recent_log_t;
typedef struct {
    uint8_t owner; /* zero when playback is in the foreground */
    bool locked,history,confirm,offline,storage_error;
    uint8_t page;
    const recent_log_t *list;
    unsigned revision;
} mini_t;
