#pragma once
#include "view.h"
#include "mb_tv_wire.h"
typedef struct {
    char ssid[33],password[64],host[16];
    uint16_t port;
    unsigned count;
    char names[MBTV_CHANNELS][MBTV_NAME+1];
} mb_tv_config_t;
mb_tv_status_t mb_tv_parse(char *raw,size_t n,mb_tv_config_t *out);
bool mb_tv_same_lan(uint32_t self,uint32_t mask,uint32_t peer);
bool mb_tv_running(const mb_tv_t *t);
bool mb_tv_valid(const mb_tv_t *t);
mb_action_t mb_tv_hit(const mb_tv_t *t,int x,int y);
/* Pure transition. Returns -1 for no transport change, 0 to release,
 * 1..8 for a fresh request, including a channel switch. */
int mb_tv_control(mb_tv_t *t,mb_action_t a);
void mb_tv_wipe(void *p,size_t n);
void mb_tv_probe(mb_tv_t *t);
void mb_tv_tune(mb_tv_t *t,int channel);
void mb_tv_tick(mb_view_t *v);
