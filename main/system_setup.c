#include "system_setup.h"
#include "wifi_touch.h"

// The foreground deadline also covers a blocked DNS, TLS or socket close.
// Changing codes must not extend the entire pairing window indefinitely.
bool mb_bind_tick(mb_bind_watch_t *w,mb_view_t *v,int64_t now)
{
    if(!w->until)return false;
    if(v->page!=XZ_SETUP || !v->net.pending){
        *w=(mb_bind_watch_t){0};v->bind_seconds=0;
        return false;
    }
    if(v->binding[0] && !w->code){
        w->code=true;w->until=now+120000000LL;
    }else if(v->issue==VL_CHAT_CONNECT && !w->probe && !v->binding[0]){
        w->probe=true;w->until=now+16000000LL;
    }
    if(now>=w->until){
        *w=(mb_bind_watch_t){0};v->bind_seconds=0;v->bind_timeout=true;
        return true;
    }
    v->bind_seconds=(uint8_t)((w->until-now+999999)/1000000);
    return false;
}
bool mb_system_can_connect(const mb_view_t *v)
{
    return !v->net.pending && v->net.wifi!=VL_WIFI_STARTING &&
           v->net.wifi!=VL_WIFI_UP && v->net.wifi!=VL_WIFI_STOP_FAILED;
}
bool mb_system_can_bind(const mb_view_t *v)
{
    return !v->net.pending && v->net.wifi==VL_WIFI_UP &&
           (v->net.host==VL_HOST_NEEDS_BIND || v->net.host==VL_HOST_BIND_FAILED || v->net.host==VL_HOST_ENDPOINT);
}
static bool hosted(const mb_view_t *v){return v->net.host_saved || v->net.host>=VL_HOST_NEEDS_BIND;}
static bool has_wifi(const mb_view_t *v){return v->net.pending || v->net.wifi!=VL_WIFI_OFF;}

bool mb_system_action(mb_view_t *v,mb_action_t tap,vl_net_event_t *request)
{
    *request=VL_NET_NONE;
    if(v->page==CALIBRATE && tap==ACT_NET_SETUP){
        v->page=NET_SETUP;v->net_confirm=VL_NET_NONE;return true;
    }
    if(v->page==CALIBRATE && tap==ACT_XZ_SETUP){
        v->page=XZ_SETUP;v->net_confirm=VL_NET_NONE;return true;
    }
    if(v->page==NET_SETUP){
        switch(tap){
        case ACT_BACK:v->page=CALIBRATE;break;
        case ACT_NET_CONNECT:if(mb_system_can_connect(v))*request=VL_NET_CONNECT;break;
        case ACT_NET_DISCONNECT:if(has_wifi(v)){v->page=NET_CONFIRM;v->net_confirm=VL_NET_DISCONNECT;}break;
        case ACT_NET_FORGET:if(has_wifi(v) || v->net.saved){v->page=NET_CONFIRM;v->net_confirm=VL_NET_FORGET;}break;
        default:break;
        }
        return true;
    }
    if(v->page==XZ_SETUP){
        switch(tap){
        case ACT_BACK:v->page=CALIBRATE;break;
        case ACT_AUTO_TOGGLE:v->pref.auto_listen=!v->pref.auto_listen;break;
        case ACT_CHAT_TOGGLE:v->pref.continuous=!v->pref.continuous;break;
        case ACT_CAPTION_TOGGLE:v->caption_enabled=!v->caption_enabled;break;
        case ACT_ROLE_PICK:v->page=ROLE_PICKER;break;
        case ACT_SYSTEM_HELP:v->page=SYSTEM_HELP;break;
        case ACT_NET_HOST:
            if(hosted(v))*request=VL_NET_HOST_DISABLE;
            else if(!v->net.pending && v->net.wifi==VL_WIFI_UP){v->page=NET_CONFIRM;v->net_confirm=VL_NET_HOST_ENABLE;}
            break;
        case ACT_NET_BIND:if(mb_system_can_bind(v))*request=VL_NET_BIND;break;
        default:break;
        }
        return true;
    }
    if(v->page==SYSTEM_HELP){
        if(tap==ACT_BACK)v->page=XZ_SETUP;
        return true;
    }
    if(v->page!=NET_CONFIRM)return false;
    if(tap==ACT_NET_CONFIRM){
        if((v->net_confirm==VL_NET_FORGET && (has_wifi(v) || v->net.saved)) ||
           (v->net_confirm==VL_NET_DISCONNECT && has_wifi(v)))*request=v->net_confirm;
        if(v->net_confirm==VL_NET_HOST_ENABLE && !v->net.pending && v->net.wifi==VL_WIFI_UP && !hosted(v))
            *request=VL_NET_HOST_ENABLE;
    }
    if(tap==ACT_BACK || tap==ACT_NET_CONFIRM){v->page=v->net_confirm==VL_NET_HOST_ENABLE?XZ_SETUP:NET_SETUP;v->net_confirm=VL_NET_NONE;}
    return true;
}

mb_action_t mb_system_hit(const mb_view_t *v,int x,int y)
{
    if(x>=342 && x<455 && y>=15 && y<69)return ACT_BACK;
    if(v->page==NET_CONFIRM){
        if(y>=370 && y<441 && x>=246 && x<444)return ACT_NET_CONFIRM;
        return y>=370 && y<441 && x>=39 && x<229?ACT_BACK:ACT_NONE;
    }
    if(mb_wifi_page(v->page))return mb_wifi_hit(v,x,y);
    bool left=x>=32 && x<230,right=x>=250 && x<448;
    if(v->page==NET_SETUP){
        if(x>=32 && x<448 && mb_system_can_connect(v)){
            if(y>=219 && y<279)return ACT_NET_SCAN;
            if(y>=291 && y<351)return ACT_NET_CONNECT;
        }
        if(y>=384 && y<438){
            if(left && has_wifi(v))return ACT_NET_DISCONNECT;
            if(right && (has_wifi(v) || v->net.saved))return ACT_NET_FORGET;
        }
        return ACT_NONE;
    }
    if(v->page!=XZ_SETUP)return ACT_NONE;
    if(y>=140 && y<194){
        if(left && (hosted(v) || (!v->net.pending && v->net.wifi==VL_WIFI_UP)))return ACT_NET_HOST;
        if(right && v->bind_seconds)return ACT_BIND_CANCEL;
        if(right && mb_system_can_bind(v))return ACT_NET_BIND;
    }
    if(x>=30 && x<450 && y>=228 && y<282)return ACT_AUTO_TOGGLE;
    if(x>=30 && x<450 && y>=288 && y<342)return ACT_CHAT_TOGGLE;
    if(x>=30 && x<450 && y>=348 && y<402)return ACT_CAPTION_TOGGLE;
    if(y>=406 && y<460){
        if(left)return ACT_ROLE_PICK;
        if(right)return ACT_SYSTEM_HELP;
    }
    return ACT_NONE;
}
