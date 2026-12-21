#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
enum { TV_WIDTH=320, TV_HEIGHT=180, TV_JPEG_MAX=65536, TV_SAMPLES=1600,
       TV_BYTES=TV_SAMPLES*2, TV_FRAME_MS=100, TV_START=4 };
typedef struct {
    uint32_t session, pts, size;
    uint8_t video[TV_JPEG_MAX];
    uint8_t pcm[TV_BYTES];
} tv_bundle_t;
/* read_exact is deliberately cancellation-aware in the board transport. */
typedef bool (*tv_exact_t)(void *ctx, uint8_t *dst, size_t bytes);
int tv_request(char *dst,size_t cap,const char *target,unsigned channel);
typedef enum { TV_HTTP_INVALID,TV_HTTP_OK,TV_HTTP_NO_CHANNEL } tv_http_t;
tv_http_t tv_reply(tv_exact_t get,void *ctx);
static inline bool tv_response(tv_exact_t get,void *ctx){return tv_reply(get,ctx)==TV_HTTP_OK;}
bool tv_packet(tv_exact_t get, void *ctx, uint32_t expected_ms, tv_bundle_t *bundle);
bool tv_baseline(const uint8_t *jpeg, size_t n);
bool tv_playable(bool playing, unsigned queued);

