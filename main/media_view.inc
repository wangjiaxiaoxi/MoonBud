#include "xm_view.inc"
static void pod_tiles(painter *d,unsigned group)
{
    btn(d,83,107,100,47,MB_POD_PREV,BLUE,LIGHT);
    btn(d,397,107,100,47,MB_POD_NEXT,BLUE,LIGHT);
    label(d,MB_GROUP_0+group,240,104,MINT);
    unsigned start=pod_start(group);
    for(unsigned i=start;i<pod_start(group+1);i++){
        unsigned slot=i-start;
        int x=130+220*(slot%2),y=202+153*(slot/2);
        box(d,x-103,y-57,206,144,20,DARK);
#ifdef POD_COVERS
        for(int j=0;j<90;j++)
            memcpy(d->p+(y-45+j)*MB_W+x-45,pod_covers[i]+j*90,90*sizeof(uint16_t));
#else
        disk(d,x,y,39,BLUE);number(d,i+1,x,y,HONEY);
#endif
        label(d,MB_FEED_0+i,x,y+63,LIGHT);
    }
    for(unsigned j=0;j<POD_GROUPS;j++)disk(d,190+j*20,458,j==group?5:3,j==group?MINT:SOFT);
}
static void listening_setup(painter *d,const mb_view_t *v,const pod_session_t *s)
{
    const ne_view_t *n=&v->ne;
    box(d,28,82,424,100,22,DARK);
    if(n->source>=POD_ALBUMS){
        disk(d,80,132,39,BLUE);number(d,n->source-POD_ALBUMS+1,80,132,HONEY);
        xm_text(d,v->xm.items[n->source-POD_ALBUMS].name,141,338,110);
    }else{
#ifdef POD_COVERS
    for(int j=0;j<90;j++)
        memcpy(d->p+(87+j)*MB_W+35,pod_covers[n->source]+j*90,90*sizeof(uint16_t));
#else
    disk(d,80,132,39,BLUE);number(d,n->source+1,80,132,HONEY);
#endif
    label(d,MB_FEED_0+n->source,232,110,MINT);
    }
    if(s->first<n->count)display_name(d,141,430,150,n->rows[s->first],DARK,NE_NAME);
    btn(d,392,110,95,41,MB_IMM_CHANGE,BLUE,LIGHT);
    label(d,MB_IMM_PLAYMODE,240,209,SOFT);
    label(d,MB_IMM_TIMER,240,305,SOFT);
    for(unsigned i=0;i<3;i++){
        int x=96+144*i;
        btn(d,x,253,132,55,MB_IMM_MODE_0+i,s->mode==i?MINT:BLUE,s->mode==i?INK:LIGHT);
        btn(d,x,350,132,55,MB_IMM_TIME_0+i,s->timer==i?HONEY:BLUE,s->timer==i?INK:LIGHT);
    }
    btn(d,240,425,274,63,MB_IMM_START,MINT,INK);
}
static void media_screen(painter *d,const mb_view_t *v)
{
    bool radio=v->page==RADIO;
    const ne_view_t *n=&v->ne;
    const pod_session_t *s=&v->listening;
    if(!radio && s->until){
        btn(d,79,42,104,50,MB_DESK,BLUE,LIGHT);
        label(d,MB_IMM_ENTRY,190,42,MINT);
        ne_time(d,s->remaining,274,42);
        btn(d,397,42,112,49,MB_BACK,BLUE,LIGHT);
    }else if(!radio && n->state==NE_ENTRY && v->xm.mode==XM_HOME && v->net.wifi==VL_WIFI_UP){
        btn(d,79,42,104,50,MB_DESK,BLUE,LIGHT);
        btn(d,397,42,112,49,MB_BACK,BLUE,LIGHT);
    }else net_header(d,radio?MB_RADIO:s->setup?MB_IMM_SETUP:s->finished?MB_IMM_DONE:MB_PODCAST);
    if(v->net.wifi!=VL_WIFI_UP){
        label(d,MB_NE_OFF,240,213,LIGHT);
        btn(d,240,394,208,60,MB_PREFS,BLUE,LIGHT);return;
    }
    if(radio && n->state==NE_ENTRY){
        for(int i=0;i<MEDIA_CHANNELS;i++){
            int y=110+61*i;
            uint16_t accent=i==3 || i==5?HONEY:MINT;
            box(d,29,y-27,422,54,17,DARK);
            disk(d,64,y,18,BLUE);number(d,i+1,64,y,accent);
            label(d,MB_RADIO_0+i,183,y,LIGHT);
            label(d,MB_STATION_0+i,333,y,SOFT);
            for(int k=-8;k<=8;k++)row(d,408,y+k,10-abs(k),accent);
        }
        return;
    }
    if(!radio && n->state==NE_ENTRY){
        if(v->xm.mode!=XM_HOME)xm_screen(d,v);
        else{
            xm_button(d,240,42,176,"我的专辑  +",54);
            pod_tiles(d,pod_group(n->source));
        }
        return;
    }
    if(!radio && n->state==NE_LISTS && s->setup){listening_setup(d,v,s);return;}
    if(n->state==NE_ENTRY || n->state==NE_LISTS){
        bool list=n->state==NE_LISTS;
        if(list){
            if(n->source>=POD_ALBUMS)xm_text(d,v->xm.items[n->source-POD_ALBUMS].name,36,300,102);
            else label(d,MB_FEED_0+n->source,178,102,MINT);
            btn(d,381,101,130,46,MB_IMM_ENTRY,HONEY,INK);
        }else label(d,MB_RADIO_LIST,240,102,MINT);
        unsigned count=list?n->count:MEDIA_CHANNELS;
        for(unsigned i=0;i<count && i<NE_ROWS;i++){
            int y=159+66*i;
            box(d,29,y-28,422,57,18,DARK);
            if(!radio && !list){
                box(d,43,y-17,63,34,14,i<3?RGB(0x403467):RGB(0x194C58));
                label(d,i<3?MB_FEED_BED:MB_FEED_SCI,74,y,i<3?HONEY:MINT);
            }else{
                disk(d,65,y,18,BLUE);
                number(d,i+1,65,y,radio?MINT:HONEY);
            }
            if(list)display_name(d,99,435,y,n->rows[i],DARK,NE_NAME);
            else{
                label(d,(radio?MB_RADIO_0:MB_FEED_0)+i,234,y,LIGHT);
                for(int k=-8;k<=8;k++)row(d,409,y+k,10-(k<0?-k:k),radio?MINT:HONEY);
            }
        }
        return;
    }
    if(n->state==NE_FETCH || n->state==NE_FAIL){
        label(d,n->state==NE_FETCH?MB_FEED_LOADING:MB_MEDIA_ERROR,240,222,LIGHT);
        if(!radio && n->state==NE_FAIL && n->source>=POD_ALBUMS)
            xm_text(d,"请检查网络或专辑是否公开",112,435,278);
        if(n->state==NE_FAIL)btn(d,240,399,220,61,MB_MEDIA_RETRY,BLUE,LIGHT);
        return;
    }
    box(d,28,90,424,208,29,DARK);
    if(!radio && !s->until && n->source>=POD_ALBUMS)
        xm_text(d,v->xm.items[n->source-POD_ALBUMS].name,47,436,114);
    else label(d,!radio && s->until?MB_IMM_MODE_0+s->mode:(radio?MB_RADIO_0:MB_FEED_0)+n->source,240,radio?128:114,LIGHT);
    if(radio){
        for(int i=0;i<=40;i++){
            int h=i%8==0?27:i%4==0?18:10;
            box(d,79+8*i,207-h,3,h,1,i%8==0?MINT:BLUE);
        }
        box(d,77+64*n->source,164,7,52,3,HONEY);
    }else{
        display_name(d,47,436,152,n->title,DARK,NE_NAME);
        if(n->state==NE_PLAYING || n->state==NE_PAUSED){
            btn(d,139,202,176,50,MB_POD_BACK,BLUE,LIGHT);
            btn(d,341,202,176,50,MB_POD_FORWARD,BLUE,LIGHT);
        }
    }
    if(n->state==NE_PLAYING || n->state==NE_PAUSED){
        label(d,radio?MB_RADIO_LIVE:n->state==NE_PAUSED?MB_NE_PAUSED:MB_NE_PLAYING,101,257,MINT);
        ne_time(d,n->seconds,232,257);
        if(radio){
            box(d,309,232,119,50,17,BLUE);
            if(s->until)ne_time(d,s->remaining,369,257);
            else label(d,MB_RADIO_SLEEP,369,257,LIGHT);
        }
        if(!radio && n->duration)ne_time(d,n->duration,365,257);
    }else label(d,n->state==NE_BUFFER?MB_NE_LOADING:n->state==NE_END?MB_NE_STOPPED:MB_MEDIA_ERROR,240,257,HONEY);
    scale(d,MB_VOL,342,v->pref.volume);
    btn(d,89,426,112,62,radio?MB_RADIO_PREV:MB_FEED_PREV,BLUE,LIGHT);
    btn(d,240,426,154,62,n->state==NE_PLAYING?(radio?MB_RADIO_STOP:MB_PAUSE):
        n->state==NE_BUFFER?MB_NE_LOADING:n->state==NE_PAUSED?MB_NE_NOW:MB_PLAY,MINT,INK);
    btn(d,391,426,112,62,radio?MB_RADIO_NEXT:MB_FEED_NEXT,BLUE,LIGHT);
}
static mb_action_t media_hit(const mb_view_t *v,int x,int y)
{
    if(x>=341 && x<454 && y>=15 && y<69)return ACT_BACK;
    const ne_view_t *n=&v->ne;
    if(v->net.wifi!=VL_WIFI_UP)return x>=136 && x<344 && y>=364 && y<424?ACT_SETTINGS:ACT_NONE;
    if(v->page==RADIO && n->state==NE_ENTRY){
        if(x<29 || x>=451 || y<83 || y>=449 || (y-83)%61>=54)return ACT_NONE;
        int i=(y-83)/61;
        return i==5?ACT_RADIO_LAST:(mb_action_t)(ACT_NE_ROW_0+i);
    }
    if(v->page==RADIO && n->state==NE_PLAYING && x>=309 && x<428 && y>=232 && y<282)
        return ACT_RADIO_TIMER;
    if(v->page==PODCAST && n->state==NE_LISTS){
        if(v->listening.setup){
            if(x>=28 && x<452 && y>=82 && y<182)return ACT_IMMERSE_PICK;
            if(x>=103 && x<377 && y>=394 && y<457)return ACT_IMMERSE_START;
            if(x<30 || x>=450 || (x-30)%144>=132)return ACT_NONE;
            int slot=(x-30)/144;
            if(y>=226 && y<281)return (mb_action_t)(ACT_IMMERSE_MODE+slot);
            if(y>=323 && y<378)return (mb_action_t)(ACT_IMMERSE_MIN+slot);
            return ACT_NONE;
        }
        if(x>=316 && x<446 && y>=78 && y<124)return ACT_IMMERSE;
    }
    if(v->page==PODCAST && n->state==NE_ENTRY){
        if(v->xm.mode!=XM_HOME)return xm_hit(&v->xm,x,y);
        if(x>=152 && x<328 && y>=20 && y<64)return ACT_XM_MINE;
        if(y>=84 && y<131)return x>=33 && x<133?ACT_POD_GROUP_PREV:x>=347 && x<447?ACT_POD_GROUP_NEXT:ACT_NONE;
        if(x<27 || x>=453 || y<145 || y>=442 || (x-27)%220>=206 || (y-145)%153>=144)return ACT_NONE;
        unsigned slot=(y-145)/153*2+(x-27)/220,group=pod_group(n->source);
        return pod_start(group)+slot<pod_start(group+1)?(mb_action_t)(ACT_NE_ROW_0+slot):ACT_NONE;
    }
    if(n->state==NE_ENTRY || n->state==NE_LISTS){
        if(x<29 || x>=451 || y<131 || y>=452 || (y-131)%66>=57)return ACT_NONE;
        unsigned i=(y-131)/66;
        return i<(n->state==NE_ENTRY?MEDIA_CHANNELS:n->count)?(mb_action_t)(ACT_NE_ROW_0+i):ACT_NONE;
    }
    if(n->state==NE_FAIL && x>=130 && x<350 && y>=369 && y<430)return ACT_NE_RETRY;
    if(n->state<NE_READY)return ACT_NONE;
    if(v->page==PODCAST && (n->state==NE_PLAYING || n->state==NE_PAUSED) && y>=177 && y<227)
        return x>=51 && x<227?ACT_POD_BACK:x>=253 && x<429?ACT_POD_FORWARD:ACT_NONE;
    if(y>=307 && y<377)return x>=119 && x<191?ACT_VOL_DN:x>=362 && x<434?ACT_VOL_UP:ACT_NONE;
    if(y>=395 && y<457){
        if(x>=33 && x<145)return ACT_SONG_BACK;
        if(x>=335 && x<447)return ACT_SONG_NEXT;
        if(x>=163 && x<317 && n->state!=NE_BUFFER)return ACT_PLAY;
    }
    return ACT_NONE;
}
