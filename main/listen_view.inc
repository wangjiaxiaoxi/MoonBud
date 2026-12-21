/* Keep the player running in its original page. This surface owns only input and paint. */
static void ep_lock_label(painter *d,uint16_t ink)
{
    panel(d,184,26,112,44,22,d->court?IVORY:BLUE);
    lyric_row(d,"锁屏",240,48,94,21,1,ink,NULL);
}
static bool listen_cover(painter *d,const mb_view_t *v,int x,int y,int size)
{
    int owner=v->mini.owner?v->mini.owner:v->page;
    uint16_t *dst=d->p+(y-size/2)*MB_W+x-size/2;
    bool ok=false;
#ifdef POD_COVERS
    if(owner==PODCAST && v->ne.source<POD_ALBUMS){
        const uint16_t *image=pod_covers[v->ne.source];
        for(int j=0;j<size;j++)for(int i=0;i<size;i++)
            dst[j*MB_W+i]=image[(90*j/size)*90+90*i/size];
        ok=true;
    }
#endif
#ifdef ESP_PLATFORM
    if(owner==NETEASE && size==36)ok=ne_cover_small(v->ne.cover,dst,MB_W);
#endif
    (void)owner;
    if(ok)for(int j=0;j<size;j++){
        uint16_t *line=dst+j*MB_W;
        int inset=glass_inset(j,size,size/8);
        for(int k=0;k<inset;k++){line[k]=line[-1];line[size-1-k]=line[size];}
    }
    return ok;
}
static void listen_draw(painter *d,const mb_view_t *v)
{
    const ne_view_t *n=&v->ne;
    int owner=v->mini.owner?v->mini.owner:v->page;
    bool radio=owner==RADIO;
    uint16_t ink=d->court?COCOA:LIGHT,sub=d->court?WALNUT:SOFT,accent=d->court?JADE:MINT;
    d->warm_ui=false;
    if(d->court)glass(d,240,241,438,378,40,IVORY);
    else box(d,0,0,480,480,0,RGB(0x0C1B32));
    status_parts(d,v,100,347,33);
    const char *source=radio?"收音机":owner==PODCAST?"喜马拉雅":ne_episodes(n->source)?"网易云播客":"网易云音乐";
    lyric_row(d,source,240,33,194,20,1,ink,NULL);
    if(!listen_cover(d,v,240,146,144))ep_art(d,n);
    if(radio && n->source<MEDIA_CHANNELS)label(d,MB_RADIO_0+n->source,240,249,ink);
    else lyric_row(d,n->title,240,249,390,25,1,ink,NULL);
    if(n->state==NE_BUFFER)label(d,MB_NE_LOADING,240,284,sub);
    else if(radio)lyric_row(d,n->state==NE_PAUSED?"已暂停":"直播中",240,284,240,19,1,sub,NULL);
    else if(owner==PODCAST && n->source<POD_ALBUMS)label(d,MB_FEED_0+n->source,240,284,sub);
    else lyric_row(d,n->artist,240,284,386,19,1,sub,NULL);
    if(n->duration && !radio){
        int w=(int)(210ULL*(n->seconds<n->duration?n->seconds:n->duration)/n->duration);
        panel(d,135,315,210,5,2,d->court?RGB(0xBFAD99):RGB(0x405779));
        if(w)box(d,135,315,w,5,2,accent);
        disk(d,135+w,317,6,accent);
        ne_time(d,n->seconds,85,317);ne_time(d,n->duration,395,317);
    }
    int cy=381;
    for(int dir=-1;dir<=1;dir+=2){
        if(mb_listen_episode(v) && n->state!=NE_BUFFER)ep_skip(d,240+dir*177,cy,dir,sub);
        int cx=240+dir*101;
        lyric_triangle(d,cx,cy,dir,15,ink);
        panel(d,cx+dir*11-2,cy-15,5,31,2,ink);
    }
    disk(d,240,cy,35,accent);
    uint16_t mark=d->court?WHITE:INK;
    if(n->state==NE_BUFFER){
        for(int i=-1;i<=1;i++)disk(d,240+i*10,cy,3,mark);
    }else if(n->state==NE_PLAYING){
        panel(d,229,cy-13,7,26,3,mark);panel(d,244,cy-13,7,26,3,mark);
    }else lyric_triangle(d,244,cy,1,16,mark);
    lyric_row(d,"上滑解锁",240,449,196,18,1,ink,NULL);
    panel(d,204,468,72,4,2,sub);
}
static mb_action_t listen_hit(const mb_view_t *v,int x,int y)
{
    if(x>=153 && x<327 && y>=66 && y<227)return ACT_MINI_OPEN;
    if(y<343 || y>=421 || v->ne.state==NE_BUFFER)return ACT_NONE;
    if(mb_listen_episode(v)){
        if(abs(x-63)<=30)return ACT_POD_BACK;
        if(abs(x-417)<=30)return ACT_POD_FORWARD;
    }
    if(abs(x-240)<=42)return ACT_MINI_PLAY;
    if(abs(x-139)<=40)return ACT_MINI_PREV;
    if(abs(x-341)<=40)return ACT_MINI_NEXT;
    return ACT_NONE;
}
