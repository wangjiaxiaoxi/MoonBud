#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Published state and LVGL submitted/final-flush revisions are distinct.
 * A late callback for an old view may not acknowledge the current phase. */
typedef struct {uint32_t revision;uint8_t status;int64_t changed,shown;} mb_ai_frame_t;
typedef struct {mb_ai_frame_t queued,drawing,shown;bool flushed;} mb_ai_paint_t;
static inline void mb_ai_paint_begin(mb_ai_paint_t *p){p->drawing=p->queued;p->flushed=false;}
static inline void mb_ai_paint_flush(mb_ai_paint_t *p){p->flushed=true;}
static inline void mb_ai_paint_end(mb_ai_paint_t *p,uint32_t revision,bool visible,int64_t now)
{
    if(visible && p->flushed && p->drawing.revision && p->drawing.revision==revision &&
       p->drawing.revision==p->queued.revision && p->drawing.revision!=p->shown.revision &&
       now>=p->drawing.changed){
        p->shown=p->drawing;p->shown.shown=now;
    }
}
static inline void mb_ai_paint_cancel(mb_ai_paint_t *p)
{
    p->queued=p->drawing=(mb_ai_frame_t){0};p->flushed=false;
}
