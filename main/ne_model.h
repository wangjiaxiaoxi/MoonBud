#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Adjacent to the record instead of sharing the next screen's Back target. */
enum { NE_ENTRY_X=392, NE_ENTRY_Y=116, NE_ENTRY_W=136, NE_ENTRY_H=62 };
static inline bool ne_music_target(int x,int y)
{
    return x>=NE_ENTRY_X-NE_ENTRY_W/2-5 && x<NE_ENTRY_X+NE_ENTRY_W/2+5 &&
           y>=NE_ENTRY_Y-NE_ENTRY_H/2-5 && y<NE_ENTRY_Y+NE_ENTRY_H/2+5;
}
enum { NE_MAX=40, NE_NAME=64, NE_QR_SIDE=57, NE_QR_BYTES=(NE_QR_SIDE*NE_QR_SIDE+7)/8 };
typedef enum {
    NE_OFFLINE, NE_ENTRY, NE_REQUEST, NE_SCAN, NE_CONFIRM, NE_EXPIRED, NE_QR_FAIL, NE_FAIL, NE_INVALID,
    NE_LIBRARY, NE_FIND, NE_FETCH, NE_EMPTY, NE_LISTS, NE_READY, NE_BUFFER, NE_PLAYING, NE_PAUSED, NE_BLOCKED, NE_INTERRUPTED, NE_END
} ne_state_t;
typedef enum { NE_DAILY,NE_LIKED,NE_MINE,NE_SEARCH,NE_HOT,NE_NEW,NE_RISING,NE_ORIGINAL,NE_CUSTOM,NE_FM,NE_SUBS,NE_EPISODES,NE_BLUEY,NE_BLUEY_SHOW } ne_source_t;
enum { NE_ROWS=5, NE_KEYWORD=32, NE_BATCH=20, NE_TILES=4, NE_EP_ART=144 };
enum { POD_ORDER, POD_LOOP, POD_REPEAT };
typedef struct {
    int64_t until;
    unsigned remaining;
    uint8_t mode,timer,first;
    bool setup,finished;
} pod_session_t;
enum { NE_ORDER, NE_REPEAT_ALL, NE_REPEAT_ONE, NE_SHUFFLE };
typedef struct {
    ne_state_t state;
    uint8_t count,index,side;
    bool signed_in,entry_painted,saved,erase_failed;
    uint8_t source,mode,page,bank;
    bool queue,more,prism;
    uint16_t line_no;
    uint8_t slide;
    uint16_t batch,parent_batch;
    uint32_t cover,tiles[NE_TILES];
    uint8_t timer;
    uint32_t seconds,duration;
    char title[NE_NAME],artist[NE_NAME];
    union {
        uint8_t modules[NE_QR_BYTES];
        char keyword[NE_KEYWORD];
        struct { char rows[NE_ROWS][NE_NAME],line[NE_NAME],previous[NE_NAME],following[NE_NAME]; };
    };
} ne_view_t;
typedef struct {
    uint64_t id;
    uint32_t seconds;
    char title[NE_NAME],artist[NE_NAME];
    char picture[192];
} ne_track_t;
/* Protected by the display/app lock in production; deterministic on host. */
typedef struct { uint32_t queued,active,flushed,shown; } ne_paint_t;
static inline void ne_paint_begin(ne_paint_t *p)
{
    p->active=p->queued;p->flushed=0;
}
static inline void ne_paint_flush(ne_paint_t *p){p->flushed=p->active;}
static inline void ne_paint_end(ne_paint_t *p){p->shown=p->flushed;}
static inline void ne_landing_observe(ne_view_t *v,const ne_paint_t *p,uint32_t ticket)
{
    if(v->state==NE_ENTRY && ticket && p->shown==ticket)v->entry_painted=true;
}
static inline bool ne_episodes(unsigned src)
{
    return src==NE_EPISODES || src==NE_BLUEY_SHOW;
}
static inline bool ne_public(unsigned src)
{
    return (src>=NE_SEARCH && src<=NE_ORIGINAL) || src==NE_BLUEY || src==NE_BLUEY_SHOW;
}
static inline bool ne_can_request(const ne_view_t *v)
{
    return (v->state==NE_ENTRY && v->entry_painted) || v->state==NE_QR_FAIL || v->state==NE_FAIL ||
           v->state==NE_EXPIRED || v->state==NE_EMPTY || v->state==NE_INVALID;
}
static inline bool ne_has_track(const ne_view_t *v)
{
    return (v->signed_in || ne_public(v->source)) && v->count && v->count<=NE_MAX && v->index<v->count && v->state>=NE_READY;
}
static inline bool ne_song_page(const ne_view_t *v)
{
    return !v->queue && !ne_episodes(v->source) && ne_has_track(v);
}
static inline bool ne_episode_page(const ne_view_t *v)
{
    return !v->queue && ne_episodes(v->source) && ne_has_track(v);
}
static inline bool ne_back_inside(const ne_view_t *v)
{
    return (v->signed_in || ne_public(v->source)) && v->state!=NE_LIBRARY && v->state!=NE_ENTRY;
}
static inline bool ne_valid(const ne_view_t *v)
{
    return (unsigned)v->state<=NE_END && v->side<=NE_QR_SIDE && v->source<=NE_BLUEY_SHOW &&
           v->mode<=NE_SHUFFLE && v->bank<4 && v->page<NE_MAX/NE_ROWS &&
           (v->state!=NE_LISTS || ((v->signed_in || v->source==NE_BLUEY) && v->count && v->count<=NE_MAX)) &&
           (v->state!=NE_FIND || !v->keyword[NE_KEYWORD-1]) &&
           (v->state!=NE_SCAN || (v->side>=21 && v->side%4==1)) &&
           (v->state<NE_READY || ne_has_track(v));
}
