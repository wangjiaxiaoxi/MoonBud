static void history_clock(painter *d,int x,int y,uint16_t c)
{
    ep_ring(d,x,y,12,c,false);
    ep_line(d,x,y-6,x,y,c);ep_line(d,x,y,x+5,y+3,c);
    ep_line(d,x-13,y-11,x-13,y-4,c);ep_line(d,x-13,y-4,x-6,y-4,c);
}
static void mini_draw(painter *d,const mb_view_t *v)
{
    const mini_t *m=&v->mini;
    uint16_t ink=d->court?COCOA:LIGHT,accent=d->court?JADE:MINT;
    if(!v->shade)history_clock(d,146,33,d->court?COCOA:SOFT);
    if(!m->owner)return;
    const ne_view_t *n=&v->ne;
    int y=v->shade?MINI_SHADE_Y:MINI_Y;
    if(d->court)glass(d,240,y,438,56,25,IVORY);
    else{
        panel(d,21,y-28,438,56,25,RGB(0x426077));
        panel(d,22,y-27,436,54,24,RGB(0x172F4C));
    }
    if(!listen_cover(d,v,52,y,36)){
        disk(d,52,y,18,RGB(0x081626));ep_ring(d,52,y,13,RGB(0x39506B),false);
        disk(d,52,y,7,RGB(0xEA5463));disk(d,52,y,2,IVORY);
    }
    if(m->owner==RADIO && n->source<MEDIA_CHANNELS)label(d,MB_RADIO_0+n->source,162,y,ink);
    else if(!n->title[0])label(d,MB_NE_LOADING,162,y,ink);
    else{
        lyric_row(d,n->title,165,y-4,173,18,1,ink,NULL);
        if(n->duration){
            panel(d,85,y+13,161,3,1,d->court?RGB(0xC3AC98):RGB(0x45617C));
            int w=(int)(161ULL*(n->seconds<n->duration?n->seconds:n->duration)/n->duration);
            if(w)box(d,85,y+13,w,3,1,accent);
        }
    }
    if(n->state==NE_PLAYING){
        panel(d,280,y-10,6,20,2,accent);panel(d,292,y-10,6,20,2,accent);
    }else if(n->state==NE_BUFFER || n->state==NE_FETCH){
        for(int i=-1;i<=1;i++)disk(d,289+i*8,y,2,accent);
    }else lyric_triangle(d,291,y,1,12,accent);
    lyric_triangle(d,351,y,1,10,ink);box(d,360,y-10,4,21,1,ink);
    ep_line(d,409,y-7,423,y+7,ink);ep_line(d,409,y+7,423,y-7,ink);
}
static void history_draw(painter *d,const mb_view_t *v)
{
    d->warm_ui=d->court!=NULL;
    const mini_t *m=&v->mini;
    uint16_t ink=d->court?COCOA:LIGHT,sub=d->court?WALNUT:SOFT;
    btn(d,78,42,104,48,MB_BACK,BLUE,LIGHT);
    lyric_row(d,"播放历史",240,42,186,24,1,ink,NULL);
    if(m->confirm){
        lyric_row(d,"停止播放并清空历史和断点？",240,212,409,22,2,ink,NULL);
        box(d,140,310,200,58,24,d->court?IVORY:BLUE);
        lyric_row(d,"确认清空",240,339,174,21,1,d->court?BRICK:SUNSET,NULL);
        return;
    }
    if(!m->list || !m->list->row[0].id){
        history_clock(d,240,200,sub);lyric_row(d,"暂时没有播放记录",240,252,384,21,1,sub,NULL);
    }else{
        lyric_row(d,"清空",401,42,100,20,1,sub,NULL);
        for(int i=0;i<RECENT_ROWS;i++){
            const recent_item_t *r=&m->list->row[m->page*RECENT_ROWS+i];
            if(!r->id)break;
            int y=116+i*79;
            if(d->court)glass(d,240,y,426,71,20,IVORY);
            else panel(d,27,y-35,426,71,20,DARK);
            if(r->owner==RADIO)label(d,MB_RADIO_0+r->source,48+mb_sprites[MB_RADIO_0+r->source].w/2,y-12,ink);
            else display_name(d,48,395,y-12,r->title,DARK,NE_NAME);
            const char *kind=r->owner==RADIO?"收音机":r->owner==PODCAST?"喜马拉雅":ne_episodes(r->source)?"网易云播客":"网易云音乐";
            char line[64];
            if(r->seconds)snprintf(line,sizeof line,"%s   ·   %u:%02u",kind,(unsigned)(r->seconds/60),(unsigned)(r->seconds%60));
            else snprintf(line,sizeof line,"%s",kind);
            display_name(d,48,391,y+14,line,DARK,sizeof line);
            lyric_triangle(d,419,y,1,10,d->court?JADE:MINT);
        }
        if(m->list->row[RECENT_ROWS].id)
            btn(d,389,431,124,45,m->page?MB_WIFI_PREV:MB_WIFI_NEXT,BLUE,LIGHT);
    }
    const char *hint=m->offline?"请先联网再试":m->storage_error?"本机保存失败":"仅保留最近 8 条";
    lyric_row(d,hint,157,431,247,18,1,sub,NULL);
}
