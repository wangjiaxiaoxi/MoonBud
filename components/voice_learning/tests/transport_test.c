/* Feed fragmented, synthetic WS events through the production transport.
 * Codec adapters verify framing, but do not implement Opus or use hardware. */
#include <assert.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include "esp_tls_errors.h"
#define VL_TEST_DIAG 1
#define XZ_TEST_WSS_TRACE 1
#ifdef XZ_TEST_BASELINE
#include "../../../.sdk/check/pre-024-transport/components/voice_learning/xz_transport.c"
#else
#include "../xz_transport.c"
#endif
static vl_voice_step_t trace[128];
static unsigned trace_count;
static bool margin=true;
void vl_voice_stage(vl_voice_step_t step){
    assert(trace_count<sizeof trace/sizeof trace[0]);
    trace[trace_count++]=step;
}
bool vl_codec_margin(void){return margin;}

typedef enum {
    NORMAL,NO_HELLO,REJECT,SILENT,BROKEN,TEMP_DNS,TEMP_RESET,TEMP_TWICE,RATE,CERT,
    NO_DETAIL,LOST_WIFI,VERY_LATE,CANCEL_WAIT,LATE_HELLO,AFTER_CONNECT,CLOSED,START_FAIL,
    LEAVE_CONNECT,LEAVE_HELLO,LEAVE_REPLY,LEAVE_SPEAK,NO_CAPTIONS,LOST_STOP,LATE_AUDIO,SLOW_FIRST,LONG_REPLY,
    PREVIOUS_REPLY,EARLY_STOP,SENTENCE_ONLY,RAW_AUDIO,BLANK_FIRST,BLANK_NEXT,BLANK_TWICE,BLANK_REASK,BLANK_RECOVERY
} test_mode_t;
static test_mode_t mode;
static int64_t ticks,cancel_at,send_at,next_audio_at;
static int64_t upload_at;
static int audio_to_deliver;
static int starts,stops,packets,written,connections,speaking,version,hellos;
static unsigned phase_turns,phase_connects,drained,errors,reply_end,reply_end_ms;
static vl_status_t last_status;
static void deliver_scheduled(void);
static int live_queue,live_client,dead_clients,io_timeout[4];
static bool wifi,connected,disconnect_pending;
static esp_websocket_event_data_t disconnect_note;
static void *session;
static ws_callback_t handler;
typedef struct {
    unsigned attempt,probe,phase,issue,event,type,flags,wifi,retry;
    int esp,tls,http,sock;
} observation_t;
static observation_t fail_log[8];
static unsigned fail_count,socket_times,ready_times,reply_times[5],user_captions,ai_captions;
void test_wss_log(const char *tag,const char *fmt,...)
{
    assert(!strcmp(tag,"vl.wss"));
    char line[480];
    va_list ap;
    va_start(ap,fmt);
    const int n=vsnprintf(line,sizeof(line),fmt,ap);
    va_end(ap);
    assert(n>0 && (size_t)n<sizeof(line) && !strstr(line,"fixture") &&
           !strstr(line,"Authorization") && !strstr(line,"tenclass"));
    if(!strncmp(line,"Wss result ",11)){
        assert(fail_count<sizeof(fail_log)/sizeof(*fail_log));
        observation_t *r=&fail_log[fail_count++];
        unsigned active,ms,internal,largest;
        int rc,close;
        assert(sscanf(line,"Wss result attempt=%u probe=%u phase=%u issue=%u rc=%d event=%u type=%u esp=%d tls=%d flags=%u http=%d errno=%d close=%d active=%u wifi=%u retry=%u ms=%u internal=%u largest=%u",
                      &r->attempt,&r->probe,&r->phase,&r->issue,&rc,&r->event,&r->type,&r->esp,&r->tls,
                      &r->flags,&r->http,&r->sock,&close,&active,&r->wifi,&r->retry,&ms,&internal,&largest)==19);
        assert(largest==45056 && internal==65100);
    }else if(!strncmp(line,"Wss time ",9)){
        unsigned attempt,probe,phase,ms;
        assert(sscanf(line,"Wss time attempt=%u probe=%u phase=%u ms=%u",&attempt,&probe,&phase,&ms)==4 &&
               attempt>=1 && attempt<=2 && probe<=1 && phase>=1 && phase<=3 && ms<=12000);
        socket_times+=phase==2;ready_times+=phase==3;
    }else if(!strncmp(line,"Upload ",7)){
        unsigned turn,duration,ms;
        assert(sscanf(line,"Upload turn=%u audio_ms=%u ms=%u",&turn,&duration,&ms)==3);
        assert(turn && duration>=200 && duration<=20000);
    }else if(!strncmp(line,"Reply result ",13)){
        unsigned turn,audio,stop;
        assert(sscanf(line,"Reply result turn=%u end=%u ms=%u audio=%u stop=%u",
                      &turn,&reply_end,&reply_end_ms,&audio,&stop)==5 &&
               turn>=1 && reply_end && reply_end<=6 && audio<=1 && stop<=1);
    }else{
        unsigned turn,phase,ms;
        assert(sscanf(line,"Reply time turn=%u phase=%u ms=%u",&turn,&phase,&ms)==3 &&
               turn>=1 && phase>=1 && phase<=4 && ms<=180000);
        assert(phase==1?ms==0:ms>0);
        ++reply_times[phase];
    }
}
size_t heap_caps_get_free_size(unsigned caps){assert(caps==6);return 65100;}
size_t heap_caps_get_largest_free_block(unsigned caps){assert(caps==6);return 45056;}
bool vl_wifi_ready(void){return wifi;}

int64_t esp_timer_get_time(void){return ticks;}
void vTaskDelay(int ms){ticks+=1000LL*ms;}
QueueHandle_t xQueueCreate(size_t count,size_t size)
{
    assert(count==128 && size==sizeof(void *) && !live_queue && !live_client);
    live_queue=1;
    return calloc(1,sizeof(struct {void *slots[128];unsigned count;}));
}
int xQueueSend(QueueHandle_t q,void *value,int timeout)
{
    (void)timeout;
    assert(q->count<128);
    memcpy(&q->slots[q->count++],value,sizeof(void *));
    return 1;
}
int xQueueReceive(QueueHandle_t q,void *value,int timeout)
{
    if(!q->count){
        vTaskDelay(timeout);
        if(timeout)deliver_scheduled();
        if(!q->count)return 0;
    }
    ticks+=18000;
    memcpy(value,q->slots,sizeof(void *));
    memmove(q->slots,q->slots+1,--q->count*sizeof(void *));
    return 1;
}
void vQueueDelete(QueueHandle_t q){assert(live_queue && !live_client && !q->count);live_queue=0;free(q);}
void *esp_websocket_client_init(const esp_websocket_client_config_t *cfg)
{
    assert(xz_official_wss(cfg->uri) && cfg->disable_auto_reconnect && cfg->crt_bundle_attach);
    assert(strstr(cfg->headers,"Authorization: Bearer fixture\r\n"));
    assert(!live_client && live_queue && !disconnect_pending && connections<50);
    if(connections<4)io_timeout[connections]=cfg->network_timeout_ms;
    live_client=1;connected=false;connections++;
    return &connections;
}
int esp_websocket_register_events(void *client,int id,ws_callback_t cb,void *ctx)
{
    assert(client && id==WEBSOCKET_EVENT_ANY);session=ctx;handler=cb;return ESP_OK;
}
static void connection_failure(int esp,int tls,unsigned flags,int http,int sock)
{
    assert(!disconnect_pending);
    disconnect_note=(esp_websocket_event_data_t){.error_handle={
        .error_type=WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT,.esp_ws_handshake_status_code=http,
        .esp_tls_last_esp_err=esp,.esp_tls_stack_err=tls,.esp_tls_cert_verify_flags=flags,
        .esp_transport_sock_errno=sock}};
    disconnect_pending=true;
    const esp_websocket_event_data_t first={.error_handle={
        .error_type=WEBSOCKET_ERROR_TYPE_NONE,.esp_ws_handshake_status_code=http,
        /* Real 1.8.0 doesn't initialize these for untyped ERROR. */
        .esp_tls_last_esp_err=999,.esp_tls_stack_err=999,.esp_tls_cert_verify_flags=999,
        .esp_transport_sock_errno=999}};
    handler(session,NULL,WEBSOCKET_EVENT_ERROR,(void *)&first);
}
int esp_websocket_client_start(void *client)
{
    assert(client && live_client);
    esp_websocket_event_data_t ev={0};
    switch(mode){
        case REJECT:connection_failure(0,0,0,401,0);return ESP_OK;
        case RATE:connection_failure(0,0,0,429,0);return ESP_OK;
        case CERT:connection_failure(ESP_ERR_MBEDTLS_SSL_HANDSHAKE_FAILED,998,8,0,ETIMEDOUT);return ESP_OK;
        case NO_DETAIL:connection_failure(0,0,0,0,0);return ESP_OK;
        case LOST_WIFI:wifi=false;connection_failure(ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT,0,0,0,0);return ESP_OK;
        case VERY_LATE:ticks+=10100000;connection_failure(ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT,0,0,0,0);return ESP_OK;
        case CANCEL_WAIT:connection_failure(ESP_ERR_ESP_TLS_CONNECTION_TIMEOUT,0,0,0,0);return ESP_OK;
        case CLOSED:ev.close_status_code=1013;handler(session,NULL,WEBSOCKET_EVENT_CLOSED,&ev);return ESP_OK;
        case START_FAIL:return ESP_ERR_NO_MEM;
        case TEMP_TWICE:
            if(connections==1)connection_failure(ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME,0,0,0,0);
            else connection_failure(ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST,0,0,0,ECONNRESET);
            return ESP_OK;
        case TEMP_DNS:
        case TEMP_RESET:
        case LATE_HELLO:
            if(connections==1){
                if(mode==LATE_HELLO)ticks+=7240000;
                if(mode==TEMP_RESET)connection_failure(ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST,0,0,0,ECONNRESET);
                else connection_failure(ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME,0,0,0,0);
                return ESP_OK;
            }
            break;
        default:break;
    }
    ticks+=120000;
    connected=true;
    if(mode==LEAVE_CONNECT)cancel_at=ticks;
    handler(session,NULL,WEBSOCKET_EVENT_CONNECTED,&ev);
    return ESP_OK;
}
static void incoming(int op,const void *bytes,int len)
{
    esp_websocket_event_data_t ev={.op_code=op,.payload_len=len,.data_ptr=bytes,.data_len=len/2,.fin=true};
    handler(session,NULL,WEBSOCKET_EVENT_DATA,&ev);
    ev.payload_offset=ev.data_len;ev.data_ptr+=ev.data_len;ev.data_len=len-ev.payload_offset;
    handler(session,NULL,WEBSOCKET_EVENT_DATA,&ev);
}
static void msg(const char *json){incoming(1,json,(int)strlen(json));}
static void incoming_audio(void)
{
    uint8_t audio[20];
    size_t n=xz_header(version,audio,4);
    memset(audio+n,7,4);
    incoming(2,audio,(int)n+4);
}
static void deliver_scheduled(void)
{
    if(audio_to_deliver && ticks>=next_audio_at){
        incoming_audio();
        if(--audio_to_deliver==0)msg("{\"type\":\"tts\",\"state\":\"stop\"}");
        else next_audio_at=ticks+7250000;
    }
}
int esp_websocket_client_send_text(void *client,const char *text,int length,int timeout)
{
    assert(client && timeout>0 && length==(int)strlen(text));
    if(strstr(text,"\"type\":\"hello\"")){
        assert(connected);
        hellos++;
        if(mode==AFTER_CONNECT){
            connection_failure(ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST,0,0,0,ECONNRESET);return -1;
        }
        if(mode==LATE_HELLO){ticks=12000000;return length;}
        if(mode==LEAVE_HELLO)cancel_at=ticks+5000;
        if(mode!=NO_HELLO)msg("{\"type\":\"hello\",\"session_id\":\"fixture\",\"transport\":\"websocket\",\"audio_params\":{\"format\":\"opus\",\"sample_rate\":24000}}");

    }else{
        assert(strstr(text,"\"session_id\":\"fixture\"") && strstr(text,"\"type\":\"listen\""));
        if(strstr(text,"\"state\":\"start\"")){
            assert(strstr(text,"\"mode\":\"manual\"") && starts==stops);
            starts++;upload_at=ticks;
            if(mode==PREVIOUS_REPLY && starts==2){
                incoming_audio();
                msg("{\"type\":\"tts\",\"state\":\"stop\"}");
            }
        }else{
            assert(strstr(text,"\"state\":\"stop\"") && starts==stops+1);
            stops++;send_at=ticks;
            if(mode==BLANK_FIRST || ((mode==BLANK_NEXT || mode==BLANK_REASK) && stops==2) || (mode==BLANK_TWICE && stops>=2) || mode==BLANK_RECOVERY){
                msg("{\"type\":\"stt\",\"text\":\"  \"}");
                msg("{\"type\":\"tts\",\"state\":\"stop\"}");
                if(mode!=BLANK_RECOVERY)return length;
            }
            if(mode==RAW_AUDIO){
                if(stops>1)msg("{\"type\":\"stt\",\"text\":\"fixture-private\"}");
                incoming_audio();
                msg("{\"type\":\"tts\",\"state\":\"stop\"}");
            }else if(mode!=SILENT){
                if(mode!=NO_CAPTIONS){
                    msg("{\"type\":\"stt\",\"text\":\"fixture-private\",\"session_id\":\"fixture\"}");
                    msg("{\"type\":\"stt\",\"text\":\"fixture-private-again\",\"session_id\":\"fixture\"}");
                }
                msg("{\"type\":\"llm\",\"emotion\":\"happy\",\"text\":\"fixture-unused-llm-text\"}");
                if(mode==EARLY_STOP)msg("{\"type\":\"tts\",\"state\":\"stop\"}");
                if(mode!=SENTENCE_ONLY)msg("{\"type\":\"tts\",\"state\":\"start\"}");
                if(mode!=NO_CAPTIONS)msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"fixture-answer\"}");
                if(mode==LEAVE_REPLY)cancel_at=ticks+5000;
                if(mode==SLOW_FIRST){audio_to_deliver=1;next_audio_at=ticks+36500000;}
                else {
                    incoming_audio();
                    if(mode==LONG_REPLY){audio_to_deliver=9;next_audio_at=ticks+7250000;}
                    else if(mode!=LOST_STOP && mode!=LATE_AUDIO)msg("{\"type\":\"tts\",\"state\":\"stop\"}");
                }
            }
        }
    }
    return length;
}
int esp_websocket_client_send_bin(void *client,const char *bytes,int length,int timeout)
{
    uint8_t *p=(uint8_t *)bytes;size_t n=(size_t)length;
    assert(client && timeout && starts>stops && xz_unframe(version,&p,&n) && n==4 && *p==7);
    packets++;return length;
}
void esp_websocket_client_stop(void *client)
{
    assert(client && live_client);
    connected=false;
    if(mode==LATE_AUDIO){
        incoming_audio();
        msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"fixture-never-printed\"}");
        msg("{\"type\":\"tts\",\"state\":\"stop\"}");
    }
    if(disconnect_pending){
        handler(session,NULL,WEBSOCKET_EVENT_DISCONNECTED,&disconnect_note);
        /* A late second event has already-consumed SDK numbers. */
        esp_websocket_event_data_t cleared={.error_handle={.error_type=WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT}};
        handler(session,NULL,WEBSOCKET_EVENT_DISCONNECTED,&cleared);
        disconnect_pending=false;
    }
}
void esp_websocket_client_destroy(void *client)
{
    assert(client && live_client && !connected && !disconnect_pending);
    live_client=0;dead_clients++;
}
esp_audio_err_t vl_enc_open(esp_opus_enc_config_t *cfg,void **handle)
{
    assert(cfg && cfg->sample_rate==16000);
    *handle=&packets;return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t vl_enc_sizes(void *h,int *in,int *out)
{
    assert(h);*in=1920;*out=1920;return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t vl_encode(void *h,esp_audio_enc_in_frame_t *in,esp_audio_enc_out_frame_t *out)
{
    assert(h && in->len==1920 && out->len>=1920);
    memset(out->buffer,7,4);out->encoded_bytes=4;return ESP_AUDIO_ERR_OK;
}
void vl_enc_close(void *h){assert(h);}
esp_audio_err_t vl_dec_open(esp_opus_dec_cfg_t *cfg,void **handle)
{
    assert(cfg && cfg->sample_rate==16000);*handle=&written;return ESP_AUDIO_ERR_OK;
}
esp_audio_err_t vl_decode(void *h,esp_audio_dec_in_raw_t *in,esp_audio_dec_out_frame_t *out,esp_audio_dec_info_t *info)
{
    assert(h && in->len==4 && in->buffer[0]==7 && info && out->len>=1920);
    if(mode==BROKEN)return ESP_AUDIO_ERR_FAIL;
    memset(out->buffer,1,1920);out->decoded_size=1920;return ESP_AUDIO_ERR_OK;
}
void vl_dec_close(void *h){assert(h);}
static bool active(void){return cancel_at<0 || ticks<cancel_at;}
static void status(vl_status_t s)
{
    assert(active());last_status=s;
    if(s==VL_SPEAKING)++speaking;
    else if(s==VL_CONNECTING)++phase_connects;
    else if(s==VL_THINKING)++phase_turns;
    else {assert(s==VL_ERROR);++errors;}
}
static void drain(void)
{
    assert(active() && last_status==VL_SPEAKING && written>0);
    drained++;vTaskDelay(90);
}
static int output(const int16_t *audio,size_t n)
{
    assert(active() && audio[0]==257 && n<=256);
    written+=n;
    if(mode==LEAVE_SPEAK)cancel_at=ticks;
    return (int)n;
}
static void test_caption(bool user,const char *text)
{
    assert(active() && starts && stops);
    if(user){assert(!strcmp(text,"fixture-private") || !strcmp(text,"fixture-private-again"));user_captions++;}
    else{assert(!strcmp(text,"fixture-answer"));ai_captions++;}
}
static int follow(int16_t *pcm,size_t cap,bool (*live)(void *),void *ctx,bool first)
{
    assert(pcm && (cap==VL_MAX_SAMPLES || cap==VL_DIALOG_SAMPLES) && live(ctx) && !first);
    if((mode==BLANK_NEXT || mode==BLANK_TWICE || mode==BLANK_REASK) && stops>=2){
        assert(drained==(unsigned)stops-1 && stops<=3);
        return stops==2 && mode!=BLANK_NEXT?VL_MIN_SAMPLES:0;
    }
    assert(drained==(unsigned)stops);
    if(mode==PREVIOUS_REPLY && stops==1){
        // These arrive while listening for the next question on the SAME socket.
        incoming_audio();
        msg("{\"type\":\"tts\",\"state\":\"stop\"}");
        msg("{\"type\":\"stt\",\"text\":\"expired\"}");
        msg("{\"type\":\"tts\",\"state\":\"start\"}");
        msg("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"expired\"}");
        incoming_audio();
        msg("{\"type\":\"tts\",\"state\":\"stop\"}");
    }
    return mode!=SLOW_FIRST && mode!=LONG_REPLY && stops<2?VL_MIN_SAMPLES:0;
}
static void reset_case(test_mode_t scenario)
{
    assert(!live_client && !live_queue && !disconnect_pending);
    mode=scenario;wifi=true;ticks=send_at=next_audio_at=0;cancel_at=-1;trace_count=0;
    audio_to_deliver=0;phase_turns=phase_connects=drained=errors=reply_end=reply_end_ms=0;
    starts=stops=packets=written=connections=speaking=hellos=dead_clients=0;
    fail_count=socket_times=ready_times=user_captions=ai_captions=0;
    memset(reply_times,0,sizeof(reply_times));
    memset(io_timeout,0,sizeof(io_timeout));
}
int main(void)
{
    vl_io_t io={.speaker_write=output,.followup=follow,.caption=test_caption,.hosted_write=output,
                .hosted_status=status,.hosted_drain=drain};
    xz_device_t d={.active=active,.io=&io};
    strcpy(d.cfg.url,"wss://api.tenclass.net/xiaozhi/v1/");strcpy(d.cfg.token,"fixture");
    static int16_t pcm[VL_DIALOG_SAMPLES];
    for(version=1;version<=3;version++){
        d.cfg.version=version;
        reset_case(NORMAL);
        assert(xz_stream(&d,NULL,0,0) && !starts && !packets && !speaking);
        assert(trace_count==0);
        assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES));
        const vl_voice_step_t wanted[]={
            VL_STEP_STREAM,VL_STEP_HELLO,
            VL_STEP_ENCODE,VL_STEP_SENT,VL_STEP_DECODE,VL_STEP_SPEAKER,VL_STEP_FOLLOWUP,
            VL_STEP_ENCODE,VL_STEP_SENT,VL_STEP_DECODE,VL_STEP_SPEAKER,VL_STEP_FOLLOWUP,
            VL_STEP_CLOSE};
        assert(trace_count==sizeof wanted/sizeof *wanted && !memcmp(trace,wanted,sizeof wanted));
        assert(starts==2 && stops==2 && packets==8 && written==1920 && speaking==2 && connections==2);
#ifndef XZ_TEST_BASELINE
        assert(!fail_count && ready_times==2 && socket_times==2 && hellos==2);
        for(unsigned i=1;i<=4;i++)assert(reply_times[i]==2);
        assert(user_captions==4 && ai_captions==2);
        assert(phase_connects==1 && phase_turns==2 && drained==2 && !errors);
#endif
        margin=false;
        assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_SEND);
        assert(starts==2 && packets==8 && trace[trace_count-2]==VL_STEP_RESOURCE);
        margin=true;
        mode=SILENT;
        assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_REPLY);
        mode=BROKEN;
        assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_PLAY);
        mode=NO_HELLO;
        assert(!xz_stream(&d,NULL,0,0) && d.issue==VL_CHAT_HELLO);
        mode=REJECT;
        assert(!xz_stream(&d,NULL,0,0) && d.issue==VL_CHAT_AUTH);
    }
    d.cfg.version=version=1;
    reset_case(TEMP_DNS);
#ifdef XZ_TEST_BASELINE
    assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_CONNECT);
    assert(connections==1 && dead_clients==1 && !hellos && !starts && !packets);
    puts("REPRO 0.1.23: one pre-upgrade failure closes the voice action before hello or audio");
#else
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_OK);
    assert(connections==2 && dead_clients==2 && hellos==1 && starts==2 && packets==8 && speaking==2 && !live_queue);
    assert(fail_count==1 && fail_log[0].retry && fail_log[0].event==1 &&
           fail_log[0].type==WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT && fail_log[0].phase==XZ_WS_WAIT_SOCKET &&
           fail_log[0].esp==ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME && !fail_log[0].tls && !fail_log[0].flags);
    reset_case(TEMP_RESET);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && connections==2 && hellos==1 && packets==8);
    assert(fail_count==1 && fail_log[0].sock==ECONNRESET && fail_log[0].retry);
    reset_case(TEMP_TWICE);
    assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && connections==2 && dead_clients==2 && !hellos && !packets);
    assert(fail_count==2 && fail_log[0].retry && !fail_log[1].retry &&
           fail_log[0].attempt==1 && fail_log[1].attempt==2 &&
           fail_log[0].esp==ESP_ERR_ESP_TLS_CANNOT_RESOLVE_HOSTNAME &&
           fail_log[1].esp==ESP_ERR_ESP_TLS_FAILED_CONNECT_TO_HOST);
    const test_mode_t single[]={REJECT,RATE,CERT,NO_DETAIL,LOST_WIFI,VERY_LATE,CANCEL_WAIT,AFTER_CONNECT,CLOSED,START_FAIL};
    for(size_t i=0;i<sizeof(single)/sizeof(*single);i++){
        reset_case(single[i]);
        if(mode==CANCEL_WAIT)cancel_at=80000;
        assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && connections==1 &&
               dead_clients==1 && fail_count==1 && !packets && !starts);
        assert(hellos==(mode==AFTER_CONNECT));
        assert(fail_log[0].retry==(mode==CANCEL_WAIT));
        if(mode==REJECT)assert(d.issue==VL_CHAT_AUTH && fail_log[0].http==401);
        if(mode==RATE)assert(d.issue==VL_CHAT_CONNECT && fail_log[0].http==429);
        if(mode==CERT)assert(fail_log[0].tls==998 && fail_log[0].flags==8);
        if(mode==LOST_WIFI)assert(!fail_log[0].wifi);
        if(mode==AFTER_CONNECT)assert(d.issue==VL_CHAT_HELLO);
    }
    reset_case(TEMP_DNS);
    assert(!xz_stream(&d,NULL,0,0) && connections==1 && !hellos && !packets && fail_count==1 &&
           fail_log[0].probe && !fail_log[0].retry);
    reset_case(LATE_HELLO);
    assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && connections==2 &&
           io_timeout[0]==6000 && io_timeout[1]>2000 && io_timeout[1]<6000 &&
           d.issue==VL_CHAT_HELLO && hellos==1 && !ready_times && !packets &&
           ticks<=12000000);
    for(test_mode_t step=LEAVE_CONNECT;step<=LEAVE_SPEAK;step++){
        reset_case(step);
        assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && connections==1 && dead_clients==1);
        assert(hellos==(step!=LEAVE_CONNECT) && !live_client && !live_queue);
        if(step<LEAVE_REPLY)assert(!packets && !written && !ai_captions && !user_captions);
        else if(step==LEAVE_REPLY)assert(packets==4 && !written && !ai_captions && !user_captions);
        else assert(packets==4 && written==VL_FRAME && ai_captions==1 && user_captions==2);
        reset_case(NORMAL);
        assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) &&
               connections==1 && speaking==2 && user_captions==4 && ai_captions==2);
    }
    reset_case(SLOW_FIRST);
    assert(xz_stream(&d,pcm,VL_DIALOG_SAMPLES,VL_DIALOG_SAMPLES));
    assert(packets==334 && send_at==upload_at);
    puts("PASS 20s utterance, 334 frames, no artificial inter-frame upload delay");
    reset_case(NO_CAPTIONS);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && speaking==2 &&
           !ai_captions && !user_captions && !reply_times[2]);
    reset_case(SILENT);
    assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) &&
           ticks-send_at>=18000000 && ticks-send_at<18100000 &&
           d.issue==VL_CHAT_REPLY && reply_end==1 && errors==1 && !written);
    for(test_mode_t step=LOST_STOP;step<=LATE_AUDIO;step++){
        reset_case(step);
        assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && connections==1 &&
               written==960 && reply_end==2 && reply_end_ms>=8000 && reply_end_ms<8200 &&
               d.issue==VL_CHAT_PARTIAL && !drained && errors==1 && last_status==VL_ERROR &&
               user_captions==2 && ai_captions==1);
    }
    reset_case(SLOW_FIRST);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && drained==1 &&
           ticks-send_at>36500000 && written==960 && speaking==1 && !errors);
    reset_case(LONG_REPLY);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && drained==1 &&
           ticks-send_at>65000000 && written==9600 && speaking==1 && !errors && !reply_end);
    puts("PASS no first audio 18s, missing stop after 8s inactivity, late audio dropped, ~36.5s first audio and healthy 65s+ reply preserved");
    reset_case(RAW_AUDIO);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && speaking==2 &&
           written==1920 && user_captions==1 && !ai_captions && drained==2 && !errors);
    reset_case(BLANK_FIRST);
    assert(!xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_UNCLEAR &&
           !written && errors==1 && starts==1 && ticks-send_at>=1500000 && ticks-send_at<1700000);
    reset_case(BLANK_NEXT);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_OK &&
           !errors && starts==2 && stops==2 && drained==1 && written==960);
    reset_case(BLANK_TWICE);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && d.issue==VL_CHAT_OK &&
           !errors && starts==3 && stops==3 && drained==1 && written==960);
    reset_case(BLANK_REASK);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && !errors && connections==1 &&
           starts==3 && stops==3 && drained==2 && written==1920);
    puts("PASS one fresh follow-up after empty STT, bounded retry and same-session recovery");
    reset_case(BLANK_RECOVERY);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES) && !errors && written==1920);
    puts("PASS audio without TTS events, empty first/follow-up transcript and early empty stop recovery");
    for(test_mode_t m=EARLY_STOP;m<=SENTENCE_ONLY;m++){
        reset_case(m);
        assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES));
        assert(written==1920 && speaking==2 && drained==2 && !errors);
    }
    puts("PASS two turns with early stop or sentence-only start");
    reset_case(PREVIOUS_REPLY);
    assert(xz_stream(&d,pcm,VL_MIN_SAMPLES,VL_MAX_SAMPLES));
    assert(starts==2 && stops==2 && connections==1 && written==1920 && speaking==2);
    assert(user_captions==4 && ai_captions==2 && drained==2 && !errors);
    puts("PASS previous reply audio, duplicate stop and captions isolated between two turns");
    puts("PASS late upgrade/hello, STT/TTS and speaking cancellation; fresh reentry, typed-only captions, real audio without text");
    puts("PASS low-risk WSS retry: DNS/reset once before upgrade; SDK first typed errors and lifecycle preserved; no replay, cert/auth/rate/Wi-Fi/cancel/probe/time budget; numeric timings");
#endif
    puts("PASS production WS loop v1/v2/v3: probe, split packets, 2 replies, playback, timeout, decoder error, HTTP 401");
}
