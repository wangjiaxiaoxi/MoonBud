#include "xiaozhi.h"
#include "xz_config_diag.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xz_http_result.inc"

static xz_device_t dev;
static bool configured;

static void config_trace_ex(xz_config_stage_t stage,int rc,int tls,int cert,int status,int err,int transport)
{
    unsigned caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    ESP_LOGI("vl.bind","Config stage=%u rc=%d transport=%d tls=%d flags=%u http=%d errno=%d internal=%u largest=%u",
             (unsigned)stage,rc,transport,tls,(unsigned)cert,status,err,
             (unsigned)heap_caps_get_free_size(caps),
             (unsigned)heap_caps_get_largest_free_block(caps));
}

static void config_trace(xz_config_stage_t stage,int rc,int tls,int cert,int status,int err)
{
    config_trace_ex(stage,rc,tls,cert,status,err,0);
}

/* One random persistent UUID per board, not per connection.
   Do not reset other user NVS if it is full or unreadable. */
static bool identity(void)
{
    uint8_t mac[6];
    if (esp_read_mac(mac,ESP_MAC_WIFI_STA)!=ESP_OK || nvs_flash_init()!=ESP_OK) return false;
    snprintf(dev.address,sizeof(dev.address),"%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
    nvs_handle_t storage;
    if (nvs_open("moonbud",NVS_READWRITE,&storage)!=ESP_OK) return false;
    size_t size=sizeof(dev.client_id);
    esp_err_t err=nvs_get_str(storage,"xz_uuid",dev.client_id,&size);
    if (err==ESP_ERR_NVS_NOT_FOUND) {
        uint8_t id[16];
        esp_fill_random(id,sizeof(id));
        id[6]=(id[6]&15)|0x40;
        id[8]=(id[8]&63)|0x80;
        snprintf(dev.client_id,sizeof(dev.client_id),
                 "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                 id[0],id[1],id[2],id[3],id[4],id[5],id[6],id[7],
                 id[8],id[9],id[10],id[11],id[12],id[13],id[14],id[15]);
        err=nvs_set_str(storage,"xz_uuid",dev.client_id);
        if (err==ESP_OK) err=nvs_commit(storage);
    }
    nvs_close(storage);
    return err==ESP_OK && strlen(dev.client_id)==36 &&
           strspn(dev.client_id,"0123456789abcdef-")==36;
}

static void scrub(void *memory, size_t n)
{
    volatile unsigned char *p=memory;
    while (n--) *p++=0;
}

/* The hosted toggle only establishes local consent. No sockets, MAC
 * lookup or TF credentials until the explicit parent-facing Bind action. */
bool xz_setup(const vl_io_t *io,bool (*active)(void))
{
    if(!io || !active || !active())return false;
    xz_disable();
    memcpy(dev.cfg.ota,XZ_DEFAULT_OTA,sizeof(XZ_DEFAULT_OTA));
    dev.io=io;dev.active=active;
    configured=true;
    return true;
}
void xz_disable(void)
{
    configured=false;
    if(dev.io && dev.io->binding_code)dev.io->binding_code("");
    scrub(&dev,sizeof(dev));
}

bool xz_configured(void) { return configured; }
bool xz_bound(void) { return configured && dev.cfg.url[0]; }

typedef struct { size_t n; bool overflow; char data[XZ_MAX_JSON+1]; } http_body_t;
static esp_err_t http_event(esp_http_client_event_t *event)
{
    if (event->event_id!=HTTP_EVENT_ON_DATA) return ESP_OK;
    http_body_t *b=event->user_data;
    if (event->data_len < 0 || (size_t)event->data_len>XZ_MAX_JSON-b->n) {
        b->overflow=true; return ESP_FAIL;
    }
    if (event->data_len) memcpy(b->data+b->n,event->data,(size_t)event->data_len);
    b->n+=(size_t)event->data_len;
    return ESP_OK;
}

static int post(bool activate, http_body_t *response)
{
    char endpoint[280],body[640];
    memset(response,0,sizeof(*response));
    size_t n=strlen(dev.cfg.ota);
    if (!n || strcmp(dev.cfg.ota,XZ_DEFAULT_OTA)) return -1;
    snprintf(endpoint,sizeof(endpoint),"%s%s%s",dev.cfg.ota,
        activate && dev.cfg.ota[n-1]!='/'?"/":"",activate?"activate":"");
    if (activate) strcpy(body,"{}");
    else snprintf(body,sizeof(body),
        "{\"version\":2,\"chip_model\":\"esp32s3\",\"flash_size\":16777216,"
        "\"mac_address\":\"%s\",\"uuid\":\"%s\",\"application\":{\"name\":\"moonbud\",\"version\":\"1.0.0\"},"
        "\"board\":{\"type\":\"" XZ_BOARD "\",\"name\":\"" XZ_BOARD "\",\"manufacturer\":\"waveshare\"},"
        "\"display\":{\"monochrome\":false,\"width\":480,\"height\":480},"
        "\"protocol\":{\"features\":{\"mcp\":true,\"mcp_20260728\":false,\"aec\":false}}}",
        dev.address,dev.client_id);
    esp_http_client_config_t config={
        .url=endpoint, .method=HTTP_METHOD_POST, .timeout_ms=7000,
        .crt_bundle_attach=esp_crt_bundle_attach, .disable_auto_redirect=true,
        .event_handler=http_event,.user_data=response,.user_agent=XZ_BOARD "/1.0.0"
    };
    esp_http_client_handle_t h=esp_http_client_init(&config);
    if (!h){config_trace(XZ_CFG_HTTP_INIT,-1,0,0,0,0);return -1;}
    bool ok=esp_http_client_set_header(h,"Content-Type","application/json")==ESP_OK &&
        esp_http_client_set_header(h,"Device-Id",dev.address)==ESP_OK &&
        esp_http_client_set_header(h,"Client-Id",dev.client_id)==ESP_OK &&
        esp_http_client_set_header(h,"Activation-Version","1")==ESP_OK &&
        esp_http_client_set_header(h,"Accept-Language","zh-CN")==ESP_OK &&
        esp_http_client_set_post_field(h,body,(int)strlen(body))==ESP_OK && dev.active();
    int status=-1;
    if(ok){
        config_trace(XZ_CFG_HTTP_CALL,0,0,0,0,0);
        esp_err_t rc=esp_http_client_perform(h);
        xz_http_result_t result=xz_http_result(h,rc);
        if(!response->overflow)status=result.status;
        config_trace_ex(XZ_CFG_HTTP_RESULT,response->overflow?ESP_ERR_INVALID_SIZE:rc,
                        result.tls,result.flags,result.status,result.socket_errno,result.transport);
    }else config_trace(XZ_CFG_HTTP_INIT,-2,0,0,0,0);
    esp_http_client_cleanup(h);
    scrub(body,sizeof(body));
    return status;
}

#include "xz_session.inc"

bool xz_turn_live(int16_t *pcm,size_t capacity)
{
    bool ok=xz_stream_live(&dev,pcm,capacity);
    if(!ok && dev.active && dev.active() && dev.issue==VL_CHAT_AUTH)clear_endpoint();
    report_issue(dev.issue);
    return ok;
}
