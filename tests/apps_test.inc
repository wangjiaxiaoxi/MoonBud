static mb_action_t app_tap(mb_input_t *p,int x,int y)
{
    assert(mb_touch(p,&v,true,x,y,1)==ACT_NONE);
    mb_action_t a=mb_touch(p,&v,false,x,y,2);
    assert(a!=ACT_PTT && a!=ACT_PTT_STOP);
    assert(mb_apps_action(&v,a) || a==ACT_NONE);
    return a;
}
static void app_views(void)
{
    mb_input_t p={.wake=active};
    v=(mb_view_t){.pref=mb_defaults(),.page=DESKTOP,.status=ST_OFFLINE,
                  .card=34,.bookmark={.enabled=true,.point=BOOK_BOAT}};
    v.clock_valid=v.battery_valid=true;v.minutes=8*60+26;v.battery=86;
    redraw();snapshot("launcher");
    assert(mb_hit(&v,139,33)==ACT_RECENT);
    v.mini.owner=NETEASE;v.ne=(ne_view_t){.source=NE_EPISODES,.state=NE_PLAYING,
        .title="月亮为什么会变圆",.seconds=112,.duration=346};
    v.shade=true;
    assert(mb_hit(&v,240,48)==ACT_LISTEN_LOCK);
    mb_listen_idle(&v,true);
    assert(v.mini.locked && !v.shade && mb_key_back(&v)==ACT_LISTEN_UNLOCK);
    assert(mb_hit(&v,240,381)==ACT_MINI_PLAY && mb_hit(&v,240,140)==ACT_MINI_OPEN);
    assert(mb_hit(&v,139,381)==ACT_MINI_PREV && mb_hit(&v,341,381)==ACT_MINI_NEXT);
    assert(mb_hit(&v,32,34)==ACT_NONE && mb_hit(&v,422,44)==ACT_NONE);
    assert(mb_hit(&v,63,381)==ACT_POD_BACK && mb_hit(&v,417,381)==ACT_POD_FORWARD);
    p.wake=asleep;
    assert(mb_touch(&p,&v,true,240,381,1)==ACT_NONE);
    assert(mb_touch(&p,&v,false,240,381,2)==ACT_NONE);
    p.wake=active;
    assert(mb_touch(&p,&v,true,240,381,1)==ACT_NONE);
    assert(mb_touch(&p,&v,false,240,289,2)==ACT_LISTEN_UNLOCK);
    assert(mb_touch(&p,&v,true,240,381,3)==ACT_NONE);
    assert(mb_touch(&p,&v,false,240,381,4)==ACT_MINI_PLAY);
    v.ne.cover=99;strcpy(v.ne.artist,"布鲁伊");strcpy(v.ne.title,"睡前故事");
    redraw();snapshot("lock_night");
    v.courtyard=true;v.ne.state=NE_PAUSED;v.mini.owner=PODCAST;v.ne.source=0;v.ne.cover=0;
    strcpy(v.ne.title,"晚安，小熊");strcpy(v.ne.artist,"睡前故事");
    redraw();snapshot("lock_warm");
    v.courtyard=false;v.mini.owner=NETEASE;v.ne.source=NE_HOT;v.ne.state=NE_BUFFER;
    assert(mb_hit(&v,240,381)==ACT_NONE);redraw();snapshot("lock_buffer");
    v.ne.state=NE_PLAYING;
    assert(mb_hit(&v,63,381)==ACT_NONE);
    strcpy(v.ne.title,"小星星");strcpy(v.ne.artist,"儿歌");
    redraw();snapshot("lock_song");
    v.ne.state=NE_END;mb_listen_idle(&v,true);assert(!v.mini.locked);
    v.ne.state=NE_PLAYING;v.ne.source=NE_EPISODES;
    strcpy(v.ne.title,"月亮为什么会变圆");
    redraw();snapshot("mini_night");
    assert(mb_hit(&v,100,328)==ACT_MINI_OPEN && mb_hit(&v,289,328)==ACT_MINI_PLAY);
    assert(mb_hit(&v,350,328)==ACT_MINI_NEXT && mb_hit(&v,415,328)==ACT_MINI_STOP);
    v.shade=true;redraw();snapshot("mini_panel");
    assert(mb_hit(&v,289,427)==ACT_MINI_PLAY && mb_hit(&v,350,427)==ACT_MINI_NEXT);
    assert(mb_hit(&v,115,427)==ACT_MINI_OPEN && mb_hit(&v,415,427)==ACT_MINI_STOP);
    v.shade=false;
    v.courtyard=true;v.ne.state=NE_PAUSED;redraw();snapshot("mini_warm");
    static const recent_log_t items={.row={
        {.id=1,.owner=NETEASE,.source=NE_EPISODES,.title="月亮为什么会变圆",.seconds=112},
        {.id=2,.owner=PODCAST,.title="晚安，小熊",.seconds=728},
        {.id=3,.owner=NETEASE,.title="小星星",.seconds=25},
        {.id=4,.owner=RADIO,.source=2},{.id=5,.owner=PODCAST,.title="小小科学家"}}};
    v.mini.history=true;v.mini.list=&items;redraw();snapshot("recent_warm");
    assert(mb_hit(&v,90,116)==ACT_RECENT_ROW && mb_hit(&v,388,432)==ACT_RECENT_PAGE);
    assert(mb_key_back(&v)==ACT_BACK && mb_hit(&v,403,42)==ACT_RECENT_CLEAR);
    v.courtyard=false;redraw();snapshot("recent_night");
    v.mini=(mini_t){0};v.ne=(ne_view_t){0};redraw();
    memcpy(normal,pixels,sizeof normal);
    mb_volume_feedback(&v,ACT_VOL_DN,1000);
    mb_volume_overlay(pixels,data,&v);snapshot("volume_night");
    assert(memcmp(normal,pixels,sizeof normal)!=0);
    for(int i=0;i<MB_W*MB_H;i++)if(normal[i]!=pixels[i])
        assert(i%MB_W>=134 && i%MB_W<338 && i/MB_W>=16 && i/MB_W<68);
    mb_volume_feedback(&v,ACT_VOL_UP,1000000);
    mb_volume_feedback(&v,ACT_NONE,1501000);
    assert(v.volume_until==2500000);
    mb_volume_feedback(&v,ACT_NONE,2500000);
    redraw();mb_volume_overlay(pixels,data,&v);
    assert(!v.volume_until && !memcmp(normal,pixels,sizeof normal));
    v.pref.volume=0;mb_volume_feedback(&v,ACT_VOL_DN,3000000);
    redraw();mb_volume_overlay(pixels,data,&v);snapshot("volume_mute");
    v.pref.volume=100;v.courtyard=true;mb_volume_feedback(&v,ACT_VOL_UP,4000000);
    redraw();mb_volume_overlay(pixels,data,&v);snapshot("volume_max");
    v.pref.volume=50;mb_volume_feedback(&v,ACT_NONE,5500000);
    puts("PASS volume overlay bounds, mute, maximum, repeat and exact restoration");
    v.courtyard=true;redraw();snapshot("court_home");
    v.desk_second=true;redraw();snapshot("court_radio");v.desk_second=false;
    v.shade=true;redraw();snapshot("court_shade");
    assert(mb_hit(&v,394,233)==ACT_LIGHT_UP && mb_hit(&v,86,133)==ACT_VOL_DN);
    v.shade=false;v.page=CALIBRATE;redraw();snapshot("court_settings");
    assert(mb_hit(&v,354,412)==ACT_THEME && mb_hit(&v,138,412)==ACT_PRISM_SETUP);
    v.page=DESKTOP;v.courtyard=false;
    assert(mb_touch(&p,&v,true,210,25,1)==ACT_NONE);
    assert(mb_touch(&p,&v,false,225,171,2)==ACT_SHADE);
    v.shade=true;redraw();snapshot("shade");
    v.net.wifi=VL_WIFI_UP;v.battery=9;v.pref.volume=0;v.pref.brightness=100;
    redraw();snapshot("shade_low");
    v.battery=100;v.minutes=23*60+59;v.pref.volume=100;v.pref.brightness=MB_BRIGHT_MIN;
    redraw();snapshot("shade_full");
    v.minutes=8*60+26;
    v.clock_valid=v.battery_valid=false;
    redraw();snapshot("shade_unknown");
    v.clock_valid=v.battery_valid=true;v.battery=86;v.net.wifi=VL_WIFI_OFF;v.pref=mb_defaults();
    assert(mb_hit(&v,86,133)==ACT_VOL_DN && mb_hit(&v,394,133)==ACT_VOL_UP);
    assert(mb_hit(&v,86,233)==ACT_LIGHT_DN && mb_hit(&v,394,233)==ACT_LIGHT_UP);
    assert(mb_hit(&v,240,211)==ACT_NONE && mb_key_back(&v)==ACT_SHADE);
    assert(mb_touch(&p,&v,true,240,391,3)==ACT_NONE);
    assert(mb_touch(&p,&v,false,240,200,4)==ACT_SHADE);
    v.shade=false;
    assert(mb_key_back(&v)==ACT_NONE);
    v.page=PLAYER;assert(mb_key_back(&v)==ACT_DESKTOP);
    assert(mb_touch(&p,&v,true,240,469,5)==ACT_NONE);
    assert(mb_touch(&p,&v,false,231,366,6)==ACT_DESKTOP);
    assert(mb_touch(&p,&v,true,240,469,7)==ACT_NONE);
    assert(mb_touch(&p,&v,false,231,430,8)==ACT_NONE);
    v.page=HOME;assert(!mb_home_gesture(&v));
    v.page=NETEASE;v.ne.state=NE_SCAN;assert(!mb_home_gesture(&v));
    v.ne=(ne_view_t){0};
    v.page=NET_JOIN;assert(mb_key_back(&v)==ACT_BACK);
    v.page=NET_PASSWORD;assert(!mb_shade_allowed(&v));
    v.page=DESKTOP;
    const mb_page_t dest[]={NETEASE,NETEASE,PODCAST,STUDY_MENU,PINYIN_MENU,AQUARIUM};
    const mb_action_t targets[]={ACT_NETEASE,ACT_NET_PODCASTS,ACT_PODCAST,ACT_STUDY,ACT_APP_PINYIN,ACT_APP_AQUARIUM};
    assert(mb_touch(&p,&v,true,130,156,1)==ACT_NONE);
    assert(mb_touch(&p,&v,true,220,156,2)==ACT_NONE);
    assert(mb_touch(&p,&v,false,130,156,3)==ACT_NONE);
    assert(mb_touch(&p,&v,true,130,156,4)==ACT_NONE);
    assert(mb_touch(&p,&v,false,55,205,5)==ACT_NONE);
    assert(mb_touch(&p,&v,true,130,156,6)==ACT_NONE);
    assert(mb_touch(&p,&v,false,195,156,7)==ACT_NONE);
    for(int i=0;i<6;i++){
        assert(app_tap(&p,94+146*(i%3),112+132*(i/3))==targets[i] && v.page==dest[i]);
        assert(!v.playing && v.card==34 && v.bookmark.point==BOOK_BOAT);
        assert(app_tap(&p,79,42)==ACT_DESKTOP && v.page==DESKTOP && !v.desk_second);
    }
    const mb_action_t dock[]={ACT_APP_AI,ACT_GAMES,ACT_SETTINGS};
    const mb_page_t fixed[]={HOME,PLAYROOM,CALIBRATE};
    for(int page=0;page<2;page++){
        assert(DESK_FIXED==3 && mb_hit(&v,186,398)==ACT_NONE);
        for(int i=0;i<DESK_FIXED;i++){
            assert(app_tap(&p,94+146*i,398)==dock[i] && v.page==fixed[i]);
            if(!i){redraw();snapshot("xiaozhe_main");}
            assert(app_tap(&p,79,42)==ACT_DESKTOP && v.desk_second==(page==1));
        }
        if(!page){
            assert(mb_touch(&p,&v,true,360,156,8)==ACT_NONE);
            mb_action_t a=mb_touch(&p,&v,false,160,164,9);
            assert(a==ACT_DESK_SECOND && mb_apps_action(&v,a) && v.desk_second && v.page==DESKTOP);
            redraw();snapshot("launcher2");
        }
    }
    assert(mb_hit(&v,94,112)==ACT_RADIO && mb_hit(&v,94,244)==ACT_NONE);
    for(int i=1;i<DESK_APPS;i++){
        assert(mb_hit(&v,desk_x(i),desk_y(i))==ACT_NONE);
        assert(app_tap(&p,desk_x(i),desk_y(i))==ACT_NONE && v.page==DESKTOP);
    }
    assert(mb_touch(&p,&v,true,130,156,11)==ACT_NONE);
    assert(mb_touch(&p,&v,false,210,156,12)==ACT_DESK_FIRST);
    assert(mb_apps_action(&v,ACT_DESK_FIRST) && !v.desk_second);
    assert(app_tap(&p,267,337)==ACT_DESK_SECOND && v.desk_second);
    assert(app_tap(&p,213,337)==ACT_DESK_FIRST && !v.desk_second);
    v.status=ST_LISTENING;v.online=true;
    memcpy(v.binding,"12345",6);redraw();memcpy(normal,pixels,sizeof normal);
    memset(v.binding,0,sizeof v.binding);redraw();assert(!memcmp(normal,pixels,sizeof normal));
    assert(app_tap(&p,240,244)==ACT_APP_PINYIN && v.page==PINYIN_MENU);
    redraw();snapshot("pinyin_menu");
    uint64_t signatures[MB_PIN_FINALS*MB_PIN_TONES]={0};
    for(int f=0;f<MB_PIN_FINALS;f++){
        assert((int)app_tap(&p,96+144*(f%3),175+162*(f/3))==ACT_PIN_FINAL_0+f);
        assert(v.page==PINYIN_CARD && v.pin_final==(unsigned)f && v.pin_tone==0);
        for(int t=0;t<MB_PIN_TONES;t++){
            assert((int)app_tap(&p,75+110*t,422)==ACT_PIN_TONE_0+t && v.pin_tone==(unsigned)t);
            redraw();
            uint64_t h=1469598103934665603ULL;
            for(int y=103;y<253;y++)for(int x=55;x<232;x++)h=(h^pixels[y*MB_W+x])*1099511628211ULL;
            for(int j=0;j<4*f+t;j++)assert(h!=signatures[j]);
            signatures[4*f+t]=h;
            if(t==f%4){char key[24];snprintf(key,sizeof key,"pinyin_final_%d",f);snapshot(key);}
            if(f==3 && t==2)snapshot("pinyin_i3");
            if(f==5 && t==0)snapshot("pinyin_v1");
            if(f==5 && t==2)snapshot("pinyin_v3");
        }
        assert(app_tap(&p,396,42)==ACT_BACK && v.page==PINYIN_MENU);
    }
    const mb_page_t quiet[]={DESKTOP,STUDY_MENU,STUDY_CARD,STUDY_RANGES,STUDY_INDEX,STUDY_SETTINGS,
        PINYIN_MENU,PINYIN_CARD,PRISM,PRISM_SETUP,CALIBRATE,PET_MENU,STORY_SETTINGS,PLAYER,CHOOSER,PLAYROOM};
    for(unsigned i=0;i<sizeof quiet/sizeof quiet[0];i++){
        v.page=quiet[i];
        for(int y=0;y<MB_H;y+=9)for(int x=0;x<MB_W;x+=9)assert(mb_hit(&v,x,y)!=ACT_PTT);
        assert(mb_key(&p,&v,true,100)==ACT_NONE);
        assert(mb_key(&p,&v,true,50000)==ACT_NONE);
        assert(mb_key(&p,&v,true,620000)==ACT_NONE);
        v.page=HOME;
        assert(mb_key(&p,&v,true,700000)==ACT_NONE);
        assert(mb_key(&p,&v,false,720000)==ACT_NONE && !p.owner);
    }
    v.page=DESKTOP;
    assert(mb_touch(&p,&v,true,130,143,750000)==ACT_NONE);
    v.page=HOME;
    assert(mb_touch(&p,&v,false,240,425,800000)==ACT_NONE);
    assert(mb_hit(&v,240,425)==ACT_NONE); /* an old listening state cannot arm another mic */
    v.status=ST_READY;
    assert(mb_touch(&p,&v,true,240,425,850000)==ACT_PTT);
    assert(mb_apps_action(&v,ACT_DESKTOP));
    assert(mb_touch(&p,&v,false,240,425,900000)==ACT_PTT_STOP && !p.owner);
    v.page=PINYIN_CARD;v.pin_final=MB_PIN_FINALS;
    assert(!mb_draw(pixels,data,sizeof data,&v));
    puts("PASS two desktop pages, gestures, return and 10 apps, 24 tones, no non-AI microphone targets, stale binding and cross-app quarantine");
}
