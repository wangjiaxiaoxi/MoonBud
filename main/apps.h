#pragma once
#include "view.h"
enum { MB_PIN_FINALS=6, MB_PIN_TONES=4 };
enum { DESK_FOOT=337, DESK_DOCK=406, DESK_APPS=6, DESK_FIXED=3 };
enum { MINI_Y=328, MINI_SHADE_Y=427 };
static inline int mini_dy(int i){return i<3?-7:-19;}
static inline mb_action_t mini_hit(const mb_view_t *v,int x,int y,int center)
{
    if(!v->mini.owner || x<21 || x>=459 || y<center-28 || y>=center+28)return ACT_NONE;
    if(x<260)return ACT_MINI_OPEN;
    if(x<321)return v->ne.state==NE_BUFFER || v->ne.state==NE_FETCH?ACT_NONE:ACT_MINI_PLAY;
    if(x<386)return v->ne.state==NE_FETCH?ACT_NONE:ACT_MINI_NEXT;
    return ACT_MINI_STOP;
}
static inline int desk_x(int i){return 94+146*(i%3);}
static inline int desk_y(int i){return 112+132*(i/3);}
static inline int dock_x(int i){return desk_x(i);}
mb_action_t mb_dock_tile(int i);
mb_action_t mb_desk_tile(bool second,int i);
bool mb_desk_target(int x,int y);
bool mb_apps_action(mb_view_t *v,mb_action_t a);
mb_action_t mb_apps_hit(const mb_view_t *v,int x,int y);
bool mb_pinyin_page(mb_page_t p);
bool mb_pinyin_valid(const mb_view_t *v);
