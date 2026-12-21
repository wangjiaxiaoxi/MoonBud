/* Rendered by MoonBud's existing RGB565 backbuffer. No second LVGL display. */
_Static_assert(MB_TV_ASCII_126-MB_TV_ASCII_33==93,"printable station aliases");
static void tv_alias(painter *d,const char *s)
{
    unsigned n=0;
    while(n<MBTV_NAME && s[n])n++;
    for(unsigned i=0;i<n;i++){
        unsigned c=(unsigned char)s[i];
        if(c>=33 && c<=126)
            label(d,MB_TV_ASCII_33+c-33,246+(int)i*15-((int)n-1)*15/2,42,LIGHT);
    }
}
static void tv_logo(painter *d,int x,int y,uint16_t tone)
{
    box(d,x-18,y-15,36,27,6,tone);
    box(d,x-15,y-12,30,21,4,INK);
    for(int k=-6;k<=6;k++)row(d,x-4,y-2+k,11-(k<0?-k:k)*3/2,tone);
    box(d,x-9,y+15,18,3,1,tone);
}
static void tv_entry(painter *d)
{
    box(d,171,10,138,48,22,RGB(0x39325F));
    tv_logo(d,198,34,HONEY);label(d,MB_NE_TV,263,34,LIGHT);
}
static void tv_picture(painter *d,const uint16_t *pixels)
{
    /* 320x180 -> 432x243; nearest neighbour, exact 16:9 aspect, no crop. */
    for(int y=0;y<243;y++){
        uint16_t *out=d->p+(y+72)*MB_W+24;
        const uint16_t *in=pixels+(y*TV_HEIGHT/243)*TV_WIDTH;
        for(int x=0;x<432;x++)out[x]=in[x*TV_WIDTH/432];
    }
}
static void tv_screen(painter *d,const mb_view_t *v)
{
    const mb_tv_t *t=&v->tv;
    static const unsigned title[]={
        MB_TV_APP,MB_TV_EMPTY,MB_TV_INVALID,MB_TV_OFF,
        MB_TV_WIFI,MB_TV_CONNECT,MB_TV_BUFFER,MB_TV_BUFFER,
        MB_TV_DISCONNECTED,MB_TV_SOURCE,MB_TV_FORMATNET,MB_TV_FORMAT,MB_TV_DEVICE,MB_TV_RELOAD
    };
    if(!t->count){
        label(d,MB_TV_APP,240,42,LIGHT);
        box(d,24,96,432,317,30,DARK);
        tv_logo(d,240,167,HONEY);label(d,title[t->state],240,225,LIGHT);
        label(d,MB_TV_CARD,240,279,SOFT);label(d,MB_TV_REBOOT,240,321,MINT);
        return;
    }
    tv_alias(d,t->names[t->channel-1]);
    disk(d,380,42,5,t->state==MBTV_LIVE && t->pixels?MINT:SOFT);
    number(d,t->channel,402,42,MINT);disk(d,421,42,2,SOFT);number(d,t->count,440,42,SOFT);
    if(t->state==MBTV_LIVE && t->pixels)tv_picture(d,t->pixels);
    else {
        box(d,24,72,432,243,24,DARK);
        bool fail=t->state>=MBTV_DISCONNECTED;
        tv_logo(d,240,139,fail?SUNSET:HONEY);
        label(d,title[t->state],240,196,fail?SUNSET:LIGHT);
        unsigned note=MB_TV_NOTE;
        if(fail)note=t->state==MBTV_NETWORK?MB_TV_CHECKWIFI:
                     t->state==MBTV_DEVICE?MB_TV_CHECKHW:
                     t->state==MBTV_RELOAD?MB_TV_REBOOT:MB_TV_CHECKPC;
        label(d,note,240,245,SOFT);
    }
    bool on=mb_tv_running(t);
    btn(d,89,351,130,60,MB_TV_PREV,t->count>1 && t->state!=MBTV_RELOAD?BLUE:DARK,t->count>1 && t->state!=MBTV_RELOAD?LIGHT:SOFT);
    btn(d,240,351,146,60,on?MB_TV_STOP:t->state>=MBTV_DISCONNECTED?MB_TV_RETRY:MB_PLAY,
        on?HONEY:t->state==MBTV_RELOAD?DARK:MINT,t->state==MBTV_RELOAD?SOFT:INK);
    btn(d,391,351,130,60,MB_TV_NEXT,t->count>1?BLUE:DARK,t->count>1?LIGHT:SOFT);
    setting_step(d,65,426,false,v->pref.volume>0);
    setting_step(d,415,426,true,v->pref.volume<MB_VOLUME_MAX);
    box(d,119,396,242,60,20,DARK);
    if(v->pref.volume){
        label(d,MB_VOL,162,426,LIGHT);
        percent(d,v->pref.volume,245,426);
        label(d,MB_TV_MUTE,331,426,SOFT);
    }else label(d,MB_UNMUTE,240,426,HONEY);
}
