#include "apps.h"
#include "aquarium.h"
#include "mb_tv.h"
#include <string.h>

/* Prism has a physical exit; drawing a navigation button would pollute
 * the reflected image. All ordinary app pages use this same touch target. */
bool mb_desk_target(int x,int y){return x>=26 && x<132 && y>=15 && y<69;}
bool mb_pinyin_page(mb_page_t p){return p==PINYIN_MENU || p==PINYIN_CARD;}
bool mb_pinyin_valid(const mb_view_t *v){return v->pin_final<MB_PIN_FINALS && v->pin_tone<MB_PIN_TONES;}

mb_action_t mb_desk_tile(bool second,int i)
{
    static const mb_action_t apps[]={ACT_NETEASE,ACT_NET_PODCASTS,ACT_PODCAST,ACT_STUDY,ACT_APP_PINYIN,ACT_APP_AQUARIUM};
    if(i<0 || i>=DESK_APPS)return ACT_NONE;
    if(!second)return apps[i];
    return i==0?ACT_RADIO:ACT_NONE;
}
mb_action_t mb_dock_tile(int i)
{
    static const mb_action_t apps[]={ACT_APP_AI,ACT_GAMES,ACT_SETTINGS};
    return i>=0 && i<DESK_FIXED?apps[i]:ACT_NONE;
}
mb_action_t mb_apps_hit(const mb_view_t *v,int x,int y)
{
    if(v->page==DESKTOP){
        const mini_t *m=&v->mini;
        if(m->history){
            if(x>=26 && x<130 && y>=18 && y<67)return ACT_BACK;
            if(m->confirm)return x>=140 && x<340 && y>=310 && y<368?ACT_RECENT_CLEAR:ACT_NONE;
            if(!m->list || !m->list->row[0].id)return ACT_NONE;
            if(x>=341 && x<459 && y>=15 && y<70)return ACT_RECENT_CLEAR;
            if(x>=327 && x<452 && y>=406 && y<455 && m->list->row[RECENT_ROWS].id)return ACT_RECENT_PAGE;
            if(x>=27 && x<453 && y>=81 && y<397 && (y-81)%79<71){
                int row=(y-81)/79;
                if(m->list->row[m->page*RECENT_ROWS+row].id)return (mb_action_t)(ACT_RECENT_ROW+row);
            }
            return ACT_NONE;
        }
        if(x>=123 && x<169 && y>=9 && y<60)return ACT_RECENT;
        if(m->owner && y>=MINI_Y-28 && y<MINI_Y+28)return mini_hit(v,x,y,MINI_Y);
        if(v->desk_second && x>=171 && x<309 && y>=9 && y<60 && mb_tv_valid(&v->tv))return ACT_APP_TV;
        for(int i=0;i<DESK_APPS;i++){
            int cx=desk_x(i),cy=desk_y(i)+(m->owner?mini_dy(i):0);
            if(x>=cx-64 && x<cx+64 && y>=cy-48 && y<cy+75)
                return mb_desk_tile(v->desk_second,i);
        }
        if(!m->owner && y>=DESK_FOOT-17 && y<DESK_FOOT+19 && x>=147 && x<333){
            if(x<240 && v->desk_second)return ACT_DESK_FIRST;
            if(x>=240 && !v->desk_second)return ACT_DESK_SECOND;
        }
        if(y>=359 && y<460)for(int i=0;i<DESK_FIXED;i++)
            if(x>=dock_x(i)-50 && x<dock_x(i)+50)return mb_dock_tile(i);
    }else if(v->page==PINYIN_MENU){
        for(int i=0;i<MB_PIN_FINALS;i++){
            int cx=96+144*(i%3),cy=175+162*(i/3);
            if(x>=cx-60 && x<cx+60 && y>=cy-64 && y<cy+64)
                return (mb_action_t)(ACT_PIN_FINAL_0+i);
        }
    }else if(v->page==PINYIN_CARD){
        if(x>=337 && x<456 && y>=15 && y<69)return ACT_BACK;
        for(int i=0;i<MB_PIN_TONES;i++){
            int cx=75+110*i;
            if(x>=cx-49 && x<cx+49 && y>=389 && y<455)return (mb_action_t)(ACT_PIN_TONE_0+i);
        }
    }
    return ACT_NONE;
}
bool mb_apps_action(mb_view_t *v,mb_action_t a)
{
    if(a==ACT_DESKTOP){
        if(mb_aq_page(v->page))v->aq=(mb_aq_t){0};
        v->page=DESKTOP;v->face=FACE_NONE;v->pose=0;v->study.hint=false;
        v->game=(mb_game_t){0};v->pin_final=v->pin_tone=0;v->choose_study=false;
        memset(v->binding,0,sizeof(v->binding));return true;
    }
    if(v->page==DESKTOP){
        switch(a){
        case ACT_DESK_FIRST:case ACT_DESK_SECOND:v->desk_second=a==ACT_DESK_SECOND;break;
        case ACT_APP_AI:v->page=HOME;break;
        case ACT_STUDY:v->page=STUDY_MENU;break;
        case ACT_APP_PINYIN:v->page=PINYIN_MENU;v->pin_final=v->pin_tone=0;break;
        case ACT_GAMES:v->page=PLAYROOM;v->jump=(mb_jump_t){0};v->arcade.mode=AR_MENU;break;
        case ACT_RADIO:case ACT_PODCAST:
            v->page=a==ACT_RADIO?RADIO:PODCAST;
            v->ne=(ne_view_t){.state=NE_ENTRY};break;
        case ACT_MUSIC:v->page=PLAYER;break;
        case ACT_NET_PODCASTS:case ACT_NETEASE:
            v->ne_pod_home=a==ACT_NET_PODCASTS;v->page=NETEASE;v->ne_desktop=true;v->ne=(ne_view_t){.state=NE_ENTRY};break;
        case ACT_SETTINGS:v->page=CALIBRATE;break;
        case ACT_APP_TV:if(mb_tv_valid(&v->tv))v->page=LIVE_TV;break;
        case ACT_APP_AQUARIUM:v->page=AQUARIUM;v->aq=(mb_aq_t){0};break;
        default:break;
        }
        return true;
    }
    if(v->page==PINYIN_MENU && a>=ACT_PIN_FINAL_0 && a<=ACT_PIN_FINAL_5){
        v->page=PINYIN_CARD;v->pin_final=a-ACT_PIN_FINAL_0;v->pin_tone=0;
    }else if(v->page==PINYIN_CARD){
        if(a==ACT_BACK)v->page=PINYIN_MENU;
        else if(a>=ACT_PIN_TONE_0 && a<=ACT_PIN_TONE_3)v->pin_tone=a-ACT_PIN_TONE_0;
    }
    return mb_pinyin_page(v->page);
}
