/* Host stand-ins. No OS sockets, radio, DHCP, NVS or real Wi-Fi profile. */
#include <assert.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "vl_network.h"
typedef struct {uint8_t reason;} wifi_event_sta_disconnected_t;
enum { WIFI_REASON_NO_AP_FOUND=201,WIFI_REASON_BEACON_TIMEOUT=200,WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD=212,
       WIFI_REASON_AUTH_FAIL=202,WIFI_REASON_HANDSHAKE_TIMEOUT=204,WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT=15,
       WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY=210,WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD=211,
       WIFI_REASON_ASSOC_TOOMANY=5,WIFI_ALL_CHANNEL_SCAN=1,WIFI_CONNECT_AP_BY_SIGNAL=0 };
typedef int esp_err_t;
typedef int esp_event_base_t;
typedef struct {int id;} esp_netif_t;
typedef struct {struct {uint32_t addr;} ip;} esp_netif_ip_info_t;
typedef struct {esp_netif_t *esp_netif;esp_netif_ip_info_t ip_info;} ip_event_got_ip_t;
typedef struct {uint8_t ssid[33];} wifi_ap_record_t;
typedef struct{int nvs_enable;} wifi_init_config_t;
typedef struct {
    struct {
        uint8_t ssid[32],password[64];
        struct {int authmode;} threshold;
        struct {bool capable;} pmf_cfg;
        int sae_pwe_h2e,scan_method,sort_method,failure_retry_cnt;
    } sta;
} wifi_config_t;
enum{ESP_OK,ESP_ERR_INVALID_STATE,ESP_ERR_WIFI_NOT_INIT,ESP_ERR_WIFI_NOT_STARTED,ESP_LOG_NONE,
     IP_EVENT,WIFI_EVENT,IP_EVENT_STA_GOT_IP,IP_EVENT_STA_LOST_IP,WIFI_EVENT_STA_DISCONNECTED,
     WIFI_STORAGE_RAM,WIFI_MODE_STA,WIFI_IF_STA,WIFI_AUTH_WPA2_PSK,WPA3_SAE_PWE_BOTH};
#define WIFI_INIT_CONFIG_DEFAULT() ((wifi_init_config_t){.nvs_enable=1})
#define pdMS_TO_TICKS(x) (x)
static void vTaskDelay(int n){(void)n;assert(0);}
static esp_netif_t station0={.id=1},other={.id=2};
static int64_t now;
static unsigned connects,inits,starts,stops,deinits,registrations,unregistrations,netifs;
static bool driver0,started0,ip0,fail_stop,fail_connect,fail_register;
static wifi_config_t cfg;
static int64_t esp_timer_get_time(void){return now;}
static int esp_netif_init(void){return ESP_OK;}
static int esp_event_loop_create_default(void){return ESP_ERR_INVALID_STATE;}
static void esp_log_level_set(const char *label,int level){assert(label && level==ESP_LOG_NONE);}
static esp_netif_t *esp_netif_get_handle_from_ifkey(const char *s)
{assert(!strcmp(s,"WIFI_STA_DEF"));return netifs?&station0:NULL;}
static esp_netif_t *esp_netif_create_default_wifi_sta(void){assert(!netifs++);return &station0;}
typedef void (*handler_t)(void*,int,int32_t,void*);
static int esp_event_handler_register(int a,int b,handler_t h,void *ctx)
{assert(a && b && h && !ctx); if(fail_register && b==IP_EVENT_STA_LOST_IP)return -33;registrations++;return ESP_OK;}
static int esp_event_handler_unregister(int a,int b,handler_t h)
{assert(a && b && h);unregistrations++;return ESP_OK;}
static int esp_wifi_init(const wifi_init_config_t *p){assert(!driver0 && !p->nvs_enable);driver0=true;inits++;return ESP_OK;}
static int esp_wifi_set_storage(int n){assert(driver0 && n==WIFI_STORAGE_RAM);return ESP_OK;}
static int esp_wifi_set_mode(int n){assert(driver0 && n==WIFI_MODE_STA);return ESP_OK;}
static int esp_wifi_set_config(int n,const wifi_config_t *c)
{
    assert(driver0 && n==WIFI_IF_STA);
    if(c->sta.ssid[0])assert(c->sta.threshold.authmode==WIFI_AUTH_WPA2_PSK && c->sta.pmf_cfg.capable && c->sta.sae_pwe_h2e==WPA3_SAE_PWE_BOTH);
    if(c->sta.ssid[0])assert(c->sta.scan_method==WIFI_ALL_CHANNEL_SCAN && c->sta.failure_retry_cnt==1);
    cfg=*c;return ESP_OK;
}
static int esp_wifi_get_config(int n,wifi_config_t *c){assert(driver0 && n==WIFI_IF_STA);*c=cfg;return ESP_OK;}
static int esp_wifi_start(void){assert(driver0 && !started0);starts++;started0=true;return ESP_OK;}
static int esp_wifi_disconnect(void){assert(driver0 && started0);ip0=false;return ESP_OK;}
static int esp_wifi_stop(void){assert(driver0 && started0);stops++;if(fail_stop)return -99;started0=false;return ESP_OK;}
static int esp_wifi_deinit(void){assert(driver0 && !started0);deinits++;driver0=false;memset(&cfg,0,sizeof(cfg));return ESP_OK;}
static int esp_wifi_connect(void){assert(driver0 && started0);connects++;return fail_connect?-1:ESP_OK;}
static int esp_wifi_sta_get_ap_info(wifi_ap_record_t *a){memcpy(a->ssid,cfg.sta.ssid,32);return ip0?ESP_OK:-1;}
static int esp_netif_get_ip_info(esp_netif_t *s,esp_netif_ip_info_t *ip)
{assert(s==&station0);ip->ip.addr=ip0?0xc0a8010a:0;return ESP_OK;}
#include "lan_under_test.h"
static void got(esp_netif_t *s)
{
    ip_event_got_ip_t e={.esp_netif=s,.ip_info={.ip={.addr=0xc0a8010a}}};
    if(s==&station0)ip0=started0;
    on_link(NULL,IP_EVENT,IP_EVENT_STA_GOT_IP,&e);
}
static void lost(void)
{
    ip0=false;
    on_link(NULL,WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,NULL);
}
#define A "Example-A"
#define B "Example-B"
#define PA "example-A123"
#define PB "example-B123"
int main(void)
{
    assert(link_reason(201)==VL_LINK_NO_AP && link_reason(202)==VL_LINK_AUTH &&
           link_reason(204)==VL_LINK_AUTH && link_reason(210)==VL_LINK_SECURITY && link_reason(5)==VL_LINK_BUSY);
    assert(!vl_wifi_ready() && !mb_tv_lan_ready() && !mb_tv_lan_up() && !inits && !connects);
    assert(!vl_wifi_begin(NULL,PA) && !vl_wifi_begin("","12345678") && !vl_wifi_begin(A,"short"));
    fail_register=true;
    assert(!vl_wifi_begin(A,PA) && !inits && registrations==2 && unregistrations==2);
    fail_register=false;

    /* TV owns initial attempt; System shares it without another driver or call. */
    assert(mb_tv_lan_begin(A,PA) && inits==1 && starts==1 && connects==0);
    assert(!vl_wifi_ready() && !mb_tv_lan_ready() && connects==1);
    assert(vl_wifi_begin(A,PA) && vl_wifi_begin(A,PA) && connects==1 && inits==1);
    assert(!vl_wifi_begin(B,PB) && !vl_wifi_begin(A,PB));
    got(&other);assert(!mb_tv_lan_up() && !vl_wifi_ready());
    got(&station0);assert(mb_tv_lan_ready() && vl_wifi_ready() && mb_tv_lan_up());
    assert(vl_wifi_end() && vl_wifi_end() && !vl_wifi_ready() && mb_tv_lan_ready());
    assert(!stops && !deinits && connects==1);
    mb_tv_lan_end();assert(stops==1 && deinits==1 && !cfg.sta.ssid[0] && !cfg.sta.password[0]);
    got(&station0);assert(!mb_tv_lan_up() && !vl_wifi_ready());

    /* System owns first. TV fails closed on conflict, can share; reverse release. */
    assert(vl_wifi_begin(B,PB) && connects==2 && inits==2 && registrations==5 && netifs==1);
    assert(!mb_tv_lan_begin(A,PA) && !mb_tv_lan_begin(B,PA));
    assert(mb_tv_lan_begin(B,PB));
    now=6000000;assert(!mb_tv_lan_ready() && connects==2);
    got(&station0);assert(vl_wifi_ready() && mb_tv_lan_ready());
    mb_tv_lan_end();assert(!mb_tv_lan_ready() && vl_wifi_ready() && deinits==1);
    lost();now+=30000000;
    for(int i=0;i<20;i++)assert(!vl_wifi_ready() && !mb_tv_lan_ready() && connects==2);
    assert(vl_wifi_begin(B,PB) && connects==3); /* explicit retry only */
    fail_stop=true;
    assert(!vl_wifi_end() && !vl_wifi_ready() && deinits==1);
    fail_stop=false;
    assert(vl_wifi_end() && deinits==2 && !cfg.sta.password[0]);

    /* Failed System association request cleans its own RAM, never auto-retries. */
    fail_connect=true;
    assert(!vl_wifi_begin(B,PB) && connects==4 && deinits==3);
    assert(!vl_wifi_ready() && !cfg.sta.password[0]);
    fail_connect=false;

    /* TV initial retry survives but no second role is acquired or retried. */
    assert(mb_tv_lan_begin(A,PA));
    assert(!mb_tv_lan_ready() && connects==5);
    lost();assert(!vl_wifi_ready() && !mb_tv_lan_ready() && connects==5);
    now+=6000000;assert(!mb_tv_lan_ready() && connects==6);
    mb_tv_lan_end();assert(deinits==4 && !mb_tv_lan_ready() && !vl_wifi_ready());
    assert(vl_wifi_begin("01234567890123456789012345678901",PA));
    got(&station0);assert(vl_wifi_ready());
    assert(mb_tv_lan_begin("01234567890123456789012345678901",PA) && mb_tv_lan_ready());
    mb_tv_lan_end();assert(vl_wifi_ready() && vl_wifi_end() && deinits==5);

    puts("PASS dual STA lease: isolated claims, no System auto-connect, in-flight join shared, both release orders, conflicts, transient failures, RAM cleanup, TV-only retry");
}
