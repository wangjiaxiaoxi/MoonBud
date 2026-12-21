static void assert_mask_black(void)
{
    unsigned ink=0;
    for(int y=0;y<MB_H;y++)for(int x=0;x<MB_W;x++){
        if(!pixels[y*MB_W+x])continue;
        ink++;
        bool head=x>=37 && x<=443 && y>=76 && y<=349;
        bool back=y>=17 && y<67 && x>=27 && x<131;
        assert(head || back);
    }
    assert(ink>72000 && ink<92000);
    assert(pixels[122*MB_W+215] && pixels[225*MB_W+41] && pixels[225*MB_W+439]);
}
static void mask_views(void)
{
    mb_actor_t a={0};
    mb_input_t p={.wake=active};
    v=(mb_view_t){.page=HOME,.status=ST_READY,.online=true,.pref=mb_defaults()};
    mb_role_enter(&a,&v,1000000);
    assert(v.role.selected==0 && !mb_mask_visible(&v));  /* update never replaces the original selection */
    v.role.selected=MB_ROLE_FACE;
    mb_role_enter(&a,&v,2000000);
    assert(mb_mask_visible(&v) && v.role.controls && mb_hit(&v,79,42)==ACT_DESKTOP);
    assert(mb_hit(&v,90,425)==ACT_NONE && mb_hit(&v,388,425)==ACT_NONE);
    v.online=false;v.status=ST_OFFLINE;
    for(int x=0;x<480;x+=8)assert(mb_hit(&v,x,425)==ACT_NONE);
    redraw();snapshot("mask_offline");
    v.online=true;v.status=ST_READY;
    assert(mb_hit(&v,240,425)==ACT_PTT);
    redraw();snapshot("mask_controls");
    assert(!mb_auto_dialog(&v));
    v.net=(vl_net_info_t){.wifi=VL_WIFI_UP,.host=VL_HOST_ENDPOINT};
    assert(mb_auto_dialog(&v) && mb_hit(&v,240,425)==ACT_CHAT_START);
    v.pref.auto_listen=0;assert(!mb_auto_dialog(&v) && mb_hit(&v,240,425)==ACT_PTT);
    v.pref.auto_listen=1;
    v.chat_popup=true;assert(!mb_auto_dialog(&v));v.chat_popup=false;
    v.net.pending=true;assert(!mb_auto_dialog(&v));v.net.pending=false;
    v.net.host=VL_HOST_BIND_FAILED;assert(!mb_auto_dialog(&v));
    v.net.host=VL_HOST_ENDPOINT;
    v.chat_active=true;v.status=ST_LISTENING;
    assert(!mb_auto_dialog(&v));mb_role_tick(&a,&v,2020000,0,false,false);
    redraw();snapshot("chat_first");
    v.courtyard=true;redraw();snapshot("court_ai");
    v.caption_enabled=true;redraw();snapshot("court_caption_mic");v.caption_enabled=false;
    assert(mb_hit(&v,79,42)==ACT_DESKTOP && mb_hit(&v,240,425)==ACT_NONE);
    v.courtyard=false;
    v.net=(vl_net_info_t){0};
    v.chat_active=true;v.status=ST_LISTENING;
    assert(mb_hit(&v,240,425)==ACT_NONE && mb_hit(&v,79,42)==ACT_DESKTOP);
    assert(mb_begin(&p,&v,2)==ACT_NONE && !p.owner);
    redraw();snapshot("chat_listen");
    v.chat_active=false;v.status=ST_READY;
    mb_role_tick(&a,&v,8100000,0,false,false);assert(!v.role.controls);
    redraw();assert_mask_black();snapshot("mask_idle");
    for(int y=0;y<480;y+=12)for(int x=0;x<480;x+=12)
        assert(mb_hit(&v,x,y)==(x>=26 && x<132 && y>=15 && y<69?ACT_DESKTOP:
                                  y>=90 && y<378?ACT_MASK_TOUCH:ACT_MASK_REVEAL));
    assert(mb_touch(&p,&v,true,240,425,8200000)==ACT_NONE && !p.owner);
    assert(mb_touch(&p,&v,false,240,425,8250000)==ACT_MASK_REVEAL && !p.owner);
    assert(mb_key(&p,&v,true,8300000)==ACT_NONE);
    assert(mb_key(&p,&v,true,8330000)==ACT_NONE);
    assert(mb_key(&p,&v,true,8790000)==ACT_MASK_REVEAL && !p.owner);
    assert(mb_key(&p,&v,false,8810000)==ACT_NONE);
    assert(mb_key(&p,&v,false,8840000)==ACT_NONE && !p.owner);
    mb_mask_reveal(&a,&v,8900000,true);mb_role_tick(&a,&v,8900000,0,false,false);
    assert(v.role.controls && v.role.mask_pose==MASK_CURIOUS && !a.guard_armed);
    mb_mask_keep(&a,&v,14850000);mb_role_tick(&a,&v,15100000,0,false,false);
    assert(v.role.controls); /* A press begun just before timeout cannot lose its exit. */
    bool seen[MASK_COUNT]={0};
    for(unsigned i=0;i<5;i++){
        int64_t now=16000000+1400000*i;
        mb_mask_play(&a,&v,now);mb_role_tick(&a,&v,now,0,false,false);
        assert(v.role.motion==ROLE_PLAY && v.role.mask_pose>=MASK_CURIOUS && v.role.mask_pose<MASK_COUNT);
        assert(!seen[v.role.mask_pose]);seen[v.role.mask_pose]=true;
    }
    mb_role_enter(&a,&v,24000000);
    assert(mb_mask_arm(&a,&v,24000000) && v.role.preparing);
    mb_role_tick(&a,&v,24010000,0,false,false);redraw();snapshot("mask_prepare");
    assert(!mb_mask_take(&a,&v,25000000,true,false)); // must see this request's refreshed frame
    mb_mask_presented(&a,&v,25010000);
    assert(!mb_mask_take(&a,&v,25129999,true,false));
    assert(mb_mask_take(&a,&v,25130000,true,false) && a.guard_sent);
    assert(!mb_mask_take(&a,&v,25131000,true,false)); // single delivery per deliberate hold
    v.status=ST_LISTENING;mb_role_tick(&a,&v,25140000,0,false,false);
    assert(v.role.mask_pose==MASK_HEAR && v.role.controls && !v.role.preparing && !v.role.mouthing);
    redraw();snapshot("mask_listen");
    v.role.input_level=5;redraw();snapshot("meter_night");
    v.courtyard=true;redraw();snapshot("meter_warm");
    v.courtyard=false;v.role.input_level=0;
    v.status=ST_THINKING;mb_role_tick(&a,&v,25160000,0,false,false);assert(v.role.mask_pose==MASK_THINK);
    v.status=ST_SPEAKING;mb_role_tick(&a,&v,25180000,2,false,false);
    assert(v.role.mask_pose==MASK_TALK && v.role.mouthing);
    redraw();snapshot("interrupt_night");
    v.courtyard=true;redraw();snapshot("interrupt_warm");v.courtyard=false;
    mb_role_tick(&a,&v,25500000,0,false,false);assert(!v.role.mouthing);
    v.pref.volume=0;mb_role_tick(&a,&v,25600000,2,false,false);assert(!v.role.mouthing);
    v.pref.volume=3;
    mb_mask_cancel(&a,&v);v.status=ST_READY;
    assert(mb_mask_arm(&a,&v,25800000));
    assert(!mb_mask_take(&a,&v,25810000,false,false) && !v.role.preparing);
    mb_mask_presented(&a,&v,25820000);
    assert(!mb_mask_take(&a,&v,26000000,true,false));
    assert(mb_mask_arm(&a,&v,26100000));mb_mask_presented(&a,&v,26110000);
    strcpy(v.binding,"12345");
    mb_role_tick(&a,&v,26300000,0,false,false);
    assert(!mb_mask_visible(&v) && !mb_mask_take(&a,&v,26300000,true,false));
    memset(v.binding,0,sizeof v.binding);mb_mask_reveal(&a,&v,26400000,false);
    assert(mb_mask_arm(&a,&v,26410000));mb_mask_presented(&a,&v,26420000);
    v.chat_popup=true;v.popup_card=1;
    mb_role_tick(&a,&v,26430000,0,false,false);
    assert(!mb_mask_visible(&v) && !mb_mask_take(&a,&v,26600000,true,false));
    assert(mb_hit(&v,240,425)==ACT_POPUP_CLOSE);
    v.chat_popup=false;
    mb_role_enter(&a,&v,26700000);assert(mb_mask_arm(&a,&v,26710000));
    mb_mask_presented(&a,&v,26720000);
    assert(mb_apps_action(&v,ACT_DESKTOP));
    assert(!mb_mask_take(&a,&v,26900000,true,false) && !v.role.preparing);
    v.page=HOME;v.online=false;v.status=ST_OFFLINE;v.role.reduced=true;
    mb_role_enter(&a,&v,28000000);assert(!mb_mask_arm(&a,&v,28000000));
    mb_mask_play(&a,&v,28100000);mb_role_tick(&a,&v,28200000,0,false,false);
    assert(v.role.mask_pose>=MASK_CURIOUS && !v.role.ms && !v.role.mouthing);
    redraw();memcpy(normal,pixels,sizeof normal);
    mb_role_tick(&a,&v,28600000,0,false,false);
    redraw();assert(!memcmp(normal,pixels,sizeof normal));
    v.role.reduced=false;v.role.controls=false;
    uint64_t sums[MASK_COUNT]={0};
    for(unsigned i=0;i<MASK_COUNT;i++){
        v.role.mask_pose=i;v.role.ms=i==MASK_BLINK?100:0;v.role.mouthing=i==MASK_TALK;
        redraw();assert_mask_black();
        sums[i]=role_digest(90,120,387,364);
        for(unsigned j=0;j<i;j++)assert(sums[j]!=sums[i]);
        char key[32];snprintf(key,sizeof key,"mask_pose_%u",i);snapshot(key);
        for(unsigned frame=0;frame<3;frame++){
            unsigned step=i==MASK_SLEEP?800:i==MASK_DROWSY?700:i==MASK_YAWN?500:
                          i==MASK_HEAR?200:i==MASK_THINK?200:100;
            v.role.ms=frame*step;
            if(i==MASK_TALK)v.role.mouthing=frame<2;
            redraw();assert_mask_black();
            snprintf(key,sizeof key,"mask_move_%u_%u",i,frame);snapshot(key);
        }
    }
    v.role.mouthing=false;
    v.role.mask_pose=MASK_TALK;
    uint64_t eyes[VL_SLEEPY+1];
    for(int i=VL_NEUTRAL;i<=VL_SLEEPY;i++){
        v.role.emotion=(vl_emotion_t)i;
        v.role.mouthing=true;
        redraw();assert_mask_black();
        eyes[i]=role_digest(90,120,387,264);
        for(int j=0;j<i;j++)assert(eyes[j]!=eyes[i]);
        char key[32];snprintf(key,sizeof key,"reply_%d",i);snapshot(key);
    }
    v.role.emotion=VL_NEUTRAL;
    mb_role_enter(&a,&v,30000000);
    mb_role_tick(&a,&v,68000000,0,false,false);assert(v.role.mask_pose!=MASK_SLEEP);
    mb_role_tick(&a,&v,30000000+MB_MASK_YAWN_MS*1000,0,false,false);
    assert(v.role.mask_pose==MASK_YAWN && !v.role.controls);
    mb_role_tick(&a,&v,30000000+MB_MASK_DROWSY_MS*1000,0,false,false);
    assert(v.role.mask_pose==MASK_DROWSY);
    mb_role_tick(&a,&v,30000000+MB_MASK_SLEEP_MS*1000,0,false,false);
    assert(v.role.mask_pose==MASK_SLEEP);
    redraw();assert_mask_black();memcpy(normal,pixels,sizeof normal);
    mb_role_tick(&a,&v,151600000,0,false,false);
    redraw();assert_mask_black();assert(memcmp(normal,pixels,sizeof normal));
    mb_role_tick(&a,&v,160000000,0,false,true);
    assert(v.role.mask_pose==MASK_SLEEP && !v.role.ms);
    v.role.reduced=true;
    mb_role_enter(&a,&v,161000000);
    mb_role_tick(&a,&v,282000000,0,false,false);
    assert(v.role.mask_pose==MASK_CALM && !v.role.ms);
    v.role.reduced=false;
    const int taps[][3]={
        {152,195,MASK_WINK_LEFT},{328,195,MASK_WINK_RIGHT},{240,300,MASK_SURPRISE},
        {160,119,MASK_SMILE},{160,119,MASK_SMILE},{160,119,MASK_HEART}
    };
    for(unsigned i=0;i<sizeof(taps)/sizeof(taps[0]);i++){
        int x=taps[i][0],y=taps[i][1],end=y<150?320:x;
        int64_t now=283000000+400000*i;
        assert(mb_touch(&p,&v,true,x,y,now)==ACT_NONE);
        assert(mb_touch(&p,&v,false,end,y,now+100000)==ACT_MASK_TOUCH && !p.owner);
        mb_mask_touch(&a,&v,end,y,now+100000);
        mb_role_tick(&a,&v,now+100000,0,false,false);
        assert(v.role.mask_pose==taps[i][2] && v.role.controls && !a.guard_armed);
    }
    v.status=ST_LISTENING;
    mb_role_tick(&a,&v,285200000,0,false,false);
    assert(v.role.mask_pose==MASK_HEAR && mb_hit(&v,150,195)==ACT_NONE);
    puts("PASS robot idle, rest, taps, strokes and reply emotions / original mask expressions / black except eyes, mouth and permanent exit / visible menu / no hidden mic / display ack then held PTT / cancel / muted and reduced motion / teaching and pairing priority");
}
