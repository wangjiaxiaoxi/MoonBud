#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { MBTV_CHANNELS=8, MBTV_NAME=16, MBTV_CFG_MAX=1024 };
typedef enum {
    MBTV_HIDDEN=0, MBTV_EMPTY, MBTV_INVALID, MBTV_OFF,
    MBTV_WIFI, MBTV_CONNECT, MBTV_BUFFER, MBTV_LIVE,
    MBTV_DISCONNECTED, MBTV_SOURCE, MBTV_NETWORK, MBTV_FORMAT, MBTV_DEVICE, MBTV_RELOAD
} mb_tv_status_t;
/* Public state contains display-only channel aliases, never a URL or password.
 * The decoded buffer is owned and updated on app_main only. */
typedef struct {
    uint32_t frame;
    const uint16_t *pixels;
    uint8_t channel,count;
    mb_tv_status_t state;
    char names[MBTV_CHANNELS][MBTV_NAME+1];
} mb_tv_t;
