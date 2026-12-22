#include "vl_wifi_scan.h"
#include "vl_wifi_scan_internal.h"
#include <stdatomic.h>
#include <string.h>
#include "esp_event.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* The scan gate serializes the worker API. IDF event callbacks only publish
 * completion and fence tokens; they do not take locks, scan, connect or draw. */
ESP_EVENT_DEFINE_BASE(VL_SCAN_FENCE_EVENT);
enum { FENCE=0, SCAN_NONE=0, SCAN_PASS=1, SCAN_FAIL=2 };
static atomic_flag scan_gate=ATOMIC_FLAG_INIT;
static atomic_bool accept_done;
static atomic_int done;
static atomic_uint fence_seen;
static bool events,active,fence_needed,fence_sent,stop_retry;
static uint32_t fence_seq;
static int64_t deadline;
static void lock_scan(void)
{
    while(atomic_flag_test_and_set_explicit(&scan_gate,memory_order_acquire))
        vTaskDelay(pdMS_TO_TICKS(10));
}
static void unlock_scan(void)
{
    atomic_flag_clear_explicit(&scan_gate,memory_order_release);
}
static void erase(void *p,size_t n)
{
    volatile unsigned char *s=p;
    while(n--)*s++=0;
}
static void signal(void *arg,esp_event_base_t base,int32_t id,void *data)
{
    (void)arg;
    if(base==VL_SCAN_FENCE_EVENT && id==FENCE && data){
        atomic_store(&fence_seen,*(const uint32_t *)data);
    }else if(base==WIFI_EVENT && id==WIFI_EVENT_SCAN_DONE && atomic_load(&accept_done)){
        const wifi_event_sta_scan_done_t *s=data;
        int expect=SCAN_NONE;
        (void)atomic_compare_exchange_strong(&done,&expect,s && s->status==0?SCAN_PASS:SCAN_FAIL);
    }
}
static bool install(void)
{
    if(events)return true;
    if(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_SCAN_DONE,signal,NULL)!=ESP_OK)return false;
    if(esp_event_handler_register(VL_SCAN_FENCE_EVENT,FENCE,signal,NULL)!=ESP_OK){
        (void)esp_event_handler_unregister(WIFI_EVENT,WIFI_EVENT_SCAN_DONE,signal);
        return false;
    }
    events=true;
    return true;
}
/* Nonblocking FIFO marker on the same default event loop as SCAN_DONE.
 * Only post it after the old scan-only driver is stopped/deinitialized.
 * A cancelled scan can still emit SCAN_DONE; disable the latch until this
 * marker has passed it. Never guess when the driver event was drained. */
static bool queue_fence(void)
{
    if(fence_sent)return true;
    if(++fence_seq==0)++fence_seq;
    if(esp_event_post(VL_SCAN_FENCE_EVENT,FENCE,&fence_seq,sizeof(fence_seq),0)!=ESP_OK)return false;
    fence_sent=true;return true;
}
static vl_scan_radio_status_t barrier(void)
{
    if(!fence_needed)return VL_SCAN_RADIO_DONE;
    if(stop_retry){
        if(!vl_wifi_scan_lease_close())return VL_SCAN_RADIO_ERROR;
        stop_retry=false;
    }
    if(!queue_fence())return VL_SCAN_RADIO_ERROR;
    if(atomic_load(&fence_seen)!=fence_seq)return VL_SCAN_RADIO_BUSY;
    fence_needed=fence_sent=false;
    return VL_SCAN_RADIO_DONE;
}
static bool finish(bool stop_scan,bool consumed)
{
    atomic_store(&accept_done,false);
    if(stop_scan)(void)esp_wifi_scan_stop();
    if(!consumed)(void)esp_wifi_clear_ap_list();
    active=false;
    stop_retry=!vl_wifi_scan_lease_close();
    if(events){
        fence_needed=true;
        fence_sent=false;
        if(!stop_retry)(void)queue_fence();
    }
    return !stop_retry;
}
vl_scan_radio_status_t vl_wifi_scan_begin(void)
{
    lock_scan();
    vl_scan_radio_status_t ret=VL_SCAN_RADIO_BUSY;
    if(active)goto end;
    ret=barrier();
    if(ret!=VL_SCAN_RADIO_DONE)goto end;
    int lease=vl_wifi_scan_lease_open();
    if(lease<=0){ret=lease?VL_SCAN_RADIO_ERROR:VL_SCAN_RADIO_BUSY;goto end;}
    if(!install()){(void)finish(false,true);ret=VL_SCAN_RADIO_ERROR;goto end;}
    /* ESP32-S3 STA has 2.4 GHz only. No directed probe, hidden SSID scan,
     * channel overrides, association, or credential applied during scan. */
    wifi_scan_config_t config={
        .channel=0,.show_hidden=false,.scan_type=WIFI_SCAN_TYPE_ACTIVE,
        .scan_time={.active={.min=120,.max=300},.passive=300}
    };
    deadline=esp_timer_get_time()+10000000LL;
    atomic_store(&done,SCAN_NONE);
    atomic_store(&accept_done,true);
    active=true;
    if(esp_wifi_scan_start(&config,false)!=ESP_OK){
        (void)finish(true,false);ret=VL_SCAN_RADIO_ERROR;
    }else ret=VL_SCAN_RADIO_PENDING;
end:
    unlock_scan();return ret;
}
#include "vl_wifi_select.inc"
vl_scan_radio_status_t vl_wifi_scan_take(vl_scan_radio_result_t *out,unsigned cap,unsigned *count)
{
    if(count)*count=0;
    if(!out || !count || !cap || cap>VL_SCAN_RADIO_MAX){vl_wifi_scan_cancel();return VL_SCAN_RADIO_ERROR;}
    erase(out,cap*sizeof(*out));
    lock_scan();
    vl_scan_radio_status_t ret=VL_SCAN_RADIO_ERROR;
    if(!active)goto end;
    int result=atomic_load(&done);
    if(result==SCAN_NONE && esp_timer_get_time()<deadline){
        ret=VL_SCAN_RADIO_PENDING;goto end;
    }
    if(result!=SCAN_PASS){(void)finish(result==SCAN_NONE,false);goto end;}
    uint16_t n=0;
    if(esp_wifi_scan_get_ap_num(&n)!=ESP_OK){(void)finish(false,false);goto end;}
    if(n==0){
        if(finish(false,false))ret=VL_SCAN_RADIO_DONE;
        goto end;
    }
    unsigned selected=0;
    bool obtained=true;
    for(unsigned i=0;i<n;i++){
        wifi_ap_record_t item={0};
        obtained=esp_wifi_scan_get_ap_record(&item)==ESP_OK;
        if(obtained)consider(&item,out,cap,&selected);
        erase(&item,sizeof(item));
        if(!obtained)break;
    }
    if(finish(false,obtained) && obtained){*count=selected;ret=VL_SCAN_RADIO_DONE;}
    else erase(out,cap*sizeof(*out));
end:
    unlock_scan();return ret;
}
void vl_wifi_scan_cancel(void)
{
    lock_scan();
    if(active)(void)finish(atomic_load(&done)==SCAN_NONE,false);
    else if(fence_needed)(void)barrier();
    unlock_scan();
}
