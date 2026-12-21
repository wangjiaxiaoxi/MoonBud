#include "xm_library.h"
#ifdef ESP_PLATFORM
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>

extern const char phone[] asm("_binary_xm_phone_html_start");
bool xm_read(unsigned slot,xm_album_t *a)
{
    if(slot>=XM_SLOTS)return false;
    char key[]="album0";key[5]+=(char)slot;
    nvs_handle_t h;
    if(nvs_open("mb_xm",NVS_READONLY,&h)!=ESP_OK)return false;
    size_t len=sizeof *a;
    esp_err_t err=nvs_get_blob(h,key,a,&len);
    nvs_close(h);
    return err==ESP_OK && len==sizeof *a && memchr(a->id,0,sizeof a->id) &&
        xm_id(a->id) && a->name[0] && memchr(a->name,0,sizeof a->name);
}
bool xm_write(unsigned slot,const xm_album_t *a)
{
    if(slot>=XM_SLOTS)return false;
    char key[]="album0";key[5]+=(char)slot;
    nvs_handle_t h;
    if(nvs_open("mb_xm",NVS_READWRITE,&h)!=ESP_OK)return false;
    bool ok=(a?nvs_set_blob(h,key,a,sizeof *a):nvs_erase_key(h,key))==ESP_OK &&
        nvs_commit(h)==ESP_OK;
    nvs_close(h);return ok;
}
/* One ephemeral listener, bound only to the STA address. The UI owns NVS.
 * A cancelled session cannot be reused while its worker is unwinding. */
#endif
enum { OFF, WAITING, RECEIVED, FAILED };
static atomic_int state;
#ifdef ESP_PLATFORM
static atomic_bool busy;
static int listener;
#endif
static int64_t expiry;
static char route[40];
static xm_album_t inbox;
static bool send_all(int fd,const char *s)
{
    size_t n=strlen(s);
    while(n){
        int sent=send(fd,s,n,0);
        if(sent<=0)return false;
        n-=sent;s+=sent;
    }
    return true;
}
static void serve(int fd)
{
    struct timeval tv={.tv_sec=1};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof tv);
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof tv);
    char buf[2304];size_t used=0;
    int64_t limit=esp_timer_get_time()+4000000;
    while(used<sizeof buf-1 && atomic_load(&state)==WAITING &&
          esp_timer_get_time()<limit && esp_timer_get_time()<expiry){
        int n=recv(fd,buf+used,sizeof buf-1-used,0);
        if(n<=0 || memchr(buf+used,0,n))return;
        used+=n;buf[used]=0;
        char *body=strstr(buf,"\r\n\r\n");
        if(!body)continue;
        bool post=!strncmp(buf,"POST ",5);
        if(!post && strncmp(buf,"GET ",4))return;
        char *path=buf+(post?5:4);
        if(strncmp(path,route,strlen(route)) || strncmp(path+strlen(route)," HTTP/1.",8))return;
        if(!post){
            if(send_all(fd,"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Frame-Options: DENY\r\nConnection: close\r\n\r\n"))
                send_all(fd,phone);
            return;
        }
        long len=0;
        for(char *p=strstr(buf,"\r\n");p && p<body;p=strstr(p+2,"\r\n")){
            if(!strncasecmp(p+2,"Transfer-Encoding:",18))return;
            if(strncasecmp(p+2,"Content-Length:",15))continue;
            char *end;
            if(len)return;
            len=strtol(p+17,&end,10);
            if(*end!='\r' || len<3 || len>51)return;
        }
        body+=4;
        if(!len)return;
        if(used<(size_t)(body-buf)+len)continue;
        body[len]=0;
        if(!xm_parse(body,&inbox) || esp_timer_get_time()>=expiry)return;
        int expected=WAITING;
        if(atomic_compare_exchange_strong(&state,&expected,RECEIVED))
            send_all(fd,"HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n");
        return;
    }
}
#ifdef ESP_PLATFORM
static void phone_task(void *unused)
{
    (void)unused;
    while(atomic_load(&state)==WAITING && esp_timer_get_time()<expiry){
        struct timeval tv={.tv_usec=200000};
        fd_set fds;FD_ZERO(&fds);FD_SET(listener,&fds);
        int n=select(listener+1,&fds,NULL,NULL,&tv);
        if(n<0)break;
        if(!n)continue;
        int fd=accept(listener,NULL,NULL);
        if(fd>=0){serve(fd);close(fd);}
    }
    close(listener);
    int expected=WAITING;
    atomic_compare_exchange_strong(&state,&expected,FAILED);
    atomic_store(&busy,false);vTaskDelete(NULL);
}
bool xm_open(char link[96])
{
    if(atomic_exchange(&busy,true))return false;
    esp_netif_t *sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip;
    if(!sta || esp_netif_get_ip_info(sta,&ip)!=ESP_OK || !ip.ip.addr)goto fail;
    struct sockaddr_in addr={.sin_family=AF_INET,.sin_addr.s_addr=ip.ip.addr};
    listener=socket(AF_INET,SOCK_STREAM,0);
    if(listener<0)goto fail;
    socklen_t size=sizeof addr;
    if(bind(listener,(struct sockaddr *)&addr,size) || listen(listener,2) ||
       getsockname(listener,(struct sockaddr *)&addr,&size))goto cleanup;
    snprintf(route,sizeof route,"/%08lx%08lx%08lx",(unsigned long)esp_random(),
        (unsigned long)esp_random(),(unsigned long)esp_random());
    snprintf(link,96,"http://" IPSTR ":%u%s",IP2STR(&ip.ip),(unsigned)ntohs(addr.sin_port),route);
    expiry=esp_timer_get_time()+120000000;
    atomic_store(&state,WAITING);
    if(xTaskCreate(phone_task,"xm_phone",6144,NULL,3,NULL)==pdPASS)return true;
    atomic_store(&state,OFF);
cleanup:
    close(listener);
fail:
    atomic_store(&busy,false);return false;
}
void xm_close(void){atomic_store(&state,OFF);}
int xm_poll(xm_album_t *pending,unsigned *seconds)
{
    int s=atomic_load(&state);
    if(s==RECEIVED){*pending=inbox;return 1;}
    int64_t left=expiry-esp_timer_get_time();
    if(s!=WAITING || left<=0)return -1;
    *seconds=(unsigned)((left+999999)/1000000);return 0;
}
#endif
