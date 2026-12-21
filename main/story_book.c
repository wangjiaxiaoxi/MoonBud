#include "story_book.h"
#include "game.h"
#include "nvs.h"

#define KEY "story_v1"
enum { RECORD_BYTES=6, FORMAT=1, RABBIT_MOON=1, RABBIT_EDITION=1,
       CHOOSE_ROUTE=1, FIND_MOON=2, NO_ROUTE=0, SMALL_BOAT=1, SMALL_TRAIL=2 };
/* Exact byte format: schema, consent, story ID, story edition, scene ID,
 * branch ID. Only one record. No time, play count, text or data from voice. */
static bool read_record(const uint8_t p[RECORD_BYTES],mb_bookmark_t *out)
{
    if(p[0]!=FORMAT || p[1]>1)return false;
    mb_bookmark_t b={.enabled=p[1]};
    if(!p[2] && !p[3] && !p[4] && !p[5]){
        *out=b;return true;
    }
    if(!b.enabled || p[2]!=RABBIT_MOON || p[3]!=RABBIT_EDITION)return false;
    if(p[4]==CHOOSE_ROUTE && p[5]==NO_ROUTE)b.point=BOOK_FORK;
    else if(p[4]==FIND_MOON && p[5]==SMALL_BOAT)b.point=BOOK_BOAT;
    else if(p[4]==FIND_MOON && p[5]==SMALL_TRAIL)b.point=BOOK_TRAIL;
    else return false;
    *out=b;return true;
}

void mb_book_load(mb_bookmark_t *out,bool ready)
{
    *out=(mb_bookmark_t){0};
    if(!ready){out->failed=true;return;}
    nvs_handle_t h;
    esp_err_t rc=nvs_open("moonbud",NVS_READONLY,&h);
    if(rc!=ESP_OK){out->failed=rc!=ESP_ERR_NVS_NOT_FOUND;return;}
    uint8_t record[RECORD_BYTES]={0};
    size_t n=sizeof(record);
    rc=nvs_get_blob(h,KEY,record,&n);
    nvs_close(h);
    if(rc==ESP_ERR_NVS_NOT_FOUND)return;
    out->failed=rc!=ESP_OK || n!=RECORD_BYTES || !read_record(record,out);
}

static bool write_record(bool enable,mb_checkpoint_t point,bool ready)
{
    if(!ready)return false;
    uint8_t p[RECORD_BYTES]={FORMAT,enable};
    if(enable && point!=BOOK_NONE){
        p[2]=RABBIT_MOON;p[3]=RABBIT_EDITION;
        if(point==BOOK_FORK){p[4]=CHOOSE_ROUTE;p[5]=NO_ROUTE;}
        else if(point==BOOK_BOAT || point==BOOK_TRAIL){
            p[4]=FIND_MOON;p[5]=point==BOOK_BOAT?SMALL_BOAT:SMALL_TRAIL;
        }else return false;
    }
    nvs_handle_t h;
    if(nvs_open("moonbud",NVS_READWRITE,&h)!=ESP_OK)return false;
    bool ok=nvs_set_blob(h,KEY,p,sizeof(p))==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok;
}

static void replace(mb_bookmark_t *b,bool enable,mb_checkpoint_t point,bool ready)
{
    if(!enable)point=BOOK_NONE;
    if(!b->failed && enable==b->enabled && b->point==point)return;
    if(write_record(enable,point,ready)){
        *b=(mb_bookmark_t){.enabled=enable,.point=point};
    }else{
        // Failed opt-in never enables recording a position. Failed discard
        // hides the old position this session, and remains visibly unconfirmed.
        *b=(mb_bookmark_t){.enabled=enable && b->enabled,.failed=true};
    }
}

bool mb_book_settings(mb_view_t *v,mb_action_t a,bool ready)
{
    if(v->binding[0])return false;
    if(v->page==CALIBRATE && a==ACT_BOOK_SETTINGS){v->page=STORY_SETTINGS;return true;}
    if(v->page!=STORY_SETTINGS)return false;
    mb_bookmark_t *b=&v->bookmark;
    if(a==ACT_BACK)v->page=CALIBRATE;
    else if(a==ACT_BOOK_TOGGLE)replace(b,!b->enabled,BOOK_NONE,ready);
    else if(a==ACT_BOOK_CLEAR && (b->failed || mb_book_has(b)))replace(b,b->enabled,BOOK_NONE,ready);
    // The settings page has no speech, network, music or other actions.
    return true;
}

int mb_book_game(mb_view_t *v,mb_action_t a,bool ready)
{
    unsigned old=v->game.scene;
    int clip=mb_game_action(v,a);
    if(clip<0 || !v->bookmark.enabled || v->page!=PLAYROOM || v->game.scene==old)return clip;
    mb_checkpoint_t point=BOOK_NONE;
    switch(v->game.scene){
    case ROOM_FORK:if(a==ACT_STORY || a==ACT_BOOK_RESTART)point=BOOK_FORK;break;
    case ROOM_BOAT:if(a==ACT_BOAT)point=BOOK_BOAT;break;
    case ROOM_TRAIL:if(a==ACT_TRAIL)point=BOOK_TRAIL;break;
    default:break;
    }
    if(point!=BOOK_NONE)replace(&v->bookmark,true,point,ready);
    return clip;
}
