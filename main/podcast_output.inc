/* Consume the same 16 kHz mono stream for MP3 and M4A. Never jump to
 * arbitrary HTTP offsets inside an AAC container or an MP3 bit reservoir. */
static bool pod_output(ne_client_t *c,const int16_t *src,size_t n,const atomic_bool *paused,
                       const atomic_bool *stop,uint32_t *next,void (*progress)(ne_client_t *,uint32_t))
{
    pod_cursor_t *p=&c->cursor;
    while(n && playable(c,paused)){
        unsigned request=atomic_exchange(c->seek,0);
        if(request){
            pod_jump(p,request-1);
            *next=0;
            if(p->reopen)return false;
        }
        if(p->position>p->decoded){
            size_t k=p->position-p->decoded;
            if(k>n)k=n;
            pod_append(p,src,k);src+=k;n-=k;
            continue;
        }
        bool cached=p->position<p->decoded;
        size_t count=n;
        const int16_t *samples=src;
        if(cached){
            size_t at=p->position%POD_HISTORY;
            count=p->decoded-p->position;
            if(count>POD_HISTORY-at)count=POD_HISTORY-at;
            if(count>1024)count=1024;
            samples=p->history+at;
        }
        int wrote=mb_tv_write(samples,count,stop);
        if(wrote<0 || (size_t)wrote>count)return false;
        if(!wrote){vTaskDelay(pdMS_TO_TICKS(15));continue;}
        if(!cached){pod_append(p,src,wrote);src+=wrote;n-=wrote;}
        p->position+=wrote;
        if(p->position>=*next){progress(c,p->position/16);*next=p->position+4000;}
    }
    return ne_active(c);
}
