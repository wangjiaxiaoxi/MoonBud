#include "expression.h"

static void dismiss(mb_expression_t *e)
{
    e->manual=e->turn=false;
    e->idle_until=0;
}
void mb_expression_action(mb_expression_t *e,const mb_view_t *v,mb_action_t a)
{
    if(a==ACT_NONE || a==ACT_PTT || a==ACT_PTT_STOP)return;
    dismiss(e);
    if(a==ACT_FACE && v->page==HOME && !v->binding[0] && !v->io_error &&
       v->face==FACE_NONE && (v->status==ST_READY || v->status==ST_OFFLINE))
        e->manual=true;
}

/* Do not infer listening from a button event. In particular service discovery
 * may emit THINKING but the microphone has not actually opened. A lesson event
 * wins for the rest of this turn even if it selects the very same character. */
void mb_expression_step(mb_expression_t *e,mb_view_t *v,int64_t now,
                        int64_t last_audio,bool card_event,bool dimmed)
{
    mb_face_t target=FACE_NONE;
    if(card_event || v->page!=HOME || v->binding[0] || v->io_error || v->status==ST_ERROR){
        dismiss(e);
    }else if(v->status==ST_LISTENING && e->previous!=ST_LISTENING){
        dismiss(e);e->turn=true;
    }
    if(e->turn && v->status==ST_OFFLINE)dismiss(e);
    if(e->turn && v->status==ST_READY){
        if(!e->idle_until)e->idle_until=now+6000000;
        if(now>=e->idle_until)dismiss(e);
    }
    if(e->turn || e->manual){
        if(v->status==ST_LISTENING && e->turn) target=FACE_LISTEN;
        else if(v->status==ST_THINKING && e->turn) target=FACE_THINK;
        else if(v->status==ST_SPEAKING && e->turn)target=FACE_SPEAK;
        else if(v->status==ST_READY || v->status==ST_OFFLINE)target=FACE_IDLE;
    }
    e->previous=v->status;
    if(target!=v->face){e->started=now;v->face=target;v->pose=0;}
    if(target==FACE_NONE || dimmed)return;
    const int64_t age=now-e->started;
    switch(target){
    case FACE_IDLE: v->pose=age%3500000>=3340000;break;
    case FACE_LISTEN: v->pose=(age/400000)%2;break;
    case FACE_THINK: v->pose=(age/360000)%3;break;
    case FACE_SPEAK:{
        // No audio is stored or analyzed here. Pause the mouth in gaps and
        // while waiting for a late server stop event, not just on READY.
        static const uint8_t cycle[]={2,1,3,1,2,0};
        v->pose=(last_audio>0 && now-last_audio<220000)?cycle[(age/160000)%6]:0;
        break;}
    default:break;
    }
}
