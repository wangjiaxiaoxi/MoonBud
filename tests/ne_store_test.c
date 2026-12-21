// Production AES-GCM + test-only in-memory NVS/TF. Never reads a real card.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdint.h>
#define CONFIG_BSP_SD_MOUNT_POINT "mock"
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND 1
#define NVS_READONLY 0
#define NVS_READWRITE 1
typedef int esp_err_t,nvs_handle_t;
static uint8_t disk[4096],tf[64];
static size_t len,used,pos;
static int missing,failed;
static int nvs_open(const char *ns,int mode,int *h){assert(!strcmp(ns,"mb_netease"));*h=1;return 0;}
static int nvs_get_blob(int h,const char *k,void *out,size_t *n){
    if(!len)return 1;
    if(out){assert(*n>=len);memcpy(out,disk,len);}
    *n=len;return 0;
}
static int nvs_set_blob(int h,const char *k,const void *in,size_t n){
    if(failed)return 2;
    assert(n<sizeof disk);len=n;memcpy(disk,in,n);return 0;
}
static int nvs_commit(int h){return 0;}
static int nvs_erase_key(int h,const char *k){len=0;return 0;}
static void nvs_close(int h){}
static int fake_open(const char *path,int flags,...){
    assert(!strcmp(path,"mock/MBNE.KEY"));
    if(missing || (!used && !(flags&O_CREAT))){errno=ENOENT;return -1;}
    if(flags&O_CREAT)assert(!used && (flags&O_EXCL));
    pos=0;return 3;
}
static int fake_write(int fd,const void *p,size_t n){
    assert(used+n<=sizeof tf);memcpy(tf+used,p,n);used+=n;return n;
}
static int fake_read(int fd,void *p,size_t n){
    if(n>used-pos)n=used-pos;
    memcpy(p,tf+pos,n);pos+=n;return n;
}
static void esp_fill_random(void *p,size_t n){
    static unsigned counter;
    for(size_t i=0;i<n;i++)((uint8_t *)p)[i]=++counter;
}
#define open fake_open
#define read fake_read
#define write fake_write
#define fsync(fd) 0
#define close(fd) 0
#include "../main/ne_store.c"
int main(void){
    ne_session_t in={.user="synthetic_session_only",.device="mock_device",.csrf="abc"},out,blank={0};
    missing=1;assert(!ne_store_save(&in) && !used && !len);
    missing=0;assert(ne_store_save(&in) && len && used==40);
    for(size_t i=0;i+strlen(in.user)<=len;i++)assert(memcmp(disk+i,in.user,strlen(in.user)));
    assert(ne_store_read(&out) && !memcmp(&in,&out,sizeof in));
    uint8_t iv[12];memcpy(iv,disk,sizeof iv);
    assert(ne_store_save(&in) && memcmp(iv,disk,sizeof iv));
    missing=1;assert(!ne_store_read(&out) && !memcmp(&out,&blank,sizeof out) && !ne_store_save(&in));
    missing=0;tf[17]^=1;assert(!ne_store_read(&out) && !ne_store_save(&in));tf[17]^=1;
    disk[14]^=1;assert(!ne_store_read(&out) && !memcmp(&out,&blank,sizeof out));disk[14]^=1;
    failed=1;assert(!ne_store_save(&in) && ne_store_read(&out));
    assert(ne_store_remove() && !ne_store_read(&out));
    puts("PASS AES-GCM TF key, restart, new IV, no card, wrong card, damaged tag, NVS failure and logout");
}
