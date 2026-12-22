#include "vl_net_model.h"

bool vl_net_revocation(vl_net_event_t event)
{
    return event==VL_NET_DISCONNECT || event==VL_NET_FORGET || event==VL_NET_HOST_DISABLE;
}
bool vl_net_allowed(vl_net_info_t info,vl_net_event_t event)
{
    if(event==VL_NET_HOST_DISABLE)return info.host_saved || info.host!=VL_HOST_OFF;
    if(event==VL_NET_FORGET && info.saved)return true;
    if(event==VL_NET_DISCONNECT || event==VL_NET_FORGET)return info.wifi!=VL_WIFI_OFF || info.pending;
    if(info.pending)return false;
    switch(event){
    case VL_NET_CONNECT:case VL_NET_JOIN:return info.wifi!=VL_WIFI_UP && info.wifi!=VL_WIFI_STARTING && info.wifi!=VL_WIFI_STOP_FAILED;
    case VL_NET_HOST_ENABLE:return info.wifi==VL_WIFI_UP && (info.host==VL_HOST_OFF || info.host==VL_HOST_ENABLE_FAILED);
    case VL_NET_BIND:return info.wifi==VL_WIFI_UP && (info.host==VL_HOST_NEEDS_BIND || info.host==VL_HOST_BIND_FAILED || info.host==VL_HOST_ENDPOINT);
    default:return false;
    }
}
static void drop(vl_net_model_t *m,const vl_net_ops_t *p,vl_wifi_state_t next)
{
    p->disable();m->info.host=VL_HOST_OFF;
    m->info.wifi=p->stop()?next:VL_WIFI_STOP_FAILED;
    m->wait_until=m->next_retry=0;
    m->retries=0;
}
static void begin_wait(vl_net_model_t *m,int64_t now)
{
    /* Initial join and lost link use the same finite budget. Repeated polls,
     * disconnect notifications or another attempt never extend the deadline. */
    m->info.wifi=VL_WIFI_STARTING;
    m->wait_until=now+25000000LL;
    m->next_retry=now+2000000LL;
    m->retries=0;
}
static void apply_join(vl_net_model_t *m,const vl_net_ops_t *p,vl_sta_start_t r,int64_t now)
{
    if(r==VL_STA_STARTED)begin_wait(m,now);
    else drop(m,p,r==VL_STA_MISSING?VL_WIFI_NO_CONFIG:r==VL_STA_INVALID?VL_WIFI_BAD_CONFIG:
                  r==VL_STA_NO_CARD?VL_WIFI_NO_CARD:r==VL_STA_READ_ERROR?VL_WIFI_READ_ERROR:VL_WIFI_FAILED);
}
void vl_net_manual_result(vl_net_model_t *m,const vl_net_ops_t *p,bool accepted,int64_t now)
{
    p->disable();m->info.host=VL_HOST_OFF;
    apply_join(m,p,accepted?VL_STA_STARTED:VL_STA_ERROR,now);
    p->publish(m->info);
}
void vl_net_apply(vl_net_model_t *m,const vl_net_ops_t *p,vl_net_event_t event,int64_t now)
{
    if(vl_net_revocation(event)){
        if(event==VL_NET_HOST_DISABLE){p->disable();m->info.host=VL_HOST_OFF;}
        else drop(m,p,VL_WIFI_OFF);
    }else if(vl_net_allowed(m->info,event)){
        if(event==VL_NET_CONNECT){
            p->disable();m->info.host=VL_HOST_OFF;
            apply_join(m,p,p->connect(),now);
        }else if(event==VL_NET_HOST_ENABLE){
            m->info.host=p->enable()?VL_HOST_NEEDS_BIND:VL_HOST_ENABLE_FAILED;
        }else if(event==VL_NET_BIND){
            bool recheck=m->info.host==VL_HOST_ENDPOINT && p->bound();
            m->info.host=VL_HOST_BINDING;
            p->publish(m->info);
            bool verified=p->bind();
            m->info.host=((verified || recheck) && p->bound())?VL_HOST_ENDPOINT:VL_HOST_BIND_FAILED;
        }
    }
    p->publish(m->info);
}
void vl_net_poll(vl_net_model_t *m,const vl_net_ops_t *p,int64_t now)
{
    if(m->info.wifi==VL_WIFI_STARTING){
        if(p->ip()){
            m->info.wifi=VL_WIFI_UP;
            m->wait_until=m->next_retry=0;
            m->retries=0;
        }else if(now>=m->wait_until)drop(m,p,VL_WIFI_FAILED);
        else if(m->retry && m->retries<3 && now>=m->next_retry && m->retry()){
            m->retries++;
            // Leave a late attempt for routers still starting at power-on.
            // No extra time is granted beyond the original 25 second limit.
            m->next_retry=now+(m->retries==1?5000000LL:8000000LL);
        }
    }else if(m->info.wifi==VL_WIFI_UP && !p->ip()){
        /* Temporarily offline: never claim the transport is usable or bind
         * again automatically. Keep this lease's in-RAM endpoint until timeout. */
        if(m->retry)begin_wait(m,now);
        else drop(m,p,VL_WIFI_FAILED);
    }
    if(m->info.host==VL_HOST_ENDPOINT && !p->bound())m->info.host=VL_HOST_BIND_FAILED;
    p->publish(m->info);
}
