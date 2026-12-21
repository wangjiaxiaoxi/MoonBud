#pragma once
#include <stdint.h>
#include <string.h>
#include <stdatomic.h>
enum { POD_HZ=16000, POD_HISTORY=32*POD_HZ };
typedef struct {
    int16_t *history;
    uint32_t decoded,position;
    bool reopen;
} pod_cursor_t;

// Requests encode seconds + 1 so that a seek to zero is distinct from none.
static inline void pod_jump(pod_cursor_t *p,uint32_t sec)
{
    p->position=sec*POD_HZ;
    uint32_t window=p->history?POD_HISTORY:0;
    if(p->position<p->decoded && p->decoded-p->position>window){
        p->reopen=true;
        p->decoded=0;
    }
}
static inline void pod_append(pod_cursor_t *p,const int16_t *src,size_t n)
{
    if(p->history){
        size_t at=p->decoded%POD_HISTORY,k=POD_HISTORY-at;
        if(k>n)k=n;
        memcpy(p->history+at,src,k*sizeof(*src));
        if(k<n)memcpy(p->history,src+k,(n-k)*sizeof(*src));
    }
    p->decoded+=n;
}
