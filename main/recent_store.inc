/* The audio worker never writes flash. Only the UI task owns the snapshots.
 * The playback lock protects recent, pending_replay and revision. */
#ifdef ESP_PLATFORM
#include "nvs.h"
#endif
static recent_log_t recent,history_screen,checkpoint;
static recent_item_t current_item,pending_replay;
static unsigned recent_revision,persisted,urgent;
static int64_t next_checkpoint;
static bool first_sample;
static bool recent_match(const recent_item_t *a,const recent_item_t *b)
{
    return a->id && a->owner==b->owner && a->id==b->id &&
        (a->owner!=PODCAST || a->album==b->album);
}
static uint64_t episode_key(const mb_episode_t *episode)
{
    uint64_t k=14695981039346656037ULL;
    for(const unsigned char *s=(const unsigned char *)episode->name;*s;s++)k=(k^*s)*1099511628211ULL;
    return (k^episode->duration)|1;
}
static unsigned recent_begin(recent_item_t item)
{
    current_item=item;first_sample=true;
    unsigned pos=0;
    taskENTER_CRITICAL(&lock);
    for(unsigned i=0;i<RECENT_MAX;i++)if(recent_match(&recent.row[i],&item)){
        pos=recent.row[i].seconds;break;
    }
    taskEXIT_CRITICAL(&lock);
    return pos<86400 && (!item.duration || pos+2<item.duration)?pos:0;
}
/* Called under lock, only after PCM has actually reached the audio device. */
static void recent_progress(unsigned seconds)
{
    if(!current_item.id)return;
    recent_item_t *r=recent.row;
    if(first_sample){
        first_sample=false;
        unsigned i=0;
        while(i<RECENT_MAX-1 && !recent_match(&r[i],&current_item))i++;
        memmove(r+1,r,i*sizeof *r);*r=current_item;
        urgent=++recent_revision;
    }
    if(r->owner!=RADIO && recent_match(r,&current_item) && r->seconds!=seconds){
        r->seconds=seconds;recent_revision++;
    }
}
static void recent_complete(void)
{
    taskENTER_CRITICAL(&lock);
    if(!first_sample && recent_match(&recent.row[0],&current_item)){
        recent.row[0].seconds=0;urgent=++recent_revision;
    }
    taskEXIT_CRITICAL(&lock);
}
static void recent_clear(bool netease_only)
{
    taskENTER_CRITICAL(&lock);
    unsigned keep=0;
    if(netease_only)for(unsigned i=0;i<RECENT_MAX;i++)
        if(recent.row[i].id && recent.row[i].owner!=NETEASE)recent.row[keep++]=recent.row[i];
    memset(recent.row+keep,0,(RECENT_MAX-keep)*sizeof(recent_item_t));
    urgent=++recent_revision;
    taskEXIT_CRITICAL(&lock);
}
#ifdef ESP_PLATFORM
static bool recent_valid(const recent_item_t *r)
{
    return !r->id || (memchr(r->title,0,sizeof r->title) && memchr(r->artist,0,sizeof r->artist) &&
        r->seconds<86400 && r->duration<86400 &&
        ((r->owner==NETEASE && r->source<=NE_BLUEY_SHOW) ||
         (r->owner==PODCAST && r->source<XM_TOTAL) || (r->owner==RADIO && r->source<MEDIA_CHANNELS)));
}
#endif
void mb_history_init(mb_view_t *v)
{
    v->mini.list=&history_screen;
#ifdef ESP_PLATFORM
    nvs_handle_t h;
    if(nvs_open("mb_recent",NVS_READONLY,&h)!=ESP_OK)return;
    size_t n=sizeof recent;
    bool ok=nvs_get_blob(h,"audio_v1",&recent,&n)==ESP_OK && n==sizeof recent;
    nvs_close(h);
    for(unsigned i=0;ok && i<RECENT_MAX;i++)ok=recent_valid(&recent.row[i]);
    if(!ok)memset(&recent,0,sizeof recent);
#endif
}
void mb_history_sync(mb_view_t *v,int64_t now,bool flush)
{
    taskENTER_CRITICAL(&lock);
    unsigned revision=recent_revision;
    bool save=revision!=persisted && (flush || now>=next_checkpoint || (urgent && !v->mini.storage_error));
    if(save){checkpoint=recent;urgent=0;}
    taskEXIT_CRITICAL(&lock);
    if(!save)return;
    next_checkpoint=now+60000000;
    bool ok=true;
#ifdef ESP_PLATFORM
    nvs_handle_t h;
    ok=nvs_open("mb_recent",NVS_READWRITE,&h)==ESP_OK;
    if(ok){
        ok=nvs_set_blob(h,"audio_v1",&checkpoint,sizeof checkpoint)==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
    }
#endif
    if(ok)persisted=revision;
    v->mini.storage_error=!ok;
}
