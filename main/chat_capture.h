#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Six display levels only. Do not retain a waveform or samples for the UI. */
static inline uint8_t mb_chat_level(const int16_t *pcm,size_t count)
{
    if(!count)return 0;
    if(count>320)count=320;
    unsigned sum=0;
    for(size_t i=0;i<count;i++){
        int sample=pcm[i];
        sum+=(unsigned)(sample<0?-sample:sample);
    }
    unsigned mean=sum/count;
    uint8_t level=0;
    while(mean>=64 && level<6){mean/=2;level++;}
    return level;
}

/* PCM16 mono, 16 kHz. Keep 300 ms of leading audio so onset detection
 * does not clip the first syllable. Never send a silent waiting window. */
enum { CHAT_FRAME=320, CHAT_PREROLL=15, CHAT_ONSET=6, CHAT_PAUSE=80, CHAT_LONG_PAUSE=60, CHAT_TAIL=10, CHAT_WAIT=1500, CHAT_FRAME_US=20000 };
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
    unsigned elapsed,voiced,quiet,spoken;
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

/* Publish only the immutable prefix. During a pause, the first 200 ms
 * are final even if the child stops. The rest becomes speech context if
 * the child resumes. The capture task never edits a published sample. */
static inline size_t mb_chat_ready(const mb_chat_capture_t *c)
{
    if(!c->started)return 0;
    size_t hold=c->quiet>CHAT_TAIL?(c->quiet-CHAT_TAIL)*CHAT_FRAME:0;
    return c->used-hold;
}
static inline unsigned mb_chat_pause(const mb_chat_capture_t *c)
{
    return c->spoken<75?CHAT_PAUSE:CHAT_LONG_PAUSE;
}

/* Returns zero while listening, -1 on idle timeout, else sample count. */
static inline int mb_chat_push(mb_chat_capture_t *c,int16_t *pcm,size_t capacity,
                               const int16_t *frame,bool speech)
{
    if(capacity<CHAT_PREROLL*CHAT_FRAME || c->used>capacity-CHAT_FRAME)return -1;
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
    if(!c->started)c->spoken=c->voiced;
    else if(speech)c->spoken++;
    c->quiet=speech?0:c->quiet+1;
    // Wait for a natural pause locally, but encode only its first 200 ms.
    if(c->started && (c->quiet>=mb_chat_pause(c) || c->used+CHAT_FRAME>capacity))
        return (int)mb_chat_ready(c);
    return 0;
}
