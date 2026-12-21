static void ar_icon(painter *d,int x,int y,unsigned id)
{
    static const uint16_t color[]={HONEY,MINT,SUNSET,RGB(0x84bfff),RGB(0xcfacff),RGB(0xff96c0),RGB(0xc8eb76),LIGHT};
    uint16_t c=color[id%8];
    switch(id){
    case 0:star(d,x,y,22,c);break;
    case 1:disk(d,x,y,21,c);disk(d,x+8,y-6,17,BLUE);break;
    case 2:
        disk(d,x-9,y-7,12,c);disk(d,x+9,y-7,12,c);
        for(int i=0;i<20;i++)row(d,x-20+i,y+i-1,41-2*i,c);
        break;
    case 3:for(int i=-22;i<=22;i++)row(d,x-22+abs(i),y+i,45-2*abs(i),c);break;
    case 4:disk(d,x,y,20,c);disk(d,x,y,10,BLUE);break;
    case 5:
        for(int i=-1;i<=1;i+=2)for(int j=-1;j<=1;j+=2)disk(d,x+10*i,y+10*j,10,c);
        disk(d,x,y,7,HONEY);break;
    case 6:box(d,x-6,y-21,12,42,5,c);box(d,x-21,y-6,42,12,5,c);break;
    default:jump_pet(d,x,y+21,6);break;
    }
}
static void ttt_mark(painter *d,int x,int y,int r,int player)
{
    uint16_t ink=player==1?(d->court?JADE:MINT):(d->court?BRICK:RGB(0xFF9C85));
    if(player==1){
        for(int i=-r;i<=r;i++){
            disk(d,x+i,y+i,r/7+1,ink);disk(d,x+i,y-i,r/7+1,ink);
        }
    }else{
        for(int i=-2;i<=2;i++)ep_ring(d,x,y,r+i,ink,false);
    }
}
static void ttt_screen(painter *d,const mb_arcade_t *g)
{
    d->warm_ui=false;
    uint16_t ink=d->court?COCOA:LIGHT,muted=d->court?WALNUT:SOFT;
    lyric_row(d,"井字棋",240,42,176,25,1,ink,NULL);
    btn(d,397,42,110,49,MB_BACK,BLUE,LIGHT);
    const char *state=g->over?(g->winner==1?(g->duo?"叉叉赢了":"你赢了"):
        g->winner==2?(g->duo?"圆圈赢了":"小泽赢了"):"平局"):
        g->duo?(g->moves%2?"轮到圆圈":"轮到叉叉"):(g->due?"小泽思考中":"轮到你了");
    lyric_row(d,state,240,97,204,22,1,ink,NULL);
    panel(d,28,74,102,46,20,d->court?IVORY:BLUE);
    lyric_row(d,g->duo?"双人":"人机",79,97,96,20,1,ink,NULL);
    panel(d,350,74,102,46,20,d->court?IVORY:BLUE);
    lyric_row(d,"悔棋",401,97,96,20,1,g->moves?ink:muted,NULL);
    for(int i=0;i<9;i++){
        int x=240+92*(i%3-1),y=265+92*(i/3-1);
        bool wins=false;
        if(g->winner)for(int k=0;k<3;k++)if(ttt_lines[g->win_line][k]==i)wins=true;
        panel(d,x-42,y-42,84,84,18,wins?(d->court?RGB(0xF9DA9D):RGB(0x435378)):(d->court?IVORY:DARK));
        if(g->tile[i])ttt_mark(d,x,y,23,g->tile[i]);
    }
    panel(d,144,410,192,48,24,d->court?JADE:MINT);
    lyric_row(d,g->over?"再来一局":"重新开始",240,434,184,21,1,d->court?WHITE:INK,NULL);
}
static void ar_menu(painter *d)
{
    net_header(d,MB_APP_GAME);
    static const unsigned titles[]={MB_AR_MERGE,MB_AR_SNAKE,MB_AR_PAIRS,MB_JUMP};
    static const unsigned tips[]={MB_AR_MERGE_TIP,MB_AR_SNAKE_TIP,MB_AR_PAIRS_TIP,MB_JUMP_HINT};
    static const uint16_t bg[]={RGB(0x302858),RGB(0x0e3942),RGB(0x402642),RGB(0x172f59)};
    for(int i=0;i<4;i++){
        int x=130+i%2*220,y=151+i/2*153;
        box(d,x-103,y-70,206,140,24,d->warm_ui?DARK:bg[i]);
        label(d,titles[i],x,y+13,LIGHT);label(d,tips[i],x,y+45,SOFT);
        y-=30;
        if(!i){
            for(int j=0;j<3;j++){
                int cx=x+(j-1)*40,cy=y+(j==1?-7:4);
                box(d,cx-18,cy-18,36,36,9,j==2?HONEY:MINT);
                number(d,2<<j,cx,cy,INK);
            }
        }else if(i==1){
            for(int j=0;j<5;j++)box(d,x-61+j*19,y+(j<2?4:-14),18,18,6,j==4?MINT:RGB(0x33aa96));
            disk(d,x+27,y-9,2,INK);star(d,x+52,y-6,11,HONEY);
        }else if(i==2){
            for(int j=-1;j<=1;j+=2){
                box(d,x+j*25-22,y-26,44,52,10,BLUE);
                star(d,x+j*25,y,15,HONEY);
            }
        }else{
            box(d,x-34,y+14,68,12,6,MINT);
            jump_pet(d,x,y+14,3);star(d,x+45,y-17,9,HONEY);
        }
    }
    box(d,27,389,426,64,22,d->warm_ui?DARK:RGB(0x203B4D));
    d->warm_ui=false;
    ttt_mark(d,77,421,12,1);ttt_mark(d,120,421,13,2);
    lyric_row(d,"井字棋",219,421,135,23,1,d->court?COCOA:LIGHT,NULL);
    lyric_row(d,"人机 / 双人",367,421,146,18,1,d->court?WALNUT:SOFT,NULL);
    d->warm_ui=d->court!=NULL;
}
static void ar_score(painter *d,uint32_t n)
{
    char buf[12];int count=snprintf(buf,sizeof buf,"%u",(unsigned)n);
    for(int i=0;i<count;i++)label(d,MB_NUM_0+buf[i]-'0',128+(2*i-count+1)*7,100,HONEY);
}
static void arcade_screen(painter *d,const mb_view_t *v)
{
    const mb_arcade_t *g=&v->arcade;
    if(g->mode==AR_MENU){ar_menu(d);return;}
    if(g->mode==AR_TTT){ttt_screen(d,g);return;}
    if(g->mode==AR_JUMP){jump_screen(d,&v->jump);return;}
    net_header(d,MB_AR_MERGE+g->mode-AR_MERGE);
    label(d,g->mode==AR_PAIRS?MB_AR_STEPS:MB_JUMP_SCORE,53,100,SOFT);
    ar_score(d,g->score);
    if(!g->over)btn(d,402,100,100,42,g->paused?MB_AQ_RESUME:MB_PAUSE,BLUE,LIGHT);
    if(g->mode==AR_SNAKE && !g->running)label(d,MB_AR_SNAKE_TIP,257,100,MINT);
    box(d,72,127,336,336,21,DARK);
    if(g->mode==AR_SNAKE){
        for(int i=0;i<144;i++){
            int x=91+i%12*27,y=146+i/12*27;
            if(i==g->food)star(d,x,y,12,HONEY);else disk(d,x,y,2,BLUE);
        }
        for(int i=g->len-1;i>=0;i--){
            int x=91+g->body[i]%12*27,y=146+g->body[i]/12*27;
            box(d,x-12,y-12,25,25,8,i?RGB(0x37b9a7):MINT);
            if(!i){
                int dx=(g->dir==1)-(g->dir==0),dy=(g->dir==3)-(g->dir==2);
                for(int j=-1;j<=1;j+=2)disk(d,x+5*dx+j*5*dy,y+5*dy+j*5*dx,3,INK);
            }
        }
    }else{
      if(g->mode==AR_MERGE)for(int i=0;i<16;i++)
          box(d,81+i%4*81,136+i/4*81,75,75,15,BLUE);
      for(int i=0;i<16;i++){
        int x=118+i%4*81,y=173+i/4*81;
        unsigned e=g->tile[i];
        if(g->mode==AR_MERGE){
            if(g->slide){
                e=g->old_tile[i];
                int end=g->destination[i],progress=36-g->slide*g->slide;
                x+=(end%4-i%4)*81*progress/36;
                y+=(end/4-i/4)*81*progress/36;
            }
            if(!e)continue;
            static const uint16_t shades[]={BLUE,MINT,RGB(0x89d2ff),RGB(0xb3a7ff),RGB(0xe4a1ec),
                RGB(0xff9fb4),SUNSET,HONEY,RGB(0xfbd899),RGB(0xb7ee87),LIGHT,WHITE};
            box(d,x-37,y-37,75,75,15,shades[e%12]);
            if(e && e<=11)study_number(d,1u<<e,x,y,INK);
        }else if(g->visible&(1u<<i)){
            box(d,x-37,y-37,75,75,15,BLUE);ar_icon(d,x,y,e);
        }else{
            box(d,x-37,y-37,75,75,15,d->warm_ui?BLUE:RGB(0x473a79));
            box(d,x-31,y-31,63,63,12,d->warm_ui?IVORY:RGB(0x352e64));star(d,x,y,12,RGB(0x9285cc));
        }
    }
    }
    if(g->paused || (g->over && !g->slide)){
        box(d,102,200,276,180,25,INK);
        label(d,g->paused?MB_AR_PAUSED:g->won?MB_AR_WIN:MB_AR_OVER,240,239,LIGHT);
        btn(d,240,321,208,60,g->paused?MB_AR_RESTART:MB_JUMP_RETRY,MINT,INK);
    }
}
static mb_action_t arcade_hit(const mb_view_t *v,int x,int y)
{
    const mb_arcade_t *g=&v->arcade;
    if(g->mode==AR_JUMP)return jump_hit(&v->jump,x,y);
    if(x>=341 && x<455 && y>=15 && y<69)return ACT_BACK;
    if(g->mode==AR_MENU){
        if(x>=27 && x<453 && y>=389 && y<453)return ACT_AR_TTT;
        if(x<27 || x>=453 || y<81 || y>=374 || (x-27)%220>=206 || (y-81)%153>=140)return ACT_NONE;
        return (mb_action_t)(ACT_AR_MERGE+(x-27)/220+2*((y-81)/153));
    }
    if(g->mode==AR_TTT){
        if(y>=74 && y<120){
            if(x>=28 && x<130)return ACT_TTT_MODE;
            if(g->moves && x>=350 && x<452)return ACT_TTT_UNDO;
        }
        if(x>=144 && x<336 && y>=410 && y<458)return ACT_AR_RESTART;
        if(g->over || g->due || x<106 || x>=374 || y<131 || y>=399 ||
           (x-106)%92>=84 || (y-131)%92>=84)return ACT_NONE;
        unsigned i=(x-106)/92+3*((y-131)/92);
        return g->tile[i]?ACT_NONE:(mb_action_t)(ACT_AR_CARD+i);
    }
    if(!g->over && x>=352 && x<452 && y>=79 && y<121)return ACT_AR_PAUSE;
    if(g->over && g->slide)return ACT_NONE;
    if(g->over || g->paused)return x>=136 && x<344 && y>=291 && y<351?ACT_AR_RESTART:ACT_NONE;
    if(x<78 || x>=402 || y<133 || y>=457)return ACT_NONE;
    if(g->mode==AR_PAIRS)return (mb_action_t)(ACT_AR_CARD+(x-78)/81+4*((y-133)/81));
    return ACT_AR_BOARD;
}
