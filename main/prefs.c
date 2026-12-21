#include "prefs.h"
#include "nvs.h"
#include <string.h>

enum { MB_V1_SIZE=10 };
_Static_assert(offsetof(mb_settings_t,pictures)==MB_V1_SIZE && offsetof(mb_settings_t,auto_listen)==12 && sizeof(mb_settings_t)==14,
               "view_v2 must retain the old 10-byte prefix");
bool mb_pref_load(mb_settings_t *out,bool ready)
{
    *out=mb_defaults();
    if(!ready) return false;
    nvs_handle_t h;
    esp_err_t rc=nvs_open("moonbud",NVS_READONLY,&h);
    if(rc!=ESP_OK) return rc==ESP_ERR_NVS_NOT_FOUND;
    mb_settings_t s=mb_defaults();
    size_t len=sizeof(s),expected=sizeof(s);
    rc=nvs_get_blob(h,"view_v4",&s,&len);
    if(rc==ESP_ERR_NVS_NOT_FOUND){
        expected=len=12;
        rc=nvs_get_blob(h,"view_v3",&s,&len);
    }
    bool legacy=rc==ESP_ERR_NVS_NOT_FOUND;
    if(legacy){
        len=12;
        rc=nvs_get_blob(h,"view_v2",&s,&len);
    }
    if(rc==ESP_ERR_NVS_NOT_FOUND){
        // Never read a partial v2 record as v1. Existing volume/calibration
        // survive an app-only upgrade, with illustrations initially on.
        expected=len=MB_V1_SIZE;
        rc=nvs_get_blob(h,"view_v1",&s,&len);
    }
    nvs_close(h);
    if(rc==ESP_ERR_NVS_NOT_FOUND) return true;
    if(rc!=ESP_OK || len!=expected || s.pictures>1 || s.continuous>1 || s.auto_listen>1 || s.reserved || (expected==12 && legacy && s.continuous)) return false;
    if(legacy){
        s.continuous=1;
        // Preserve gain and panel duty cycle to the nearest five percent.
        if(s.volume>6 || s.brightness<1 || s.brightness>6)return false;
        s.volume=((s.volume*20+3)/6)*5;
        s.brightness=((s.brightness*12+2)/5)*5;
    }
    mb_limit(&s);*out=s;
    return true;
}
bool mb_pref_store(const mb_settings_t *in,bool ready)
{
    if(!ready) return false;
    mb_settings_t s=*in;
    mb_limit(&s);
    nvs_handle_t h;
    if(nvs_open("moonbud",NVS_READWRITE,&h)!=ESP_OK) return false;
    bool ok=nvs_set_blob(h,"view_v4",&s,sizeof(s))==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok;
}


static bool load_flag(const char *key,bool *on,bool ready,bool fallback)
{
    *on=fallback;
    if(!ready)return false;
    nvs_handle_t h;
    esp_err_t rc=nvs_open("moonbud",NVS_READONLY,&h);
    if(rc!=ESP_OK)return rc==ESP_ERR_NVS_NOT_FOUND;
    uint8_t flag=0;
    size_t len=1;
    rc=nvs_get_blob(h,key,&flag,&len);
    nvs_close(h);
    if(rc==ESP_ERR_NVS_NOT_FOUND)return true;
    if(rc!=ESP_OK || len!=1 || flag>1)return false;
    *on=flag==1;
    return true;
}
static bool store_flag(const char *key,bool on,bool ready)
{
    if(!ready)return false;
    nvs_handle_t h;
    if(nvs_open("moonbud",NVS_READWRITE,&h)!=ESP_OK)return false;
    uint8_t flag=on?1:0;
    bool ok=nvs_set_blob(h,key,&flag,1)==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return ok;
}
bool mb_caption_pref_load(bool *on,bool ready){return load_flag("caption_v1",on,ready,false);}
bool mb_caption_pref_store(bool on,bool ready){return store_flag("caption_v1",on,ready);}
bool mb_theme_load(bool *warm,bool ready){return load_flag("theme_v1",warm,ready,false);}
bool mb_theme_store(bool warm,bool ready){return store_flag("theme_v1",warm,ready);}

/* Report only real changes so firmware applies them immediately and avoids
 * needless NVS writes at end stops or when tapping an unrelated control. */
unsigned mb_pref_action(mb_settings_t *in,mb_action_t a)
{
    mb_settings_t before=*in;
    mb_adjust(in,a);
    unsigned bits=memcmp(&before,in,sizeof before)?MB_PREF_SAVE:0;
    if(in->volume!=before.volume)bits|=MB_PREF_VOLUME;
    if(in->brightness!=before.brightness)bits|=MB_PREF_BRIGHTNESS;
    return bits;
}
