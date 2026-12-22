#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#define VL_TEST_TASK_STACK 1
#include "../voice_learning.c"


static size_t reads,release_at,cancel_at,network_calls,expected,wipes;
static bool codec_ready,codec_unavailable;
static unsigned codec_begins,codec_ends;
bool vl_codec_begin(void){
    assert(!codec_ready);
    codec_begins++;
    if(codec_unavailable)return false;
    codec_ready=true;return true;
}
bool vl_codec_margin(void){return true;} /* protocol-only follow-up stub; the lane fixture exercises the real guard */
void vl_codec_end(void){assert(codec_ready);codec_ready=false;codec_ends++;}
static int64_t now;
static vl_status_t visible=VL_OFFLINE;
static unsigned status_count;
static bool mic=false, leave_on_read;
static unsigned provider_checks,wifi_checks;

int64_t esp_timer_get_time(void) {return now;}
void *heap_caps_calloc(size_t count,size_t bytes,int flags)
{
    (void)flags;
    assert(count==VL_DIALOG_SAMPLES && bytes==sizeof(int16_t));
    return calloc(count,bytes);
}
void heap_caps_free(void *buffer)
{
    uint8_t *mem=buffer;
    for(size_t i=0;i<VL_DIALOG_SAMPLES*sizeof(int16_t);i++) assert(mem[i]==0);
    wipes++;
    free(buffer);
}

static void status(vl_status_t value)
{
    ++status_count;
    visible=value;
    mic=(value==VL_LISTENING);
}

static int read_fake(int16_t *frame,size_t n)
{
    assert(codec_ready && mic && visible==VL_LISTENING && capturing());
    assert(n>0 && n<=256);
    ++reads;
    for (size_t i=0;i<n;i++) frame[i]=7;
    if (reads==release_at) {
        vl_ptt(false);
        for (size_t i=0;i<n;i++) frame[i]=99; /* released in flight */
    }
    if (reads==cancel_at){if(leave_on_read)vl_set_scope(VL_SCOPE_QUIET);else vl_cancel();}
    now += 16000;
    return (int)n;
}
void vl_bridge_start(void) {}
bool vl_bridge_exchange(const int16_t *p,size_t n,vl_lesson_t l,vl_reply_t *a,bool (*active)(void))
{ (void)p;(void)n;(void)l;(void)a;(void)active;assert(!"wrong provider");return false; }
bool xz_configured(void) {return true;}
bool xz_bound(void) {return true;}
bool xz_pair(void) {return true;}
static unsigned resume_checks;
bool xz_resume_verified(void){++resume_checks;return true;}
bool xz_setup(const vl_io_t *io,bool (*active)(void)) {(void)io;assert(active());provider_checks++;return true;}
bool vl_wifi_ready(void) {wifi_checks++;return true;}
bool vl_wifi_retry(void) {return false;}
static unsigned joins,stops,scan_begins,scan_takes,scan_cancels;
static bool allow_fixture_join,fixture_join_ok;
static vl_scan_radio_status_t begin_result=VL_SCAN_RADIO_PENDING,take_result=VL_SCAN_RADIO_PENDING;
static const char fixture_pass[]="QA-only_1";
static const vl_scan_radio_result_t fixture_results[]={
    {.ssid="Fixture-Low",.rssi=-73,.channel=6,.security=2},
    {.ssid="Fixture-Family",.rssi=-90,.channel=11,.security=2},
    {.ssid="Fixture-Family",.rssi=-43,.channel=1,.security=2},
    {.ssid="Fixture-Open",.rssi=-24,.channel=9,.security=0},
    {.ssid="",.rssi=-21,.channel=5,.security=2},
    {.ssid="Fixture-Unsupported",.rssi=-20,.channel=4,.security=3},
    {.ssid="Fixture-\x7f",.rssi=-17,.channel=2,.security=2},
    {.ssid="Fixture-Invalid-Channel",.rssi=-16,.channel=0,.security=2},
};
bool vl_wifi_begin(const char *s,const char *p)
{
    assert(allow_fixture_join && !mic);
    assert(!strcmp(s,"Fixture-Family") && !strcmp(p,fixture_pass));
    joins++;
    return fixture_join_ok;
}
bool vl_wifi_end(void){stops++;return true;}
vl_scan_radio_status_t vl_wifi_scan_begin(void){assert(!mic);scan_begins++;return begin_result;}
vl_scan_radio_status_t vl_wifi_scan_take(vl_scan_radio_result_t *out,unsigned limit,unsigned *count)
{
    assert(!mic && limit==VL_SCAN_LIMIT);
    scan_takes++;
    *count=0;
    if(take_result==VL_SCAN_RADIO_DONE){
        memcpy(out,fixture_results,sizeof(fixture_results));
        *count=sizeof(fixture_results)/sizeof(fixture_results[0]);
    }
    return take_result;
}
void vl_wifi_scan_cancel(void){scan_cancels++;}
void xz_disable(void){}
vl_sta_start_t vl_profile_load(vl_profile_t *p){memset(p,0,sizeof(*p));assert(!"no real card");return VL_STA_MISSING;}
void vl_secret_clear(void *p,size_t n){memset(p,0,n);}
bool xz_turn(int16_t *p,size_t n,size_t capacity)
{
    assert(capacity==VL_DIALOG_SAMPLES);
    assert(codec_ready);
    ++network_calls;
    assert(!mic && visible==VL_THINKING && n==expected && n<=VL_DIALOG_SAMPLES);
    for (size_t i=0;i<n;i++) assert(p[i]==7);
    return true;
}
static void fake_show(const char *g,const char *p){(void)g;(void)p;}

static void run(size_t stop,size_t cancel,size_t expected_samples)
{
    size_t before=wipes;
    release_at=stop;cancel_at=cancel;expected=expected_samples;network_calls=reads=status_count=0;
    vl_ptt(false); vl_ptt(true);
    state.active_generation=state.pending.generation;
    state.pending.kind=NONE;
    assert(from_mic());
    assert(network_calls==(expected>0));
    assert(!mic && status_count>=2 && before+1==wipes);
    if (stop) assert(reads==stop);
    if (cancel) assert(reads==cancel);
    vl_ptt(false);
}
static unsigned written,blocks;
static bool cancel_after_one;
static int write_fake(const int16_t *pcm,size_t n)
{
    assert(!capturing() && !mic && visible==VL_SPEAKING && pcm && n && n<=VL_FRAME);
    written+=n;blocks++;
    if(cancel_after_one)vl_cancel();
    return (int)n;
}
static void start_clip(unsigned id){
    written=blocks=0;
    vl_game_clip(id);
    assert(!state.down && state.pending.kind==LOCAL_GAME && state.pending.card==id && vl_busy());
    state.active_generation=state.pending.generation;
    state.pending.kind=NONE;
}
static void test_games(void)
{
    vl_set_scope(VL_SCOPE_GAME);
    size_t old_reads=reads,old_network=network_calls;
    state.io.speaker_write=write_fake;
    for(unsigned id=0;id<GAME_CLIP_COUNT;id++){
        start_clip(id);
        assert(local_game(id));
        unsigned n=VL_GAME_BASE+id;
        assert(written==2u*(vl_clip_offsets[n+1]-vl_clip_offsets[n]) && blocks>1);
    }
    uint32_t last=state.pending.generation;
    vl_game_clip(GAME_CLIP_COUNT);
    assert(state.pending.generation==last && !local_game(GAME_CLIP_COUNT));
    start_clip(GAME_CLIP_FORK);
    cancel_after_one=true;
    assert(!local_game(GAME_CLIP_FORK) && blocks==1);
    cancel_after_one=false;
    start_clip(GAME_CLIP_BOAT);
    vl_game_clip(GAME_CLIP_TRAIL);
    assert(!local_game(GAME_CLIP_BOAT) && !blocks);
    assert(!state.down && reads==old_reads && network_calls==old_network && !mic);
    puts("OK: 13 real game clips played to fake output, no mic/network, invalid ID dropped, stop after one block, replacement before play");
}
static void activate_study(unsigned id)
{
    written=blocks=0;
    vl_study_clip(id);
    assert(!state.down && state.pending.kind==LOCAL_STUDY && state.pending.card==id && vl_busy());
    state.active_generation=state.pending.generation;
    state.pending.kind=NONE;
}
static void test_study(void)
{
    size_t old_reads=reads,old_network=network_calls;
    vl_set_scope(VL_SCOPE_AI);
    vl_ptt(true);
    state.active_generation=state.pending.generation;
    assert(capturing());
    vl_set_scope(VL_SCOPE_STUDY);
    assert(state.scope==VL_SCOPE_STUDY && !capturing() && !current() && state.pending.kind==CANCEL);
    uint32_t cancelled=state.pending.generation;
    vl_ptt(true);vl_next();vl_repeat();vl_select(0);vl_game_clip(0);
    vl_study_clip(VL_CARD_COUNT);vl_study_clip(999);
    assert(state.pending.generation==cancelled && !state.down);
    for(unsigned i=0;i<VL_CARD_COUNT;i++){
        activate_study(i);
        assert(local_study(i) && blocks>0);
        unsigned lead=2u*(vl_prefix_offsets[i+1]-vl_prefix_offsets[i]);
        assert(written==(lead?lead+2560:0)+2u*(vl_clip_offsets[i+1]-vl_clip_offsets[i]));
    }
    activate_study(0);
    cancel_after_one=true;
    assert(!local_study(0) && blocks==1);
    cancel_after_one=false;
    activate_study(VL_CARD_COUNT-1);
    vl_set_scope(VL_SCOPE_QUIET);
    assert(state.scope==VL_SCOPE_QUIET && state.pending.kind==CANCEL && !local_study(VL_CARD_COUNT-1) && !blocks);
    cancelled=state.pending.generation;
    vl_study_clip(0);
    assert(state.pending.generation==cancelled && old_reads==reads && old_network==network_calls);
    vl_ptt(true);vl_game_clip(0);vl_next();
    assert(state.pending.generation==cancelled);
    vl_set_scope(VL_SCOPE_AI);
    vl_ptt(true);
    assert(state.pending.kind==PTT && state.down);
    vl_ptt(false);
    puts("OK: study gate cancels old PTT, suppresses non-local commands, plays verified first glyph then example for 120 cards with fake audio, never captures or calls a provider, cancellation/exit and normal voice restored");
}
static void assert_no_queued_password(void)
{
    const unsigned char *p=(const void *)&state.join;
    for(unsigned i=0;i<sizeof(state.join);i++)assert(!p[i]);
}
static void delivered_fixture_join(void)
{
    /* Same queue handoff as the worker, still using only synthetic transport. */
    assert(state.net_event==VL_NET_JOIN);
    vl_queued_join_t local=state.join;
    vl_secret_clear(&state.join,sizeof(state.join));
    state.net_event=VL_NET_NONE;
    state.net_busy=true;
    state.active_generation=state.pending.generation;
    apply_manual(&local);
    vl_secret_clear(&local,sizeof(local));
    state.net_busy=false;
    assert_no_queued_password();
}
static void test_scan_and_join(void)
{
    vl_set_scope(VL_SCOPE_QUIET);
    state.net_event=VL_NET_NONE;
    system_net=(vl_net_model_t){0};
    state.net_status=system_net.info;
    scan_job_t job={0};now=100;
    scan_service(&job,now);
    assert(!scan_begins && !joins && !vl_net_scan_start());
    assert(!vl_net_request(VL_NET_JOIN) && !vl_net_join(1,0,fixture_pass));
    vl_set_scope(VL_SCOPE_SYSTEM);
    assert(vl_net_scan_start() && !vl_net_scan_start());
    assert(!scan_begins && vl_net_scan_snapshot().status==VL_SCAN_WAIT);
    vl_set_scope(VL_SCOPE_AI);scan_service(&job,now);
    assert(!scan_begins && !joins && vl_net_scan_snapshot().status==VL_SCAN_OFF);
    vl_set_scope(VL_SCOPE_SYSTEM);
    assert(vl_net_scan_start());
    scan_service(&job,now);
    assert(scan_begins==1 && scan_takes==1 && !scan_cancels && job.generation);
    // Select TF while the driver is still scanning. A late scan result
    // must not publish networks or cancel the already requested TF join.
    assert(vl_net_request(VL_NET_CONNECT) && vl_net_snapshot().pending);
    assert(!vl_net_request(VL_NET_CONNECT) && vl_net_scan_snapshot().status==VL_SCAN_OFF);
    vl_net_scan_clear();
    take_result=VL_SCAN_RADIO_DONE;
    scan_service(&job,now+=100000);
    assert(scan_cancels==1 && scan_takes==1 && !job.generation && vl_net_scan_snapshot().status==VL_SCAN_OFF);
    assert(state.net_event==VL_NET_CONNECT && !joins);
    vl_set_scope(VL_SCOPE_QUIET);
    assert(state.net_event==VL_NET_NONE);
    vl_set_scope(VL_SCOPE_SYSTEM);
    begin_result=VL_SCAN_RADIO_BUSY;
    assert(vl_net_scan_start());
    scan_service(&job,now);scan_service(&job,now+=50000);
    assert(scan_begins==2 && vl_net_scan_snapshot().status==VL_SCAN_BUSY && !joins);
    begin_result=VL_SCAN_RADIO_PENDING;
    take_result=VL_SCAN_RADIO_PENDING;
    assert(vl_net_scan_start());
    scan_service(&job,now);scan_service(&job,now+=12000001);
    assert(scan_begins==3 && scan_cancels==2 && vl_net_scan_snapshot().status==VL_SCAN_TIMEOUT);
    unsigned was_provider=provider_checks;
    take_result=VL_SCAN_RADIO_DONE;
    assert(vl_net_scan_start());
    scan_service(&job,now);
    vl_scan_info_t s=vl_net_scan_snapshot();
    vl_scan_info_t view={0};vl_net_scan_sync(&view);
    assert(view.count==2 && view.generation==s.generation && view.status==s.status);
    assert(s.status==VL_SCAN_READY && s.count==2 && !job.generation && !joins);
    assert(!strcmp(s.ap[0].ssid,"Fixture-Family") && s.ap[0].rssi==-43 && s.ap[0].channel==1);
    assert(!strcmp(s.ap[1].ssid,"Fixture-Low") && s.ap[1].rssi==-73);
    assert(!vl_net_join_named(s.generation-1,"Fixture",fixture_pass));
    assert(!vl_net_join_named(s.generation,"",fixture_pass));
    assert(!vl_net_join_named(s.generation,"012345678901234567890123456789012",fixture_pass));
    assert(!vl_net_join_named(s.generation,"Fixture","bad"));
    assert(vl_net_join_named(s.generation,"Fixture hidden",fixture_pass));
    assert(!strcmp(state.join.ssid,"Fixture hidden") && !joins);
    assert(vl_net_join_leave(false));
    assert_no_queued_password();
    assert(vl_net_scan_start());scan_service(&job,now);s=vl_net_scan_snapshot();
    assert(!vl_net_join(s.generation-1,0,fixture_pass));
    assert(!vl_net_join(s.generation,2,fixture_pass));
    assert(!vl_net_join(s.generation,0,"short") && !vl_net_join(s.generation,0,"中文 testing"));
    assert(vl_net_join(s.generation,0,fixture_pass) && state.touch_owned && !joins);
    assert(!vl_net_join(s.generation,0,fixture_pass));
    assert(vl_net_join_leave(false) && !state.touch_owned && state.net_event==VL_NET_NONE);
    assert_no_queued_password();
    // Driver accepts only a separate explicit join; wrong/failed association clears it.
    allow_fixture_join=true;
    assert(vl_net_scan_start());scan_service(&job,now);
    s=vl_net_scan_snapshot();assert(vl_net_join(s.generation,0,fixture_pass));
    delivered_fixture_join();
    assert(joins==1 && state.net_status.wifi==VL_WIFI_FAILED && !vl_net_join_leave(true));
    assert(vl_net_join_leave(false) && !state.touch_owned && state.net_event==VL_NET_NONE);
    fixture_join_ok=true;
    assert(vl_net_scan_start());scan_service(&job,now);
    s=vl_net_scan_snapshot();assert(vl_net_join(s.generation,0,fixture_pass));
    delivered_fixture_join(); /* no IP yet */
    assert(joins==2 && state.net_status.wifi==VL_WIFI_STARTING && !vl_net_join_leave(true));
    vl_set_scope(VL_SCOPE_QUIET);
    assert(state.net_event==VL_NET_DISCONNECT && !state.touch_owned);
    vl_net_apply(&system_net,&net_ops,state.net_event,now);
    state.net_event=VL_NET_NONE;
    assert(state.net_status.wifi==VL_WIFI_OFF);
    vl_set_scope(VL_SCOPE_SYSTEM);
    assert(vl_net_scan_start());scan_service(&job,now);
    s=vl_net_scan_snapshot();assert(vl_net_join(s.generation,0,fixture_pass));
    delivered_fixture_join();poll_system(VL_SCOPE_SYSTEM);
    assert(joins==3 && state.net_status.wifi==VL_WIFI_UP && vl_net_join_leave(true));
    assert(state.net_status.host==VL_HOST_OFF && provider_checks==was_provider);
    vl_set_scope(VL_SCOPE_AI);
    assert(!network_ready(VL_SCOPE_AI) && !vl_net_scan_start() && state.net_event==VL_NET_NONE);
    assert_no_queued_password();
    puts("OK: explicit discovery/association only, no child app/boot scans, busy/timeout/back, stale scan rejection, sorted unique secured APs, failure and keep, secret wipe; hosted link still off");
}

#include <stdatomic.h>
typedef struct {
    xz_device_t *dev;
    atomic_bool fault;
    bool tts,heard,stop;
    int64_t last_play;
} stream_t;

static int turns,limit;
static void stream_status(stream_t *s,vl_status_t phase){(void)s;(void)phase;}
static bool upload(stream_t *s,const int16_t *pcm,size_t n)
{
    assert(!s->tts && !s->heard && !s->stop && n==VL_MIN_SAMPLES && pcm[0]==turns);
    turns++;
    return true;
}
static bool wait_for_reply(stream_t *s)
{
    s->tts=s->heard=s->stop=true;
    return true;
}
#include "../xz_turns.inc"

static int next_turn(int16_t *pcm,size_t capacity,bool (*active)(void *),void *context,bool first)
{
    assert(!first);
    assert(active(context) && capacity==VL_DIALOG_SAMPLES);
    if(limit<0)atomic_store(&((stream_t *)context)->fault,true);
    if(turns==limit)return 0;
    pcm[0]=turns;
    return VL_MIN_SAMPLES;
}
static void test_turns(void)
{
    static int16_t pcm[VL_DIALOG_SAMPLES];
    vl_io_t io={0};
    xz_device_t device={.active=current,.io=&io};
    stream_t stream={.dev=&device};
    assert(run_turns(&stream,pcm,VL_MIN_SAMPLES,VL_DIALOG_SAMPLES) && turns==1);
    io.followup=next_turn;
    turns=0;limit=3;
    assert(run_turns(&stream,pcm,VL_MIN_SAMPLES,VL_DIALOG_SAMPLES) && turns==3);
    turns=0;limit=-1;pcm[0]=0;
    assert(!run_turns(&stream,pcm,VL_MIN_SAMPLES,VL_DIALOG_SAMPLES) && turns==1);
    puts("PASS one-shot, three turns on one stream, no upload after disconnect");
}

static int auto_mode;
static int first_audio(int16_t *pcm,size_t cap,bool (*active)(void *),void *ctx,bool first)
{
    assert(first && cap==VL_DIALOG_SAMPLES && active(ctx) && !state.down);
    status(VL_LISTENING);
    for(size_t i=0;i<VL_MIN_SAMPLES;i++)pcm[i]=7;
    if(auto_mode==2)vl_cancel();
    status(auto_mode==0?VL_READY:VL_THINKING);
    return auto_mode==0?0:VL_MIN_SAMPLES;
}
static void reentry_generation(void)
{
    vl_set_scope(VL_SCOPE_QUIET);
    assert(!vl_ai_current() && !vl_ptt_active());
    vl_set_scope(VL_SCOPE_AI);
    vl_dialog();
    state.active_generation=state.pending.generation;
    state.busy=true;state.pending.kind=NONE;
    assert(vl_ai_current() && !vl_ptt_active());
    vl_set_scope(VL_SCOPE_QUIET);
    assert(!vl_ai_current() && !vl_ptt_active());
    vl_set_scope(VL_SCOPE_AI);vl_dialog();
    assert(!vl_ai_current()); /* new page alone cannot authorize an old worker */
    state.active_generation=state.pending.generation;state.pending.kind=NONE;
    assert(vl_ai_current());
    vl_set_scope(VL_SCOPE_SYSTEM);
    assert(!vl_ai_current() && !vl_ptt_active());
    const size_t previous=reads;
    vl_dialog();vl_ptt(true);
    assert(state.pending.kind==CANCEL && reads==previous);
    state.busy=false;
    vl_set_scope(VL_SCOPE_AI);
    puts("PASS generation guards deny late mic, playback and caption after exit/quick reentry");
}

static void automatic_paths(void)
{
    state.io.followup=first_audio;
    for(auto_mode=0;auto_mode<3;auto_mode++){
        vl_dialog();
        assert(state.pending.kind==DIALOG && !state.down);
        state.active_generation=state.pending.generation;
        state.pending.kind=NONE;
        expected=VL_MIN_SAMPLES;
        network_calls=0;
        size_t original=wipes;
        assert(from_dialog()==(auto_mode!=2));
        assert(!mic && network_calls==(auto_mode==1) && wipes==original+1);
    }
    state.io.followup=NULL;
    puts("PASS enter AI without PTT, silent timeout, one utterance and cancel before upload");
}
int main(void)
{
    test_turns();
    vl_io_t io={.mic_read=read_fake,.status=status,.show_card=fake_show};
    assert(vl_init(&io)==ESP_OK && !mic && !reads);
    assert(test_create_calls==1 && test_task_stack[0]==VL_LOCAL_STACK && !codec_ready && !codec_begins);
    for(unsigned i=0;i<=VL_STEP_RESOURCE;i++){
        uint32_t tag=vl_stage_word((vl_voice_step_t)i);
        assert(vl_stage_decode(tag,~tag)==i && vl_stage_decode(tag,~tag^1)==0);
    }
    assert(!vl_stage_decode(0x564c22ffu,~0x564c22ffu));
    uint32_t silent=state.pending.generation;
    vl_dialog();vl_ptt(true);vl_select(0);vl_game_clip(0);vl_study_clip(0);
    assert(silent==state.pending.generation && !state.down);
    assert(!network_ready(VL_SCOPE_QUIET) && !vl_net_request(VL_NET_CONNECT));
    assert(!network_ready(VL_SCOPE_GAME) && !network_ready(VL_SCOPE_STUDY));
    assert(!provider_checks && !wifi_checks && !network_calls);
    vl_set_scope(VL_SCOPE_SYSTEM);
    assert(vl_net_request(VL_NET_CONNECT) && state.net_event==VL_NET_CONNECT);
    vl_set_scope(VL_SCOPE_QUIET);assert(state.net_event==VL_NET_NONE);
    state.net_status=(vl_net_info_t){.wifi=VL_WIFI_UP,.host=VL_HOST_ENDPOINT};
    vl_set_scope(VL_SCOPE_SYSTEM);
    assert(vl_net_request(VL_NET_BIND));
    vl_net_cancel_bind();
    assert(!vl_net_snapshot().pending && state.net_event==VL_NET_NONE);
    assert(vl_net_request(VL_NET_BIND));
    state.net_event=VL_NET_NONE;
    state.net_busy=state.binding=true;
    state.bind_origin=VL_HOST_ENDPOINT;
    state.active_generation=state.pending.generation;
    state.net_status.host=VL_HOST_BINDING;
    assert(vl_net_snapshot().pending && current());
    vl_net_cancel_bind();
    assert(!current() && !vl_net_snapshot().pending && vl_net_snapshot().host==VL_HOST_ENDPOINT);
    state.bind_origin=VL_HOST_NEEDS_BIND;
    assert(!current() && !vl_net_snapshot().pending && vl_net_snapshot().host==VL_HOST_NEEDS_BIND);
    assert(vl_net_request(VL_NET_BIND) && vl_net_snapshot().pending);
    vl_net_cancel_bind();
    state.net_status.host=VL_HOST_ENDPOINT;state.net_busy=state.binding=false;
    assert(vl_net_request(VL_NET_FORGET));
    vl_set_scope(VL_SCOPE_QUIET);assert(state.net_event==VL_NET_FORGET);
    state.net_event=VL_NET_NONE;  /* subsequent tests simulate the isolated worker */
    vl_set_scope(VL_SCOPE_AI);
    state.active_generation=state.pending.generation;
    assert(!network_ready(VL_SCOPE_AI));
    system_net.info=state.net_status;
    assert(network_ready(VL_SCOPE_AI) && !provider_checks && !wifi_checks);
    assert(!network_ready(VL_SCOPE_QUIET));
    unsigned polls_before=wifi_checks;
    state.net_event=VL_NET_DISCONNECT;
    poll_system(VL_SCOPE_SYSTEM);
    state.net_event=VL_NET_FORGET;
    poll_system(VL_SCOPE_AI);
    state.net_event=VL_NET_NONE;
    state.touch_owned=true;
    poll_system(VL_SCOPE_AI);
    assert(wifi_checks==polls_before);
    state.touch_owned=false;
    reentry_generation();
    automatic_paths();
    run(16,0,15*256);
    run(2,0,0);
    run(0,20,0);
    run(0,0,VL_DIALOG_SAMPLES);
    assert(VL_DIALOG_SAMPLES==320000 && reads==1250);
    leave_on_read=true;run(0,20,0);leave_on_read=false;
    assert(state.scope==VL_SCOPE_QUIET && !network_calls && !mic);
    puts("OK: quiet boot/local apps never initiate Wi-Fi; only explicit settings can queue; leaving drops connect and retains revocation; PTT needs a configured hosted link");
    test_games();
    test_study();
    test_scan_and_join();
    memset(&state,0,sizeof state);
    codec_unavailable=true;
    io.followup=first_audio;
    assert(vl_init(&io)==ESP_OK && state.worker);
    assert(test_create_calls==2 && test_task_stack[1]==VL_LOCAL_STACK && !codec_ready);
    vl_set_scope(VL_SCOPE_AI);vl_dialog();
    state.active_generation=state.pending.generation;
    size_t before_reads=reads,before_calls=network_calls,before_wipes=wipes;
    assert(!from_dialog() && !from_mic());
    assert(before_reads==reads && before_calls==network_calls && before_wipes==wipes && !mic);
    assert(codec_begins==codec_ends+2 && !codec_ready);
    memset(&state,0,sizeof state);
    system_net.info=(vl_net_info_t){.wifi=VL_WIFI_UP,.host_saved=true};
    resume_host(VL_SCOPE_QUIET);
    assert(!resume_checks && system_net.info.host==VL_HOST_NEEDS_BIND);
    vl_set_scope(VL_SCOPE_AI);
    state.active_generation=state.pending.generation;
    resume_host(VL_SCOPE_AI);resume_host(VL_SCOPE_AI);
    assert(resume_checks==1 && system_net.info.host==VL_HOST_ENDPOINT && reads==before_reads);
    vl_set_scope(VL_SCOPE_QUIET);
    vl_set_scope(VL_SCOPE_AI);
    state.active_generation=state.pending.generation;
    system_net.info.host=VL_HOST_NEEDS_BIND;
    vl_set_scope(VL_SCOPE_QUIET);resume_host(VL_SCOPE_AI);
    assert(resume_checks==1);
    puts("PASS silent resume only on foreground AI entry, cancellation and no microphone");
    puts("PASS 24 KiB internal control task, explicit codec lane, rejected before microphone/upload when PSRAM allocation fails; reset stage integrity");
    puts("OK: PTT idle, visible microphone before reads, held-only samples, release-tail discard, short-press privacy, cancel, 20-second cap, closure before transport and audio buffer wipe.");
    return 0;
}
