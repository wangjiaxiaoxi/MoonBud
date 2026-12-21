/* Run the production QR and account flow, replacing only time, network,
 * speaker and scheduler. No web calls, user configuration or real QR data. */
#include <assert.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdatomic.h>
#include "ne_http.h"
typedef int portMUX_TYPE;
typedef void *TaskHandle_t;
#define portMUX_INITIALIZER_UNLOCKED 0
#define taskENTER_CRITICAL(p) ((void)(p))
#define taskEXIT_CRITICAL(p) ((void)(p))
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(t) (t)
#define portMAX_DELAY 0xffffffffu
#define xTaskNotifyGive(t) ((void)(t))
#define xTaskCreate(fn,n,b,a,p,h) ((void)(fn),*(h)=&worker,pdPASS)
#define mbedtls_platform_zeroize(p,n) memset(p,0,n)
static int64_t now;
static int64_t esp_timer_get_time(void){return now;}
static void ulTaskNotifyTake(int clear,unsigned ms){assert(clear && ms==2000);now+=ms*1000;}
#include "../main/ne_player.c"
static xm_album_t xm_test_slots[XM_SLOTS];
static bool xm_read(unsigned slot,xm_album_t *a){*a=xm_test_slots[slot];return a->id[0]!=0;}
static bool xm_write(unsigned slot,const xm_album_t *a){xm_test_slots[slot]=a?*a:(xm_album_t){0};return true;}
static void xm_close(void){}
static bool xm_open(char link[96]){strcpy(link,"http://192.0.2.1:54321/fixture");return true;}
static int xm_poll(xm_album_t *a,unsigned *seconds){
    *seconds=60;char body[]="47604204\n科学故事";return xm_parse(body,a)?1:-1;
}
#include "../main/xm_control.inc"
static ne_session_t fake_disk;
static bool card=true,erase_ok=true;
bool ne_store_save(const ne_session_t *s){
    if(!card)return false;
    fake_disk=*s;return true;
}
bool ne_store_read(ne_session_t *s){
    if(!card || !fake_disk.user[0])return false;
    *s=fake_disk;return true;
}
bool ne_store_remove(void){
    if(!erase_ok)return false;
    memset(&fake_disk,0,sizeof fake_disk);return true;
}
unsigned media_feed(ne_client_t *c,unsigned channel,mb_episode_t *out)
{
    assert(c->podcast && !*c->auth.user && (channel==0 || channel==POD_ALBUMS));
    char xml[]="<rss><item><title><![CDATA[test &amp; show]]></title><enclosure\r\n  type=\"audio/mpeg\"\n   url=\"https://jt.ximalaya.com/a.mp3?a=1&amp;b=2\"/>"
        "<itunes:explicit>false</itunes:explicit><itunes:duration>1:02:03</itunes:duration></item>"
        "<item><title>bad</title><itunes:explicit>false</itunes:explicit><enclosure url=\"https://podcast.xmcdn.com.evil.test/b.mp3\"/></item>"
        "<item><title>bad</title><itunes:explicit>true</itunes:explicit><enclosure url=\"https://jt.ximalaya.com/b.mp3\"/></item>"
        "<item><title>unknown</title><enclosure url=\"https://jt.ximalaya.com/c.mp3\"/></item></rss>";
    return rss_items(xml,out);
}

enum scenario {BODY,HEADER,FALLBACK,EXPIRED,LATE,CANCEL,STALE,REFUSED,NO_KEY,NO_POLL,INVALID_ACCOUNT};
static enum scenario scenario;
static int keys,polls,lists;
static const char device[]="0123456789abcdef0123456789abcdef";
void mb_tv_audio_fence(void){}
int64_t ne_request_ms(void){return 1700000000000LL+now/1000;}
bool ne_audio(ne_client_t *c,const char *url,const atomic_bool *pause,const atomic_bool *cancel,
              void (*start)(ne_client_t *,uint32_t))
{
    if(c->radio || c->podcast){
        assert(ne_active(c) && !*c->auth.user && !*c->auth.csrf);
        assert(c->radio?!strcmp(url,radio_url(0)):podcast_url(url));
        if(c->podcast)assert(strstr(url,"?a=1&b=2"));
        start(c,2000);return !c->radio;
    }
    assert(ne_active(c) && !strcmp(url,"https://m.music.126.net/example.mp3"));
    assert(!atomic_load(pause) && !atomic_load(cancel));
    if(c->seek){
        assert(c->cursor.position==12*POD_HZ && !lyrics);
        start(c,13000);
        assert(recent.row[0].seconds==13);
        return true;
    }
    start(c,1);assert(shared.view.state==NE_PLAYING && !*shared.view.line);
    assert(!strcmp(shared.view.following,"test"));
    start(c,2100);assert(shared.view.seconds==2 && !strcmp(shared.view.line,"test"));
    assert(!*shared.view.following);
    return true;
}
cJSON *ne_query(ne_client_t *c,const char *path,const char *fields)
{
    assert(c==&client && ne_active(c));
    if(!strncmp(path,"/api/login/qrcode/unikey",24)){
        keys++;
        strcpy(c->auth.device,device);
        if(keys==1){
            assert(fields && !strcmp(fields,"\"type\":3"));
            if(scenario==FALLBACK || scenario==NO_KEY)return NULL;
        }else assert(keys==2 && !fields && !strcmp(path,"/api/login/qrcode/unikey?type=1"));
        if(scenario==NO_KEY)return NULL;
        return cJSON_Parse("{\"code\":200,\"data\":{\"unikey\":\"fake-test\"}}");
    }
    if(!strcmp(path,"/api/login/qrcode/client/login")){
        assert(fields && strstr(fields,"fake-test") && !*c->auth.user);
        polls++;
        if(scenario==NO_POLL)return NULL;
        if(polls==1){
            assert(shared.view.state==NE_SCAN && ne_valid(&shared.view));
            if(scenario==STALE)ne_cookie(&c->auth,"MUSIC_U=stale");
            return cJSON_Parse("{\"code\":801}");
        }
        if(polls==2)return cJSON_Parse("{\"code\":802}");
        assert(polls==3 && shared.view.state==NE_CONFIRM);
        if(scenario==EXPIRED)return cJSON_Parse("{\"code\":800}");
        if(scenario==CANCEL)command(STOP,0,true,0,NULL);
        if(scenario==LATE)now+=120000000;
        if(scenario==HEADER)ne_cookie(&c->auth,"MUSIC_U=header");
        if(scenario==STALE || scenario==REFUSED)return cJSON_Parse("{\"code\":803}");
        return cJSON_Parse("{\"code\":803,\"cookie\":\"a=1; MUSIC_U=body; Path=/\"}");
    }
    if(!strcmp(path,"/api/dj/program/byradio?radioId=1490655988&limit=21&offset=0&asc=true")){
        assert(!authenticated && !*c->auth.user);
        return cJSON_Parse("{\"code\":200,\"programs\":[{\"mainTrackId\":456,\"name\":\"first\"}]}");
    }
    if(!authenticated){
        assert(!*c->auth.user && (!strcmp(path,"/api/v6/playlist/detail?id=3778678&n=40") ||
               !strcmp(path,"/api/song/lyric?id=123&lv=1") ||
               !strcmp(path,"/api/song/enhance/player/url/v1") ||
               !strcmp(path,"/api/cloudsearch/pc?s=a%20%26b&type=1&offset=0&limit=40")));
    }else assert(!strcmp(c->auth.user,scenario==HEADER?"header":"body"));
    if(!strcmp(path,"/api/djradio/get/subed?limit=5&offset=0&total=true"))
        return cJSON_Parse("{\"code\":200,\"djRadios\":[{\"id\":44,\"name\":\"radio\"}]}");
    if(!strcmp(path,"/api/dj/program/byradio?radioId=44&limit=21&offset=0&asc=false"))
        return cJSON_Parse("{\"code\":200,\"more\":true,\"programs\":[{\"id\":777,\"name\":\"bad\"},"
              "{\"id\":888,\"mainSong\":{\"id\":123},\"name\":\"episode\",\"duration\":33000,"
              "\"radio\":{\"name\":\"radio\"}},{\"mainTrackId\":124,\"name\":\"fallback\"}]}");
    if(!strcmp(path,"/api/v1/radio/get"))
        return cJSON_Parse("{\"code\":200,\"data\":[{\"id\":123,\"name\":\"fm\",\"duration\":206000}]}");
    if(!strcmp(path,"/api/song/lyric?id=123&lv=1"))
        return cJSON_Parse("{\"code\":200,\"lrc\":{\"lyric\":\"[00:01.50]test\"}}");
    if(!strcmp(path,"/api/nuser/account/get"))
        return cJSON_Parse("{\"code\":200,\"profile\":{\"userId\":901}}");
    if(!strcmp(path,"/api/user/playlist?uid=901&limit=25&offset=0"))
        return cJSON_Parse("{\"code\":200,\"playlist\":[{\"id\":19,\"name\":\"A\",\"userId\":902,\"specialType\":5},"
            "{\"id\":29,\"name\":\"B\",\"userId\":901,\"specialType\":5}]}");
    if(!strcmp(path,"/api/v6/playlist/detail?id=29&n=40") ||
       !strcmp(path,"/api/v6/playlist/detail?id=19&n=40") ||
       !strcmp(path,"/api/v6/playlist/detail?id=3778678&n=40"))
        return cJSON_Parse("{\"code\":200,\"playlist\":{\"tracks\":[{\"id\":123,\"name\":\"hit\",\"dt\":200000}]}}");
    if(!strcmp(path,"/api/cloudsearch/pc?s=a%20%26b&type=1&offset=0&limit=40"))
        return cJSON_Parse("{\"code\":200,\"result\":{\"songs\":[{\"id\":123,\"name\":\"result\"}]}}");
    if(!strcmp(path,NE_DAILY_PATH)){
        if(++lists==1){
            assert(fields && !strcmp(fields,"\"afresh\":false"));
            if(scenario==FALLBACK)return NULL;
        }else assert(lists==2 && !fields);
        if(scenario==INVALID_ACCOUNT)return cJSON_Parse("{\"code\":301}");
        return cJSON_Parse("{\"code\":200,\"data\":{\"dailySongs\":[{\"id\":123,\"name\":\"fixture\"}]}}");
    }
    if(source==NE_EPISODES)
        assert(!fields && !strcmp(path,"/api/song/enhance/player/url/v1?ids=%5B123%5D&level=standard&encodeType=mp3"));
    else assert(!strcmp(path,"/api/song/enhance/player/url/v1") && strstr(fields,"[123]"));
    return cJSON_Parse("{\"code\":200,\"data\":[{\"id\":123,\"code\":200,\"type\":\"mp3\","
                       "\"url\":\"https://m.music.126.net/example.mp3\"}]}");
}
static int16_t capture[16];
static unsigned captured;
static int pod_test_write(const int16_t *p,size_t n,const atomic_bool *cancel)
{
    assert(!atomic_load(cancel));
    if(n>2)n=2;
    assert(captured+n<=16);
    memcpy(capture+captured,p,n*sizeof(*p));captured+=n;
    return (int)n;
}
static bool playable(ne_client_t *c,const atomic_bool *pause){return ne_active(c) && !atomic_load(pause);}
#define mb_tv_write pod_test_write
#define vTaskDelay(t) ((void)(t))
#include "../main/podcast_output.inc"
#undef mb_tv_write
#undef vTaskDelay
int main(void)
{
    for(scenario=BODY;scenario<=INVALID_ACCOUNT;scenario++){
        forget();now=keys=polls=lists=0;
        shared.view=(ne_view_t){.state=NE_REQUEST};
        client.current=atomic_load(&generation);
        load();
        if(authenticated){
            assert(shared.view.state==NE_LIBRARY && !lists && shared.view.saved);
            forget();restore_login();
            assert(authenticated && saved && shared.view.signed_in && shared.view.saved && polls==3);
            forget();card=false;restore_login();
            assert(!authenticated && !shared.view.signed_in && fake_disk.user[0]);
            card=true;restore_login();
            assert(authenticated && saved);
            erase_ok=false;logout_local();assert(erase_failed && authenticated);
            erase_ok=true;logout_local();restore_login();assert(!authenticated && !fake_disk.user[0]);
            keys=polls=0;load();assert(authenticated && saved);
            select_source(NE_DAILY,0,"");
        }
        if(scenario<=FALLBACK){
            assert(authenticated && shared.view.state==NE_READY && shared.view.count==1);
            assert(keys==(scenario==FALLBACK?2:1) && lists==keys);
            atomic_store(&stop,false);play_queue(0);assert(shared.view.state==NE_END);
            select_source(NE_LIKED,0,"");
            assert(list_id==29 && shared.view.duration==200 && shared.view.queue);
            select_source(NE_MINE,0,"");
            assert(shared.view.state==NE_LISTS && total==1 && songs[0].id==19);
            select_source(NE_CUSTOM,0,"");
            assert(list_id==19 && shared.view.state==NE_READY && !strcmp(songs[0].title,"hit"));
            select_source(NE_FM,0,"");
            assert(total==1 && shared.view.source==NE_FM && shared.view.duration==206);
            select_source(NE_SUBS,0,"");
            assert(ne_valid(&shared.view) && shared.view.state==NE_LISTS && total==1);
            select_source(NE_EPISODES,0,"");
            assert(ne_valid(&shared.view) && shared.view.more && total==2 && list_id==44);
            assert(songs[0].id==123 && songs[0].seconds==33 && songs[1].id==124);
            assert(!strcmp(songs[0].artist,"radio"));
            recent_begin((recent_item_t){.owner=NETEASE,.id=123,.source=NE_EPISODES});recent_progress(12);
            assert(play(0) && !recent.row[0].seconds && !client.seek);
            mb_view_t sub={.page=NETEASE,.net.wifi=VL_WIFI_UP,.ne.state=NE_FETCH};
            worker=&worker;
            shared.view.state=NE_PLAYING;shared.view.queue=false;
            ne_tick(&sub);
            ne_control(&sub,ACT_POD_FORWARD);assert(atomic_load(&pod_seek)==29);
            ne_control(&sub,ACT_POD_FORWARD);assert(atomic_load(&pod_seek)==33);
            ne_control(&sub,ACT_POD_BACK);assert(atomic_load(&pod_seek)==18);
            ne_control(&sub,ACT_NE_TIMER);assert(sub.listening.until==now+900000000LL);
            now=sub.listening.until;ne_tick(&sub);
            assert(!sub.listening.until && shared.op==MENU && atomic_load(&stop));
            client.current=atomic_load(&generation);
            select_source(NE_HOT,0,"");
            assert(total==1 && shared.view.source==NE_HOT);
            char term[NE_KEYWORD]="a &b";
            select_source(NE_SEARCH,0,term);
            assert(total==1 && !strcmp(songs[0].title,"result"));
            assert(next_track(3,4,NE_ORDER,0)==4 && next_track(3,4,NE_REPEAT_ALL,0)==0);
            assert(next_track(2,4,NE_REPEAT_ONE,0)==2 && next_track(0,1,NE_SHUFFLE,0)==0);
            for(int i=0;i<12;i++)assert(next_track(2,4,NE_SHUFFLE,i)!=2);
            mb_view_t ui={.page=NETEASE,.net.wifi=VL_WIFI_UP,.ne.state=NE_FETCH};
            worker=&worker;
            ne_tick(&ui);assert(ui.ne.queue && !strcmp(ui.ne.rows[0],"result"));
            ne_control(&ui,ACT_BACK);
            assert(ui.ne.state==NE_FIND && shared.op==MENU && atomic_load(&stop));
            client.current=atomic_load(&generation);
            select_source(NE_SEARCH,0,term);ui.ne.state=NE_FETCH;ne_tick(&ui);
            ne_control(&ui,ACT_NE_ROW_0);assert(shared.op==PLAY && !shared.view.queue);
            ne_tick(&ui);assert(ne_song_page(&ui.ne));
            ne_control(&ui,ACT_NE_PRISM);ne_tick(&ui);assert(ui.ne.prism);
            shared.view.state=NE_PLAYING;ne_tick(&ui);assert(ui.ne.prism);
            atomic_store(&paused,true);ne_tick(&ui);assert(ui.ne.prism && ui.ne.state==NE_PAUSED);
            atomic_store(&paused,false);ne_control(&ui,ACT_BACK);ne_tick(&ui);
            assert(!ui.ne.prism && !ui.ne.queue && ui.ne.state==NE_PLAYING);
            ui.net.wifi=VL_WIFI_FAILED;ne_tick(&ui);
            assert(ui.ne.state==NE_OFFLINE && shared.cached && fake_disk.user[0]);
            ui.net.wifi=VL_WIFI_UP;ne_tick(&ui);assert(shared.op==MENU && ui.ne.signed_in);
            ne_close(&ui,false);assert(shared.op==STOP && shared.cached);
            ne_resume(&ui);assert(shared.op==MENU && ui.ne.state==NE_LIBRARY);
            ne_control(&ui,ACT_NE_SOURCE_0+NE_SEARCH);assert(ui.ne.state==NE_FIND);
            ne_control(&ui,ACT_WIFI_CHAR_0+'x'-32);
            assert(!strcmp(ui.ne.keyword,"x"));
            ne_control(&ui,ACT_NE_FIND);
            assert(shared.op==SELECT_SOURCE && !strcmp(shared.query,"x"));
            ne_close(&ui,true);assert(!shared.cached && shared.clear);
            assert(fake_disk.user[0]);
        }else{
            assert(!authenticated && !*client.auth.user && !total);
            ne_state_t expected=scenario==CANCEL?NE_OFFLINE:scenario==NO_KEY?NE_QR_FAIL:
                scenario==EXPIRED || scenario==LATE?NE_EXPIRED:scenario==INVALID_ACCOUNT?NE_INVALID:NE_FAIL;
            assert(shared.view.state==expected);
            if(scenario==NO_POLL)assert(polls==3);
            if(scenario!=INVALID_ACCOUNT)assert(!lists);
        }
    }
    forget();
    mb_view_t guest={.page=NETEASE,.net.wifi=VL_WIFI_UP,.ne={.state=NE_ENTRY,.entry_painted=true}};
    ne_control(&guest,ACT_NE_SOURCE_0+NE_HOT);
    assert(shared.op==SELECT_SOURCE && !shared.view.signed_in && shared.source==NE_HOT);
    client.current=atomic_load(&generation);
    select_source(NE_HOT,0,"");
    ne_tick(&guest);
    assert(!guest.ne.signed_in && ne_valid(&guest.ne) && guest.ne.queue && ne_back_inside(&guest.ne));
    atomic_store(&stop,false);play_queue(0);assert(shared.view.state==NE_END);
    char guest_term[NE_KEYWORD]="a &b";
    select_source(NE_SEARCH,0,guest_term);
    assert(shared.view.state==NE_READY && !authenticated && !strcmp(songs[0].title,"result"));
    select_source(NE_BLUEY,0,"");
    ne_tick(&guest);
    assert(guest.ne.state==NE_LISTS && ne_valid(&guest.ne) && guest.ne.count==3);
    ne_control(&guest,ACT_NE_ROW_0);assert(shared.source==NE_BLUEY_SHOW);
    client.current=atomic_load(&generation);
    select_source(NE_BLUEY_SHOW,0,"");
    ne_tick(&guest);assert(ne_has_track(&guest.ne) && !guest.ne.signed_in && songs[0].id==456);
    ne_control(&guest,ACT_BACK);assert(shared.source==NE_BLUEY && shared.op==SELECT_SOURCE);
    client.current=atomic_load(&generation);
    select_source(NE_SUBS,0,"");assert(shared.view.state==NE_INVALID);
    select_source(NE_FM,0,"");assert(shared.view.state==NE_INVALID);
    select_source(NE_MINE,0,"");assert(shared.view.state==NE_INVALID);
    puts("PASS public chart, guest search and playback, authenticated FM and guest denial");
    media_run(POD_LOAD,0,0);
    assert(shared.view.state==NE_LISTS && shared.view.count==1 && !strcmp(shared.view.rows[0],"test & show"));
    media_run(POD_PLAY,0,0);
    assert(shared.view.state==NE_END && shared.view.duration==3723 && shared.view.seconds==2);
    media_run(POD_LIST,0,0);assert(shared.view.state==NE_LISTS);
    media_discard();media_run(RADIO_PLAY,0,0);
    assert(shared.view.state==NE_INTERRUPTED);
    puts("PASS public radio and podcast, bounded RSS, duration, stream isolation and interruption");
    mb_view_t catalog={.page=PODCAST,.net.wifi=VL_WIFI_UP,.ne={.state=NE_ENTRY}};
    for(unsigned i=0;i<POD_ALBUMS;i++){
        assert(pod_feed(i) && i>=pod_start(pod_group(i)) && i<pod_start(pod_group(i)+1));
        for(unsigned j=0;j<i;j++)assert(strcmp(pod_feed(i),pod_feed(j)));
    }
    media_control(&catalog,ACT_POD_GROUP_PREV);assert(catalog.ne.source==17);
    media_control(&catalog,ACT_NE_ROW_0+3);assert(shared.op==POD_LOAD && shared.source==20);
    media_control(&catalog,ACT_BACK);assert(catalog.ne.source==17);
    media_control(&catalog,ACT_POD_GROUP_NEXT);assert(catalog.ne.source==0);
    puts("PASS 21 albums and category navigation");
    char bad[]="3/../\nname",zero[]="0\nname",extra[]="12\none\ntwo";
    assert(!xm_parse(bad,&catalog.xm.pending) && !xm_parse(zero,&catalog.xm.pending) && !xm_parse(extra,&catalog.xm.pending));
    assert(xm_control(&catalog,ACT_XM_MINE) && xm_control(&catalog,ACT_XM_ADD));
    assert(catalog.xm.mode==XM_SCAN && catalog.ne.side>0);
    xm_tick(&catalog);
    assert(catalog.xm.mode==XM_CONFIRM && !xm_test_slots[0].id[0]);
    assert(xm_control(&catalog,ACT_XM_SAVE));
    assert(xm_slot(&catalog.xm,"47604204")==0 && xm_slot(&catalog.xm,"1")==1);
    assert(xm_control(&catalog,ACT_XM_ADD));xm_tick(&catalog);
    assert(catalog.xm.slot==0 && xm_control(&catalog,ACT_XM_SAVE) && !xm_test_slots[1].id[0]);
    assert(xm_control(&catalog,ACT_XM_ADD));catalog.net.wifi=VL_WIFI_OFF;
    xm_tick(&catalog);assert(catalog.xm.mode==XM_ERROR);
    catalog.net.wifi=VL_WIFI_UP;assert(xm_control(&catalog,ACT_BACK));
    assert(xm_control(&catalog,ACT_BACK) && xm_control(&catalog,ACT_XM_MINE));
    media_control(&catalog,ACT_NE_ROW_0);
    assert(shared.op==POD_LOAD && shared.source==POD_ALBUMS);
    client.current=atomic_load(&generation);
    media_run(POD_LOAD,POD_ALBUMS,0);
    assert(shared.view.state==NE_LISTS && shared.view.count==1);
    media_discard();
    media_control(&catalog,ACT_BACK);
    assert(catalog.xm.mode==XM_MINE && catalog.ne.source==0);
    assert(xm_control(&catalog,ACT_XM_DELETE) && xm_control(&catalog,ACT_BACK) && xm_test_slots[0].id[0]);
    assert(xm_control(&catalog,ACT_XM_DELETE) && xm_control(&catalog,ACT_XM_SAVE) && !xm_test_slots[0].id[0]);
    puts("PASS Ximalaya QR, confirmation, local library, public RSS, return and removal");
    mb_view_t pod={.page=PODCAST,.net.wifi=VL_WIFI_UP,.ne={.state=NE_PAUSED,.seconds=8,.duration=24}};
    shared.view=pod.ne;shared.view.state=NE_PLAYING;atomic_store(&paused,true);
    media_control(&pod,ACT_POD_BACK);assert(atomic_load(&pod_seek)==1);
    media_control(&pod,ACT_POD_FORWARD);assert(pod.ne.seconds==15 && atomic_load(&paused));
    media_control(&pod,ACT_POD_FORWARD);assert(pod.ne.seconds==23 && atomic_load(&pod_seek)==24);
    static int16_t history[POD_HISTORY];
    pod_cursor_t pc={.history=history,.decoded=POD_HISTORY-1};
    int16_t pcm[]={4,5,6};
    pod_append(&pc,pcm,3);assert(history[0]==5 && history[1]==6 && history[POD_HISTORY-1]==4);
    pod_jump(&pc,17);assert(!pc.reopen && pc.position==17*POD_HZ);
    pod_jump(&pc,0);assert(pc.reopen && !pc.decoded && !pc.position);
    atomic_store(&stop,false);atomic_store(&paused,false);
    ne_client_t fixture={.generation=&generation,.current=atomic_load(&generation),.seek=&pod_seek,
        .podcast=true,.cursor={.history=history,.decoded=15*POD_HZ-2}};
    uint32_t due=UINT32_MAX;
    atomic_store(&pod_seek,16);
    assert(pod_output(&fixture,pcm,3,&paused,&stop,&due,progress));
    assert(captured==1 && capture[0]==6);
    atomic_store(&pod_seek,16);
    assert(pod_output(&fixture,pcm,3,&paused,&stop,&due,progress));
    assert(captured==5 && capture[1]==6 && !memcmp(capture+2,pcm,sizeof pcm));
    media_close(&pod);assert(!atomic_load(&pod_seek));
    puts("PASS podcast seek clamping, paused taps, circular PCM cache, restart and cancellation");
    pod.ne=shared.view=(ne_view_t){.state=NE_LISTS,.count=3,.source=17};
    media_control(&pod,ACT_IMMERSE);assert(pod.listening.setup);
    media_control(&pod,ACT_BACK);assert(!pod.listening.setup && pod.ne.state==NE_LISTS);
    media_control(&pod,ACT_IMMERSE);
    media_control(&pod,ACT_IMMERSE_PICK);
    media_control(&pod,ACT_IMMERSE_LAST);
    media_control(&pod,ACT_IMMERSE_START);
    assert(shared.op==POD_PLAY && shared.index==1 && pod.listening.remaining==3600);
    int64_t deadline=pod.listening.until;
    shared.view=(ne_view_t){.state=NE_END,.source=17,.count=3,.index=2};
    ne_tick(&pod);assert(shared.op==POD_PLAY && !shared.index && pod.listening.until==deadline);
    shared.view=(ne_view_t){.state=NE_PLAYING,.source=17,.count=3,.index=0};
    now=deadline-900000;atomic_store(&paused,true);ne_tick(&pod);
    assert(pod.ne.state==NE_PAUSED && pod.listening.remaining==1);
    now=deadline;ne_tick(&pod);
    assert(shared.op==POD_LIST && pod.listening.finished && !pod.listening.until && atomic_load(&stop));
    atomic_store(&paused,false);
    for(unsigned mode=POD_ORDER;mode<=POD_REPEAT;mode++){
        pod.ne=shared.view=(ne_view_t){.state=NE_LISTS,.count=3,.source=17};
        media_control(&pod,ACT_IMMERSE);
        media_control(&pod,(mb_action_t)(ACT_IMMERSE_MODE+mode));
        media_control(&pod,ACT_IMMERSE_START);
        assert(pod.listening.remaining==900);
        shared.view=(ne_view_t){.state=NE_END,.source=17,.count=3,.index=1};
        ne_tick(&pod);assert(shared.op==POD_PLAY && shared.index==(mode==POD_REPEAT?1:2));
        shared.view=(ne_view_t){.state=NE_END,.source=17,.count=3,.index=2};
        ne_tick(&pod);assert((shared.op==POD_LIST)==(mode==POD_ORDER));
        if(mode==POD_REPEAT){
            shared.view.state=NE_INTERRUPTED;
            ne_tick(&pod);assert(!pod.listening.until && pod.ne.state==NE_INTERRUPTED);
        }
        media_close(&pod);assert(!pod.listening.until && !pod.listening.setup);
    }
    mb_view_t radio={.page=RADIO,.net.wifi=VL_WIFI_UP,.ne={.state=NE_ENTRY}};
    media_control(&radio,ACT_RADIO_LAST);
    assert(shared.op==RADIO_PLAY && shared.source==5);
    shared.view.state=NE_PLAYING;ne_tick(&radio);
    for(unsigned i=0;i<3;i++){
        media_control(&radio,ACT_RADIO_TIMER);
        assert(radio.listening.remaining==(900u<<i));
    }
    media_control(&radio,ACT_RADIO_TIMER);assert(!radio.listening.until);
    media_control(&radio,ACT_RADIO_TIMER);media_control(&radio,ACT_SONG_NEXT);
    assert(shared.source==0 && radio.listening.until);
    now=radio.listening.until;ne_tick(&radio);assert(radio.ne.state==NE_ENTRY && shared.op==STOP);
    mb_view_t song={.page=NETEASE,.net.wifi=VL_WIFI_UP,.ne={.state=NE_PLAYING,.line_no=1}};
    shared.view=(ne_view_t){.state=NE_PLAYING,.line_no=2};
    atomic_store(&paused,false);
    ne_tick(&song);assert(song.ne.slide==16);
    now+=160000;ne_tick(&song);assert(song.ne.slide==8);
    now+=160000;ne_tick(&song);assert(!song.ne.slide);
    puts("PASS radio station wrap, sleep timer expiry and lyric slide timing");
    mb_history_init(&song);
    recent_clear(false);
    recent_item_t entry={.id=100,.owner=NETEASE,.source=NE_HOT,.title="测试音乐",.duration=180};
    assert(!recent_begin(entry));
    recent_progress(23);mb_history_sync(&song,now,false);
    assert(checkpoint.row[0].seconds==23);
    recent_progress(28);mb_history_sync(&song,now+1000000,false);
    assert(checkpoint.row[0].seconds==23);
    mb_history_sync(&song,now+1000000,true);
    assert(checkpoint.row[0].seconds==28 && recent_begin(entry)==28);
    memset(&recent,0,sizeof recent);
    assert(!recent_begin(entry));recent=checkpoint;assert(recent_begin(entry)==28);
    recent_progress(30);recent_complete();assert(!recent_begin(entry));
    for(unsigned i=1;i<=10;i++){entry.id=i;recent_begin(entry);recent_progress(i);}
    assert(recent.row[7].id==3 && recent.row[0].id==10);
    entry.id=5;assert(recent_begin(entry)==5);recent_progress(42);
    assert(recent.row[0].id==5 && recent.row[1].id==10 && recent.row[7].id==3);
    song.ne=shared.view=(ne_view_t){.state=NE_PLAYING,.source=NE_HOT,.count=4,.index=1};
    song.ne.prism=true;mb_listen_idle(&song,true);assert(!song.mini.locked);
    song.ne.prism=false;song.shade=true;
    assert(mb_mini_action(&song,ACT_LISTEN_LOCK) && song.mini.locked && !song.shade);
    assert(mb_mini_action(&song,ACT_MINI_PLAY));ne_tick(&song);
    assert(song.ne.state==NE_PAUSED && song.mini.locked);
    assert(mb_mini_action(&song,ACT_MINI_PLAY));ne_tick(&song);
    assert(song.ne.state==NE_PLAYING && song.mini.locked);
    assert(mb_mini_action(&song,ACT_LISTEN_UNLOCK) && !song.mini.locked);
    song.page=DESKTOP;mb_media_transition(&song,NETEASE);
    assert(song.mini.owner==NETEASE && mb_mini_action(&song,ACT_MINI_PLAY));
    ne_tick(&song);assert(song.ne.state==NE_PAUSED);
    assert(mb_mini_action(&song,ACT_MINI_PLAY));ne_tick(&song);assert(song.ne.state==NE_PLAYING);
    assert(mb_mini_action(&song,ACT_MINI_NEXT) && shared.op==PLAY && shared.index==2);
    mb_listen_idle(&song,true);assert(song.mini.locked);
    assert(mb_mini_action(&song,ACT_MINI_OPEN) && song.page==NETEASE && !song.mini.owner);
    song.page=DESKTOP;mb_media_transition(&song,NETEASE);
    assert(!song.mini.locked);
    song.page=AQUARIUM;mb_media_transition(&song,DESKTOP);assert(song.mini.owner==NETEASE);
    song.page=HOME;mb_media_transition(&song,AQUARIUM);assert(!song.mini.owner && shared.op==STOP);
    song.page=DESKTOP;assert(mb_mini_action(&song,ACT_RECENT));
    assert(mb_mini_action(&song,ACT_RECENT_ROW) && shared.op==RECALL && pending_replay.id==5);
    song.page=DESKTOP;mb_media_transition(&song,NETEASE);
    assert(mb_mini_action(&song,ACT_RECENT) && mb_mini_action(&song,ACT_RECENT_CLEAR));
    assert(song.mini.confirm && recent.row[0].id);
    assert(mb_mini_action(&song,ACT_RECENT_CLEAR) && !recent.row[0].id);
    radio.page=DESKTOP;radio.ne=shared.view=(ne_view_t){.state=NE_PLAYING,.source=1};
    radio.listening.until=now+1000000;
    mb_media_transition(&radio,RADIO);ne_tick(&radio);assert(radio.mini.owner==RADIO);
    mb_listen_idle(&radio,true);assert(radio.mini.locked);
    now+=1000000;ne_tick(&radio);mb_listen_idle(&radio,true);
    assert(!radio.mini.locked && !radio.mini.owner && shared.op==STOP);
    pod=(mb_view_t){.page=DESKTOP,.net.wifi=VL_WIFI_UP,.ne={.state=NE_PLAYING,.count=2}};
    shared.view=pod.ne;mb_media_transition(&pod,PODCAST);assert(pod.mini.owner==PODCAST);
    mb_listen_idle(&pod,true);assert(pod.mini.locked);
    assert(mb_mini_action(&pod,ACT_POD_FORWARD) && pod.ne.seconds==15 && atomic_load(&pod_seek)==16);
    assert(mb_mini_action(&pod,ACT_POD_BACK) && !pod.ne.seconds);
    assert(mb_mini_action(&pod,ACT_LISTEN_UNLOCK));
    pod.page=CALIBRATE;pod.shade=true;assert(mb_mini_action(&pod,ACT_MINI_PLAY));ne_tick(&pod);
    assert(pod.ne.state==NE_PAUSED && mb_mini_action(&pod,ACT_MINI_OPEN));
    assert(pod.page==PODCAST && !pod.shade && !pod.mini.owner);
    pod.page=DESKTOP;mb_media_transition(&pod,PODCAST);
    pod.net.wifi=VL_WIFI_FAILED;ne_tick(&pod);assert(!pod.mini.owner && shared.op==STOP);
    puts("PASS media lock, foreground pause, resume, background handoff, seek and timer expiry");
    puts("PASS mini background lifecycle, handoff, history cap, replay, clearing, checkpoints and radio expiry");
    puts("PASS listening mode: rotate, loop, repeat, cancel, pause timer, errors and expiry");
    puts("PASS NetEase worker: QR fallback, 801/802/803, header/body, daily and play, stale, timeout, cancel, invalid account");
}
