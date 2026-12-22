/* One RAM-only ESP-IDF STA, owned by explicit System/TV or an exclusive scan. */
#include "xiaozhi.h"
#include "vl_net_model.h"
#include "mb_tv_lan.h"
#include "vl_wifi_scan_internal.h"
#include <stdatomic.h>
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static atomic_bool tracking,has_ip,connecting;
static atomic_int link_issue;
vl_link_issue_t vl_wifi_diagnostic(void){return (vl_link_issue_t)atomic_load(&link_issue);}
static vl_link_issue_t link_reason(unsigned why)
{
    switch(why){
    case WIFI_REASON_NO_AP_FOUND:case WIFI_REASON_BEACON_TIMEOUT:
    case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:return VL_LINK_NO_AP;
    case WIFI_REASON_AUTH_FAIL:case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:return VL_LINK_AUTH;
    case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
    case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:return VL_LINK_SECURITY;
    case WIFI_REASON_ASSOC_TOOMANY:return VL_LINK_BUSY;
    default:return VL_LINK_DROP;
    }
}
static atomic_flag gate=ATOMIC_FLAG_INIT;
static esp_netif_t *station;
static bool events,driver,started,system_claim,tv_claim,scan_claim,profile_loaded;
static int64_t tv_retry;
static void lock_radio(void)
{
    while(atomic_flag_test_and_set_explicit(&gate,memory_order_acquire))
        vTaskDelay(pdMS_TO_TICKS(10));
}
static void unlock_radio(void)
{
    atomic_flag_clear_explicit(&gate,memory_order_release);
}
static void wipe(void *p,size_t n)
{
    volatile unsigned char *b=p;
    while(n--)*b++=0;
}
static void on_link(void *arg,esp_event_base_t base,int32_t event,void *data)
{
    (void)arg;
    if(!atomic_load(&tracking))return;
    if(base==IP_EVENT && event==IP_EVENT_STA_GOT_IP){
        const ip_event_got_ip_t *info=data;
        if(info && info->esp_netif==station && info->ip_info.ip.addr){
            atomic_store(&link_issue,VL_LINK_NONE);
            atomic_store(&has_ip,true);
            atomic_store(&connecting,false);
        }
    }else if((base==IP_EVENT && event==IP_EVENT_STA_LOST_IP) ||
             (base==WIFI_EVENT && event==WIFI_EVENT_STA_DISCONNECTED)){
        if(base==WIFI_EVENT){
            const wifi_event_sta_disconnected_t *ev=data;
            atomic_store(&link_issue,ev?link_reason(ev->reason):VL_LINK_DROP);
        }else if(atomic_load(&has_ip))atomic_store(&link_issue,VL_LINK_DHCP);
        atomic_store(&has_ip,false);
        atomic_store(&connecting,false);
    }
}
static bool platform(void)
{
    if(events)return true;
    esp_err_t r=esp_netif_init();
    if(r!=ESP_OK && r!=ESP_ERR_INVALID_STATE)return false;
    r=esp_event_loop_create_default();
    if(r!=ESP_OK && r!=ESP_ERR_INVALID_STATE)return false;
    if(!station){
        station=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
        if(!station)station=esp_netif_create_default_wifi_sta();
    }
    if(!station)return false;
    if(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,on_link,NULL)!=ESP_OK)return false;
    if(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,on_link,NULL)!=ESP_OK){
        (void)esp_event_handler_unregister(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,on_link);
        return false;
    }
    if(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_LOST_IP,on_link,NULL)!=ESP_OK){
        (void)esp_event_handler_unregister(IP_EVENT,IP_EVENT_STA_GOT_IP,on_link);
        (void)esp_event_handler_unregister(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,on_link);
        return false;
    }
    events=true;
    return true;
}
/* Called only with no live lease and the gate held. Deinit actually releases
 * the driver's RAM config; a failed stop stays visible to System for retry. */
static bool shut(void)
{
    bool was_tracking=atomic_exchange(&tracking,false);
    atomic_store(&has_ip,false);
    atomic_store(&connecting,false);
    tv_retry=0;
    if(started){
        if(was_tracking)(void)esp_wifi_disconnect();
        esp_err_t rc=esp_wifi_stop();
        if(rc!=ESP_OK && rc!=ESP_ERR_WIFI_NOT_INIT && rc!=ESP_ERR_WIFI_NOT_STARTED)return false;
        started=false;
        if(rc==ESP_ERR_WIFI_NOT_INIT){driver=false;profile_loaded=false;}
    }
    if(driver){
        if(profile_loaded){
            wifi_config_t blank={0};
            (void)esp_wifi_set_config(WIFI_IF_STA,&blank);
        }
        esp_err_t rc=esp_wifi_deinit();
        if(rc!=ESP_OK && rc!=ESP_ERR_WIFI_NOT_INIT)return false;
        driver=false;profile_loaded=false;
    }
    return true;
}
/* Configure one volatile STA without setting a profile or associating. */
static bool init_sta(void)
{
    if(!shut() || !platform())return false;
    esp_log_level_set("wifi",ESP_LOG_NONE);
    esp_log_level_set("esp_netif_handlers",ESP_LOG_NONE);
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable=0;
#if defined(ESP_PLATFORM) && CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP
    // The PSRAM Wi-Fi preset defaults to 16 permanent internal TX buffers.
    // Reserve room for the panel and HTTPS; keep the driver's TX cache.
    if(init.static_tx_buf_num>6)init.static_tx_buf_num=6;
#endif
    if(esp_wifi_init(&init)!=ESP_OK)return false;
    driver=true;
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK){
#ifdef ESP_PLATFORM
        // Use the same regulatory domain for discovery, TF and saved profiles.
        if(esp_wifi_set_country_code(MB_WIFI_COUNTRY,true)==ESP_OK)return true;
#else
        return true;
#endif
    }
    (void)shut();return false;
}
static bool start_sta(bool association)
{
    if(esp_wifi_start()!=ESP_OK){(void)shut();return false;}
    started=true;
    atomic_store(&tracking,association);
    return true;
}
static bool claim(const char *ssid,size_t n,const char *password,size_t p)
{
    if(scan_claim)return false;
    wifi_config_t c={0};
    if(system_claim || tv_claim){
        /* No different SSID or password may overwrite an active lease. */
        bool ok=started && esp_wifi_get_config(WIFI_IF_STA,&c)==ESP_OK &&
           strnlen((char *)c.sta.ssid,32)==n && !memcmp(c.sta.ssid,ssid,n) &&
           strnlen((char *)c.sta.password,64)==p && !memcmp(c.sta.password,password,p);
        wipe(&c,sizeof(c));return ok;
    }
    if(!init_sta())return false;
    memcpy(c.sta.ssid,ssid,n);memcpy(c.sta.password,password,p);
    // A mesh may advertise one SSID from several radios. Try stronger
    // candidates first, with a bounded retry inside this explicit join.
    c.sta.scan_method=WIFI_ALL_CHANNEL_SCAN;
    c.sta.sort_method=WIFI_CONNECT_AP_BY_SIGNAL;
    c.sta.failure_retry_cnt=1;
    c.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    c.sta.pmf_cfg.capable=true;
    c.sta.sae_pwe_h2e=WPA3_SAE_PWE_BOTH;
    profile_loaded=true; /* even a failed config must not leave partial secrets */
    bool ok=esp_wifi_set_config(WIFI_IF_STA,&c)==ESP_OK;
    wipe(&c,sizeof(c));
    if(!ok){(void)shut();return false;}
    return start_sta(true);
}
int vl_wifi_scan_lease_open(void)
{
    lock_radio();
    int status=0;
    if(!system_claim && !tv_claim && !scan_claim){
        scan_claim=init_sta() && start_sta(false);
        status=scan_claim?1:-1;
    }
    unlock_radio();
    return status;
}
bool vl_wifi_scan_lease_close(void)
{
    lock_radio();
    bool ok=false;
    if(!system_claim && !tv_claim){
        scan_claim=false;
        ok=shut();
    }
    unlock_radio();
    return ok;
}
static bool dimensions(const char *ssid,const char *password,size_t *n,size_t *p)
{
    if(!ssid || !password)return false;
    *n=strnlen(ssid,33);*p=strnlen(password,64);
    return *n && *n<=32 && *p>=8 && *p<=63;
}
static bool linked(void)
{
    if(!started || !atomic_load(&has_ip))return false;
    wifi_ap_record_t ap;
    esp_netif_ip_info_t ip;
    bool up=esp_wifi_sta_get_ap_info(&ap)==ESP_OK &&
            esp_netif_get_ip_info(station,&ip)==ESP_OK && ip.ip.addr!=0;
    wipe(&ap,sizeof(ap));
    return up;
}
static bool connect_once(void)
{
    if(atomic_load(&connecting))return true; /* share the existing attempt */
    tv_retry=esp_timer_get_time()+5000000LL;
    atomic_store(&connecting,true);
    if(esp_wifi_connect()==ESP_OK)return true;
    atomic_store(&connecting,false);
    return false;
}
bool vl_wifi_begin(const char *ssid,const char *password)
{
    size_t n,p;
    if(!dimensions(ssid,password,&n,&p))return false;
    lock_radio();
    atomic_store(&link_issue,VL_LINK_NONE);
    bool ok=claim(ssid,n,password,p);
    if(ok){
        system_claim=true;
        if(!linked() && !connect_once()){
            system_claim=false;
            if(!tv_claim)(void)shut();
            ok=false;
        }
    }
    if(!ok)atomic_store(&link_issue,VL_LINK_DRIVER);
    unlock_radio();
    return ok;
}
/* For the retained optional bridge symbol only. System is the explicit caller
 * in 0.1.11; the XiaoZhi setup and status poll must not call this wrapper. */
void vl_wifi_start(const char *ssid,const char *password){(void)vl_wifi_begin(ssid,password);}
bool vl_wifi_ready(void)
{
    lock_radio();
    bool up=system_claim && linked();
    if(!up && system_claim && started && atomic_load(&connecting)){
        wifi_ap_record_t ap;
        if(esp_wifi_sta_get_ap_info(&ap)==ESP_OK && !atomic_load(&has_ip)){
            int expected=VL_LINK_NONE;
            atomic_compare_exchange_strong(&link_issue,&expected,VL_LINK_DHCP);
        }
        wipe(&ap,sizeof(ap));
    }
    unlock_radio();
    return up; /* never starts or reconnects a station */
}
/* Called only by the worker during its finite join/recovery window, never by
 * an observer (vl_wifi_ready), an event callback or a separate timer. */
bool vl_wifi_retry(void)
{
    lock_radio();
    bool attempted=false;
    vl_link_issue_t why=vl_wifi_diagnostic();
    if(system_claim && started && profile_loaded && !scan_claim &&
       atomic_load(&tracking) && !atomic_load(&has_ip) && !atomic_load(&connecting) &&
       (!tv_claim || esp_timer_get_time()>=tv_retry) &&
       (why==VL_LINK_NO_AP || why==VL_LINK_DROP || why==VL_LINK_BUSY || why==VL_LINK_DHCP)){
        /* LOST_IP need not mean disassociation: don't interrupt DHCP or
         * restart an AP link that TV is currently sharing. */
        wifi_ap_record_t ap;
        bool associated=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
        wipe(&ap,sizeof(ap));
        if(!associated && !atomic_load(&has_ip) && !atomic_load(&connecting)){
            attempted=true;
            atomic_store(&link_issue,VL_LINK_NONE);
            if(!connect_once())atomic_store(&link_issue,why);
        }
    }
    unlock_radio();
    return attempted;
}
bool vl_wifi_end(void)
{
    lock_radio();
    system_claim=false;
    bool ok=tv_claim || scan_claim || shut();
    unlock_radio();
    return ok;
}
bool mb_tv_lan_begin(const char *ssid,const char *password)
{
    size_t n,p;
    if(!dimensions(ssid,password,&n,&p))return false;
    lock_radio();
    bool ok=claim(ssid,n,password,p);
    if(ok)tv_claim=true;
    unlock_radio();
    return ok;
}
bool mb_tv_lan_ready(void)
{
    lock_radio();
    bool up=tv_claim && linked();
    /* Finite initial wait in the explicitly started TV worker, not a
     * background retry. An in-flight shared connection is never duplicated. */
    if(tv_claim && started && !up && esp_timer_get_time()>=tv_retry)(void)connect_once();
    unlock_radio();
    return up;
}
bool mb_tv_lan_up(void){return atomic_load(&tracking) && atomic_load(&has_ip);}
void mb_tv_lan_end(void)
{
    lock_radio();
    tv_claim=false;
    if(!system_claim && !scan_claim)(void)shut();
    unlock_radio();
}
