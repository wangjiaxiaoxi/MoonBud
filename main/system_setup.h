#pragma once
#include "view.h"
static inline bool mb_system_page(mb_page_t p){return p==ROLE_PICKER || (p>=NET_SETUP && p<=NET_JOIN);}
bool mb_system_action(mb_view_t *v,mb_action_t tap,vl_net_event_t *request);
mb_action_t mb_system_hit(const mb_view_t *v,int x,int y);
bool mb_system_can_connect(const mb_view_t *v);
typedef struct {int64_t until;bool code,probe;} mb_bind_watch_t;
bool mb_bind_tick(mb_bind_watch_t *watch,mb_view_t *v,int64_t now);
bool mb_system_can_bind(const mb_view_t *v);
