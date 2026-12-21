static bool ne_album_grid(const ne_view_t *n)
{
    return (n->source==NE_SUBS || n->source==NE_BLUEY) &&
        (n->state==NE_LISTS || n->state==NE_EMPTY || n->state==NE_FAIL);
}
static void ne_albums(painter *d,const ne_view_t *n)
{
    bool mine=n->source==NE_SUBS;
    net_header(d,MB_NE_PODS);
    btn(d,131,95,194,42,n->signed_in?MB_NE_SRC_0+NE_SUBS:MB_NE_LOGIN,
        mine?MINT:BLUE,mine?INK:LIGHT);
    btn(d,349,95,194,42,MB_NE_SRC_0+NE_BLUEY,mine?BLUE:MINT,mine?LIGHT:INK);
    if(n->state!=NE_LISTS){
        label(d,n->state==NE_EMPTY?MB_NE_POD_EMPTY:MB_NE_LOADERR,240,240,SOFT);
        btn(d,240,321,174,54,MB_NE_RETRY,BLUE,LIGHT);
        return;
    }
    for(int i=0;i<n->count && i<NE_TILES;i++){
        int x=131+218*(i%2),y=178+147*(i/2);
        box(d,x-103,y-54,206,140,20,DARK);
        bool drawn=false;
#if defined(ESP_PLATFORM) || defined(MB_TEST_NE_TILES)
        drawn=ne_cover_draw(n->tiles[i],i,d->p+(y-48)*MB_W+x-48,MB_W);
#endif
        if(!drawn){
            static const uint16_t accents[]={RGB(0x26638D),RGB(0x715CA6),RGB(0xB64F68),RGB(0x127674)};
            box(d,x-48,y-48,96,96,14,accents[i]);
            disk(d,x,y,32,INK);disk(d,x,y,22,BLUE);disk(d,x,y,12,accents[i]);
            disk(d,x,y,5,WHITE);star(d,x+28,y-28,8,HONEY);
        }
        lyric_row(d,n->rows[i],x,y+65,193,18,1,d->warm_ui?COCOA:LIGHT,NULL);
    }
    if(n->batch)btn(d,92,439,126,42,MB_WIFI_PREV,BLUE,LIGHT);
    if(n->more)btn(d,388,439,126,42,MB_WIFI_NEXT,BLUE,LIGHT);
    if(n->batch || n->more){
        char page[12];snprintf(page,sizeof page,"%u",n->batch+1u);
        display_name(d,232,318,439,page,INK,sizeof page);
    }
}
static mb_action_t ne_album_hit(const ne_view_t *n,int x,int y)
{
    if(y>=74 && y<116){
        if(x>=34 && x<228)return !n->signed_in?ACT_NE_LOGIN:n->source==NE_SUBS?ACT_NONE:ACT_NE_SUBS;
        if(x>=252 && x<446 && n->source!=NE_BLUEY)return ACT_NE_BLUEY;
    }
    if(n->state!=NE_LISTS)return x>=153 && x<327 && y>=294 && y<348?ACT_NE_RETRY:ACT_NONE;
    for(int i=0;i<n->count && i<NE_TILES;i++){
        int dx=x-131-218*(i%2),dy=y-178-147*(i/2);
        if(dx>=-103 && dx<103 && dy>=-54 && dy<86)return (mb_action_t)(ACT_NE_ROW_0+i);
    }
    if(y>=418 && y<460){
        if(n->batch && x>=29 && x<155)return ACT_NE_PREV;
        if(n->more && x>=325 && x<451)return ACT_NE_NEXT;
    }
    return ACT_NONE;
}
