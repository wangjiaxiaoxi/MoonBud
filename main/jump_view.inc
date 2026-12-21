static void jump_pad(painter *d,int x,int y,int half,uint16_t color)
{
    box(d,x-half+6,y+5,2*half-12,32,11,RGB(0x344279));
    box(d,x-half,y,2*half,13,6,color);
    box(d,x-10,y,20,13,5,WHITE);
}
static void jump_pet(painter *d,int x,int y,int squash)
{
    int h=41-squash;
    box(d,x-17,y-h-13,10,22,5,LIGHT);box(d,x+7,y-h-13,10,22,5,LIGHT);
    box(d,x-23-squash/2,y-h,46+squash,h,15,LIGHT);
    box(d,x-15,y-h+7,34,h-13,9,INK);
    disk(d,x-5,y-h/2,3,MINT);disk(d,x+10,y-h/2,3,MINT);
    disk(d,x-16,y-4,4,HONEY);disk(d,x+15,y-4,4,HONEY);
}
static void jump_screen(painter *d,const mb_jump_t *j)
{
    bool menu=j->phase==JUMP_MENU,over=j->phase==JUMP_OVER;
    net_header(d,menu?MB_APP_GAME:MB_JUMP);
    box(d,26,85,428,289,30,RGB(0x142552));
    disk(d,373,155,34,HONEY);disk(d,385,143,30,RGB(0x142552));
    for(int i=0;i<11;i++){
        int x=56+((i*109)%350),y=144+((i*47)%81);
        if((!menu || x<115 || x>350) && (x<333 || y>196))star(d,x,y,3+i%4,SOFT);
    }
    if(menu){
        label(d,MB_JUMP,233,155,LIGHT);
        label(d,MB_JUMP_HINT,240,207,MINT);
        jump_pad(d,144,315,49,MINT);jump_pad(d,333,315,41,HONEY);
        jump_pet(d,144,315,0);star(d,333,272,17,HONEY);
        btn(d,240,425,221,63,MB_JUMP_START,MINT,INK);return;
    }
    label(d,MB_JUMP_SCORE,80,115,LIGHT);study_number(d,j->score,151,115,MINT);
    label(d,MB_JUMP_BEST,307,115,LIGHT);study_number(d,j->best,378,115,HONEY);
    int r=j->score>=20?26:46-j->score;
    jump_pad(d,90,300,49,MINT);jump_pad(d,j->target,300,r,HONEY);
    if(!over){
        int t=j->flight;
        int x=90+j->range*t/560,y=300-4*116*t*(560-t)/(560*560);
        jump_pet(d,x,y,j->phase==JUMP_HOLD?j->power/100:0);
        int w=44+j->power*285/1100;
        box(d,90,350,329,7,3,BLUE);
        box(d,j->target-r,348,r*2,11,4,RGB(0xAD7C41));
        if(j->phase==JUMP_HOLD){
            box(d,90,350,w,7,3,MINT);disk(d,90+w,353,6,WHITE);
        }
        btn(d,240,425,255,63,MB_JUMP_PRESS,j->phase==JUMP_HOLD?HONEY:MINT,INK);
    }else{
        box(d,111,165,258,97,21,DARK);label(d,MB_JUMP_OVER,240,196,SUNSET);
        label(d,MB_JUMP_TIP,240,235,SOFT);
        btn(d,240,425,220,63,MB_JUMP_RETRY,HONEY,INK);
    }
}
static mb_action_t jump_hit(const mb_jump_t *j,int x,int y)
{
    if(x>=341 && x<455 && y>=15 && y<69)return ACT_BACK;
    if(j->phase==JUMP_MENU || j->phase==JUMP_OVER)
        return y>=393 && y<457 && x>=130 && x<351?ACT_JUMP_START:ACT_NONE;
    if(j->phase==JUMP_IDLE && y>=85 && y<459 && x>=26 && x<454)return ACT_JUMP_HOLD;
    return ACT_NONE;
}
