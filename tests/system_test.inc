#include "system_setup.h"
#include "audio_levels.h"

#include "chat_capture.h"
#include "voice_shortcuts.h"
#include "speech_meter.h"
#include "speech_ui.h"

static void capture_paths(void)
{
    static int16_t audio[320000],block[CHAT_FRAME];
    mb_chat_capture_t c={0};
    assert(mb_chat_level(block,CHAT_FRAME)==0 && !mb_chat_level(NULL,0));
    int16_t sample[]={INT16_MIN,INT16_MAX};
    assert(mb_chat_level(sample,2)==6);
    sample[0]=256;sample[1]=-256;
    assert(mb_chat_level(sample,2)==3);
    block[8]=INT16_MIN;
    assert(mb_chat_clean_start(0,block) && block[8]==0);
    block[9]=900;
    assert(!mb_chat_clean_start(1,block) && block[9]==900);
    block[8]=INT16_MAX;
    assert(!mb_chat_clean_start(6,block) && block[8]==INT16_MAX);
    memset(block,0,sizeof block);
    for(int i=0;i<CHAT_WAIT;i++){
        int result=mb_chat_push(&c,audio,320000,block,i<5);
        assert(result==(i==CHAT_WAIT-1?-1:0) && !mb_chat_ready(&c));
    }
    c=(mb_chat_capture_t){0};
    for(int i=0;i<100;i++){
        block[0]=i;
        assert(!mb_chat_push(&c,audio,320000,block,i>=94));
    }
    assert(c.started && audio[0]==85 && mb_chat_ready(&c)==15*CHAT_FRAME);
    assert(mb_chat_pause(&c)==80);
    for(int i=1;i<=CHAT_PAUSE;i++){
        int result=mb_chat_push(&c,audio,320000,block,false);
        assert(mb_chat_ready(&c)==(size_t)(CHAT_PREROLL+(i<10?i:10))*CHAT_FRAME);
        assert(result==(i==CHAT_PAUSE?(CHAT_PREROLL+10)*CHAT_FRAME:0));
    }
    c=(mb_chat_capture_t){0};
    for(int i=0;i<CHAT_WAIT-CHAT_ONSET;i++)assert(!mb_chat_push(&c,audio,320000,block,false));
    for(int i=0;i<CHAT_ONSET;i++)assert(!mb_chat_push(&c,audio,320000,block,true));
    assert(c.started && c.elapsed==CHAT_WAIT);
    for(int i=0;i<CHAT_PAUSE-1;i++)assert(!mb_chat_push(&c,audio,320000,block,false));
    assert(!mb_chat_push(&c,audio,320000,block,true) && !c.quiet);
    c=(mb_chat_capture_t){0};
    size_t ready=0;
    for(int i=0;i<230;i++){
        bool speech=i<20 || (i>=95 && i<170);
        int n=mb_chat_push(&c,audio,320000,block,speech);
        assert(mb_chat_ready(&c)>=ready && mb_chat_ready(&c)<=c.used);
        ready=mb_chat_ready(&c);
        if(i==94)assert(ready==30*CHAT_FRAME);
        if(i==95)assert(ready==96*CHAT_FRAME);
        if(i<229)assert(!n);
        else assert(n==180*CHAT_FRAME && ready==(size_t)n);
    }
    c=(mb_chat_capture_t){0};
    for(int i=1;i<=1000;i++)
        assert(mb_chat_push(&c,audio,320000,block,true)==(i==1000?320000:0));
    puts("PASS continuous capture: short burst, 30 s silent timeout, existing pre-roll, adaptive 1600/1200 ms endpoint, monotonic upload and 20 s cap");
}

static void chat_ui_paths(void)
{
    mb_listen_latch_t latch={0};
    // Entering / leaving / immediately re-entering while an old refresh is in flight.
    mb_listen_request(&latch);
    mb_listen_queued(&latch,true);mb_listen_begin_frame(&latch);
    assert(!mb_listen_visible(&latch,0));
    mb_listen_request(&latch);mb_listen_request(&latch);
    mb_listen_queued(&latch,true);
    mb_listen_flushed(&latch);mb_listen_end_frame(&latch,30);
    assert(!mb_listen_visible(&latch,300000));
    mb_listen_begin_frame(&latch);mb_listen_flushed(&latch);mb_listen_end_frame(&latch,300100);
    assert(!mb_listen_visible(&latch,300100+CHAT_SETTLE_US-1));
    assert(mb_listen_visible(&latch,300100+CHAT_SETTLE_US));
    mb_listen_request(&latch);
    assert(!mb_listen_visible(&latch,500000));
    mb_listen_queued(&latch,false);mb_listen_begin_frame(&latch);
    mb_listen_flushed(&latch);mb_listen_end_frame(&latch,510000);
    assert(!mb_listen_visible(&latch,700000));

    const mb_page_t no_capture[]={DESKTOP,PLAYER,NETEASE,PLAYROOM,STUDY_CARD,PINYIN_MENU,AQUARIUM,LIVE_TV,XZ_SETUP};
    v=(mb_view_t){.status=ST_READY,.pref=mb_defaults(),.online=true,
       .net={.wifi=VL_WIFI_UP,.host=VL_HOST_ENDPOINT},.role={.enabled=true,.selected=MB_ROLE_FACE}};
    for(unsigned i=0;i<sizeof no_capture/sizeof *no_capture;i++){
        v.page=no_capture[i];
        assert(!mb_auto_dialog(&v) && !mb_ai_awake(&v) &&
               mb_dim_after(&v)==MB_OTHER_DIM_US && mb_sleep_after(&v)==MB_OTHER_SLEEP_US);
    }
    v.page=DESKTOP;assert(mb_apps_action(&v,ACT_APP_AI) && mb_auto_dialog(&v));
    assert(mb_dim_after(&v)==MB_AI_DIM_US && mb_sleep_after(&v)==MB_AI_SLEEP_US);
    v.pref.auto_listen=0;assert(!mb_auto_dialog(&v));v.pref.auto_listen=1;
    assert(mb_voice_shortcut(" 小泽，声音小一点。")==ACT_VOL_DN);
    assert(mb_voice_shortcut("小泽, 调大音量！")==ACT_VOL_UP);
    assert(mb_voice_shortcut("小泽打开鱼缸")==ACT_APP_AQUARIUM);
    assert(mb_voice_shortcut("小泽打开儿童音频")==ACT_PODCAST);
    assert(mb_voice_shortcut("小泽，打开在线音乐")==ACT_NETEASE);
    assert(mb_voice_shortcut("小泽打开播客")==ACT_NET_PODCASTS);
#ifndef MB_COMMUNITY
    assert(mb_voice_shortcut("小泽打开喜马拉雅")==ACT_PODCAST);
    assert(mb_voice_shortcut("小泽，打开网易云音乐")==ACT_NETEASE);
    assert(mb_voice_shortcut("小泽打开网易云播客")==ACT_NET_PODCASTS);
#endif
    assert(mb_voice_shortcut("小泽返回桌面")==ACT_DESKTOP);
    assert(!mb_voice_shortcut("声音大一点") && !mb_voice_shortcut("小泽不要打开鱼缸"));
    assert(!mb_voice_shortcut("小泽打开鱼缸吗？") && !mb_voice_shortcut("请说小泽打开鱼缸"));
    v.chat_active=true;assert(mb_resume_after_tap(&v));
    v.pref.continuous=false;assert(!mb_resume_after_tap(&v));v.pref.continuous=true;
    v.pref.auto_listen=false;assert(!mb_resume_after_tap(&v));v.pref.auto_listen=true;
    v.chat_active=false;assert(!mb_resume_after_tap(&v));
    puts("PASS explicit voice shortcuts, non-commands, tap interruption and mic opt-outs");
    const mb_status_t phases[]={ST_LISTENING,ST_CONNECTING,ST_THINKING,ST_SPEAKING};
    mb_input_t back={.wake=active};
    for(unsigned i=0;i<sizeof phases/sizeof *phases;i++){
        v.status=phases[i];
        assert(mb_ai_awake(&v) && mb_hit(&v,240,425)==ACT_NONE);
        mb_action_t tap=v.status==ST_THINKING || v.status==ST_SPEAKING?ACT_CHAT_INTERRUPT:ACT_NONE;
        assert(!mb_touch(&back,&v,true,240,213,10));
        assert(mb_touch(&back,&v,false,240,213,20)==tap && !back.owner);
        if(v.status==ST_CONNECTING){
            v.role.mask_pose=MASK_THINK;v.role.motion=ROLE_THINK;
            redraw();snapshot("chat_connecting");
        }
        assert(!mb_touch(&back,&v,true,79,42,100+i*50));
        assert(mb_touch(&back,&v,false,79,42,130+i*50)==ACT_DESKTOP);
        assert(mb_apps_action(&v,ACT_DESKTOP) && !mb_auto_dialog(&v) && !mb_ai_awake(&v));
        v.status=ST_READY;
        assert(mb_apps_action(&v,ACT_APP_AI) && mb_auto_dialog(&v));
    }
    v.status=ST_SPEAKING;v.role.motion=ROLE_SPEAK;v.role.mask_pose=MASK_TALK;
    v.role.mouthing=true;v.role.ms=200;
    v.chat_active=true; v.caption_enabled=v.caption_visible=true;
    mb_caption_lines_t captions={0};
    assert(mb_caption_text(captions.line[0]," 月亮为什么跟着我？ "));
    assert(!strcmp(captions.line[0],"月亮为什么跟着我？"));
    assert(mb_caption_text(captions.line[1],"它离我们很远，走几步看起来方向也差不多。"));
    redraw();memcpy(normal,pixels,sizeof(normal));
    assert(mb_draw_captions(pixels,data,sizeof(data),&v,&captions));
    assert(!memcmp(normal,pixels,MB_CAPTION_TOP*MB_W*sizeof(uint16_t)) && memcmp(normal,pixels,sizeof(normal)));
    snapshot("chat_captions");
    v.role.selected=0;v.role.motion=ROLE_HEAR;v.status=ST_LISTENING;
    v.role.mouthing=false;v.role.ms=0;
    redraw();assert(mb_draw_captions(pixels,data,sizeof(data),&v,&captions));snapshot("chat_captions_animal");
    v.caption_enabled=false;assert(!mb_draw_captions(pixels,data,sizeof(data),&v,&captions));
    v.caption_enabled=true;v.page=DESKTOP;
    assert(!mb_draw_captions(pixels,data,sizeof(data),&v,&captions));
    v.page=HOME;v.chat_popup=true;
    assert(!mb_draw_captions(pixels,data,sizeof(data),&v,&captions));
    mb_caption_wipe(&captions,sizeof(captions));assert(!mb_caption_any(&captions));
    assert(!mb_caption_text(captions.line[0],"\xE8\x8F"));
    assert(mb_caption_text(captions.line[0],"\tHi\n Moon\r\n") &&
           !strcmp(captions.line[0],"Hi Moon"));
    char long_ascii[500];memset(long_ascii,'x',sizeof(long_ascii));long_ascii[sizeof(long_ascii)-1]=0;
    assert(mb_caption_text(captions.line[1],long_ascii) && strlen(captions.line[1])==MB_CAPTION_BYTES-1 &&
           !strcmp(captions.line[1]+MB_CAPTION_BYTES-4,"…"));
    mb_caption_wipe(&captions,sizeof(captions));
    puts("PASS XiaoZe entry/return, new render token, long idle display only, hidden old caption, opt-in mixed text");
}
static void speech_sync_paths(void)
{
    mb_speech_meter_t m={0};
    assert(!mb_speech_at(&m,1000000));
    assert(mb_speech_level(0,0)==0 && mb_speech_level(95*256,256)==0);
    assert(mb_speech_level(400*256,256)==1 && mb_speech_level(900*256,256)==2 &&
           mb_speech_level(2700*256,256)==3);
    mb_speech_slice_t quiet={.accepted=1000000,.frames=256,.level=1};
    mb_speech_slice_t silence={.accepted=1001000,.frames=192,.level=0};
    mb_speech_slice_t loud={.accepted=1001100,.frames=256,.level=3};
    mb_speech_push(&m,&quiet);mb_speech_push(&m,&silence);mb_speech_push(&m,&loud);
    assert(!mb_speech_at(&m,1014999) && mb_speech_at(&m,1015000)==1);
    assert(!mb_speech_at(&m,1031000) && mb_speech_at(&m,1043000)==3);
    assert(!mb_speech_at(&m,1059000));
    for(unsigned i=0;i<64;i++)mb_speech_push(&m,&loud);
    assert(m.count==MB_SPEECH_SLOTS && m.tail<=loud.accepted+MB_SPEECH_DMA_LIMIT_US);
    mb_speech_reset(&m);assert(!m.count && !m.tail && !mb_speech_at(&m,1043000));

    mb_ai_paint_t paint={0};
    paint.queued=(mb_ai_frame_t){.revision=1,.status=ST_THINKING,.changed=50000};
    mb_ai_paint_begin(&paint);
    paint.queued=(mb_ai_frame_t){.revision=2,.status=ST_SPEAKING,.changed=130000};
    mb_ai_paint_flush(&paint);mb_ai_paint_end(&paint,2,true,131000);
    assert(!paint.shown.revision);  /* old 想一想 frame didn't ack Speaking */
    mb_ai_paint_begin(&paint);mb_ai_paint_flush(&paint);mb_ai_paint_end(&paint,2,true,151000);
    assert(paint.shown.revision==2 && paint.shown.status==ST_SPEAKING);
    paint.queued=(mb_ai_frame_t){.revision=3,.status=ST_LISTENING,.changed=180000};
    mb_ai_paint_begin(&paint);mb_ai_paint_cancel(&paint);mb_ai_paint_flush(&paint);
    mb_ai_paint_end(&paint,3,false,190000);
    assert(paint.shown.revision==2); /* no post-exit display acknowledgment */
    paint.queued=(mb_ai_frame_t){.revision=4,.status=ST_READY,.changed=200000};
    mb_ai_paint_begin(&paint);mb_ai_paint_flush(&paint);mb_ai_paint_end(&paint,4,true,215000);
    assert(paint.shown.revision==4 && paint.shown.status==ST_READY);
    puts("PASS post-gain sample amplitude, queued silence, playout bound, stale Thinking frame and fresh visual state");
}

static void system_paths(void)
{
    speech_sync_paths();
    capture_paths();
    chat_ui_paths();
    vl_net_event_t r=VL_NET_NONE;
    v=(mb_view_t){.page=CALIBRATE,.pref=mb_defaults(),.status=ST_OFFLINE};
    assert(mb_hit(&v,240,105)==ACT_NET_SETUP);
    v.net.saved=true;
    mb_wifi_keys_t saved_keys={0};
    mb_wifi_effect_t saved_effect;
    assert(!mb_wifi_action(&v,&saved_keys,ACT_NET_SETUP,&saved_effect));
    assert(mb_system_action(&v,ACT_NET_SETUP,&r) && v.page==NET_SETUP);
    assert(mb_hit(&v,349,411)==ACT_NET_FORGET && mb_hit(&v,131,411)==ACT_NONE);
    assert(mb_system_action(&v,ACT_NET_FORGET,&r) && v.page==NET_CONFIRM);
    assert(mb_system_action(&v,ACT_NET_CONFIRM,&r) && r==VL_NET_FORGET);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==CALIBRATE);
    v.net.saved=false;
    assert(mb_system_action(&v,ACT_NET_SETUP,&r) && v.page==NET_SETUP && r==VL_NET_NONE);
    assert(mb_hit(&v,131,249)==ACT_NET_SCAN && mb_hit(&v,131,321)==ACT_NET_CONNECT);
    assert(mb_system_action(&v,ACT_NET_CONNECT,&r) && r==VL_NET_CONNECT);
    assert(mb_system_action(&v,ACT_NET_HOST,&r) && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==CALIBRATE);
    redraw();snapshot("settings_list");
    assert(mb_system_action(&v,mb_hit(&v,240,171),&r) && v.page==XZ_SETUP);
    assert(v.pref.auto_listen && mb_hit(&v,372,255)==ACT_AUTO_TOGGLE);
    assert(mb_system_action(&v,ACT_AUTO_TOGGLE,&r) && !v.pref.auto_listen && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_AUTO_TOGGLE,&r) && v.pref.auto_listen);
    assert(v.pref.continuous && mb_hit(&v,372,315)==ACT_CHAT_TOGGLE);
    assert(mb_system_action(&v,ACT_CHAT_TOGGLE,&r) && !v.pref.continuous);
    assert(mb_system_action(&v,ACT_CHAT_TOGGLE,&r) && r==VL_NET_NONE && v.pref.continuous);
    redraw();snapshot("xz_chat");
    assert(!v.caption_enabled && mb_hit(&v,372,375)==ACT_CAPTION_TOGGLE);
    assert(mb_system_action(&v,ACT_CAPTION_TOGGLE,&r) && v.caption_enabled && r==VL_NET_NONE);
    redraw();snapshot("xz_caption_on");
    assert(mb_system_action(&v,ACT_CAPTION_TOGGLE,&r) && !v.caption_enabled);
    assert(mb_system_action(&v,ACT_CHAT_TOGGLE,&r) && !v.pref.continuous);
    assert(mb_hit(&v,131,433)==ACT_ROLE_PICK && mb_hit(&v,349,433)==ACT_SYSTEM_HELP);
    assert(mb_system_action(&v,mb_hit(&v,131,433),&r) && r==VL_NET_NONE);
    assert(v.page==ROLE_PICKER && mb_system_page(v.page));
    mb_role_pick_action(&v,mb_hit(&v,397,42),false);
    assert(v.page==XZ_SETUP && !v.role.save_error);
    assert(mb_system_action(&v,ACT_NET_HOST,&r) && r==VL_NET_NONE && v.page==XZ_SETUP);
    v.net.wifi=VL_WIFI_STARTING;
    assert(mb_hit(&v,131,167)==ACT_NONE && mb_hit(&v,349,167)==ACT_NONE);
    v.net.wifi=VL_WIFI_UP;
    assert(mb_hit(&v,131,167)==ACT_NET_HOST);
    assert(mb_system_action(&v,ACT_NET_HOST,&r) && v.page==NET_CONFIRM && r==VL_NET_NONE);
    redraw();snapshot("net_confirm");
    assert(mb_hit(&v,134,407)==ACT_BACK && mb_hit(&v,345,407)==ACT_NET_CONFIRM);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==XZ_SETUP && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_NET_HOST,&r) && r==VL_NET_NONE);
    v.net.wifi=VL_WIFI_FAILED;  /* stale confirmation must not allow hosting */
    assert(mb_system_action(&v,ACT_NET_CONFIRM,&r) && r==VL_NET_NONE && v.page==XZ_SETUP);
    v.net.wifi=VL_WIFI_UP;
    assert(mb_system_action(&v,ACT_NET_HOST,&r) && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_NET_CONFIRM,&r) && r==VL_NET_HOST_ENABLE);
    v.net.host=VL_HOST_NEEDS_BIND;
    assert(mb_system_action(&v,ACT_NET_BIND,&r) && r==VL_NET_BIND);
    mb_input_t input={.wake=active};
    v.net.pending=true;v.net.host=VL_HOST_BINDING;
    mb_bind_watch_t watch={.until=20000000};
    assert(!mb_bind_tick(&watch,&v,0) && v.bind_seconds==20);
    assert(mb_hit(&v,349,167)==ACT_BIND_CANCEL);
    redraw();snapshot("xz_pending");
    assert(mb_touch(&input,&v,true,397,42,10)==ACT_NONE);
    assert(mb_touch(&input,&v,false,397,42,100)==ACT_BACK);
    assert(mb_key(&input,&v,true,200)==ACT_NONE && mb_key(&input,&v,true,30200)==ACT_NONE);
    assert(mb_key(&input,&v,false,40200)==ACT_NONE && mb_key(&input,&v,false,70200)==ACT_BACK);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==CALIBRATE);
    assert(mb_system_action(&v,ACT_XZ_SETUP,&r) && v.page==XZ_SETUP);
    assert(mb_bind_tick(&watch,&v,20000000) && !v.bind_seconds && v.bind_timeout);
    v.bind_timeout=false;
    watch=(mb_bind_watch_t){.until=20000000};
    strcpy(v.binding,"123456");
    assert(!mb_bind_tick(&watch,&v,1000) && v.bind_seconds==120);
    assert(mb_hit(&v,397,42)==ACT_BACK && mb_hit(&v,240,411)==ACT_BIND_CANCEL);
    assert(!mb_bind_tick(&watch,&v,1001000) && v.bind_seconds==119);
    memset(v.binding,0,sizeof v.binding);v.issue=VL_CHAT_CONNECT;
    assert(!mb_bind_tick(&watch,&v,2001000) && v.bind_seconds==16);
    v.net.pending=false;
    assert(!mb_bind_tick(&watch,&v,3001000) && !v.bind_seconds);
    v.issue=VL_CHAT_OK;
    v.net.host=VL_HOST_ENDPOINT;v.pref.continuous=1;
    assert(mb_hit(&v,349,167)==ACT_NET_BIND);
    redraw();snapshot("xz_verified");
    v.issue=VL_CHAT_REPLY;redraw();snapshot("xz_no_reply");
    v.net.host=VL_HOST_BIND_FAILED;
    v.issue=VL_CHAT_AUTH;redraw();snapshot("xz_auth_error");
    assert(mb_hit(&v,349,167)==ACT_NET_BIND);
    v.issue=VL_CHAT_HELLO;redraw();snapshot("xz_hello_error");
    v.issue=VL_CHAT_OK;v.net.host=VL_HOST_ENDPOINT;
    assert(mb_system_action(&v,ACT_NET_HOST,&r) && r==VL_NET_HOST_DISABLE);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==CALIBRATE);
    assert(mb_system_action(&v,ACT_NET_SETUP,&r) && v.page==NET_SETUP);
    assert(mb_system_action(&v,ACT_NET_DISCONNECT,&r) && v.page==NET_CONFIRM && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_BACK,&r) && r==VL_NET_NONE && v.page==NET_SETUP);
    assert(mb_system_action(&v,ACT_NET_DISCONNECT,&r) && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_NET_CONFIRM,&r) && r==VL_NET_DISCONNECT);
    assert(mb_system_action(&v,ACT_NET_FORGET,&r) && v.page==NET_CONFIRM && r==VL_NET_NONE);
    assert(mb_system_action(&v,ACT_NET_CONFIRM,&r) && r==VL_NET_FORGET);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==CALIBRATE);
    assert(mb_system_action(&v,ACT_XZ_SETUP,&r) && v.page==XZ_SETUP);
    assert(mb_system_action(&v,ACT_SYSTEM_HELP,&r) && v.page==SYSTEM_HELP && r==VL_NET_NONE);
    redraw();snapshot("net_help");
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==XZ_SETUP);
    assert(mb_system_action(&v,ACT_BACK,&r) && v.page==CALIBRATE);
    assert(mb_system_action(&v,ACT_PTT,&r)==false && r==VL_NET_NONE);
    assert(mb_codec_volume(0)==0 && mb_codec_volume(50)==44);
    for(unsigned i=1;i<=100;i++)assert(mb_codec_volume(i)>=mb_codec_volume(i-1));
    assert(mb_codec_volume(100)==100 && mb_codec_volume(101)==100);
    int16_t peaks[]={-32768,32767},quiet[]={8000,-8000};
    assert(mb_block_gain(peaks,2,100,8192)==4096);
    assert(mb_block_gain(quiet,2,100,8192)==8192 && mb_block_gain(quiet,2,75,8192)==4096);
    assert(mb_output_sample(8000,100,8192)==16000 && !mb_output_sample(8000,0,8192));
    for(int sample=-32768;sample<=32767;sample++){
        int16_t x=(int16_t)sample;
        unsigned scale=mb_block_gain(&x,1,100,8192);
        int y=mb_output_sample(x,100,scale);
        assert(scale>=4096 && scale<=8192 && (x<0?y<=x:y>=x));
    }
    int16_t pcm[16]={0};
    assert(!mb_voice_audible(pcm,16));
    pcm[8]=INT16_MIN;
    assert(mb_voice_audible(pcm,16));
    puts("PASS explicit Wi-Fi, disconnect/forget confirmation, separate hosted consent/bind, stale confirmation, help, bounded codec gain");
}

static void study_gestures(void)
{
    mb_input_t p={.wake=active};
    mb_study_effect_t e;
    v=(mb_view_t){.page=STUDY_CARD,.pref=mb_defaults(),.card=65};
    mb_study_show(&v,119);
    assert(mb_touch(&p,&v,true,240,222,10)==ACT_NONE);
    assert(mb_touch(&p,&v,false,243,225,20)==ACT_STUDY_HINT);
    assert(mb_study_action(&v,ACT_STUDY_HINT,false,&e) && e==STUDY_SILENCE && v.study.hint);
    assert(mb_study_action(&v,ACT_STUDY_HINT,false,&e) && e==STUDY_SILENCE && !v.study.hint && v.study.card==119);
    assert(mb_touch(&p,&v,true,241,220,30)==ACT_NONE);
    assert(mb_touch(&p,&v,false,181,246,40)==ACT_STUDY_NEXT);
    assert(mb_study_action(&v,ACT_STUDY_NEXT,false,&e) && e==STUDY_SILENCE);
    assert(v.study.card==120 && !v.study.hint && v.card==65);
    assert(mb_touch(&p,&v,true,240,222,42)==ACT_NONE);
    assert(mb_touch(&p,&v,false,240,222,43)==ACT_NONE);
    assert(mb_touch(&p,&v,true,180,240,45)==ACT_NONE);
    assert(mb_touch(&p,&v,false,243,220,48)==ACT_STUDY_PREV);
    assert(mb_study_action(&v,ACT_STUDY_PREV,false,&e) && e==STUDY_SILENCE && v.study.card==119);
    assert(mb_touch(&p,&v,true,240,220,50)==ACT_NONE);
    assert(mb_touch(&p,&v,false,210,221,55)==ACT_NONE);   /* drag, not a tap */
    assert(mb_touch(&p,&v,true,240,220,60)==ACT_NONE);
    assert(mb_touch(&p,&v,false,170,280,70)==ACT_NONE);   /* diagonal */
    assert(mb_touch(&p,&v,true,240,220,80)==ACT_NONE);
    v.page=DESKTOP;
    assert(mb_touch(&p,&v,false,162,220,88)==ACT_NONE);  /* changed app */
    mb_study_show(&v,0);
    assert(mb_study_action(&v,ACT_STUDY_PREV,false,&e) && e==STUDY_NO_EFFECT && !v.study.card);
    mb_study_show(&v,999);
    assert(mb_study_action(&v,ACT_STUDY_NEXT,false,&e) && e==STUDY_NO_EFFECT && v.study.card==999);
    assert(mb_study_action(&v,ACT_STUDY_STOP,false,&e) && e==STUDY_SILENCE && v.page==STUDY_MENU);
    assert(mb_study_action(&v,ACT_BACK,false,&e) && e==STUDY_SILENCE && v.page==DESKTOP);
    puts("PASS glyph taps, repeat, swipe both ways, thresholds, boundary 119/120, endpoints, app-change dismissal and stop");
}
