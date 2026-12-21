#pragma once
/* Small offline games share the playroom's event loop and monotonic clock. */
enum {AR_MENU,AR_MERGE,AR_SNAKE,AR_PAIRS,AR_JUMP,AR_TTT};
typedef struct {
    int64_t due;
    uint32_t rng,score;
    uint16_t visible;
    uint8_t old_tile[16],destination[16],slide;
    uint8_t mode,dir,next,food,len,first,second;
    bool won,over,paused,running;
    bool duo;
    uint8_t moves,winner,win_line,history[9];
    union {uint8_t tile[16];uint8_t body[144];};
} mb_arcade_t;

static inline unsigned ar_random(mb_arcade_t *g,unsigned limit)
{
    g->rng=g->rng*1664525u+1013904223u;
    return (g->rng>>8)%limit;
}
static inline void ar_spawn(mb_arcade_t *g)
{
    uint8_t free_cell[16];unsigned n=0;
    for(unsigned i=0;i<16;i++)if(!g->tile[i])free_cell[n++]=i;
    if(n){
        unsigned cell=free_cell[ar_random(g,n)];
        g->tile[cell]=ar_random(g,10)?1:2;
    }
}
static inline bool ar_moves(const uint8_t *cells)
{
    for(int i=0;i<16;i++)if(!cells[i] ||
        (i%4 && cells[i]==cells[i-1]) || (i>=4 && cells[i]==cells[i-4]))return true;
    return false;
}
static inline void ar_slide(mb_arcade_t *g,unsigned dir,int64_t now)
{
    bool changed=false;
    for(int i=0;i<16;i++)g->old_tile[i]=g->tile[i];
    for(int lane=0;lane<4;lane++){
        int start=dir<2?lane*4:lane,step=dir<2?1:4;
        if(dir&1){start+=3*step;step=-step;}
        uint8_t packed[4]={0},out[4]={0},origin[4]={0};
        int n=0,m=0;
        for(int i=0;i<4;i++){
            uint8_t t=g->tile[start+i*step];
            if(t){origin[n]=start+i*step;packed[n++]=t;}
        }
        for(int i=0;i<n;i++){
            unsigned e=packed[i];
            g->destination[origin[i]]=start+m*step;
            if(i+1<n && packed[i+1]==e){
                g->destination[origin[i+1]]=start+m*step;
                i++;e++;g->score+=1u<<e;
                if(e==11)g->won=true;
            }
            out[m++]=e;
        }
        for(int i=0;i<4;i++){
            int k=start+i*step;
            changed|=out[i]!=g->tile[k];g->tile[k]=out[i];
        }
    }
    if(changed && !g->won)ar_spawn(g);
    g->over=g->won || !ar_moves(g->tile);
    g->slide=changed?6:0;
    g->due=changed?now+120000:0;
}
static inline void ar_food(mb_arcade_t *g)
{
    if(g->len==144){g->over=g->won=true;return;}
    bool used[144]={0};
    for(int i=0;i<g->len;i++)used[g->body[i]]=true;
    unsigned pick=ar_random(g,144-g->len);
    for(int i=0;i<144;i++)if(!used[i] && pick--==0){g->food=i;return;}
}
static inline void ar_start(mb_arcade_t *g,int mode,int64_t now)
{
    *g=(mb_arcade_t){.mode=mode,.rng=(uint32_t)now,.first=16,.second=16};
    if(mode==AR_MERGE){ar_spawn(g);ar_spawn(g);}
    if(mode==AR_SNAKE){
        g->len=3;g->body[0]=77;g->body[1]=76;g->body[2]=75;
        g->dir=g->next=1;ar_food(g);
    }
    if(mode==AR_PAIRS){
        for(int i=0;i<16;i++)g->tile[i]=i/2;
        for(int i=15;i>0;i--){
            int k=ar_random(g,i+1);uint8_t t=g->tile[k];g->tile[k]=g->tile[i];g->tile[i]=t;
        }
    }
}
static const uint8_t ttt_lines[8][3]={
    {0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}
};
static inline void ttt_place(mb_arcade_t *g,unsigned index,int64_t now)
{
    if(index>=9 || g->over || g->moves>=9 || g->tile[index])return;
    unsigned player=1+g->moves%2;
    g->tile[index]=player;
    g->history[g->moves++]=index;
    g->due=0;
    for(unsigned i=0;i<8;i++){
        const uint8_t *l=ttt_lines[i];
        if(g->tile[l[0]]==player && g->tile[l[1]]==player && g->tile[l[2]]==player){
            g->winner=player;g->win_line=i;g->over=true;return;
        }
    }
    if(g->moves==9)g->over=true;
    else if(!g->duo && player==1)g->due=now+480000;
}
static inline unsigned ttt_pick(mb_arcade_t *g)
{
    for(unsigned player=2;player;player--){
        for(int i=0;i<8;i++){
            int count=0,empty=-1;
            for(int j=0;j<3;j++){
                unsigned cell=ttt_lines[i][j];
                if(!g->tile[cell])empty=cell;
                if(g->tile[cell]==player)count++;
            }
            if(count==2 && empty>=0)return (unsigned)empty;
        }
    }
    unsigned free_cells[9],n=0;
    for(unsigned i=0;i<9;i++)if(!g->tile[i])free_cells[n++]=i;
    return n?free_cells[ar_random(g,n)]:9;
}
static inline void ttt_action(mb_arcade_t *g,mb_action_t a,int64_t now)
{
    if(a==ACT_AR_RESTART || a==ACT_TTT_MODE){
        bool duo=g->duo^(a==ACT_TTT_MODE);
        ar_start(g,AR_TTT,now);g->duo=duo;
    }else if(a==ACT_TTT_UNDO && g->moves){
        g->due=0;g->over=false;g->winner=0;
        do{g->tile[g->history[--g->moves]]=0;}while(!g->duo && (g->moves&1));
    }else if(!g->due && a>=ACT_AR_CARD && a<ACT_AR_CARD+9)ttt_place(g,a-ACT_AR_CARD,now);
}
static inline void ar_action(mb_arcade_t *g,mb_action_t a,int64_t now)
{
    if(g->mode==AR_MENU){
        if(a>=ACT_AR_MERGE && a<=ACT_AR_TTT)ar_start(g,AR_MERGE+a-ACT_AR_MERGE,now);
        return;
    }
    if(a==ACT_BACK){g->mode=AR_MENU;return;}
    if(g->mode==AR_TTT){ttt_action(g,a,now);return;}
    if(a==ACT_AR_RESTART && (g->over || g->paused)){ar_start(g,g->mode,now);return;}
    if(g->over)return;
    if(a==ACT_AR_PAUSE){
        g->paused=!g->paused;
        if(g->mode==AR_MERGE){g->slide=0;g->due=0;}
        if(g->mode==AR_SNAKE)g->due=now+350000;
        return;
    }
    if(g->paused)return;
    if(a>=ACT_AR_LEFT && a<=ACT_AR_DOWN){
        unsigned dir=a-ACT_AR_LEFT;
        if(g->mode==AR_MERGE)ar_slide(g,dir,now);
        if(g->mode==AR_SNAKE && (g->dir^1u)!=dir){
            if(!g->running){g->running=true;g->due=now+300000;}
            g->next=dir;
        }
    }
    if(g->mode==AR_PAIRS && a>=ACT_AR_CARD && a<=ACT_AR_LAST_CARD && !g->due){
        unsigned k=a-ACT_AR_CARD;
        if(g->visible&(1u<<k))return;
        g->visible|=1u<<k;
        if(g->first==16){g->first=k;return;}
        g->score++;
        if(g->tile[g->first]==g->tile[k]){
            g->first=16;g->won=g->over=g->visible==65535;
        }else{g->second=k;g->due=now+780000;}
    }
}
static inline void ar_tick(mb_arcade_t *g,int64_t now)
{
    if(g->mode==AR_MERGE && g->slide){
        int64_t remaining=g->due-now;
        if(remaining<=0){g->slide=0;g->due=0;}
        else if(remaining<=120000)g->slide=(remaining+19999)/20000;
        return;
    }
    if(g->paused || g->over || !g->due || now<g->due)return;
    if(g->mode==AR_TTT){ttt_place(g,ttt_pick(g),now);return;}
    if(g->mode==AR_PAIRS){
        g->visible&=~((1u<<g->first)|(1u<<g->second));
        g->first=g->second=16;g->due=0;return;
    }
    if(g->mode!=AR_SNAKE || !g->running)return;
    int head=g->body[0],x=head%12,y=head/12;
    g->dir=g->next;
    x+=(g->dir==1)-(g->dir==0);y+=(g->dir==3)-(g->dir==2);
    if(x<0 || x>=12 || y<0 || y>=12){g->over=true;return;}
    head=y*12+x;
    bool eat=head==g->food;
    for(int i=0;i<g->len-!eat;i++)if(head==g->body[i]){g->over=true;return;}
    if(eat){g->len++;g->score++;}
    for(int i=g->len-1;i>0;i--)g->body[i]=g->body[i-1];
    g->body[0]=head;
    if(eat)ar_food(g);
    g->due=now+300000-(g->score<18?g->score:18)*8000;
}
