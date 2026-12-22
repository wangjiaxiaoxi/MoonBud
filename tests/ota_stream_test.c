/* Fault injection around the actual download loop. No board, sockets or flash.
 * Digest and IDF APIs are doubles. Real metadata signatures are tested by ota.py. */
#include <assert.h>
#include "ota_model.h"
typedef struct {unsigned size;} esp_partition_t;
typedef unsigned esp_ota_handle_t,mbedtls_sha256_context;
typedef struct { uint8_t buf[4096]; } download_t;
typedef void *esp_http_client_handle_t;
#define ESP_OK 0
#define OTA_WITH_SEQUENTIAL_WRITES 0
#define taskENTER_CRITICAL(p) ((void)0)
#define taskEXIT_CRITICAL(p) ((void)0)
enum { GOOD,DROP,CANCEL,BAD_IMAGE,BAD_HASH,WRITE_FAIL,END_FAIL,BOOT_FAIL,LEGACY,TIMEOUT };
static unsigned test,pos,written,aborted,selected,started;
static uint8_t image[65536],expected_digest[32];
static mb_update_t publication;
static const esp_partition_t slot={OTA_LIMIT};
static const esp_partition_t *esp_ota_get_next_update_partition(void *p){(void)p;return &slot;}
static bool ota_layout(void){return test!=LEGACY;}
static bool ota_cancelled(void){return test==CANCEL && pos>=400;}
static int64_t esp_timer_get_time(void){return test==TIMEOUT?10:0;}
static int esp_http_client_read(void *h,char *out,int len)
{
    (void)h;
    if(test==DROP && pos>5000)return -1;
    if(len>47)len=47;
    assert(pos+len<=sizeof image);memcpy(out,image+pos,len);pos+=len;return len;
}
static bool esp_http_client_is_complete_data_received(void *h){(void)h;return pos==sizeof image;}
static int esp_ota_begin(const esp_partition_t *p,unsigned size,unsigned *handle)
{
    assert(p==&slot && !size && !started);started++;*handle=1;return 0;
}
static int esp_ota_write(unsigned handle,const void *buf,unsigned n)
{
    assert(handle==1 && written+n<=sizeof image && !memcmp(image+written,buf,n));
    written+=n;return test==WRITE_FAIL;
}
static void esp_ota_abort(unsigned h){assert(h==1);aborted++;}
static int esp_ota_end(unsigned h){assert(h==1 && written==sizeof image);return test==END_FAIL;}
static int esp_ota_set_boot_partition(const esp_partition_t *p)
{
    assert(p==&slot && publication.state==UP_COMMIT);selected++;return test==BOOT_FAIL;
}
static void mbedtls_sha256_init(unsigned *c){*c=0;}
static int mbedtls_sha256_starts(unsigned *c,int flag){(void)c;return flag;}
static int mbedtls_sha256_update(unsigned *c,const void *p,unsigned n){(void)p;*c+=n;return 0;}
static int mbedtls_sha256_finish(unsigned *c,uint8_t *out)
{
    assert(*c==sizeof image);memset(out,test==BAD_HASH,32);return 0;
}
static void mbedtls_sha256_free(unsigned *c){(void)c;}
#include "ota_stream.inc"
int main(void)
{
    download_t d;
    mb_update_t u={.target="0.1.62",.bytes=sizeof image};
    image[12]=9;memcpy(image+32,"\x32\x54\xcd\xab",4);
    strcpy((char*)image+48,u.target);strcpy((char*)image+80,"moonbud");
    for(test=GOOD;test<=TIMEOUT;test++){
        pos=written=aborted=selected=started=0;
        image[0]=test==BAD_IMAGE?0:0xe9;
        publication=(mb_update_t){.state=UP_WRITE};
        mb_update_state_t result=ota_stream(NULL,&d,&u,10);
        assert((result==UP_DONE)==(test==GOOD));
        assert(selected==(test==GOOD || test==BOOT_FAIL));
        assert(aborted==(test==DROP || test==CANCEL || test==BAD_HASH || test==WRITE_FAIL));
        if(test==LEGACY || test==TIMEOUT || test==BAD_IMAGE)assert(!started);
        if(test==GOOD)assert(publication.percent==100);
    }
    puts("PASS OTA short reads, cancel, disconnect, wrong image, digest, flash, boot, layout and deadline");
}
