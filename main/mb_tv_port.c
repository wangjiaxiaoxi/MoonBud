/* Only runs after an explicit TV Play tap. One stream owns its queues, two
 * finite-lived workers and decoder; an old session never feeds a new one. */
#include "mb_tv.h"
#include "mb_tv_lan.h"
#include "sound.h"
#include "pcm.h"
#include "voice_learning.h"
#include "bsp/esp-bsp.h"
#include "esp_jpeg_dec.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { TV_PIXELS=TV_WIDTH*TV_HEIGHT*2,TV_SLICE=200,TV_POOL=6 };
_Static_assert(MB_HZ==16000 && (int)MB_AUDIO_FRAMES>=(int)TV_SLICE && TV_SAMPLES==8*TV_SLICE,"MTV1 audio");
_Static_assert(TV_POOL>=TV_START+2,"jitter pool");
typedef struct {
    QueueHandle_t free,audio,video;
    tv_bundle_t *slots[TV_POOL];
    jpeg_dec_handle_t jpeg;
    uint16_t *pixels;
    mb_tv_config_t cfg;
    unsigned channel;
    atomic_bool stop,net_done,audio_done;
    atomic_int state,fault;
    bool detached; /* UI only */
    bool read_failed;
    int fd;
    int64_t deadline;
    unsigned pos,end;
    uint8_t bytes[2048];
} session_t;
static session_t *current; /* only accessed by app_main */
static unsigned pending;
static int64_t pending_until;

static mb_tv_status_t load(mb_tv_config_t *cfg)
{
    char raw[MBTV_CFG_MAX+1];
    FILE *f=fopen(BSP_SD_MOUNT_POINT "/mbtv.json","rb");
    if(!f)return MBTV_HIDDEN;
    size_t n=fread(raw,1,sizeof(raw),f);
    bool ok=!ferror(f);fclose(f);
    mb_tv_status_t result=ok?mb_tv_parse(raw,n,cfg):MBTV_HIDDEN;
    mb_tv_wipe(raw,sizeof(raw));
    return result;
}
void mb_tv_probe(mb_tv_t *t)
{
    mb_tv_config_t cfg={0};
    *t=(mb_tv_t){0};
    t->state=load(&cfg);
    if(t->state==MBTV_OFF){
        t->count=cfg.count;t->channel=1;
        memcpy(t->names,cfg.names,sizeof(t->names));
    }
    mb_tv_wipe(&cfg,sizeof(cfg));
}
static void fail(session_t *s,mb_tv_status_t why)
{
    int empty=0;
    atomic_compare_exchange_strong(&s->fault,&empty,(int)why);
    atomic_store(&s->stop,true);
}
static bool wait_socket(session_t *s,bool writing)
{
    while(!atomic_load(&s->stop) && mb_tv_lan_up() && esp_timer_get_time()<s->deadline){
        fd_set io;FD_ZERO(&io);FD_SET(s->fd,&io);
        struct timeval slice={.tv_usec=90000};
        int rc=select(s->fd+1,writing?NULL:&io,writing?&io:NULL,NULL,&slice);
        if(rc>0)return !atomic_load(&s->stop);
        if(rc<0 && errno!=EINTR)break;
    }
    return false;
}
static bool exact(void *ctx,uint8_t *dst,size_t n)
{
    session_t *s=ctx;
    while(n){
        if(atomic_load(&s->stop) || !mb_tv_lan_up()){s->read_failed=true;return false;}
        if(s->pos==s->end){
            if(!wait_socket(s,false)){s->read_failed=true;return false;}
            int m=recv(s->fd,s->bytes,sizeof(s->bytes),0);
            if(m<0 && (errno==EAGAIN || errno==EINTR))continue;
            if(m<=0){s->read_failed=true;return false;}
            s->pos=0;s->end=(unsigned)m;
        }
        size_t k=s->end-s->pos;if(k>n)k=n;
        memcpy(dst,s->bytes+s->pos,k);s->pos+=k;dst+=k;n-=k;
    }
    return true;
}
static mb_tv_status_t handshake(session_t *s)
{
    esp_netif_t *sta=esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info={0};
    struct sockaddr_in peer={.sin_family=AF_INET,.sin_port=htons(s->cfg.port)};
    if(!sta || esp_netif_get_ip_info(sta,&info)!=ESP_OK ||
       inet_pton(AF_INET,s->cfg.host,&peer.sin_addr)!=1 ||
       !mb_tv_same_lan(ntohl(info.ip.addr),ntohl(info.netmask.addr),ntohl(peer.sin_addr.s_addr)))
        return MBTV_NETWORK;
    int fd=s->fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(fd<0 || fd>=FD_SETSIZE || fcntl(fd,F_SETFL,O_NONBLOCK)<0)return MBTV_DEVICE;
    s->deadline=esp_timer_get_time()+3500000;
    if(atomic_load(&s->stop) ||
       (connect(fd,(struct sockaddr *)&peer,sizeof(peer))<0 && errno!=EINPROGRESS))return MBTV_DISCONNECTED;
    int err=0;socklen_t len=sizeof(err);
    if(!wait_socket(s,true) || getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&len)!=0 || err)return MBTV_DISCONNECTED;
    char req[160],target[32];
    snprintf(target,sizeof(target),"%s:%u",s->cfg.host,(unsigned)s->cfg.port);
    int bytes=tv_request(req,sizeof(req),target,s->channel);
    if(bytes<=0)return MBTV_FORMAT;
    for(int sent=0;sent<bytes;){
        if(!wait_socket(s,true))return MBTV_DISCONNECTED;
        int n=send(fd,req+sent,bytes-sent,0);
        if(n<0 && (errno==EAGAIN || errno==EINTR))continue;
        if(n<=0)return MBTV_DISCONNECTED;
        sent+=n;
    }
    s->deadline=esp_timer_get_time()+8000000;
    tv_http_t result=tv_reply(exact,s);
    if(result==TV_HTTP_OK)return MBTV_BUFFER;
    if(result==TV_HTTP_NO_CHANNEL)return MBTV_SOURCE;
    return s->read_failed?MBTV_DISCONNECTED:MBTV_FORMAT;
}
static void receive(session_t *s)
{
    int64_t until=esp_timer_get_time()+20000000;
    while(!atomic_load(&s->stop) && !mb_tv_lan_ready()){
        if(esp_timer_get_time()>=until){fail(s,MBTV_NETWORK);return;}
        vTaskDelay(pdMS_TO_TICKS(75));
    }
    if(atomic_load(&s->stop))return;
    atomic_store(&s->state,MBTV_CONNECT);
    mb_tv_status_t status=handshake(s);
    if(status!=MBTV_BUFFER){fail(s,status);return;}
    atomic_store(&s->state,MBTV_BUFFER);
    for(uint32_t pts=0;!atomic_load(&s->stop);pts+=TV_FRAME_MS){
        tv_bundle_t *b;
        until=esp_timer_get_time()+1200000;
        while(xQueueReceive(s->free,&b,pdMS_TO_TICKS(40))!=pdTRUE){
            if(atomic_load(&s->stop))return;
            if(esp_timer_get_time()>until){fail(s,MBTV_DEVICE);return;}
        }
        s->deadline=esp_timer_get_time()+(pts?8000000:35000000);
        s->read_failed=false;
        if(!tv_packet(exact,s,pts,b)){
            fail(s,!s->read_failed?MBTV_FORMAT:pts?MBTV_DISCONNECTED:MBTV_SOURCE);
            return;
        }
        if(atomic_load(&s->stop))return;
        if(xQueueSend(s->audio,&b,0)!=pdTRUE){fail(s,MBTV_DEVICE);return;}
    }
}
static void network_worker(void *arg)
{
    session_t *s=arg;
    bool enabled=!atomic_load(&s->stop) && mb_tv_lan_begin(s->cfg.ssid,s->cfg.password);
    mb_tv_wipe(s->cfg.ssid,sizeof(s->cfg.ssid));
    mb_tv_wipe(s->cfg.password,sizeof(s->cfg.password));
    if(enabled){
        receive(s);
        if(s->fd>=0){shutdown(s->fd,SHUT_RDWR);close(s->fd);}
        mb_tv_lan_end();
    }else fail(s,MBTV_NETWORK);
    atomic_store(&s->net_done,true); /* final access */
    vTaskDelete(NULL);
}
static void release_slot(session_t *s,tv_bundle_t *b)
{
    if(xQueueSend(s->free,&b,0)!=pdTRUE)fail(s,MBTV_DEVICE);
}
static void audio_worker(void *arg)
{
    session_t *s=arg;
    bool running=false;
    while(!atomic_load(&s->stop)){
        if(!tv_playable(running,uxQueueMessagesWaiting(s->audio))){
            if(running){atomic_store(&s->state,MBTV_BUFFER);running=false;}
            vTaskDelay(pdMS_TO_TICKS(10));continue;
        }
        tv_bundle_t *b;
        if(xQueueReceive(s->audio,&b,0)!=pdTRUE)continue;
        /* Copy 100 ms PCM before handing the bundle to the screen. The shared
         * output path limits gain and re-checks cancellation under audio_lock. */
        int16_t pcm[TV_SAMPLES];
        memcpy(pcm,b->pcm,TV_BYTES);
        for(unsigned part=0;part<8;part++){
            if(atomic_load(&s->stop))break;
            int n=mb_tv_write(pcm+part*TV_SLICE,TV_SLICE,&s->stop);
            if(n!=TV_SLICE){fail(s,MBTV_DEVICE);break;}
            if(part==3 && !atomic_load(&s->stop)){
                tv_bundle_t *old=NULL;
                if(xQueueReceive(s->video,&old,0)==pdTRUE)release_slot(s,old);
                if(xQueueSend(s->video,&b,0)!=pdTRUE){fail(s,MBTV_DEVICE);break;}
                running=true;atomic_store(&s->state,MBTV_LIVE);
            }
        }
    }
    atomic_store(&s->audio_done,true); /* final access */
    vTaskDelete(NULL);
}
static void destroy(session_t *s)
{
    if(s->jpeg)jpeg_dec_close(s->jpeg);
    if(s->pixels)heap_caps_free(s->pixels);
    for(unsigned j=0;j<TV_POOL;j++)if(s->slots[j])heap_caps_free(s->slots[j]);
    if(s->free)vQueueDelete(s->free);
    if(s->video)vQueueDelete(s->video);
    if(s->audio)vQueueDelete(s->audio);
    mb_tv_wipe(s,sizeof(*s));heap_caps_free(s);
}
static session_t *open_session(const mb_tv_t *t,mb_tv_status_t *reason)
{
    *reason=MBTV_DEVICE;
    session_t *s=heap_caps_calloc(1,sizeof(*s),MALLOC_CAP_8BIT);
    if(!s)return NULL;
    s->fd=-1;s->channel=t->channel;
    atomic_init(&s->stop,false);atomic_init(&s->net_done,false);atomic_init(&s->audio_done,false);
    atomic_init(&s->state,MBTV_WIFI);atomic_init(&s->fault,0);
    if(load(&s->cfg)!=MBTV_OFF || s->cfg.count!=t->count ||
       memcmp(s->cfg.names,t->names,sizeof(t->names))){
        *reason=MBTV_RELOAD;goto error;
    }
    s->free=xQueueCreate(TV_POOL,sizeof(tv_bundle_t *));
    s->audio=xQueueCreate(TV_POOL,sizeof(tv_bundle_t *));
    s->video=xQueueCreate(1,sizeof(tv_bundle_t *));
    if(!s->free || !s->video || !s->audio)goto error;
    for(unsigned j=0;j<TV_POOL;j++){
        s->slots[j]=heap_caps_malloc(sizeof(tv_bundle_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!s->slots[j] || xQueueSend(s->free,&s->slots[j],0)!=pdTRUE)goto error;
    }
    s->pixels=heap_caps_aligned_alloc(16,TV_PIXELS,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    jpeg_dec_config_t opt=DEFAULT_JPEG_DEC_CONFIG();
    opt.output_type=JPEG_PIXEL_FORMAT_RGB565_LE;
    if(!s->pixels || jpeg_dec_open(&opt,&s->jpeg)!=JPEG_ERR_OK)goto error;
    if(xTaskCreatePinnedToCore(audio_worker,"tv_audio",7168,s,6,NULL,1)!=pdPASS)goto error;
    if(xTaskCreatePinnedToCore(network_worker,"tv_lan",8192,s,5,NULL,0)!=pdPASS){
        atomic_store(&s->net_done,true);fail(s,MBTV_DEVICE);
    }
    return s;
error:
    destroy(s);return NULL;
}
static bool decode(session_t *s,tv_bundle_t *b)
{
    jpeg_dec_io_t io={.inbuf=b->video,.inbuf_len=(int)b->size};
    jpeg_dec_header_info_t h={0};
    int bytes=0;
    if(jpeg_dec_parse_header(s->jpeg,&io,&h)!=JPEG_ERR_OK ||
       h.width!=TV_WIDTH || h.height!=TV_HEIGHT ||
       jpeg_dec_get_outbuf_len(s->jpeg,&bytes)!=JPEG_ERR_OK || bytes!=TV_PIXELS)return false;
    io.outbuf=(uint8_t *)s->pixels;
    return jpeg_dec_process(s->jpeg,&io)==JPEG_ERR_OK;
}
void mb_tv_tune(mb_tv_t *t,int channel)
{
    if(channel<0)return;
    pending=channel>0 && channel<=MBTV_CHANNELS && channel==t->channel?(unsigned)channel:0;
    pending_until=pending?esp_timer_get_time()+6000000:0;
    t->pixels=NULL;
    if(!current)return;
    current->detached=true;
    atomic_store(&current->stop,true);
    mb_tv_audio_fence(); /* drain at most the in-flight shared output write */
}
void mb_tv_tick(mb_view_t *v)
{
    mb_tv_t *t=&v->tv;
    if(v->page!=LIVE_TV && (pending || (current && !current->detached))){
        mb_tv_control(t,ACT_DESKTOP);mb_tv_tune(t,0);
    }
    if(current){
        session_t *s=current;
        if(!s->detached){
            int fault=atomic_load(&s->fault);
            t->state=(mb_tv_status_t)(fault?fault:atomic_load(&s->state));
            if(t->state!=MBTV_LIVE)t->pixels=NULL;
            tv_bundle_t *b;
            if(t->state==MBTV_LIVE && xQueueReceive(s->video,&b,0)==pdTRUE){
                if(decode(s,b) && !atomic_load(&s->stop)){t->pixels=s->pixels;t->frame++;}
                else {fail(s,MBTV_FORMAT);t->pixels=NULL;}
                release_slot(s,b);
            }
        }
        if(!atomic_load(&s->net_done) || !atomic_load(&s->audio_done))return;
        if(!s->detached)t->state=(mb_tv_status_t)atomic_load(&s->fault);
        t->pixels=NULL;current=NULL;destroy(s);
    }
    if(!pending || v->page!=LIVE_TV)return;
    if(vl_busy()){
        if(esp_timer_get_time()>=pending_until){pending=0;t->state=MBTV_DEVICE;}
        return;
    }
    pending=0;
    mb_tv_status_t failure=MBTV_DEVICE;
    if(!v->io_error && mb_tv_valid(t) && t->state==MBTV_WIFI)current=open_session(t,&failure);
    if(!current)t->state=failure;
}
