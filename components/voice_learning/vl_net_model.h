#pragma once
#include "vl_network.h"
typedef struct {
    vl_net_info_t info;
    int64_t wait_until,next_retry;
    uint8_t retries;
    /* Optional worker-only action. Never starts a new lease or reads a file. */
    bool (*retry)(void);
} vl_net_model_t;
typedef enum { VL_STA_STARTED,VL_STA_MISSING,VL_STA_INVALID,VL_STA_NO_CARD,VL_STA_READ_ERROR,VL_STA_ERROR } vl_sta_start_t;
typedef struct {
    vl_sta_start_t (*connect)(void);
    bool (*ip)(void);
    bool (*stop)(void);
    bool (*enable)(void);
    void (*disable)(void);
    bool (*bind)(void);
    bool (*bound)(void);
    void (*publish)(vl_net_info_t);
} vl_net_ops_t;
bool vl_wifi_retry(void);
bool vl_net_allowed(vl_net_info_t info,vl_net_event_t event);
bool vl_net_revocation(vl_net_event_t event);
void vl_net_apply(vl_net_model_t *m,const vl_net_ops_t *ops,vl_net_event_t event,int64_t now);
void vl_net_poll(vl_net_model_t *m,const vl_net_ops_t *ops,int64_t now);

void vl_net_manual_result(vl_net_model_t *m,const vl_net_ops_t *ops,bool accepted,int64_t now);
