#pragma once
#include "ne_protocol.h"
#include "media_catalog.h"
#include <stdatomic.h>
#include "podcast_seek.h"

typedef struct {
    ne_session_t auth;
    const atomic_uint *generation;
    unsigned current;
    bool radio,podcast,radio_tls;
    atomic_uint *seek;
    pod_cursor_t cursor;
} ne_client_t;
static inline bool ne_active(ne_client_t *c)
{
    return atomic_load(c->generation)==c->current;
}
#define NE_DAILY_PATH "/api/v3/discovery/recommend/songs"
int64_t ne_request_ms(void);
bool ne_cover_fetch(ne_client_t *c,const char *url,uint32_t ticket,unsigned slot);
bool ne_cover_small(uint32_t ticket,uint16_t *pixels,unsigned stride);
bool ne_cover_draw(uint32_t ticket,unsigned slot,uint16_t *pixels,unsigned stride);
unsigned media_feed(ne_client_t *c,unsigned channel,mb_episode_t *out);
cJSON *ne_query(ne_client_t *c,const char *path,const char *fields);
bool ne_audio(ne_client_t *c,const char *url,const atomic_bool *paused,const atomic_bool *stop,
              void (*progress)(ne_client_t *,uint32_t));
