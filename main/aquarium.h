#pragma once
#include "view.h"
typedef struct { int64_t due; } mb_aq_clock_t;
static inline bool mb_aq_page(mb_page_t p){return p>=AQUARIUM && p<=AQ_PRISM;}
bool mb_aq_action(mb_view_t *v,mb_action_t a,int x,int y);
mb_action_t mb_aq_hit(const mb_view_t *v,int x,int y);
void mb_aq_tick(mb_aq_clock_t *clock,mb_view_t *v,int64_t now,bool dark);
void mb_aq_project(int *x,int *y,mb_settings_t cal);
