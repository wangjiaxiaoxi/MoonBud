#pragma once
#include <stddef.h>
#include <stdint.h>

/* The pinned 16 kHz BSP uses six 240-frame DMA descriptors. The public
 * codec API reports acceptance, not a DAC timestamp. Keep a bounded
 * estimate from accepted frame durations, never any more PCM. */
enum { MB_SPEECH_RATE=16000, MB_SPEECH_DMA_QUANTUM_US=15000,
       MB_SPEECH_DMA_LIMIT_US=90000, MB_SPEECH_SLOTS=16 };
typedef struct {
    int64_t accepted;
    uint16_t frames;
    uint8_t level;
} mb_speech_slice_t;
typedef struct {int64_t start,end;uint8_t level;} mb_speech_window_t;
typedef struct {
    mb_speech_window_t slots[MB_SPEECH_SLOTS];
    int64_t tail;
    unsigned next,count;
} mb_speech_meter_t;

static inline unsigned mb_speech_level(uint32_t magnitude,size_t frames)
{
    if(!frames)return 0;
    unsigned mean=magnitude/frames;
    return mean<96?0:mean<760?1:mean<2250?2:3;
}
static inline void mb_speech_reset(mb_speech_meter_t *m){*m=(mb_speech_meter_t){0};}
static inline void mb_speech_push(mb_speech_meter_t *m,const mb_speech_slice_t *a)
{
    if(!a->frames || a->frames>256 || a->level>3 || a->accepted<0)return;
    const int64_t span=(a->frames*1000000LL+MB_SPEECH_RATE-1)/MB_SPEECH_RATE;
    const int64_t latest=a->accepted+MB_SPEECH_DMA_LIMIT_US;
    if(!m->count || m->tail<=a->accepted)mb_speech_reset(m);
    int64_t start=m->count?m->tail:a->accepted+MB_SPEECH_DMA_QUANTUM_US;
    const int64_t end=start+span>latest?latest:start+span;
    start=end-span;   /* Stale/congested writes must not extend the estimate. */
    m->slots[m->next]=(mb_speech_window_t){start,end,a->level};
    m->next=(m->next+1)%MB_SPEECH_SLOTS;
    if(m->count<MB_SPEECH_SLOTS)++m->count;
    m->tail=end;
}
static inline unsigned mb_speech_at(const mb_speech_meter_t *m,int64_t now)
{
    if(!m->count || now>=m->tail)return 0;
    for(unsigned j=0;j<m->count;j++){
        unsigned i=(m->next+MB_SPEECH_SLOTS-1-j)%MB_SPEECH_SLOTS;
        mb_speech_window_t w=m->slots[i];
        if(w.start<=now && now<w.end)return w.level;
    }
    return 0;
}
