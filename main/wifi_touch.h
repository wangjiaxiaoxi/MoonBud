#pragma once
#include "view.h"
enum { MB_WIFI_COLUMNS=10, MB_WIFI_ROWS=3, MB_WIFI_PAGE_SIZE=5, MB_WIFI_BANKS=4 };
typedef enum { WIFI_UI_NONE,WIFI_UI_START,WIFI_UI_SCAN_CLEAR,WIFI_UI_JOIN,
               WIFI_UI_ABORT,WIFI_UI_KEEP,WIFI_UI_TF } mb_wifi_effect_t;
typedef struct {
    char password[VL_WIFI_PASS_BYTES+1];
    uint8_t len;
    int64_t hide_at;
} mb_wifi_keys_t;
static inline bool mb_wifi_page(mb_page_t p){return p>=NET_SCAN && p<=NET_JOIN;}
void mb_wifi_visibility_tick(mb_wifi_view_t *w,mb_wifi_keys_t *keys,int64_t now);
void mb_wifi_draw_secret(uint16_t *pixels,const uint8_t *art,size_t size,const mb_view_t *v,const mb_wifi_keys_t *keys);
bool mb_wifi_valid(const mb_wifi_view_t *v);
unsigned mb_wifi_char(unsigned bank,unsigned row,unsigned col);
void mb_wifi_wipe(mb_wifi_keys_t *keys);
void mb_wifi_clear(mb_wifi_view_t *view,mb_wifi_keys_t *keys);
mb_action_t mb_wifi_hit(const mb_view_t *v,int x,int y);
bool mb_wifi_action(mb_view_t *v,mb_wifi_keys_t *keys,mb_action_t tap,mb_wifi_effect_t *effect);
