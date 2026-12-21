/* RGB565 local study screens. The supplement has one compressed 2-bit
 * glyph per ID and no pinyin, semantic metadata, images, or audio. */
_Static_assert(MB_STUDY_RICH==(int)MB_DECK &&
    MB_STUDY_RICH+(int)MB_STUDY_ATLAS_ADDITIONS==MB_STUDY_TOTAL,"study and rich bank disagree");
_Static_assert(sizeof mb_study_offsets/sizeof mb_study_offsets[0]==MB_STUDY_ATLAS_ADDITIONS,
    "invalid supplemental index");
static mb_sprite_t study_sprite(unsigned id)
{
    if(id<MB_STUDY_RICH)return mb_sprites[MB_HAN_0+id];
    return (mb_sprite_t){mb_study_offsets[id-MB_STUDY_RICH],
                         MB_STUDY_ATLAS_TILE,MB_STUDY_ATLAS_TILE};
}
static void study_number(painter *d,unsigned n,int x,int y,uint16_t col)
{
    uint8_t digit[4];
    unsigned i=0;
    do {digit[i++]=n%10;n/=10;}while(n && i<sizeof(digit));
    x-=7*((int)i-1);
    while(i){label(d,MB_NUM_0+digit[--i],x,y,col);x+=14;}
}
static void study_header(painter *d,unsigned text)
{
    btn(d,79,42,104,50,MB_BACK,BLUE,LIGHT);
    label(d,text,240,42,LIGHT);
}
static void study_position(painter *d,const mb_study_t *s,int y)
{
    if(s->failed)label(d,MB_BOOK_ERROR,240,y,SUNSET);
    else if(s->has_saved){
        label(d,MB_STUDY_LOC,210,y,LIGHT);
        study_number(d,s->saved+1,285,y,MINT);
    }else label(d,s->enabled?MB_STUDY_NO_PLACE:MB_STUDY_NOT_KEEP,240,y,SOFT);
}
static void study_menu(painter *d,const mb_study_t *s)
{
    study_header(d,MB_STUDY_TITLE);
    btn(d,388,42,132,49,MB_STUDY_LEGACY,BLUE,LIGHT);
    box(d,31,85,418,102,27,DARK);
    star(d,66,125,13,HONEY);star(d,415,136,10,MINT);
    label(d,MB_STUDY_ALL,240,118,LIGHT);
    label(d,MB_STUDY_NOTE,240,156,SOFT);
    btn(d,240,238,394,75,s->has_saved?MB_STUDY_RESUME:MB_STUDY_START,MINT,INK);
    btn(d,240,328,394,72,MB_STUDY_FIND,HONEY,INK);
    if(s->has_saved || s->failed)study_position(d,s,379);
    btn(d,240,423,394,56,MB_STUDY_BOOK,RGB(0x524289),LIGHT);
}
static void study_card(painter *d,const mb_view_t *v)
{
    const mb_study_t *s=&v->study;
    btn(d,79,42,104,50,MB_BACK,BLUE,LIGHT);
    btn(d,397,42,112,50,MB_STUDY_STOP,SUNSET,INK);
    study_number(d,s->card+1,212,42,LIGHT);
    label(d,MB_STUDY_OF,272,42,SOFT);
    label(d,MB_STUDY_LOCAL_ONLY,240,78,SOFT);
    box(d,30,98,420,284,32,DARK);
    if(s->hint)card_panel(d,s->card,v->pref.pictures);
    else scaled(d,study_sprite(s->card),240,240,270,DARK,LIGHT);
    bool rich=s->card<MB_STUDY_RICH;
    if(rich)btn(d,92,427,130,60,s->hint?MB_STUDY_HINT_AGAIN:MB_STUDY_HINT,BLUE,LIGHT);
    btn(d,240,427,130,60,MB_STUDY_FIND_SHORT,BLUE,LIGHT);
    bool more=s->card+1<MB_STUDY_TOTAL;
    btn(d,388,427,130,60,more?MB_STUDY_NEXT:MB_STUDY_END,more?HONEY:DARK,more?INK:SOFT);
}
static void study_ranges(painter *d)
{
    study_header(d,MB_STUDY_FIND);
    for(int i=0;i<MB_STUDY_BANDS;i++)
        btn(d,131+(i%2)*218,112+(i/2)*74,190,58,MB_STUDY_BAND_0+i,i<2?MINT:BLUE,i<2?INK:LIGHT);
}
static void study_index(painter *d,const mb_study_t *s)
{
    study_header(d,MB_STUDY_BAND_0+s->band);
    for(int i=0;i<MB_STUDY_PAGE;i++){
        unsigned id=mb_study_slot(s->band,s->grid,i);
        if(id>=MB_STUDY_TOTAL)continue;
        int x=72+(i%5)*84,y=109+(i/5)*77;
        bool active=id==s->card;
        uint16_t fill=active?MINT:DARK;
        box(d,x-36,y-33,72,66,15,fill);
        scaled(d,study_sprite(id),x,y,59,fill,active?INK:LIGHT);
    }
    for(unsigned p=0;p<mb_study_pages(s->band);p++){
        int x=77+(int)p*65;
        btn(d,x,424,52,58,MB_NUM_0+p+1,p==s->grid?MINT:BLUE,p==s->grid?INK:LIGHT);
    }
}
static void study_settings(painter *d,const mb_study_t *s)
{
    study_header(d,MB_STUDY_BOOK);
    box(d,31,84,418,292,33,DARK);
    bookmark_icon(d,240,139);
    label(d,MB_STUDY_EXPLAIN,240,195,LIGHT);
    label(d,MB_STUDY_PRIVACY,240,227,SOFT);
    btn(d,240,281,240,60,s->enabled?MB_BOOK_ON:MB_BOOK_OFF,s->enabled?MINT:BLUE,s->enabled?INK:LIGHT);
    study_position(d,s,348);
    bool clear=s->has_saved || s->failed;
    btn(d,240,424,210,60,MB_STUDY_CLEAR,clear?SUNSET:DARK,clear?INK:SOFT);
}
