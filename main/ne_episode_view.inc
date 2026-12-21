/* Podcast playback has its own navigation and does not share the list hit map. */
enum { EP_X=123, EP_Y=356, EP_STEP=58, EP_RADIUS=27, EP_TOOLS=431, EP_GAP=88 };
static void ep_line(painter *d,int x,int y,int x2,int y2,uint16_t color)
{
    int dx=x2-x,dy=y2-y,n=max(abs(dx),abs(dy));
    for(int i=0;i<=n;i++)disk(d,x+(n?dx*i/n:0),y+(n?dy*i/n:0),1,color);
}
static void ep_ring(painter *d,int x,int y,int r,uint16_t c,bool gap)
{
    for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++){
        if(gap && j<-5 && abs(i)<8)continue;
        int a=i*i+j*j;
        if(a<=(r+1)*(r+1) && a>=(r-1)*(r-1))d->p[(y+j)*MB_W+x+i]=c;
    }
}
static void ep_arrow(painter *d,int x,int y,int dir,uint16_t c)
{
    ep_line(d,x-dir*5,y-5,x,y,c);ep_line(d,x-dir*5,y+5,x,y,c);
}
static void ep_mode(painter *d,int x,int y,int mode,uint16_t c)
{
    if(mode==NE_SHUFFLE){
        for(int i=-1;i<=1;i+=2){
            ep_line(d,x-13,y-i*8,x-7,y-i*8,c);
            ep_line(d,x-7,y-i*8,x+6,y+i*8,c);
            ep_line(d,x+6,y+i*8,x+14,y+i*8,c);
            ep_arrow(d,x+14,y+i*8,1,c);
        }
    }else if(mode==NE_ORDER){
        for(int i=-1;i<2;i++)ep_line(d,x-13,y+i*9,x+13,y+i*9,c);
        ep_arrow(d,x+13,y+9,1,c);
    }else{
        for(int i=-1;i<=1;i+=2){
            ep_line(d,x-i*13,y+i*3,x-i*13,y-i*6,c);
            ep_line(d,x-i*13,y-i*6,x-i*9,y-i*10,c);
            ep_line(d,x-i*9,y-i*10,x+i*10,y-i*10,c);
            ep_arrow(d,x+i*10,y-i*10,i,c);
        }
        if(mode==NE_REPEAT_ONE){
            ep_line(d,x,y-4,x,y+4,c);ep_line(d,x-3,y-1,x,y-4,c);
        }
    }
}
static void ep_skip(painter *d,int x,int y,int dir,uint16_t ink)
{
    ep_ring(d,x,y,17,ink,true);
    ep_line(d,x-dir*9,y-15,x+dir*2,y-15,ink);
    ep_arrow(d,x+dir*2,y-15,dir,ink);
    lyric_row(d,"15",x,y+2,25,16,1,ink,NULL);
}
static void ep_tools(painter *d,const ne_view_t *n,uint16_t c,uint16_t accent)
{
    int y=EP_TOOLS;
    ep_mode(d,240-2*EP_GAP,y,n->mode,c);
    uint16_t skip=n->state==NE_PLAYING || n->state==NE_PAUSED?c:d->court?RGB(0xAD9886):RGB(0x61728A);
    for(int i=-1;i<=1;i+=2){
        int x=240+i*EP_GAP;
        ep_skip(d,x,y,i,skip);
    }
    uint16_t clock=n->timer?accent:c;
    int ty=n->timer?y-9:y;
    ep_ring(d,240,ty,13,clock,false);
    ep_line(d,240,ty-7,240,ty,clock);ep_line(d,240,ty,245,ty+3,clock);
    ep_line(d,237,ty-17,243,ty-17,clock);
    if(n->timer){
        const char *minutes=n->timer==1?"15 min":n->timer==2?"30 min":"60 min";
        lyric_row(d,minutes,240,y+16,78,16,1,clock,NULL);
    }
    for(int i=-1;i<=1;i++){
        int x=240+2*EP_GAP;
        disk(d,x-13,y+i*10,2,c);ep_line(d,x-5,y+i*10,x+14,y+i*10,c);
    }
}
static void ep_art(painter *d,const ne_view_t *n)
{
    const int cx=240,cy=146,r=NE_EP_ART/2;
    bool cover=false;
#if defined(ESP_PLATFORM) || defined(MB_TEST_NE_TILES)
    if(n->cover)cover=ne_cover_draw(n->cover,NE_TILES,d->p+(cy-r)*MB_W+cx-r,MB_W);
#else
    (void)n;
#endif
    if(cover){
        for(int j=0;j<NE_EP_ART;j++){
            int inset=glass_inset(j,NE_EP_ART,16);
            uint16_t *line=d->p+(cy-r+j)*MB_W;
            for(int k=0;k<inset;k++){
                line[cx-r+k]=line[cx-r-1];line[cx+r-1-k]=line[cx+r];
            }
        }
        return;
    }
    /* Vinyl grooves and two diffuse highlights when the CDN is unavailable. */
    for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++){
        int s=i*i+j*j;
        if(s>r*r)continue;
        int gleam=max(0,18-abs(i+2*j)/3);
        uint16_t tone=tint(RGB(0x0C101D),RGB(0x596780),gleam);
        if((s/120)%4==0)tone=tint(tone,RGB(0x93AAC2),3);
        d->p[(cy+j)*MB_W+cx+i]=tone;
    }
    ep_ring(d,cx,cy,r,RGB(0x46536B),false);
    disk(d,cx,cy,28,RGB(0xD6394D));disk(d,cx,cy,6,RGB(0x141928));
}
static void episode_screen(painter *d,const ne_view_t *n)
{
    uint16_t ink=d->court?COCOA:LIGHT,muted=d->court?WALNUT:SOFT;
    uint16_t accent=d->court?BRICK:RGB(0xFF8993);
    if(d->court){
        for(int i=0;i<MB_W*MB_H;i++)d->p[i]=tint(d->p[i],IVORY,17);
    }
    ep_line(d,52,31,41,42,ink);ep_line(d,41,42,52,53,ink);
    label(d,MB_NE_PODS,240,42,ink);
    ep_line(d,353,34,369,30,ink);ep_line(d,353,37,369,33,ink);
    ep_line(d,353,34,353,50,ink);ep_line(d,369,30,369,46,ink);
    disk(d,349,50,5,ink);disk(d,365,46,5,ink);
    ep_line(d,419,42,432,30,ink);ep_line(d,432,30,445,42,ink);
    for(int i=-1;i<=1;i+=2)ep_line(d,432+i*10,41,432+i*10,53,ink);
    ep_line(d,422,53,442,53,ink);ep_line(d,432,48,432,53,ink);
    ep_art(d,n);
    lyric_row(d,n->title,240,259,428,25,2,ink,NULL);
    if(n->state==NE_BLOCKED || n->state==NE_INTERRUPTED || n->state==NE_END)
        label(d,n->state==NE_BLOCKED?MB_NE_BLOCKED:n->state==NE_END?MB_NE_STOPPED:MB_NE_AUDIOERR,240,304,accent);
    else if(n->state==NE_BUFFER)label(d,MB_NE_LOADING,240,304,muted);
    else lyric_row(d,n->artist,240,304,412,19,1,muted,NULL);
    for(int dir=-1;dir<=1;dir+=2){
        int cx=EP_X+dir*EP_STEP;
        for(int i=0;i<16;i++){
            int half=11-i*2/3;
            box(d,cx+dir*(i-10),EP_Y-half,1,2*half+1,0,ink);
        }
        panel(d,cx+dir*9-2,EP_Y-11,4,23,2,ink);
    }
    bool waiting=n->state==NE_BUFFER;
    uint16_t fill=waiting?(d->court?IVORY:BLUE):d->court?RGB(0xAD3833):RGB(0xD42C4A);
    panel(d,EP_X-EP_RADIUS,EP_Y-EP_RADIUS,2*EP_RADIUS,2*EP_RADIUS,EP_RADIUS,fill);
    if(waiting){
        for(int i=-1;i<=1;i++)disk(d,EP_X+i*9,EP_Y,3,ink);
    }else if(n->state==NE_PLAYING){
        panel(d,EP_X-8,EP_Y-10,5,20,2,WHITE);
        panel(d,EP_X+3,EP_Y-10,5,20,2,WHITE);
    }else{
        for(int y=-10;y<=10;y++)row(d,EP_X-6,EP_Y+y,18-abs(y)*5/3,WHITE);
    }
    int left=223,width=203,y=EP_Y-12;
    int w=n->duration?(int)((uint64_t)width*(n->seconds<n->duration?n->seconds:n->duration)/n->duration):0;
    box(d,left,y-2,width,5,2,d->court?RGB(0xBBA693):RGB(0x53617A));
    if(w>2)box(d,left,y-2,w,5,2,accent);
    if(n->duration)disk(d,left+w,y,6,accent);
    ne_time(d,n->seconds,260,EP_Y+18);ne_time(d,n->duration,386,EP_Y+18);
    ep_tools(d,n,ink,accent);
}
static mb_action_t episode_hit(const ne_view_t *n,int x,int y)
{
    if(y>=10 && y<73){
        if(x<88)return ACT_BACK;
        if(x>=327 && x<394)return ACT_NE_MENU;
        if(x>=398)return ACT_DESKTOP;
    }
    if(abs(y-EP_TOOLS)<=32){
        bool seek=n->state==NE_PLAYING || n->state==NE_PAUSED;
        if(abs(x-240)<=38)return ACT_NE_TIMER;
        if(abs(x-(240-EP_GAP))<=38)return seek?ACT_POD_BACK:ACT_NONE;
        if(abs(x-(240+EP_GAP))<=38)return seek?ACT_POD_FORWARD:ACT_NONE;
        if(abs(x-(240-2*EP_GAP))<=38)return ACT_NE_MODE;
        if(abs(x-(240+2*EP_GAP))<=38)return ACT_NE_QUEUE;
    }
    if(abs(y-EP_Y)>33)return ACT_NONE;
    if(abs(x-(EP_X-EP_STEP))<=26)return ACT_SONG_BACK;
    if(abs(x-(EP_X+EP_STEP))<=26)return ACT_SONG_NEXT;
    return abs(x-EP_X)<=28 && n->state!=NE_BUFFER?ACT_PLAY:ACT_NONE;
}
