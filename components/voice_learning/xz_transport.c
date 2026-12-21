#include "xiaozhi.h"
#include "vl_voice_diag.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_tls_errors.h"
#include "esp_transport.h"
#include "vl_codec_lane.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#ifdef ESP_PLATFORM
#include "lwip/sockets.h"
#include "freertos/idf_additions.h"
#endif
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    size_t n;
    unsigned received_turn;
    uint8_t op;
    uint8_t bytes[];
} packet_t;

enum {
    XZ_WS_TOTAL_US=12000000, XZ_WS_IO_MS=6000, XZ_WS_BACKOFF_MS=240,
    XZ_WS_RETRY_MIN_US=2000000
};
typedef enum {
    XZ_WS_HEADERS=1, XZ_WS_QUEUE, XZ_WS_INIT, XZ_WS_REGISTER, XZ_WS_START,
    XZ_WS_WAIT_SOCKET, XZ_WS_SEND_HELLO, XZ_WS_WAIT_HELLO, XZ_WS_READY
} ws_phase_t;
typedef struct {
    unsigned event,kind;
    int esp,tls,flags,http,sock,close;
    bool typed,have_error;
} ws_failure_t;
// Encode and playback are sequential. Keep scratch off the task stack and
// reuse it across all turns, including aborted encodes and short replies.
typedef union {
    struct { int16_t frame[XZ_SAMPLES]; uint8_t packet[16+8192]; } tx;
    int16_t output[XZ_SAMPLES*2];
} audio_scratch_t;
typedef struct {
    xz_device_t *dev;
    esp_websocket_client_handle_t client;
    QueueHandle_t incoming;
    packet_t *partial;
    size_t base, limit;
    atomic_bool connected, fault, rejected;
    atomic_uint receive_turn;
    char session[96];
    bool hello, tts, heard, stop, recognized, blank;
    int64_t empty_until;
    audio_scratch_t *scratch;
    ws_phase_t phase;
    ws_failure_t failure;
    unsigned attempt,turn,reply_marks;
    int64_t began,reply_began,last_play;
    bool probe;
} stream_t;

static unsigned elapsed_ms(int64_t start)
{
    const int64_t delta=esp_timer_get_time()-start;
    return delta<=0?0u:(unsigned)(delta/1000);
}
#ifdef ESP_PLATFORM
/* One live dialog capture feeds the encoder while the child is still talking.
 * The capture callback runs in its own helper task; the voice worker owns the
 * codec lane, TCP/TLS connection and reply playback on the original stack. */
static struct {
    atomic_size_t available;
    atomic_int result;
    atomic_bool ended, abort, parked;
    TaskHandle_t task;
    xz_device_t *dev;
    int16_t *pcm;
    size_t capacity;
    bool first;
} live;
void xz_live_progress(size_t samples)
{
    atomic_store_explicit(&live.available,samples,memory_order_release);
}
static bool live_capture_active(void *context)
{
    xz_device_t *dev=context;
    return dev && dev->active && dev->active() && !atomic_load(&live.abort);
}
static void live_capture_task(void *arg)
{
    (void)arg;
    int n=live.dev->io->followup(live.pcm,live.capacity,live_capture_active,live.dev,live.first);
    if(n<0 || (size_t)n>live.capacity) n=n<0?n:-1;
    atomic_store_explicit(&live.result,n,memory_order_relaxed);
    atomic_store_explicit(&live.ended,true,memory_order_release);
    atomic_store(&live.parked,true);
    vTaskSuspend(NULL);
}
static bool live_spawn(xz_device_t *dev,int16_t *pcm,size_t capacity,bool first)
{
    if(live.task || !dev || !pcm || capacity<VL_MIN_SAMPLES)return false;
    atomic_store(&live.available,0);
    atomic_store(&live.result,0);
    atomic_store(&live.ended,false);
    atomic_store(&live.abort,false);
    atomic_store(&live.parked,false);
    live.dev=dev;live.pcm=pcm;live.capacity=capacity;live.first=first;
    TaskHandle_t task=NULL;
    if(xTaskCreateWithCaps(live_capture_task,"vl_capture",8192,NULL,6,&task,
                           MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS)return false;
    live.task=task;
    return true;
}
static void live_join(void)
{
    if(!live.task)return;
    while(!atomic_load(&live.parked))vTaskDelay(pdMS_TO_TICKS(2));
    vTaskDeleteWithCaps(live.task);
    live.task=NULL;
}
static void live_abort_join(void)
{
    if(!live.task)return;
    atomic_store(&live.abort,true);
    live_join();
}
#endif
static void wss_time(const stream_t *s,unsigned phase)
{
    ESP_LOGI("vl.wss","Wss time attempt=%u probe=%u phase=%u ms=%u",
             s->attempt,(unsigned)s->probe,phase,elapsed_ms(s->began));
}
enum { XZ_REPLY_SENT=1, XZ_REPLY_STT, XZ_REPLY_RESPONSE, XZ_REPLY_PLAY };
static void reply_time(stream_t *s,unsigned phase)
{
    const unsigned bit=1u<<phase;
    if(!s->turn || (s->reply_marks&bit))return;
    s->reply_marks|=bit;
    ESP_LOGI("vl.wss","Reply time turn=%u phase=%u ms=%u",
             s->turn,phase,elapsed_ms(s->reply_began));
}

/* Callback fields belong to the SDK task until stop/destroy joins it. ESP WSS
 * 1.8.0 sets TLS/socket members only for the typed TCP event, usually the
 * DISCONNECTED that follows ERROR. Keep the first actually supplied numbers. */
static void wss_failure(stream_t *s,int32_t id,const esp_websocket_event_data_t *ev)
{
    if(id==WEBSOCKET_EVENT_CLOSED){
        if(!s->failure.event)s->failure.event=3;
        if(ev && !s->failure.close)s->failure.close=ev->close_status_code;
        return;
    }
    if(!s->failure.event)s->failure.event=id==WEBSOCKET_EVENT_ERROR?1:2;
    if(!ev)return;
    const esp_websocket_error_codes_t *err=&ev->error_handle;
    if(err->esp_ws_handshake_status_code && !s->failure.http)
        s->failure.http=err->esp_ws_handshake_status_code;
    if(err->esp_ws_handshake_status_code==401 || err->esp_ws_handshake_status_code==403)
        atomic_store(&s->rejected,true);
    if(err->error_type && !s->failure.kind)s->failure.kind=(unsigned)err->error_type;
    if(err->error_type!=WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT)return;
    s->failure.typed=true;
    if(!s->failure.have_error){
        s->failure.esp=(int)err->esp_tls_last_esp_err;
        s->failure.tls=err->esp_tls_stack_err;
        s->failure.flags=err->esp_tls_cert_verify_flags;
        s->failure.sock=err->esp_transport_sock_errno;
        s->failure.have_error=s->failure.esp || s->failure.tls || s->failure.flags || s->failure.sock;
    }
}
static bool wss_preconnect_retry(const stream_t *s)
{
    const ws_failure_t *f=&s->failure;
    if(s->phase!=XZ_WS_WAIT_SOCKET || atomic_load(&s->connected) || atomic_load(&s->rejected) ||
       !f->typed || f->kind!=WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT || f->http || f->close ||
       f->flags || f->tls)return false;
    switch(f->esp){
        case ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME:
        case ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT:
        case ESP_ERR_TCP_TRANSPORT_CONNECTION_TIMEOUT:
            return true;
        case ESP_OK:
        case ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST:
            return f->sock==ETIMEDOUT || f->sock==ECONNRESET || f->sock==ECONNABORTED;
        default:return false;
    }
}

static void dispose_packet(packet_t *p)
{
    if (!p) return;
    volatile uint8_t *data=p->bytes;
    for (size_t i=0;i<p->n;i++) data[i]=0;
    free(p);
}

/* Never send or touch the codec in the WebSocket callback. Assemble bounded
   fragments and pass ownership to the voice worker in wire order. */
static void event(void *context, esp_event_base_t base, int32_t id, void *data)
{
    (void)base;
    stream_t *s=context;
    if (id==WEBSOCKET_EVENT_CONNECTED) {
#ifdef ESP_PLATFORM
        /* Each Opus packet is written as a small WS header and payload.
         * Without TCP_NODELAY the two small writes wait for the peer's
         * delayed ACK, making a 60 ms packet take ~40 ms to send. */
        esp_transport_handle_t transport=esp_websocket_client_get_transport(s->client);
        int fd=transport?esp_transport_get_socket(transport):-1;
        int one=1;
        if(fd<0 || setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&one,sizeof one)!=0)
            ESP_LOGW("vl.wss","Stream socket tuning failed fd=%d errno=%d",fd,errno);
#endif
        atomic_store(&s->connected,true); return;
    }
    if (id==WEBSOCKET_EVENT_DISCONNECTED || id==WEBSOCKET_EVENT_ERROR || id==WEBSOCKET_EVENT_CLOSED) {
        wss_failure(s,id,data);
        atomic_store(&s->fault,true); return;
    }
    if (id!=WEBSOCKET_EVENT_DATA || atomic_load(&s->fault)) return;
    const esp_websocket_event_data_t *d=data;
    if (!d || d->op_code>2 || d->data_len==0) return;
    if (d->payload_offset<0 || d->data_len<0 || d->payload_len<0 ||
        d->payload_len>XZ_MAX_JSON || d->data_len>d->payload_len ||
        d->payload_offset>d->payload_len-d->data_len || !d->data_ptr) goto fail;
    if (d->payload_offset==0) {
        if (d->op_code!=0) {
            if (s->partial) goto fail;
#ifdef ESP_PLATFORM
            // Bursts can queue 128 packets while the speaker drains. Avoid fragmenting TLS RAM.
            s->partial=heap_caps_calloc(1,sizeof(packet_t)+(size_t)d->payload_len+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
            s->partial=calloc(1,sizeof(packet_t)+(size_t)d->payload_len+1);
#endif
            if (!s->partial) goto fail;
            s->partial->op=d->op_code;
            // Tag the first fragment. A continuation may cross the next listen/start.
            s->partial->received_turn=atomic_load(&s->receive_turn);
            s->base=0;
        } else {
            if (!s->partial || s->partial->n+(size_t)d->payload_len>XZ_MAX_JSON) goto fail;
            s->base=s->partial->n;
#ifdef ESP_PLATFORM
            packet_t *grown=heap_caps_realloc(s->partial,sizeof(packet_t)+s->base+(size_t)d->payload_len+1,
                                             MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
            packet_t *grown=realloc(s->partial,sizeof(packet_t)+s->base+(size_t)d->payload_len+1);
#endif
            if (!grown) goto fail;
            s->partial=grown;
        }
    }
    if (d->payload_offset==0) s->limit=s->base+(size_t)d->payload_len;
    if (!s->partial || s->base+(size_t)d->payload_len!=s->limit || s->partial->n!=s->base+(size_t)d->payload_offset ||
        s->partial->n+(size_t)d->data_len>XZ_MAX_JSON) goto fail;
    memcpy(s->partial->bytes+s->partial->n,d->data_ptr,(size_t)d->data_len);
    s->partial->n+=(size_t)d->data_len;
    if (d->payload_offset+d->data_len==d->payload_len && d->fin) {
        s->partial->bytes[s->partial->n]=0;
        if (!xQueueSend(s->incoming,&s->partial,pdMS_TO_TICKS(350))) goto fail;
        s->partial=NULL;
    }
    return;
fail:
    atomic_store(&s->fault,true);
}

static bool send_json_for(stream_t *s,const char *text,int ms)
{
    int n=(int)strlen(text);
    TickType_t ticks=pdMS_TO_TICKS(ms);
    return ticks && s->dev->active() &&
        esp_websocket_client_send_text(s->client,text,n,ticks)==n;
}

static bool send_json(stream_t *s,const char *text)
{
    return send_json_for(s,text,2000);
}

static bool control(stream_t *s, bool start)
{
    char json[224];
    snprintf(json,sizeof(json),"{\"session_id\":\"%s\",\"type\":\"listen\",\"state\":\"%s\"%s}",
        s->session,start?"start":"stop",start?",\"mode\":\"manual\"":"");
    return send_json(s,json);
}

static bool upload(stream_t *s, const int16_t *pcm, size_t count)
{
    if(!vl_codec_margin()){vl_voice_stage(VL_STEP_RESOURCE);return false;}
    const int64_t encode_start=esp_timer_get_time();
    uint64_t encode_us=0,send_us=0;
    vl_voice_stage(VL_STEP_ENCODE);
    esp_opus_enc_config_t ec=ESP_OPUS_ENC_CONFIG_DEFAULT();
    ec.sample_rate=VL_HZ; ec.channel=1; ec.bits_per_sample=16; ec.bitrate=24000;
    ec.frame_duration=ESP_OPUS_ENC_FRAME_DURATION_60_MS;
    ec.application_mode=ESP_OPUS_ENC_APPLICATION_VOIP;
    ec.complexity=0;ec.enable_vbr=true;ec.enable_dtx=true;
    void *encoder=NULL;
    if (vl_enc_open(&ec,&encoder)!=ESP_AUDIO_ERR_OK) return false;
    const int64_t setup_us=esp_timer_get_time()-encode_start;
    int in_bytes=0, suggested=0;
    bool ok=vl_enc_sizes(encoder,&in_bytes,&suggested)==ESP_AUDIO_ERR_OK &&
            in_bytes==XZ_SAMPLES*2 && suggested>0 && suggested<=8192;
    size_t space=ok && suggested>XZ_MAX_OPUS?(size_t)suggested:XZ_MAX_OPUS;
    int16_t *frame=s->scratch->tx.frame;
    uint8_t *packet=s->scratch->tx.packet;
    // A single socket carries multiple utterances. Start accepting this
    // turn's messages before the send, since a reply may arrive inline.
    atomic_store(&s->receive_turn,s->turn+1);
    ok=ok && frame && packet && control(s,true);
    for (size_t pos=0;ok && pos<count;pos+=XZ_SAMPLES) {
        if (!s->dev->active() || atomic_load(&s->fault)) { ok=false;break; }
        size_t take=count-pos;
        if (take>XZ_SAMPLES) take=XZ_SAMPLES;
        memcpy(frame,pcm+pos,take*sizeof(*pcm));
        if (take<XZ_SAMPLES) memset(frame+take,0,(XZ_SAMPLES-take)*sizeof(*pcm));
        esp_audio_enc_in_frame_t in={.buffer=(uint8_t *)frame,.len=XZ_SAMPLES*2};
        esp_audio_enc_out_frame_t out={.buffer=packet+16,.len=space};
        int64_t at=esp_timer_get_time();
        esp_audio_err_t rc=vl_encode(encoder,&in,&out);
        encode_us+=(uint64_t)(esp_timer_get_time()-at);
        if (rc!=ESP_AUDIO_ERR_OK ||
            !out.encoded_bytes || out.encoded_bytes>XZ_MAX_OPUS) { ok=false;break; }
        uint8_t hdr[16];
        size_t prefix=xz_header(s->dev->cfg.version,hdr,out.encoded_bytes);
        uint8_t *first=packet+16-prefix;
        if (prefix) memcpy(first,hdr,prefix);
        int n=(int)(out.encoded_bytes+prefix);
        at=esp_timer_get_time();
        int sent=s->dev->active()?esp_websocket_client_send_bin(s->client,(char *)first,n,pdMS_TO_TICKS(2000)):-1;
        send_us+=(uint64_t)(esp_timer_get_time()-at);
        ok=sent==n;
    }
    if (frame) for(size_t i=0;i<XZ_SAMPLES;i++) ((volatile int16_t *)frame)[i]=0;
    if (packet) for(size_t i=0;i<16+space;i++) ((volatile uint8_t *)packet)[i]=0;
    vl_enc_close(encoder);
    bool sent=ok && control(s,false);
    if(sent){
        s->reply_began=esp_timer_get_time();++s->turn;s->reply_marks=0;
        s->recognized=s->blank=false;s->empty_until=0;
        ESP_LOGI("vl.wss","Upload turn=%u audio_ms=%u ms=%u setup_ms=%u encode_ms=%u send_ms=%u",
                 s->turn,(unsigned)(count/16),elapsed_ms(encode_start),
                 (unsigned)(setup_us/1000),(unsigned)(encode_us/1000),(unsigned)(send_us/1000));
        reply_time(s,XZ_REPLY_SENT);
        vl_voice_stage(VL_STEP_SENT);
    }
    return sent;
}

#ifdef ESP_PLATFORM
/* Encode and send frames as the capture task publishes them. The capture
 * callback holds back its trailing-silence window, so the final sample count
 * still ends with the same 200 ms tail as upload(). Connection setup, encode
 * and TLS send now overlap the time the child is speaking. */
static bool upload_live(stream_t *s,int16_t *pcm,size_t capacity)
{
    if(!vl_codec_margin()){vl_voice_stage(VL_STEP_RESOURCE);return false;}
    const int64_t encode_start=esp_timer_get_time();
    uint64_t encode_us=0,send_us=0,wait_us=0;
    vl_voice_stage(VL_STEP_ENCODE);
    esp_opus_enc_config_t ec=ESP_OPUS_ENC_CONFIG_DEFAULT();
    ec.sample_rate=VL_HZ;ec.channel=1;ec.bits_per_sample=16;ec.bitrate=24000;
    ec.frame_duration=ESP_OPUS_ENC_FRAME_DURATION_60_MS;
    ec.application_mode=ESP_OPUS_ENC_APPLICATION_VOIP;
    ec.complexity=0;ec.enable_vbr=true;ec.enable_dtx=true;
    void *encoder=NULL;
    if(vl_enc_open(&ec,&encoder)!=ESP_AUDIO_ERR_OK)return false;
    const int64_t setup_us=esp_timer_get_time()-encode_start;
    int in_bytes=0,suggested=0;
    bool ok=vl_enc_sizes(encoder,&in_bytes,&suggested)==ESP_AUDIO_ERR_OK &&
            in_bytes==XZ_SAMPLES*2 && suggested>0 && suggested<=8192;
    size_t space=ok && suggested>XZ_MAX_OPUS?(size_t)suggested:XZ_MAX_OPUS;
    int16_t *frame=s->scratch->tx.frame;
    uint8_t *packet=s->scratch->tx.packet;
    ok=ok && frame && packet;
    bool started=false;
    size_t pos=0;
    while(ok){
        if(!s->dev->active() || atomic_load(&s->fault)){ok=false;break;}
        size_t available=atomic_load_explicit(&live.available,memory_order_acquire);
        bool ended=atomic_load_explicit(&live.ended,memory_order_acquire);
        int result=atomic_load_explicit(&live.result,memory_order_acquire);
        if(available>capacity){ok=false;break;}
        if(ended){
            if(result<=0)break;                 /* no speech or capture failed */
            if((size_t)result>capacity){ok=false;break;}
            if(available<(size_t)result)available=(size_t)result;
        }
        if(!started && available>0){
            // Frames arriving during the local wait belong to the old turn.
            atomic_store(&s->receive_turn,s->turn+1);
            if(!control(s,true)){ok=false;break;}
            started=true;
        }
        if(ended && pos>=(size_t)result)break;
        size_t take=0;
        if(ended){
            if(pos+XZ_SAMPLES<=(size_t)result && pos+XZ_SAMPLES<=available)take=XZ_SAMPLES;
            else if(pos<(size_t)result && available>=(size_t)result)take=(size_t)result-pos;
            else {ok=false;break;}
        }else if(pos+XZ_SAMPLES<=available){
            take=XZ_SAMPLES;
        }else{
            int64_t at=esp_timer_get_time();
            vTaskDelay(pdMS_TO_TICKS(4));
            wait_us+=(uint64_t)(esp_timer_get_time()-at);
            continue;
        }
        memcpy(frame,pcm+pos,take*sizeof(*pcm));
        if(take<XZ_SAMPLES)memset(frame+take,0,(XZ_SAMPLES-take)*sizeof(*pcm));
        esp_audio_enc_in_frame_t in={.buffer=(uint8_t *)frame,.len=XZ_SAMPLES*2};
        esp_audio_enc_out_frame_t out={.buffer=packet+16,.len=space};
        int64_t at=esp_timer_get_time();
        esp_audio_err_t rc=vl_encode(encoder,&in,&out);
        encode_us+=(uint64_t)(esp_timer_get_time()-at);
        if(rc!=ESP_AUDIO_ERR_OK ||
           !out.encoded_bytes || out.encoded_bytes>XZ_MAX_OPUS){ok=false;break;}
        uint8_t hdr[16];
        size_t prefix=xz_header(s->dev->cfg.version,hdr,out.encoded_bytes);
        uint8_t *first=packet+16-prefix;
        if(prefix)memcpy(first,hdr,prefix);
        int n=(int)(out.encoded_bytes+prefix);
        at=esp_timer_get_time();
        int sent=s->dev->active()?esp_websocket_client_send_bin(s->client,(char *)first,n,pdMS_TO_TICKS(2000)):-1;
        send_us+=(uint64_t)(esp_timer_get_time()-at);
        if(sent!=n){ok=false;break;}
        pos+=take;
    }
    if(frame)for(size_t i=0;i<XZ_SAMPLES;i++)((volatile int16_t *)frame)[i]=0;
    if(packet)for(size_t i=0;i<16+space;i++)((volatile uint8_t *)packet)[i]=0;
    vl_enc_close(encoder);
    // A positive final count is sent even if the endpoint closed the capture
    // while the last frames were still queued.
    bool sent=false;
    if(ok && started && atomic_load_explicit(&live.ended,memory_order_acquire) &&
       atomic_load_explicit(&live.result,memory_order_acquire)>0)
        sent=control(s,false);
    if(sent){
        s->reply_began=esp_timer_get_time();++s->turn;s->reply_marks=0;
        s->recognized=s->blank=false;s->empty_until=0;
        ESP_LOGI("vl.wss","Upload turn=%u audio_ms=%u ms=%u setup_ms=%u encode_ms=%u send_ms=%u wait_ms=%u live=1",
                 s->turn,(unsigned)(pos/16),elapsed_ms(encode_start),
                 (unsigned)(setup_us/1000),(unsigned)(encode_us/1000),
                 (unsigned)(send_us/1000),(unsigned)(wait_us/1000));
        reply_time(s,XZ_REPLY_SENT);
        vl_voice_stage(VL_STEP_SENT);
    }
    return sent;
}
#endif

static void caption_event(stream_t *s,cJSON *doc,bool user)
{
    cJSON *value=cJSON_GetObjectItemCaseSensitive(doc,"text");
    if(!cJSON_IsString(value) || !value->valuestring)return;
    char *text=value->valuestring;
    if(*text && s->hello && s->turn && s->dev->io->caption &&
       s->dev->active() && !atomic_load(&s->fault))s->dev->io->caption(user,text);
    // Dispose the JSON string as well as the original packet data.
    for(volatile char *p=text;*p;++p)*p=0;
}

static bool json_event(stream_t *s, packet_t *packet)
{
    cJSON *doc=xz_json((const char *)packet->bytes,packet->n);
    if (!doc) return false;
    const char *type=xz_str(doc,"type"), *state=xz_str(doc,"state");
    const char *id=xz_str(doc,"session_id");
    bool ok=true;
    if (!strcmp(type,"hello")) {
        const cJSON *audio=cJSON_GetObjectItemCaseSensitive(doc,"audio_params");
        const char *format=xz_str(audio,"format");
        ok=!s->hello && !strcmp(xz_str(doc,"transport"),"websocket") && xz_valid_session(id) &&
           (!*format || !strcmp(format,"opus"));
        if (ok) { strcpy(s->session,id); s->hello=true; }
    } else if (*id && *s->session && strcmp(id,s->session)) {
        ok=false;
    } else if (packet->received_turn!=s->turn &&
               (!strcmp(type,"tts") || !strcmp(type,"stt") || !strcmp(type,"llm"))) {
        // Do not discard connection errors or negotiated MCP control traffic.
        ok=true;
    } else if (s->hello && *s->session && !strcmp(type,"mcp")) {
        int card=-1;
        char *response=xz_handle_tool(doc,s->session,&card);
        if(card>=0 && card<VL_CARD_COUNT && s->dev->active() && s->dev->io->show_card)
            s->dev->io->show_card(vl_cards[card].glyph,vl_cards[card].pinyin);
        if (response) { ok=send_json(s,response); free(response); }
    } else if (s->hello && !strcmp(type,"stt")) {
        reply_time(s,XZ_REPLY_STT);
        const cJSON *value=cJSON_GetObjectItemCaseSensitive(doc,"text");
        if(cJSON_IsString(value) && value->valuestring){
            const char *p=value->valuestring;
            while(*p==' ' || *p=='\t' || *p=='\n' || *p=='\r')++p;
            if(*p){s->recognized=true;s->empty_until=0;caption_event(s,doc,true);}
            else s->blank=true;
        }
    } else if (s->hello && !strcmp(type,"llm")) {
        reply_time(s,XZ_REPLY_RESPONSE);
        vl_emotion_t emotion;
        if (s->dev->io->emotion && xz_emotion(doc,s->session,&emotion) && s->dev->active())
            s->dev->io->emotion(emotion);
    } else if (!strcmp(type,"tts")) {
        if (!strcmp(state,"start")) {
            reply_time(s,XZ_REPLY_RESPONSE);
            s->tts=true;
        } else if (!strcmp(state,"sentence_start") && !s->stop) {
            // Some endpoints send a sentence marker without a separate TTS start.
            if(!s->tts && (s->turn==1 || (s->reply_marks&(1u<<XZ_REPLY_STT))))s->tts=true;
            if(s->tts)caption_event(s,doc,false);
        } else if (!strcmp(state,"stop") && s->heard) s->stop=true;
        else if (!strcmp(state,"stop")){
            s->tts=false;
            // A delayed start may still follow an early stop.
            if(s->blank && !s->recognized && !s->empty_until)
                s->empty_until=esp_timer_get_time()+1500000;
        }
    } else if (!strcmp(type,"error")) {
        const cJSON *code=cJSON_GetObjectItemCaseSensitive(doc,"code");
        if(cJSON_IsNumber(code) && (code->valueint==401 || code->valueint==403))
            atomic_store(&s->rejected,true);
        ok=false;
    }
    cJSON_Delete(doc);
    return ok;
}

static void stream_status(stream_t *s,vl_status_t phase)
{
    const vl_io_t *io=s->dev->io;
    if(!s->dev->active())return;
    if(io->hosted_status)io->hosted_status(phase);
    else if(io->status)io->status(phase);
}

static bool speak(stream_t *s, packet_t *packet, void *decoder, int16_t *output)
{
    s->dev->issue=VL_CHAT_PLAY;
    int (*write)(const int16_t *,size_t)=s->dev->io->hosted_write?
        s->dev->io->hosted_write:s->dev->io->speaker_write;
    if(!s->dev->active() || !write)return false;
    uint8_t *p=packet->bytes; size_t n=packet->n;
    if (!xz_unframe(s->dev->cfg.version,&p,&n)) return false;
    esp_audio_dec_in_raw_t in={.buffer=p,.len=(uint32_t)n};
    esp_audio_dec_out_frame_t out={.buffer=(uint8_t *)output,.len=XZ_SAMPLES*4};
    esp_audio_dec_info_t info={0};
    if(!s->heard)vl_voice_stage(VL_STEP_DECODE);
    if (vl_decode(decoder,&in,&out,&info)!=ESP_AUDIO_ERR_OK ||
        !out.decoded_size || out.decoded_size>out.len || (out.decoded_size&1)) return false;
    if(!s->dev->active())return false;
    // A valid Opus frame can precede (or replace) tts/start.
    s->tts=true;
    if(!s->heard)stream_status(s,VL_SPEAKING);
    size_t samples=out.decoded_size/2;
    for (size_t i=0;i<samples && s->dev->active();) {
        size_t block=samples-i;
        if (block>VL_FRAME) block=VL_FRAME;
        int count=write(output+i,block);
        if (count<=0 || (size_t)count>block) return false;
        s->last_play=esp_timer_get_time();
        if(!s->heard){s->heard=true;vl_voice_stage(VL_STEP_SPEAKER);}
        reply_time(s,XZ_REPLY_PLAY);
        i+=(size_t)count;
    }
    s->dev->issue=VL_CHAT_PARTIAL;
    return s->dev->active();
}

enum {
    XZ_FIRST_AUDIO_US=18000000, XZ_AUDIO_IDLE_US=8000000, XZ_REPLY_HARD_US=180000000
};
typedef enum {
    XZ_END_OK, XZ_END_NO_AUDIO, XZ_END_AUDIO_IDLE, XZ_END_LIMIT,
    XZ_END_CANCEL, XZ_END_FRAME, XZ_END_SOCKET
} xz_reply_end_t;
static int64_t reply_deadline(const stream_t *s)
{
    int64_t hard=s->reply_began+XZ_REPLY_HARD_US;
    // Allow slower synthesis only for a turn with evidence of server progress.
    if(s->empty_until && !s->heard && !s->tts && !(s->reply_marks&(1u<<XZ_REPLY_RESPONSE)))
        return s->empty_until<hard?s->empty_until:hard;
    int64_t first=(s->reply_marks&(1u<<XZ_REPLY_RESPONSE)) || s->recognized?50000000:XZ_FIRST_AUDIO_US;
    int64_t next=s->heard?s->last_play+XZ_AUDIO_IDLE_US:s->reply_began+first;
    return next<hard?next:hard;
}
static xz_reply_end_t reply_timeout(const stream_t *s,int64_t now)
{
    if(now>=s->reply_began+XZ_REPLY_HARD_US)return XZ_END_LIMIT;
    return s->heard?XZ_END_AUDIO_IDLE:XZ_END_NO_AUDIO;
}

static bool wait_for_reply(stream_t *s)
{
    /* Opus permits decoding a 24 kHz source directly to the board's 16 kHz. */
    esp_opus_dec_cfg_t dc=ESP_OPUS_DEC_CONFIG_DEFAULT();
    dc.sample_rate=VL_HZ;dc.channel=1;
    dc.frame_duration=ESP_OPUS_DEC_FRAME_DURATION_60_MS;
    dc.self_delimited=false;
    void *decoder=NULL;
    if(vl_dec_open(&dc,&decoder)!=ESP_AUDIO_ERR_OK){s->dev->issue=VL_CHAT_PLAY;return false;}
    int16_t *output=s->scratch->output;
    xz_reply_end_t end=XZ_END_FRAME;
    for(;;){
        if(!s->dev->active()){end=XZ_END_CANCEL;break;}
        if(s->stop){end=s->heard?XZ_END_OK:XZ_END_NO_AUDIO;break;}
        const int64_t until=reply_deadline(s),now=esp_timer_get_time();
        if(now>=until){end=reply_timeout(s,now);break;}
        const int64_t ms=(until-now+999)/1000;
        TickType_t wait=pdMS_TO_TICKS(ms<80?(int)ms:80);
        packet_t *p=NULL;
        if(!xQueueReceive(s->incoming,&p,wait?wait:1)){
            if(atomic_load(&s->fault)){end=XZ_END_SOCKET;break;}
            continue;
        }
        // A queued packet may wake the worker after cancellation or its deadline.
        // Late frames and captions never prolong or re-open this turn.
        if(!s->dev->active())end=XZ_END_CANCEL;
        else if(esp_timer_get_time()>=until)end=reply_timeout(s,esp_timer_get_time());
        // On a reused socket, the previous reply can trail listen/start.
        else if(p->op==2 && (p->received_turn!=s->turn ||
                (s->turn>1 && !s->tts && !s->recognized && !(s->reply_marks&(1u<<XZ_REPLY_RESPONSE))))){
            dispose_packet(p);continue;
        }else if(p->op==1?json_event(s,p):speak(s,p,decoder,output)){
            dispose_packet(p);continue;
        }else end=s->dev->active()?XZ_END_FRAME:XZ_END_CANCEL;
        dispose_packet(p);
        break;
    }
    if(output)for(size_t i=0;i<XZ_SAMPLES*2;i++)((volatile int16_t *)output)[i]=0;
    vl_dec_close(decoder);
    if(end==XZ_END_OK)return true;
    if(end==XZ_END_SOCKET && !s->heard)s->dev->issue=VL_CHAT_CONNECT;
    if(end==XZ_END_NO_AUDIO && s->blank && !s->recognized && !s->tts &&
       !(s->reply_marks&(1u<<XZ_REPLY_RESPONSE)))s->dev->issue=VL_CHAT_UNCLEAR;
    if(s->heard && !s->stop && s->dev->active() && s->dev->issue!=VL_CHAT_PLAY &&
        (end==XZ_END_AUDIO_IDLE || end==XZ_END_LIMIT || end==XZ_END_SOCKET || end==XZ_END_FRAME))
        s->dev->issue=VL_CHAT_PARTIAL;
    if(end==XZ_END_NO_AUDIO || end==XZ_END_AUDIO_IDLE || end==XZ_END_LIMIT || end==XZ_END_SOCKET)
        ESP_LOGW("vl.wss","Reply result turn=%u end=%u ms=%u audio=%u stop=%u",
                 s->turn,(unsigned)end,elapsed_ms(s->reply_began),(unsigned)s->heard,(unsigned)s->stop);
    return false;
}

#include "xz_turns.inc"

static bool conversation(stream_t *s,int16_t *pcm,size_t n,size_t capacity,int64_t deadline,bool live_capture)
{
    s->phase=XZ_WS_WAIT_SOCKET;
    while(!atomic_load(&s->connected)){
        if(!stream_active(s) || esp_timer_get_time()>=deadline)return false;
        vTaskDelay(pdMS_TO_TICKS(40));
    }
    if(!stream_active(s) || esp_timer_get_time()>=deadline)return false;
    wss_time(s,2);
    s->phase=XZ_WS_SEND_HELLO;
    s->dev->issue=VL_CHAT_HELLO;
    if(pcm)vl_voice_stage(VL_STEP_HELLO);
    char hello[384];
    snprintf(hello,sizeof(hello),
             "{\"type\":\"hello\",\"version\":%d,\"transport\":\"websocket\","
             "\"features\":{\"mcp\":true,\"mcp_20260728\":false},"
             "\"audio_params\":{\"format\":\"opus\",\"sample_rate\":16000,\"channels\":1,\"frame_duration\":60}}",
             s->dev->cfg.version);
    const int64_t left=(deadline-esp_timer_get_time())/1000;
    if(left<=0 || !send_json_for(s,hello,left<2000?(int)left:2000))return false;
    s->phase=XZ_WS_WAIT_HELLO;
    while(!s->hello){
        if(!stream_active(s) || esp_timer_get_time()>=deadline)return false;
        packet_t *p=NULL;
        if (xQueueReceive(s->incoming,&p,pdMS_TO_TICKS(80))) {
            bool ok=stream_active(s) && p->op==1 && json_event(s,p);
            dispose_packet(p);
            if (!ok) return false;
        }
    }
    if(!stream_active(s) || esp_timer_get_time()>=deadline)return false;
    s->phase=XZ_WS_READY;
    wss_time(s,3);
    // A settings check ends after the server hello. No listen message,
    // microphone read or audio frame is permitted on this path.
    if(!pcm)return n==0 && capacity==0 && stream_active(s);
#ifdef ESP_PLATFORM
    s->scratch=heap_caps_calloc(1,sizeof(*s->scratch),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    s->scratch=calloc(1,sizeof(*s->scratch));
#endif
    if(!s->scratch){vl_voice_stage(VL_STEP_RESOURCE);s->dev->issue=VL_CHAT_PLAY;return false;}
    bool completed;
#ifdef ESP_PLATFORM
    completed=live_capture?run_turns_live(s,pcm,capacity):run_turns(s,pcm,n,capacity);
#else
    (void)live_capture;
    completed=run_turns(s,pcm,n,capacity);
#endif
    free(s->scratch);s->scratch=NULL;
    return completed;
}

/* Teardown remains the same as the upstream XiaoZhi WSS path: one client per
 * explicit conversation and no JSON goodbye. Never overlap old/new clients. */
typedef enum { XZ_ATTEMPT_FAILED, XZ_ATTEMPT_OK, XZ_ATTEMPT_RETRY } ws_attempt_t;
static ws_attempt_t stream_attempt(xz_device_t *dev,int16_t *pcm,size_t n,size_t capacity,
                           unsigned attempt,int64_t deadline,bool live_capture)
{
    stream_t s={.dev=dev,.attempt=attempt,.began=esp_timer_get_time(),.probe=pcm==NULL};
    const int64_t remaining=(deadline-s.began)/1000;
    dev->issue=VL_CHAT_CONNECT;
    if(remaining<=0 || !dev->active())return XZ_ATTEMPT_FAILED;
    const char *token=dev->cfg.token;
    char headers[1280];
    int len=snprintf(headers,sizeof(headers),
                     "Protocol-Version: %d\r\nDevice-Id: %s\r\nClient-Id: %s\r\n%s%s%s%s",
                     dev->cfg.version,dev->address,dev->client_id,*token?"Authorization: ":"",
                     *token && !strchr(token,' ')?"Bearer ":"",token,*token?"\r\n":"");
    const esp_websocket_client_config_t config={
        .uri=dev->cfg.url,.headers=headers,.disable_auto_reconnect=true,
        .network_timeout_ms=remaining<XZ_WS_IO_MS?(int)remaining:XZ_WS_IO_MS,
        .task_stack=7168,.buffer_size=4096,
        .crt_bundle_attach=esp_crt_bundle_attach,.transport=WEBSOCKET_TRANSPORT_OVER_SSL
    };
    if(pcm && !live_capture){
        stream_status(&s,VL_CONNECTING);
        vl_voice_stage(VL_STEP_STREAM);
    }else if(pcm){
        vl_voice_stage(VL_STEP_STREAM);
    }
    wss_time(&s,1);
    bool started=false,ok=false;
    esp_err_t rc=ESP_FAIL;
    s.phase=XZ_WS_HEADERS;
    if(len<0 || (size_t)len>=sizeof(headers))goto done;
    s.phase=XZ_WS_QUEUE;
    s.incoming=xQueueCreate(128,sizeof(packet_t *));
    if(!s.incoming){rc=ESP_ERR_NO_MEM;goto done;}
    s.phase=XZ_WS_INIT;
    s.client=esp_websocket_client_init(&config);
    if(!s.client)goto done;
    s.phase=XZ_WS_REGISTER;
    rc=esp_websocket_register_events(s.client,WEBSOCKET_EVENT_ANY,event,&s);
    if(rc!=ESP_OK)goto done;
    s.phase=XZ_WS_START;
    if(!dev->active() || esp_timer_get_time()>=deadline)goto done;
    rc=esp_websocket_client_start(s.client);
    if(rc!=ESP_OK)goto done;
    started=true;
    ok=conversation(&s,pcm,n,capacity,deadline,live_capture);
done:
    if(pcm)vl_voice_stage(VL_STEP_CLOSE);
    if(started)esp_websocket_client_stop(s.client);
    if(s.client)esp_websocket_client_destroy(s.client);
    for(size_t i=0;i<sizeof(headers);i++)((volatile char *)headers)[i]=0;
    if(s.incoming){
        packet_t *p=NULL;
        while(xQueueReceive(s.incoming,&p,0))dispose_packet(p);
        dispose_packet(s.partial);
        vQueueDelete(s.incoming);
    }
    // The typed DISCONNECTED event may follow ERROR. After the client joins,
    // the worker owns the numbers; don't let retry overwrite attempt one.
    if(ok){dev->issue=VL_CHAT_OK;return XZ_ATTEMPT_OK;}
    if(atomic_load(&s.rejected))dev->issue=VL_CHAT_AUTH;
    const bool active=dev->active();
    const bool wifi=active && vl_wifi_ready();
    const bool retry=pcm && attempt==1 && wifi && wss_preconnect_retry(&s) &&
        deadline-esp_timer_get_time()>=XZ_WS_RETRY_MIN_US+XZ_WS_BACKOFF_MS*1000;
    const uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    ESP_LOGW("vl.wss","Wss result attempt=%u probe=%u phase=%u issue=%u rc=%d event=%u type=%u esp=%d tls=%d flags=%u http=%d errno=%d close=%d active=%u wifi=%u retry=%u ms=%u internal=%u largest=%u",
             s.attempt,(unsigned)s.probe,(unsigned)s.phase,(unsigned)dev->issue,(int)rc,s.failure.event,
             s.failure.kind,s.failure.esp,s.failure.tls,(unsigned)s.failure.flags,s.failure.http,
             s.failure.sock,s.failure.close,(unsigned)active,(unsigned)wifi,(unsigned)retry,
             elapsed_ms(s.began),(unsigned)heap_caps_get_free_size(caps),
             (unsigned)heap_caps_get_largest_free_block(caps));
    return retry?XZ_ATTEMPT_RETRY:XZ_ATTEMPT_FAILED;
}

bool xz_stream(xz_device_t *dev,int16_t *pcm,size_t samples,size_t capacity)
{
    if(!dev || !dev->active || !dev->active() || !xz_official_wss(dev->cfg.url))return false;
    // IDF's upgrade error path can print the entire Authorization header.
    esp_log_level_set("transport_ws",ESP_LOG_NONE);
    const int64_t deadline=esp_timer_get_time()+XZ_WS_TOTAL_US;
    ws_attempt_t result=stream_attempt(dev,pcm,samples,capacity,1,deadline,false);
    if(result==XZ_ATTEMPT_RETRY){
        const int64_t next=esp_timer_get_time()+XZ_WS_BACKOFF_MS*1000;
        while(dev->active() && esp_timer_get_time()<next)vTaskDelay(pdMS_TO_TICKS(40));
        // Explicit capture is already closed. Retry only setup before any WSS
        // upgrade or hello: never repeat speech, re-bind or open the mic here.
        if(dev->active() && vl_wifi_ready() && deadline-esp_timer_get_time()>=XZ_WS_RETRY_MIN_US)
            result=stream_attempt(dev,pcm,samples,capacity,2,deadline,false);
    }
    return result==XZ_ATTEMPT_OK;
}

#ifdef ESP_PLATFORM
bool xz_stream_live(xz_device_t *dev,int16_t *pcm,size_t capacity)
{
    if(!dev || !dev->active || !dev->active() || !xz_official_wss(dev->cfg.url) ||
       !pcm || capacity<VL_MIN_SAMPLES)return false;
    esp_log_level_set("transport_ws",ESP_LOG_NONE);
    if(!live_spawn(dev,pcm,capacity,true)){
        dev->issue=VL_CHAT_MIC;
        return false;
    }
    const int64_t deadline=esp_timer_get_time()+XZ_WS_TOTAL_US;
    ws_attempt_t result=stream_attempt(dev,pcm,capacity,capacity,1,deadline,true);
    if(result==XZ_ATTEMPT_RETRY){
        const int64_t next=esp_timer_get_time()+XZ_WS_BACKOFF_MS*1000;
        while(dev->active() && esp_timer_get_time()<next)vTaskDelay(pdMS_TO_TICKS(40));
        if(dev->active() && vl_wifi_ready() && deadline-esp_timer_get_time()>=XZ_WS_RETRY_MIN_US)
            result=stream_attempt(dev,pcm,capacity,capacity,2,deadline,true);
    }
    // Connection failure or leaving the app cancels an in-flight capture.
    if(live.task){
        if(!atomic_load_explicit(&live.ended,memory_order_acquire))
            atomic_store(&live.abort,true);
        live_join();
    }
    int outcome=atomic_load_explicit(&live.result,memory_order_acquire);
    if(outcome<0 && dev->active && dev->active()){
        dev->issue=VL_CHAT_MIC;
    }
    return result==XZ_ATTEMPT_OK;
}
#endif
