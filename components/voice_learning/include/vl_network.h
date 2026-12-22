#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { VL_CHAT_OK,VL_CHAT_CONFIG,VL_CHAT_CONNECT,VL_CHAT_HELLO,VL_CHAT_AUTH,
               VL_CHAT_SEND,VL_CHAT_REPLY,VL_CHAT_PLAY,VL_CHAT_MIC,VL_CHAT_ACTIVATE,VL_CHAT_PARTIAL,VL_CHAT_UNCLEAR } vl_chat_issue_t;

typedef enum { VL_WIFI_OFF,VL_WIFI_NO_CONFIG,VL_WIFI_BAD_CONFIG,VL_WIFI_STARTING,
               VL_WIFI_UP,VL_WIFI_FAILED,VL_WIFI_NO_CARD,VL_WIFI_READ_ERROR,VL_WIFI_STOP_FAILED } vl_wifi_state_t;
typedef enum { VL_HOST_OFF,VL_HOST_ENABLE_FAILED,VL_HOST_NEEDS_BIND,VL_HOST_BINDING,
               VL_HOST_ENDPOINT,VL_HOST_BIND_FAILED } vl_host_state_t;
typedef enum { VL_NET_NONE,VL_NET_CONNECT,VL_NET_DISCONNECT,VL_NET_FORGET,
               VL_NET_HOST_ENABLE,VL_NET_HOST_DISABLE,VL_NET_BIND,VL_NET_JOIN } vl_net_event_t;
typedef struct {
    uint8_t wifi,host;
    bool pending,saved,save_error,saved_tf,host_saved;
} vl_net_info_t;

/* Safety contract: only a foreground settings scope may submit these. No
 * credentials, IDs, pairing code, routing or user content in the snapshot. */
typedef enum { VL_LINK_NONE,VL_LINK_NO_AP,VL_LINK_AUTH,VL_LINK_SECURITY,
               VL_LINK_BUSY,VL_LINK_DHCP,VL_LINK_DROP,VL_LINK_DRIVER } vl_link_issue_t;
vl_link_issue_t vl_wifi_diagnostic(void);
void vl_net_cancel_bind(void);
bool vl_net_request(vl_net_event_t action);
vl_net_info_t vl_net_snapshot(void);

/* Only the selected, successfully connected profile may be stored locally. */
enum { VL_SCAN_LIMIT=40, VL_WIFI_SSID_BYTES=32, VL_WIFI_PASS_BYTES=63 };
typedef enum { VL_SCAN_OFF,VL_SCAN_WAIT,VL_SCAN_READY,VL_SCAN_BUSY,VL_SCAN_FAIL,VL_SCAN_TIMEOUT } vl_scan_status_t;
typedef struct {
    char ssid[VL_WIFI_SSID_BYTES+1];
    int8_t rssi;
    uint8_t channel;
} vl_scan_ap_t;
typedef struct {
    uint32_t generation;
    uint8_t status,count;
    vl_scan_ap_t ap[VL_SCAN_LIMIT];
} vl_scan_info_t;
bool vl_net_scan_start(void);
void vl_net_scan_clear(void);
vl_scan_info_t vl_net_scan_snapshot(void);
void vl_net_scan_sync(vl_scan_info_t *view);
/* Password copied once into a private scrubbed queue, never into a public
 * snapshot. The AP must still be from this exact completed scan. */
bool vl_net_join_named(uint32_t scan_generation,const char *ssid,const char *password);
bool vl_net_join(uint32_t scan_generation,unsigned pick,const char *password);
/* Leaving the wizard aborts a pending join. */
bool vl_net_join_leave(bool keep);
static inline bool vl_password_valid(const char *p)
{
    if(!p)return false;
    unsigned n=0;
    while(n<=VL_WIFI_PASS_BYTES && p[n]){
        unsigned char c=(unsigned char)p[n++];
        if(c<32 || c>126)return false;
    }
    return n>=8 && n<=VL_WIFI_PASS_BYTES;
}
