#pragma once
#include "view.h"
#include "aquarium.h"
#include "role.h"
#include "wifi_touch.h"
#include <stdlib.h>
/* Pure input state machine shared with host regression tests.
 * Each talk edge has an owner, so overlapping touch/OK cannot latch the mic.
 * Return to IDLE is mandatory even when the pairing overlay has appeared. */
typedef struct {
    bool (*wake)(int64_t);
    bool lock_touch,pressed,ignore_touch,talk_touch,desk_drag;
    int x,y;
    mb_page_t touch_page,key_page;
    uint32_t wifi_generation;
    bool key_seen,prism_pair;
    mb_action_t first;
    bool raw,stable,held,ignore_key,game_key;
    int64_t changed,started,single;
    uint8_t owner;
} mb_input_t;
static inline mb_action_t mb_begin(mb_input_t *p,const mb_view_t *ui,int source)
{
    if (p->owner || ui->page!=HOME || ui->binding[0] || ui->chat_popup || mb_ai_awake(ui)) return ACT_NONE;
    if(mb_mask_visible(ui) && !ui->role.controls)return ACT_MASK_REVEAL;
    if (!ui->online) return mb_mask_visible(ui)?ACT_MASK_PLAY:ACT_ROLE_HELLO;
    p->owner=source;
    return ACT_PTT;
}
static inline mb_action_t mb_end(mb_input_t *p,int source)
{
    if(p->owner!=source)return ACT_NONE;
    p->owner=0;
    return ACT_PTT_STOP;
}
static inline mb_action_t mb_touch(mb_input_t *p,const mb_view_t *ui,bool down,int x,int y,int64_t now)
{
    if(ui->page==AQ_PRISM && !p->talk_touch){p->pressed=false;return ACT_NONE;}
    if(down && !p->pressed){
        p->pressed=true;
        p->x=x;p->y=y;p->touch_page=ui->page;p->desk_drag=false;
        p->wifi_generation=ui->wifi.scan.generation;
        p->ignore_touch=p->wake(now);
        p->lock_touch=ui->mini.locked;
        p->first=mb_hit(ui,x,y);
        if(!p->ignore_touch && p->first==ACT_JUMP_HOLD)return ACT_JUMP_HOLD;
        /* Safe local navigation may wake and open together; it cannot request sign-in. */
        if(ui->page==PLAYER && p->first==ACT_NETEASE)p->ignore_touch=false;
        p->talk_touch=!p->ignore_touch && !ui->binding[0] && p->first==ACT_PTT;
        if(p->talk_touch)return mb_begin(p,ui,1);
    }
    if(p->pressed && !p->ignore_touch && p->first==ACT_AQ_INK && p->touch_page==AQUARIUM){
        if(!down)p->pressed=false;
        if(ui->page!=AQUARIUM || !ui->aq.drawing)return ACT_NONE;
        return down && mb_hit(ui,x,y)==ACT_AQ_INK?ACT_AQ_INK:ACT_AQ_LIFT;
    }
    if(down && p->touch_page==DESKTOP && (abs(x-p->x)>=26 || abs(y-p->y)>=26))
        p->desk_drag=true;
    if(!down && p->pressed){
        p->pressed=false;
        if(p->talk_touch){p->talk_touch=false;return mb_end(p,1);}
        if(p->ignore_touch || p->touch_page!=ui->page)return ACT_NONE;
        if(p->lock_touch!=ui->mini.locked)return ACT_NONE;
        if(ui->update.state!=UP_CLOSED){
            if(abs(x-p->x)>=22 || abs(y-p->y)>=22)return ACT_NONE;
            return mb_hit(ui,x,y)==p->first?p->first:ACT_NONE;
        }
        if(ui->mini.locked){
            int dx=abs(x-p->x),dy=p->y-y;
            if(dy>=64 && dx<=dy/2)return ACT_LISTEN_UNLOCK;
            return dx<24 && abs(dy)<24 && mb_hit(ui,x,y)==p->first?p->first:ACT_NONE;
        }
        if(ui->shade){
            if(y-p->y<=-48)return ACT_SHADE;
            if(abs(x-p->x)>=24 || abs(y-p->y)>=24)return ACT_NONE;
            return mb_hit(ui,x,y)==p->first?p->first:ACT_NONE;
        }
        if(mb_shade_allowed(ui) && p->y<=65 && y-p->y>=62 && abs(x-p->x)<=(y-p->y)/2)
            return ACT_SHADE;
        if(mb_home_gesture(ui) && p->y>=464 && p->x>=130 && p->x<350)
            return p->y-y>=70 && abs(p->x-x)<=(p->y-y)/2?ACT_DESKTOP:ACT_NONE;
        if(ui->page==DESKTOP && !ui->mini.history){
            int dx=x-p->x,dy=y-p->y;
            if(abs(dx)>=60 && abs(dy)<=abs(dx)/2){
                if(dx<0 && !ui->desk_second)return ACT_DESK_SECOND;
                if(dx>0 && ui->desk_second)return ACT_DESK_FIRST;
                return ACT_NONE;
            }
            if(p->desk_drag || abs(dx)>=26 || abs(dy)>=26)return ACT_NONE;
        }
        if(ui->page==PLAYROOM && p->first==ACT_AR_BOARD){
            int dx=x-p->x,dy=y-p->y;
            if(abs(dx)<24 && abs(dy)<24)return ACT_NONE;
            if(abs(dx)==abs(dy))return ACT_NONE;
            if(abs(dx)>abs(dy))return dx<0?ACT_AR_LEFT:ACT_AR_RIGHT;
            return dy<0?ACT_AR_UP:ACT_AR_DOWN;
        }
        if(ui->page==PLAYROOM && p->first==ACT_JUMP_HOLD)return ACT_JUMP_RELEASE;
        if(ui->page==CHOOSER && p->y<380 && p->y>76 && abs(x-p->x)>65)
            return x<p->x?ACT_GROUP_NEXT:ACT_GROUP_PREV;
        if(ui->page==STUDY_CARD){
            int dx=x-p->x,dy=y-p->y;
            if(p->x>=30 && p->x<450 && p->y>=98 && p->y<383 &&
               abs(dx)>=60 && abs(dy)<=abs(dx)/2)
                return dx<0?ACT_STUDY_NEXT:ACT_STUDY_PREV;
            if(abs(dx)>=26 || abs(dy)>=26)return ACT_NONE;
        }
        if(p->first==ACT_MASK_TOUCH && p->y<150 && y>=90 && y<150 &&
           abs(x-p->x)>=26 && mb_hit(ui,x,y)==ACT_MASK_TOUCH)return ACT_MASK_TOUCH;
        if(ui->page==HOME && (abs(x-p->x)>=26 || abs(y-p->y)>=26))return ACT_NONE;
        if(mb_wifi_page(ui->page) && (p->wifi_generation!=ui->wifi.scan.generation ||
           abs(x-p->x)>=23 || abs(y-p->y)>=23))return ACT_NONE;
        if(p->first==ACT_NETEASE && (abs(x-p->x)>48 || abs(y-p->y)>36))return ACT_NONE;
        if(mb_hit(ui,x,y)==p->first && p->first!=ACT_PTT)return p->first;
    }
    return ACT_NONE;
}
/* Aquarium optics has a physical-only exit. Detect the second raw press
 * before the deadline (rather than its debounced release) so a real double
 * tap cannot leak an early feed. A sub-debounce glitch cannot count as one. */
static inline mb_action_t mb_aq_ok(mb_input_t *p,bool key,int64_t now)
{
    if(key && !p->raw && !p->stable && p->single && now>p->single){
        p->raw=true;p->changed=now;p->single=0;p->prism_pair=false;
        return ACT_AQ_FEED;
    }
    if(p->raw!=key){
        p->raw=key;p->changed=now;
        if(key)p->prism_pair=p->single && now<=p->single;
        else if(!p->stable)p->prism_pair=false;
    }
    if(p->raw!=p->stable && now-p->changed>25000){
        p->stable=p->raw;
        if(p->stable){
            p->started=now;p->held=false;p->ignore_key=p->wake(now);
            if(p->ignore_key){p->single=0;p->prism_pair=false;}
        }else if(p->held || p->ignore_key){
            p->held=false;p->single=0;p->prism_pair=false;
        }else if(p->prism_pair){
            p->prism_pair=false;p->single=0;return ACT_DESKTOP;
        }else p->single=now+MB_AQ_DOUBLE_US;
    }
    if(p->stable && !p->held && now-p->started>=430000){
        p->held=true;p->single=0;p->prism_pair=false;
    }
    if(!p->stable && !p->raw && p->single && now>p->single){
        p->single=0;return ACT_AQ_FEED;
    }
    return ACT_NONE;
}
static inline mb_action_t mb_key_back(const mb_view_t *ui)
{
    if(ui->update.state!=UP_CLOSED)return ACT_BACK;
    if(ui->mini.locked)return ACT_LISTEN_UNLOCK;
    if(ui->shade)return ACT_SHADE;
    if(ui->page==DESKTOP && ui->mini.history)return ACT_BACK;
    if(ui->page==NETEASE && (ne_song_page(&ui->ne) || ne_episode_page(&ui->ne)))return ACT_BACK;
    if(ui->page==DESKTOP)return ui->desk_second?ACT_DESK_FIRST:ACT_NONE;
    if(ui->page==HOME)return ui->chat_popup?ACT_POPUP_CLOSE:ACT_DESKTOP;
    if(ui->page==PLAYROOM || ui->page==CHOOSER || ui->page==NET_JOIN ||
       mb_hit(ui,397,42)==ACT_BACK)return ACT_BACK;
    return ACT_DESKTOP;
}
static inline mb_action_t mb_key(mb_input_t *p,const mb_view_t *ui,bool key,int64_t now)
{
    // Invalidate a press/deferred single click that began in a different app.
    if(!p->key_seen || p->key_page!=ui->page){
        bool changed=p->key_seen;
        p->key_seen=true;p->key_page=ui->page;
        p->single=0;p->raw=p->stable=p->held=p->ignore_key=p->prism_pair=false;
        if(changed && key)p->game_key=true;
        if(changed && p->owner==2)return mb_end(p,2);
    }
    if(ui->page==AQ_PRISM && !p->game_key)return mb_aq_ok(p,key,now);
    if(p->game_key){
        p->single=0;p->game_key=key;p->raw=p->stable=p->held=p->ignore_key=false;
        return mb_end(p,2);
    }
    if(p->raw!=key){p->raw=key;p->changed=now;}
    if(p->stable!=p->raw && now-p->changed>25000) {
        p->stable=p->raw;
        if(p->stable){p->started=now;p->held=false;p->ignore_key=p->wake(now);}
        else if(p->held){p->held=false;return mb_end(p,2);}
        else if(!p->ignore_key) {
            if(ui->page!=PRISM && (ui->page!=HOME || ui->binding[0]))return mb_key_back(ui);
            if(p->single && now<=p->single){
                p->single=0;
                if(ui->page==PRISM)return ACT_DESKTOP;
                if(ui->page==HOME)return mb_mask_visible(ui)?ACT_MASK_REVEAL:ACT_ROLE_HELLO;
            }else p->single=now+330000;
        }
    }
    if(ui->page!=XZ_SETUP && p->stable && !p->held && !p->ignore_key && now-p->started>=430000 && !ui->binding[0]){
        p->single=0;p->held=true;
        return mb_begin(p,ui,2);
    }
    if(!p->stable && p->single && now>p->single){
        p->single=0;
        if(ui->page==HOME)return mb_key_back(ui);
        if(ui->page==PRISM)return ACT_NEXT;
    }
    return ACT_NONE;
}
