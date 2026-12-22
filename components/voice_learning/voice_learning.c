#include "voice_learning.h"
#include "vl_voice_diag.h"
#include "vl_codec_lifecycle.h"
#include "game_audio.h"
#include "assets/study_prefix_offsets.h"
#include "vl_net_model.h"
#include "vl_net_profile.h"
#include "vl_wifi_scan.h"
#include "xiaozhi.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_system.h"
// Keep only numeric diagnostics across warm resets. USB inspection itself
// resets the chip, so retain the last abnormal reset independently.
static RTC_NOINIT_ATTR volatile uint32_t last_fault[2];
static RTC_NOINIT_ATTR volatile uint32_t stage_word[2];
void vl_voice_boot(void)
{
    unsigned prior=vl_stage_decode(stage_word[0],stage_word[1]);
    esp_reset_reason_t reason=esp_reset_reason();
    if(reason==ESP_RST_POWERON)last_fault[0]=last_fault[1]=0;
    if(reason==ESP_RST_PANIC || reason==ESP_RST_INT_WDT || reason==ESP_RST_TASK_WDT ||
       reason==ESP_RST_WDT || reason==ESP_RST_BROWNOUT){
        uint32_t word=0x4d420000u|((unsigned)reason<<8)|prior;
        last_fault[0]=word;last_fault[1]=~word;
    }
    uint32_t fault=last_fault[0];
    if((fault>>16)==0x4d42u && last_fault[1]==~fault)
        ESP_LOGW("vl.trace","Prior fault reset=%u voice_step=%u",(unsigned)((fault>>8)&255),(unsigned)(fault&255));
    stage_word[0]=stage_word[1]=0;
    ESP_LOGI("vl.trace","Boot reset=%u voice_step=%u",(unsigned)esp_reset_reason(),prior);
}
void vl_voice_stage(vl_voice_step_t step)
{
    uint32_t word=vl_stage_word(step);
    stage_word[0]=word;
    stage_word[1]=~word;
    ESP_LOGI("vl.trace","Voice step=%u stack_free=%u internal=%u largest=%u",(unsigned)step,
             (unsigned)uxTaskGetStackHighWaterMark(NULL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
}
#endif

#ifndef ESP_PLATFORM
extern const uint8_t vl_bank[] asm("_binary_voicebank_bin_start");
extern const uint8_t vl_bank_end[] asm("_binary_voicebank_bin_end");
extern const uint8_t vl_prefix[] asm("_binary_prefix_ima_bin_start");
extern const uint8_t vl_prefix_end[] asm("_binary_prefix_ima_bin_end");
_Static_assert(sizeof(vl_prefix_offsets)/sizeof(vl_prefix_offsets[0])==VL_CARD_COUNT+1,"first glyph per legacy ID");
#endif

typedef enum { NONE, PTT, DIALOG, NEXT, REPEAT, SELECT_CARD, LOCAL_GAME, LOCAL_STUDY, CANCEL } event_t;
typedef struct { event_t kind; uint8_t card; uint32_t generation; } command_t;
typedef struct {
    char ssid[VL_WIFI_SSID_BYTES+1],password[VL_WIFI_PASS_BYTES+1];
} vl_queued_join_t;
#ifdef ESP_PLATFORM
#include "vl_saved_wifi.h"
static vl_queued_join_t candidate;
static bool candidate_tf;
#endif
static struct {
    TaskHandle_t worker;
    vl_io_t io;
    command_t pending;
    uint32_t active_generation;
    bool busy;
    bool down;
    vl_scope_t scope;
    vl_net_event_t net_event;
    vl_net_info_t net_status;
    uint8_t bind_origin;
    bool net_busy,binding,initialized,scan_requested,touch_owned;
    bool restore_due;
    vl_scan_info_t scan;
    vl_queued_join_t join;
} state;
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static vl_net_model_t system_net={.retry=vl_wifi_retry};    /* worker-owned; published status never contains credentials. */

size_t vl_card_count(void) { return VL_CARD_COUNT; }
bool vl_get_card(size_t i, const char **glyph, const char **pinyin)
{
    if (i >= VL_CARD_COUNT) return false;
    if (glyph) *glyph = vl_cards[i].glyph;
    if (pinyin) *pinyin = vl_cards[i].pinyin;
    return true;
}

static bool current(void)
{
    taskENTER_CRITICAL(&mux);
    bool same = state.pending.generation == state.active_generation;
    taskEXIT_CRITICAL(&mux);
    return same;
}

static bool capturing(void)
{
    taskENTER_CRITICAL(&mux);
    bool on = state.scope==VL_SCOPE_AI && state.down && state.pending.generation == state.active_generation;
    taskEXIT_CRITICAL(&mux);
    return on;
}

bool vl_ptt_active(void){return capturing();}
bool vl_ai_current(void)
{
    taskENTER_CRITICAL(&mux);
    bool on=state.scope==VL_SCOPE_AI && state.busy &&
            state.pending.generation==state.active_generation;
    taskEXIT_CRITICAL(&mux);
    return on;
}
void vl_capture_progress(size_t samples)
{
#ifdef ESP_PLATFORM
    xz_live_progress(samples);
#else
    (void)samples;
#endif
}

static void report(vl_status_t status)
{
    if (state.io.status) state.io.status(status);
}

static bool allowed(vl_scope_t scope,event_t event)
{
    if(event==CANCEL)return true;
    if(scope==VL_SCOPE_GAME)return event==LOCAL_GAME;
    if(scope==VL_SCOPE_STUDY)return event==LOCAL_STUDY;
    return scope==VL_SCOPE_AI && (event==PTT || event==DIALOG);
}

/* Latest event wins. Button-up only clears a level; a full command queue
   can never lose the stop edge or create a latent microphone activation. */
static void submit(event_t event, uint8_t card)
{
    taskENTER_CRITICAL(&mux);
    TaskHandle_t t = state.worker;
    if (!t || (event == PTT && state.down) || !allowed(state.scope,event)) {
        taskEXIT_CRITICAL(&mux);
        return;
    }
    state.restore_due=false;
    state.down = (event == PTT);
    state.pending = (command_t){event, card, state.pending.generation+1};
    taskEXIT_CRITICAL(&mux);
    xTaskNotifyGive(t);
}

void vl_ptt(bool pressed)
{
    if (pressed) { submit(PTT, 0); return; }
    taskENTER_CRITICAL(&mux);
    state.down = false;
    taskEXIT_CRITICAL(&mux);
}

void vl_dialog(void) { submit(DIALOG,0); }
void vl_next(void) { submit(NEXT,0); }
void vl_repeat(void) { submit(REPEAT,0); }
void vl_select(size_t index) { if (index < VL_CARD_COUNT) submit(SELECT_CARD,(uint8_t)index); }
void vl_cancel(void) { submit(CANCEL,0); }

/* Mutable setup state only. The password never enters the renderer, state
 * snapshots, logs, settings NVS, or an outgoing service request. */
static void clear_scan_locked(void)
{
    uint32_t next=state.scan.generation+1;
    memset(&state.scan,0,sizeof(state.scan));
    state.scan.generation=next?next:1;
    state.scan_requested=false;
}
static bool leave_touch_locked(void)
{
    if(!state.touch_owned)return false;
    state.touch_owned=false;
    vl_secret_clear(&state.join,sizeof(state.join));
    if(state.net_event==VL_NET_JOIN)state.net_event=VL_NET_NONE;
    else if(state.net_busy || state.net_status.wifi==VL_WIFI_STARTING ||
            state.net_status.wifi==VL_WIFI_UP || state.net_status.wifi==VL_WIFI_STOP_FAILED)
        state.net_event=VL_NET_DISCONNECT;
    state.down=false;
    state.pending=(command_t){CANCEL,0,state.pending.generation+1};
    return true;
}
bool vl_net_scan_start(void)
{
    taskENTER_CRITICAL(&mux);
    vl_net_info_t info=state.net_status;
    info.pending=state.net_busy || state.net_event!=VL_NET_NONE;
    TaskHandle_t t=state.worker;
    bool ok=t && state.scope==VL_SCOPE_SYSTEM && !state.touch_owned &&
            state.scan.status!=VL_SCAN_WAIT && vl_net_allowed(info,VL_NET_CONNECT);
    if(ok){
        clear_scan_locked();
        state.scan.status=VL_SCAN_WAIT;
        state.scan_requested=true;
    }
    taskEXIT_CRITICAL(&mux);
    if(ok)xTaskNotifyGive(t);
    return ok;
}
void vl_net_scan_clear(void)
{
    taskENTER_CRITICAL(&mux);
    bool needed=state.scan_requested || state.scan.status!=VL_SCAN_OFF;
    TaskHandle_t t=state.worker;
    if(needed)clear_scan_locked();
    taskEXIT_CRITICAL(&mux);
    if(t && needed)xTaskNotifyGive(t);
}
vl_scan_info_t vl_net_scan_snapshot(void)
{
    taskENTER_CRITICAL(&mux);
    vl_scan_info_t out=state.scan;
    taskEXIT_CRITICAL(&mux);
    return out;
}
// Results are immutable once published for a generation. Avoid copying
// the entire list onto the main task stack on every frame.
void vl_net_scan_sync(vl_scan_info_t *view)
{
    taskENTER_CRITICAL(&mux);
    if(view->generation!=state.scan.generation || view->status!=state.scan.status)
        *view=state.scan;
    taskEXIT_CRITICAL(&mux);
}
static bool queue_join(uint32_t generation,unsigned pick,const char *name,const char *password)
{
    if(!generation || !vl_password_valid(password))return false;
    taskENTER_CRITICAL(&mux);
    TaskHandle_t t=state.worker;
    vl_net_info_t info=state.net_status;
    info.pending=state.net_busy || state.net_event!=VL_NET_NONE;
    bool valid=name?(state.scan.status==VL_SCAN_READY || state.scan.status==VL_SCAN_FAIL ||
                     state.scan.status==VL_SCAN_TIMEOUT || state.scan.status==VL_SCAN_BUSY):
                    (state.scan.status==VL_SCAN_READY && pick<state.scan.count && pick<VL_SCAN_LIMIT);
    bool ok=t && state.scope==VL_SCOPE_SYSTEM && !state.touch_owned && valid &&
        state.scan.generation==generation && vl_net_allowed(info,VL_NET_JOIN);
    if(ok){
        vl_secret_clear(&state.join,sizeof(state.join));
        if(name)memcpy(state.join.ssid,name,strlen(name));
        else memcpy(state.join.ssid,state.scan.ap[pick].ssid,sizeof(state.join.ssid));
        memcpy(state.join.password,password,strlen(password));
        state.touch_owned=true;
        state.net_event=VL_NET_JOIN;
        state.down=false;
        state.pending=(command_t){CANCEL,0,state.pending.generation+1};
        clear_scan_locked();
    }
    taskEXIT_CRITICAL(&mux);
    if(ok)xTaskNotifyGive(t);
    return ok;
}
bool vl_net_join(uint32_t generation,unsigned pick,const char *password)
{
    return queue_join(generation,pick,NULL,password);
}
bool vl_net_join_named(uint32_t generation,const char *ssid,const char *password)
{
    if(!ssid || !ssid[0])return false;
    for(unsigned i=0;ssid[i];i++)
        if(i>=VL_WIFI_SSID_BYTES || (unsigned char)ssid[i]<32 || (unsigned char)ssid[i]>126)return false;
    return queue_join(generation,0,ssid,password);
}
bool vl_net_join_leave(bool keep)
{
    taskENTER_CRITICAL(&mux);
    TaskHandle_t t=state.worker;
    bool changed=!keep && leave_touch_locked();
    bool ok=!keep || (state.touch_owned && state.net_status.wifi==VL_WIFI_UP &&
                      state.scope==VL_SCOPE_SYSTEM && !state.net_busy && state.net_event==VL_NET_NONE);
    if(keep && ok)state.touch_owned=false;
    taskEXIT_CRITICAL(&mux);
    if(t && changed)xTaskNotifyGive(t);
    return ok;
}

void vl_set_scope(vl_scope_t scope)
{
    if((unsigned)scope>VL_SCOPE_SYSTEM)return;
    taskENTER_CRITICAL(&mux);
    TaskHandle_t t = state.worker;
    bool change = state.scope != scope;
    if(change){
        if(state.scope==VL_SCOPE_SYSTEM && scope!=VL_SCOPE_SYSTEM){
            clear_scan_locked();
            (void)leave_touch_locked();
        }
        state.scope=scope;
        state.restore_due=scope==VL_SCOPE_AI;
        if(scope!=VL_SCOPE_SYSTEM && !vl_net_revocation(state.net_event))state.net_event=VL_NET_NONE;
        state.down=false;
        state.pending=(command_t){CANCEL,0,state.pending.generation+1};
    }
    taskEXIT_CRITICAL(&mux);
    if(t && change)xTaskNotifyGive(t);
}
// A cancelled request may still be unwinding a TLS call. Detach the UI
// immediately, without destroying a socket owned by the worker.
void vl_net_cancel_bind(void)
{
    taskENTER_CRITICAL(&mux);
    TaskHandle_t t=state.worker;
    bool queued=state.net_event==VL_NET_BIND;
    if(queued)state.net_event=VL_NET_NONE;
    bool active=state.binding && state.active_generation==state.pending.generation;
    if(active)state.pending=(command_t){CANCEL,0,state.pending.generation+1};
    taskEXIT_CRITICAL(&mux);
    if(t && (queued || active))xTaskNotifyGive(t);
}
static vl_net_info_t visible_net_locked(void)
{
    vl_net_info_t info=state.net_status;
    bool cancelled=state.binding && state.active_generation!=state.pending.generation;
    if(cancelled && info.host==VL_HOST_BINDING)
        info.host=state.bind_origin==VL_HOST_ENDPOINT?VL_HOST_ENDPOINT:VL_HOST_NEEDS_BIND;
    info.pending=(state.net_busy && !cancelled) || state.net_event!=VL_NET_NONE;
    return info;
}
vl_net_info_t vl_net_snapshot(void)
{
    taskENTER_CRITICAL(&mux);
    vl_net_info_t info=visible_net_locked();
    taskEXIT_CRITICAL(&mux);
    return info;
}

bool vl_net_request(vl_net_event_t e)
{
    taskENTER_CRITICAL(&mux);
    TaskHandle_t t=state.worker;
    vl_net_info_t info=visible_net_locked();
    if(!t || e==VL_NET_JOIN || state.scope!=VL_SCOPE_SYSTEM || !vl_net_allowed(info,e) ||
       ((state.net_event==VL_NET_DISCONNECT || state.net_event==VL_NET_FORGET) && e==VL_NET_HOST_DISABLE)){
        taskEXIT_CRITICAL(&mux);
        return false;
    }
    // Revocation survives page transitions and immediately invalidates an
    // in-flight turn. Positive requests do not survive leaving Settings.
    if(e==VL_NET_CONNECT || e==VL_NET_DISCONNECT || e==VL_NET_FORGET)
        clear_scan_locked();
    if(state.net_event==VL_NET_FORGET && e!=VL_NET_FORGET){taskEXIT_CRITICAL(&mux);return false;}
    state.net_event=e;
    state.down=false;
    state.pending=(command_t){CANCEL,0,state.pending.generation+1};
    taskEXIT_CRITICAL(&mux);
    xTaskNotifyGive(t);
    return true;
}

void vl_study_clip(unsigned card)
{
    if(card<VL_CARD_COUNT)submit(LOCAL_STUDY,(uint8_t)card);
}
_Static_assert(VL_GAME_BASE+GAME_CLIP_COUNT==VL_CLIP_COUNT && VL_CLIP_COUNT<=255,"game bank mismatch");
void vl_game_clip(unsigned id)
{
    if(id<GAME_CLIP_COUNT)submit(LOCAL_GAME,(uint8_t)id);
}

bool vl_busy(void)
{
    taskENTER_CRITICAL(&mux);
    bool busy = state.busy || (state.pending.kind != NONE && state.pending.kind != CANCEL);
    taskEXIT_CRITICAL(&mux);
    return busy;
}

#ifndef ESP_PLATFORM
static bool play_range(const uint8_t *bank,const uint8_t *end,uint32_t start,uint32_t stop)
{
    if(!state.io.speaker_write || stop<=start || stop>(size_t)((uintptr_t)end-(uintptr_t)bank))
        return false;
    vl_ima_t adpcm = {0};
    int16_t buf[VL_FRAME];
    for (uint32_t off=start; off < stop && current();) {
        size_t count=0;
        while (off < stop && count < VL_FRAME) {
            uint8_t b = bank[off++];
            buf[count++] = vl_decode_sample(&adpcm,b & 15);
            buf[count++] = vl_decode_sample(&adpcm,b >> 4);
        }
        for (size_t i=0; i<count && current();) {
            int n = state.io.speaker_write(buf+i, count-i);
            if (n <= 0 || (size_t)n > count-i) return false;
            i += (size_t)n;
        }
    }
    return current();
}
static bool play(unsigned clip)
{
    return clip<VL_CLIP_COUNT && play_range(vl_bank,vl_bank_end,vl_clip_offsets[clip],vl_clip_offsets[clip+1]);
}
static bool prefix(unsigned card)
{
    uint32_t start=vl_prefix_offsets[card],stop=vl_prefix_offsets[card+1];
    if(start==stop)return current(); /* This legacy clip already says the isolated glyph first. */
    if(!play_range(vl_prefix,vl_prefix_end,start,stop))return false;
    int16_t silence[VL_FRAME]={0};
    for(size_t left=2560;left && current();){
        size_t count=left>VL_FRAME?VL_FRAME:left;
        int n=state.io.speaker_write(silence,count);
        if(n<=0 || (size_t)n>count)return false;
        left-=(size_t)n;
    }
    return current();
}

#endif
static void wipe_and_free(int16_t *pcm)
{
    volatile uint8_t *p = (volatile uint8_t *)pcm;
    for (size_t i=0; i < VL_DIALOG_SAMPLES * sizeof(*pcm); ++i) p[i]=0;
    heap_caps_free(pcm);
}

static bool still_in_ai(void *context)
{
    (void)context;
    return current();
}
static bool can_capture(void)
{
    if(vl_codec_begin())return true;
    vl_voice_stage(VL_STEP_RESOURCE);
    if(state.io.issue)state.io.issue(VL_CHAT_SEND);
    return false;
}
static bool from_dialog(void)
{
    if(!state.io.mic_read || !state.io.followup || !current() || !xz_bound() || !can_capture())return false;
    vl_voice_stage(VL_STEP_CAPTURE);
    int16_t *pcm=heap_caps_calloc(VL_DIALOG_SAMPLES,sizeof(*pcm),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!pcm){vl_codec_end();return false;}
#ifdef ESP_PLATFORM
    /* Capture runs in a helper task while this worker connects/encodes/sends. */
    bool ok=xz_turn_live(pcm,VL_DIALOG_SAMPLES);
#else
    int n=state.io.followup(pcm,VL_DIALOG_SAMPLES,still_in_ai,NULL,true);
    bool ok=n==0;
    if(n>=VL_MIN_SAMPLES && n<=VL_DIALOG_SAMPLES && current())
        ok=xz_turn(pcm,(size_t)n,VL_DIALOG_SAMPLES);
    else if(n<0 && current() && state.io.issue)state.io.issue(VL_CHAT_MIC);
#endif
    wipe_and_free(pcm);
    vl_codec_end();
    return ok;
}

static bool from_mic(void)
{
    if (!state.io.mic_read || !current() || !xz_bound() || !can_capture()) return false;
    vl_voice_stage(VL_STEP_CAPTURE);
    int16_t *pcm = heap_caps_calloc(VL_DIALOG_SAMPLES,sizeof(*pcm),
                                     MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!pcm){vl_codec_end();return false;}
    const int64_t until = esp_timer_get_time() + (int64_t)VL_DIALOG_SAMPLES*1000000/VL_HZ;
    size_t total = 0;
    bool ok = true;
    /* Board drivers may require internal-RAM buffers for DMA. */
    int16_t frame[VL_FRAME];
    report(VL_LISTENING);
    vl_voice_stage(VL_STEP_MIC_READ);
    while (capturing() && total < VL_DIALOG_SAMPLES && esp_timer_get_time() < until) {
        size_t ask = VL_DIALOG_SAMPLES-total;
        if (ask > VL_FRAME) ask = VL_FRAME;
        int n = state.io.mic_read(frame, ask);
        if (n <= 0 || (size_t)n > ask) { ok=false; break; }
        /* Release or cancel during a blocking codec read: do not send that tail. */
        if (!capturing()) break;
        memcpy(pcm+total, frame, (size_t)n*sizeof(*pcm));
        total += (size_t)n;
    }
    report(ok && current() ? VL_THINKING : VL_OFFLINE); /* closes the mic before any networking */
    for (size_t i=0;i<VL_FRAME;++i) ((volatile int16_t *)frame)[i]=0;
    if(ok && current() && total>=VL_MIN_SAMPLES){
        ok=xz_bound() && xz_turn(pcm,total,VL_DIALOG_SAMPLES);
    }
    wipe_and_free(pcm);
    vl_codec_end();
    return ok;
}

#ifndef ESP_PLATFORM
// calls an online provider, or reads an audio input. Generation checks in
// play() stop the outgoing clip before another command can start playback.
static bool local_game(unsigned id)
{
    if(id>=GAME_CLIP_COUNT || !current())return false;
    report(VL_SPEAKING);
    return play(VL_GAME_BASE+id);
}
static bool local_study(unsigned id)
{
    /* Explicit touch starts the isolated glyph and then the existing
     * example. Both stop with the same generation; there is no capture. */
    if(id>=VL_CARD_COUNT || !current())return false;
    report(VL_SPEAKING);
    return prefix(id) && play(id);
}
#endif
static vl_sta_start_t load_station(void)
{
    if(state.io.ensure_card && !state.io.ensure_card())return VL_STA_NO_CARD;
    if(!current())return VL_STA_ERROR;
    vl_profile_t p;
    vl_sta_start_t r=vl_profile_load(&p);
    if(r==VL_STA_STARTED && !vl_wifi_begin(p.ssid,p.password))r=VL_STA_ERROR;
    vl_secret_clear(&p,sizeof(p));
    return r;
}
static bool enable_host(void){return xz_setup(&state.io,current);}
static void publish_net(vl_net_info_t info)
{
#ifdef ESP_PLATFORM
    // Commit only after DHCP, before publishing success to the display.
    if(info.wifi==VL_WIFI_UP && (candidate_tf || candidate.ssid[0])){
        bool ok=candidate_tf?vl_store_tf():vl_store_wifi(&candidate);
        system_net.info.save_error=!ok;
        if(ok){
            system_net.info.saved=true;
            system_net.info.saved_tf=candidate_tf;
        }
        info=system_net.info;
    }
    if(info.wifi!=VL_WIFI_STARTING && (candidate_tf || candidate.ssid[0])){
        candidate_tf=false;
        vl_secret_clear(&candidate,sizeof candidate);
    }
#endif
    taskENTER_CRITICAL(&mux);
    state.net_status=info;
    taskEXIT_CRITICAL(&mux);
}
static bool verify_parent_request(void)
{
    if(!xz_pair() || !current() || !xz_bound())return false;
#ifdef ESP_PLATFORM
    if(!system_net.info.host_saved){
        system_net.info.host_saved=vl_remember_verified(true);
        if(!system_net.info.host_saved)system_net.info.save_error=true;
    }
#endif
    return true;
}
static const vl_net_ops_t net_ops={load_station,vl_wifi_ready,vl_wifi_end,enable_host,
                                   xz_disable,verify_parent_request,xz_bound,publish_net};
static void resume_host(vl_scope_t scope)
{
    vl_net_info_t *info=&system_net.info;
    if(!info->host_saved || info->wifi!=VL_WIFI_UP || !current())return;
    // Reflect the saved switch locally. No network I/O on boot or in Settings.
    if(info->host==VL_HOST_OFF){
        info->host=enable_host()?VL_HOST_NEEDS_BIND:VL_HOST_ENABLE_FAILED;
        publish_net(*info);
    }
    if(scope!=VL_SCOPE_AI)return;
    taskENTER_CRITICAL(&mux);
    bool start=state.restore_due && state.scope==VL_SCOPE_AI &&
        state.pending.generation==state.active_generation;
    if(start)state.restore_due=false;
    taskEXIT_CRITICAL(&mux);
    if(!start || (info->host!=VL_HOST_NEEDS_BIND && info->host!=VL_HOST_BIND_FAILED))return;
    info->host=VL_HOST_BINDING;
    publish_net(*info);
    bool ok=xz_resume_verified();
    info->host=ok && xz_bound()?VL_HOST_ENDPOINT:current()?VL_HOST_BIND_FAILED:VL_HOST_NEEDS_BIND;
    publish_net(*info);
}
static void poll_system(vl_scope_t scope)
{
    // A queued cancellation takes precedence over retrying a stale lease.
    taskENTER_CRITICAL(&mux);
    bool revoked=state.net_event==VL_NET_DISCONNECT || state.net_event==VL_NET_FORGET ||
                 (state.touch_owned && state.scope!=VL_SCOPE_SYSTEM);
    taskEXIT_CRITICAL(&mux);
    if(!revoked && (scope==VL_SCOPE_SYSTEM || scope==VL_SCOPE_AI ||
        system_net.info.wifi==VL_WIFI_STARTING || system_net.info.wifi==VL_WIFI_UP))
        vl_net_poll(&system_net,&net_ops,esp_timer_get_time());
    if(!revoked)resume_host(scope);
#ifdef ESP_PLATFORM
    if(revoked){candidate_tf=false;vl_secret_clear(&candidate,sizeof candidate);}
#endif
}
static bool network_ready(vl_scope_t scope)
{
    return scope==VL_SCOPE_AI && current() && system_net.info.wifi==VL_WIFI_UP &&
           system_net.info.host==VL_HOST_ENDPOINT && xz_bound();
}
/* No timer creates a scan. The service polls only the explicitly opened
 * generation; a late completion cannot repopulate a departed UI. */
typedef struct { uint32_t generation; int64_t until; } scan_job_t;
static void scan_publish(uint32_t generation,vl_scan_status_t status,
                         const vl_scan_radio_result_t *rows,unsigned count)
{
    vl_scan_info_t info={.generation=generation,.status=status};
    if(status==VL_SCAN_READY && rows && count<=VL_SCAN_LIMIT){
        for(unsigned i=0;i<count;i++){
            const vl_scan_radio_result_t *r=&rows[i];
            const char *end=memchr(r->ssid,0,sizeof(r->ssid));
            if(!end || end==r->ssid || r->security!=2 || !r->channel || r->channel>14) continue;
            bool visible=true;
            for(const char *j=r->ssid;j<end;j++)if((unsigned char)*j<32 || (unsigned char)*j==127){visible=false;break;}
            if(!visible)continue;
            unsigned index=0;
            for(;index<info.count;index++)if(!strcmp(info.ap[index].ssid,r->ssid))break;
            if(index<info.count && info.ap[index].rssi>=r->rssi)continue;
            vl_scan_ap_t *a=&info.ap[index];
            if(index==info.count)info.count++;
            memset(a,0,sizeof(*a));
            memcpy(a->ssid,r->ssid,(size_t)(end-r->ssid));
            a->rssi=r->rssi;a->channel=r->channel;
        }
        for(unsigned i=1;i<info.count;i++){
            vl_scan_ap_t a=info.ap[i];unsigned j=i;
            while(j && (a.rssi>info.ap[j-1].rssi ||
                         (a.rssi==info.ap[j-1].rssi && strcmp(a.ssid,info.ap[j-1].ssid)<0))){
                info.ap[j]=info.ap[j-1];j--;
            }
            info.ap[j]=a;
        }
    }
    taskENTER_CRITICAL(&mux);
    if(state.scope==VL_SCOPE_SYSTEM && state.scan.status==VL_SCAN_WAIT &&
       state.scan.generation==generation)
        state.scan=info;
    taskEXIT_CRITICAL(&mux);
}
static void scan_service(scan_job_t *job,int64_t now)
{
    taskENTER_CRITICAL(&mux);
    uint32_t active=state.scope==VL_SCOPE_SYSTEM && state.scan.status==VL_SCAN_WAIT?
        state.scan.generation:0;
    bool request=active && state.scan_requested;
    state.scan_requested=false;
    taskEXIT_CRITICAL(&mux);
    if(job->generation && job->generation!=active){
        vl_wifi_scan_cancel();
        job->generation=0;
    }
    if(request && !job->generation){
        vl_scan_radio_status_t r=vl_wifi_scan_begin();
        if(r==VL_SCAN_RADIO_PENDING){
            job->generation=active;
            job->until=now+9500000LL; /* Earlier than the driver cutoff. */
        }else scan_publish(active,r==VL_SCAN_RADIO_BUSY?VL_SCAN_BUSY:VL_SCAN_FAIL,NULL,0);
    }
    if(!job->generation)return;
    if(now>=job->until){
        vl_wifi_scan_cancel();
        scan_publish(job->generation,VL_SCAN_TIMEOUT,NULL,0);
        job->generation=0;
        return;
    }
    vl_scan_radio_result_t rows[VL_SCAN_LIMIT]={0};
    unsigned n=0;
    vl_scan_radio_status_t r=vl_wifi_scan_take(rows,VL_SCAN_LIMIT,&n);
    if(r!=VL_SCAN_RADIO_PENDING){
        scan_publish(job->generation,r==VL_SCAN_RADIO_DONE && n<=VL_SCAN_LIMIT?VL_SCAN_READY:VL_SCAN_FAIL,rows,n);
        job->generation=0;
    }
}
static void apply_manual(const vl_queued_join_t *join)
{
    taskENTER_CRITICAL(&mux);
    bool listen=state.scope==VL_SCOPE_SYSTEM && state.touch_owned &&
                state.pending.generation==state.active_generation;
    taskEXIT_CRITICAL(&mux);
    if(!listen || !vl_net_allowed(system_net.info,VL_NET_JOIN))return;
    bool ok=vl_wifi_begin(join->ssid,join->password);
#ifdef ESP_PLATFORM
    if(ok)candidate=*join;
#endif
    vl_net_manual_result(&system_net,&net_ops,ok,esp_timer_get_time());
}

static void worker(void *arg)
{
    (void)arg;
    bool last_online=false;
    scan_job_t scan={0};
    report(VL_OFFLINE);
#ifdef ESP_PLATFORM
    vl_queued_join_t known={0};
    system_net.info.host_saved=vl_verified_before();
    int saved=vl_restore_wifi(&known);
    if(saved==VL_SAVED_TF){
        system_net.info.saved=system_net.info.saved_tf=true;
        vl_net_apply(&system_net,&net_ops,VL_NET_CONNECT,esp_timer_get_time());
    }else if(saved==VL_SAVED_MANUAL){
        system_net.info.saved=true;
        vl_net_manual_result(&system_net,&net_ops,vl_wifi_begin(known.ssid,known.password),esp_timer_get_time());
    }
    vl_secret_clear(&known,sizeof known);
#endif
    while (true) {
        if (!ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(scan.generation?100:1000))) {
            scan_service(&scan,esp_timer_get_time());
            taskENTER_CRITICAL(&mux);
            vl_scope_t scope=state.scope;
            taskEXIT_CRITICAL(&mux);
            poll_system(scope);
            bool live=network_ready(scope);
            if (live!=last_online) report(live?VL_READY:VL_OFFLINE);
            last_online=live;
            continue;
        }
        vl_queued_join_t join={0};
        taskENTER_CRITICAL(&mux);
        const command_t command = state.pending;
        const vl_scope_t scope=state.scope;
        const vl_net_event_t net=state.net_event;
        if(net==VL_NET_JOIN){
            join=state.join;
            vl_secret_clear(&state.join,sizeof(state.join));
        }
        state.net_event=VL_NET_NONE;
        state.net_busy=net!=VL_NET_NONE;
        state.binding=net==VL_NET_BIND;
        if(state.binding)state.bind_origin=state.net_status.host;
        state.pending.kind = NONE;
        state.active_generation = command.generation;
        state.busy = (command.kind != NONE);
        taskEXIT_CRITICAL(&mux);
        scan_service(&scan,esp_timer_get_time());
#ifdef ESP_PLATFORM
        if(net==VL_NET_FORGET || net==VL_NET_DISCONNECT || net==VL_NET_CONNECT || net==VL_NET_JOIN){
            candidate_tf=net==VL_NET_CONNECT && scope==VL_SCOPE_SYSTEM;
            vl_secret_clear(&candidate,sizeof candidate);
        }
        bool revoke_failed=false;
        if(net==VL_NET_FORGET || net==VL_NET_HOST_DISABLE){
            revoke_failed=!vl_remember_verified(false);
            system_net.info.host_saved=false;
            if(revoke_failed)system_net.info.save_error=true;
        }
        if(net==VL_NET_FORGET){
            bool cleared=vl_store_wifi(NULL);
            system_net.info.save_error=!cleared || revoke_failed;
            if(cleared)system_net.info.saved=system_net.info.saved_tf=false;
        }
#endif
        if(net==VL_NET_JOIN)apply_manual(&join);
        else if(net!=VL_NET_NONE && (vl_net_revocation(net) || scope==VL_SCOPE_SYSTEM))
            vl_net_apply(&system_net,&net_ops,net,esp_timer_get_time());
        vl_secret_clear(&join,sizeof(join));
        taskENTER_CRITICAL(&mux);
        if(state.binding && state.pending.generation!=state.active_generation &&
           system_net.info.host==VL_HOST_BIND_FAILED && state.bind_origin!=VL_HOST_ENDPOINT){
            system_net.info.host=VL_HOST_NEEDS_BIND;
            state.net_status=system_net.info;
        }
        state.binding=false;
        state.net_busy=false;
        taskEXIT_CRITICAL(&mux);
        poll_system(scope);
        bool online=network_ready(scope);
        if(command.kind==NONE)continue;
        bool ok=true;
#ifndef ESP_PLATFORM
        if(command.kind==LOCAL_GAME)ok=local_game(command.card);
        else if(command.kind==LOCAL_STUDY)ok=local_study(command.card);
        else
#endif
        if((command.kind==PTT || command.kind==DIALOG) && online){
            if(state.io.issue)state.io.issue(VL_CHAT_OK);
            ok=command.kind==PTT?from_mic():from_dialog();
            vl_voice_stage(VL_STEP_IDLE);
            if(current() && !ok){
                poll_system(scope);
                online=network_ready(scope);
            }
        }
        taskENTER_CRITICAL(&mux);
        state.busy=false;
        taskEXIT_CRITICAL(&mux);
        last_online=online;
        if (current()) report(!ok ? VL_ERROR : (online ? VL_READY : VL_OFFLINE));
    }
}

esp_err_t vl_init(const vl_io_t *io)
{
    if (!io) return ESP_ERR_INVALID_ARG;
    taskENTER_CRITICAL(&mux);
    if (state.initialized) {
        taskEXIT_CRITICAL(&mux);
        return ESP_ERR_INVALID_STATE;
    }
    state.initialized=true;
    state.io=*io;
    taskEXIT_CRITICAL(&mux);
    TaskHandle_t task=NULL;
    // NVS, network ownership, audio I/O and TLS stay on the original
    // internal stack. Opus/SILK runs separately, on-demand in PSRAM.
    if (xTaskCreate(worker,"vl_worker",VL_LOCAL_STACK,NULL,5,&task)!=pdPASS) {
        taskENTER_CRITICAL(&mux);
        state.initialized=false;
        taskEXIT_CRITICAL(&mux);
        return ESP_ERR_NO_MEM;
    }
    taskENTER_CRITICAL(&mux);
    state.worker=task;
    taskEXIT_CRITICAL(&mux);
    return ESP_OK;
}
