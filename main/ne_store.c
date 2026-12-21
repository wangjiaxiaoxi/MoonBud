#include "ne_store.h"
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "nvs.h"
#include "esp_random.h"
#include "sdkconfig.h"
#endif
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#define KEY_PATH CONFIG_BSP_SD_MOUNT_POINT "/MBNE.KEY"
#include "mbedtls/gcm.h"
#include "mbedtls/platform_util.h"

#define NS "mb_netease"
#define RECORD "login_v1"
// Stable across app updates. Change only with an explicit record migration.
static const uint8_t context[]="MoonBud/NetEase/session/v1";
typedef struct {
    uint8_t iv[12],tag[16],data[sizeof(ne_session_t)];
} record_t;

// TF is mounted by the BSP at boot. Never format, remount or replace a file.
static const uint8_t key_magic[8]={'M','B','N','E','K','E','Y',1};
static bool card_key(uint8_t key[32],bool create)
{
    int fd=open(KEY_PATH,O_RDONLY);
    if(fd<0 && create && errno==ENOENT){
        fd=open(KEY_PATH,O_WRONLY|O_CREAT|O_EXCL,0600);
        if(fd<0)return false;
        esp_fill_random(key,32);
        bool ok=write(fd,key_magic,8)==8 && write(fd,key,32)==32 && fsync(fd)==0;
        if(close(fd)!=0 || !ok)return false;
        fd=open(KEY_PATH,O_RDONLY);
    }
    if(fd<0)return false;
    uint8_t magic[8],extra;
    bool ok=read(fd,magic,8)==8 && !memcmp(magic,key_magic,8) &&
        read(fd,key,32)==32 && read(fd,&extra,1)==0;
    close(fd);
    return ok;
}

static bool crypt_session(record_t *r,const ne_session_t *src,ne_session_t *dst)
{
    uint8_t key[32]={0};
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    bool ok=card_key(key,src!=NULL) && mbedtls_gcm_setkey(&g,MBEDTLS_CIPHER_ID_AES,key,256)==0;
    mbedtls_platform_zeroize(key,sizeof key);
    if(ok && src){
        // Called after a confirmed online QR login, with Wi-Fi entropy available.
        esp_fill_random(r->iv,sizeof r->iv);
        ok=mbedtls_gcm_crypt_and_tag(&g,MBEDTLS_GCM_ENCRYPT,sizeof r->data,r->iv,sizeof r->iv,
            context,sizeof context-1,(const uint8_t *)src,r->data,sizeof r->tag,r->tag)==0;
    }else if(ok){
        ok=mbedtls_gcm_auth_decrypt(&g,sizeof r->data,r->iv,sizeof r->iv,context,sizeof context-1,
            r->tag,sizeof r->tag,r->data,(uint8_t *)dst)==0;
    }
    mbedtls_gcm_free(&g);
    return ok;
}

static bool valid(const ne_session_t *s)
{
    return s->user[0] && s->device[0] && !s->user[sizeof s->user-1] &&
        !s->device[sizeof s->device-1] && !s->csrf[sizeof s->csrf-1] &&
        !s->visitor[sizeof s->visitor-1];
}

bool ne_store_read(ne_session_t *auth)
{
    mbedtls_platform_zeroize(auth,sizeof *auth);
    nvs_handle_t h;
    if(nvs_open(NS,NVS_READONLY,&h)!=ESP_OK)return false;
    record_t *r=malloc(sizeof *r);
    size_t n=sizeof *r;
    bool ok=r && nvs_get_blob(h,RECORD,r,&n)==ESP_OK && n==sizeof *r;
    nvs_close(h);
    ok=ok && crypt_session(r,NULL,auth) && valid(auth);
    if(!ok)mbedtls_platform_zeroize(auth,sizeof *auth);
    free(r);
    return ok;
}

bool ne_store_save(const ne_session_t *auth)
{
    if(!valid(auth))return false;
    // Missing or mismatched TF key: a temporary login must not replace the
    // encrypted account that still belongs to the original card.
    nvs_handle_t check;
    esp_err_t status=nvs_open(NS,NVS_READONLY,&check);
    if(status==ESP_OK){
        size_t size=0;
        status=nvs_get_blob(check,RECORD,NULL,&size);
        nvs_close(check);
        if(status==ESP_OK){
            ne_session_t *old=malloc(sizeof *old);
            if(!old)return false;
            bool matched=ne_store_read(old);
            mbedtls_platform_zeroize(old,sizeof *old);
            free(old);
            if(!matched)return false;
        }else if(status!=ESP_ERR_NVS_NOT_FOUND)return false;
    }else if(status!=ESP_ERR_NVS_NOT_FOUND)return false;
    record_t *r=malloc(sizeof *r);
    nvs_handle_t h;
    bool ok=r && crypt_session(r,auth,NULL) && nvs_open(NS,NVS_READWRITE,&h)==ESP_OK;
    if(ok){
        ok=nvs_set_blob(h,RECORD,r,sizeof *r)==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
    }
    free(r);
    return ok;
}

bool ne_store_remove(void)
{
    nvs_handle_t h;
    esp_err_t status=nvs_open(NS,NVS_READWRITE,&h);
    if(status!=ESP_OK)return false;
    status=nvs_erase_key(h,RECORD);
    bool ok=status==ESP_ERR_NVS_NOT_FOUND || (status==ESP_OK && nvs_commit(h)==ESP_OK);
    nvs_close(h);
    return ok;
}
