#include "ne_player.h"
#include "ne_http.h"
#include "ne_store.h"
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "mbedtls/platform_util.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#include "ne_qr.h"
#include "sound.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The worker exclusively owns credentials, network handles and track IDs.
 * The UI exchanges only a bounded presentation snapshot and commands. */
typedef enum { STOP, OPEN, PLAY, SELECT_SOURCE, MENU, RESTORE, LOGOUT, RECALL, RADIO_PLAY, POD_LOAD, POD_PLAY, POD_LIST } operation_t;
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static atomic_uint generation;
static atomic_bool paused,stop=true;
static atomic_uint pod_seek;
static TaskHandle_t worker;
static struct {
    ne_view_t view;
    operation_t op;
    unsigned index;
    bool clear,cached,erase;
    unsigned source;
    char query[NE_KEYWORD],names[NE_MAX][NE_NAME];
} shared;
static ne_client_t client={.generation=&generation};
#ifdef ESP_PLATFORM
static ne_track_t *songs;
#else
static ne_track_t songs[NE_MAX];
#endif
static size_t total;
static unsigned index_now,sub_batch,episode_batch;
static bool has_more;
static uint32_t album_cover;
#ifdef ESP_PLATFORM
/* Optional artwork never blocks the audio task. Auto-next can reuse the command
 * generation, so pictures have a separate cancellation counter. */
static atomic_uint picture_epoch=0x80000000U;
static atomic_bool picture_busy;
static char pending_picture[sizeof songs[0].picture];
static struct {
    ne_client_t request;
    char url[sizeof songs[0].picture];
} picture_job;
static void fetch_picture(void *arg)
{
    (void)arg;
    ne_client_t *req=&picture_job.request;
    if(ne_cover_fetch(req,picture_job.url,req->current,NE_TILES)){
        taskENTER_CRITICAL(&lock);
        if(ne_active(req) && shared.view.state==NE_PLAYING)shared.view.cover=req->current;
        taskEXIT_CRITICAL(&lock);
    }
    atomic_store(&picture_busy,false);
    vTaskDelete(NULL);
}
void ne_picture_tick(const mb_view_t *ui)
{
#ifdef MB_COMMUNITY
    return; // Community builds use local artwork only.
#endif
    if((ui->mini.owner?ui->mini.owner:ui->page)!=NETEASE || ne_episodes(ui->ne.source) ||
       !(ui->mini.locked || (ui->mini.owner && (ui->page==DESKTOP || ui->shade))) ||
       (ui->ne.state!=NE_PLAYING && ui->ne.state!=NE_PAUSED) || ui->ne.cover ||
       atomic_load(&picture_busy))return;
    static unsigned tried;
    unsigned epoch=atomic_load(&picture_epoch);
    if(tried==epoch)return;
    taskENTER_CRITICAL(&lock);
    bool ready=epoch==atomic_load(&picture_epoch) && shared.view.state==NE_PLAYING;
    if(ready)memcpy(picture_job.url,pending_picture,sizeof pending_picture);
    taskEXIT_CRITICAL(&lock);
    if(!ready)return;
    tried=epoch;
    if(!picture_job.url[0] || heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<65536)return;
    picture_job.request.current=epoch;
    picture_job.request.generation=&picture_epoch;
    atomic_store(&picture_busy,true);
    if(xTaskCreate(fetch_picture,"ne_picture",9216,NULL,2,NULL)!=pdPASS)
        atomic_store(&picture_busy,false);
}
#endif
static bool authenticated,saved,erase_failed;
static uint64_t list_id;
static unsigned source,cursor;
static atomic_uint play_mode;
static char keyword[NE_KEYWORD];
static ne_lyrics_t *lyrics;
#include "recent_store.inc"

static void publish(ne_state_t state,const ne_view_t *qr)
{
    ne_view_t v={.state=state,.signed_in=authenticated,.source=source,.saved=saved,.erase_failed=erase_failed};
    if(qr)v=*qr;
    if(source==NE_SUBS || ne_episodes(source)){
        v.more=has_more;v.parent_batch=sub_batch;
        v.batch=source==NE_SUBS?sub_batch:episode_batch;
        if(ne_episodes(source))v.cover=album_cover;
    }
    if(state>=NE_LISTS && index_now<total){
        v.duration=songs[index_now].seconds;
        v.count=total;v.index=index_now;
        memcpy(v.title,songs[index_now].title,NE_NAME);
        memcpy(v.artist,songs[index_now].artist,NE_NAME);
    }
    taskENTER_CRITICAL(&lock);
    if(ne_active(&client)){
        if(state==NE_READY || state==NE_LISTS){
            for(size_t i=0;i<total;i++)memcpy(shared.names[i],songs[i].title,NE_NAME);
            v.queue=true;
        }else if(state>NE_READY){
            v.queue=shared.view.queue;
            v.page=shared.view.page;
            if(state==NE_END)v.seconds=shared.view.seconds;
        }
        shared.cached=authenticated;
        shared.view=v;
    }
    taskEXIT_CRITICAL(&lock);
}
static void forget(void)
{
    mbedtls_platform_zeroize(&client.auth,sizeof client.auth);
    memset(songs,0,NE_MAX*sizeof(*songs));
    total=index_now=source=0;list_id=0;authenticated=saved=erase_failed=false;
    album_cover=episode_batch=sub_batch=0;
    atomic_store(&play_mode,NE_ORDER);
    mbedtls_platform_zeroize(keyword,sizeof keyword);
    taskENTER_CRITICAL(&lock);
    shared.cached=false;
    memset(shared.names,0,sizeof shared.names);
    taskEXIT_CRITICAL(&lock);
}

static ne_state_t login(void)
{
    char key[NE_KEY]={0},link[NE_LINK]={0},fields[NE_KEY+40]={0};
    ne_state_t next=NE_QR_FAIL;
    ne_view_t screen={0};
    cJSON *doc=ne_query(&client,"/api/login/qrcode/unikey","\"type\":3");
    bool valid=ne_key(doc,key);
    cJSON_Delete(doc);
    if(!valid && ne_active(&client)){
        mbedtls_platform_zeroize(client.auth.user,sizeof client.auth.user);
        doc=ne_query(&client,"/api/login/qrcode/unikey?type=1",NULL);
        valid=ne_key(doc,key);
        cJSON_Delete(doc);
    }
    if(!valid || !ne_active(&client) || !ne_qr_link(link,key,client.auth.device,ne_request_ms()))goto done;
    snprintf(fields,sizeof fields,"\"type\":3,\"key\":\"%s\"",key);
    if(!ne_make_qr(&screen,link))goto done;
    publish(NE_SCAN,&screen);
    next=NE_EXPIRED;
    int64_t end=esp_timer_get_time()+120000000;
    int errors=0;
    while(ne_active(&client) && esp_timer_get_time()<end){
        (void)ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(2000));
        if(!ne_active(&client) || esp_timer_get_time()>=end)break;
        // Never accept a session value left over from an earlier poll.
        mbedtls_platform_zeroize(client.auth.user,sizeof client.auth.user);
        doc=ne_query(&client,"/api/login/qrcode/client/login",fields);
        int code=ne_code(doc);
        bool confirmed=ne_active(&client) && esp_timer_get_time()<end &&
                       ne_login_confirmed(&client.auth,doc);
        cJSON *cookie=cJSON_GetObjectItemCaseSensitive(doc,"cookie");
        if(!cookie)cookie=cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(doc,"data"),"cookie");
        if(cJSON_IsString(cookie))mbedtls_platform_zeroize(cookie->valuestring,strlen(cookie->valuestring));
        cJSON_Delete(doc);
        if(!ne_active(&client) || esp_timer_get_time()>=end)break;
        if(code==800)break;
        if(code==803){
            if(confirmed){
                authenticated=true;next=NE_FETCH;
            }else next=NE_FAIL;
            break;
        }
        if(code==802)publish(NE_CONFIRM,NULL);
        if(code==801 || code==802)errors=0;
        else if(++errors>=3){next=NE_FAIL;break;}
    }
done:
    mbedtls_platform_zeroize(&screen,sizeof screen);
    mbedtls_platform_zeroize(key,sizeof key);
    mbedtls_platform_zeroize(fields,sizeof fields);
    mbedtls_platform_zeroize(link,sizeof link);
    return next;
}

static void load(void)
{
    if(!authenticated){
        forget();
        ne_state_t result=login();
        if(!ne_active(&client)){forget();return;}
        if(result!=NE_FETCH){forget();publish(result,NULL);return;}
        saved=ne_store_save(&client.auth);
    }
    total=index_now=0;
    publish(NE_LIBRARY,NULL);
}
static void restore_login(void)
{
    if(!authenticated){
        forget();
        authenticated=saved=ne_store_read(&client.auth);
    }
    publish(NE_LIBRARY,NULL);
}

static void logout_local(void)
{
    if(!saved || ne_store_remove()){forget();recent_clear(true);}
    else erase_failed=true;
}

static bool rejected(int code)
{
    if(code!=301 && code!=401)return false;
    if(authenticated && saved)ne_store_remove();
    forget();publish(NE_INVALID,NULL);return true;
}
#ifdef ESP_PLATFORM
static void fetch_tile(unsigned slot,const char *url)
{
    if(!*url || !ne_active(&client) || !ne_cover_fetch(&client,url,client.current,slot))return;
    taskENTER_CRITICAL(&lock);
    if(ne_active(&client))shared.view.tiles[slot]=client.current;
    taskEXIT_CRITICAL(&lock);
}
#endif
static void select_source(unsigned src,unsigned pick,const char *query)
{
    if((!authenticated && !ne_public(src)) || src>NE_BLUEY_SHOW){publish(NE_INVALID,NULL);return;}
    if(src==NE_BLUEY){
        static const ne_track_t shows[]={
            {.id=1490655988,.title="中文原声 · 第一至三季"},
            {.id=1220178499,.title="英文原声 · 第一至二季"},
            {.id=1212003627,.title="系列故事"}
        };
        source=src;index_now=0;total=sizeof shows/sizeof shows[0];
        memcpy(songs,shows,sizeof shows);
        publish(NE_LISTS,NULL);
#if defined(ESP_PLATFORM) && !defined(MB_COMMUNITY)
        static const char *const pics[]={
            "https://p1.music.126.net/xh0WSfyl8IT0iET7Ty-vrw==/109951172140209513.jpg",
            "https://p1.music.126.net/XztqltB6FccR1ywgphvkrw==/109951170470018096.jpg",
            "https://p1.music.126.net/iaNDgsRg_OPsM81vWBbTYw==/109951169900117345.jpg"
        };
        for(unsigned i=0;i<total && ne_active(&client);i++)fetch_tile(i,pics[i]);
#endif
        return;
    }
    if(src==NE_BLUEY_SHOW && source!=NE_BLUEY && source!=NE_BLUEY_SHOW){
        publish(NE_FAIL,NULL);return;
    }
    bool previous_batch=(ne_episodes(src) || src==NE_SUBS) && src==source &&
        pick>=NE_MAX && pick-NE_MAX<(src==NE_SUBS?sub_batch:episode_batch);
    if((src==NE_EPISODES && source==NE_SUBS) || (src==NE_BLUEY_SHOW && source==NE_BLUEY)){
        if(pick>=total)return;
        list_id=songs[pick].id;
        episode_batch=album_cover=0;
    }else if(ne_episodes(src) && pick>=NE_MAX)episode_batch=pick-NE_MAX;
    if(src==NE_SUBS)sub_batch=pick>=NE_MAX?pick-NE_MAX:0;
    if(src==NE_CUSTOM && pick<total && source==NE_MINE)list_id=songs[pick].id;
    if(src==NE_SEARCH && query[0])memcpy(keyword,query,sizeof keyword);
    source=src;total=index_now=0;
    publish(NE_FETCH,NULL);
    cJSON *doc=NULL;
    char path[160];
    if(src==NE_SUBS || ne_episodes(src)){
        bool eps=ne_episodes(src);
        unsigned batch=eps?episode_batch:sub_batch;
        if(batch>3000 || (eps && !list_id)){publish(NE_FAIL,NULL);return;}
        if(eps)snprintf(path,sizeof path,"/api/dj/program/byradio?radioId=%" PRIu64 "&limit=%u&offset=%u&asc=%s",list_id,NE_BATCH+1,batch*NE_BATCH,src==NE_BLUEY_SHOW?"true":"false");
        else snprintf(path,sizeof path,"/api/djradio/get/subed?limit=%u&offset=%u&total=true",NE_TILES+1,batch*NE_TILES);
        doc=ne_query(&client,path,NULL);
        int status=ne_code(doc);
        char art[NE_ART*NE_TILES];
        total=ne_pod_items(doc,eps,songs,&has_more,art);
        bool valid=cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(doc,eps?"programs":"djRadios"));
        cJSON_Delete(doc);
        if(!ne_active(&client) || rejected(status))return;
        if(!total){publish(status==200 && valid?NE_EMPTY:NE_FAIL,NULL);return;}
        publish(eps?NE_READY:NE_LISTS,NULL);
        if(previous_batch){
            taskENTER_CRITICAL(&lock);
            if(ne_active(&client))shared.view.page=(total-1)/NE_ROWS;
            taskEXIT_CRITICAL(&lock);
        }
#ifdef ESP_PLATFORM
        if(!eps)for(unsigned i=0;i<total && ne_active(&client);i++)fetch_tile(i,art+i*NE_ART);
        if(eps && !album_cover && art[0] && ne_cover_fetch(&client,art,client.current,NE_TILES)){
            taskENTER_CRITICAL(&lock);
            if(ne_active(&client))shared.view.cover=album_cover=client.current;
            taskEXIT_CRITICAL(&lock);
        }
#endif
        return;
    }
    uint64_t uid=0;
    if(src==NE_MINE || src==NE_LIKED){
        doc=ne_query(&client,"/api/nuser/account/get",NULL);
        int status=ne_code(doc);
        uid=ne_account(doc);cJSON_Delete(doc);
        if(rejected(status) || !ne_active(&client))return;
        if(!uid){publish(NE_FAIL,NULL);return;}
        snprintf(path,sizeof path,"/api/user/playlist?uid=%" PRIu64 "&limit=25&offset=0",uid);
        doc=ne_query(&client,path,NULL);
        if(src==NE_LIKED){
            int code=ne_code(doc);
            bool found=ne_lists(doc,uid,true,songs)>0;
            cJSON_Delete(doc);doc=NULL;
            if(rejected(code) || !ne_active(&client))return;
            if(!found){publish(code==200?NE_EMPTY:NE_FAIL,NULL);return;}
            list_id=songs[0].id;
        }
    }
    if(src==NE_FM){
        doc=ne_query(&client,"/api/v1/radio/get","\"limit\":3");
        if(!doc && ne_active(&client))doc=ne_query(&client,"/api/v1/radio/get",NULL);
    }else if(src==NE_DAILY){
        doc=ne_query(&client,NE_DAILY_PATH,"\"afresh\":false");
        if(!doc && ne_active(&client))doc=ne_query(&client,NE_DAILY_PATH,NULL);
    }else if(src==NE_SEARCH){
        if(ne_search_path(path,keyword))doc=ne_query(&client,path,NULL);
    }else if(src!=NE_MINE){
        static const uint64_t charts[]={3778678,3779629,19723756,2884035};
        if(src>=NE_HOT && src<=NE_ORIGINAL)list_id=charts[src-NE_HOT];
        snprintf(path,sizeof path,"/api/v6/playlist/detail?id=%" PRIu64 "&n=40",list_id);
        if(list_id)doc=ne_query(&client,path,NULL);
    }
    int code=ne_code(doc);
    total=src==NE_MINE?ne_lists(doc,uid,false,songs):ne_tracks(doc,songs);
    cJSON_Delete(doc);
    if(!ne_active(&client) || (src!=NE_SEARCH && rejected(code)))return;
    if(!total){publish(code==200?NE_EMPTY:NE_FAIL,NULL);return;}
    publish(src==NE_MINE?NE_LISTS:NE_READY,NULL);
}
static void progress(ne_client_t *c,uint32_t ms)
{
    const char *line="",*previous="",*following="";
    if(lyrics){
        while(cursor<lyrics->count && lyrics->row[cursor].ms<=ms)cursor++;
        if(cursor)line=lyrics->row[cursor-1].text;
        if(cursor>1)previous=lyrics->row[cursor-2].text;
        if(cursor<lyrics->count)following=lyrics->row[cursor].text;
    }
    taskENTER_CRITICAL(&lock);
    if(ne_active(c)){
        shared.view.state=NE_PLAYING;
        if(!c->seek || !atomic_load(&pod_seek)){
            shared.view.seconds=ms/1000;
            recent_progress(ms/1000);
        }
        if(strcmp(shared.view.line,line))strcpy(shared.view.line,line);
        if(lyrics){
            shared.view.line_no=cursor;
            strcpy(shared.view.previous,previous);
            strcpy(shared.view.following,following);
        }
    }
    taskEXIT_CRITICAL(&lock);
}
static bool play(unsigned pick)
{
    if((!authenticated && !ne_public(source)) || pick>=total){publish(NE_FAIL,NULL);return false;}
    index_now=pick;
    publish(NE_BUFFER,NULL);
#ifdef ESP_PLATFORM
    taskENTER_CRITICAL(&lock);
    if(ne_active(&client)){
        atomic_fetch_add(&picture_epoch,1);
        memcpy(pending_picture,songs[pick].picture,sizeof pending_picture);
    }
    taskEXIT_CRITICAL(&lock);
#endif
    char fields[140],url[NE_URL]={0};
    snprintf(fields,sizeof fields,"\"ids\":\"[%" PRIu64 "]\",\"level\":\"standard\",\"encodeType\":\"mp3\"",songs[pick].id);
    cJSON *doc;
    if(ne_episodes(source)){
        char path[156];
        snprintf(path,sizeof path,"/api/song/enhance/player/url/v1?ids=%%5B%" PRIu64 "%%5D&level=standard&encodeType=mp3",songs[pick].id);
        doc=ne_query(&client,path,NULL);
        if(!doc && ne_active(&client))doc=ne_query(&client,"/api/song/enhance/player/url/v1",fields);
    }else doc=ne_query(&client,"/api/song/enhance/player/url/v1",fields);
    int code=ne_code(doc);
    bool ok=ne_media(doc,songs[pick].id,url);
    cJSON_Delete(doc);
    if(rejected(code) || !ne_active(&client))return false;
    bool available=ok;
    if(ok){
        cursor=0;
        recent_item_t entry={.id=songs[pick].id,.owner=NETEASE,.source=source,.album=list_id,
            .batch=episode_batch,.duration=songs[pick].seconds};
        memcpy(entry.title,songs[pick].title,NE_NAME);
        size_t len=strlen(songs[pick].artist);
        if(len>=sizeof entry.artist){
            len=sizeof entry.artist-1;
            while(len && (songs[pick].artist[len]&0xc0)==0x80)len--;
        }
        memcpy(entry.artist,songs[pick].artist,len);
        unsigned resume=recent_begin(entry);
        if(ne_episodes(source)){
            client.seek=&pod_seek;
            client.cursor=(pod_cursor_t){0};
            if(resume)pod_jump(&client.cursor,resume);
#ifdef ESP_PLATFORM
            client.cursor.history=heap_caps_malloc(POD_HISTORY*sizeof(int16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#endif
        }else{
#ifdef ESP_PLATFORM
            lyrics=heap_caps_calloc(1,sizeof(*lyrics),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
            lyrics=calloc(1,sizeof(*lyrics));
#endif
            if(lyrics){
                snprintf(fields,sizeof fields,"/api/song/lyric?id=%" PRIu64 "&lv=1",songs[pick].id);
                doc=ne_query(&client,fields,NULL);
                ne_lyrics(doc,lyrics);
                cJSON_Delete(doc);
            }
        }
        if(resume && !ne_episodes(source)){
            client.seek=&pod_seek;
            client.cursor=(pod_cursor_t){0};
            pod_jump(&client.cursor,resume);
        }
        do{
            client.cursor.reopen=false;
            ok=ne_active(&client) && ne_audio(&client,url,&paused,&stop,progress);
        }while(client.cursor.reopen && ne_active(&client));
        if(ok && ne_active(&client))recent_complete();
        if(client.seek){
            free(client.cursor.history);client.cursor=(pod_cursor_t){0};client.seek=NULL;
        }
        if(lyrics){mbedtls_platform_zeroize(lyrics,sizeof *lyrics);free(lyrics);lyrics=NULL;}
    }
    mbedtls_platform_zeroize(url,sizeof url);
    publish(ok?NE_END:available || code!=200?NE_INTERRUPTED:NE_BLOCKED,NULL);
    return ok;
}
static unsigned next_track(unsigned current,unsigned count,unsigned mode,unsigned random)
{
    if(!count || current>=count)return count;
    if(mode==NE_REPEAT_ONE)return current;
    if(mode==NE_SHUFFLE && count>1)return (current+1+random%(count-1))%count;
    if(mode==NE_ORDER)return current+1;
    return (current+1)%count;
}
static void play_queue(unsigned pick)
{
    while(ne_active(&client) && pick<total && play(pick)){
        pick=next_track(pick,total,atomic_load(&play_mode),(unsigned)esp_timer_get_time());
        if(ne_episodes(source) && pick==total && has_more && ne_active(&client)){
            select_source(source,NE_MAX+episode_batch+1,"");
            if(!total || !ne_active(&client))return;
            taskENTER_CRITICAL(&lock);
            if(ne_active(&client))shared.view.queue=false;
            taskEXIT_CRITICAL(&lock);
            pick=0;
        }
    }
}
#include "media_worker.inc"
#include "recall.inc"
static void run(void *arg)
{
    (void)arg;
    for(;;){
        if(atomic_load(&generation)==client.current)ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        (void)ulTaskNotifyTake(pdTRUE,0);
        taskENTER_CRITICAL(&lock);
        if(client.current==atomic_load(&generation)){taskEXIT_CRITICAL(&lock);continue;}
        client.current=atomic_load(&generation);
        operation_t op=shared.op;
        recent_item_t replay=pending_replay;
        unsigned pick=shared.index;
        unsigned src=shared.source;
        char query[NE_KEYWORD];
        memcpy(query,shared.query,sizeof query);
        memset(shared.query,0,sizeof shared.query);
        bool clear=shared.clear,erase=shared.erase;
        shared.clear=shared.erase=false;
        atomic_store(&paused,false);
        atomic_store(&stop,op!=PLAY && op!=RADIO_PLAY && op!=POD_PLAY && op!=RECALL);
        taskEXIT_CRITICAL(&lock);
        if(erase)logout_local();
        if(clear)forget();
        if(op!=POD_PLAY && op!=POD_LIST)media_discard();
        if(op==RESTORE || op==OPEN){
            if(op==RESTORE)restore_login();else load();
            if(src==NE_SUBS && ne_active(&client) && (op==RESTORE || authenticated))
                select_source(authenticated?NE_SUBS:NE_BLUEY,0,"");
        }
        else if(op==LOGOUT)publish(NE_LIBRARY,NULL);
        else if(op==RECALL)recall_item(&replay);
        else if(op==PLAY)play_queue(pick);
        else if(op>=RADIO_PLAY)media_run(op,src,pick);
        else if(op==SELECT_SOURCE)select_source(src,pick,query);
        else if(op==MENU)publish(NE_LIBRARY,NULL);
        mbedtls_platform_zeroize(query,sizeof query);
    }
}

static void command(operation_t op,unsigned pick,bool clear,unsigned src,const char *query)
{
    taskENTER_CRITICAL(&lock);
    atomic_store(&stop,true);
    atomic_fetch_add(&generation,1);
#ifdef ESP_PLATFORM
    atomic_fetch_add(&picture_epoch,1);
    pending_picture[0]=0;
#endif
    atomic_store(&pod_seek,0);
    shared.op=op;shared.index=pick;shared.clear|=clear;
    shared.source=src;
    memset(shared.query,0,sizeof shared.query);
    if(query)memcpy(shared.query,query,NE_KEYWORD);
    if(op==LOGOUT)shared.erase=true;
    if(clear || shared.erase)shared.cached=false;
    if(op==RECALL){
        shared.view=(ne_view_t){.state=NE_FETCH,.source=src,.signed_in=shared.cached};
    }else if(op>=RADIO_PLAY){
        shared.view=(ne_view_t){.state=op==POD_LOAD || op==POD_LIST?NE_FETCH:NE_BUFFER,.source=src,.index=pick};
    }else if(op==PLAY){
        shared.view.state=NE_BUFFER;shared.view.queue=false;shared.view.index=pick;
        if(!ne_episodes(shared.view.source))shared.view.cover=0;
    }else if(op==SELECT_SOURCE || op==MENU || op==RESTORE || op==LOGOUT){
        shared.view=(ne_view_t){.state=op==MENU?NE_LIBRARY:NE_FETCH,.signed_in=shared.cached,.source=src};
    }else shared.view=(ne_view_t){.state=op==OPEN?NE_REQUEST:NE_OFFLINE};
    taskEXIT_CRITICAL(&lock);
    xTaskNotifyGive(worker);
}
static bool ensure_media_worker(void)
{
    if(worker)return true;
#ifdef ESP_PLATFORM
    // The queue lives as long as the single worker. Keep internal RAM for TLS and DMA.
    if(!songs)songs=heap_caps_calloc(NE_MAX,sizeof(*songs),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!songs){ESP_LOGE("media","Queue allocation failed");return false;}
#endif
    if(xTaskCreate(run,"ne_music",20480,NULL,4,&worker)==pdPASS)return true;
    worker=NULL;
#ifdef ESP_PLATFORM
    ESP_LOGE("media","Worker unavailable largest=%u",
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
#endif
    return false;
}
#include "media_control.inc"
void ne_open(mb_view_t *ui)
{
    ui->ne=(ne_view_t){0};
    if(ui->net.wifi!=VL_WIFI_UP)return;
    if(!ensure_media_worker()){ui->ne.state=NE_FAIL;return;}
    command(OPEN,0,false,ui->ne_pod_home?NE_SUBS:0,NULL);
    ui->ne.state=NE_REQUEST;
}
void ne_close(mb_view_t *ui,bool logout)
{
    ui->listening=(pod_session_t){0};
    if(worker && ui->ne.state!=NE_ENTRY){
        command(STOP,0,logout || !ui->ne.signed_in,0,NULL);
        mb_tv_audio_fence();
    }
    memset(&ui->ne,0,sizeof ui->ne);
}
void ne_resume(mb_view_t *ui)
{
    taskENTER_CRITICAL(&lock);
    bool cached=shared.cached;
    taskEXIT_CRITICAL(&lock);
    if(ui->net.wifi!=VL_WIFI_UP){ui->ne.state=NE_OFFLINE;return;}
    if(worker && cached && !ui->ne_pod_home){
        command(MENU,0,false,0,NULL);
        ui->ne=(ne_view_t){.state=NE_LIBRARY,.signed_in=true};
    }else if(ensure_media_worker()){
        command(RESTORE,0,false,ui->ne_pod_home?NE_SUBS:0,NULL);
        ui->ne=(ne_view_t){.state=NE_FETCH};
    }
}
void ne_control(mb_view_t *ui,mb_action_t action)
{
    ne_view_t *v=&ui->ne;
    if(ne_song_page(v) && (action==ACT_NE_PRISM || (action==ACT_BACK && v->prism))){
        v->prism=!v->prism;
        return;
    }
    if(action==ACT_NE_LOGOUT && v->state==NE_LIBRARY && v->signed_in){
        command(LOGOUT,0,false,0,NULL);
        *v=(ne_view_t){.state=NE_FETCH};
        return;
    }
    if(action==ACT_NE_LOGIN && (v->state==NE_LIBRARY || v->source==NE_BLUEY) && !v->signed_in){
        ne_open(ui);return;
    }
    if(action==ACT_NE_RETRY){
        if(ui->net.wifi==VL_WIFI_UP && ne_can_request(v)){
            if(v->signed_in || ne_public(v->source)){
                if(ensure_media_worker())command(SELECT_SOURCE,v->source==NE_SUBS?NE_MAX+v->batch:0,false,v->source,NULL);
            }else ne_open(ui);
        }
        return;
    }
    if(v->state==NE_ENTRY){
        if(!v->entry_painted || ui->net.wifi!=VL_WIFI_UP ||
           (action!=ACT_NE_BLUEY && (action<ACT_NE_SOURCE_0+NE_SEARCH || action>ACT_NE_SOURCE_0+NE_ORIGINAL)))return;
        if(!ensure_media_worker()){
            *v=(ne_view_t){.state=NE_FAIL,.source=action==ACT_NE_BLUEY?NE_BLUEY:action-ACT_NE_SOURCE_0};return;
        }
        v->state=NE_LIBRARY;
    }
    if(!worker)return;
    if(action==ACT_NE_BLUEY && (v->state==NE_LIBRARY || v->source==NE_SUBS)){
        command(SELECT_SOURCE,0,false,NE_BLUEY,NULL);return;
    }
    if(action==ACT_NE_SUBS && (v->state==NE_LIBRARY || v->source==NE_BLUEY) && v->signed_in){
        command(SELECT_SOURCE,0,false,NE_SUBS,NULL);return;
    }
    if(action==ACT_NE_FM && v->state==NE_LIBRARY && v->signed_in){
        command(SELECT_SOURCE,0,false,NE_FM,NULL);return;
    }
    if(action==ACT_BACK){
        if(ne_has_track(v) && !v->queue)action=ACT_NE_QUEUE;
        else if(ne_episodes(v->source)){
            ui->listening=(pod_session_t){0};
            if(v->source==NE_BLUEY_SHOW)command(SELECT_SOURCE,0,false,NE_BLUEY,NULL);
            else command(SELECT_SOURCE,NE_MAX+v->parent_batch,false,NE_SUBS,NULL);
            mb_tv_audio_fence();return;
        }
        else if(v->source==NE_CUSTOM && v->state!=NE_FETCH)
            {command(SELECT_SOURCE,0,false,NE_MINE,NULL);return;}
        else if(v->source==NE_SEARCH && v->state!=NE_FIND && v->state!=NE_FETCH){
            command(MENU,0,false,0,NULL);mb_tv_audio_fence();
            *v=(ne_view_t){.state=NE_FIND,.signed_in=v->signed_in,.source=NE_SEARCH};return;
        }
        else action=ACT_NE_MENU;
    }
    if(action==ACT_NE_MENU){
        ui->listening=(pod_session_t){0};
        if(v->state==NE_FIND)*v=(ne_view_t){.state=NE_LIBRARY,.signed_in=v->signed_in};
        command(MENU,0,false,0,NULL);mb_tv_audio_fence();
    }else if(v->state==NE_LIBRARY && action>=ACT_NE_SOURCE_0 && action<=ACT_NE_SOURCE_7){
        unsigned src=action-ACT_NE_SOURCE_0;
        if(!v->signed_in && !ne_public(src))return;
        if(src==NE_SEARCH)*v=(ne_view_t){.state=NE_FIND,.source=src,.signed_in=v->signed_in};
        else command(SELECT_SOURCE,0,false,src,NULL);
    }else if(v->state==NE_FIND){
        size_t n=strlen(v->keyword);
        if(action==ACT_WIFI_ERASE && n)v->keyword[n-1]=0;
        else if(action>=ACT_WIFI_BANK_0 && action<=ACT_WIFI_BANK_3)v->bank=action-ACT_WIFI_BANK_0;
        else if(action>=ACT_WIFI_CHAR_0 && action<=ACT_WIFI_CHAR_94 && n<NE_KEYWORD-1)
            v->keyword[n]=(char)(action-ACT_WIFI_CHAR_0+32);
        else if(action==ACT_NE_FIND && v->keyword[strspn(v->keyword," ")]){
            command(SELECT_SOURCE,0,false,NE_SEARCH,v->keyword);
            *v=(ne_view_t){.state=NE_FETCH,.source=NE_SEARCH,.signed_in=v->signed_in};
        }
    }else if(v->queue && action>=ACT_NE_ROW_0 && action<=ACT_NE_ROW_4){
        unsigned pick=v->page*NE_ROWS+action-ACT_NE_ROW_0;
        if(pick>=v->count)return;
        if(v->state==NE_LISTS)command(SELECT_SOURCE,pick,false,v->source==NE_BLUEY?NE_BLUEY_SHOW:v->source==NE_SUBS?NE_EPISODES:NE_CUSTOM,NULL);
        else if(pick==v->index && (v->state==NE_PLAYING || v->state==NE_PAUSED)){
            taskENTER_CRITICAL(&lock);shared.view.queue=false;taskEXIT_CRITICAL(&lock);
        }else command(PLAY,pick,false,0,NULL);
    }else if(action==ACT_NE_PREV || action==ACT_NE_NEXT || action==ACT_NE_QUEUE){
        if(v->queue && (ne_episodes(v->source) || v->source==NE_SUBS)){
            bool prev=action==ACT_NE_PREV && !v->page && v->batch;
            bool next=action==ACT_NE_NEXT && (v->page+1)*NE_ROWS>=v->count && v->more;
            if(prev || next){
                command(SELECT_SOURCE,NE_MAX+v->batch+(prev?-1:1),false,v->source,NULL);
                mb_tv_audio_fence();return;
            }
        }
        taskENTER_CRITICAL(&lock);
        ne_view_t *s=&shared.view;
        if(action==ACT_NE_QUEUE && ne_has_track(s)){
            s->queue=!s->queue;s->page=s->index/NE_ROWS;
        }else if(s->queue){
            if(action==ACT_NE_PREV && s->page)s->page--;
            if(action==ACT_NE_NEXT && (s->page+1)*NE_ROWS<s->count)s->page++;
        }
        taskEXIT_CRITICAL(&lock);
    }else if(ne_has_track(v)){
        if(ne_episodes(v->source) && (action==ACT_POD_FORWARD || action==ACT_POD_BACK)){
            taskENTER_CRITICAL(&lock);
            ne_view_t *s=&shared.view;
            if(s->state==NE_PLAYING && ne_episodes(s->source) && s->index==v->index){
                unsigned limit=s->duration?s->duration-1:86399;
                unsigned pos=action==ACT_POD_FORWARD?s->seconds+15:(s->seconds>15?s->seconds-15:0);
                s->seconds=v->seconds=pos>limit?limit:pos;
                atomic_store(&pod_seek,s->seconds+1);
            }
            taskEXIT_CRITICAL(&lock);
        }else if(ne_episodes(v->source) && action==ACT_NE_TIMER){
            static const unsigned minutes[]={0,15,30,60};
            unsigned t=(ui->listening.timer+1)%4;
            ui->listening=(pod_session_t){.timer=t,.until=t?esp_timer_get_time()+minutes[t]*60000000LL:0};
            v->timer=t;
        }else if(action==ACT_NE_MODE)atomic_store(&play_mode,(v->mode+1)%4);
        else if(action==ACT_PLAY && (v->state==NE_PLAYING || v->state==NE_PAUSED))
            atomic_store(&paused,v->state==NE_PLAYING);
        else if(action==ACT_PLAY || action==ACT_SONG_BACK || action==ACT_SONG_NEXT){
            int delta=action==ACT_PLAY?0:action==ACT_SONG_NEXT?1:-1;
            command(PLAY,(v->index+v->count+delta)%v->count,false,0,NULL);
        }
    }
}
#include "mini_control.inc"
static void tick_player(mb_view_t *ui,mb_page_t page)
{
    if(page==RADIO || page==PODCAST){
        if(ui->ne.state==NE_ENTRY || !worker)return;
        if(ui->net.wifi!=VL_WIFI_UP){media_close(ui);return;}
        taskENTER_CRITICAL(&lock);
        ui->ne=shared.view;
        if(ui->ne.state==NE_PLAYING && atomic_load(&paused))ui->ne.state=NE_PAUSED;
        taskEXIT_CRITICAL(&lock);
        pod_session_t *session=&ui->listening;
        if(page==RADIO && session->until){
            int64_t left=session->until-esp_timer_get_time();
            if(left<=0){media_close(ui);return;}
            session->remaining=(unsigned)((left+999999)/1000000);
        }
        if(page==PODCAST && session->until){
            ne_view_t *v=&ui->ne;
            int64_t left=session->until-esp_timer_get_time();
            if(v->state==NE_INTERRUPTED || v->state==NE_FAIL){
                *session=(pod_session_t){0};
            }else if(left<=0 || (v->state==NE_END && session->mode==POD_ORDER && v->index+1>=v->count)){
                *session=(pod_session_t){.finished=true};
                command(POD_LIST,0,false,v->source,NULL);
                mb_tv_audio_fence();
                v->state=NE_FETCH;
            }else{
                session->remaining=(unsigned)((left+999999)/1000000);
                if(v->state==NE_END && v->count){
                    unsigned pick=session->mode==POD_REPEAT?v->index:(v->index+1)%v->count;
                    command(POD_PLAY,pick,false,v->source,NULL);
                    v->state=NE_BUFFER;
                }
            }
        }
        return;
    }
    if(page!=NETEASE || ui->ne.state==NE_ENTRY)return;
    if(ui->ne.state==NE_OFFLINE && ui->net.wifi==VL_WIFI_UP){ne_resume(ui);return;}
    if(!worker)return;
    if(ui->net.wifi!=VL_WIFI_UP){
        if(ui->ne.state!=NE_OFFLINE)ne_close(ui,false);
        return;
    }
    if(ui->ne.state==NE_FIND)return;
    if(ui->listening.until && esp_timer_get_time()>=ui->listening.until){
        ui->listening=(pod_session_t){0};
        command(MENU,0,false,0,NULL);mb_tv_audio_fence();
    }
    taskENTER_CRITICAL(&lock);
    ne_view_t *v=&ui->ne;
    bool prism=v->prism;
    static int64_t slide_start;
    uint16_t last=v->line_no;
    bool moving=v->state==NE_PLAYING && !v->queue;
    *v=shared.view;
    v->prism=prism && ne_song_page(v);
    if(!ne_episodes(v->source))ui->listening=(pod_session_t){0};
    if(v->queue)for(unsigned i=0;i<NE_ROWS;i++){
        unsigned item=v->page*NE_ROWS+i;
        if(item<v->count)memcpy(v->rows[i],shared.names[item],NE_NAME);
    }
    if(v->state==NE_PLAYING && atomic_load(&paused))v->state=NE_PAUSED;
    v->timer=ui->listening.timer;
    v->mode=atomic_load(&play_mode);
    taskEXIT_CRITICAL(&lock);
    if(!moving || v->state!=NE_PLAYING || v->queue || !v->line_no)slide_start=0;
    else if(last!=v->line_no)slide_start=last && v->line_no==last+1?esp_timer_get_time():0;
    if(slide_start){
        int64_t elapsed=esp_timer_get_time()-slide_start;
        if(elapsed<0 || elapsed>=320000)slide_start=0;
        else if(!ui->mini.owner && !ui->mini.locked)v->slide=16-(unsigned)(elapsed/20000);
    }
}
void ne_tick(mb_view_t *ui)
{
    mb_page_t owner=ui->mini.owner;
    tick_player(ui,owner?owner:ui->page);
    if(owner && (ui->ne.state==NE_ENTRY || ui->ne.state==NE_OFFLINE ||
       ui->ne.state==NE_LIBRARY || ui->ne.state==NE_LISTS || ui->ne.state==NE_INVALID ||
       ui->ne.state==NE_EMPTY || ui->ne.state==NE_FAIL)){
        close_player(ui,owner);
    }
}
