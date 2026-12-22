/* Wi-Fi only; fake event loop, AP, netif and hosted endpoint. No sockets. */
#include "../vl_net_model.h"
#include "wifi022_stubs.h"

static vl_net_model_t radio={.retry=vl_wifi_retry};
static vl_net_info_t screen;
static bool endpoint;
static unsigned enables,binds;
static vl_sta_start_t tf(void){assert(0);return VL_STA_ERROR;}
static bool enable(void){enables++;return true;}
static void clear(void){endpoint=false;}
static bool pair(void){binds++;return endpoint=true;}
static bool bound(void){return endpoint;}
static void publish(vl_net_info_t i){screen=i;}
static const vl_net_ops_t op={tf,vl_wifi_ready,vl_wifi_end,enable,clear,pair,bound,publish};

static void tick(int64_t dt){now+=dt;vl_net_poll(&radio,&op,now);}
static void tap(vl_net_event_t e){vl_net_apply(&radio,&op,e,now);}
static void join(void)
{
    assert(vl_net_allowed(screen,VL_NET_JOIN));
    vl_net_manual_result(&radio,&op,vl_wifi_begin(A,PA),now);
    assert(screen.wifi==VL_WIFI_STARTING && screen.host==VL_HOST_OFF);
}
static void gone(unsigned why)
{
    wifi_event_sta_disconnected_t ev={.reason=(uint8_t)why};
    ip0=false;
    on_link(NULL,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,&ev);
}
static void revoked(vl_net_event_t e)
{
    unsigned count=connects;
    tap(e);tick(30000000);
    assert(screen.wifi==VL_WIFI_OFF && !endpoint && !vl_wifi_retry() && connects==count);
    assert(!driver0 && !cfg.sta.password[0]);
}

int main(void)
{
    tick(30000000);assert(!vl_wifi_retry() && !connects && !inits);
    join();assert(connects==1);
    /* In-flight attempt, then no AP. It retries without a second config,
       shares the same credential in volatile driver memory and avoids spin. */
    tick(2000000);assert(connects==1 && !radio.retries);
    gone(WIFI_REASON_NO_AP_FOUND);tick(1);assert(connects==2 && radio.retries==1);
    gone(WIFI_REASON_ASSOC_TOOMANY);tick(4999999);assert(connects==2);
    tick(1);assert(connects==3 && inits==1 && radio.retries==2);
    got(&other);tick(10);assert(screen.wifi==VL_WIFI_STARTING);
    got(&station0);tick(10);assert(screen.wifi==VL_WIFI_UP && !enables && !binds);
    tap(VL_NET_HOST_ENABLE);tap(VL_NET_BIND);assert(endpoint && binds==1 && enables==1);

    /* Transient loss -> offline, no automatic hosted action, no PTT gate.
       Rejoin may reuse the endpoint only if the host wasn't disabled. */
    lost();tick(1000);assert(screen.wifi==VL_WIFI_STARTING && endpoint && !deinits);
    assert(!vl_net_allowed(screen,VL_NET_BIND) && vl_net_allowed(screen,VL_NET_DISCONNECT));
    tick(1999999);assert(connects==3);tick(1);assert(connects==4);
    got(&station0);tick(50);assert(screen.wifi==VL_WIFI_UP && screen.host==VL_HOST_ENDPOINT);
    assert(binds==1 && enables==1 && !deinits && !radio.retries);
    on_link(NULL,IP_EVENT,IP_EVENT_STA_LOST_IP,NULL);
    tick(10);tick(3000000);assert(connects==4 && screen.wifi==VL_WIFI_STARTING); /* still associated */
    got(&station0);tick(10);assert(screen.wifi==VL_WIFI_UP);
    lost();tick(10);tap(VL_NET_HOST_DISABLE);tick(2000000);
    assert(!endpoint && connects==5);
    got(&station0);tick(10);assert(screen.wifi==VL_WIFI_UP && screen.host==VL_HOST_OFF);
    lost();tick(10);revoked(VL_NET_FORGET);

    /* Never replay authentication/security failures or exceed the window. */
    join();unsigned saved=connects;gone(WIFI_REASON_AUTH_FAIL);tick(7000000);
    gone(WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY);tick(9000000);
    assert(connects==saved && !radio.retries);revoked(VL_NET_DISCONNECT);
    join();saved=connects;lost();tick(2000000);lost();tick(5000000);lost();
    tick(7999999);assert(connects==saved+2);tick(1);assert(connects==saved+3);
    lost();tick(9999999);assert(connects==saved+3 && screen.wifi==VL_WIFI_STARTING);
    tick(1);assert(screen.wifi==VL_WIFI_FAILED && !driver0 && connects==saved+3);
    tick(30000000);assert(connects==saved+3 && !cfg.sta.password[0]);

    join();saved=connects;lost();tick(2000000);lost();tick(5000000);lost();tick(8000000);
    got(&station0);tick(10);assert(screen.wifi==VL_WIFI_UP && connects==saved+3 && !radio.retries);
    revoked(VL_NET_DISCONNECT);

    /* System release must not kill or impersonate a shared TV lease. */
    join();assert(mb_tv_lan_begin(A,PA));saved=connects;
    lost();tick(2000000);assert(connects==saved);
    tick(3000000);assert(connects==saved+1 && !mb_tv_lan_ready() && connects==saved+1);
    tap(VL_NET_DISCONNECT);lost();tick(30000000);
    assert(!vl_wifi_retry() && connects==saved+1 && driver0);
    mb_tv_lan_end();assert(!driver0 && !cfg.sta.password[0] && !vl_wifi_retry());
    join();saved=connects;lost();fail_connect=true;tick(2000000);tick(5000000);tick(5000000);
    assert(connects==saved+2 && radio.retries==2);fail_connect=false;revoked(VL_NET_DISCONNECT);
    assert(!endpoint && binds==1 && enables==1);
    puts("PASS bounded STA retry, 25s deadline, no host rebind, transient recovery, DHCP, deny/auth, shared TV, cancel and credential cleanup");
    return 0;
}