#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../vl_net_model.h"
#include "../vl_net_profile.h"

static unsigned starts,stops,enables,binds,clears,polls;
static bool link,host,stop_ok=true;
static vl_sta_start_t start_mode=VL_STA_STARTED;
static vl_net_info_t screen;
static vl_sta_start_t start(void){starts++;return start_mode;}
static bool up(void){polls++;return link;}
static bool stop(void){stops++;return stop_ok;}
static bool enable(void){enables++;return true;}
static void clear(void){clears++;host=false;}
static bool bind(void){binds++;if(host)return false;return host=true;}
static bool bound(void){return host;}
static void screen_update(vl_net_info_t v){screen=v;}
static const vl_net_ops_t ops={start,up,stop,enable,clear,bind,bound,screen_update};
static void profile(void)
{
    vl_profile_t p={0};
    const char *good="{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"fixture88\"}";
    const char *legacy="{\"wifi_ssid\":\"虚构网络\",\"wifi_password\":\"fixture88\",\"xiaozhi_enabled\":true,\"ota_url\":\"https://api.tenclass.net/xiaozhi/ota/\"}";
    assert(vl_profile_parse(&p,good,strlen(good)) && strlen(p.ssid)==9 && strlen(p.password)==9);
    assert(vl_profile_parse(&p,legacy,strlen(legacy)) && p.ssid[0]);
    const char *bad[]={
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"short\"}",
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"fixture88\",\"wifi_ssid\":\"duplicate\"}",
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"fixture88\",\"xiaozhi_enabled\":1}",
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"fixture88\",\"ota_url\":\"https://example.invalid/\"}",
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"fixture88\",\"websocket_url\":\"wss://example.invalid/\"}",
        "{\"wifi_ssid\":\"abc\\u0000hidden\",\"wifi_password\":\"fixture88\"}",
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"has\\nnewline\"}",
        "{\"wifi_ssid\":\"simulated\",\"wifi_password\":\"not_a_real_test\"}{}"
    };
    const char *path="tests/.local/fixture-moonbud.json";
    FILE *file=fopen(path,"wb");assert(file);
    assert(fwrite("\xef\xbb\xbf",1,3,file)==3);
    assert(fputs(legacy,file)>=0 && fputs("\r\n",file)>=0 && !fclose(file));
    assert(vl_profile_load(&p)==VL_STA_STARTED && !strcmp(p.password,"fixture88"));
    file=fopen(path,"wb");assert(file && fputs(bad[0],file)>=0 && !fclose(file));
    assert(vl_profile_load(&p)==VL_STA_INVALID && !*p.password && !*p.ssid);
    assert(remove(path)==0 && vl_profile_load(&p)==VL_STA_MISSING);
    const vl_profile_t zero={0};
    for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);i++)
        assert(!vl_profile_parse(&p,bad[i],strlen(bad[i])) && !memcmp(&p,&zero,sizeof p));
    assert(!vl_profile_parse(&p,good,1025));
    puts("PASS synthetic TF schema length, missing/dup/control characters, old values never consent, only fixed hosted discovery");
}
static void setup(void)
{
    vl_net_model_t m={0};
    vl_net_poll(&m,&ops,100);
    vl_net_apply(&m,&ops,VL_NET_BIND,200);vl_net_apply(&m,&ops,VL_NET_HOST_ENABLE,300);
    assert(!starts && !polls && !binds && !enables && screen.wifi==VL_WIFI_OFF);
    start_mode=VL_STA_NO_CARD;vl_net_apply(&m,&ops,VL_NET_CONNECT,350);
    assert(screen.wifi==VL_WIFI_NO_CARD);
    start_mode=VL_STA_READ_ERROR;vl_net_apply(&m,&ops,VL_NET_CONNECT,360);
    assert(screen.wifi==VL_WIFI_READ_ERROR);
    start_mode=VL_STA_MISSING;vl_net_apply(&m,&ops,VL_NET_CONNECT,400);
    assert(screen.wifi==VL_WIFI_NO_CONFIG && !binds && !enables);
    start_mode=VL_STA_INVALID;vl_net_apply(&m,&ops,VL_NET_CONNECT,500);
    assert(screen.wifi==VL_WIFI_BAD_CONFIG);
    start_mode=VL_STA_STARTED;vl_net_apply(&m,&ops,VL_NET_CONNECT,600);
    assert(screen.wifi==VL_WIFI_STARTING && screen.host==VL_HOST_OFF && starts==5);
    vl_net_apply(&m,&ops,VL_NET_CONNECT,700);assert(starts==5);
    vl_net_poll(&m,&ops,25000601);
    assert(screen.wifi==VL_WIFI_FAILED && !binds && !enables);
    vl_net_apply(&m,&ops,VL_NET_CONNECT,26000000);
    link=true;vl_net_poll(&m,&ops,26100000);
    assert(screen.wifi==VL_WIFI_UP && screen.host==VL_HOST_OFF && !binds);
    vl_net_apply(&m,&ops,VL_NET_HOST_ENABLE,26200000);
    assert(screen.host==VL_HOST_NEEDS_BIND && enables==1 && !binds);
    vl_net_apply(&m,&ops,VL_NET_BIND,26300000);
    assert(binds==1 && screen.host==VL_HOST_ENDPOINT);
    vl_net_apply(&m,&ops,VL_NET_BIND,26300001);
    assert(binds==2 && screen.host==VL_HOST_ENDPOINT);
    vl_net_poll(&m,&ops,26301000);
    assert(screen.host==VL_HOST_ENDPOINT && vl_net_allowed(screen,VL_NET_BIND));
    host=false;vl_net_poll(&m,&ops,26302000);
    assert(screen.host==VL_HOST_BIND_FAILED && vl_net_allowed(screen,VL_NET_BIND));
    vl_net_apply(&m,&ops,VL_NET_HOST_DISABLE,26400000);
    assert(!host && screen.host==VL_HOST_OFF && screen.wifi==VL_WIFI_UP);
    assert(vl_net_allowed((vl_net_info_t){.saved=true},VL_NET_FORGET));
    assert(!vl_net_allowed((vl_net_info_t){.saved=true},VL_NET_DISCONNECT));
    stop_ok=false;vl_net_apply(&m,&ops,VL_NET_FORGET,26500000);
    assert(screen.wifi==VL_WIFI_STOP_FAILED && !host && !vl_net_allowed(screen,VL_NET_CONNECT));
    stop_ok=true;vl_net_apply(&m,&ops,VL_NET_DISCONNECT,26600000);
    assert(screen.wifi==VL_WIFI_OFF && screen.host==VL_HOST_OFF);
    assert(starts==6 && binds==2 && clears>2 && stops>3);
    puts("PASS explicit association, timeout, failures, independent hosted consent/bind/revoke, forget and stop failure retry; no services");
}
int main(void){profile();setup();return 0;}
