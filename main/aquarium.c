#include "aquarium.h"
#include <stdlib.h>

static bool canvas(int x,int y){return x>=48 && x<432 && y>=120 && y<360;}
static void ink(mb_aq_t *s,int x,int y)
{
    if(!canvas(x,y)){s->pen=false;return;}
    x=(x-48)/12;y=(y-120)/12;
    int u=s->pen?s->px:x,w=s->pen?s->py:y;
    int dx=abs(x-u),dy=-abs(y-w),err=dx+dy;
    for(;;){
        s->draft.row[w]|=UINT32_C(1)<<u;
        if(u==x && w==y)break;
        int e=2*err;
        if(e>=dy){err+=dy;u+=u<x?1:-1;}
        if(e<=dx){err+=dx;w+=w<y?1:-1;}
    }
    s->draft.marked=s->pen=true;s->px=x;s->py=y;
}

static bool water(int x,int y){return x>=26 && x<454 && y>=81 && y<375;}

bool mb_aq_action(mb_view_t *v,mb_action_t action,int x,int y)
{
    if(!mb_aq_page(v->page))return false;
    mb_aq_t *s=&v->aq;
    if(v->page==AQUARIUM){
        if(s->drawing){
            if(action==ACT_AQ_INK)ink(s,x,y);
            else if(action==ACT_AQ_LIFT)s->pen=false;
            else if(action==ACT_AQ_CLEAR){s->draft=(mb_sketch_t){.color=s->draft.color};s->pen=false;}
            else if(action==ACT_AQ_COLOR && x>=130 && x<298)s->draft.color=(x-130)/56;
            else if(action==ACT_BACK)s->drawing=false;
            else if(action==ACT_AQ_RELEASE && s->draft.marked){
                v->fish=s->draft;v->betta=false;s->drawing=s->paused=false;
            }
            return true;
        }
        if(action==ACT_AQ_SCENE){
            v->aquarium_scene=(v->aquarium_scene+1)%3;return true;
        }
        if(action==ACT_AQ_BETTA){
            v->betta=!v->betta;
            *s=(mb_aq_t){.calm=s->calm};return true;
        }
        if(action==ACT_AQ_DRAW){
            s->draft=v->fish;s->pen=false;s->drawing=true;s->dart=s->ripple=0;return true;
        }
        if(action==ACT_AQ_SETUP){v->page=AQ_SETUP;s->food=s->ripple=s->cooldown=0;}
        else if(action==ACT_AQ_PAUSE)s->paused=!s->paused;
        else if(action==ACT_AQ_CALM){s->calm=!s->calm;s->dart=s->ripple=0;}
        else if(action==ACT_AQ_RIPPLE && !s->paused && !s->calm && water(x,y)){
            s->dart=s->ripple=1;s->ripple_x=x;s->ripple_y=y;
        }
    }else if(v->page==AQ_SETUP){
        if(action==ACT_BACK)v->page=AQUARIUM;
        else if(action==ACT_AQ_PRISM){v->page=AQ_PRISM;s->paused=false;}
    }
    if((v->page==AQUARIUM || v->page==AQ_PRISM) && action==ACT_AQ_FEED &&
       !s->paused && !s->cooldown){
        s->food=1;s->cooldown=MB_AQ_COOLDOWN_TICKS;
    }
    return true;  /* No speech, storage, network, progression or incidental actions. */
}

mb_action_t mb_aq_hit(const mb_view_t *v,int x,int y)
{
    if(v->page==AQ_SETUP){
        if(x>=337 && x<457 && y>=15 && y<69)return ACT_BACK;
        return x>=96 && x<384 && y>=398 && y<460?ACT_AQ_PRISM:ACT_NONE;
    }
    if(v->page!=AQUARIUM)return ACT_NONE;
    if(v->aq.drawing){
        if(x>=331 && x<456 && y>=15 && y<69)return ACT_BACK;
        if(canvas(x,y))return ACT_AQ_INK;
        if(y>=389 && y<459){
            if(x>=22 && x<124)return ACT_AQ_CLEAR;
            if(x>=130 && x<298)return ACT_AQ_COLOR;
            if(x>=304 && x<456 && v->aq.draft.marked)return ACT_AQ_RELEASE;
        }
        return ACT_NONE;
    }
    if(x>=158 && x<322 && y>=15 && y<69)return ACT_AQ_DRAW;
    if(x>=331 && x<456 && y>=15 && y<69)return ACT_AQ_SETUP;
    if(x>=36 && x<148 && y>=86 && y<134)return ACT_AQ_SCENE;
    if(x>=332 && x<444 && y>=86 && y<134)return ACT_AQ_BETTA;
    if(water(x,y))return v->aq.calm || v->aq.paused?ACT_NONE:ACT_AQ_RIPPLE;
    if(y>=397 && y<461){
        if(x>=26 && x<155)return ACT_AQ_PAUSE;
        if(x>=166 && x<314)return v->aq.cooldown || v->aq.paused?ACT_NONE:ACT_AQ_FEED;
        if(x>=325 && x<455)return ACT_AQ_CALM;
    }
    return ACT_NONE;
}

/* A monotonic 10 Hz ceiling. Not a catch-up timer: late displays skip work.
 * Dimmed, sleeping, paused, setup or exited pages do not advance state. */
void mb_aq_tick(mb_aq_clock_t *clock,mb_view_t *v,int64_t now,bool dark)
{
    mb_aq_t *a=&v->aq;
    if((v->page!=AQUARIUM && v->page!=AQ_PRISM) || dark || a->paused || a->drawing){clock->due=0;return;}
    if(!clock->due){clock->due=now+1000*MB_AQ_STEP_MS;return;}
    if(now<clock->due)return;
    clock->due=now+1000*MB_AQ_STEP_MS;
    a->frame++;
    if(a->dart && ++a->dart>15)a->dart=0;
    if(a->food && ++a->food>MB_AQ_FOOD_TICKS)a->food=0;
    if(a->ripple && ++a->ripple>MB_AQ_RIPPLE_TICKS)a->ripple=0;
    if(a->cooldown)a->cooldown--;
}

/* Existing optics convention: rotate the source first, then apply the
 * horizontal mirror and the same bounded aperture center/size as Hanzi. */
void mb_aq_project(int *x,int *y,mb_settings_t s)
{
    mb_limit(&s);
    int u=*x,w=*y;
    switch(s.rotation){
    case 1:u=479-*y;w=*x;break;
    case 2:u=479-*x;w=479-*y;break;
    case 3:u=*y;w=479-*x;break;
    default:break;
    }
    if(s.mirror)u=479-u;
    *x=(480-s.span)/2+s.dx+(2*u+1)*s.span/960;
    *y=(480-s.span)/2+s.dy+(2*w+1)*s.span/960;
}
