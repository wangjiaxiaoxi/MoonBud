/* Included by main.c. The worker owns the HTTP handle and inactive partition.
 * A signed offer is immutable between checking and the second button press. */
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "ota_public.h"
#ifndef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error Enable CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE before building MoonBud OTA
#endif
static portMUX_TYPE update_mux=portMUX_INITIALIZER_UNLOCKED;
static mb_update_t publication;
static uint8_t expected_digest[32];
static bool ota_trial,ota_available;
static bool ota_layout(void)
{
    const esp_partition_t *run=esp_ota_get_running_partition();
    const esp_partition_t *next=esp_ota_get_next_update_partition(NULL);
    const esp_partition_t *data=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,NULL);
    return data && data->address==0x7f0000 && data->size==0x2000 && run && next &&
           run->size==OTA_LIMIT && next->size==OTA_LIMIT &&
           ((run->address==0x10000 && next->address==0x800000) ||
            (run->address==0x800000 && next->address==0x10000));
}
static void ota_boot(void)
{
    ota_available=ota_layout();
    esp_ota_img_states_t state;
    ota_trial=ota_available && esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)==ESP_OK &&
              state==ESP_OTA_IMG_PENDING_VERIFY;
}
static void ota_confirm(bool ok)
{
    if(!ota_trial)return;
    if(!ok || esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK){
        esp_ota_mark_app_invalid_rollback_and_reboot();
        esp_restart();
    }
    ota_trial=false;
}
static bool ota_cancelled(void)
{
    taskENTER_CRITICAL(&update_mux);
    bool stop=publication.state==UP_CANCEL;
    taskEXIT_CRITICAL(&update_mux);
    return stop;
}
typedef struct { char next[2048];uint8_t buf[4096]; } download_t;
static esp_err_t ota_event(esp_http_client_event_t *event)
{
    download_t *d=event->user_data;
    if(event->event_id==HTTP_EVENT_ON_HEADER && event->header_key && event->header_value &&
       !strcasecmp(event->header_key,"Location") && mb_up_url(event->header_value) &&
       strlen(event->header_value)<sizeof d->next)
        strcpy(d->next,event->header_value);
    return ESP_OK;
}
static mb_update_state_t ota_check(const uint8_t *raw,size_t length,mb_update_t *offer)
{
    mb_update_state_t result=mb_up_parse(raw,length,offer);
    if(result==UP_INVALID)return result;
    mbedtls_pk_context pk;
    uint8_t hash[32];
    mbedtls_pk_init(&pk);
    bool valid=!mbedtls_sha256(raw,OTA_META,hash,0) &&
        !mbedtls_pk_parse_public_key(&pk,ota_pub,sizeof ota_pub) &&
        !mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,hash,sizeof hash,raw+OTA_META,length-OTA_META);
    mbedtls_pk_free(&pk);
    if(!valid)return UP_INVALID;
    if(result==UP_OFFER)memcpy(expected_digest,raw+19,32);
    return result;
}
#include "ota_stream.inc"
static mb_update_state_t ota_get(download_t *d,mb_update_t *offer)
{
    bool install=offer->state==UP_WRITE;
    if(install)snprintf(d->next,sizeof d->next,OTA_REPO "download/v%s/" OTA_ASSET ".bin",offer->target);
    else strcpy(d->next,OTA_REPO "latest/download/" OTA_ASSET ".mbu");
    int64_t until=esp_timer_get_time()+(install?600000000LL:45000000LL);
    for(int hop=0;hop<4 && !ota_cancelled();hop++){
        esp_http_client_config_t cfg={.url=d->next,.crt_bundle_attach=esp_crt_bundle_attach,
            .timeout_ms=12000,.disable_auto_redirect=true,.buffer_size=4096,.buffer_size_tx=3072,
            .user_agent="MoonBud/" MB_VERSION,.event_handler=ota_event,.user_data=d};
        esp_http_client_handle_t h=esp_http_client_init(&cfg);
        if(!h)return UP_NETWORK;
        d->next[0]=0;
        int64_t len=esp_http_client_open(h,0)==ESP_OK?esp_http_client_fetch_headers(h):-1;
        int status=esp_http_client_get_status_code(h);
        mb_update_state_t result=UP_NETWORK;
        if(status>=300 && status<400 && d->next[0]){
            esp_http_client_cleanup(h);continue;
        }
        if(status==404)result=UP_MISSING;
        else if(status==200 && len>=0 && !ota_cancelled()){
            if(install){
                result=len==offer->bytes?ota_stream(h,d,offer,until):UP_INVALID;
            }else if(len>=OTA_META+8 && len<=OTA_META+72){
                int got=esp_http_client_read_response(h,(char *)d->buf,(int)len);
                if(got==len && esp_http_client_is_complete_data_received(h))result=ota_check(d->buf,got,offer);
            }else result=UP_INVALID;
        }
        esp_http_client_cleanup(h);
        return result;
    }
    return UP_NETWORK;
}
static void ota_worker(void *unused)
{
    (void)unused;
    taskENTER_CRITICAL(&update_mux);
    mb_update_t offer=publication;
    taskEXIT_CRITICAL(&update_mux);
    download_t *d=heap_caps_calloc(1,sizeof *d,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    offer.state=d?ota_get(d,&offer):UP_NETWORK;
    free(d);
    taskENTER_CRITICAL(&update_mux);
    publication=publication.state==UP_CANCEL?(mb_update_t){.state=UP_IDLE}:offer;
    taskEXIT_CRITICAL(&update_mux);
    vTaskDelete(NULL);
}
static void ota_action(mb_action_t action)
{
    mb_update_t *u=&ui.update;
    if(action==ACT_UPDATE){
        *u=(mb_update_t){.state=ota_available?UP_IDLE:UP_LEGACY};return;
    }
    if(action==ACT_DESKTOP || action==ACT_BACK){
        if(mb_up_cancel(u->state)){
            taskENTER_CRITICAL(&update_mux);
            if(mb_up_cancel(publication.state))publication.state=UP_CANCEL;
            taskEXIT_CRITICAL(&update_mux);
        }else if(!mb_up_busy(u->state)) *u=(mb_update_t){0};
        return;
    }
    if(action!=ACT_UPDATE_RUN || mb_up_busy(u->state) || !ota_available)return;
    bool install=u->state==UP_OFFER;
    if(ota_trial || ui.mini.owner || vl_busy()){u->state=UP_BUSY;return;}
    if(ui.net.wifi!=VL_WIFI_UP){u->state=UP_OFFLINE;return;}
    if(install && ui.battery_valid && ui.battery<30){u->state=UP_LOW;return;}
    if(install){
        if(save_at)save_pref();
        mb_history_sync(&ui,esp_timer_get_time(),true);
        u->state=UP_WRITE;
    }else *u=(mb_update_t){.state=UP_CHECK};
    taskENTER_CRITICAL(&update_mux);
    publication=*u;
    taskEXIT_CRITICAL(&update_mux);
    if(xTaskCreate(ota_worker,"mb_update",12288,NULL,3,NULL)!=pdPASS)u->state=UP_BUSY;
}
static void ota_tick(int64_t now)
{
    static int64_t reboot;
    if(!mb_up_busy(ui.update.state))return;
    wake(now);
    taskENTER_CRITICAL(&update_mux);
    ui.update=publication;
    taskEXIT_CRITICAL(&update_mux);
    if(ui.update.state==UP_DONE){
        if(!reboot)reboot=now+1600000;
        if(now>=reboot)esp_restart();
    }
}
