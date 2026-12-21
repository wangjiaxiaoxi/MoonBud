#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* PCM16 mono, 16 kHz. Keep 300 ms of leading audio so onset detection
 * does not clip the first syllable. Never send a silent waiting window. */
enum { CHAT_FRAME=320, CHAT_PREROLL=15, CHAT_ONSET=6, CHAT_PAUSE=60, CHAT_WAIT=1500, CHAT_FRAME_US=20000 };
enum { CHAT_WAIT_US=CHAT_WAIT*CHAT_FRAME_US, CHAT_MAX_WINDOW_US=CHAT_WAIT_US+20500000,
       CHAT_DRAW_US=1500000, CHAT_SETTLE_US=120000 };
_Static_assert(CHAT_WAIT_US==30000000,"30 seconds without speech, independent of VAD");

/* Only the indicator rendered by this capture can permit a mic read.
 * A stale FLUSH_FINISH or REFR_READY from a discarded/previous view is not enough. */
typedef struct {
    uint32_t next,queued,painting,flushed,seen;
    int64_t visible_after;
} mb_listen_latch_t;
static inline void mb_listen_request(mb_listen_latch_t *l)
{
    if(++l->next==0)++l->next;
    l->queued=l->painting=l->flushed=l->seen=0;l->visible_after=0;
}
static inline void mb_listen_queued(mb_listen_latch_t *l,bool visible){l->queued=visible?l->next:0;}
static inline void mb_listen_begin_frame(mb_listen_latch_t *l){l->painting=l->queued;l->flushed=0;}
static inline void mb_listen_flushed(mb_listen_latch_t *l){l->flushed=l->painting;}
static inline void mb_listen_end_frame(mb_listen_latch_t *l,int64_t now)
{
    if(!l->seen && l->flushed && l->painting==l->flushed &&
       l->queued==l->flushed && l->next==l->flushed){
        l->seen=l->flushed;l->visible_after=now+CHAT_SETTLE_US;
    }
    l->painting=l->flushed=0;
}
static inline bool mb_listen_visible(const mb_listen_latch_t *l,int64_t now)
{
    return l->seen && l->seen==l->next && now>=l->visible_after;
}

typedef struct {
    unsigned elapsed,voiced,quiet;
    size_t used;
    bool started;
} mb_chat_capture_t;

/* The codec may produce a rail-to-rail pop on open. Only suppress clipped
 * startup frames, so a child can begin speaking as soon as the prompt appears. */
static inline bool mb_chat_clean_start(unsigned elapsed,int16_t *frame)
{
    if(elapsed>=6)return false;
    for(unsigned i=0;i<CHAT_FRAME;i++){
        if(frame[i]>=32000 || frame[i]<=-32000){
            memset(frame,0,CHAT_FRAME*sizeof(*frame));
            return true;
        }
    }
    return false;
}

/* Returns zero while listening, -1 on idle timeout, else sample count. */
static inline int mb_chat_push(mb_chat_capture_t *c,int16_t *pcm,size_t capacity,
                               const int16_t *frame,bool speech)
{
    if(capacity<CHAT_PREROLL*CHAT_FRAME)return -1;
    if(!c->started && c->used==CHAT_PREROLL*CHAT_FRAME){
        c->used-=CHAT_FRAME;
        memmove(pcm,pcm+CHAT_FRAME,c->used*sizeof(*pcm));
    }
    memcpy(pcm+c->used,frame,CHAT_FRAME*sizeof(*pcm));
    c->used+=CHAT_FRAME;
    if(!c->started){
        c->elapsed++;
        c->voiced=speech?c->voiced+1:0;
        c->started=c->voiced>=CHAT_ONSET;
        if(!c->started && c->elapsed>=CHAT_WAIT)return -1;
    }
    c->quiet=speech?0:c->quiet+1;
    // Wait for a natural pause locally, but encode only its first 200 ms.
    if(c->started && c->quiet>=CHAT_PAUSE)
        return (int)(c->used-(CHAT_PAUSE-10)*CHAT_FRAME);
    if(c->started && c->used+CHAT_FRAME>capacity)return (int)c->used;
    return 0;
}
