#include <string.h>
#include <stdlib.h>
#include "bsp/esp-bsp.h"
#include "bsp/display.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "prefs.h"
#include "ne_qr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "voice_learning.h"
#include "vl_voice_diag.h"
#include "view.h"
#include "sound.h"
#include "esp_vad.h"
#include "chat_capture.h"
#include "speech_ui.h"
#include "input.h"
#include "voice_shortcuts.h"
#include "role.h"
#include "audio_levels.h"
#include "game.h"
#include "story_book.h"
#include "study.h"
#include "apps.h"
#include "aquarium.h"
#include "system_setup.h"
#include "wifi_touch.h"
#include "mb_tv.h"
#include "ne_player.h"

#define KEY GPIO_NUM_18
#include "board_status.inc"
#define FRAME_BYTES (MB_W*MB_H*sizeof(uint16_t))
static const char *TAG="MoonBud";
extern const uint8_t atlas_start[] asm("_binary_glyphs_bin_start");
extern const uint8_t atlas_end[] asm("_binary_glyphs_bin_end");
static portMUX_TYPE pub_lock=portMUX_INITIALIZER_UNLOCKED;
static struct {
    int64_t voice_changed,meter_at;
    uint8_t input_level,peak;
    uint32_t voice_revision;
    mb_speech_meter_t speech;
    mb_status_t status;
    vl_emotion_t emotion;
    bool online,ai_visible,accept_code;
    char binding[13];
    int64_t until,popup_until;
    uint8_t popup_card;
    bool popup_dismissed,continuous,chat_active;
    bool caption_enabled,shortcut_seen;
    mb_action_t shortcut;
    uint32_t caption_revision;
    mb_caption_lines_t captions;
    vl_chat_issue_t issue;
} pub={.status=ST_OFFLINE};
static mb_actor_t actor;
static mb_bind_watch_t binding_watch;
static mb_wifi_keys_t wifi_keys; /* Main task only, never copied into a view. */
static mb_aq_clock_t aq_clock;
static ne_paint_t ne_paint; /* protected by pub_lock */
static uint32_t ne_ticket; /* app task only; nonzero landing generation */
static uint32_t mask_serial,mask_queued,mask_flushed,mask_rendered;
static bool wake_queued,wake_flushed,wake_rendered;
static mb_listen_latch_t listen_latch;
static bool frame_captioned[2];
static mb_ai_paint_t ai_paint;
static uint32_t ai_reported;
static int64_t ai_retry_at;
static unsigned mouth_level;
static mb_view_t ui={.page=DESKTOP,.status=ST_OFFLINE,.total=1};
static lv_image_dsc_t image[2];
static lv_obj_t *screen;
static unsigned frame;
static lv_indev_t *touch;
static int64_t last_action,save_at,study_save_at;
static bool sleeping,dimmed,has_nvs;

/* Voice worker callbacks publish small values only. Every LVGL call in this
 * module is serialized through the display lock on app_main. */
static void hosted_popup(const char *glyph,const char *pinyin)
{
    (void)pinyin;
    int card=mb_index(glyph);
    if(card<0)return;
    int64_t until=esp_timer_get_time()+7000000LL;
    taskENTER_CRITICAL(&pub_lock);
    if(pub.ai_visible && !pub.popup_dismissed){pub.popup_card=(uint8_t)card;pub.popup_until=until;}
    taskEXIT_CRITICAL(&pub_lock);
}
static void dismiss_popup(bool locked)
{
    taskENTER_CRITICAL(&pub_lock);
    pub.popup_until=0;pub.popup_dismissed=locked;
    taskEXIT_CRITICAL(&pub_lock);
    ui.chat_popup=false;
}
/* Block a late read callback during the transition itself, before the
 * worker has observed the generation cancellation. */
static bool ptt_gate(void *unused)
{
    (void)unused;
    taskENTER_CRITICAL(&pub_lock);
    bool visible=pub.ai_visible && pub.status==ST_LISTENING && !pub.binding[0] &&
                 !pub.popup_until && mb_listen_visible(&listen_latch,esp_timer_get_time()) && vl_ptt_active();
    taskEXIT_CRITICAL(&pub_lock);
    return visible;
}
static void capture_meter(const int16_t *samples,size_t count)
{
    uint8_t level=mb_chat_level(samples,count);
    int64_t now=esp_timer_get_time();
    taskENTER_CRITICAL(&pub_lock);
    if(pub.ai_visible && pub.status==ST_LISTENING && vl_ai_current()){
        if(level>pub.peak)pub.peak=level;
        if(now>=pub.meter_at){
            pub.input_level=pub.peak;pub.peak=0;pub.meter_at=now+100000;
        }
    }
    taskEXIT_CRITICAL(&pub_lock);
}
static int voice_input(int16_t *samples,size_t count)
{
    const int64_t until=esp_timer_get_time()+CHAT_DRAW_US;
    while(vl_ptt_active() && esp_timer_get_time()<until){
        if(ptt_gate(NULL)){
            int n=mb_listen_guarded(samples,count,ptt_gate,NULL);
            if(n>0 && (size_t)n<=count)capture_meter(samples,(size_t)n);
            return n;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return -1;
}
static int voice_output(const int16_t *samples,size_t count){return mb_say(samples,count);}
static bool hosted_playback_gate(void *unused)
{
    (void)unused;
    taskENTER_CRITICAL(&pub_lock);
    bool allow=pub.ai_visible && pub.status==ST_SPEAKING && vl_ai_current();
    taskEXIT_CRITICAL(&pub_lock);
    return allow;
}
static int hosted_output(const int16_t *samples,size_t count)
{
    mb_speech_slice_t slice={0};
    int written=mb_say_guarded(samples,count,hosted_playback_gate,NULL,&slice);
    if(written>0){
        taskENTER_CRITICAL(&pub_lock);
        if(pub.ai_visible && pub.status==ST_SPEAKING && vl_ai_current())mb_speech_push(&pub.speech,&slice);
        taskEXIT_CRITICAL(&pub_lock);
    }
    return written;
}
static void hosted_drain(void)
{
    const int64_t until=esp_timer_get_time()+MB_SPEECH_DMA_LIMIT_US;
    while(esp_timer_get_time()<until){
        taskENTER_CRITICAL(&pub_lock);
        bool allowed=pub.ai_visible && pub.status==ST_SPEAKING && vl_ai_current();
        int64_t tail=pub.speech.tail;
        taskEXIT_CRITICAL(&pub_lock);
        if(!allowed || esp_timer_get_time()>=tail)break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
static void caption_clear_locked(void)
{
    if(mb_caption_any(&pub.captions)){
        mb_caption_wipe(&pub.captions,sizeof(pub.captions));
        ++pub.caption_revision;
    }
}
static void hosted_caption(bool user,const char *text)
{
    mb_action_t shortcut=user?mb_voice_shortcut(text):ACT_NONE;
    taskENTER_CRITICAL(&pub_lock);
    const bool current=pub.ai_visible && !pub.binding[0] && !pub.popup_until && vl_ai_current();
    const bool enabled=pub.caption_enabled && current;
    if(current && user && !pub.shortcut_seen && pub.status==ST_THINKING){
        pub.shortcut_seen=true;
        pub.shortcut=shortcut;
    }
    taskEXIT_CRITICAL(&pub_lock);
    if(!enabled)return;
    char out[MB_CAPTION_BYTES];
    if(!mb_caption_text(out,text))return;
    taskENTER_CRITICAL(&pub_lock);
    if(pub.caption_enabled && pub.ai_visible && !pub.binding[0] && vl_ai_current() &&
       (pub.status==ST_THINKING || pub.status==ST_SPEAKING)){
        char *line=pub.captions.line[user?MB_CAPTION_USER:MB_CAPTION_BOT];
        if(memcmp(line,out,sizeof(out))){memcpy(line,out,sizeof(out));++pub.caption_revision;}
    }
    taskEXIT_CRITICAL(&pub_lock);
    mb_caption_wipe(out,sizeof(out));
}
static void reply_emotion(vl_emotion_t emotion)
{
    taskENTER_CRITICAL(&pub_lock);
    if(pub.ai_visible && (pub.status==ST_THINKING || pub.status==ST_SPEAKING))
        pub.emotion=emotion;
    taskEXIT_CRITICAL(&pub_lock);
}
static void chat_issue(vl_chat_issue_t problem)
{
    taskENTER_CRITICAL(&pub_lock);
    pub.issue=problem;
    if(problem==VL_CHAT_AUTH)pub.online=false;
    taskEXIT_CRITICAL(&pub_lock);
}
static void bump_voice_locked(int64_t now)
{
    if(++pub.voice_revision==0)++pub.voice_revision;
    pub.voice_changed=now;
}
static void status_inner(vl_status_t s,bool hosted)
{
    if(s!=VL_LISTENING)mb_mic_close();
    static const mb_status_t map[]={ST_READY,ST_LISTENING,ST_THINKING,ST_SPEAKING,ST_OFFLINE,ST_ERROR,ST_CONNECTING};
    const mb_status_t next=(unsigned)s<sizeof(map)/sizeof(map[0])?map[s]:ST_ERROR;
    const int64_t now=esp_timer_get_time();
    uint32_t revision=0;
    taskENTER_CRITICAL(&pub_lock);
    if((hosted || s==VL_LISTENING || s==VL_THINKING || s==VL_CONNECTING) &&
       (!pub.ai_visible || !vl_ai_current())){
        taskEXIT_CRITICAL(&pub_lock);return;
    }
    if(s==VL_LISTENING || s==VL_ERROR || s==VL_OFFLINE || s==VL_READY){
        pub.shortcut_seen=false;pub.shortcut=ACT_NONE;
    }
    if(s==VL_THINKING && pub.ai_visible && pub.continuous)pub.chat_active=true;
    if(s==VL_OFFLINE || s==VL_READY || s==VL_ERROR)pub.chat_active=false;
    if(s==VL_THINKING || s==VL_OFFLINE || s==VL_READY || s==VL_ERROR)caption_clear_locked();
    mb_listen_request(&listen_latch);
    if(s!=VL_SPEAKING || pub.status!=ST_SPEAKING)mb_speech_reset(&pub.speech);
    if(s!=VL_SPEAKING)pub.emotion=VL_NEUTRAL;
    if(pub.ai_visible && next!=pub.status){
        bump_voice_locked(now);revision=pub.voice_revision;
    }
    if(next!=ST_LISTENING){pub.input_level=pub.peak=0;pub.meter_at=0;}
    pub.status=next;
    if(s==VL_READY || s==VL_LISTENING)pub.online=true;
    if(s==VL_OFFLINE)pub.online=false;
    taskEXIT_CRITICAL(&pub_lock);
    if(revision)ESP_LOGI(TAG,"Voice UI rev=%u status=%u",revision,(unsigned)next);
}
static void status(vl_status_t s){status_inner(s,false);}
static void hosted_status(vl_status_t s){status_inner(s,true);}
static bool chat_allowed(bool *presented)
{
    taskENTER_CRITICAL(&pub_lock);
    bool allow=pub.ai_visible && pub.chat_active && !pub.popup_until && !pub.binding[0] &&
               vl_ai_current();
    *presented=pub.status==ST_LISTENING && mb_listen_visible(&listen_latch,esp_timer_get_time());
    taskEXIT_CRITICAL(&pub_lock);
    return allow;
}

typedef struct {bool (*active)(void *);void *ctx;} auto_input_t;
static bool auto_gate(void *data)
{
    const auto_input_t *request=data;
    bool shown=false;
    return request->active(request->ctx) && chat_allowed(&shown) && shown;
}

static int followup(int16_t *pcm,size_t capacity,bool (*active)(void *),void *context,bool first)
{
    if(!active(context))return 0;
    taskENTER_CRITICAL(&pub_lock);
    if(first && pub.ai_visible && !pub.popup_until && !pub.binding[0] && vl_ai_current())
        pub.chat_active=true;
    bool permitted=first || pub.continuous;
    taskEXIT_CRITICAL(&pub_lock);
    if(!permitted)return 0;
    bool presented=false;
    if(!chat_allowed(&presented))return 0;
    // hosted_drain already waited for the last speaker DMA block.
    for(int i=0;!first && i<6;i++){
        if(!active(context) || !chat_allowed(&presented))return 0;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    // Give a child room to pause between words. VAD_MODE_0 reports softer
    // speech more readily; the adaptive hold trims the upload to 200 ms
    // of trailing silence in mb_chat_push().
    vad_handle_t vad=vad_create_with_param(VAD_MODE_0,16000,20,120,300);
    if(!vad)return -1;
    int16_t frame[CHAT_FRAME]={0};
    mb_chat_capture_t capture={0};
    int result=0;
    status(VL_LISTENING);
    const int64_t draw_until=esp_timer_get_time()+CHAT_DRAW_US;
    while(active(context) && chat_allowed(&presented) && !presented && esp_timer_get_time()<draw_until)
        vTaskDelay(pdMS_TO_TICKS(10));
    if(!presented && active(context) && chat_allowed(&presented))result=-1;
    const int64_t start=esp_timer_get_time();
    auto_input_t request={.active=active,.ctx=context};
    size_t filled=0;
    bool first_frame=true;
    if(presented)vl_voice_stage(VL_STEP_MIC_READ);
    while(auto_gate(&request)){
        int64_t elapsed=esp_timer_get_time()-start;
        if(elapsed>=(capture.started?CHAT_MAX_WINDOW_US:CHAT_WAIT_US))break;
        int n=mb_listen_guarded(frame+filled,CHAT_FRAME-filled,auto_gate,&request);
        if(n<=0 || (size_t)n>CHAT_FRAME-filled){result=auto_gate(&request)?-1:0;break;}
        filled+=(size_t)n;
        if(filled<CHAT_FRAME)continue;
        filled=0;
        if(first_frame){vl_voice_stage(VL_STEP_VAD);first_frame=false;}
        bool clipped=mb_chat_clean_start(capture.elapsed,frame);
        capture_meter(frame,CHAT_FRAME);
        bool speech=vad_process(vad,frame,16000,20)==VAD_SPEECH && !clipped;
        int samples=mb_chat_push(&capture,pcm,capacity,frame,speech);
        if(capture.started)vl_capture_progress(mb_chat_ready(&capture));
        if(samples){
            if(samples>0 && active(context) && chat_allowed(&presented))result=samples;
            break;
        }
    }
    mb_mic_close();
    for(size_t i=0;i<CHAT_FRAME;i++)((volatile int16_t *)frame)[i]=0;
    vad_destroy(vad);
    if(active(context)){
        ESP_LOGI(TAG,"Voice capture first=%u result=%u ms=%u",(unsigned)first,
                 result>0?1u:result<0?2u:0u,(unsigned)((esp_timer_get_time()-start)/1000));
        status(result>0?VL_THINKING:result<0?VL_ERROR:VL_READY);
    }
    return result;
}

static void show_code(const char *s)
{
    size_t n=s?strnlen(s,13):0;
    if(n>12 || n<4)n=0;
    for(size_t i=0;i<n;i++) if(s[i]<'0' || s[i]>'9')n=0;
    int64_t expiry=n?esp_timer_get_time()+120000000LL:0;
    taskENTER_CRITICAL(&pub_lock);
    memset(pub.binding,0,sizeof(pub.binding));
    if(n && pub.accept_code)memcpy(pub.binding,s,n);
    pub.until=pub.accept_code?expiry:0;
    taskEXIT_CRITICAL(&pub_lock);
}
static void stop_binding(bool timeout)
{
    vl_net_cancel_bind();
    taskENTER_CRITICAL(&pub_lock);
    pub.accept_code=false;
    pub.issue=VL_CHAT_OK;
    pub.until=0;
    memset(pub.binding,0,sizeof pub.binding);
    taskEXIT_CRITICAL(&pub_lock);
    memset(ui.binding,0,sizeof ui.binding);
    ui.bind_seconds=0;
    ui.bind_timeout=timeout;
    ui.issue=VL_CHAT_OK;
    binding_watch=(mb_bind_watch_t){0};
    ui.net=vl_net_snapshot();
}
static void copy_status(int64_t now)
{
    taskENTER_CRITICAL(&pub_lock);
    if(now>=pub.until && pub.binding[0])memset(pub.binding,0,sizeof(pub.binding));
    memcpy(ui.binding,pub.binding,sizeof(ui.binding));
    if(pub.popup_until && now>=pub.popup_until){pub.popup_until=0;pub.popup_dismissed=true;}
    ui.chat_popup=ui.page==HOME && pub.popup_until && !ui.binding[0];
    ui.chat_active=ui.page==HOME && pub.chat_active;
    ui.caption_visible=ui.page==HOME && pub.caption_enabled && !ui.chat_popup &&
                       !ui.binding[0] && mb_caption_any(&pub.captions);
    ui.caption_revision=ui.caption_visible?pub.caption_revision:0;
    ui.issue=pub.issue;
    ui.popup_card=pub.popup_card;
    ui.role.emotion=pub.emotion;
    ui.role.input_level=ui.page==HOME && pub.status==ST_LISTENING?pub.input_level:0;
    mouth_level=mb_speech_at(&pub.speech,now);
    ui.status=pub.status;ui.online=pub.online;
    ui.voice_revision=ui.page==HOME?pub.voice_revision:0;
    taskEXIT_CRITICAL(&pub_lock);
    mb_read_player(&ui);
    ui.net=vl_net_snapshot();
    if(binding_watch.until){
        if(mb_bind_tick(&binding_watch,&ui,now))stop_binding(true);
        else if(!binding_watch.until){
            taskENTER_CRITICAL(&pub_lock);
            pub.accept_code=false;
            taskEXIT_CRITICAL(&pub_lock);
            memset(ui.binding,0,sizeof ui.binding);
        }
    }
    if(ui.page==NET_JOIN || ui.page==NET_SETUP)ui.wifi.issue=vl_wifi_diagnostic();
    if(ui.page==NET_SCAN || ui.page==NET_PASSWORD)vl_net_scan_sync(&ui.wifi.scan);
}
static void save_pref(void)
{
    ui.prefs_error=!mb_pref_store(&ui.pref,has_nvs);
    save_at=0;
}
// BSP 2.0.1 exposes a bool lock wrapper around esp_err_t (ESP_OK is zero).
// Use the actual adapter return code; never invert success or leak its mutex.
static bool lock_ui(int timeout_ms)
{
    return esp_lv_adapter_lock(timeout_ms)==ESP_OK;
}
static void light(int level)
{
    if(lock_ui(60)) {
        bsp_display_brightness_set(level);
        esp_lv_adapter_unlock();
    }
}
static bool wake(int64_t now)
{
    bool was=sleeping;
    if(dimmed || sleeping) light(ui.pref.brightness);
    last_action=now;
    sleeping=dimmed=false;
    return was;
}
/* The work thread cannot arm a minimal-face PTT until the display task
 * has flushed its actual preparation frame. The extra guard delay and
 * raw held-input check keep a short tap or cancelled frame from recording. */
static void mask_display_event(lv_event_t *event)
{
    lv_event_code_t code=lv_event_get_code(event);
    taskENTER_CRITICAL(&pub_lock);
    if(code==LV_EVENT_REFR_START){
        mb_listen_begin_frame(&listen_latch);
        mb_ai_paint_begin(&ai_paint);
        ne_paint_begin(&ne_paint);
    }
    if(code==LV_EVENT_FLUSH_FINISH){
        mask_flushed=mask_queued;
        wake_flushed=wake_queued;
        if(lv_display_flush_is_last(lv_event_get_target(event))){
            mb_listen_flushed(&listen_latch);
            mb_ai_paint_flush(&ai_paint);
            ne_paint_flush(&ne_paint);
        }
    }
    if(code==LV_EVENT_REFR_READY){
        if(mask_flushed==mask_queued)mask_rendered=mask_queued;
        if(wake_flushed && wake_queued)wake_rendered=true;
        const int64_t now=esp_timer_get_time();
        mb_listen_end_frame(&listen_latch,now);
        mb_ai_paint_end(&ai_paint,pub.voice_revision,pub.ai_visible,now);
        ne_paint_end(&ne_paint);
    }
    taskEXIT_CRITICAL(&pub_lock);
}
static void mask_guard_poll(const mb_input_t *p)
{
    if(!actor.guard_armed)return;
    taskENTER_CRITICAL(&pub_lock);
    bool presented=mask_serial && mask_rendered==mask_serial;
    taskEXIT_CRITICAL(&pub_lock);
    int64_t now=esp_timer_get_time();
    if(presented)mb_mask_presented(&actor,&ui,now);
    bool held=(p->owner==1 && p->pressed) || (p->owner==2 && p->raw);
    if(mb_mask_take(&actor,&ui,now,held,dimmed || sleeping))vl_ptt(true);
}
static bool render(void)
{
    lv_image_dsc_t *im=image+(frame^1);
    if(!mb_draw((uint16_t *)im->data,atlas_start,(uintptr_t)atlas_end-(uintptr_t)atlas_start,&ui)) {
        ESP_LOGE(TAG,"Invalid card atlas");
        return false;
    }
    if(ui.page==NET_PASSWORD && ui.wifi.reveal)
        mb_wifi_draw_secret((uint16_t *)im->data,atlas_start,(uintptr_t)atlas_end-(uintptr_t)atlas_start,&ui,&wifi_keys);
    bool captioned=false;
    if(ui.caption_visible){
        mb_caption_lines_t display={0};
        taskENTER_CRITICAL(&pub_lock);
        if(pub.ai_visible && pub.caption_enabled && pub.caption_revision==ui.caption_revision)
            display=pub.captions;
        taskEXIT_CRITICAL(&pub_lock);
        captioned=mb_draw_captions((uint16_t *)im->data,atlas_start,
                    (uintptr_t)atlas_end-(uintptr_t)atlas_start,&ui,&display);
        mb_caption_wipe(&display,sizeof(display));
    }
    mb_volume_overlay((uint16_t *)im->data,atlas_start,&ui);
    frame_captioned[frame^1]=captioned;
    if(lock_ui(80)){
        frame^=1;
        lv_image_set_src(screen,im);
        lv_obj_invalidate(screen);
        taskENTER_CRITICAL(&pub_lock);
        wake_queued=ui.role.wake_active;
        ne_paint.queued=ui.page==NETEASE && ui.ne.state==NE_ENTRY?ne_ticket:0;
        ai_paint.queued=(ui.page==HOME && pub.ai_visible && ui.voice_revision==pub.voice_revision &&
                   ui.status==pub.status)?
            (mb_ai_frame_t){.revision=ui.voice_revision,.status=(uint8_t)ui.status,.changed=pub.voice_changed}:(mb_ai_frame_t){0};
        mb_listen_queued(&listen_latch,ui.status==ST_LISTENING && !ui.role.preparing &&
                        pub.ai_visible && pub.status==ST_LISTENING && !pub.binding[0] &&
                        !pub.popup_until && mb_role_visible(&ui) && !sleeping && !dimmed);
        mask_queued=actor.guard_armed && ui.role.preparing?mask_serial:0;
        taskEXIT_CRITICAL(&pub_lock);
        /* LVGL has already switched its image source. Wipe even a retired
           subtitle frame, not only the view model. Scratch never leaves RAM. */
        if(frame_captioned[frame^1]){
            mb_caption_wipe((uint16_t *)image[frame^1].data+MB_CAPTION_TOP*MB_W,
                            (MB_H-MB_CAPTION_TOP)*MB_W*sizeof(uint16_t));
            frame_captioned[frame^1]=false;
        }
        esp_lv_adapter_unlock();
        return true;
    }
    if(captioned){
        mb_caption_wipe((uint16_t *)im->data+MB_CAPTION_TOP*MB_W,
                        (MB_H-MB_CAPTION_TOP)*MB_W*sizeof(uint16_t));
        frame_captioned[frame^1]=false;
    }
    return false;
}
static vl_scope_t audio_scope(mb_page_t page)
{
    if(page==HOME)return VL_SCOPE_AI;
    if(page==PLAYROOM)return VL_SCOPE_GAME;
    if(mb_study_page(page))return VL_SCOPE_STUDY;
    if(mb_system_page(page))return VL_SCOPE_SYSTEM;
    return VL_SCOPE_QUIET;
}
static void stop_wake(void)
{
    if(!ui.role.wake_active)return;
    mb_wake_stop();
    ui.role.wake_active=false;
    taskENTER_CRITICAL(&pub_lock);
    wake_queued=wake_flushed=wake_rendered=false;
    taskEXIT_CRITICAL(&pub_lock);
}

static void start_dialog(void)
{
    if(!mb_auto_dialog(&ui))return;
    stop_wake();
    mb_pause();
    mb_mask_cancel(&actor,&ui);
    dismiss_popup(false);
    actor.local=ROLE_IDLE;
    actor.greeting=false;
    ui.role.greeting=false;
    taskENTER_CRITICAL(&pub_lock);
    pub.continuous=ui.pref.continuous;
    taskEXIT_CRITICAL(&pub_lock);
    vl_dialog();
}

static void poll_wake(const mb_input_t *controls,int64_t now)
{
    bool busy=controls->owner || actor.guard_armed || actor.guard_sent || sleeping || vl_busy();
    if(!mb_pet_wake_allowed(&ui,busy)){
        stop_wake();
        return;
    }
    // Wait for the panel to show the local microphone indicator.
    ui.role.wake_active=true;
    taskENTER_CRITICAL(&pub_lock);
    bool visible=wake_rendered;
    taskEXIT_CRITICAL(&pub_lock);
    if(!visible)return;

    mb_wake_result_t result=mb_wake_start()?mb_wake_result():MB_WAKE_FAILED;
    if(result==MB_WAKE_IDLE)return;
    stop_wake();
    if(result==MB_WAKE_HIT){
        wake(now);
        if(mb_auto_dialog(&ui))start_dialog();
        else mb_pet_greet(&actor,&ui,now);
    }else{
        ui.role.wake_enabled=false;
        ui.role.wake_error=true;
    }
}

static void changed_app(mb_page_t prior)
{
    if(prior==ui.page)return;
    if(prior==XZ_SETUP){
        if(binding_watch.until || ui.binding[0])stop_binding(false);
        ui.bind_timeout=false;
    }
    if(prior==HOME){
        taskENTER_CRITICAL(&pub_lock);
        pub.ai_visible=pub.continuous=pub.chat_active=false;
        pub.shortcut=ACT_NONE;pub.shortcut_seen=false;
        pub.input_level=pub.peak=0;pub.meter_at=0;
        mb_speech_reset(&pub.speech);
        mb_ai_paint_cancel(&ai_paint);
        caption_clear_locked();
        mb_listen_request(&listen_latch);
        taskEXIT_CRITICAL(&pub_lock);
        ui.caption_visible=false;ui.caption_revision=0;
        vl_set_scope(audio_scope(ui.page));
        stop_wake();
        mb_mic_close();
    }
    if(prior==PODCAST)xm_close();
    mb_media_transition(&ui,prior);
    if(mb_wifi_page(prior) && !mb_wifi_page(ui.page)){
        vl_net_scan_clear();
        (void)vl_net_join_leave(false);
        mb_wifi_clear(&ui.wifi,&wifi_keys);
    }
    if(prior==LIVE_TV){mb_tv_control(&ui.tv,ACT_DESKTOP);mb_tv_tune(&ui.tv,0);}
    if(ui.page==LIVE_TV){mb_mask_cancel(&actor,&ui);mb_pause();vl_cancel();mb_mic_close();}
    if(audio_scope(prior)==audio_scope(ui.page))return;
    bool ai=ui.page==HOME;
    taskENTER_CRITICAL(&pub_lock);
    pub.emotion=VL_NEUTRAL;
    pub.continuous=pub.chat_active=false;
    mb_listen_request(&listen_latch);
    caption_clear_locked();
    ui.chat_active=false;
    pub.ai_visible=ai;pub.accept_code=false;
    if(ai)bump_voice_locked(esp_timer_get_time());
    pub.popup_until=0;pub.popup_dismissed=!ai;
    memset(pub.binding,0,sizeof(pub.binding));pub.until=0;
    taskEXIT_CRITICAL(&pub_lock);
    if(!mb_system_page(ui.page))memset(ui.binding,0,sizeof(ui.binding));
    ui.chat_popup=false;
    vl_set_scope(audio_scope(ui.page));
}
static void study_deadline(mb_page_t prior,unsigned card)
{
    if(!ui.study.dirty)study_save_at=0;
    else if(ui.page!=STUDY_CARD){
        mb_study_flush(&ui.study,has_nvs);study_save_at=0;
    }else if(prior!=STUDY_CARD || card!=ui.study.card || !study_save_at) {
        study_save_at=esp_timer_get_time()+1500000;
    }
}
static bool study_action(mb_action_t a)
{
    mb_page_t prior=ui.page;
    unsigned card=ui.study.card;
    mb_study_effect_t effect;
    if(!mb_study_action(&ui,a,has_nvs,&effect))return false;
    changed_app(prior);
    if(effect!=STUDY_NO_EFFECT){
        mb_pause();
        vl_cancel();
    }
    study_deadline(prior,card);
    return true;
}
static bool wifi_action(mb_action_t a)
{
    mb_page_t prior=ui.page;
    mb_wifi_effect_t e;
    if(!mb_wifi_action(&ui,&wifi_keys,a,&e))return false;
    if(e==WIFI_UI_START){
        // Direct entry from Settings must enter system scope before scanning.
        changed_app(prior);
        ui.wifi.denied=!vl_net_scan_start();
        return true;
    }else if(e==WIFI_UI_TF){
        // VL_NET_CONNECT atomically invalidates the radio scan before TF join.
        if(vl_net_request(VL_NET_CONNECT))ui.net.pending=true;
        else ui.net=vl_net_snapshot();
    }else if(e==WIFI_UI_SCAN_CLEAR){
        vl_net_scan_clear();
    }else if(e==WIFI_UI_JOIN){
        bool accepted=ui.wifi.manual?
            vl_net_join_named(ui.wifi.scan.generation,ui.wifi.name,wifi_keys.password):
            vl_net_join(ui.wifi.scan.generation,ui.wifi.selected,wifi_keys.password);
        mb_wifi_wipe(&wifi_keys);
        ui.wifi.length=0;
        ui.wifi.reveal=ui.wifi.valid_input=false;
        ui.wifi.denied=!accepted;
        if(accepted)ui.net.pending=true;
    }else if(e==WIFI_UI_ABORT){
        (void)vl_net_join_leave(false);
    }else if(e==WIFI_UI_KEEP && !vl_net_join_leave(true)){
        ui.page=prior; /* Recheck the actual acknowledgement, not a stale UI frame. */
    }
    changed_app(prior);
    return true;
}

#include "xm_control.inc"
#include "update.inc"
static void go(mb_action_t a,int x,int y)
{
    if(a==ACT_NONE)return;
    if(ui.page==CALIBRATE && (a==ACT_UPDATE || ui.update.state!=UP_CLOSED)){
        ota_action(a);return;
    }
    if(a==ACT_SHADE){ui.shade=!ui.shade && mb_shade_allowed(&ui);return;}
    if(a==ACT_VOL_DN || a==ACT_VOL_UP || a==ACT_LIGHT_DN || a==ACT_LIGHT_UP){
        unsigned changed=mb_pref_action(&ui.pref,a);
        if(changed&MB_PREF_VOLUME)mb_volume(ui.pref.volume);
        if(changed&MB_PREF_BRIGHTNESS)light(ui.pref.brightness);
        if(changed&MB_PREF_SAVE)save_at=esp_timer_get_time()+1500000;
        return;
    }
    if(ui.shade && a!=ACT_LISTEN_LOCK && (a<ACT_MINI_OPEN || a>ACT_MINI_STOP))return;
    if(a==ACT_THEME && ui.page==CALIBRATE){
        ui.courtyard=!ui.courtyard;
        ui.prefs_error=!mb_theme_store(ui.courtyard,has_nvs);
        return;
    }
    if(a==ACT_CHAT_INTERRUPT){
        bool resume=mb_resume_after_tap(&ui);
        taskENTER_CRITICAL(&pub_lock);
        bool valid=pub.ai_visible && !pub.popup_until && !pub.binding[0] && vl_ai_current() &&
                   (pub.status==ST_THINKING || pub.status==ST_SPEAKING);
        if(valid){
            pub.shortcut=ACT_NONE;pub.chat_active=false;
            mb_speech_reset(&pub.speech);caption_clear_locked();
        }
        taskEXIT_CRITICAL(&pub_lock);
        if(valid){
            ui.chat_active=false;
            if(resume)start_dialog();else vl_cancel();
        }
        return;
    }
    if(a==ACT_CHAT_START){start_dialog();return;}
    if(a==ACT_PTT_STOP){mb_mask_cancel(&actor,&ui);vl_ptt(false);return;}
    mb_page_t prior=ui.page;
    if(mb_mini_action(&ui,a)){
        if(prior!=ui.page){changed_app(prior);mb_pause();}
        return;
    }
    if(prior==LIVE_TV && a!=ACT_DESKTOP && a!=ACT_VOL_DN && a!=ACT_VOL_UP && a!=ACT_MUTE){
        int command=mb_tv_control(&ui.tv,a);
        if(command>=0)mb_tv_tune(&ui.tv,command);
        return;
    }
    if(mb_apps_action(&ui,a)){
        if(prior!=ui.page){
            changed_app(prior);mb_pause();
            if(ui.page==NETEASE){
                if(++ne_ticket==0)ne_ticket=1;
                ne_resume(&ui);
            }
            if(ui.page==HOME){
                mb_role_enter(&actor,&ui,esp_timer_get_time());
                if(a==ACT_APP_AI)start_dialog();
            }
            if(ui.page==DESKTOP)vl_cancel();
            study_deadline(prior,ui.study.card);
        }
        return;
    }
    if((prior==RADIO || prior==PODCAST) && a!=ACT_VOL_UP && a!=ACT_VOL_DN){
        if(prior==PODCAST && ui.ne.state==NE_ENTRY && xm_control(&ui,a))return;
        if(a==ACT_SETTINGS || (a==ACT_BACK && ui.ne.state==NE_ENTRY)){
            ui.page=a==ACT_SETTINGS?CALIBRATE:DESKTOP;changed_app(prior);
        }else media_control(&ui,a);
        return;
    }
    if(prior==PLAYER && a==ACT_NETEASE){
        mb_pause();
        ui.page=NETEASE;ui.ne_pod_home=false;ui.ne_desktop=false;ui.ne=(ne_view_t){.state=NE_ENTRY};
        ne_resume(&ui);
        if(++ne_ticket==0)ne_ticket=1;
        changed_app(prior);
        ESP_LOGI(TAG,"NetEase landing entered");
        return;
    }
    if(prior==NETEASE && a!=ACT_VOL_UP && a!=ACT_VOL_DN){
        if(a==ACT_BACK && ne_back_inside(&ui.ne))ne_control(&ui,ACT_BACK);
        else if(a==ACT_BACK || a==ACT_SETTINGS){
            ui.page=a==ACT_SETTINGS?CALIBRATE:ui.ne_desktop?DESKTOP:PLAYER;changed_app(prior);
        }else ne_control(&ui,a);
        return;
    }
    if(mb_aq_action(&ui,a,x,y))return;
    if(prior==XZ_SETUP && a==ACT_BIND_CANCEL){stop_binding(false);return;}
    if(prior==XZ_SETUP && (a==ACT_BACK || a==ACT_NET_HOST)){
        if(binding_watch.until || ui.binding[0])stop_binding(false);
        ui.bind_timeout=false;
    }
    if(ui.binding[0]){
        if(a==ACT_BACK){show_code(NULL);vl_cancel();}
        return;
    }
    if(ui.chat_popup){
        if(a==ACT_POPUP_CLOSE){dismiss_popup(true);if(ui.role.selected==MB_ROLE_FACE)mb_mask_reveal(&actor,&ui,esp_timer_get_time(),false);}
        return;
    }
    if(wifi_action(a))return;
    vl_net_event_t request;
    if(mb_system_action(&ui,a,&request)){
        changed_app(prior);
        if((a==ACT_AUTO_TOGGLE || a==ACT_CHAT_TOGGLE) && prior==XZ_SETUP)save_pref();
        if(a==ACT_CAPTION_TOGGLE && prior==XZ_SETUP){
            taskENTER_CRITICAL(&pub_lock);
            pub.caption_enabled=ui.caption_enabled;
            caption_clear_locked();
            taskEXIT_CRITICAL(&pub_lock);
            ui.prefs_error=!mb_caption_pref_store(ui.caption_enabled,has_nvs);
        }
        if(request==VL_NET_BIND){
            taskENTER_CRITICAL(&pub_lock);
            pub.accept_code=true;pub.issue=VL_CHAT_OK;
            taskEXIT_CRITICAL(&pub_lock);
            ui.bind_timeout=false;ui.issue=VL_CHAT_OK;
            if(vl_net_request(request)){
                binding_watch=(mb_bind_watch_t){.until=esp_timer_get_time()+20000000LL};
                ui.bind_seconds=20;
                ui.net.pending=true;
            }else stop_binding(false);
        }else if(request!=VL_NET_NONE)(void)vl_net_request(request);
        return;
    }
    if(ui.page==PET_MENU){
        if(a==ACT_PET_WAKE){
            ui.role.wake_enabled=!ui.role.wake_enabled;
            ui.role.wake_error=false;
        }else if(a==ACT_BACK){
            ui.page=HOME;
            mb_role_enter(&actor,&ui,esp_timer_get_time());
        }else if(a==ACT_PET_FEED){
            mb_pet_feed(&actor,&ui,esp_timer_get_time());
        }
        changed_app(prior);
        return;
    }
    if(ui.page==ROLE_PICKER){
        mb_role_pick_action(&ui,a,has_nvs);
        changed_app(prior);
        return;
    }
    if(prior==HOME){
        if(a==ACT_MASK_REVEAL){mb_mask_reveal(&actor,&ui,esp_timer_get_time(),true);return;}
        if(a==ACT_MASK_TOUCH){mb_mask_touch(&actor,&ui,x,y,esp_timer_get_time());return;}
        if(a==ACT_MASK_PLAY){mb_mask_play(&actor,&ui,esp_timer_get_time());return;}
        if(a==ACT_PET_MENU){
            ui.page=PET_MENU;changed_app(prior);mb_pause();return;
        }
        if(a==ACT_ROLE_HELLO || a==ACT_ROLE_PLAY || a==ACT_ROLE_CHEER){
            mb_role_request(&actor,&ui,a,esp_timer_get_time());return;
        }
    }
    if(study_action(a))return;
    if(ui.page==PLAYROOM){
        if(a==ACT_BACK && ui.arcade.mode==AR_MENU)ui.page=DESKTOP;
        else if(ui.arcade.mode==AR_JUMP && !(a==ACT_BACK && ui.jump.phase==JUMP_MENU))
            mb_jump_action(&ui.jump,a,esp_timer_get_time());
        else ar_action(&ui.arcade,a,esp_timer_get_time());
        changed_app(prior);
        return;
    }
    if(ui.page==PRISM){
        if(a==ACT_NEXT)ui.prism_card=(unsigned)mb_card_step(ui.prism_card,true);
        return;
    }
    if(a==ACT_FACE)return;
    int selection;
    if(prior==CHOOSER && mb_navigate(&ui,a,&selection)){
        if(selection>=0){
            ui.choose_study=false;
            mb_study_show(&ui,(unsigned)selection);
            study_deadline(prior,ui.study.card);
        }
        changed_app(prior);
        return;
    }
    switch(a) {
    case ACT_PTT:
        if(ui.page!=HOME || !ui.online)break;
        stop_wake();
        dismiss_popup(false);
        taskENTER_CRITICAL(&pub_lock);
        pub.continuous=ui.pref.continuous;
        taskEXIT_CRITICAL(&pub_lock);
        mb_pause();
        actor.local=ROLE_IDLE;
        {
            if(mb_mask_visible(&ui)){
                if(mb_mask_arm(&actor,&ui,esp_timer_get_time())){
                    if(++mask_serial==0)++mask_serial;
                }
            }else vl_ptt(true);
        }
        break;
    case ACT_PRISM_SETUP:if(ui.page==CALIBRATE)ui.page=PRISM_SETUP;break;
    case ACT_BACK:
        if(ui.page==CHOOSER)ui.page=STUDY_MENU;
        else if(ui.page==PRISM_SETUP)ui.page=CALIBRATE;
        ui.choose_study=false;
        break;
    case ACT_PRISM:
        if(ui.page==PRISM_SETUP){ui.prism_card=ui.study.card<MB_STUDY_RICH?ui.study.card:0;ui.page=PRISM;}
        break;
    case ACT_PLAY:if(ui.page==PLAYER)mb_toggle();break;
    case ACT_SONG_BACK:if(ui.page==PLAYER)mb_song(-1);break;
    case ACT_SONG_NEXT:if(ui.page==PLAYER)mb_song(1);break;
    default:{
        unsigned changed=mb_pref_action(&ui.pref,a);
        if(changed&MB_PREF_VOLUME)mb_volume(ui.pref.volume);
        if(changed&MB_PREF_BRIGHTNESS)light(ui.pref.brightness);
        if(changed&MB_PREF_SAVE)save_at=esp_timer_get_time()+1500000;
        break;
    }
    }
    changed_app(prior);
}
// After boot only the voice worker calls this, on an explicit TF request.
static bool card_mounted;
static bool ensure_card(void)
{
    if(!card_mounted)card_mounted=bsp_sdcard_mount()==ESP_OK;
    return card_mounted;
}
void app_main(void)
{
    ota_boot();
    vl_voice_boot();
    // Never auto-erase the user's NVS. A missing settings partition is nonfatal.
    has_nvs=nvs_flash_init()==ESP_OK;
    mb_history_init(&ui);
    ui.prefs_error=!mb_pref_load(&ui.pref,has_nvs);
    if(!mb_theme_load(&ui.courtyard,has_nvs))ui.prefs_error=true;
    if(!mb_caption_pref_load(&ui.caption_enabled,has_nvs))ui.prefs_error=true;
    pub.caption_enabled=ui.caption_enabled;
    mb_study_load(&ui.study,has_nvs);
    mb_role_load(&ui.role,has_nvs);
    mb_bond_load(&ui.role,has_nvs);
    if(!bsp_display_start()){ESP_LOGE(TAG,"Display initialization failed");ota_confirm(false);return;}
    if(!lock_ui(-1)){ota_confirm(false);return;}
    touch=bsp_display_get_input_dev();
    lv_display_t *display=lv_display_get_default();
    // Keep the large framebuffers in PSRAM. Use small, DMA-capable RGB565
    // strips for the panel, avoiding a 48 KB bounce allocation per SPI flush.
    const size_t strip=MB_W*8*sizeof(uint16_t);
    uint32_t caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA|MALLOC_CAP_8BIT;
    void *a=heap_caps_aligned_alloc(64,strip,caps);
    void *b=a?heap_caps_aligned_alloc(64,strip,caps):NULL;
    if(a)lv_display_set_buffers(display,a,b,strip,LV_DISPLAY_RENDER_MODE_PARTIAL);
    ESP_LOGI(TAG,"Display DMA strips=%d largest=%u",!!a+!!b,(unsigned)heap_caps_get_largest_free_block(caps));
    lv_display_add_event_cb(display,mask_display_event,LV_EVENT_REFR_START,NULL);
    lv_display_add_event_cb(display,mask_display_event,LV_EVENT_FLUSH_FINISH,NULL);
    lv_display_add_event_cb(display,mask_display_event,LV_EVENT_REFR_READY,NULL);
    lv_obj_t *root=lv_screen_active();
    lv_obj_remove_flag(root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root,lv_color_black(),0);
    screen=lv_image_create(root);
    lv_obj_set_pos(screen,0,0);
    for(unsigned i=0;i<2;i++) {
        image[i].header=(lv_image_header_t){.magic=LV_IMAGE_HEADER_MAGIC,.cf=LV_COLOR_FORMAT_RGB565,
            .w=MB_W,.h=MB_H,.stride=MB_W*2};
        image[i].data_size=FRAME_BYTES;
        image[i].data=heap_caps_calloc(1,FRAME_BYTES,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!image[i].data){esp_lv_adapter_unlock();ESP_LOGE(TAG,"Need PSRAM framebuffer");ota_confirm(false);return;}
    }
    esp_lv_adapter_unlock();
    light(ui.pref.brightness);
    bool retry_frame=!render();
    gpio_config_t input={.pin_bit_mask=(1ULL<<KEY)|(1ULL<<GPIO_NUM_0),.mode=GPIO_MODE_INPUT,.pull_up_en=GPIO_PULLUP_ENABLE};
    gpio_config(&input);
    status_init();
    bool available=mb_sound_start(ui.pref.volume);
    card_mounted=mb_mount();
    if(card_mounted)mb_tv_probe(&ui.tv);
    const vl_io_t io={.mic_read=available?voice_input:NULL,.speaker_write=available?voice_output:NULL,
        .show_card=hosted_popup,.status=status,.binding_code=show_code,.ensure_card=ensure_card,.emotion=reply_emotion,.issue=chat_issue,
        .followup=available?followup:NULL,.caption=hosted_caption,.hosted_write=available?hosted_output:NULL,
        .hosted_drain=available?hosted_drain:NULL,.hosted_status=hosted_status};
    bool voice_ready=vl_init(&io)==ESP_OK;
    if(!voice_ready)status(VL_ERROR);
    int64_t confirm_at=esp_timer_get_time()+8000000;
    last_action=esp_timer_get_time();
    lv_point_t p={0};
    static mb_view_t before;
    before=ui;
    mb_input_t controls={.wake=wake};
    for(;;) {
        int64_t now=esp_timer_get_time();
        copy_status(now);
        if(ota_trial && now>=confirm_at)ota_confirm(has_nvs && touch && !retry_frame && voice_ready);
        ota_tick(now);
        if(ui.page==HOME){
            taskENTER_CRITICAL(&pub_lock);
            mb_action_t shortcut=pub.shortcut;
            pub.shortcut=ACT_NONE;
            if(shortcut && (!vl_ai_current() || !pub.ai_visible || pub.popup_until || pub.binding[0]))
                shortcut=ACT_NONE;
            taskEXIT_CRITICAL(&pub_lock);
            if(shortcut==ACT_VOL_DN || shortcut==ACT_VOL_UP){
                go(shortcut,0,0);mb_volume_feedback(&ui,shortcut,now);
            }else if(shortcut!=ACT_NONE){
                go(ACT_DESKTOP,0,0);
                if(ui.page==DESKTOP && shortcut!=ACT_DESKTOP)go(shortcut,0,0);
            }
        }
        // The worker only starts a silent restore on entry to the AI page.
        if(ui.page==HOME && before.page==HOME && before.net.host==VL_HOST_BINDING &&
           ui.net.host_saved && !sleeping && !dimmed && mb_auto_dialog(&ui))
            start_dialog();
        if(ui.page==NETEASE && ui.ne.state==NE_ENTRY && !ui.ne.entry_painted){
            taskENTER_CRITICAL(&pub_lock);
            ne_landing_observe(&ui.ne,&ne_paint,ne_ticket);
            taskEXIT_CRITICAL(&pub_lock);
        }
        // State codes only. Never log SSIDs, passwords, activation codes or server data.
        if(ui.net.wifi!=before.net.wifi || ui.net.host!=before.net.host ||
           ui.net.pending!=before.net.pending || ui.wifi.issue!=before.wifi.issue || ui.issue!=before.issue)
            ESP_LOGI(TAG,"Net wifi=%u host=%u pending=%d link=%d chat=%d",ui.net.wifi,ui.net.host,
                     ui.net.pending,(int)ui.wifi.issue,(int)ui.issue);
        if((ui.page==HOME && ui.status!=before.status && ui.status!=ST_OFFLINE) ||
           (!before.binding[0] && ui.binding[0]) || (!before.chat_popup && ui.chat_popup))wake(now);
        if(touch && lock_ui(40)) {
            lv_indev_get_point(touch,&p);
            bool down=lv_indev_get_state(touch)==LV_INDEV_STATE_PRESSED;
            esp_lv_adapter_unlock();
            go(mb_touch(&controls,&ui,down,p.x,p.y,now),p.x,p.y);
        }
        go(mb_key(&controls,&ui,gpio_get_level(KEY)==0,now),0,0);
        mb_action_t side=board_poll(&ui,now);
        if(side!=ACT_NONE && wake(now))side=ACT_NONE;
        if(side!=ACT_NONE)go(side,0,0);
        mb_volume_feedback(&ui,side,now);
        if(ui.page==PLAYROOM){
            if(ui.arcade.mode==AR_JUMP){
                mb_jump_tick(&ui.jump,now);
                if(ui.jump.phase==JUMP_AIR || ui.jump.phase==JUMP_HOLD)wake(now);
            }else{
                ar_tick(&ui.arcade,now);
                if(ui.arcade.mode==AR_SNAKE && ui.arcade.running && !ui.arcade.over && !ui.arcade.paused)wake(now);
            }
        }
        if(ui.page==NET_PASSWORD)mb_wifi_visibility_tick(&ui.wifi,&wifi_keys,now);
        if(save_at && now>=save_at)save_pref();
        if(study_save_at && now>=study_save_at){mb_study_flush(&ui.study,has_nvs);study_save_at=0;}
        mb_tv_tick(&ui);
        ne_tick(&ui);
        mb_history_sync(&ui,now,before.page!=ui.page || before.mini.owner!=ui.mini.owner ||
            (before.ne.state==NE_PLAYING && ui.ne.state!=NE_PLAYING));
        if(ui.page==PODCAST && ui.xm.mode==XM_SCAN){xm_tick(&ui);wake(now);}
        if((ui.page==NETEASE || ui.page==RADIO || ui.page==PODCAST || ui.page==HOME) &&
           (before.page!=ui.page || before.ne.state!=ui.ne.state || before.status!=ui.status))
            ESP_LOGI(TAG,"App=%d media=%u wifi=%u host=%u voice=%u heap=%u largest=%u stack=%u",
                (int)ui.page,(unsigned)ui.ne.state,ui.net.wifi,ui.net.host,(unsigned)ui.status,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
                (unsigned)uxTaskGetStackHighWaterMark(NULL));
        if(ui.page==NETEASE && (ui.ne.state==NE_SCAN || ui.ne.state==NE_CONFIRM ||
            ui.ne.prism))wake(now);
        if(ui.page==LIVE_TV && ui.tv.state==MBTV_LIVE && ui.tv.pixels){
            now=esp_timer_get_time();wake(now);
        }
        if(mb_ai_awake(&ui))wake(now);
        mb_listen_idle(&ui,!controls.pressed && !controls.raw && now-last_action>mb_dim_after(&ui));
        if(!sleeping)ne_picture_tick(&ui);
        if(!dimmed && now-last_action>mb_dim_after(&ui)){light(9);dimmed=true;}
        if(!sleeping && !ui.role.wake_active && now-last_action>mb_sleep_after(&ui)){
            if(mb_wifi_page(ui.page)){
                mb_page_t prior=ui.page;ui.page=NET_SETUP;changed_app(prior);
            }
            ui.shade=false;
            light(0);sleeping=true;
        }
        if(before.role.bond!=ui.role.bond)mb_bond_save(&ui.role,has_nvs);
        poll_wake(&controls,now);
        if(controls.pressed || controls.raw || controls.owner)mb_mask_keep(&actor,&ui,now);
        mb_role_tick(&actor,&ui,now,mouth_level,false,dimmed || sleeping);
        if(ui.page==HOME){
            taskENTER_CRITICAL(&pub_lock);
            const mb_ai_frame_t shown=ai_paint.shown;
            const int64_t changed=pub.voice_changed;
            taskEXIT_CRITICAL(&pub_lock);
            if(shown.revision && shown.revision!=ai_reported && shown.revision==ui.voice_revision){
                ai_reported=shown.revision;
                ESP_LOGI(TAG,"Voice frame rev=%u status=%u lag_ms=%u",shown.revision,
                         (unsigned)shown.status,(unsigned)((shown.shown-shown.changed)/1000));
            }
            if(!sleeping && shown.revision!=ui.voice_revision && now-changed>=250000 && now>=ai_retry_at){
                retry_frame=true;ai_retry_at=now+250000;
            }
        }
        mb_aq_tick(&aq_clock,&ui,now,dimmed || sleeping);
        if(!mb_shade_allowed(&ui))ui.shade=false;
        if(sleeping && ui.mini.locked){
            /* No framebuffer work while listening with the panel off. */
            before=ui;retry_frame=true;
        }else if((retry_frame || memcmp(&before,&ui,sizeof(ui))) && render()) {
            retry_frame=false;
            if(before.wifi.reveal || (before.ne.state==NE_SCAN && ui.ne.state!=NE_SCAN) || (before.binding[0] && !ui.binding[0]) || (mb_wifi_page(before.page) && !mb_wifi_page(ui.page))) {
                memset((void *)image[frame^1].data,0,FRAME_BYTES);
            }
            before=ui;
        }
        mask_guard_poll(&controls);
        vTaskDelay(pdMS_TO_TICKS(17));
    }
}
