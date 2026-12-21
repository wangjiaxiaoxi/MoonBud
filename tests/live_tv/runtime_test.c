/* Finite, deterministic RTOS substitutes. No OS socket, microphone or speaker. */
#include "mb_tv.h"
#include "pcm.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
typedef struct {tv_bundle_t *items[8];unsigned n;} queue_t;
typedef queue_t *QueueHandle_t;
typedef void *jpeg_dec_handle_t;
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
static int xQueueReceive(queue_t *q,tv_bundle_t **out,int timeout)
{
    (void)timeout;if(!q->n)return 0;
    *out=q->items[0];memmove(q->items,q->items+1,(--q->n)*sizeof(q->items[0]));return 1;
}
static int xQueueSend(queue_t *q,tv_bundle_t **in,int timeout)
{
    (void)timeout;assert(q->n<8);q->items[q->n++]=*in;return 1;
}
static unsigned uxQueueMessagesWaiting(queue_t *q){return q->n;}
static int64_t now;
static int64_t esp_timer_get_time(void){return now;}
static unsigned writes,fences,abort_at,last_sample;
static unsigned allocs,frees;
static bool busy,broken;
static atomic_bool *halt;
static bool vl_busy(void){return busy;}
static void mb_tv_audio_fence(void){fences++;}
static int mb_tv_write(const int16_t *samples,size_t n,const atomic_bool *stop)
{
    assert(!atomic_load(stop) && n==200);
    writes++;last_sample=(unsigned)samples[0];
    if(writes==abort_at)atomic_store(halt,true);
    return (int)n;
}
static void vTaskDelay(unsigned delay)
{
    assert(delay==10);atomic_store(halt,true);
}
static void vTaskDelete(void *p){assert(!p);}
#include "runtime_under_test.h"
static queue_t queue[3];
static uint16_t pixel;
static tv_bundle_t packets[4];
static session_t *open_session(const mb_tv_t *t,mb_tv_status_t *reason)
{
    *reason=MBTV_DEVICE;
    assert(allocs==frees && t->state==MBTV_WIFI);
    session_t *s=calloc(1,sizeof(*s));assert(s);
    memset(queue,0,sizeof(queue));
    allocs++;s->channel=t->channel;s->audio=queue;s->video=queue+1;s->free=queue+2;
    s->pixels=&pixel;halt=&s->stop;
    atomic_init(&s->state,MBTV_CONNECT);
    return s;
}
static bool decode(session_t *s,tv_bundle_t *b)
{
    assert(s && b);return !broken;
}
static void destroy(session_t *s)
{
    assert(s->net_done && s->audio_done);frees++;free(s);halt=NULL;
}
static void input(mb_view_t *v,mb_action_t a)
{
    mb_tv_t *t=&v->tv;mb_tv_tune(t,mb_tv_control(t,a));mb_tv_tick(v);
}
static void finished(mb_view_t *v)
{
    current->audio_done=true;current->net_done=true;mb_tv_tick(v);
}
static void fill(session_t *s)
{
    for(unsigned i=0;i<4;i++){
        tv_bundle_t *b=&packets[i];
        for(unsigned k=0;k<TV_BYTES;k+=2)b->pcm[k]=(uint8_t)(i+1);
        xQueueSend(s->audio,&b,0);
    }
}
int main(void)
{
    mb_view_t v={.page=LIVE_TV,.tv={.state=MBTV_OFF,.count=2,.channel=1}};
    mb_tv_tick(&v);assert(!allocs && !current);
    input(&v,ACT_TV_PLAY);assert(current && current->channel==1 && allocs==1);
    mb_tv_tick(&v);assert(v.tv.state==MBTV_CONNECT);
    fill(current);audio_worker(current);
    assert(writes==32 && last_sample==4 && current->audio_done);
    assert(current->video->n==1 && current->free->n==3 && current->video->items[0]==&packets[3]);
    current->stop=false;current->state=MBTV_LIVE;mb_tv_tick(&v);
    assert(v.tv.pixels==&pixel && v.tv.frame==1);
    input(&v,ACT_TV_NEXT);
    assert(fences==1 && current->detached && current->stop && pending==2 && !v.tv.pixels);
    /* A partial exit and stale worker fault must not revive old output. */
    current->fault=MBTV_DISCONNECTED;mb_tv_tick(&v);
    assert(v.tv.state==MBTV_WIFI && allocs==1 && !frees && !v.tv.pixels);
    finished(&v);assert(allocs==2 && frees==1 && current->channel==2);
    fill(current);abort_at=writes+2;audio_worker(current);
    assert(writes==34 && !current->video->n && current->audio_done);
    input(&v,ACT_DESKTOP);v.page=DESKTOP;finished(&v);
    assert(!current && !pending && frees==allocs && v.tv.state==MBTV_OFF && !v.tv.pixels);
    v.page=LIVE_TV;input(&v,ACT_TV_PLAY);
    fail(current,MBTV_SOURCE);finished(&v);assert(!current && v.tv.state==MBTV_SOURCE);
    input(&v,ACT_TV_PLAY);current->state=MBTV_LIVE;broken=true;
    tv_bundle_t *b=packets;xQueueSend(current->video,&b,0);mb_tv_tick(&v);
    assert(current->stop && !v.tv.pixels);finished(&v);assert(v.tv.state==MBTV_FORMAT);
    busy=true;input(&v,ACT_TV_PLAY);assert(pending && !current);
    now=6100000;mb_tv_tick(&v);assert(!pending && v.tv.state==MBTV_DEVICE);
    busy=false;input(&v,ACT_TV_PLAY);v.page=DESKTOP;mb_tv_tick(&v);
    assert(current->detached && current->stop && !pending);finished(&v);
    assert(!current && frees==allocs && !v.tv.pixels);
    for(int trial=0;trial<4;trial++){
        static const mb_page_t pages[]={STUDY_MENU,PLAYROOM,AQUARIUM,HOME};
        v.page=LIVE_TV;input(&v,ACT_TV_PLAY);
        assert(current && !current->stop);
        v.page=pages[trial];mb_tv_tick(&v);
        assert(current->detached && current->stop && !pending && !v.tv.pixels);
        finished(&v);
        unsigned requests=allocs;
        v.page=DESKTOP;mb_tv_tick(&v);
        v.page=LIVE_TV;mb_tv_tick(&v);
        assert(!current && allocs==requests && frees==requests);
    }
    puts("PASS: exact TV audio worker / retune / reaper on mock queues; latest frame, stale exit, 12.5-ms abort boundary, no overlapping sessions, release, failures");
}
