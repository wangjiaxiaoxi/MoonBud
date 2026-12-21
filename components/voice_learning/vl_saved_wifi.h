#pragma once
#include "nvs.h"
#include <string.h>

// A successful parent-initiated verification is the only writer of this marker.
// Never persist an endpoint, activation code, recording or bearer token.
static inline bool vl_verified_before(void)
{
    nvs_handle_t h;
    if(nvs_open("moonbud",NVS_READONLY,&h)!=ESP_OK)return false;
    uint8_t flag=0;
    size_t n=sizeof flag;
    esp_err_t rc=nvs_get_blob(h,"xz_verified_v1",&flag,&n);
    nvs_close(h);
    return rc==ESP_OK && n==1 && flag==1;
}
static inline bool vl_remember_verified(bool enabled)
{
    nvs_handle_t h;
    if(nvs_open("moonbud",NVS_READWRITE,&h)!=ESP_OK)return false;
    const uint8_t flag=1;
    esp_err_t rc=enabled?nvs_set_blob(h,"xz_verified_v1",&flag,1):nvs_erase_key(h,"xz_verified_v1");
    if(!enabled && rc==ESP_ERR_NVS_NOT_FOUND)rc=ESP_OK;
    if(rc==ESP_OK)rc=nvs_commit(h);
    nvs_close(h);
    return rc==ESP_OK;
}

// Worker-only. One atomic blob, never merge a new SSID with an old secret.
enum { VL_SAVED_NONE, VL_SAVED_MANUAL, VL_SAVED_TF };
static int vl_restore_wifi(vl_queued_join_t *profile)
{
    nvs_handle_t h;
    size_t n=sizeof(*profile);
    if(nvs_open("moonbud",NVS_READONLY,&h)!=ESP_OK)return false;
    esp_err_t rc=nvs_get_blob(h,"wifi_v1",profile,&n);
    nvs_close(h);
    if(rc==ESP_OK && n==1 && profile->ssid[0]=='T')return VL_SAVED_TF;
    return rc==ESP_OK && n==sizeof(*profile) && profile->ssid[0] &&
        !profile->ssid[sizeof(profile->ssid)-1] &&
        !profile->password[sizeof(profile->password)-1] && vl_password_valid(profile->password);
}

static bool vl_write_wifi(const void *profile,size_t size)
{
    nvs_handle_t h;
    if(nvs_open("moonbud",NVS_READWRITE,&h)!=ESP_OK)return false;
    esp_err_t rc=profile?nvs_set_blob(h,"wifi_v1",profile,size):nvs_erase_key(h,"wifi_v1");
    if(!profile && rc==ESP_ERR_NVS_NOT_FOUND)rc=ESP_OK;
    if(rc==ESP_OK)rc=nvs_commit(h);
    nvs_close(h);
    return rc==ESP_OK;
}
static bool vl_store_wifi(const vl_queued_join_t *profile){return vl_write_wifi(profile,sizeof(*profile));}
static bool vl_store_tf(void){return vl_write_wifi("T",1);}
