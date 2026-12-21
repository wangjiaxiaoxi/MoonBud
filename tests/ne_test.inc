#include "ne_protocol.h"
#include "ne_qr.h"

static void netease_test(void)
{
    ne_session_t auth={0};
    ne_cookie(&auth,"any=1; MUSIC_U=invalid");
    ne_cookie(&auth,"MUSIC_U=test\r\nX-Invalid: 1");
    assert(!*auth.user);
    ne_cookie(&auth,"MUSIC_U=example%2B+abc=; Secure; HttpOnly");
    assert(!strcmp(auth.user,"example%2B+abc="));
    char key[NE_KEY],url[NE_URL];
    const char *bad_polls[]={
        "{\"code\":802,\"cookie\":\"MUSIC_U=fixture\"}",
        "{\"code\":803.5,\"cookie\":\"MUSIC_U=fixture\"}",
        "{\"code\":803,\"cookie\":\"xMUSIC_U=fixture\"}",
        "{\"code\":803,\"cookie\":\"MUSIC_U=one; MUSIC_U=two\"}",
        "{\"code\":803,\"cookie\":\"MUSIC_U=one;\\r\\nX-Test: bad\"}",
        "{\"code\":803,\"cookie\":\"MUSIC_U=bad value\"}"
    };
    for(size_t i=0;i<sizeof bad_polls/sizeof *bad_polls;i++){
        ne_session_t clean={0};
        cJSON *poll=cJSON_Parse(bad_polls[i]);
        assert(poll && !ne_login_confirmed(&clean,poll) && !*clean.user);
        cJSON_Delete(poll);
    }
    char link[NE_LINK],long_key[NE_KEY];
    const char *device="0123456789abcdef0123456789abcdef";
    ne_view_t qr={0};
    assert(ne_qr_link(link,"demo-key",device,1700000000000LL));
    assert(strstr(link,"&chainId=v1_0123456789abcdef0123456789abcdef_pc_login_1700000000000") && ne_make_qr(&qr,link));
    memset(long_key,'a',sizeof long_key-1);long_key[NE_KEY-1]=0;
    assert(ne_qr_link(link,long_key,device,1700000000000LL) && strstr(link,long_key));
    assert(!strstr(link,"chainId") && ne_make_qr(&qr,link));
    assert(!ne_qr_link(link,"bad&key",device,1700000000000LL));
    cJSON *doc=cJSON_Parse("{\"code\":200,\"unikey\":\"abc-123_456\"}");
    assert(ne_key(doc,key) && !strcmp(key,"abc-123_456"));cJSON_Delete(doc);
    doc=cJSON_Parse("{\"code\":200,\"unikey\":\"bad&key\"}");
    assert(!ne_key(doc,key));cJSON_Delete(doc);
    doc=cJSON_Parse("{\"code\":200,\"data\":{\"dailySongs\":[{},"
        "{\"id\":5432109876,\"name\":\"雨后的小路\",\"al\":{\"picUrl\":\"https://p1.music.126.net/test.jpg?t=123\"},\"ar\":[{\"name\":\"小月芽\"}]}]}}");
    ne_track_t songs[NE_MAX]={0};
    cJSON *chart=cJSON_Parse("{\"code\":200,\"playlist\":{\"tracks\":[{\"id\":1,\"name\":\" \"},"
        "{\"id\":27867073,\"name\":\"연애의 조건 (LOVE OPTIONS)\"}]}}");
    assert(ne_tracks(chart,songs)==2 && !strcmp(songs[0].title,"歌曲 #1") &&
           !strcmp(songs[1].title,"연애의 조건 (LOVE OPTIONS)"));
    cJSON_Delete(chart);
    assert(ne_tracks(doc,songs)==1 && songs[0].id==5432109876ULL && !strcmp(songs[0].artist,"小月芽"));
    assert(!strcmp(songs[0].picture,"https://p1.music.126.net/test.jpg"));
    cJSON_Delete(doc);
    doc=cJSON_Parse("{\"code\":200,\"data\":[{\"id\":5432109876,\"code\":200,\"type\":\"mp3\","
        "\"url\":\"http://m123.music.126.net/test.mp3\",\"freeTrialInfo\":null}]}");
    assert(ne_media(doc,songs[0].id,url) && !strcmp(url,"https://m123.music.126.net/test.mp3"));
    assert(!ne_media(doc,42,url));
    cJSON_ReplaceItemInObject(cJSON_GetArrayItem(cJSON_GetObjectItem(doc,"data"),0),"freeTrialInfo",cJSON_CreateObject());
    assert(!ne_media(doc,songs[0].id,url));cJSON_Delete(doc);
    assert(!ne_cdn("https://m.music.126.net@wrong.example/t") &&
           !ne_cdn("https://m.music.126.net.other.example/t") &&
           !ne_cdn("https://localhost/t") && !ne_cdn("https://x.music.126.net:8080/t"));
    const uint8_t frame1[]={0xff,0xfb,0x90,0},frame2[]={0xff,0xf3,0x82,0};
    assert(ne_mp3_frame(frame1,4)==417 && ne_mp3_frame(frame2,4)==209);
    assert(!ne_mp3_frame(frame1,3) && !ne_mp3_frame((const uint8_t *)"abcd",4));
    int16_t pcm[882],out[441];
    for(unsigned i=0;i<441;i++){pcm[2*i]=3000;pcm[2*i+1]=-1000;}
    ne_resample_t rs={0};
    size_t n=ne_mono(&rs,pcm,177,2,44100,out);
    n+=ne_mono(&rs,pcm+354,264,2,44100,out+n);
    assert(n==160 && rs.phase==0);
    for(unsigned i=0;i<n;i++)assert(out[i]==1000);
    v=(mb_view_t){.page=PLAYER,.total=1,.pref=mb_defaults(),.playing=true};
    assert(mb_hit(&v,397,42)!=ACT_NETEASE);
    assert(mb_hit(&v,NE_ENTRY_X,NE_ENTRY_Y)==ACT_NETEASE);
    assert(mb_hit(&v,240,425)==ACT_PLAY);
    mb_input_t finger={.wake=asleep};
    assert(mb_touch(&finger,&v,true,NE_ENTRY_X,NE_ENTRY_Y,1)==ACT_NONE);
    assert(mb_touch(&finger,&v,false,NE_ENTRY_X+28,NE_ENTRY_Y+18,2)==ACT_NETEASE);
    finger.wake=active;
    assert(mb_touch(&finger,&v,true,NE_ENTRY_X-53,NE_ENTRY_Y,3)==ACT_NONE);
    assert(mb_touch(&finger,&v,false,NE_ENTRY_X+46,NE_ENTRY_Y,4)==ACT_NONE);
    redraw();snapshot("ne_entry");
    v.page=NETEASE;v.ne=(ne_view_t){.state=NE_ENTRY};
    assert(mb_hit(&v,NE_ENTRY_X,NE_ENTRY_Y)==ACT_NONE && mb_hit(&v,397,42)==ACT_BACK);
    assert(mb_hit(&v,240,411)==ACT_NONE && !ne_can_request(&v.ne));
    redraw();
    ne_paint_t paint={.queued=3};
    ne_paint_begin(&paint);
    ne_paint_end(&paint);
    ne_landing_observe(&v.ne,&paint,3);
    assert(!v.ne.entry_painted);
    ne_paint_begin(&paint);
    ne_paint_flush(&paint);
    ne_paint_end(&paint);
    ne_landing_observe(&v.ne,&paint,4);
    assert(!v.ne.entry_painted); /* stale frame is not a valid landing */
    ne_landing_observe(&v.ne,&paint,3);
    assert(v.ne.entry_painted && mb_hit(&v,240,411)==ACT_SETTINGS);
    redraw();snapshot("ne_landing_offline");
    assert(mb_hit(&v,240,353)==ACT_NONE);
    v.net.wifi=VL_WIFI_UP;
    assert(mb_hit(&v,240,411)==ACT_NONE);
    assert(mb_hit(&v,NE_ENTRY_X,NE_ENTRY_Y)==ACT_NONE); /* bounce is inert */
    assert(mb_touch(&finger,&v,true,240,353,5)==ACT_NONE);
    assert(mb_touch(&finger,&v,false,240,353,6)==ACT_NE_RETRY && ne_can_request(&v.ne));
    for(int i=0;i<4;i++)assert(mb_hit(&v,130+220*(i%2),148+70*(i/2))==(mb_action_t)(ACT_NE_SOURCE_0+NE_HOT+i));
    assert(mb_hit(&v,130,285)==ACT_NE_SOURCE_0+NE_SEARCH && mb_hit(&v,350,285)==ACT_NE_BLUEY);
    redraw();snapshot("ne_landing_online");
    v.ne=(ne_view_t){.state=NE_READY,.source=NE_HOT,.queue=true,.page=3,.count=40,
        .rows={"如果呢","左转灯 (1000 Times +1)","연애의 조건 (LOVE OPTIONS)","于是","甲乙丙丁"}};
    redraw();snapshot("hot18");
    v.courtyard=true;redraw();snapshot("court_hot18");v.courtyard=false;
    v.ne=(ne_view_t){.state=NE_QR_FAIL};
    assert(ne_can_request(&v.ne) && mb_hit(&v,240,411)==ACT_NE_RETRY && !ne_has_track(&v.ne));
    redraw();snapshot("ne_qr_unavailable");
    assert(ne_make_qr(&v.ne,"MoonBud player preview only. No login. No account. No authorization."));
    redraw();snapshot("ne_scan");
    int step=286/(v.ne.side+8),start=240-step*v.ne.side/2;
    for(int y=0;y<v.ne.side;y++)for(int x=0;x<v.ne.side;x++){
        int bit=y*v.ne.side+x;
        assert((pixels[(start-12+step*y)*480+start+step*x]==0)==!!(v.ne.modules[bit/8]&(1<<(bit%8))));
    }
    assert(mb_hit(&v,240,230)==ACT_NONE && mb_hit(&v,395,42)==ACT_BACK);
    v.ne.side=58;assert(!mb_draw(pixels,data,sizeof data,&v));
    v.ne=(ne_view_t){.state=NE_CONFIRM};redraw();snapshot("ne_confirm");
    v.ne.state=NE_EXPIRED;assert(mb_hit(&v,240,411)==ACT_NE_RETRY);
    v.ne=(ne_view_t){.state=NE_PLAYING,.count=30,.index=2,.signed_in=true};
    strcpy(v.ne.title,"晚安，小月芽");strcpy(v.ne.artist,"月芽童谣");
    assert(mb_hit(&v,409,411)==ACT_NE_QUEUE && mb_hit(&v,240,425)==ACT_PLAY);
    assert(mb_hit(&v,65,411)==ACT_NE_MODE && mb_hit(&v,43,42)==ACT_BACK);
    assert(mb_hit(&v,420,43)==ACT_NE_PRISM && mb_key_back(&v)==ACT_BACK);
    v.ne.duration=213;v.ne.seconds=49;
    strcpy(v.ne.previous,"风把云朵吹成小船");
    strcpy(v.ne.line,"小小的月芽，陪我看星星");
    strcpy(v.ne.following,"一颗两颗，落在我手心");
    assert(mb_hit(&v,328,411)==ACT_SONG_NEXT && mb_hit(&v,152,411)==ACT_SONG_BACK);
    assert(mb_hit(&v,155,341)==ACT_NONE && mb_hit(&v,398,341)==ACT_NONE);
    redraw();snapshot("ne_player");
    v.courtyard=true;redraw();snapshot("court_song");
    assert(mb_hit(&v,328,411)==ACT_SONG_NEXT && mb_hit(&v,421,43)==ACT_NE_PRISM);
    v.courtyard=false;
    for(int step=16;step>=0;step--){
        char key[32];snprintf(key,sizeof key,"ne_slide_%02d",16-step);
        v.ne.slide=step;redraw();snapshot(key);
    }
    mb_settings_t before_lyrics=v.pref;
    v.ne.prism=true;v.pref=mb_defaults();v.pref.mirror=0;
    assert(!mb_shade_allowed(&v) && !mb_home_gesture(&v));
    assert(mb_hit(&v,240,425)==ACT_BACK && mb_key_back(&v)==ACT_BACK);
    redraw();snapshot("ne_reflection");memcpy(normal,pixels,sizeof normal);
    v.courtyard=true;redraw();assert(!memcmp(normal,pixels,sizeof normal));v.courtyard=false;
    assert(!pixels[0] && !pixels[479*480+240]);
    for(int rotation=0;rotation<4;rotation++)for(int mirror=0;mirror<2;mirror++){
        v.pref.rotation=rotation;v.pref.mirror=mirror;redraw();
        if(!rotation && mirror)snapshot("ne_mirrored");
        for(int y=0;y<480;y++)for(int x=0;x<480;x++){
            int a=mirror?479-x:x;
            int u=rotation==0?a:rotation==1?y:rotation==2?479-a:479-y;
            int t=rotation==0?y:rotation==1?479-a:rotation==2?479-y:a;
            assert(pixels[480*y+x]==normal[480*t+u]);
        }
    }
    v.ne.state=NE_PAUSED;v.pref.span=180;v.pref.dx=-150;v.pref.dy=150;
    strcpy(v.ne.line,"小小的月芽把星星一颗一颗装进我的口袋");
    redraw();
    v.pref=before_lyrics;v.ne.prism=false;
    v.ne.state=NE_BUFFER;assert(mb_hit(&v,240,425)==ACT_NONE);
    for(int y=0;y<480;y+=4)for(int x=0;x<480;x+=4)assert(mb_hit(&v,x,y)!=ACT_PTT);
    v.page=DESKTOP;v.desk_second=false;
    assert(mb_hit(&v,94,112)==ACT_NETEASE && mb_apps_action(&v,ACT_NETEASE));
    assert(v.page==NETEASE && v.ne_desktop && !v.ne.entry_painted && mb_hit(&v,240,42)==ACT_NONE);
    v.ne=(ne_view_t){.state=NE_LIBRARY,.signed_in=true};
    redraw();snapshot("ne_library");
    assert(mb_hit(&v,375,108)==ACT_NE_LOGOUT && !ne_back_inside(&v.ne));
    assert(mb_hit(&v,191,104)==ACT_NE_FM && mb_hit(&v,81,104)==ACT_NE_SUBS && mb_hit(&v,296,104)==ACT_NE_BLUEY);
    v.ne=(ne_view_t){.state=NE_LISTS,.source=NE_BLUEY,.queue=true,.count=3,
        .rows={"中文原声 · 第一至三季","英文原声 · 第一至二季","布鲁伊系列故事"}};
    assert(ne_valid(&v.ne) && mb_hit(&v,60,157)==ACT_NE_ROW_0);
    v.ne.tiles[0]=v.ne.tiles[1]=v.ne.tiles[2]=99;
    assert(mb_hit(&v,130,95)==ACT_NE_LOGIN);
    redraw();snapshot("ne_bluey");
    v.ne=(ne_view_t){.state=NE_PLAYING,.source=NE_EPISODES,.signed_in=true,.count=1};
    assert(mb_hit(&v,152,431)==ACT_POD_BACK && mb_hit(&v,328,431)==ACT_POD_FORWARD);
    assert(mb_hit(&v,240,420)==ACT_NE_TIMER);
    strcpy(v.ne.title,"第 3 集  月亮为什么会变圆");
    strcpy(v.ne.artist,"小小科学家");
    v.ne.seconds=127;v.ne.duration=513;v.ne.timer=2;
    assert(mb_hit(&v,46,42)==ACT_BACK && mb_key_back(&v)==ACT_BACK);
    assert(mb_hit(&v,360,42)==ACT_NE_MENU && mb_hit(&v,432,42)==ACT_DESKTOP);
    assert(mb_hit(&v,64,431)==ACT_NE_MODE && mb_hit(&v,416,431)==ACT_NE_QUEUE);
    redraw();snapshot("ne_episode");
    assert(mb_hit(&v,65,356)==ACT_SONG_BACK && mb_hit(&v,181,356)==ACT_SONG_NEXT);
    assert(mb_hit(&v,123,356)==ACT_PLAY && mb_hit(&v,153,356)==ACT_NONE);
    assert(mb_hit(&v,240,399)==ACT_NE_TIMER && mb_hit(&v,240,398)==ACT_NONE);
    v.ne.state=NE_PAUSED;v.courtyard=true;
    assert(mb_hit(&v,123,356)==ACT_PLAY && mb_hit(&v,152,431)==ACT_POD_BACK);
    redraw();snapshot("ne_episode_paused");
    v.ne.state=NE_BUFFER;v.ne.source=NE_BLUEY_SHOW;v.ne.signed_in=false;
    assert(mb_hit(&v,123,356)==ACT_NONE && mb_hit(&v,328,431)==ACT_NONE);
    assert(mb_hit(&v,65,356)==ACT_SONG_BACK && mb_hit(&v,181,356)==ACT_SONG_NEXT);
    v.courtyard=false;redraw();snapshot("ne_episode_buffer");
    v.ne.state=NE_PLAYING;v.ne.cover=99;v.ne.mode=NE_SHUFFLE;v.ne.timer=0;
    strcpy(v.ne.title,"布鲁伊系列故事");strcpy(v.ne.artist,"布鲁伊");
    redraw();snapshot("ne_episode_art");
    assert(mb_hit(&v,226,310)==ACT_NONE && mb_hit(&v,300,325)==ACT_NONE);
    puts("PASS podcast transport controls: playing, paused, buffering and button gaps");
    v.ne=(ne_view_t){.state=NE_LISTS,.source=NE_SUBS,.signed_in=true,.queue=true,.count=3,
        .rows={"小小科学家","晚安故事屋","森林里的朋友"}};
    assert(mb_hit(&v,350,180)==ACT_NE_ROW_0+1 && mb_hit(&v,130,325)==ACT_NE_ROW_0+2);
    assert(mb_hit(&v,350,325)==ACT_NONE && mb_hit(&v,350,95)==ACT_NE_BLUEY);
    redraw();snapshot("ne_subscriptions");
    v.ne.count=4;v.ne.more=true;v.ne.batch=1;
    assert(mb_hit(&v,350,325)==ACT_NE_ROW_0+3);
    assert(mb_hit(&v,92,439)==ACT_NE_PREV && mb_hit(&v,388,439)==ACT_NE_NEXT);
    char pics[NE_ART*NE_TILES];bool more=false;
    doc=cJSON_Parse("[{\"id\":1}]");
    assert(!ne_pod_items(doc,false,songs,&more,pics));cJSON_Delete(doc);
    doc=cJSON_Parse("{\"code\":200,\"djRadios\":[{\"id\":1,\"name\":\"A\",\"picUrl\":\"one\"},"
        "{\"id\":2,\"name\":\"B\"},{\"id\":3,\"name\":\"C\"},{\"id\":4,\"name\":\"D\",\"picUrl\":\"four\"},"
        "{\"id\":5,\"name\":\"E\"}]}");
    assert(ne_pod_items(doc,false,songs,&more,pics)==4 && more && songs[3].id==4);
    assert(!strcmp(pics,"one") && !pics[NE_ART] && !strcmp(pics+3*NE_ART,"four"));
    cJSON_Delete(doc);
    v.ne=(ne_view_t){.state=NE_READY,.source=NE_EPISODES,.signed_in=true,.queue=true,.count=3,
        .rows={"第 3 集  月亮为什么会变圆","第 2 集  星星为什么会闪","第 1 集  天空为什么是蓝色"}};
    redraw();snapshot("ne_episodes");
    v.ne.more=true;assert(mb_hit(&v,386,432)==ACT_NE_NEXT);
    v.ne.batch=1;assert(mb_hit(&v,94,432)==ACT_NE_PREV);
    v.ne=(ne_view_t){.state=NE_LIBRARY,.signed_in=true};
    for(int i=0;i<8;i++)assert(mb_hit(&v,130+(i%2)*220,172+(i/2)*81)==(mb_action_t)(ACT_NE_SOURCE_0+i));
    v.ne=(ne_view_t){.state=NE_FIND,.source=NE_SEARCH,.signed_in=true};
    assert(mb_hit(&v,393,438)==ACT_NONE);
    strcpy(v.ne.keyword,"moon");
    assert(mb_hit(&v,393,438)==ACT_NE_FIND && mb_hit(&v,42,225)==ACT_WIFI_CHAR_0+'q'-32);
    redraw();snapshot("ne_search");
    v.ne=(ne_view_t){.state=NE_READY,.count=30,.queue=true,.signed_in=true,
        .rows={"小月芽  ·  星星","月光旅行","海浪与风","一个人的夜空","晚安，好梦"}};
    assert(ne_back_inside(&v.ne) && mb_hit(&v,60,157)==ACT_NE_ROW_0 && mb_hit(&v,60,373)==ACT_NE_ROW_4);
    assert(mb_hit(&v,386,432)==ACT_NE_NEXT && mb_hit(&v,94,432)==ACT_NONE);
    redraw();snapshot("ne_queue");
    v.ne.page=5;v.ne.count=27;
    assert(mb_hit(&v,60,265)==ACT_NONE && mb_hit(&v,386,432)==ACT_NONE && mb_hit(&v,94,432)==ACT_NE_PREV);
    char path[160];assert(!ne_search_path(path,"  ") && !ne_search_path(path,"a\nb"));
    ne_lyrics_t lyrics;
    doc=cJSON_Parse("{\"code\":200,\"lrc\":{\"lyric\":\"[ar:fixture]\\n[00:10.30][00:20.1]later\\r\\n[00:05.005]early\\n[00:70.1]bad\"}}");
    ne_lyrics(doc,&lyrics);cJSON_Delete(doc);
    assert(lyrics.count==3 && lyrics.row[0].ms==5005 && lyrics.row[1].ms==10300 && lyrics.row[2].ms==20100);
    assert(!strcmp(lyrics.row[2].text,"later"));
    puts("PASS NetEase: desktop, library, search, queue, LRC, controls, QR, media policy, 44.1 kHz stereo");
}
