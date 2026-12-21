#include <assert.h>
#include <stdio.h>
#include "vl_network.h"
typedef struct {char ssid[VL_WIFI_SSID_BYTES+1],password[VL_WIFI_PASS_BYTES+1];} vl_queued_join_t;
#include "../vl_saved_wifi.h"
static vl_queued_join_t blob;
static size_t len;
static int failure;
static uint8_t verified;
int nvs_open(const char *ns,int mode,int *h){
    assert(!strcmp(ns,"moonbud") && (mode==NVS_READONLY || mode==NVS_READWRITE));
    *h=1;return ESP_OK;
}
void nvs_close(int h){assert(h==1);}
int nvs_commit(int h){assert(h==1);return failure;}
int nvs_set_blob(int h,const char *k,const void *v,size_t n){
    if(!strcmp(k,"xz_verified_v1")){assert(n==1);verified=*(const uint8_t*)v;return ESP_OK;}
    assert(h==1 && !strcmp(k,"wifi_v1") && (n==sizeof blob || n==1));
    memcpy(&blob,v,n);len=n;return ESP_OK;
}
int nvs_get_blob(int h,const char *k,void *v,size_t *n){
    if(!strcmp(k,"xz_verified_v1")){assert(*n==1);*(uint8_t*)v=verified;return ESP_OK;}
    assert(h==1 && !strcmp(k,"wifi_v1") && *n>=len);
    memcpy(v,&blob,len);*n=len;return len?ESP_OK:ESP_ERR_NVS_NOT_FOUND;
}
int nvs_erase_key(int h,const char *k){
    if(!strcmp(k,"xz_verified_v1")){verified=0;return ESP_OK;}
    assert(h==1 && !strcmp(k,"wifi_v1"));
    if(!len)return ESP_ERR_NVS_NOT_FOUND;
    len=0;return ESP_OK;
}
int main(void){
    vl_queued_join_t p={"fixture","test1234"},q={0};
    assert(!vl_restore_wifi(&q));
    assert(vl_store_wifi(&p) && vl_restore_wifi(&q)==VL_SAVED_MANUAL && !memcmp(&p,&q,sizeof p));
    assert(!vl_verified_before() && vl_remember_verified(true) && vl_verified_before());
    assert(vl_restore_wifi(&q)==VL_SAVED_MANUAL);
    assert(vl_remember_verified(false) && !vl_verified_before());
    verified=9;assert(!vl_verified_before());
    failure=1;assert(!vl_remember_verified(true));failure=0;
    len--;assert(!vl_restore_wifi(&q));
    len++;memset(blob.password,'x',sizeof blob.password);assert(!vl_restore_wifi(&q));
    failure=9;assert(!vl_store_wifi(&p));failure=0;
    assert(vl_store_tf() && len==1 && vl_restore_wifi(&q)==VL_SAVED_TF);
    assert(vl_store_wifi(&p) && vl_restore_wifi(&q)==VL_SAVED_MANUAL);
    assert(vl_store_tf() && vl_store_wifi(NULL) && vl_store_wifi(NULL) && !vl_restore_wifi(&q));
    puts("PASS saved Wi-Fi restore, malformed blob, failed commit, repeat forget");
}
